"""Reads the aircraft's sync list (CrewSC crew.cfg format, CockpitSync-like sections).

[SETUP]      MASTER_STATE_DATAREF / CONTROL_STATE_DATAREF
[TRIGGERS]   datarefs synced both ways when they change (switches, knobs, avionics inputs)
[SEND_BACK]  flight-control inputs sent by the pilot in control to the host
[CONTINUED]  authoritative host outputs streamed to the guests
[COMMANDS]   commands a guest forwards to the host (the guest does not run them itself)
[OVERRIDE]   override datarefs the host sets while a guest is flying
[SLOW]       host values refreshed every few seconds (fuel, payload, engine tuning)
[SMOOTH]     display only, not an entry list: CONTINUED needle values a guest glides to instead of stepping at the 10 Hz
             stream rate ("name[idx] = wrap", wrap 360 for heading cards, 0 / none for plain needles). Not part of
             the digest or the entry indices, so peers with and without it still sync the same entries.
"""
import hashlib
import re

SECTIONS = ("TRIGGERS", "SEND_BACK", "CONTINUED", "COMMANDS", "OVERRIDE", "SLOW")
_LINE = re.compile(r"^\s*([^\s=\[#;]+)(?:\[(\d+)\])?\s*(?:=\s*(\S+))?")


class Entry:
    __slots__ = ("i", "sec", "name", "idx", "default", "ref", "typ", "last", "dead", "tries")

    def __init__(self, i, sec, name, idx, default):
        self.i, self.sec, self.name, self.idx, self.default = i, sec, name, idx, default
        self.ref = None
        self.typ = 0
        self.last = None
        self.dead = False
        self.tries = 0

    @property
    def key(self):
        return self.name if self.idx is None else "%s[%d]" % (self.name, self.idx)


class SyncConfig:
    def __init__(self, path):
        self.path = path
        self.setup = {}
        self.sec = {s: [] for s in SECTIONS}
        self.all = []
        self.smooth = {}            # key -> wrap period (0 = none), see [SMOOTH]
        h = hashlib.sha1()
        cur = None
        seen = set()
        with open(path, "r", encoding="utf-8", errors="replace") as f:
            for raw in f:
                line = raw.split("#", 1)[0].strip()
                if not line:
                    continue
                if line.startswith("[") and line.endswith("]"):
                    cur = line[1:-1].strip().upper()
                    continue
                if cur == "SETUP":
                    if "=" in line:
                        k, v = line.split("=", 1)
                        self.setup[k.strip()] = v.strip()
                    continue
                if cur != "SMOOTH" and cur not in self.sec:
                    continue
                m = _LINE.match(line)
                if not m:
                    continue
                name, idx, val = m.group(1), m.group(2), m.group(3)
                idx = int(idx) if idx is not None else None
                if cur == "SMOOTH":
                    try:
                        wrap = float(val) if val is not None else 0.0
                    except ValueError:
                        wrap = 0.0
                    self.smooth[name if idx is None else "%s[%d]" % (name, idx)] = wrap
                    continue
                k = (cur, name, idx)
                if k in seen:
                    continue
                seen.add(k)
                try:
                    dv = float(val) if val is not None else 0.0
                except ValueError:
                    dv = 0.0
                e = Entry(len(self.all), cur, name, idx, dv)
                self.all.append(e)
                self.sec[cur].append(e)
                h.update(("%s|%s|%s\n" % k).encode())
        self.digest = h.hexdigest()[:12]

    @property
    def master_dref(self):
        return self.setup.get("MASTER_STATE_DATAREF", "tu154b2/crew/ismaster")

    @property
    def control_dref(self):
        return self.setup.get("CONTROL_STATE_DATAREF", "tu154b2/crew/hascontrol_1")

    def counts(self):
        return {s: len(v) for s, v in self.sec.items()}
