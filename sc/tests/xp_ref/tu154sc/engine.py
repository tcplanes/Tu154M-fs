"""Shared cockpit sync engine (no X-Plane imports; the plugin passes an accessor).

Roles: the HOST runs the flight model (authoritative); GUESTS show the host's aircraft (their flight model is
frozen by the accessor, the position follows the host) and operate the cockpit.

Controls: two independent owners decided by the host, YOKE (yoke, pedals, nosewheel, brakes) and THR (throttles).
A participant asks the current holder ("ctl_req"); the holder answers GIVE ("ctl_give", the host applies it) or
KEEP ("ctl_deny"). A holder that is offline is replaced by the requester at once; when a holder leaves, the host
takes the control back. The host can also take a control back without asking (force).

Traffic (message "t"):
  dr    TRIGGERS changes, both ways
  cv    CONTINUED values, host -> guests, 10 Hz (changes only)
  sv    SLOW values, host -> guests, every 2 s (changes; everything every 30 s)
  fm    flight state, host -> guests, 25 Hz
  full  complete snapshot for one guest (after need_full: join, rejoin, host back)
  cmd   [COMMANDS] pressed on a guest, executed by the host
  sb    SEND_BACK flight controls from the yoke holder, to the host
  ctl   owners {"yoke": id, "thr": id}, host -> all
  ctl_req / ctl_give / ctl_deny / ctl_set   control hand-over (see above)
  pose  head position/orientation + avatar look of each participant, 10 Hz
  tm    sim date/time from the host, every 5 s
Echo suppression: after applying a remote value the entry's "last" is the value read back, so the next change
scan does not send it again. Entries are numbered by their position in the config; both sides compare the
config digest.
"""
import math
import time

VERSION = "3.5"         # plugin version (3.5 2026-11-16 late: "hag" in "fm" = gear on the guest's terrain; 3.4 2026-11-16: guest needle smoothing [SMOOTH] + host air data in "fm", guest fps: emblem8 slots 0-3, reassert trims; 3.3 2026-11-14: sync list + aircraft script fixes after the first shared flight): shown in the Crew tab, mismatches are flagged (inputs differ between versions)
TRIG_CHUNK = 600          # TRIGGERS entries scanned per frame (the whole list in ~3 frames)
TRIG_CHUNK_GUEST = 300    # guest (2026-11-16 RC5 fps): only its own clicks change them, ~6 frames per scan is enough
ATOMIC_PREFIX = "tu154b2/custom/uns/sync"   # UNS snapshot slots + their sync_seq / sync_sum / sync_page ... meta
FLUSH_DT = 0.05
CONT_DT = 0.10
SLOW_DT = 2.0
SLOW_FULL_DT = 30.0
FM_DT = 0.04
POSE_DT = 0.10
SB_DT = 0.05
INP_DT = 1.0 / 30.0       # raw control inputs of a remote holder (yoke group / throttles)
TM_DT = 2.0
DSG_DT = 8.0              # own painted design re-sent (new members get it within this time)
WX_DT = 10.0
RESOLVE_PER_FRAME = 120
REQ_TIMEOUT = 20.0
CONTROLS = ("yoke", "thr")
CONTROL_NAMES = {"yoke": "YOKE", "thr": "THROTTLES"}


def changed(a, b):
    if b is None:
        return a is not None
    if a is None:
        return False
    if isinstance(a, str) or isinstance(b, str):        # string (byte) datarefs, e.g. TCAS display lines
        return a != b
    if isinstance(a, int) and isinstance(b, int):
        return a != b
    return abs(a - b) > 1e-5 * max(1.0, abs(b))


class Engine:
    def __init__(self, cfg, acc, log=print, local_keys=(), input_keys=()):
        self.cfg, self.acc, self.log = cfg, acc, log
        self.byidx = cfg.all
        self.bykey = {}
        # control input datarefs (throttle / yoke copies the aircraft keeps for CockpitSync): on a guest the frozen
        # flight model leaves them at stale values (the throttles read 0) and TRIGGERS echoed those to the host,
        # where they fought the raw input stream. They travel only as "inp": guests never send them via TRIGGERS
        # and the host ignores them when they arrive.
        self.input_keys = frozenset(input_keys)
        self.design_fn = None       # -> (hash, code) of this pilot's painted clothes ("" = none); set by the plugin
        for e in cfg.all:
            self.bykey.setdefault(e.key, []).append(e)
            if e.key in local_keys:     # values every client sets for itself (control roles): never synced
                e.dead = True
        self.trig = cfg.sec["TRIGGERS"]
        # UNS-1 / MFD shared state (uns1/uns_sync.lua): ~1400 int slots + checksum / sequence / page, rewritten together
        # by the host every 0.25 s at most. The chunked change scan spread one snapshot over several frames and messages,
        # so the guest often saw mixed pages, failed the checksum and waited for the next round (the slow CDU refresh).
        # They are read and sent as ONE message as soon as the sequence / page / checksum changes.
        self.atomic = [e for e in self.trig if e.key.startswith(ATOMIC_PREFIX)]
        self.atomic_meta = [e for e in self.atomic if e.key.startswith(ATOMIC_PREFIX + "_")]
        self.trig_scan = [e for e in self.trig if not e.key.startswith(ATOMIC_PREFIX)]
        self._meta_last = None
        self.cont = cfg.sec["CONTINUED"]
        self.slow = cfg.sec["SLOW"]
        self.sb = cfg.sec["SEND_BACK"]
        self.cmds = cfg.sec["COMMANDS"]
        self.ovr = cfg.sec["OVERRIDE"]
        self.events = []            # (time, text) for the UI log
        self.reset()
        self._res_ptr = 0

    # ------------------------------------------------------------ state
    def reset(self):
        self.net = None
        self.role = None            # None / "host" / "guest"
        self.my_id = None
        self.code = None
        self.token = None
        self.members = []
        self.host_online = False
        self.link_up = False
        self.owners = {"yoke": 1, "thr": 1}
        self.synced = False
        self.fm = None              # guest: (dict, rx time)
        self.poses = {}             # member id -> (pose dict, rx time)
        self.pending = {}
        self.held = {}              # host: guest id -> set of command entry indices held down
        self.requests = []          # incoming: {"from", "name", "what", "t"}
        self.my_reqs = {}           # outgoing: what -> {"to", "t"}
        self.inputs = {}            # host: control group -> (values, rx time) from the remote holder
        self.versions = {}          # member id -> plugin version (from its pose)
        self.designs = {}           # member id -> (hash, code) of their painted clothes (message "dsg")
        self._dsg_h = None
        self._hold_t = {}           # (group, holder) -> first time seen holding (host input check)
        self._stale_warned = set()
        self.host_out = {}          # guest: entry index -> last host value of its outputs (CONTINUED / SLOW)
        self.smooth_tgt = {}        # guest: entry index -> host target of a [SMOOTH] needle (the plugin glides to it)
        self._meta_last = None
        self.wx = None              # guest: latest weather snapshot from the host
        self.wx_new = False
        self.status = "offline"
        self.last_error = None
        self._trig_ptr = 0
        self._t = {"flush": 0, "cont": 0, "slow": 0, "slowfull": 0, "fm": 0, "pose": 0, "sb": 0, "tm": 0, "req": 0,
                   "inp": 0, "wx": 0, "dsg": 0}
        self.stats = {"tx": 0, "rx": 0, "full_sent": 0, "full_rx": 0}

    def event(self, text):
        self.events.append((time.time(), text))
        del self.events[:-60]
        self.log("tu154sc: " + text)

    def start(self, role, net, code=None):
        self.reset()
        self.role, self.net, self.code = role, net, code
        self.status = "connecting"
        self.acc.set_role(role, self)
        for e in self.cfg.all:
            e.last = None
        self.event("%s session %s" % ("starting a" if role == "host" else "joining", code or ""))

    def stop(self, bye=True):
        if self.net:
            self.net.close(bye=bye)
        if self.role == "host":
            self._release_all_held()
        role = self.role
        err = self.last_error
        self.reset()
        self.last_error = err
        self.acc.set_role(None, self)
        return role

    def hello(self):
        """Called by the network thread on every (re)connect."""
        h = {"t": "hello", "proto": 1, "role": self.role, "name": self.acc.my_name(),
             "meta": {"acf": self.acc.acf_name(), "cfg": self.cfg.digest, "ver": VERSION}}
        if self.code:
            h["code"] = self.code
        if self.token:
            h["token"] = self.token
        return h

    def send(self, obj):
        if self.net and self.net.send(obj):
            self.stats["tx"] += 1
            return True
        return False

    # ------------------------------------------------------------ helpers
    @property
    def owner(self):                  # backwards compatible: the yoke holder
        return self.owners["yoke"]

    def has(self, what):
        return self.role is not None and self.owners.get(what) == self.my_id

    def member(self, mid):
        return next((m for m in self.members if m.get("id") == mid), None)

    def name_of(self, mid):
        m = self.member(mid)
        return m.get("name") if m else ("host" if mid == 1 else "member %s" % mid)

    def online(self, mid):
        m = self.member(mid)
        return bool(m and m.get("online"))

    # ------------------------------------------------------------ values
    def _read(self, e):
        if e.ref is None or e.dead:
            return None
        return self.acc.read(e)

    def _apply(self, idx, v):
        try:
            e = self.byidx[int(idx)]
        except (ValueError, IndexError):
            return
        if e.dead or (e.ref is None and not self.acc.resolve(e)):
            return
        if self.role == "host" and e.key in self.input_keys:
            return
        if self.role == "guest" and e.sec in ("CONTINUED", "SLOW"):
            self.host_out[e.i] = v
            # [SMOOTH] needle (2026-11-16): the 10 Hz host values made the AUASP / VSI / KUS needles step ("the needles
            # jump"); the plugin glides the written value to this target every frame. The first value is written as is.
            if e.sec == "CONTINUED" and e.key in self.cfg.smooth and not isinstance(v, str):
                first = e.i not in self.smooth_tgt
                self.smooth_tgt[e.i] = v
                if not first:
                    for o in self.bykey.get(e.key, ()):
                        o.last = v
                    return
        self.acc.write(e, v)
        rb = self.acc.read(e)
        for o in self.bykey.get(e.key, ()):
            o.last = rb

    def _values(self, entries, only_changed=True):
        out = {}
        for e in entries:
            v = self._read(e)
            if v is None:
                continue
            if not only_changed or changed(v, e.last):
                out[str(e.i)] = v
                for o in self.bykey[e.key]:
                    o.last = v
        return out

    def _scan_atomic(self):
        """Send the UNS snapshot slots in one message whenever their meta (sequence, page, checksum ...) changes."""
        if not self.atomic_meta:
            return
        meta = tuple(self._read(e) for e in self.atomic_meta)
        if meta == self._meta_last:
            return
        first = self._meta_last is None
        self._meta_last = meta
        if first:                                   # priming: remember what is there, send nothing
            for e in self.atomic:
                e.last = self._read(e)
            return
        out = {}
        for e in self.atomic:
            v = self._read(e)
            if v is not None and changed(v, e.last):
                if not (self.role == "guest" and e.key in self.input_keys):
                    out[str(e.i)] = v
                for o in self.bykey[e.key]:
                    o.last = v
        if out and (self.role == "host" or self.synced):
            self.send({"t": "dr", "v": out})

    def _scan_trig(self):
        self._scan_atomic()
        n = len(self.trig_scan)
        if not n:
            return
        if self._trig_ptr >= n:
            self._trig_ptr = 0
        for _ in range(min(TRIG_CHUNK if self.role == "host" else TRIG_CHUNK_GUEST, n)):
            e = self.trig_scan[self._trig_ptr]
            self._trig_ptr = (self._trig_ptr + 1) % n
            v = self._read(e)
            if v is not None and changed(v, e.last):
                if e.last is not None and not (self.role == "guest" and e.key in self.input_keys):
                    self.pending[str(e.i)] = v          # (the first read only primes the cache)
                for o in self.bykey[e.key]:
                    o.last = v

    def _prime(self):
        for e in self.cfg.all:
            e.last = self._read(e)

    def _resolve_some(self):
        n = len(self.cfg.all)
        for _ in range(RESOLVE_PER_FRAME):
            e = self.cfg.all[self._res_ptr]
            self._res_ptr = (self._res_ptr + 1) % n
            if e.ref is None and not e.dead:
                if e.sec == "COMMANDS":
                    self.acc.cmd_resolve(e)
                else:
                    self.acc.resolve(e)

    # ------------------------------------------------------------ frame
    def tick(self, now):
        self._resolve_some()
        if not self.role or not self.net:
            return
        for m in self.net.poll():
            if not self.role:
                break
            self.stats["rx"] += 1
            try:
                self._on_msg(m, now)
            except Exception as ex:          # never let one bad message stop the sync
                self.log("tu154sc: message %s failed: %r" % (m.get("t"), ex))
        if not self.role:
            return
        tnow = time.time()
        self.requests = [r for r in self.requests if tnow - r["t"] < REQ_TIMEOUT and self.has(r["what"])]
        for what in list(self.my_reqs):
            if self.has(what) or tnow - self.my_reqs[what]["t"] > REQ_TIMEOUT:
                if not self.has(what):
                    self.event("no answer to the %s request" % CONTROL_NAMES[what])
                self.my_reqs.pop(what, None)
        if not self.link_up:
            return
        self._scan_trig()
        T = self._t
        if self.pending and now - T["flush"] >= FLUSH_DT:
            T["flush"] = now
            if self.role == "host" or self.synced:
                self.send({"t": "dr", "v": self.pending})
            self.pending = {}
        if now - T["pose"] >= POSE_DT:
            T["pose"] = now
            p = self.acc.get_pose()
            if p:
                self.send({"t": "pose", "p": p})
            fn = self.design_fn
            if fn is not None:
                h, code = fn()
                # a changed design (also a cleared one: "" makes the others drop the old paint) goes out at once,
                # the current design again every DSG_DT (members that joined later / lost it get it back)
                if h != self._dsg_h or (h and now - T["dsg"] >= DSG_DT):
                    T["dsg"] = now
                    self._dsg_h = h
                    self.send({"t": "dsg", "h": h, "d": code})
        if self.role == "host":
            self._host_tick(now)
        else:
            self._guest_tick(now)

    def _host_tick(self, now):
        T = self._t
        if now - T["fm"] >= FM_DT:
            T["fm"] = now
            self.send({"t": "fm", "s": self.acc.get_fm()})
        if now - T["cont"] >= CONT_DT:
            T["cont"] = now
            v = self._values(self.cont)
            if v:
                self.send({"t": "cv", "v": v})
        if now - T["slow"] >= SLOW_DT:
            T["slow"] = now
            full = now - T["slowfull"] >= SLOW_FULL_DT
            if full:
                T["slowfull"] = now
            v = self._values(self.slow, only_changed=not full)
            if v:
                self.send({"t": "sv", "v": v})
        if now - T["tm"] >= TM_DT:
            T["tm"] = now
            self.send({"t": "tm", "s": self.acc.get_time()})
        if now - T["wx"] >= WX_DT:
            T["wx"] = now
            w = self.acc.get_weather()
            if w:
                self.send({"t": "wx", "s": w})
        self.acc.host_overrides(not self.has("yoke"), not self.has("thr"), self.ovr)
        for g in CONTROLS:
            key = (g, self.owners.get(g))
            if self.inputs_stale(g, now) and now - self._hold_t.get(key, now) > 3.0:
                if key not in self._stale_warned:
                    self._stale_warned.add(key)
                    self.event("WARNING: no %s inputs from %s - they need the same plugin version" % (
                        CONTROL_NAMES[g], self.name_of(self.owners.get(g))))
            self._hold_t.setdefault(key, now)

    def _guest_tick(self, now):
        T = self._t
        if not self.synced and self.host_online and now - T["req"] > 6.0:
            T["req"] = now
            self.send({"t": "req_full"})
        # (no SEND_BACK stream any more: on a guest X-Plane freezes the yoke datarefs it contains, and those stale
        #  values overwrote the live inputs on the host - the "inp" stream from the hardware axes replaces it)
        if now - T["inp"] >= INP_DT:
            T["inp"] = now
            for g in CONTROLS:
                if self.has(g):
                    v = self.acc.read_inputs(g)
                    if v:
                        self.send({"t": "inp", "g": g, "v": v, "oh": 1})

    def inputs_stale(self, group, now=None):
        """Host: a remote pilot holds `group` but no raw inputs arrived for 3 s (old plugin on their side?)."""
        if self.role != "host" or self.has(group) or not self.online(self.owners.get(group)):
            return False
        v = self.inputs.get(group)
        now = time.monotonic() if now is None else now
        return not v or now - v[1] > 3.0

    def remote_inputs(self, group):
        """Host: the latest raw inputs of the remote holder of a control group, or None."""
        if self.role != "host" or self.has(group):
            return None
        v = self.inputs.get(group)
        if not v or v[2] != self.owners.get(group):
            return None
        return v[0]

    # ------------------------------------------------------------ messages
    def _on_msg(self, m, now):
        t = m.get("t")
        f = m.get("f")
        to = m.get("to")
        if to is not None and self.my_id is not None and to != self.my_id and t not in ("need_full",):
            return                      # addressed to somebody else
        if t == "_link":
            self.link_up = bool(m.get("up"))
            if self.link_up:
                self.status = "connected"
                self.event("connected to the server")
            else:
                self.status = "reconnecting (%s)" % m.get("why")
                self.event("link lost: %s" % m.get("why"))
                if self.role == "guest":
                    self.synced = False
                if self.net and self.net.fatal:
                    self.last_error = self.net.fatal
                    self.stop(bye=False)
                    self.status = "error: %s" % self.last_error
            return
        if t == "error":
            self.last_error = m.get("msg")
            return
        if t == "welcome":
            self.my_id, self.code, self.token = m.get("id"), m.get("code"), m.get("token")
            meta = m.get("meta") or {}
            if self.role == "guest":
                self.host_online = bool(m.get("host_online"))
                self.synced = False
                self._t["req"] = now        # the server already asked the host for our snapshot
                if meta.get("cfg") and meta.get("cfg") != self.cfg.digest:
                    self.last_error = "sync list differs from the host's (update both aircraft)"
                if meta.get("ver") != VERSION:
                    self.last_error = "plugin version differs: host %s, you %s - copy the same PythonPlugins folder" % (
                        meta.get("ver") or "old", VERSION)
                    self.event(self.last_error)
            else:
                self.host_online = True
                self._prime()
                self.owners = {w: self.my_id if self.owners.get(w) in (None, 1) else self.owners[w] for w in CONTROLS}
            self.status = "in session"
            self.event("%s session %s as member %s" % ("resumed" if m.get("resumed") else "in", self.code, self.my_id))
            return
        if t == "members":
            old = {x["id"] for x in self.members if x.get("online")}
            self.members = m.get("members") or []
            self.host_online = bool(m.get("host_online"))
            online = {x["id"] for x in self.members if x.get("online")}
            for pid in online - old:
                if pid != self.my_id:
                    self.event("%s is online" % self.name_of(pid))
            for pid in old - online:
                self.event("%s went offline" % self.name_of(pid))
            for pid in list(self.poses):
                if pid not in online:
                    self.poses.pop(pid, None)
                    self.designs.pop(pid, None)
            if self.role == "host":
                for gid in list(self.held):
                    if gid not in online:
                        self._release_held(gid)
                for w in CONTROLS:
                    if self.owners[w] != self.my_id and self.owners[w] not in online:
                        self._set_owner(w, self.my_id)
            return
        if t == "host":
            self.host_online = bool(m.get("online"))
            self.synced = False             # host lost: hold; host back: it sends a snapshot
            self._t["req"] = now
            self.event("host is back" if self.host_online else "host connection lost, holding position")
            return
        if t == "closed":
            self.last_error = m.get("msg") or "session closed"
            self.stop(bye=False)
            self.status = "closed: %s" % self.last_error
            return
        if t == "pose":
            if f is not None and f != self.my_id:
                p = m.get("p") or {}
                self.poses[f] = (p, now)
                v = p.get("v", "old")
                if self.versions.get(f) != v:
                    self.versions[f] = v
                    if v != VERSION:
                        self.event("WARNING: %s runs plugin version %s (you %s) - controls and figures need the "
                                   "same version on every PC" % (self.name_of(f), v, VERSION))
            return
        if t == "dsg":
            if f is not None and f != self.my_id and isinstance(m.get("d"), str) and len(m["d"]) < 20000:
                self.designs[f] = (str(m.get("h") or ""), m["d"])
            return
        if t == "dr":
            for k, v in (m.get("v") or {}).items():
                self._apply(k, v)
            return
        if t == "ctl":
            new = {w: m.get(w, self.owners.get(w)) for w in CONTROLS}
            for w in CONTROLS:
                if new[w] != self.owners.get(w):
                    who = "you" if new[w] == self.my_id else self.name_of(new[w])
                    self.event("%s now has the %s" % (who, CONTROL_NAMES[w]))
            self.owners = new
            return
        if t == "ctl_req":
            what = m.get("what")
            if what in CONTROLS and self.has(what):
                self.requests = [r for r in self.requests if not (r["from"] == f and r["what"] == what)]
                self.requests.append({"from": f, "name": m.get("name") or self.name_of(f), "what": what, "t": time.time()})
                self.event("%s asks for the %s" % (m.get("name") or self.name_of(f), CONTROL_NAMES[what]))
            return
        if t == "ctl_deny":
            what = m.get("what")
            self.my_reqs.pop(what, None)
            self.event("%s keeps the %s" % (self.name_of(f), CONTROL_NAMES.get(what, what)))
            return
        if self.role == "host":
            if t == "need_full":
                self._send_full(to)
            elif t == "cmd":
                self._host_cmd(f, m.get("i"), m.get("p"))
            elif t == "sb" and f == self.owners["yoke"] and not self.remote_inputs("yoke"):
                # older guests only: their SEND_BACK values, unless live raw inputs arrive (those win)
                for k, v in (m.get("v") or {}).items():
                    self._apply(k, v)
            elif t == "inp":
                g = m.get("g")
                if g in CONTROLS and f == self.owners.get(g) and isinstance(m.get("v"), list):
                    self.inputs[g] = (m["v"], now, f)
            elif t == "ctl_give":       # a guest holder gives its control to someone
                what, new = m.get("what"), m.get("new")
                if what in CONTROLS and self.owners[what] == f and (new == self.my_id or self.online(new)):
                    self._set_owner(what, new)
            elif t == "ctl_set":        # requester asks the host to take a control from an offline holder
                what = m.get("what")
                if what in CONTROLS and not self.online(self.owners[what]):
                    self._set_owner(what, f)
            return
        # guest only
        if t == "full":
            self.pending = {}           # local changes made before the snapshot are stale
            for sec in ("trig", "cont", "slow"):
                for k, v in (m.get(sec) or {}).items():
                    self._apply(k, v)
            self.owners = {w: m.get(w, 1) for w in CONTROLS}
            if m.get("fm"):
                self.fm = (m["fm"], now)
            if m.get("tm"):
                self.acc.set_time(m["tm"])
            if m.get("wx"):
                self.wx, self.wx_new = m["wx"], True
            self.synced = True
            self.stats["full_rx"] += 1
            self.event("aircraft state received (%d values)" % sum(len(m.get(s) or {}) for s in ("trig", "cont", "slow")))
        elif t in ("cv", "sv"):
            for k, v in (m.get("v") or {}).items():
                self._apply(k, v)
        elif t == "fm":
            self.fm = (m.get("s"), now)
        elif t == "tm":
            self.acc.set_time(m.get("s"))
        elif t == "wx":
            self.wx, self.wx_new = m.get("s"), True

    def _send_full(self, to):
        if to is None:
            return
        self.pending = {}
        snap = {"t": "full", "to": to,
                "trig": self._values(self.trig, only_changed=False),
                "cont": self._values(self.cont, only_changed=False),
                "slow": self._values(self.slow, only_changed=False),
                "fm": self.acc.get_fm(), "tm": self.acc.get_time(), "wx": self.acc.get_weather()}
        snap.update(self.owners)
        self.send(snap)
        self.stats["full_sent"] += 1
        self.event("aircraft state sent to %s" % self.name_of(to))

    # ------------------------------------------------------------ control hand-over
    def _set_owner(self, what, mid):
        self.inputs.pop(what, None)
        if self.owners.get(what) != mid:
            who = "you" if mid == self.my_id else self.name_of(mid)
            self.event("%s now has the %s" % (who, CONTROL_NAMES[what]))
        self.owners[what] = mid
        self.requests = [r for r in self.requests if r["what"] != what]
        self.send(dict({"t": "ctl"}, **self.owners))

    def request(self, what):
        """Ask the current holder for a control (tile / window button)."""
        if not self.role or what not in CONTROLS or self.has(what):
            return
        holder = self.owners[what]
        if not self.online(holder):
            if self.role == "host":
                self._set_owner(what, self.my_id)
            else:
                self.send({"t": "ctl_set", "what": what, "oh": 1})
            return
        msg = {"t": "ctl_req", "what": what, "name": self.acc.my_name(), "to": holder}
        if self.role == "guest" and holder == 1:
            msg["oh"] = 1
        self.send(msg)
        self.my_reqs[what] = {"to": holder, "t": time.time()}
        self.event("asked %s for the %s" % (self.name_of(holder), CONTROL_NAMES[what]))

    def answer(self, req, give):
        """Holder answers a request."""
        self.requests = [r for r in self.requests if r is not req]
        what, to = req["what"], req["from"]
        if not self.has(what):
            return
        if not give:
            msg = {"t": "ctl_deny", "what": what, "to": to}
            if self.role == "guest" and to == 1:
                msg["oh"] = 1
            self.send(msg)
            self.event("kept the %s" % CONTROL_NAMES[what])
            return
        if self.role == "host":
            self._set_owner(what, to)
        else:
            self.send({"t": "ctl_give", "what": what, "new": to, "oh": 1})

    def force(self, what):
        """Host only: take a control back without asking."""
        if self.role == "host" and what in CONTROLS:
            self._set_owner(what, self.my_id)

    def request_control(self, want=True):      # compatibility (old window / tests)
        if want:
            self.request("yoke")
        elif self.has("yoke") and self.role == "guest":
            self.send({"t": "ctl_give", "what": "yoke", "new": 1, "oh": 1})

    # ------------------------------------------------------------ commands
    def on_local_command(self, e, phase):
        """Return False to block the command locally (guest: the host runs it)."""
        if self.role != "guest" or not self.link_up:
            return True
        if phase == 1:
            return False
        self.send({"t": "cmd", "i": e.i, "p": phase, "oh": 1})
        return False

    def _host_cmd(self, gid, idx, phase):
        try:
            e = self.byidx[int(idx)]
        except (TypeError, ValueError, IndexError):
            return
        if e.sec != "COMMANDS" or (e.ref is None and not self.acc.cmd_resolve(e)):
            return
        held = self.held.setdefault(gid, set())
        if phase == 0:
            if e.i in held:
                self.acc.cmd_end(e)
            self.acc.cmd_begin(e)
            held.add(e.i)
        elif phase == 2:
            if e.i in held:
                held.discard(e.i)
                self.acc.cmd_end(e)

    def _release_held(self, gid):
        for i in self.held.pop(gid, set()):
            self.acc.cmd_end(self.byidx[i])

    def _release_all_held(self):
        for gid in list(self.held):
            self._release_held(gid)

    # ------------------------------------------------------------ for the UI
    def summary(self):
        return {"role": self.role, "code": self.code, "status": self.status,
                "host_online": self.host_online, "synced": self.synced, "owners": dict(self.owners),
                "me": self.my_id, "error": self.last_error,
                "rtt": None if not self.net or self.net.rtt is None else int(self.net.rtt * 1000)}


def lerp_angle(a, b, k):
    d = (b - a + 540.0) % 360.0 - 180.0
    return (a + d * k) % 360.0


def euler_to_q(psi, the, phi):
    """X-Plane quaternion from heading / pitch / roll (degrees), as documented for sim/flightmodel/position/q."""
    psi, the, phi = math.radians(psi) / 2, math.radians(the) / 2, math.radians(phi) / 2
    cps, sps = math.cos(psi), math.sin(psi)
    cth, sth = math.cos(the), math.sin(the)
    cph, sph = math.cos(phi), math.sin(phi)
    return [cps * cth * cph + sps * sth * sph,
            cps * cth * sph - sps * sth * cph,
            cps * sth * cph + sps * cth * sph,
            -cps * sth * sph + sps * cth * cph]


def format_code(code):
    c = "".join(ch for ch in (code or "").upper() if ch.isalnum())
    return "-".join(c[i:i + 4] for i in range(0, len(c), 4))


def clean_code(text):
    return "".join(ch for ch in (text or "").upper() if ch.isalnum())
