// Offline tests of the Tu-154M shared-cockpit companion. Everything runs on the REAL sync list (sc\sync.cfg = the
// X-Plane plugin's, sc\sc_map.csv) and the mock simulator:
//   unit     wire / sync list (digest == the X-Plane cfg.py's)
//   msfs     two companions (host + guest) against MockRelay (in-process copy of server.py): snapshot, deltas, roles,
//            commands, UNS atomic group, needle smoothing, control hand-over + inputs, reconnect, host loss, guards
//   mixed    the REAL relay script (server.py) + the REAL X-Plane engine (tests\xp_peer.py, tu154sc 3.5) against a
//            companion, both directions (needs PythonHost's python.exe or T154SC_PYTHON)
// Exit code = number of failed checks.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Net;
using System.Net.Sockets;
using System.Threading;

namespace T154SC.Tests
{
    public static class Program
    {
        static int pass, fail;
        static readonly List<string> failures = new List<string>();
        static readonly string Here = Path.GetFullPath(Path.Combine(AppDomain.CurrentDomain.BaseDirectory, ".."));   // sc\tests
        static readonly string Sc = Path.GetFullPath(Path.Combine(Here, ".."));
        static bool verbose;

        // entries used below (sc_map.csv)
        const string FISH1 = "L:T154_checklist_fishka_1", FISH2 = "L:T154_checklist_fishka_2";       // TRIGGERS 1, 2
        const string BRAKE_L = "L:T154_controlls_brake_L";                                              // CONTINUED
        const string BRAKE_P = "L:T154_gauges_console_gear_brake_press_L";                               // CONTINUED [SMOOTH]
        const string FUEL0 = "L:T154S_flightmodel_weight_m_fuel_0";                                     // SLOW sim mirror
        const string THRO0 = "L:T154_SC_engine_ENGN_thro_0";                                            // TRIGGERS input copy
        const string CMD_KEY = "tu154b2/custom/uns/simbrief_uplink";
        const string CMD = "L:T154C_tu154b2_custom_uns_simbrief_uplink", CMDQ = "L:T154CQ_tu154b2_custom_uns_simbrief_uplink";
        const string SEQ = "L:T154_uns_sync_seq", SUM = "L:T154_uns_sync_sum";
        static string Slot(int i) { return "L:T154_uns_sync_" + i.ToString("0000"); }
        static readonly string IAS = FmCodec.SimMirror("sim/flightmodel/position/indicated_airspeed");

        static void Check(bool ok, string what)
        {
            if (ok) { pass++; Console.WriteLine("  PASS " + what); }
            else { fail++; failures.Add(what); Console.WriteLine("  FAIL " + what); }
        }

        static Options Opt(string server)
        {
            return new Options
            {
                Server = server, Name = "T", CfgPath = Path.Combine(Sc, "sync.cfg"), MapCsv = Path.Combine(Sc, "sc_map.csv"),
                NativeCsv = Path.Combine(Sc, "native_sync.csv"), InputsCsv = Path.Combine(Sc, "inputs.csv"), Mock = true,
            };
        }

        class Rig
        {
            public readonly List<Companion> C = new List<Companion>();
            readonly Stopwatch sw = Stopwatch.StartNew();
            double last;
            public List<Action> Extra = new List<Action>();

            public Companion Add(Options o, string label)
            {
                var c = new Companion(o, new MockSim { Label = label }, s => { if (verbose) Console.WriteLine("    [" + label + "] " + s); });
                c.Eng.Name = label;
                C.Add(c);
                return c;
            }

            public void Run(double seconds) { Until(() => false, seconds); }

            public bool Until(Func<bool> cond, double timeout)
            {
                var end = sw.Elapsed.TotalSeconds + timeout;
                while (sw.Elapsed.TotalSeconds < end)
                {
                    double now = sw.Elapsed.TotalSeconds, dt = Math.Max(0.001, now - last);
                    last = now;
                    foreach (var c in C) { ((MockSim)c.Sim).Step(dt); c.Step(now, dt); }
                    foreach (var a in Extra.ToList()) a();
                    if (cond()) return true;
                    Thread.Sleep(10);
                }
                return cond();
            }

            public void Dispose() { foreach (var c in C) c.Eng.Stop(true); C.Clear(); }
        }

        static MockSim M(Companion c) { return (MockSim)c.Sim; }

        static VarRef V(Companion c, string n)
        {
            foreach (var e in c.Cfg.All)
            {
                if (e.Var != null && string.Equals(e.Var.Name, n, StringComparison.OrdinalIgnoreCase)) return e.Var;
                if (e.Counter != null && string.Equals(e.Counter.Name, n, StringComparison.OrdinalIgnoreCase)) return e.Counter;
            }
            return ScVars.All.Concat(FmCodec.FxVars).FirstOrDefault(v => string.Equals(v.Name, n, StringComparison.OrdinalIgnoreCase));
        }

        static double? L(Companion c, string n) { var v = V(c, n); return v == null ? null : c.Sim.Read(v); }
        static bool Near(double? a, double b, double tol = 1e-6) { return a.HasValue && Math.Abs(a.Value - b) <= tol; }

        public static int Main(string[] args)
        {
            verbose = args.Contains("-v");
            Console.WriteLine("Tu-154M SC companion offline tests (" + Sc + ")");
            var only = args.FirstOrDefault(a => !a.StartsWith("-"));
            var tests = new List<KeyValuePair<string, Action>>
            {
                Kv("wire", TestWire), Kv("synclist", TestSyncList), Kv("session", TestSession), Kv("commands", TestCommands),
                Kv("atomic", TestAtomic), Kv("smooth", TestSmooth), Kv("control", TestControl), Kv("reconnect", TestReconnect),
                Kv("guards", TestGuards), Kv("mixed", TestMixed),
            };
            foreach (var t in tests)
            {
                if (only != null && t.Key != only) continue;
                Console.WriteLine("[" + t.Key + "]");
                try { t.Value(); }
                catch (Exception ex) { Check(false, t.Key + " crashed: " + ex); }
            }
            Console.WriteLine(string.Format("{0} passed, {1} failed", pass, fail));
            foreach (var f in failures) Console.WriteLine("  failed: " + f);
            return fail;
        }

        static KeyValuePair<string, Action> Kv(string k, Action a) { return new KeyValuePair<string, Action>(k, a); }

        // ------------------------------------------------------------------ unit level
        static void TestWire()
        {
            var big = Json.Obj("t", "full", "s", new string('x', 5000), "n", 1.5, "u", "Zürich \u0001");
            var b = Wire.Pack(big);
            Check(b[4] == 1, "frames over 1024 bytes are zlib-compressed");
            var fb = new FrameBuffer();
            var got = new List<Dictionary<string, object>>();
            for (int i = 0; i < b.Length; i += 7) got.AddRange(fb.Feed(b.Skip(i).Take(7).ToArray(), Math.Min(7, b.Length - i)));
            Check(got.Count == 1 && Json.S(got[0], "u") == "Zürich \u0001" && (double)got[0]["n"] == 1.5, "frame split in 7-byte pieces decodes");
            Check(Json.Write(Json.Obj("a", double.NaN)) == "{\"a\":null}", "NaN is never put on the wire");
            Check(Engine.FormatCode("abcd efgh-jklm") == "ABCD-EFGH-JKLM", "session code format");
        }

        static void TestSyncList()
        {
            var sl = SyncList.Load(Path.Combine(Sc, "sync.cfg"), Path.Combine(Sc, "sc_map.csv"), Path.Combine(Sc, "native_sync.csv"));
            var dg = PyDigest();
            Check(sl.All.Count == 4400 && sl.Digest == "7443cb84aaeb", "sync.cfg: 4400 entries, digest " + sl.Digest);
            Check(dg == null || dg == sl.Digest, "digest equals the X-Plane plugin's cfg.py (" + (dg ?? "python n/a") + ")");
            Check(sl.Warnings.Count == 0, "sc_map.csv matches sync.cfg entry by entry (" + sl.Warnings.Count + " warnings" + (sl.Warnings.Count > 0 ? ": " + sl.Warnings[0] : "") + ")");
            Check(sl.All.Count(e => e.Atomic) == 1407 && sl.All.Count(e => e.AtomicMeta) == 7, "UNS atomic group: 1400 slots + 7 meta (" + sl.All.Count(e => e.Atomic) + ")");
            Check(sl.All.Count(e => e.Smooth) > 50 && sl.All.Where(e => e.Smooth).All(e => e.Sec == "CONTINUED"), "[SMOOTH] needles bound (" + sl.All.Count(e => e.Smooth) + ")");
            var dead = sl.All.Where(e => e.Dead).Select(e => e.Name).ToList();
            Check(dead.Count == 7 && dead.Contains("tu154b2/custom/SC/control_thro_other") && dead.Contains("sim/custom/tcas2000/line1_sc") && sl.MasterDref == "tu154b2/crew/ismaster",
                "role + string datarefs are dead (numbering kept): " + dead.Count);
            Check(sl.All.Where(e => e.Input).Select(e => e.Name).Contains("tu154b2/custom/SC/engine/ENGN_thro_0") &&
                  !sl.All.Any(e => e.Input && e.Name == "sim/cockpit2/controls/speedbrake_ratio"), "input copies flagged like engine.py input_keys (speedbrake excluded)");
            var cmd = sl.All.First(e => e.Key == CMD_KEY);
            Check(cmd.Sec == "COMMANDS" && cmd.Var.Name == CMD && cmd.Counter.Name == CMDQ, "commands: host L:T154C_* + guest counter L:T154CQ_*");
            Check(sl.Bound == sl.All.Count(e => !e.Dead), "every live entry is bound (" + sl.Bound + ")");
        }

        static Rig Pair(MockRelay relay, out Companion h, out Companion g, Action<Companion> before = null)
        {
            var rig = new Rig();
            var srv = "127.0.0.1:" + relay.Port;
            h = rig.Add(Opt(srv), "host");
            g = rig.Add(Opt(srv), "guest");
            if (before != null) before(h);
            rig.Run(0.2);
            h.Host();
            var hh = h;
            rig.Until(() => hh.Eng.Code != null && hh.Eng.MyId != null, 5);
            g.Join(Engine.FormatCode(h.Eng.Code).ToLowerInvariant());
            var gg = g;
            rig.Until(() => gg.Eng.Synced, 10);
            return rig;
        }

        // ------------------------------------------------------------------ MSFS <-> MSFS session
        static void TestSession()
        {
            var relay = new MockRelay(); relay.Start();
            Companion h, g;
            var rig = Pair(relay, out h, out g, hc =>
            {
                M(hc).SimSet(FISH1, 1); M(hc).SimSet(BRAKE_L, 0.5); M(hc).SimSet(FUEL0, 3039);
                M(hc).Speed = 70; M(hc).ClimbMs = 5; M(hc).Zulu = 50000;
            });
            Check(h.Eng.Code != null, "host gets a session code");
            Check(g.Eng.Synced, "guest joins with the code and receives the snapshot");
            Check(Near(L(g, FISH1), 1) && Near(L(g, FUEL0), 3039), "snapshot: TRIGGERS + SLOW (fuel mirror) values on the guest");
            Check(rig.Until(() => Near(L(g, BRAKE_L), 0.5), 2), "CONTINUED host output on the guest");
            Check(Near(L(h, ScVars.ROLE.Name), 2) && Near(L(g, ScVars.ROLE.Name), 1), "role L:var (= tu154b2/crew/ismaster): host 2, guest 1");
            Check(Near(L(h, ScVars.STATUS.Name), 3) && Near(L(g, ScVars.STATUS.Name), 3) && Near(L(g, ScVars.SYNCED.Name), 1), "status lamp L:var 3 (in sync) on both");
            Check(Near(L(h, ScVars.CONTROL.Name), 2) && Near(L(g, ScVars.CONTROL.Name), 1) && Near(L(g, ScVars.THRO_OTHER.Name), 0), "hascontrol_1: host 2 guest 1, thro_other 0");
            Check(Near(L(g, ScVars.CMD_FWD.Name), 1) && Near(L(h, ScVars.CMD_FWD.Name), 0), "cmd_fwd L:var only on the guest");
            M(h).SimSet(FISH2, 1);
            Check(rig.Until(() => Near(L(g, FISH2), 1), 2), "TRIGGER host -> guest");
            M(g).SimSet(FISH1, 0);
            Check(rig.Until(() => Near(M(h).SimGet(FISH1), 0), 2), "TRIGGER guest -> host (sim side written)");
            // rapid toggles with SimConnect-like latency must settle without ping-pong
            M(g).Latency = 4; M(h).Latency = 4;
            for (int i = 0; i < 5; i++) { M(g).SimSet(FISH2, i % 2); rig.Run(0.03); }
            M(h).SimSet(FISH1, 1);
            rig.Run(1.5);
            int dr0 = relay.Seen.Count(t => t == "dr");
            rig.Run(1.0);
            int dr1 = relay.Seen.Count(t => t == "dr");
            Check(Near(L(h, FISH2), 0) && Near(L(g, FISH2), 0) && Near(L(g, FISH1), 1), "rapid toggles settle to the last value on both PCs");
            Check(dr1 == dr0, "no echo ping-pong (no dr traffic once settled: " + (dr1 - dr0) + ")");
            M(g).Latency = 2; M(h).Latency = 2;
            // a guest-side module overwrites a host output -> written back
            M(g).SimSet(BRAKE_L, 0);
            rig.Run(0.3);
            Check(rig.Until(() => Near(M(g).SimGet(BRAKE_L), 0.5), 2), "guest re-asserts a host output its own module overwrote");
            // input copies (throttle) never travel as TRIGGERS from a guest
            M(g).SimSet(THRO0, 0.7);
            rig.Run(0.6);
            Check(Near(M(h).SimGet(THRO0), 0), "guest throttle copy (input key) is not sent as a TRIGGER");
            // flight following + host air data
            Check(rig.Until(() => M(g).Placements > 20, 3), "guest is placed from the host's fm stream");
            rig.Run(1.0);
            var hp = M(h).GetFlight(); var gp = M(g).Placed;
            double dn = (hp.Lat - gp.Lat) * 111320, de = (hp.Lon - gp.Lon) * 111320 * Math.Cos(hp.Lat * Math.PI / 180);
            double err = Math.Sqrt(dn * dn + de * de);
            Check(err < 15 && Math.Abs(hp.AltM - gp.AltM) < 5 && Math.Abs(gp.Hdg - hp.Hdg) < 1, string.Format("guest position converges on the host's (moving 70 m/s: {0:F1} m)", err));
            Check(M(g).GuestMode && !M(h).GuestMode, "guest flight model frozen, host not");
            Check(rig.Until(() => Near(L(g, IAS), 70 / 0.514444, 0.01), 2) && Near(L(g, ScVars.HOST_FX.Name), 1), "host air data (fm x) in the guest's L:T154S_* mirror + host_fx lamp");
            Check(Math.Abs(M(g).Zulu - M(h).Zulu) < 3, "guest clock follows the host's (tm)");
            Check(relay.Seen.Contains("pose"), "poses exchanged");
            g.Leave(); rig.Until(() => g.Eng.Role == null, 2);
            rig.Run(0.1);
            Check(!M(g).GuestMode && Near(L(g, ScVars.ROLE.Name), 0) && Near(L(g, ScVars.STATUS.Name), 0), "leaving: flight model released, role / lamp L:vars 0");
            rig.Dispose(); relay.Stop();
        }

        static void TestCommands()
        {
            var relay = new MockRelay(); relay.Start();
            Companion h, g;
            var rig = Pair(relay, out h, out g);
            var seen = new List<double>();
            rig.Extra.Add(() => { var v = M(h).SimGet(CMD) ?? 0; if (seen.Count == 0 || seen[seen.Count - 1] != v) seen.Add(v); });
            rig.Run(0.3);
            M(g).SimSet(CMDQ, 1);              // HOST counted a press (begin)
            Check(rig.Until(() => Near(M(h).SimGet(CMD), 1), 2), "guest press (counter odd) -> host L:T154C_* = 1");
            M(g).SimSet(CMDQ, 2);              // release
            Check(rig.Until(() => Near(M(h).SimGet(CMD), 0), 2), "guest release (counter even) -> host L:T154C_* back to 0");
            Check(seen.SequenceEqual(new[] { 0.0, 1.0, 0.0 }), "one clean 0-1-0 pulse on the host (" + string.Join(",", seen) + ")");
            // a quick click (press + release in one counter jump) still holds 1 for the minimum time
            seen.Clear();
            M(g).SimSet(CMDQ, 4);
            Check(rig.Until(() => seen.Count >= 3, 2) && seen.Take(3).SequenceEqual(new[] { 0.0, 1.0, 0.0 }), "press+release in one step = one pulse (min hold) (" + string.Join(",", seen) + ")");
            Check(h.Eng.Stats["cmd_rx"] == 4 && g.Eng.Stats["cmd_tx"] == 4, "command steps counted (tx " + g.Eng.Stats["cmd_tx"] + " rx " + h.Eng.Stats["cmd_rx"] + ")");
            // a guest that goes offline while holding a command: the host releases it
            M(g).SimSet(CMDQ, 5);
            rig.Until(() => Near(M(h).SimGet(CMD), 1), 2);
            g.Eng.Stop(true);
            Check(rig.Until(() => Near(M(h).SimGet(CMD), 0), 3), "host releases a held command when the guest leaves");
            // host's own counter changes are ignored (only guests forward)
            M(h).SimSet(CMDQ, 1);
            rig.Run(0.3);
            Check(h.Eng.Stats["cmd_tx"] == 0, "host never forwards commands");
            rig.Dispose(); relay.Stop();
        }

        static void TestAtomic()
        {
            var relay = new MockRelay(); relay.Start();
            Companion h, g;
            var rig = Pair(relay, out h, out g);
            rig.Run(0.3);
            for (int i = 0; i < 10; i++) M(h).SimSet(Slot(i), 100 + i);
            rig.Run(0.6);
            Check(Near(L(g, Slot(3)), 0), "slots alone (no meta change) are not sent (engine.py _scan_atomic)");
            int dr0 = relay.Seen.Count(t => t == "dr");
            M(h).SimSet(SEQ, 1); M(h).SimSet(SUM, 1045);
            Check(rig.Until(() => Near(L(g, SEQ), 1) && Near(L(g, SUM), 1045), 2), "meta change sends the group");
            Check(Enumerable.Range(0, 10).All(i => Near(L(g, Slot(i)), 100 + i)), "all 10 changed slots arrived with the meta");
            rig.Run(0.3);
            Check(relay.Seen.Count(t => t == "dr") - dr0 == 1, "the snapshot travelled as ONE dr message (" + (relay.Seen.Count(t => t == "dr") - dr0) + ")");
            // guest-side ordering: slots written first, meta one tick later
            var order = new List<string>();
            rig.Extra.Add(() =>
            {
                if (order.Count == 0 && Near(L(g, Slot(0)), 7)) order.Add(Near(L(g, SEQ), 2) ? "same tick" : "slots first");
            });
            M(h).SimSet(Slot(0), 7); M(h).SimSet(SEQ, 2);
            rig.Until(() => Near(L(g, SEQ), 2), 2);
            Check(order.Count == 1 && order[0] == "slots first", "guest writes the slots before the meta (" + string.Join(",", order) + ")");
            rig.Dispose(); relay.Stop();
        }

        static void TestSmooth()
        {
            var relay = new MockRelay(); relay.Start();
            Companion h, g;
            var rig = Pair(relay, out h, out g);
            rig.Run(0.3);
            var mid = new List<double>();
            rig.Extra.Add(() => { var v = L(g, BRAKE_P) ?? 0; if (v > 5 && v < 95) mid.Add(v); });
            M(h).SimSet(BRAKE_P, 100);
            Check(rig.Until(() => Near(L(g, BRAKE_P), 100, 0.01), 3), "[SMOOTH] needle reaches the host value");
            Check(mid.Count >= 2, "[SMOOTH] needle glides (" + mid.Count + " intermediate frames) instead of stepping");
            var mid2 = new List<double>();
            rig.Extra.Clear();
            rig.Extra.Add(() => { var v = L(g, BRAKE_L) ?? 0; if (v > 0.05 && v < 0.95) mid2.Add(v); });
            M(h).SimSet(BRAKE_L, 1);      // not in [SMOOTH]: steps
            Check(rig.Until(() => Near(L(g, BRAKE_L), 1), 2) && mid2.Count == 0, "plain CONTINUED value steps (no smoothing)");
            rig.Dispose(); relay.Stop();
        }

        static void TestControl()
        {
            var relay = new MockRelay(); relay.Start();
            Companion h, g;
            var rig = Pair(relay, out h, out g);
            M(g).SimSet(ScVars.UI_CMD.Name, 1);                         // cockpit button: request the yoke
            Check(rig.Until(() => h.Eng.Requests.Count == 1 && Near(L(h, ScVars.REQUEST.Name), 1), 3), "guest yoke request (in-sim L:var) reaches the host + request lamp");
            Check(Near(M(g).SimGet(ScVars.UI_CMD.Name), 0), "companion resets the UI command L:var");
            M(h).SimSet(ScVars.UI_CMD.Name, 3);                         // host gives
            Check(rig.Until(() => g.Eng.Has("yoke") && Near(L(g, ScVars.YOKE.Name), 2) && Near(L(h, ScVars.YOKE.Name), 1), 3), "host gives the yoke: guest holds it (yoke L:vars)");
            Check(Near(L(g, ScVars.CONTROL.Name), 2) && Near(L(g, ScVars.THRO_OTHER.Name), 1) && Near(L(h, ScVars.THRO_OTHER.Name), 1), "hascontrol_1 / thro_other follow the split");
            M(g).HwYoke[0] = 0.3; M(g).HwYoke[3] = 0.8;
            Check(rig.Until(() => M(h).Injected.ContainsKey("yoke") && Near(M(h).Injected["yoke"][0] as double?, 0.3) && Near(M(h).Injected["yoke"][3] as double?, 0.8), 2),
                "guest yoke inputs injected on the host (30 Hz inp)");
            M(g).SimSet(ScVars.UI_CMD.Name, 2);
            rig.Until(() => h.Eng.Requests.Count == 1, 3);
            M(h).SimSet(ScVars.UI_CMD.Name, 3);
            Check(rig.Until(() => g.Eng.Has("thr"), 3), "throttles handed over too");
            M(g).HwThr[0] = 0.1; M(g).HwThr[1] = 0.2; M(g).HwThr[2] = 0.3;
            Check(rig.Until(() => M(h).Injected.ContainsKey("thr") && M(h).Injected["thr"].Count == 3 && Near(M(h).Injected["thr"][2] as double?, 0.3), 2), "3 throttle levers injected on the host");
            M(h).SimSet(ScVars.UI_CMD.Name, 5);                         // host takes both back
            Check(rig.Until(() => h.Eng.Has("yoke") && h.Eng.Has("thr") && !M(h).Injected.Any(), 3), "host takes back: injection released");
            // a request the host refuses
            M(g).SimSet(ScVars.UI_CMD.Name, 1);
            rig.Until(() => h.Eng.Requests.Count == 1, 3);
            M(h).SimSet(ScVars.UI_CMD.Name, 4);
            Check(rig.Until(() => g.Eng.Events.Any(x => x.Contains("keeps the YOKE")), 3) && h.Eng.Has("yoke"), "host keeps: guest told");
            rig.Dispose(); relay.Stop();
        }

        static void TestReconnect()
        {
            var relay = new MockRelay(); relay.Start();
            Companion h, g;
            var rig = Pair(relay, out h, out g);
            int gid = g.Eng.MyId ?? -1;
            relay.Kick(gid);
            Check(rig.Until(() => !g.Eng.Synced, 3), "guest notices the dropped link");
            Check(rig.Until(() => g.Eng.Synced && g.Eng.MyId == gid, 10), "guest resumes with its token (same member id) and resyncs");
            M(h).SimSet(FISH2, 1);
            Check(rig.Until(() => Near(L(g, FISH2), 1), 2), "sync works after the reconnect");
            // host gone: guest holds position (no dead reckoning)
            M(h).Speed = 60;
            rig.Run(0.5);
            h.Eng.Stop(false);
            Check(rig.Until(() => !g.Eng.HostOnline, 4), "guest sees the host offline");
            rig.Run(0.3);
            var p1 = M(g).Placed.Clone();
            rig.Run(1.0);
            var p2 = M(g).Placed;
            Check(Math.Abs(p1.Lat - p2.Lat) < 1e-7 && Math.Abs(p1.Lon - p2.Lon) < 1e-7 && p2.VN == 0 && p2.VE == 0, "guest holds position while the host is away");
            Check(Near(L(g, ScVars.STATUS.Name), 2), "guest lamp shows 'waiting for snapshot' (2)");
            rig.Dispose(); relay.Stop();
        }

        static void TestGuards()
        {
            var relay = new MockRelay(); relay.Start();
            var srv = "127.0.0.1:" + relay.Port;
            var digest = SyncList.Load(Path.Combine(Sc, "sync.cfg"), Path.Combine(Sc, "sc_map.csv")).Digest;
            // a host of another aircraft type on the same relay
            var foreign = new NetClient("127.0.0.1", relay.Port, () => Json.Obj("t", "hello", "proto", 1, "role", "host", "name", "E", "meta",
                Json.Obj("acf", "OTHER", "cfg", "abc", "ver", "e2.0", "type", "OTHER")));
            foreign.Start();
            string fcode = null;
            var rig = new Rig();
            var g = rig.Add(Opt(srv), "guest");
            rig.Extra.Add(() => { foreach (var m in foreign.Poll()) if (Json.S(m, "t") == "welcome") fcode = Json.S(m, "code"); });
            rig.Until(() => fcode != null, 5);
            g.Join(fcode);
            Check(rig.Until(() => g.Eng.Role == null && g.Eng.LastError != null && g.Eng.LastError.Contains("OTHER"), 5), "type guard: refuses another aircraft's session (" + g.Eng.LastError + ")");
            rig.Run(0.1);
            Check(Near(L(g, ScVars.STATUS.Name), 4), "status lamp 4 (error)");
            foreign.Close(true);
            // a raw Tu-154 host (X-Plane style: no type in meta) sending odd values
            Dictionary<string, object> rawWelcome = null;
            var raw = new NetClient("127.0.0.1", relay.Port, () => Json.Obj("t", "hello", "proto", 1, "role", "host", "name", "R", "meta",
                Json.Obj("acf", "tu154.acf", "cfg", digest, "ver", "3.5")));
            raw.Start();
            var inbox = new List<Dictionary<string, object>>();
            rig.Extra.Clear();
            rig.Extra.Add(() => { foreach (var m in raw.Poll()) { if (Json.S(m, "t") == "welcome") rawWelcome = m; inbox.Add(m); } });
            rig.Until(() => rawWelcome != null, 5);
            g.Join(Json.S(rawWelcome, "code"));
            rig.Until(() => inbox.Any(m => Json.S(m, "t") == "need_full"), 5);
            var nf = inbox.FirstOrDefault(m => Json.S(m, "t") == "need_full");
            var to = nf == null ? null : Json.I(nf, "to");
            raw.Send(Json.Obj("t", "full", "to", to, "trig", Json.Obj("1", "abc", "2", 1.0, "99999", 1.0), "cont", Json.Obj(), "slow", Json.Obj(),
                "fm", Json.Obj("lat", null, "lon", 21.0, "ele", 100.0), "yoke", 1, "thr", 1));
            Check(rig.Until(() => g.Eng.Synced, 5), "X-Plane-style host (no type in meta) accepted");
            rig.Run(0.5);
            Check(Near(L(g, FISH2), 1) && Near(L(g, FISH1), 0), "string value / unknown index ignored, good value applied");
            Check(M(g).Placements == 0, "fm with a missing coordinate is not applied (non-finite guard)");
            raw.Close(true);
            g.Leave(); rig.Until(() => g.Eng.Role == null, 2);
            // a foreign guest at a Tu-154 host gets no snapshot
            var h = rig.Add(Opt(srv), "host");
            h.Host();
            rig.Until(() => h.Eng.Code != null && h.Eng.MyId != null, 5);
            var fg = new NetClient("127.0.0.1", relay.Port, () => Json.Obj("t", "hello", "proto", 1, "role", "guest", "name", "F", "code", h.Eng.Code,
                "meta", Json.Obj("type", "OTHER")));
            fg.Start();
            rig.Extra.Clear();
            rig.Extra.Add(() => { fg.Poll(); fg.Send(Json.Obj("t", "pose", "p", Json.Obj("x", 0.0, "ac", "OTHER", "v", "e2.0"))); });
            rig.Run(2.0);
            Check(h.Eng.Stats["full_sent"] == 0 && h.Eng.Events.Any(x => x.Contains("another aircraft")), "foreign (other aircraft) guest gets no snapshot");
            fg.Close(true);
            rig.Dispose(); relay.Stop();
        }

        // ------------------------------------------------------------------ mixed X-Plane / MSFS (real relay + real XP engine)
        static void TestMixed()
        {
            var py = Python();
            if (py == null) { Console.WriteLine("  SKIP no Python 3 (set T154SC_PYTHON)"); return; }
            int port = FreePort();
            var relay = Process.Start(new ProcessStartInfo(py, "-B -u \"" + Path.Combine(Here, "xp_ref", "server.py") + "\" --host 127.0.0.1 --port " + port)
            { UseShellExecute = false, CreateNoWindow = true, RedirectStandardError = true, RedirectStandardOutput = true });
            relay.BeginErrorReadLine(); relay.BeginOutputReadLine();
            Thread.Sleep(800);
            var srv = "127.0.0.1:" + port;
            XpPeer xp = null;
            var rig = new Rig();
            try
            {
                // --- X-Plane host, MSFS guest
                xp = new XpPeer(py);
                xp.Call(Json.Obj("op", "set", "k", "tu154b2/custom/checklist/fishka_1", "v", 1.0));
                xp.Call(Json.Obj("op", "set", "k", "tu154b2/custom/controlls/brake_L", "v", 0.5));
                xp.Call(Json.Obj("op", "set", "k", "sim/flightmodel/weight/m_fuel[0]", "v", 3039.0));
                var x = new List<object> { 250.0 };
                for (int i = 1; i < 26; i++) x.Add(i == 3 ? 1500.0 * 3.28084 : 0.0);
                xp.Call(Json.Obj("op", "fm", "s", Json.Obj("lat", 52.0, "lon", 21.0, "ele", 1500.0, "psi", 90.0, "the", 3.0, "phi", -10.0,
                    "vx", 100.0, "vy", 0.0, "vz", 0.0, "P", 0.0, "Q", 0.0, "R", 0.0, "x", x)));
                xp.Call(Json.Obj("op", "start", "role", "host", "server", srv));
                string code = null;
                for (int i = 0; i < 50 && code == null; i++) { Thread.Sleep(100); code = Json.S(xp.Call(Json.Obj("op", "state")), "code"); }
                Check(code != null, "X-Plane host (real engine.py 3.5) creates a session on the real relay");
                var g = rig.Add(Opt(srv), "msfs-guest");
                Check(g.Cfg.Digest == Json.S(xp.Call(Json.Obj("op", "state")), "digest"), "companion digest == X-Plane plugin digest");
                g.Join(code);
                Check(rig.Until(() => g.Eng.Synced, 12), "MSFS guest receives the X-Plane host's snapshot");
                Check(g.Eng.LastError == null, "no version / digest complaint (" + g.Eng.LastError + ")");
                Check(rig.Until(() => Near(L(g, FISH1), 1) && Near(L(g, FUEL0), 3039), 2), "XP TRIGGERS / SLOW values in the L:vars");
                Check(rig.Until(() => Near(L(g, BRAKE_L), 0.5), 2), "XP CONTINUED output in the L:var");
                Check(rig.Until(() => M(g).Placed != null && Math.Abs(M(g).Placed.Lat - 52.0) < 0.01 && Math.Abs(M(g).Placed.Bank + 10) < 0.5 && Math.Abs(M(g).Placed.Pitch - 3) < 0.5, 3),
                    "MSFS guest placed at the X-Plane host's position / attitude");
                Check(rig.Until(() => Near(L(g, IAS), 250), 2), "X-Plane host air data (fm x) in L:T154S_*");
                M(g).SimSet(FISH2, 1);
                Check(WaitXp(() => Near(xp.Get("tu154b2/custom/checklist/fishka_2"), 1), 3, rig), "MSFS guest switch -> X-Plane host dataref");
                xp.Call(Json.Obj("op", "set", "k", "tu154b2/custom/checklist/fishka_1", "v", 0.0));
                Check(rig.Until(() => Near(L(g, FISH1), 0), 3), "X-Plane host switch change -> MSFS guest");
                M(g).SimSet(CMDQ, 1); rig.Run(0.2); M(g).SimSet(CMDQ, 2);
                Check(WaitXp(() => { var c = Json.L(xp.Call(Json.Obj("op", "state")), "cmds"); return c != null && c.Contains(CMD_KEY) && c.Contains(CMD_KEY + ":end"); }, 3, rig),
                    "MSFS guest command press/release run on the X-Plane host");
                M(g).SimSet(THRO0, 0.7);
                rig.Run(0.6);
                Check(!Near(xp.Get("tu154b2/custom/SC/engine/ENGN_thro_0"), 0.7), "MSFS guest throttle copy not sent to the X-Plane host");
                for (int i = 0; i < 5; i++) xp.Call(Json.Obj("op", "set", "k", "tu154b2/custom/uns/sync/" + i.ToString("0000"), "v", 40.0 + i));
                xp.Call(Json.Obj("op", "set", "k", "tu154b2/custom/uns/sync_seq", "v", 9.0));
                Check(rig.Until(() => Near(L(g, SEQ), 9) && Enumerable.Range(0, 5).All(i => Near(L(g, Slot(i)), 40 + i)), 3), "X-Plane UNS snapshot (atomic group) on the MSFS guest");
                M(g).SimSet(ScVars.UI_CMD.Name, 2);
                Check(WaitXp(() => { var ev = Json.L(xp.Call(Json.Obj("op", "state")), "events"); return ev != null && ev.Any(e => ((string)e).Contains("asks for the THROTTLES")); }, 3, rig),
                    "MSFS guest throttle request reaches the X-Plane host");
                xp.Call(Json.Obj("op", "answer", "give", true));
                Check(rig.Until(() => g.Eng.Has("thr"), 3), "X-Plane host gives the throttles");
                M(g).HwThr[0] = 0.5; M(g).HwThr[1] = 0.5; M(g).HwThr[2] = 0.5;
                Check(WaitXp(() =>
                {
                    var inp = Json.O(xp.Call(Json.Obj("op", "state")), "inputs");
                    var t = inp == null ? null : Json.L(inp, "thr");
                    return t != null && t.Count == 3 && Near(t[2] as double?, 0.5);
                }, 3, rig), "MSFS guest throttle inputs reach the X-Plane host (3 levers)");
                var vers = Json.O(xp.Call(Json.Obj("op", "state")), "versions");
                Check(vers != null && vers.Count >= 1 && vers.Values.All(v => (string)v == "3.5"), "X-Plane host sees the companion as version 3.5");
                g.Leave(); rig.Until(() => g.Eng.Role == null, 2);
                xp.Quit(); xp = null;
                rig.Dispose();

                // --- MSFS host, X-Plane guest
                rig = new Rig();
                var h = rig.Add(Opt(srv), "msfs-host");
                M(h).SimSet(FISH1, 1);
                M(h).SimSet(BRAKE_L, 0.25);
                M(h).Speed = 80;
                rig.Run(0.2);
                h.Host();
                Check(rig.Until(() => h.Eng.Code != null, 5), "MSFS host creates a session on the real relay");
                xp = new XpPeer(py);
                xp.Call(Json.Obj("op", "start", "role", "guest", "server", srv, "code", h.Eng.Code));
                Dictionary<string, object> st = null;
                Check(WaitXp(() => { st = xp.Call(Json.Obj("op", "state")); return Json.B(st, "synced"); }, 12, rig), "X-Plane guest (real engine.py) receives the MSFS host's snapshot");
                Check(st != null && Json.S(st, "error") == null, "X-Plane guest reports no error (" + (st == null ? "" : Json.S(st, "error")) + ")");
                Check(WaitXp(() => Near(xp.Get("tu154b2/custom/checklist/fishka_1"), 1) && Near(xp.Get("tu154b2/custom/controlls/brake_L"), 0.25), 3, rig), "MSFS values in the X-Plane guest's datarefs");
                Check(WaitXp(() =>
                {
                    var f = Json.O(xp.Call(Json.Obj("op", "state")), "fm");
                    return f != null && Math.Abs((Json.D(f, "lat") ?? 0) - 52.1657) < 0.05 && Json.L(f, "x") != null && Json.L(f, "x").Count == 26 && f.ContainsKey("hag");
                }, 3, rig), "X-Plane guest gets the MSFS host's fm (position, 26 air-data values, hag)");
                xp.Call(Json.Obj("op", "set", "k", "tu154b2/custom/checklist/fishka_2", "v", 1.0));
                Check(rig.Until(() => Near(M(h).SimGet(FISH2), 1), 3), "X-Plane guest switch -> MSFS host L:var");
                double mx = 0;
                rig.Extra.Add(() => mx = Math.Max(mx, M(h).SimGet(CMD) ?? 0));
                xp.Call(Json.Obj("op", "cmd", "k", CMD_KEY));
                Check(rig.Until(() => mx == 1 && Near(M(h).SimGet(CMD), 0), 3), "X-Plane guest command pulses the MSFS host's L:T154C_*");
                xp.Call(Json.Obj("op", "request", "what", "yoke"));
                Check(rig.Until(() => h.Eng.Requests.Count == 1, 3), "X-Plane guest yoke request reaches the MSFS host");
                M(h).SimSet(ScVars.UI_CMD.Name, 3);
                xp.Call(Json.Obj("op", "inputs", "g", "yoke", "v", new List<object> { 0.2, 0.0, 0.0, 0.0, 0.0, 0.0, null }));
                Check(rig.Until(() => M(h).Injected.ContainsKey("yoke") && Near(M(h).Injected["yoke"][0] as double?, 0.2), 3), "X-Plane guest yoke inputs injected on the MSFS host");
                Check(rig.Until(() => h.Eng.Versions.Values.Any(v => v == "3.5"), 2) && !h.Eng.Events.Any(e => e.Contains("WARNING")), "MSFS host: X-Plane guest version 3.5, no warnings");
            }
            finally
            {
                if (xp != null) xp.Quit();
                rig.Dispose();
                try { relay.Kill(); } catch (Exception) { }
            }
        }

        static bool WaitXp(Func<bool> cond, double timeout, Rig rig)
        {
            var sw = Stopwatch.StartNew();
            while (sw.Elapsed.TotalSeconds < timeout)
            {
                if (cond()) return true;
                rig.Run(0.1);
            }
            return cond();
        }

        static string Python()
        {
            var env = Environment.GetEnvironmentVariable("T154SC_PYTHON");
            if (!string.IsNullOrEmpty(env) && File.Exists(env)) return env;
            foreach (var p in new[] { @"C:\Program Files (x86)\Steam\steamapps\common\X-Plane 12\Resources\plugins\PythonHost\win_x64\python.exe" })
                if (File.Exists(p)) return p;
            return null;
        }

        static string PyDigest()
        {
            var py = Python();
            if (py == null) return null;
            var psi = new ProcessStartInfo(py, "-B -c \"import sys; sys.path.insert(0, r'" + Path.Combine(Here, "xp_ref") + "'); from tu154sc.cfg import SyncConfig; print(SyncConfig(r'" +
                Path.Combine(Here, "xp_ref", "tu154sc", "sync.cfg") + "').digest)\"") { UseShellExecute = false, RedirectStandardOutput = true, CreateNoWindow = true };
            using (var p = Process.Start(psi)) { var s = p.StandardOutput.ReadToEnd().Trim(); p.WaitForExit(); return s; }
        }

        class XpPeer
        {
            readonly Process p;
            public XpPeer(string py)
            {
                var psi = new ProcessStartInfo(py, "-B -u \"" + Path.Combine(Here, "xp_peer.py") + "\"")
                { UseShellExecute = false, RedirectStandardInput = true, RedirectStandardOutput = true, RedirectStandardError = true, CreateNoWindow = true };
                p = Process.Start(psi);
                p.ErrorDataReceived += (s, e) => { if (verbose && e.Data != null) Console.WriteLine("    [xp] " + e.Data); };
                p.BeginErrorReadLine();
            }
            public Dictionary<string, object> Call(Dictionary<string, object> m)
            {
                p.StandardInput.WriteLine(Json.Write(m));
                p.StandardInput.Flush();
                return (Dictionary<string, object>)Json.Parse(p.StandardOutput.ReadLine());
            }
            public double? Get(string k) { return Json.D(Call(Json.Obj("op", "get", "k", k)), "v"); }
            public void Quit() { try { Call(Json.Obj("op", "quit")); p.WaitForExit(3000); } catch (Exception) { } try { if (!p.HasExited) p.Kill(); } catch (Exception) { } }
        }

        static int FreePort() { var l = new TcpListener(IPAddress.Loopback, 0); l.Start(); int p = ((IPEndPoint)l.LocalEndpoint).Port; l.Stop(); return p; }
    }
}
