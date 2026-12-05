// Shared cockpit sync engine: C# port of the X-Plane plugin's tu154sc/engine.py (version 3.5) - same messages, rates,
// entry numbers and rules (PROTOCOL.md) - with the MSFS specifics of an earlier MSFS companion (SimConnect latency echo guard,
// non-finite guard, type guard, rotating re-assert). The HOST's simulator is authoritative; GUESTS follow its flight
// state, adopt its outputs, forward their command presses and stream their raw control inputs to the host.
using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;

namespace T154SC
{
    public class Engine
    {
        public const string VERSION = "3.5";              // wire format of the X-Plane plugin (pose / hello "ver")
        public const string BUILD = "m1.0";               // companion build (window / log only)
        public const string TYPE = "T154";                // aircraft type in hello meta / pose "ac" (X-Plane 3.5 sends none)
        public static readonly string[] CONTROLS = { "yoke", "thr" };
        static readonly Dictionary<string, string> CONTROL_NAMES = new Dictionary<string, string> { { "yoke", "YOKE" }, { "thr", "THROTTLES" } };

        const double FLUSH_DT = 0.05, CONT_DT = 0.10, CONT_FULL_DT = 5.0, SLOW_DT = 2.0, SLOW_FULL_DT = 30.0;
        const double FM_DT = 0.04, POSE_DT = 0.10, INP_DT = 1.0 / 30.0, INP_STALE = 1.0, TM_DT = 2.0;
        const double FULL_WAIT = 6.0, REQ_TIMEOUT = 20.0, ATOMIC_SETTLE = 0.06, CMD_MIN_HOLD = 0.12, SMOOTH_TAU = 0.08;
        const int REASSERT_N = 150;
        const double HAG_LO = 30.0, HAG_HI = 150.0;

        public readonly SyncList Cfg;
        public readonly ISim Sim;
        public Action<string> Log = s => { };
        public string Name = "Pilot";
        public int Appearance = 3;

        readonly Dictionary<string, List<Entry>> byKey = new Dictionary<string, List<Entry>>();
        readonly List<Entry> trig, trigScan, cont, slow, cmds, atomic, atomicMeta;

        // ---- session state (Reset())
        public ILink Net;
        public string Role;           // null / "host" / "guest"
        public int? MyId;
        public string Code, Token;
        public List<Dictionary<string, object>> Members = new List<Dictionary<string, object>>();
        public bool HostOnline, LinkUp, Synced;
        public Dictionary<string, int> Owners = new Dictionary<string, int>();
        public Dictionary<string, object> Fm; public double FmRx;
        public readonly Dictionary<int, KeyValuePair<Dictionary<string, object>, double>> Poses = new Dictionary<int, KeyValuePair<Dictionary<string, object>, double>>();
        public readonly Dictionary<int, string> Versions = new Dictionary<int, string>();
        public readonly List<Dictionary<string, object>> Requests = new List<Dictionary<string, object>>();   // incoming control requests
        readonly Dictionary<string, double> myReqs = new Dictionary<string, double>();
        readonly Dictionary<string, Tuple<List<object>, double, int>> inputs = new Dictionary<string, Tuple<List<object>, double, int>>();
        readonly Dictionary<int, object> hostOut = new Dictionary<int, object>();
        readonly Dictionary<int, double> smoothTgt = new Dictionary<int, double>();
        readonly Dictionary<int, double> fullWait = new Dictionary<int, double>();
        readonly HashSet<int> foreign = new HashSet<int>();
        readonly HashSet<string> injecting = new HashSet<string>();
        readonly Dictionary<int, HashSet<int>> held = new Dictionary<int, HashSet<int>>();   // host: guest id -> command entries held down
        readonly Dictionary<int, double> pressT = new Dictionary<int, double>();            // host: command entry -> time written 1
        readonly Dictionary<int, double> releaseAt = new Dictionary<int, double>();         // host: command entry -> time to write 0
        readonly List<KeyValuePair<Entry, double>> deferred = new List<KeyValuePair<Entry, double>>();   // atomic meta written after the slots
        Dictionary<string, object> pending = new Dictionary<string, object>();
        readonly Dictionary<string, double> T = new Dictionary<string, double>();
        object[] metaLast; double metaChangedAt = -1;
        int raPtr;
        public string Status = "offline", LastError;
        public readonly List<string> Events = new List<string>();
        public readonly Dictionary<string, long> Stats = new Dictionary<string, long>();
        FlightSample fmCur;
        bool fxLive;
        double aliveT; double aliveN;

        public Engine(SyncList cfg, ISim sim)
        {
            Cfg = cfg; Sim = sim;
            foreach (var e in cfg.All)
            {
                List<Entry> l;
                if (!byKey.TryGetValue(e.Key, out l)) byKey[e.Key] = l = new List<Entry>();
                l.Add(e);
            }
            trig = cfg.Sec["TRIGGERS"]; cont = cfg.Sec["CONTINUED"]; slow = cfg.Sec["SLOW"]; cmds = cfg.Sec["COMMANDS"];
            atomic = trig.Where(e => e.Atomic).ToList();
            atomicMeta = atomic.Where(e => e.AtomicMeta).ToList();
            trigScan = trig.Where(e => !e.Atomic).ToList();
            sim.Register(cfg.All.Where(e => e.Var != null && !e.Dead && e.Sec != "COMMANDS").Select(e => e.Var));
            sim.Register(cmds.Where(e => !e.Dead && e.Counter != null).Select(e => e.Counter));
            sim.Register(cmds.Where(e => !e.Dead && e.Var != null).Select(e => e.Var));
            sim.Register(ScVars.All);
            sim.Register(FmCodec.FxVars);
            Reset();
        }

        void Reset()
        {
            Net = null; Role = null; MyId = null; Code = null; Token = null;
            Members = new List<Dictionary<string, object>>();
            HostOnline = LinkUp = Synced = false;
            Owners = new Dictionary<string, int> { { "yoke", 1 }, { "thr", 1 } };
            Fm = null; fmCur = null; fxLive = false;
            Poses.Clear(); Versions.Clear(); Requests.Clear(); myReqs.Clear(); inputs.Clear(); hostOut.Clear(); smoothTgt.Clear();
            fullWait.Clear(); foreign.Clear(); deferred.Clear();
            pending = new Dictionary<string, object>();
            metaLast = null; metaChangedAt = -1;
            foreach (var k in new[] { "flush", "cont", "contfull", "slow", "slowfull", "fm", "pose", "tm", "req", "inp" }) T[k] = -1e9;
            Status = "offline"; LastError = null;
            foreach (var k in new[] { "tx", "rx", "full_sent", "full_rx", "cmd_tx", "cmd_rx" }) Stats[k] = 0;
        }

        public void Event(string text)
        {
            lock (Events)
            {
                Events.Add(DateTime.Now.ToString("HH:mm:ss ") + text);
                if (Events.Count > 200) Events.RemoveRange(0, Events.Count - 200);
            }
            Log("tu154sc: " + text);
        }

        // ------------------------------------------------------------------ session control
        public void Start(string role, ILink net, string code = null)
        {
            if (Role != null) Stop(true);
            Reset();
            Role = role; Net = net; Code = code;
            Status = "connecting";
            foreach (var e in Cfg.All) e.Last = null;
            SetRoleVars();
            if (role == "guest") Sim.SetGuestMode(true);
            Event((role == "host" ? "starting a" : "joining") + " session " + (code ?? ""));
            net.Start();
        }

        public string Stop(bool bye = true)
        {
            if (Net != null) Net.Close(bye);
            foreach (var g in CONTROLS) Sim.ReleaseInputs(g);
            injecting.Clear();
            if (Role == "host") ReleaseAllHeld(true);
            var role = Role;
            var err = LastError;
            if (role == "guest") Sim.SetGuestMode(false);
            Reset();
            LastError = err;
            SetRoleVars();
            return role;
        }

        public Dictionary<string, object> Hello()
        {
            var h = Json.Obj("t", "hello", "proto", 1, "role", Role, "name", Name,
                "meta", Json.Obj("acf", "Tu-154M MSFS", "cfg", Cfg.Digest, "ver", VERSION, "type", TYPE));
            if (Code != null) h["code"] = Code;
            if (Token != null) h["token"] = Token;
            return h;
        }

        bool Send(Dictionary<string, object> obj)
        {
            if (Net != null && Net.Send(obj)) { Stats["tx"]++; return true; }
            return false;
        }

        public bool Has(string what) { int o; return Role != null && MyId.HasValue && Owners.TryGetValue(what, out o) && o == MyId.Value; }

        Dictionary<string, object> Member(int id)
        {
            foreach (var m in Members) { var i = Json.I(m, "id"); if (i.HasValue && i.Value == id) return m; }
            return null;
        }

        public string NameOf(int id)
        {
            var m = Member(id);
            return m != null ? Json.S(m, "name") : (id == 1 ? "host" : "member " + id);
        }

        public bool Online(int id) { var m = Member(id); return m != null && Json.B(m, "online"); }

        readonly Dictionary<VarRef, double> roleOut = new Dictionary<VarRef, double>();

        void RoleVar(VarRef v, double x)
        {
            double o;
            if (roleOut.TryGetValue(v, out o) && o == x && Sim.Read(v) == x) return;
            roleOut[v] = x;
            Sim.Write(v, x);
        }

        /// <summary>Role datarefs as the X-Plane plugin writes them (flight_loop) + the companion status L:vars.</summary>
        void SetRoleVars()
        {
            bool yoke = Has("yoke"), thr = Has("thr");
            RoleVar(ScVars.ROLE, Role == "host" ? 2 : Role == "guest" ? 1 : 0);
            RoleVar(ScVars.CONTROL, Role == null ? 0 : yoke ? 2 : 1);
            RoleVar(ScVars.THRO_OTHER, Role != null && thr != yoke ? 1 : 0);
            RoleVar(ScVars.ACTIVE, Role != null ? 1 : 0);
            RoleVar(ScVars.YOKE, Role == null ? 0 : yoke ? 2 : 1);
            RoleVar(ScVars.THR, Role == null ? 0 : thr ? 2 : 1);
            RoleVar(ScVars.SYNCED, Role == "host" || Synced ? 1 : 0);
            RoleVar(ScVars.MEMBERS, Members.Count(m => Json.B(m, "online")));
            RoleVar(ScVars.REQUEST, Requests.Count > 0 ? 1 : 0);
            RoleVar(ScVars.CMD_FWD, Role == "guest" && LinkUp ? 1 : 0);
            RoleVar(ScVars.HOST_FX, fxLive ? 1 : 0);
            int st = Role == null ? (LastError != null ? 4 : 0) : !LinkUp || MyId == null ? 1 : Role == "guest" && !Synced ? 2 : 3;
            RoleVar(ScVars.STATUS, st);
        }

        // ------------------------------------------------------------------ values
        public static bool Changed(object a, object b)
        {
            if (b == null) return a != null;
            if (a == null) return false;
            if (a is string || b is string) return !Equals(a, b);
            double x = Convert.ToDouble(a), y = Convert.ToDouble(b);
            if (double.IsNaN(y) || double.IsInfinity(y)) return !(double.IsNaN(x) || double.IsInfinity(x));
            return Math.Abs(x - y) > 1e-5 * Math.Max(1.0, Math.Abs(y));
        }

        /// <summary>Wire value of an entry (X-Plane units), or null.</summary>
        object ReadE(Entry e)
        {
            if (e.Dead || e.Var == null || e.Sec == "COMMANDS") return null;
            var v = Sim.Read(e.Var);
            if (!v.HasValue || double.IsNaN(v.Value) || double.IsInfinity(v.Value)) return null;
            double w = v.Value * e.Var.XpScale;
            return Math.Abs(w) < 1e7 ? Math.Round(w, 6) : w;
        }

        void Apply(string idx, object v, bool deferMeta = false)
        {
            int i;
            if (!int.TryParse(idx, NumberStyles.Integer, CultureInfo.InvariantCulture, out i) || i < 0 || i >= Cfg.All.Count) return;
            var e = Cfg.All[i];
            if (e.Dead || e.Var == null || e.Sec == "COMMANDS") return;
            if (!(v is double) && !(v is bool)) return;          // strings / arrays: no MSFS variable can hold them
            double d = v is bool ? ((bool)v ? 1 : 0) : (double)v;
            if (double.IsNaN(d) || double.IsInfinity(d)) return;
            if (Role == "host" && e.Input) return;               // raw inputs only arrive as "inp" (engine.py input_keys)
            if (Role == "guest" && (e.Sec == "CONTINUED" || e.Sec == "SLOW"))
            {
                hostOut[e.I] = d;
                if (e.Smooth && e.Sec == "CONTINUED")          // the guest glides the needle to this target (Tick)
                {
                    bool first = !smoothTgt.ContainsKey(e.I);
                    smoothTgt[e.I] = d;
                    if (!first) { foreach (var o in byKey[e.Key]) o.Last = d; return; }
                }
            }
            if (!e.Var.Settable) return;
            if (deferMeta && e.AtomicMeta) { deferred.Add(new KeyValuePair<Entry, double>(e, d)); foreach (var o in byKey[e.Key]) o.Last = d; return; }
            Sim.Write(e.Var, d / (e.Var.XpScale == 0 ? 1 : e.Var.XpScale));
            var rb = ReadE(e) ?? (object)d;
            foreach (var o in byKey[e.Key]) o.Last = rb;
        }

        void ApplyAll(Dictionary<string, object> vals)
        {
            if (vals == null) return;
            bool hasAtomic = false;
            foreach (var kv in vals)
            {
                int i;
                if (int.TryParse(kv.Key, NumberStyles.Integer, CultureInfo.InvariantCulture, out i) && i >= 0 && i < Cfg.All.Count && Cfg.All[i].Atomic) { hasAtomic = true; break; }
            }
            // UNS snapshot (uns_sync.lua): slots first, the sequence / checksum meta one frame later, so the guest's
            // uns_sync never sees new meta with old slots (it would fail the checksum and wait for the next round)
            foreach (var kv in vals) Apply(kv.Key, kv.Value, hasAtomic);
        }

        Dictionary<string, object> Values(List<Entry> entries, bool onlyChanged)
        {
            var o = new Dictionary<string, object>();
            foreach (var e in entries)
            {
                var v = ReadE(e);
                if (v == null) continue;
                if (!onlyChanged || Changed(v, e.Last))
                {
                    o[e.I.ToString(CultureInfo.InvariantCulture)] = v;
                    foreach (var x in byKey[e.Key]) x.Last = v;
                }
            }
            return o;
        }

        void ScanAtomic(double now)
        {
            if (atomicMeta.Count == 0) return;
            var meta = atomicMeta.Select(e => ReadE(e)).ToArray();
            bool same = metaLast != null && meta.Length == metaLast.Length && !meta.Where((x, k) => Changed(x, metaLast[k]) || (x == null) != (metaLast[k] == null)).Any();
            if (!same)
            {
                bool first = metaLast == null;
                metaLast = meta;
                if (first) { foreach (var e in atomic) e.Last = ReadE(e); return; }   // priming: remember, send nothing
                if (metaChangedAt < 0) metaChangedAt = now;
            }
            // SimConnect delivers the slot chunks and the meta chunk of one frame as separate messages: read the whole
            // group a moment after the meta changed so it is one consistent snapshot
            if (metaChangedAt < 0 || now - metaChangedAt < ATOMIC_SETTLE) return;
            metaChangedAt = -1;
            var o = new Dictionary<string, object>();
            foreach (var e in atomic)
            {
                var v = ReadE(e);
                if (v != null && Changed(v, e.Last))
                {
                    if (!(Role == "guest" && e.Input)) o[e.I.ToString(CultureInfo.InvariantCulture)] = v;
                    foreach (var x in byKey[e.Key]) x.Last = v;
                }
            }
            metaLast = atomicMeta.Select(e => ReadE(e)).ToArray();
            if (o.Count > 0 && (Role == "host" || Synced)) Send(Json.Obj("t", "dr", "v", o));
        }

        void ScanTrig(double now)
        {
            ScanAtomic(now);
            foreach (var e in trigScan)
            {
                var v = ReadE(e);
                if (v != null && Changed(v, e.Last))
                {
                    if (e.Last != null && !(Role == "guest" && e.Input)) pending[e.I.ToString(CultureInfo.InvariantCulture)] = v;   // first read only primes
                    foreach (var o in byKey[e.Key]) o.Last = v;
                }
            }
        }

        void Prime()
        {
            foreach (var e in Cfg.All) if (e.Sec != "COMMANDS") e.Last = ReadE(e);
            metaLast = null;
        }

        // ------------------------------------------------------------------ frame
        public void Tick(double now, double dt)
        {
            T["now"] = now;
            if (now - aliveT >= 1.0) { aliveT = now; aliveN = (aliveN + 1) % 1e6; Sim.Write(ScVars.ALIVE, aliveN); }
            PollUi();
            if (Role == null || Net == null) { SetRoleVars(); return; }
            // UNS meta held back from the previous tick: written now, one frame after its slots
            if (deferred.Count > 0)
            {
                foreach (var kv in deferred) Sim.Write(kv.Key.Var, kv.Value / (kv.Key.Var.XpScale == 0 ? 1 : kv.Key.Var.XpScale));
                deferred.Clear();
            }
            foreach (var m in Net.Poll())
            {
                if (Role == null) break;
                Stats["rx"]++;
                try { OnMsg(m, now); }
                catch (Exception ex) { Log("tu154sc: message " + Json.S(m, "t") + " failed: " + ex.Message); }
            }
            if (Role == null) { SetRoleVars(); return; }
            var tnow = now;
            Requests.RemoveAll(r => tnow - (double)r["rt"] > REQ_TIMEOUT || !Has((string)r["what"]));
            foreach (var what in myReqs.Keys.ToList())
                if (Has(what) || tnow - myReqs[what] > REQ_TIMEOUT)
                {
                    if (!Has(what)) Event("no answer to the " + CONTROL_NAMES[what] + " request");
                    myReqs.Remove(what);
                }
            if (Role == "guest") { ApplyFm(now, dt); GlideSmooth(dt); }
            if (Role == "host") ServiceReleases(now);
            SetRoleVars();
            if (!LinkUp) return;
            ScanTrig(now);
            ScanCommands();
            if (pending.Count > 0 && now - T["flush"] >= FLUSH_DT)
            {
                T["flush"] = now;
                if (Role == "host" || Synced) Send(Json.Obj("t", "dr", "v", pending));
                pending = new Dictionary<string, object>();
            }
            if (now - T["pose"] >= POSE_DT)
            {
                T["pose"] = now;
                Send(Json.Obj("t", "pose", "p", Pose()));
            }
            if (Role == "host") HostTick(now); else GuestTick(now);
        }

        Dictionary<string, object> Pose()
        {
            // eye point relative to the CG in X-Plane aircraft coordinates (memory shared-cockpit-plugin: captain / FO
            // seats -0.50 / +0.50, 0.43, -22.36): host left seat, guest right seat. An X-Plane peer shows the figure there.
            double x = Role == "guest" ? 0.50 : -0.50;
            return Json.Obj("x", x, "y", 0.43, "z", -22.36, "h", 0.0, "p", 0.0, "n", Name, "a", Appearance % 4,
                "v", VERSION, "c", new List<object> { 0.16, 0.66, 0.93 }, "t", 0, "dh", "", "ac", TYPE);
        }

        void HostTick(double now)
        {
            if (fullWait.Count > 0) CheckFullWait(now);
            if (now - T["fm"] >= FM_DT) { T["fm"] = now; var fm = FmCodec.Build(Sim.GetFlight()); if (fm != null) Send(Json.Obj("t", "fm", "s", fm)); }
            if (now - T["cont"] >= CONT_DT)
            {
                T["cont"] = now;
                bool full = now - T["contfull"] >= CONT_FULL_DT;
                if (full) T["contfull"] = now;
                var v = Values(cont, !full);
                if (v.Count > 0) Send(Json.Obj("t", "cv", "v", v));
            }
            if (now - T["slow"] >= SLOW_DT)
            {
                T["slow"] = now;
                bool full = now - T["slowfull"] >= SLOW_FULL_DT;
                if (full) T["slowfull"] = now;
                var v = Values(slow, !full);
                if (v.Count > 0) Send(Json.Obj("t", "sv", "v", v));
            }
            if (now - T["tm"] >= TM_DT) { T["tm"] = now; Send(Json.Obj("t", "tm", "s", TimeObj())); }
            foreach (var g in CONTROLS)
            {
                var v = RemoteInputs(g, now);
                if (v != null) { Sim.InjectInputs(g, v); injecting.Add(g); }
                else if (injecting.Remove(g)) Sim.ReleaseInputs(g);
            }
        }

        Dictionary<string, object> TimeObj() { return Json.Obj("z", Math.Round(Sim.ZuluSec, 3), "d", Sim.DayOfYear); }

        void GuestTick(double now)
        {
            if (!Synced && HostOnline && now - T["req"] > 6.0) { T["req"] = now; Send(Json.Obj("t", "req_full")); }
            if (Synced && hostOut.Count > 0)
            {
                // host outputs a guest-side module overwrote between two host changes are written back (rotating); the
                // HOST wasm should hold them itself on a guest (requests_HOST.md: guest-side override), this is the net
                var keys = hostOut.Keys.ToList();
                int p = raPtr % keys.Count;
                foreach (var k in keys.Skip(p).Take(REASSERT_N))
                {
                    var e = Cfg.All[k];
                    if (e.Dead || e.Var == null || !e.Var.Settable || e.Smooth) continue;
                    var hv = hostOut[k];
                    if (Changed(ReadE(e), hv)) Sim.Write(e.Var, Convert.ToDouble(hv) / e.Var.XpScale);
                }
                raPtr = p + REASSERT_N;
            }
            if (now - T["inp"] >= INP_DT)
            {
                T["inp"] = now;
                foreach (var g in CONTROLS)
                    if (Has(g))
                    {
                        var v = Sim.ReadInputs(g);
                        if (v != null) Send(Json.Obj("t", "inp", "g", g, "v", v, "oh", 1));
                    }
            }
        }

        /// <summary>Guest [SMOOTH] needles: glide to the 10 Hz host values (tau 0.08 s, heading cards the short way).</summary>
        void GlideSmooth(double dt)
        {
            if (smoothTgt.Count == 0) return;
            double k = Math.Min(1.0, Math.Max(0, dt) / SMOOTH_TAU);
            foreach (var kv in smoothTgt)
            {
                var e = Cfg.All[kv.Key];
                var cur = Sim.Read(e.Var);
                double tgt = kv.Value, c = cur ?? tgt, n;
                if (e.Wrap > 0)
                {
                    double d = ((tgt - c) % e.Wrap + e.Wrap * 1.5) % e.Wrap - e.Wrap * 0.5;
                    n = ((c + d * k) % e.Wrap + e.Wrap) % e.Wrap;
                    if (Math.Abs(d) < 1e-4) continue;
                }
                else
                {
                    if (Math.Abs(tgt - c) <= 1e-6 * Math.Max(1, Math.Abs(tgt))) continue;
                    n = c + (tgt - c) * k;
                    if (Math.Abs(tgt - n) < 1e-5 * Math.Max(1, Math.Abs(tgt))) n = tgt;
                }
                Sim.Write(e.Var, n / e.Var.XpScale);
            }
        }

        public List<object> RemoteInputs(string group, double now)
        {
            if (Role != "host" || Has(group)) return null;
            Tuple<List<object>, double, int> v;
            if (!inputs.TryGetValue(group, out v) || v.Item3 != Owners[group]) return null;
            if (now - v.Item2 > INP_STALE) return null;          // watchdog: stale -> release this PC's hardware
            return v.Item1;
        }

        // ------------------------------------------------------------------ commands
        /// <summary>Guest: the HOST counts sync-list command presses it did not run (L:T154CQ_*: +1 at begin, +1 at end;
        /// odd = held). Each step becomes a "cmd" for the host (engine.py on_local_command).</summary>
        void ScanCommands()
        {
            foreach (var e in cmds)
            {
                if (e.Dead || e.Counter == null) continue;
                var r = Sim.Read(e.Counter);
                if (!r.HasValue) continue;
                long c = (long)Math.Round(r.Value);
                if (!(e.Last is long) || Role != "guest" || c < (long)e.Last || c - (long)e.Last > 64) { e.Last = c; continue; }
                long last = (long)e.Last;
                for (long s = last + 1; s <= c; s++)
                {
                    int phase = (s % 2 == 1) ? 0 : 2;
                    Send(Json.Obj("t", "cmd", "i", e.I, "p", phase, "oh", 1));
                    Stats["cmd_tx"]++;
                }
                e.Last = c;
            }
        }

        void HostCmd(int gid, int? idx, int phase)
        {
            if (!idx.HasValue || idx.Value < 0 || idx.Value >= Cfg.All.Count) return;
            var e = Cfg.All[idx.Value];
            if (e.Sec != "COMMANDS" || e.Dead || e.Var == null) return;
            Stats["cmd_rx"]++;
            HashSet<int> h;
            if (!held.TryGetValue(gid, out h)) held[gid] = h = new HashSet<int>();
            double now = T.ContainsKey("now") ? T["now"] : 0;
            if (phase == 0)
            {
                if (h.Contains(e.I)) CmdUp(e, now, true);
                releaseAt.Remove(e.I);
                Sim.Write(e.Var, 1);                         // HOST fires begin (and continue while held) on the edge
                pressT[e.I] = now;
                h.Add(e.I);
            }
            else if (phase == 2 && h.Remove(e.I)) CmdUp(e, now, false);
        }

        void CmdUp(Entry e, double now, bool immediate)
        {
            double t0;
            double at = pressT.TryGetValue(e.I, out t0) ? t0 + CMD_MIN_HOLD : now;   // a click must stay 1 for a frame or two
            if (immediate || at <= now) { Sim.Write(e.Var, 0); releaseAt.Remove(e.I); }
            else releaseAt[e.I] = at;
        }

        void ServiceReleases(double now)
        {
            if (releaseAt.Count == 0) return;
            foreach (var kv in releaseAt.ToList())
                if (kv.Value <= now) { Sim.Write(Cfg.All[kv.Key].Var, 0); releaseAt.Remove(kv.Key); }
        }

        void ReleaseHeld(int gid)
        {
            HashSet<int> h;
            if (!held.TryGetValue(gid, out h)) return;
            held.Remove(gid);
            foreach (var i in h) CmdUp(Cfg.All[i], T.ContainsKey("now") ? T["now"] : 0, false);
        }

        void ReleaseAllHeld(bool immediate)
        {
            foreach (var gid in held.Keys.ToList()) ReleaseHeld(gid);
            if (immediate) { foreach (var kv in releaseAt.ToList()) Sim.Write(Cfg.All[kv.Key].Var, 0); releaseAt.Clear(); }
        }

        // ------------------------------------------------------------------ in-sim buttons (L:T154X_tu154sc_ui)
        void PollUi()
        {
            var r = Sim.Read(ScVars.UI_CMD);
            if (!r.HasValue || r.Value == 0) return;
            int c = (int)Math.Round(r.Value);
            Sim.Write(ScVars.UI_CMD, 0);
            switch (c)
            {
                case 1: Request("yoke"); break;
                case 2: Request("thr"); break;
                case 3: case 4: { var q = Requests.FirstOrDefault(); if (q != null) Answer(q, c == 3); break; }
                case 5: Force("yoke"); Force("thr"); break;
                case 6: if (Role != null) Stop(true); break;
            }
        }

        // ------------------------------------------------------------------ guest flight following
        void ApplyFm(double now, double dt)
        {
            if (Fm == null) return;
            bool live = LinkUp && HostOnline;
            double ext = live ? Math.Min(Math.Max(now - FmRx, 0), 1.0) : 0;
            var tgt = FmCodec.Parse(Fm);
            if (tgt == null) return;
            // host connection lost: hold the aircraft where it is (velocities / rates zero, no dead reckoning)
            if (!live)
            {
                if (fmCur != null)
                {
                    fmCur.VE = fmCur.VU = fmCur.VN = 0; fmCur.P = fmCur.Q = fmCur.R = 0;
                    Sim.SetFlight(fmCur);
                    fxLive = false;
                    return;
                }
                tgt.VE = tgt.VU = tgt.VN = 0; tgt.P = tgt.Q = tgt.R = 0;
            }
            const double RE = 6378137.0;
            tgt.Lat += tgt.VN * ext / RE * 180 / Math.PI;
            tgt.Lon += tgt.VE * ext / (RE * Math.Cos(tgt.Lat * Math.PI / 180)) * 180 / Math.PI;
            tgt.AltM += tgt.VU * ext;
            double hag;
            // v3.5 "hag": near the ground the guest sits on ITS terrain + the host's height above the host's terrain
            if (Fm.ContainsKey("hag") && Fm["hag"] is double && (hag = (double)Fm["hag"]) < HAG_HI)
            {
                var me = Sim.GetFlight();
                if (me != null && !double.IsNaN(me.GroundAltM))
                {
                    double w = hag <= HAG_LO ? 1.0 : (HAG_HI - hag) / (HAG_HI - HAG_LO);
                    tgt.AltM = w * (me.GroundAltM + hag) + (1 - w) * tgt.AltM;
                }
            }
            var cur = fmCur;
            if (cur == null || DistM(cur, tgt) > 300) cur = tgt.Clone();
            else
            {
                double k = Math.Min(1.0, dt * 12.0);
                cur.Lat += (tgt.Lat - cur.Lat) * k;
                cur.Lon += (tgt.Lon - cur.Lon) * k;
                cur.AltM += (tgt.AltM - cur.AltM) * k;
                cur.Hdg = ((cur.Hdg + Wrap180(tgt.Hdg - cur.Hdg) * k) % 360 + 360) % 360;
                cur.Pitch += Wrap180(tgt.Pitch - cur.Pitch) * k;
                cur.Bank += Wrap180(tgt.Bank - cur.Bank) * k;
                cur.VE = tgt.VE; cur.VU = tgt.VU; cur.VN = tgt.VN; cur.P = tgt.P; cur.Q = tgt.Q; cur.R = tgt.R;
                cur.X = tgt.X;
            }
            fmCur = cur;
            Sim.SetFlight(cur);
            if (live) { FmCodec.WriteAirData(Sim, Fm); fxLive = Json.L(Fm, "x") != null; }
        }

        static double Wrap180(double d) { return ((d + 540.0) % 360.0 + 360.0) % 360.0 - 180.0; }

        static double DistM(FlightSample a, FlightSample b)
        {
            double dn = (a.Lat - b.Lat) * 111320, de = (a.Lon - b.Lon) * 111320 * Math.Cos(a.Lat * Math.PI / 180);
            return Math.Abs(dn) + Math.Abs(de) + Math.Abs(a.AltM - b.AltM);
        }

        // ------------------------------------------------------------------ messages
        void OnMsg(Dictionary<string, object> m, double now)
        {
            var t = Json.S(m, "t");
            int? f = Json.I(m, "f");
            int? to = Json.I(m, "to");
            if (to.HasValue && MyId.HasValue && to.Value != MyId.Value && t != "need_full") return;
            switch (t)
            {
                case "_link":
                    LinkUp = Json.B(m, "up");
                    if (LinkUp) { Status = "connected"; Event("connected to the server"); }
                    else
                    {
                        Status = "reconnecting (" + Json.S(m, "why") + ")";
                        Event("link lost: " + Json.S(m, "why"));
                        if (Role == "guest") Synced = false;
                        if (Net != null && Net.Fatal != null)
                        {
                            LastError = Net.Fatal;
                            Stop(false);
                            Status = "error: " + LastError;
                        }
                    }
                    return;
                case "error":
                    LastError = Json.S(m, "msg");
                    return;
                case "welcome":
                    OnWelcome(m, now);
                    return;
                case "members":
                    OnMembers(m);
                    return;
                case "host":
                    HostOnline = Json.B(m, "online");
                    Synced = false;
                    T["req"] = now;
                    Event(HostOnline ? "host is back" : "host connection lost, holding position");
                    return;
                case "closed":
                    LastError = Json.S(m, "msg") ?? "session closed";
                    Stop(false);
                    Status = "closed: " + LastError;
                    return;
                case "pose":
                    if (f.HasValue && f != MyId)
                    {
                        var p = Json.O(m, "p") ?? new Dictionary<string, object>();
                        Poses[f.Value] = new KeyValuePair<Dictionary<string, object>, double>(p, now);
                        var v = Json.S(p, "v") ?? "old";
                        string ov;
                        if (!Versions.TryGetValue(f.Value, out ov) || ov != v)
                        {
                            Versions[f.Value] = v;
                            if (v != VERSION) Event("WARNING: " + NameOf(f.Value) + " runs plugin version " + v + " (this companion speaks " + VERSION + ")");
                        }
                    }
                    return;
                case "dsg": case "wx": case "cme":
                    return;                     // painted avatars / X-Plane weather / click echo: not used in MSFS
                case "dr":
                    ApplyAll(Json.O(m, "v"));
                    return;
                case "ctl":
                    foreach (var w in CONTROLS)
                    {
                        var nv = Json.I(m, w);
                        if (nv.HasValue && nv.Value != Owners[w])
                            Event((MyId == nv ? "you" : NameOf(nv.Value)) + " now have the " + CONTROL_NAMES[w]);
                        if (nv.HasValue) Owners[w] = nv.Value;
                    }
                    return;
                case "ctl_req":
                    {
                        var what = Json.S(m, "what");
                        if (what != null && CONTROL_NAMES.ContainsKey(what) && Has(what) && f.HasValue)
                        {
                            Requests.RemoveAll(r => (int)r["from"] == f.Value && (string)r["what"] == what);
                            Requests.Add(Json.Obj("from", f.Value, "name", Json.S(m, "name") ?? NameOf(f.Value), "what", what, "rt", now));
                            Event((Json.S(m, "name") ?? NameOf(f.Value)) + " asks for the " + CONTROL_NAMES[what]);
                        }
                        return;
                    }
                case "ctl_deny":
                    {
                        var what = Json.S(m, "what") ?? "";
                        myReqs.Remove(what);
                        Event(NameOf(f ?? 0) + " keeps the " + (CONTROL_NAMES.ContainsKey(what) ? CONTROL_NAMES[what] : what));
                        return;
                    }
            }
            if (Role == "host")
            {
                switch (t)
                {
                    case "need_full": if (to.HasValue) WantFull(to.Value, now); break;
                    case "cmd": HostCmd(f ?? 0, Json.I(m, "i"), Json.I(m, "p") ?? 0); break;
                    case "inp":
                        {
                            var g = Json.S(m, "g");
                            var v = Json.L(m, "v");
                            if (g != null && Owners.ContainsKey(g) && f == Owners[g] && v != null)
                                inputs[g] = Tuple.Create(v, now, f.Value);
                            break;
                        }
                    case "ctl_give":
                        {
                            var what = Json.S(m, "what");
                            var nw = Json.I(m, "new");
                            if (what != null && Owners.ContainsKey(what) && Owners[what] == f && nw.HasValue && (nw == MyId || Online(nw.Value)))
                                SetOwner(what, nw.Value);
                            break;
                        }
                    case "ctl_set":
                        {
                            var what = Json.S(m, "what");
                            if (what != null && Owners.ContainsKey(what) && !Online(Owners[what]) && f.HasValue) SetOwner(what, f.Value);
                            break;
                        }
                }
                return;
            }
            // guest only
            switch (t)
            {
                case "full":
                    pending = new Dictionary<string, object>();       // local changes made before the snapshot are stale
                    foreach (var sec in new[] { "trig", "cont", "slow" }) ApplyAll(Json.O(m, sec));
                    foreach (var w in CONTROLS) Owners[w] = Json.I(m, w) ?? 1;
                    if (Json.O(m, "fm") != null) { Fm = Json.O(m, "fm"); FmRx = now; }
                    if (Json.O(m, "tm") != null) SetTime(Json.O(m, "tm"));
                    Synced = true;
                    Stats["full_rx"]++;
                    Event("aircraft state received (" + new[] { "trig", "cont", "slow" }.Sum(s => (Json.O(m, s) ?? new Dictionary<string, object>()).Count) + " values)");
                    break;
                case "cv": case "sv":
                    ApplyAll(Json.O(m, "v"));
                    break;
                case "fm": Fm = Json.O(m, "s"); FmRx = now; break;
                case "tm": SetTime(Json.O(m, "s")); break;
            }
        }

        void OnWelcome(Dictionary<string, object> m, double now)
        {
            MyId = Json.I(m, "id"); Code = Json.S(m, "code"); Token = Json.S(m, "token");
            var meta = Json.O(m, "meta") ?? new Dictionary<string, object>();
            if (Role == "guest")
            {
                // type guard: the relay may be shared with another aircraft's shared cockpit (it sends its own type);
                // the X-Plane Tu-154 plugin 3.5 sends no type at all
                var ht = Json.S(meta, "type");
                if (ht != null && ht != TYPE)
                {
                    LastError = "this code belongs to a " + ht + " session, not a Tu-154 one";
                    Event(LastError);
                    Stop(true);
                    Status = "error: " + LastError;
                    return;
                }
                HostOnline = Json.B(m, "host_online");
                Synced = false;
                T["req"] = now;
                if (Json.S(meta, "cfg") != null && Json.S(meta, "cfg") != Cfg.Digest)
                {
                    LastError = "sync list differs from the host's (" + Json.S(meta, "cfg") + " vs " + Cfg.Digest + "): both PCs need the same sync.cfg / sc_map.csv";
                    Event(LastError);
                }
                if (Json.S(meta, "ver") != null && Json.S(meta, "ver") != VERSION)
                    Event("WARNING: host runs plugin version " + Json.S(meta, "ver") + " (this companion speaks " + VERSION + ")");
            }
            else
            {
                HostOnline = true;
                Prime();
                foreach (var w in CONTROLS) if (Owners[w] == 1) Owners[w] = MyId ?? 1;
            }
            Status = "in session";
            Event((Json.B(m, "resumed") ? "resumed" : "in") + " session " + Code + " as member " + MyId);
        }

        void OnMembers(Dictionary<string, object> m)
        {
            var old = new HashSet<int>(Members.Where(x => Json.B(x, "online")).Select(x => Json.I(x, "id") ?? 0));
            Members = (Json.L(m, "members") ?? new List<object>()).OfType<Dictionary<string, object>>().ToList();
            HostOnline = Json.B(m, "host_online");
            var online = new HashSet<int>(Members.Where(x => Json.B(x, "online")).Select(x => Json.I(x, "id") ?? 0));
            foreach (var pid in online.Except(old)) if (pid != MyId) Event(NameOf(pid) + " is online");
            foreach (var pid in old.Except(online)) Event(NameOf(pid) + " went offline");
            foreach (var pid in Poses.Keys.ToList()) if (!online.Contains(pid)) Poses.Remove(pid);
            if (Role == "host")
            {
                foreach (var gid in held.Keys.ToList()) if (!online.Contains(gid)) ReleaseHeld(gid);
                foreach (var w in CONTROLS)
                    if (Owners[w] != MyId && !online.Contains(Owners[w])) SetOwner(w, MyId ?? 1);
            }
        }

        void SetTime(Dictionary<string, object> s)
        {
            if (s == null) return;
            var z = Json.D(s, "z"); var d = Json.I(s, "d");
            if (z.HasValue) Sim.SetTime(z.Value, d ?? -1);
        }

        /// <summary>Aircraft type of a member from its pose: null = no pose yet, "T154" for an X-Plane Tu-154 (no "ac").</summary>
        string MemberType(int mid)
        {
            KeyValuePair<Dictionary<string, object>, double> p;
            if (!Poses.TryGetValue(mid, out p)) return null;
            return Json.S(p.Key, "ac") ?? TYPE;
        }

        void WantFull(int to, double now)
        {
            var typ = MemberType(to);
            if (typ == TYPE) { fullWait.Remove(to); SendFull(to); }
            else if (typ != null)
            {
                fullWait.Remove(to);
                if (foreign.Add(to)) Event("WARNING: " + NameOf(to) + " runs another aircraft (" + typ + ") - no snapshot sent");
            }
            else if (!fullWait.ContainsKey(to)) fullWait[to] = now;
        }

        void CheckFullWait(double now)
        {
            foreach (var kv in fullWait.ToList())
            {
                if (!Online(kv.Key)) { fullWait.Remove(kv.Key); continue; }
                if (MemberType(kv.Key) != null || now - kv.Value > FULL_WAIT)
                {
                    fullWait.Remove(kv.Key);
                    var mt = MemberType(kv.Key);
                    if (mt == null || mt == TYPE) SendFull(kv.Key); else WantFull(kv.Key, now);
                }
            }
        }

        void SendFull(int to)
        {
            pending = new Dictionary<string, object>();
            var snap = Json.Obj("t", "full", "to", to,
                "trig", Values(trig, false), "cont", Values(cont, false), "slow", Values(slow, false),
                "fm", FmCodec.Build(Sim.GetFlight()), "tm", TimeObj(), "wx", null);
            foreach (var w in CONTROLS) snap[w] = Owners[w];
            Send(snap);
            Stats["full_sent"]++;
            Event("aircraft state sent to " + NameOf(to));
        }

        // ------------------------------------------------------------------ control hand-over
        void SetOwner(string what, int mid)
        {
            inputs.Remove(what);
            if (Owners[what] != mid) Event((mid == MyId ? "you" : NameOf(mid)) + " now have the " + CONTROL_NAMES[what]);
            Owners[what] = mid;
            Requests.RemoveAll(r => (string)r["what"] == what);
            var msg = Json.Obj("t", "ctl");
            foreach (var w in CONTROLS) msg[w] = Owners[w];
            Send(msg);
        }

        public void Request(string what)
        {
            if (Role == null || !Owners.ContainsKey(what) || Has(what)) return;
            int holder = Owners[what];
            if (!Online(holder))
            {
                if (Role == "host") SetOwner(what, MyId ?? 1);
                else Send(Json.Obj("t", "ctl_set", "what", what, "oh", 1));
                return;
            }
            var msg = Json.Obj("t", "ctl_req", "what", what, "name", Name, "to", holder);
            if (Role == "guest" && holder == 1) msg["oh"] = 1;
            Send(msg);
            myReqs[what] = T.ContainsKey("now") ? T["now"] : 0;
            Event("asked " + NameOf(holder) + " for the " + CONTROL_NAMES[what]);
        }

        public void Answer(Dictionary<string, object> req, bool give)
        {
            Requests.Remove(req);
            var what = (string)req["what"]; int to = (int)req["from"];
            if (!Has(what)) return;
            if (!give)
            {
                var msg = Json.Obj("t", "ctl_deny", "what", what, "to", to);
                if (Role == "guest" && to == 1) msg["oh"] = 1;
                Send(msg);
                Event("kept the " + CONTROL_NAMES[what]);
                return;
            }
            if (Role == "host") SetOwner(what, to);
            else Send(Json.Obj("t", "ctl_give", "what", what, "new", to, "oh", 1));
        }

        public void Force(string what) { if (Role == "host" && Owners.ContainsKey(what)) SetOwner(what, MyId ?? 1); }

        public Dictionary<string, object> Summary()
        {
            return Json.Obj("role", Role, "code", Code, "status", Status, "host_online", HostOnline, "synced", Synced,
                "me", MyId, "yoke", Owners["yoke"], "thr", Owners["thr"], "error", LastError,
                "rtt", Net == null || !Net.Rtt.HasValue ? null : (object)(int)(Net.Rtt.Value * 1000),
                "digest", Cfg.Digest, "bound", Cfg.Bound, "entries", Cfg.All.Count,
                "cmd_tx", Stats["cmd_tx"], "cmd_rx", Stats["cmd_rx"]);
        }

        public static string FormatCode(string code)
        {
            var c = CleanCode(code);
            var parts = new List<string>();
            for (int i = 0; i < c.Length; i += 4) parts.Add(c.Substring(i, Math.Min(4, c.Length - i)));
            return string.Join("-", parts);
        }

        public static string CleanCode(string t) { return new string((t ?? "").ToUpperInvariant().Where(char.IsLetterOrDigit).ToArray()); }
    }
}
