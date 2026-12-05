// Simulator abstraction: the real SimConnect layer (SimConnectSim) and the offline mock (MockSim) implement it.
// Conventions at this interface are X-Plane's (they go on the wire unchanged): heading true deg, pitch deg nose up +,
// bank deg right wing down +, velocities east / up / north m/s, body rates deg/s (P roll right +, Q pitch up +,
// R yaw right +). SimConnectSim converts from / to MSFS signs (see PROTOCOL.md section 6).
using System;
using System.Collections.Generic;

namespace T154SC
{
    public class FlightSample
    {
        public double Lat, Lon, AltM;          // reference point, m MSL
        public double Hdg, Pitch, Bank;        // deg (true heading, nose up +, right bank +)
        public double VE, VU, VN;              // m/s world
        public double P, Q, R;                 // deg/s body
        public double GroundAltM = double.NaN; // terrain under the aircraft (m MSL), NaN unknown
        public double Agl = double.NaN;        // height of the reference point above the terrain (m)
        /// <summary>Named air-data values used to fill "x" of the fm message (FmCodec.FX keys).</summary>
        public Dictionary<string, double> X = new Dictionary<string, double>();

        public FlightSample Clone()
        {
            var c = (FlightSample)MemberwiseClone();
            c.X = new Dictionary<string, double>(X);
            return c;
        }
    }

    public interface ISim
    {
        bool Ready { get; }
        string Status { get; }
        /// <summary>Process sim messages (call often, from the engine thread).</summary>
        void Pump();
        /// <summary>Register variables before reading them (called once per sync list / when new ones appear).</summary>
        void Register(IEnumerable<VarRef> vars);
        /// <summary>Latest value, or null if not known yet.</summary>
        double? Read(VarRef v);
        void Write(VarRef v, double value);
        void FireEvent(string kEvent, uint data);
        FlightSample GetFlight();
        /// <summary>Guest: place the aircraft at s (already smoothed by the engine).</summary>
        void SetFlight(FlightSample s);
        /// <summary>Guest mode on: freeze this PC's flight model so it follows the host; off = normal flying.</summary>
        void SetGuestMode(bool on);
        /// <summary>This pilot's raw inputs: yoke = pitch, roll, yaw, toe L, toe R, tiller, speedbrake (null = not sent); thr = TLA 1..3.</summary>
        List<object> ReadInputs(string group);
        /// <summary>Host: apply a remote holder's inputs (masks this PC's own hardware for that group).</summary>
        void InjectInputs(string group, List<object> vals);
        void ReleaseInputs(string group);
        double ZuluSec { get; }
        int DayOfYear { get; }      // 0-based like sim/time/local_date_days
        void SetTime(double zuluSec, int dayOfYear);
    }

    /// <summary>
    /// Value cache shared by the sim layers. Writes update the cache at once (the engine reads back what it wrote,
    /// like XPLM), and for HOLD_S afterwards a different value coming from the sim is treated as an in-flight stale
    /// sample and ignored, so a remote change is never echoed back with the old value (PROTOCOL.md section 5.2).
    /// </summary>
    public class VarCache
    {
        public const double HOLD_S = 0.4;
        readonly List<double?> val = new List<double?>();
        readonly List<double> holdUntil = new List<double>();
        readonly List<double> held = new List<double>();
        public readonly List<VarRef> Vars = new List<VarRef>();
        readonly Dictionary<string, VarRef> byName = new Dictionary<string, VarRef>(StringComparer.OrdinalIgnoreCase);

        public VarRef Intern(VarRef v)
        {
            var k = v.Kind + "|" + v.Name + "|" + v.Unit;
            VarRef have;
            if (byName.TryGetValue(k, out have)) { v.Slot = have.Slot; return have; }
            v.Slot = Vars.Count;
            Vars.Add(v);
            val.Add(null); holdUntil.Add(0); held.Add(0);
            byName[k] = v;
            return v;
        }

        public double? Get(VarRef v)
        {
            return v.Slot >= 0 && v.Slot < val.Count ? val[v.Slot] : null;
        }

        public void Wrote(VarRef v, double x, double now)
        {
            if (v.Slot < 0) return;
            val[v.Slot] = x;
            holdUntil[v.Slot] = now + HOLD_S;
            held[v.Slot] = x;
        }

        /// <summary>A sample from the sim. Returns true when it was taken.</summary>
        public bool FromSim(int slot, double x, double now)
        {
            if (slot < 0 || slot >= val.Count) return false;
            if (now < holdUntil[slot])
            {
                if (Math.Abs(x - held[slot]) <= 1e-6 * Math.Max(1.0, Math.Abs(x))) holdUntil[slot] = 0;   // arrived
                else return false;                                                                       // stale
            }
            val[slot] = x;
            return true;
        }
    }
}
