// Offline stand-in for SimConnect (tests / --mock): variables live in a VarCache; "sim side" changes (a cockpit click,
// a WASM module writing an output) can be delayed by a few pumps like SimConnect's periodic data, so the echo
// suppression of the real layer is exercised too. A small kinematic flight model moves the host aircraft.
using System;
using System.Collections.Generic;
using System.Linq;

namespace T154SC
{
    public class MockSim : ISim
    {
        public readonly VarCache Cache = new VarCache();
        readonly Dictionary<int, double> simSide = new Dictionary<int, double>();          // what the "sim" really holds
        readonly List<Tuple<int, int, double>> inflight = new List<Tuple<int, int, double>>(); // (pumps left, slot, value)
        public int Latency = 2;          // pumps before a sim-side value reaches the cache
        public readonly List<string> EventsFired = new List<string>();
        public FlightSample Flight = new FlightSample { Lat = 52.1657, Lon = 20.9671, AltM = 110, Hdg = 330 };
        public double Speed;             // host kinematics: m/s along the heading
        public double ClimbMs;
        public bool GuestMode;
        public FlightSample Placed;      // guest: last SetFlight
        public int Placements;
        public List<object> HwYoke = new List<object> { 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, null };
        public List<object> HwThr = new List<object> { 0.0, 0.0, 0.0 };
        public readonly Dictionary<string, List<object>> Injected = new Dictionary<string, List<object>>();
        public double Zulu = 36000; public int Day = 333;
        double clock;
        public string Label;

        public bool Ready { get { return true; } }
        public string Status { get { return "mock simulator"; } }

        /// <summary>Like SimConnect's first periodic sample: every registered variable reads 0 once the sim answered.</summary>
        public void Register(IEnumerable<VarRef> vars)
        {
            foreach (var v in vars)
            {
                bool fresh = v.Slot < 0 || Cache.Get(v) == null;
                var r = Cache.Intern(v);
                if (fresh && !simSide.ContainsKey(r.Slot)) { simSide[r.Slot] = 0; inflight.Add(Tuple.Create(Latency, r.Slot, 0.0)); }
            }
        }

        VarRef Find(string name)
        {
            return Cache.Vars.FirstOrDefault(v => string.Equals(v.Name, name, StringComparison.OrdinalIgnoreCase));
        }

        /// <summary>Something inside the sim changed a variable (click, gauge, WASM): reaches the engine after Latency pumps.</summary>
        public void SimSet(string name, double v)
        {
            var r = Find(name);
            if (r == null) throw new ArgumentException("not registered: " + name);
            simSide[r.Slot] = v;
            inflight.Add(Tuple.Create(Latency, r.Slot, v));
        }

        public double? SimGet(string name)
        {
            var r = Find(name);
            double v;
            return r != null && simSide.TryGetValue(r.Slot, out v) ? (double?)v : null;
        }

        public void Pump()
        {
            var keep = new List<Tuple<int, int, double>>();
            foreach (var t in inflight)          // in the order the sim produced them
            {
                if (t.Item1 <= 0) Cache.FromSim(t.Item2, t.Item3, clock);
                else keep.Add(Tuple.Create(t.Item1 - 1, t.Item2, t.Item3));
            }
            inflight.Clear();
            inflight.AddRange(keep);
        }

        public void Step(double dt)
        {
            clock += dt;
            Zulu = (Zulu + dt) % 86400;
            if (!GuestMode)
            {
                const double RE = 6378137.0;
                double h = Flight.Hdg * Math.PI / 180;
                Flight.VN = Speed * Math.Cos(h); Flight.VE = Speed * Math.Sin(h); Flight.VU = ClimbMs;
                Flight.Lat += Flight.VN * dt / RE * 180 / Math.PI;
                Flight.Lon += Flight.VE * dt / (RE * Math.Cos(Flight.Lat * Math.PI / 180)) * 180 / Math.PI;
                Flight.AltM += ClimbMs * dt;
                Flight.X["ias"] = Speed / 0.514444;
                Flight.X["alt_ft"] = Flight.AltM / 0.3048; Flight.X["vs_fpm"] = ClimbMs * 196.85; Flight.X["on_ground_any"] = Flight.AltM < 111 ? 1 : 0;
            }
            Pump();
        }

        public double? Read(VarRef v) { return Cache.Get(v); }

        public void Write(VarRef v, double value)
        {
            if (v.Slot < 0) Cache.Intern(v);
            if (v.Setter != null) EventsFired.Add(v.Setter.Substring(2) + "=" + Math.Round(value * v.SetScale));
            Cache.Wrote(v, value, clock);
            simSide[v.Slot] = value;
            // the real sim answers with the written value a frame later (stale samples in between are held off)
            inflight.Add(Tuple.Create(Latency, v.Slot, value));
        }

        public void FireEvent(string k, uint data) { EventsFired.Add(k + "=" + data); }

        public FlightSample GetFlight()
        {
            var f = GuestMode && Placed != null ? Placed.Clone() : Flight.Clone();
            f.GroundAltM = 107; f.Agl = f.AltM - 107;     // EPWA elevation ~110 m: the mock sits ~3 m above the apron
            return f;
        }

        public void SetFlight(FlightSample s) { Placed = s.Clone(); Placements++; }
        public void SetGuestMode(bool on) { GuestMode = on; if (!on) Placed = null; }

        public List<object> ReadInputs(string group) { return new List<object>(group == "yoke" ? HwYoke : HwThr); }
        public void InjectInputs(string group, List<object> vals) { Injected[group] = new List<object>(vals); }
        public void ReleaseInputs(string group) { Injected.Remove(group); }

        public double ZuluSec { get { return Zulu; } }
        public int DayOfYear { get { return Day; } }
        public void SetTime(double z, int d) { if (Math.Abs(((z - Zulu + 43200) % 86400 + 86400) % 86400 - 43200) > 3) Zulu = z; if (d >= 0) Day = d; }
    }
}
