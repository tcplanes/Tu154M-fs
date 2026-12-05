// Real simulator layer: P/Invoke into the SDK's native SimConnect.dll (x64, copied next to the exe). Everything runs on
// the engine thread (Pump). Variables are read through tagged, changed-only periodic requests (chunks of 400), written
// through one single-value definition each. NOT TESTED IN THE SIM YET (see README "sim test"): the sign conventions
// marked VERIFY are the documented MSFS ones and must be checked once.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Linq;
using System.Runtime.InteropServices;

namespace T154SC
{
    static class SC
    {
        const string DLL = "SimConnect.dll";
        [DllImport(DLL, CharSet = CharSet.Ansi)] public static extern int SimConnect_Open(out IntPtr h, string name, IntPtr hwnd, uint msg, IntPtr ev, uint cfg);
        [DllImport(DLL)] public static extern int SimConnect_Close(IntPtr h);
        [DllImport(DLL, CharSet = CharSet.Ansi)] public static extern int SimConnect_AddToDataDefinition(IntPtr h, uint def, string datum, string units, int type, float eps, uint datumId);
        [DllImport(DLL)] public static extern int SimConnect_RequestDataOnSimObject(IntPtr h, uint req, uint def, uint obj, int period, uint flags, uint origin, uint interval, uint limit);
        [DllImport(DLL)] public static extern int SimConnect_SetDataOnSimObject(IntPtr h, uint def, uint obj, uint flags, uint count, uint unitSize, IntPtr data);
        [DllImport(DLL, CharSet = CharSet.Ansi)] public static extern int SimConnect_MapClientEventToSimEvent(IntPtr h, uint ev, string name);
        [DllImport(DLL)] public static extern int SimConnect_TransmitClientEvent(IntPtr h, uint obj, uint ev, uint data, uint group, uint flags);
        [DllImport(DLL)] public static extern int SimConnect_AddClientEventToNotificationGroup(IntPtr h, uint group, uint ev, int maskable);
        [DllImport(DLL)] public static extern int SimConnect_RemoveClientEvent(IntPtr h, uint group, uint ev);
        [DllImport(DLL)] public static extern int SimConnect_SetNotificationGroupPriority(IntPtr h, uint group, uint prio);
        [DllImport(DLL)] public static extern int SimConnect_GetNextDispatch(IntPtr h, out IntPtr data, out uint size);

        public const int FLOAT64 = 4;
        public const int PERIOD_NEVER = 0, PERIOD_SIM_FRAME = 3, PERIOD_SECOND = 4;
        public const uint REQ_CHANGED = 1, REQ_TAGGED = 2, SET_TAGGED = 1;
        public const uint USER = 0;
        public const uint RECV_EXCEPTION = 1, RECV_OPEN = 2, RECV_QUIT = 3, RECV_EVENT = 4, RECV_SIMOBJECT_DATA = 8;
        public const uint PRIO_HIGHEST = 1, PRIO_HIGHEST_MASKABLE = 10000000;
        public const uint EVENT_FLAG_GROUPID_IS_PRIORITY = 0x10;
    }

    /// <summary>companion\inputs.csv: how a control holder's inputs are read and how the host injects them.</summary>
    public class InputMap
    {
        public class Row
        {
            public string Group; public int Index;
            public VarRef Read; public double ReadScale = 1, ReadOffset;
            public string Write; public VarRef WriteVar; public double WriteScale = 1, WriteOffset;
            public List<string> Mask = new List<string>();   // hardware events masked on the host while a remote pilot holds the group
        }
        public readonly List<Row> Rows = new List<Row>();

        public static InputMap Load(string path)
        {
            var m = new InputMap();
            if (!System.IO.File.Exists(path)) return m;
            var rows = SyncList.ReadCsv(path);
            if (rows.Count == 0) return m;
            var hdr = new Dictionary<string, int>();
            for (int i = 0; i < rows[0].Length; i++) hdr[rows[0][i].ToLowerInvariant()] = i;
            Func<string[], string, string> c = (r, n) => { int i; return hdr.TryGetValue(n, out i) && i < r.Length ? r[i] : ""; };
            Func<string, double, double> num = (s, d) => { double v; return double.TryParse(s, System.Globalization.NumberStyles.Float, System.Globalization.CultureInfo.InvariantCulture, out v) ? v : d; };
            foreach (var r in rows.Skip(1))
            {
                var row = new Row { Group = c(r, "group"), Index = (int)num(c(r, "index"), -1) };
                if (row.Group.Length == 0 || row.Index < 0) continue;
                var rd = c(r, "read");
                if (rd.Length > 0)
                    row.Read = rd.StartsWith("L:", StringComparison.OrdinalIgnoreCase)
                        ? new VarRef { Kind = VarKind.LVar, Name = rd, Unit = "number" }
                        : new VarRef { Kind = VarKind.SimVar, Name = rd, Unit = c(r, "read_unit").Length > 0 ? c(r, "read_unit") : "position" };
                row.ReadScale = num(c(r, "read_scale"), 1); row.ReadOffset = num(c(r, "read_offset"), 0);
                var w = c(r, "write");
                if (w.StartsWith("K:", StringComparison.OrdinalIgnoreCase)) row.Write = w.Substring(2).Trim().ToUpperInvariant();
                else if (w.StartsWith("L:", StringComparison.OrdinalIgnoreCase)) row.WriteVar = new VarRef { Kind = VarKind.LVar, Name = w, Unit = "number" };
                else if (w.Length > 0) row.WriteVar = new VarRef { Kind = VarKind.SimVar, Name = w, Unit = c(r, "write_unit").Length > 0 ? c(r, "write_unit") : "position" };
                row.WriteScale = num(c(r, "write_scale"), 1); row.WriteOffset = num(c(r, "write_offset"), 0);
                foreach (var mk in c(r, "mask").Split(new[] { ';', ' ' }, StringSplitOptions.RemoveEmptyEntries))
                    row.Mask.Add((mk.StartsWith("K:", StringComparison.OrdinalIgnoreCase) ? mk.Substring(2) : mk).Trim().ToUpperInvariant());
                m.Rows.Add(row);
            }
            return m;
        }

        public IEnumerable<VarRef> Vars()
        {
            foreach (var r in Rows) { if (r.Read != null) yield return r.Read; if (r.WriteVar != null) yield return r.WriteVar; }
        }

        public int Count(string g) { return Rows.Where(r => r.Group == g).Select(r => r.Index + 1).DefaultIfEmpty(0).Max(); }
    }

    public class SimConnectSim : ISim, IDisposable
    {
        IntPtr h = IntPtr.Zero;
        readonly VarCache cache = new VarCache();
        readonly Stopwatch clk = Stopwatch.StartNew();
        double nextTry;
        bool open;
        public string Status { get; private set; }
        public bool Ready { get { return open && flightOk; } }
        public Action<string> Log = s => { };
        readonly InputMap inputs;
        public bool FreezeGuest = true;

        const uint DEF_FLIGHT = 1, DEF_SETPOS = 2, REQ_FLIGHT = 1;
        const uint DEF_CHUNK0 = 100, REQ_CHUNK0 = 100;
        const int CHUNK = 400;
        const uint GRP_MASK = 1;
        int definedCount, nextChunk;   // cache.Vars already in a periodic request / next definition id
        readonly List<uint> defOfSlot = new List<uint>();                       // slot -> its chunk definition
        readonly Dictionary<uint, Dictionary<int, double>> pendingW = new Dictionary<uint, Dictionary<int, double>>();
        bool grpPrio;
        readonly Dictionary<string, uint> events = new Dictionary<string, uint>();
        readonly Dictionary<uint, string> eventNames = new Dictionary<uint, string>();
        readonly HashSet<string> masked = new HashSet<string>();
        uint nextEvent = 1000;
        double[] fl = new double[FL.Length];
        bool flightOk;
        readonly HashSet<string> excLogged = new HashSet<string>();

        // flight sample definition (index = position in the data block)
        static readonly string[,] FL =
        {
            { "PLANE LATITUDE", "degrees" }, { "PLANE LONGITUDE", "degrees" }, { "PLANE ALTITUDE", "meters" },
            { "PLANE HEADING DEGREES TRUE", "degrees" }, { "PLANE PITCH DEGREES", "degrees" }, { "PLANE BANK DEGREES", "degrees" },
            { "VELOCITY WORLD X", "meters per second" }, { "VELOCITY WORLD Y", "meters per second" }, { "VELOCITY WORLD Z", "meters per second" },
            { "ROTATION VELOCITY BODY X", "degrees per second" }, { "ROTATION VELOCITY BODY Y", "degrees per second" }, { "ROTATION VELOCITY BODY Z", "degrees per second" },
            { "GROUND ALTITUDE", "meters" }, { "PLANE ALT ABOVE GROUND", "meters" },
            { "AIRSPEED INDICATED", "knots" }, { "AIRSPEED TRUE", "meters per second" }, { "VERTICAL SPEED", "feet per minute" },
            { "INDICATED ALTITUDE", "feet" }, { "AIRSPEED MACH", "mach" }, { "TURN INDICATOR RATE", "degrees per second" },
            { "RADIO HEIGHT", "feet" }, { "SIM ON GROUND", "bool" }, { "AMBIENT WIND DIRECTION", "degrees" },
            { "AMBIENT WIND VELOCITY", "knots" }, { "MAGVAR", "degrees" }, { "INCIDENCE ALPHA", "degrees" },
            { "INCIDENCE BETA", "degrees" }, { "G FORCE", "gforce" }, { "GPS GROUND TRUE TRACK", "degrees" },
            { "GROUND VELOCITY", "meters per second" },
            { "TURB ENG N1:1", "percent" }, { "TURB ENG N1:2", "percent" }, { "TURB ENG N2:1", "percent" }, { "TURB ENG N2:2", "percent" },
            { "TURB ENG ITT:1", "celsius" }, { "TURB ENG ITT:2", "celsius" },
            { "GENERAL ENG EXHAUST GAS TEMPERATURE:1", "celsius" }, { "GENERAL ENG EXHAUST GAS TEMPERATURE:2", "celsius" },
            { "ENG FUEL FLOW PPH:1", "pounds per hour" }, { "ENG FUEL FLOW PPH:2", "pounds per hour" },
            { "ENG OIL PRESSURE:1", "psi" }, { "ENG OIL PRESSURE:2", "psi" }, { "ENG OIL TEMPERATURE:1", "celsius" }, { "ENG OIL TEMPERATURE:2", "celsius" },
            { "GENERAL ENG COMBUSTION:1", "bool" }, { "GENERAL ENG COMBUSTION:2", "bool" },
            { "TURB ENG REVERSE NOZZLE PERCENT:1", "percent" }, { "TURB ENG REVERSE NOZZLE PERCENT:2", "percent" },
            { "GENERAL ENG THROTTLE LEVER POSITION:1", "percent" }, { "GENERAL ENG THROTTLE LEVER POSITION:2", "percent" },
            { "APU PCT RPM", "percent" },
            { "FUEL TANK LEFT MAIN QUANTITY", "gallons" }, { "FUEL TANK RIGHT MAIN QUANTITY", "gallons" }, { "FUEL TANK CENTER QUANTITY", "gallons" },
            { "FUEL WEIGHT PER GALLON", "pounds" }, { "TOTAL WEIGHT", "kilograms" },
            { "GEAR CENTER POSITION", "percent over 100" }, { "GEAR LEFT POSITION", "percent over 100" }, { "GEAR RIGHT POSITION", "percent over 100" },
            { "TRAILING EDGE FLAPS LEFT PERCENT", "percent over 100" }, { "LEADING EDGE FLAPS LEFT PERCENT", "percent over 100" },
            { "LIGHT NAV", "bool" }, { "LIGHT BEACON", "bool" }, { "LIGHT STROBE", "bool" }, { "LIGHT LANDING", "bool" },
            { "CONTACT POINT IS ON GROUND:0", "bool" }, { "CONTACT POINT IS ON GROUND:1", "bool" }, { "CONTACT POINT IS ON GROUND:2", "bool" },
            { "ZULU TIME", "seconds" }, { "ZULU DAY OF YEAR", "number" },
        };
        enum F { LAT, LON, ALT, HDG, PITCH, BANK, VX, VY, VZ, RX, RY, RZ, GALT, AGL, IAS, TAS, VS, IALT, MACH, TURN, RA, ONGND, WDIR, WSPD, MAGVAR,
            ALPHA, BETA, G, TRK, GS, N1A, N1B, N2A, N2B, ITTA, ITTB, EGTA, EGTB, FFA, FFB, OPA, OPB, OTA, OTB, BRNA, BRNB, REVA, REVB, THRA, THRB,
            APU, FUELL, FUELR, FUELC, FWPG, TOTAL, GEARC, GEARL, GEARR, FLAP, SLAT, LNAV, LBCN, LSTR, LLDG, CP0, CP1, CP2, ZULU, DOY }

        static readonly string[,] SETPOS =
        {
            { "PLANE LATITUDE", "degrees" }, { "PLANE LONGITUDE", "degrees" }, { "PLANE ALTITUDE", "meters" },
            { "PLANE PITCH DEGREES", "degrees" }, { "PLANE BANK DEGREES", "degrees" }, { "PLANE HEADING DEGREES TRUE", "degrees" },
            { "VELOCITY WORLD X", "meters per second" }, { "VELOCITY WORLD Y", "meters per second" }, { "VELOCITY WORLD Z", "meters per second" },
            { "ROTATION VELOCITY BODY X", "degrees per second" }, { "ROTATION VELOCITY BODY Y", "degrees per second" }, { "ROTATION VELOCITY BODY Z", "degrees per second" },
        };

        public SimConnectSim(InputMap inputs)
        {
            this.inputs = inputs ?? new InputMap();
            Status = "waiting for MSFS";
            Register(this.inputs.Vars());
        }

        double Now { get { return clk.Elapsed.TotalSeconds; } }

        public void Register(IEnumerable<VarRef> vars)
        {
            foreach (var v in vars) cache.Intern(v);
            if (open) DefineChunks();
        }

        void TryOpen()
        {
            if (open || Now < nextTry) return;
            nextTry = Now + 5;
            IntPtr hh;
            int hr;
            try { hr = SC.SimConnect_Open(out hh, "Tu-154M Shared Cockpit", IntPtr.Zero, 0, IntPtr.Zero, 0); }
            catch (DllNotFoundException) { Status = "SimConnect.dll missing next to the exe"; return; }
            if (hr != 0) { Status = "waiting for MSFS"; return; }
            h = hh; open = true; Status = "connected to MSFS";
            definedCount = 0; nextChunk = 0; defOfSlot.Clear(); pendingW.Clear(); grpPrio = false; events.Clear(); eventNames.Clear(); masked.Clear(); flightOk = false;
            for (int i = 0; i < FL.GetLength(0); i++) SC.SimConnect_AddToDataDefinition(h, DEF_FLIGHT, FL[i, 0], FL[i, 1], SC.FLOAT64, 0, (uint)i);
            SC.SimConnect_RequestDataOnSimObject(h, REQ_FLIGHT, DEF_FLIGHT, SC.USER, SC.PERIOD_SIM_FRAME, 0, 0, 0, 0);
            for (int i = 0; i < SETPOS.GetLength(0); i++) SC.SimConnect_AddToDataDefinition(h, DEF_SETPOS, SETPOS[i, 0], SETPOS[i, 1], SC.FLOAT64, 0, (uint)i);
            DefineChunks();
            Log("tu154sc: SimConnect open");
        }

        /// <summary>Variables registered since the last call get new definitions (never appended to a running request).</summary>
        void DefineChunks()
        {
            int n = cache.Vars.Count;
            while (definedCount < n)
            {
                int from = definedCount, to = Math.Min(n, from + CHUNK);
                uint def = DEF_CHUNK0 + (uint)nextChunk, req = REQ_CHUNK0 + (uint)nextChunk;
                nextChunk++;
                for (int i = from; i < to; i++)
                {
                    var v = cache.Vars[i];
                    SC.SimConnect_AddToDataDefinition(h, def, v.Kind == VarKind.Event ? "L:T154X_tu154sc_unused" : v.Name, v.Unit, SC.FLOAT64, 0, (uint)i);
                    while (defOfSlot.Count <= i) defOfSlot.Add(0);
                    defOfSlot[i] = def;
                }
                SC.SimConnect_RequestDataOnSimObject(h, req, def, SC.USER, SC.PERIOD_SIM_FRAME, SC.REQ_CHANGED | SC.REQ_TAGGED, 0, 0, 0);
                definedCount = to;
            }
        }

        void Close(string why)
        {
            if (h != IntPtr.Zero) try { SC.SimConnect_Close(h); } catch (Exception) { }
            h = IntPtr.Zero; open = false; flightOk = false;
            Status = why;
            Log("tu154sc: SimConnect closed: " + why);
        }

        public void Pump()
        {
            TryOpen();
            if (!open) return;
            FlushWrites();
            for (int guard = 0; guard < 2000; guard++)
            {
                IntPtr p; uint sz;
                int hr = SC.SimConnect_GetNextDispatch(h, out p, out sz);
                if (hr != 0 || p == IntPtr.Zero) break;
                uint id = (uint)Marshal.ReadInt32(p, 8);
                switch (id)
                {
                    case SC.RECV_QUIT: Close("MSFS quit"); return;
                    case SC.RECV_EXCEPTION:
                        {
                            uint ex = (uint)Marshal.ReadInt32(p, 12), idx = (uint)Marshal.ReadInt32(p, 20);
                            var k = ex + "/" + idx;
                            if (excLogged.Add(k)) Log("tu154sc: SimConnect exception " + ex + " (parameter " + idx + ")");
                            break;
                        }
                    case SC.RECV_EVENT:
                        break;          // masked hardware events are swallowed (they belong to the remote holder)
                    case SC.RECV_SIMOBJECT_DATA:
                        {
                            uint req = (uint)Marshal.ReadInt32(p, 12);
                            uint flags = (uint)Marshal.ReadInt32(p, 24);
                            uint count = (uint)Marshal.ReadInt32(p, 36);
                            if (req == REQ_FLIGHT)
                            {
                                for (int i = 0; i < Math.Min(count, (uint)fl.Length); i++) fl[i] = BitConverter.Int64BitsToDouble(Marshal.ReadInt64(p, 40 + 8 * i));
                                flightOk = true;
                            }
                            else if (req >= REQ_CHUNK0 && (flags & SC.REQ_TAGGED) != 0)
                            {
                                int off = 40;
                                double now = Now;
                                for (int i = 0; i < count && off + 12 <= sz; i++, off += 12)
                                {
                                    int slot = Marshal.ReadInt32(p, off);
                                    double v = BitConverter.Int64BitsToDouble(Marshal.ReadInt64(p, off + 4));
                                    cache.FromSim(slot, v, now);
                                }
                            }
                            break;
                        }
                }
            }
        }

        public double? Read(VarRef v) { if (v.Slot < 0) cache.Intern(v); return cache.Get(v); }

        public void Write(VarRef v, double value)
        {
            if (v.Slot < 0) { cache.Intern(v); if (open) DefineChunks(); }
            if (double.IsNaN(value) || double.IsInfinity(value)) return;
            cache.Wrote(v, value, Now);
            if (!open) return;
            if (v.Setter != null)
            {
                FireEvent(v.Setter.Substring(2), unchecked((uint)(int)Math.Round(value * v.SetScale)));
                return;
            }
            if (v.Slot >= defOfSlot.Count || defOfSlot[v.Slot] == 0) DefineChunks();
            uint def = defOfSlot[v.Slot];
            Dictionary<int, double> d;
            if (!pendingW.TryGetValue(def, out d)) pendingW[def] = d = new Dictionary<int, double>();
            d[v.Slot] = value;
        }

        /// <summary>Buffered writes go out as one tagged SetData per chunk definition ((datum id, double) pairs).</summary>
        void FlushWrites()
        {
            if (!open || pendingW.Count == 0) return;
            foreach (var kv in pendingW)
            {
                if (kv.Value.Count == 0) continue;
                int n = kv.Value.Count, size = 12 * n;
                var buf = Marshal.AllocHGlobal(size);
                try
                {
                    int off = 0;
                    foreach (var w in kv.Value)
                    {
                        Marshal.WriteInt32(buf, off, w.Key);
                        Marshal.WriteInt64(buf, off + 4, BitConverter.DoubleToInt64Bits(w.Value));
                        off += 12;
                    }
                    SC.SimConnect_SetDataOnSimObject(h, kv.Key, SC.USER, SC.SET_TAGGED, 1, (uint)size, buf);
                }
                finally { Marshal.FreeHGlobal(buf); }
            }
            pendingW.Clear();
        }

        uint EventId(string name)
        {
            uint id;
            if (events.TryGetValue(name, out id)) return id;
            id = nextEvent++;
            SC.SimConnect_MapClientEventToSimEvent(h, id, name);
            events[name] = id; eventNames[id] = name;
            return id;
        }

        public void FireEvent(string k, uint data)
        {
            if (!open) return;
            // below our own masking group, so an injected axis is not swallowed by it
            SC.SimConnect_TransmitClientEvent(h, SC.USER, EventId(k), data, SC.PRIO_HIGHEST_MASKABLE + 1, SC.EVENT_FLAG_GROUPID_IS_PRIORITY);
        }

        double F_(F i) { return fl[(int)i]; }

        public FlightSample GetFlight()
        {
            if (!flightOk) return null;
            var s = new FlightSample
            {
                Lat = F_(F.LAT), Lon = F_(F.LON), AltM = F_(F.ALT), Hdg = (F_(F.HDG) % 360 + 360) % 360,
                Pitch = -F_(F.PITCH),            // VERIFY: MSFS pitch is positive nose DOWN
                Bank = -F_(F.BANK),              // VERIFY: MSFS bank is positive LEFT wing down
                VE = F_(F.VX), VU = F_(F.VY), VN = F_(F.VZ),
                Q = -F_(F.RX), R = F_(F.RY), P = -F_(F.RZ),   // VERIFY body-rate signs
                GroundAltM = F_(F.GALT), Agl = F_(F.AGL),
            };
            var x = s.X;
            x["ias"] = F_(F.IAS); x["tas"] = F_(F.TAS); x["vs_fpm"] = F_(F.VS); x["alt_ft"] = F_(F.IALT); x["mach"] = F_(F.MACH);
            x["turn_dps"] = F_(F.TURN); x["ra_ft"] = F_(F.RA); x["on_ground"] = F_(F.ONGND); x["slip"] = F_(F.BETA);
            x["wind_dir_mag"] = ((F_(F.WDIR) - F_(F.MAGVAR)) % 360 + 360) % 360; x["wind_kts"] = F_(F.WSPD);
            x["alpha"] = F_(F.ALPHA); x["beta"] = F_(F.BETA); x["g_nrml"] = F_(F.G); x["g_axil"] = 0; x["g_side"] = 0;
            x["vh_ind"] = F_(F.VY); x["hpath"] = F_(F.TRK); x["gs"] = F_(F.GS); x["y_agl"] = F_(F.AGL);
            x["on_ground_0"] = F_(F.CP0); x["on_ground_1"] = F_(F.CP1); x["on_ground_2"] = F_(F.CP2);
            x["on_ground_any"] = Math.Max(F_(F.CP0), Math.Max(F_(F.CP1), F_(F.CP2))); x["on_ground_all"] = Math.Min(F_(F.CP0), Math.Min(F_(F.CP1), F_(F.CP2)));
            x["n1_0"] = F_(F.N1A); x["n1_1"] = F_(F.N1B); x["n2_0"] = F_(F.N2A); x["n2_1"] = F_(F.N2B);
            x["itt_0"] = F_(F.ITTA); x["itt_1"] = F_(F.ITTB); x["egt_0"] = F_(F.EGTA); x["egt_1"] = F_(F.EGTB);
            x["ff_0"] = F_(F.FFA) * 0.45359237 / 3600; x["ff_1"] = F_(F.FFB) * 0.45359237 / 3600;
            x["oil_p_0"] = F_(F.OPA); x["oil_p_1"] = F_(F.OPB); x["oil_t_0"] = F_(F.OTA); x["oil_t_1"] = F_(F.OTB);
            x["burning_0"] = F_(F.BRNA); x["burning_1"] = F_(F.BRNB);
            x["rev_0"] = F_(F.REVA) / 100; x["rev_1"] = F_(F.REVB) / 100;
            x["thr_use_0"] = F_(F.THRA) / 100; x["thr_use_1"] = F_(F.THRB) / 100;
            x["apu_n1"] = F_(F.APU);
            double kgPerGal = F_(F.FWPG) * 0.45359237;
            x["fuel_kg_0"] = F_(F.FUELL) * kgPerGal; x["fuel_kg_1"] = F_(F.FUELR) * kgPerGal; x["fuel_kg_2"] = F_(F.FUELC) * kgPerGal;
            x["total_kg"] = F_(F.TOTAL);
            x["gear_0"] = F_(F.GEARC); x["gear_1"] = F_(F.GEARL); x["gear_2"] = F_(F.GEARR);
            x["flap"] = F_(F.FLAP); x["slat"] = F_(F.SLAT);
            x["light_nav"] = F_(F.LNAV); x["light_beacon"] = F_(F.LBCN);
            x["light_strobe_0"] = F_(F.LSTR); x["light_strobe_1"] = F_(F.LSTR);
            x["light_landing_0"] = F_(F.LLDG); x["light_landing_1"] = F_(F.LLDG); x["light_landing_2"] = F_(F.LLDG);
            return s;
        }

        double[] posBuf = new double[12];

        public void SetFlight(FlightSample s)
        {
            if (!open) return;
            posBuf[0] = s.Lat; posBuf[1] = s.Lon; posBuf[2] = s.AltM;
            posBuf[3] = -s.Pitch; posBuf[4] = -s.Bank; posBuf[5] = s.Hdg;       // VERIFY signs (see GetFlight)
            posBuf[6] = s.VE; posBuf[7] = s.VU; posBuf[8] = s.VN;
            posBuf[9] = -s.Q; posBuf[10] = s.R; posBuf[11] = -s.P;
            var buf = Marshal.AllocHGlobal(8 * posBuf.Length);
            try
            {
                for (int i = 0; i < posBuf.Length; i++) Marshal.WriteInt64(buf, 8 * i, BitConverter.DoubleToInt64Bits(posBuf[i]));
                SC.SimConnect_SetDataOnSimObject(h, DEF_SETPOS, SC.USER, 0, 0, (uint)(8 * posBuf.Length), buf);
            }
            finally { Marshal.FreeHGlobal(buf); }
        }

        bool guest;
        public void SetGuestMode(bool on)
        {
            guest = on;
            if (!open || !FreezeGuest) return;
            uint d = on ? 1u : 0u;
            FireEvent("FREEZE_LATITUDE_LONGITUDE_SET", d);
            FireEvent("FREEZE_ALTITUDE_SET", d);
            FireEvent("FREEZE_ATTITUDE_SET", d);
        }

        public List<object> ReadInputs(string group)
        {
            int n = inputs.Count(group);
            if (n == 0) return null;
            var o = new List<object>();
            for (int i = 0; i < n; i++) o.Add(null);
            foreach (var r in inputs.Rows.Where(r => r.Group == group && r.Read != null))
            {
                var v = Read(r.Read);
                if (v.HasValue) o[r.Index] = Math.Round(v.Value * r.ReadScale + r.ReadOffset, 5);
            }
            // indices the XP plugin always fills (all but the yoke speedbrake slot 6) are sent as 0 rather than null
            for (int i = 0; i < n; i++) if (o[i] == null && !(group == "yoke" && i == 6)) o[i] = 0.0;
            return o;
        }

        public void InjectInputs(string group, List<object> vals)
        {
            foreach (var r in inputs.Rows.Where(r => r.Group == group))
            {
                foreach (var mk in r.Mask)
                    if (open && masked.Add(mk))
                    {
                        SC.SimConnect_AddClientEventToNotificationGroup(h, GRP_MASK, EventId(mk), 1);
                        if (!grpPrio) { SC.SimConnect_SetNotificationGroupPriority(h, GRP_MASK, SC.PRIO_HIGHEST_MASKABLE); grpPrio = true; }
                    }
                if (r.Index >= vals.Count || !(vals[r.Index] is double)) continue;
                double v = (double)vals[r.Index];
                if (double.IsNaN(v) || double.IsInfinity(v)) continue;
                v = Math.Max(-1.0, Math.Min(1.0, v));
                double w = v * r.WriteScale + r.WriteOffset;
                if (r.Write != null) FireEvent(r.Write, unchecked((uint)(int)Math.Round(w)));
                else if (r.WriteVar != null) Write(r.WriteVar, w);
            }
        }

        public void ReleaseInputs(string group)
        {
            if (!open) return;
            foreach (var r in inputs.Rows.Where(r => r.Group == group))
                foreach (var mk in r.Mask)
                    if (masked.Remove(mk)) SC.SimConnect_RemoveClientEvent(h, GRP_MASK, EventId(mk));
        }

        public double ZuluSec { get { return F_(F.ZULU); } }
        public int DayOfYear { get { return Math.Max(0, (int)F_(F.DOY) - 1); } }

        public void SetTime(double z, int d)
        {
            if (!flightOk) return;
            double dz = ((z - ZuluSec + 43200) % 86400 + 86400) % 86400 - 43200;
            if (Math.Abs(dz) > 60)        // MSFS sets the clock by hour / minute only
            {
                int t = (int)(((z % 86400) + 86400) % 86400);
                FireEvent("ZULU_HOURS_SET", (uint)(t / 3600));
                FireEvent("ZULU_MINUTES_SET", (uint)(t / 60 % 60));
            }
            if (d >= 0 && d != DayOfYear) FireEvent("ZULU_DAY_SET", (uint)(d + 1));
        }

        public void Dispose() { Close("closed"); }
    }
}
