// T154SharedCockpit.exe: small window (or --headless console) around Companion.
using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Threading;
using System.Windows.Forms;

namespace T154SC
{
    public static class App
    {
        const string USAGE = @"Tu-154M Shared Cockpit companion for MSFS 2024 (wire-compatible with the X-Plane tu154sc plugin 3.5)
  T154SharedCockpit.exe [options]
    --server host:port     relay host:port (no default - e.g. relay.example.org:PORT; saved in the local settings.json)
    --name NAME            your display name
    --host                 start hosting at once            --join CODE   join at once
    --no-freeze            guest: do not freeze the flight model (only re-position)
    --cfg PATH             sync.cfg (default next to the exe)   --map PATH  sc_map.csv
    --mock                 no simulator (offline test of the network side)
    --headless             console only, no window
    --write-lvars PATH     write the companion's own L:var table (contract\lvars_sc.csv) and exit";

        [System.Runtime.InteropServices.DllImport("kernel32.dll")] static extern bool AttachConsole(int pid);

        [STAThread]
        public static int Main(string[] args)
        {
            if (args.Contains("--headless") || args.Contains("--write-lvars")) AttachConsole(-1);
            var o = new Options();
            var st = Settings.Load();
            o.Server = st.Server; o.Name = st.Name;
            bool headless = false; string join = null; bool host = false;
            for (int i = 0; i < args.Length; i++)
            {
                string a = args[i];
                Func<string> next = () => i + 1 < args.Length ? args[++i] : "";
                switch (a)
                {
                    case "--server": o.Server = next(); break;
                    case "--name": o.Name = next(); break;
                    case "--host": host = true; break;
                    case "--join": join = next(); break;
                    case "--no-freeze": o.FreezeGuest = false; break;
                    case "--cfg": o.CfgPath = next(); break;
                    case "--map": o.MapCsv = next(); break;
                    case "--mock": o.Mock = true; break;
                    case "--headless": headless = true; break;
                    case "--write-lvars":
                        File.WriteAllText(next(), ScVars.ContractCsv());
                        return 0;
                    case "-h": case "--help": case "/?":
                        if (headless) Console.WriteLine(USAGE); else MessageBox.Show(USAGE, "Tu-154M Shared Cockpit");
                        return 0;
                    default:
                        Console.Error.WriteLine("unknown option " + a);
                        return 2;
                }
            }
            o.Defaults();
            if (headless) return RunHeadless(o, host, join);
            Application.EnableVisualStyles();
            var log = new List<string>();
            Companion c;
            try { c = new Companion(o, null, s => { lock (log) { log.Add(s); if (log.Count > 500) log.RemoveAt(0); } }); }
            catch (Exception ex) { MessageBox.Show(ex.Message, "Tu-154M Shared Cockpit"); return 1; }
            c.StartLoop();
            if (host) c.Host(); else if (join != null) c.Join(join);
            Application.Run(new MainForm(c, st, log));
            c.Shutdown();
            return 0;
        }

        /// <summary>Mock-simulator console commands (coordinator's one-sim test: the mock plays the other PC).</summary>
        static void MockCommand(Companion c, MockSim ms, string line)
        {
            var a = line.Split(new[] { ' ' }, StringSplitOptions.RemoveEmptyEntries);
            if (a.Length == 0) return;
            Func<int, double> d = i => double.Parse(a[i], System.Globalization.CultureInfo.InvariantCulture);
            Func<string, VarRef> find = n => c.Cfg.All.Where(e => e.Var != null).Select(e => e.Var)
                .Concat(ScVars.All).FirstOrDefault(v => string.Equals(v.Name, n, StringComparison.OrdinalIgnoreCase) ||
                                                        string.Equals("A:" + v.Name, n, StringComparison.OrdinalIgnoreCase));
            try
            {
                switch (a[0])
                {
                    case "get":
                        {
                            var n = line.Substring(4).Trim(); var v = find(n);
                            Console.WriteLine(v == null ? n + ": not in the sync list" : v.Name + " = " + c.Sim.Read(v));
                            break;
                        }
                    case "set":
                        {
                            var n = string.Join(" ", a.Skip(1).Take(a.Length - 2)); var v = find(n);
                            if (v == null) { Console.WriteLine(n + ": not in the sync list"); break; }
                            ms.SimSet(v.Name, d(a.Length - 1));
                            Console.WriteLine("set " + v.Name + " = " + a[a.Length - 1]);
                            break;
                        }
                    case "axis":
                        {
                            var l = a[1] == "thr" ? ms.HwThr : ms.HwYoke;
                            l[int.Parse(a[2])] = d(3);
                            break;
                        }
                    case "speed": ms.Speed = d(1); break;
                    case "climb": ms.ClimbMs = d(1); break;
                    case "att": ms.Flight.Pitch = d(1); ms.Flight.Bank = d(2); break;
                    case "hdg": ms.Flight.Hdg = d(1); break;
                    case "pos":
                        {
                            var f = ms.GetFlight();
                            Console.WriteLine(string.Format(System.Globalization.CultureInfo.InvariantCulture,
                                "{0}: lat {1:F6} lon {2:F6} alt {3:F1} m hdg {4:F1} pitch {5:F1} bank {6:F1} (placements {7})",
                                ms.GuestMode ? "placed by host" : "mock aircraft", f.Lat, f.Lon, f.AltM, f.Hdg, f.Pitch, f.Bank, ms.Placements));
                            break;
                        }
                    case "lamp": Console.WriteLine("status lamp " + c.Sim.Read(ScVars.STATUS) + " role " + c.Sim.Read(ScVars.ROLE) + " yoke " + c.Sim.Read(ScVars.YOKE) + " thr " + c.Sim.Read(ScVars.THR)); break;
                    case "events": Console.WriteLine(string.Join(", ", ms.EventsFired.Skip(Math.Max(0, ms.EventsFired.Count - 30)))); break;
                    case "inputs":
                        foreach (var kv in ms.Injected) Console.WriteLine("injected " + kv.Key + ": " + Json.Write(kv.Value));
                        break;
                    default: Console.WriteLine("unknown command " + a[0]); break;
                }
            }
            catch (Exception ex) { Console.WriteLine("error: " + ex.Message); }
        }

        static int RunHeadless(Options o, bool host, string join)
        {
            var c = new Companion(o, null, s => Console.WriteLine(DateTime.Now.ToString("HH:mm:ss ") + s));
            c.StartLoop();
            if (host) c.Host(); else if (join != null) c.Join(join);
            Console.WriteLine("commands: host | join CODE | leave | yoke | thr | give | keep | status | quit" +
                (c.Sim is MockSim ? "\n  mock: inputs | get NAME | set NAME V | axis yoke|thr INDEX V | speed MS | climb MS | att PITCH BANK | hdg DEG | pos | events | lamp" : ""));
            string lastCode = null;
            new Thread(() =>
            {
                while (true)
                {
                    Thread.Sleep(1000);
                    var code = c.Eng.Code;
                    if (code != null && code != lastCode && c.Eng.Role == "host") { lastCode = code; Console.WriteLine("SESSION CODE: " + Engine.FormatCode(code)); }
                }
            }) { IsBackground = true }.Start();
            string line;
            while ((line = Console.ReadLine()) != null)
            {
                var p = line.Trim().Split(new[] { ' ' }, 2);
                switch (p[0])
                {
                    case "host": c.Host(); break;
                    case "join": if (p.Length > 1) c.Join(p[1]); break;
                    case "leave": c.Leave(); break;
                    case "yoke": case "thr": var w = p[0]; c.Do(() => c.Eng.Request(w)); break;
                    case "give": case "keep":
                        bool give = p[0] == "give";
                        c.Do(() => { var r = c.Eng.Requests.FirstOrDefault(); if (r != null) c.Eng.Answer(r, give); });
                        break;
                    case "status": Console.WriteLine(Json.Write(c.Eng.Summary()) + " sim: " + c.Sim.Status); break;
                    default:
                        var ms = c.Sim as MockSim;
                        var cmdLine = line.Trim();
                        if (ms != null) c.Do(() => MockCommand(c, ms, cmdLine));
                        break;
                    case "quit": c.Shutdown(); return 0;
                }
            }
            c.Shutdown();
            return 0;
        }
    }

    /// <summary>settings.json next to the exe (server, name). Never holds credentials.</summary>
    public class Settings
    {
        public string Server = "", Name = "Pilot";
        static string Path_ { get { return Path.Combine(Options.BaseDir, "settings.json"); } }

        public static Settings Load()
        {
            var s = new Settings();
            try
            {
                var m = Json.Parse(File.ReadAllText(Path_)) as Dictionary<string, object>;
                s.Server = Json.S(m, "server") ?? s.Server;
                s.Name = Json.S(m, "name") ?? s.Name;
            }
            catch (Exception) { }
            return s;
        }

        public void Save()
        {
            try { File.WriteAllText(Path_, Json.Write(Json.Obj("server", Server, "name", Name))); } catch (Exception) { }
        }
    }

    class MainForm : Form
    {
        readonly Companion c;
        readonly Settings st;
        readonly List<string> log;
        readonly TextBox server = new TextBox(), name = new TextBox(), code = new TextBox();
        readonly Label status = new Label(), sim = new Label(), ctl = new Label(), req = new Label();
        readonly Button bHost = new Button(), bJoin = new Button(), bLeave = new Button(), bCopy = new Button(),
            bYoke = new Button(), bThr = new Button(), bGive = new Button(), bKeep = new Button(), bTake = new Button();
        readonly ListBox lb = new ListBox();
        int logShown;

        public MainForm(Companion c, Settings st, List<string> log)
        {
            this.c = c; this.st = st; this.log = log;
            Text = "Tu-154M Shared Cockpit (MSFS 2024) " + Engine.BUILD + " - X-Plane tu154sc " + Engine.VERSION + " compatible";
            ClientSize = new Size(520, 470);
            Font = new Font("Segoe UI", 9f);
            int y = 10;
            Func<string, int, Label> lab = (txt, yy) => { var l = new Label { Text = txt, Left = 10, Top = yy + 3, Width = 70 }; Controls.Add(l); return l; };
            lab("Relay", y); server.SetBounds(80, y, 200, 23); server.Text = st.Server; Controls.Add(server);
            lab("Name", y + 30); name.SetBounds(80, y + 30, 200, 23); name.Text = st.Name; Controls.Add(name);
            Btn(bHost, "HOST SESSION", 300, y, 200, () => { Save(); c.Host(); });
            lab("Code", y + 64); code.SetBounds(80, y + 64, 200, 23); code.CharacterCasing = CharacterCasing.Upper; Controls.Add(code);
            Btn(bJoin, "JOIN AS GUEST", 300, y + 62, 200, () => { Save(); c.Join(code.Text); });
            Btn(bCopy, "Copy code", 300, y + 30, 95, () => { if (c.Eng.Code != null) Clipboard.SetText(Engine.FormatCode(c.Eng.Code)); });
            Btn(bLeave, "Leave", 405, y + 30, 95, () => c.Leave());
            status.SetBounds(10, y + 100, 500, 40); Controls.Add(status);
            sim.SetBounds(10, y + 140, 500, 20); Controls.Add(sim);
            ctl.SetBounds(10, y + 164, 500, 20); Controls.Add(ctl);
            Btn(bYoke, "Request YOKE", 10, y + 188, 120, () => c.Do(() => c.Eng.Request("yoke")));
            Btn(bThr, "Request THR", 135, y + 188, 120, () => c.Do(() => c.Eng.Request("thr")));
            Btn(bTake, "Take back (host)", 260, y + 188, 130, () => c.Do(() => { c.Eng.Force("yoke"); c.Eng.Force("thr"); }));
            req.SetBounds(10, y + 222, 300, 20); Controls.Add(req);
            Btn(bGive, "GIVE", 320, y + 218, 85, () => Answer(true));
            Btn(bKeep, "KEEP", 415, y + 218, 85, () => Answer(false));
            lb.SetBounds(10, y + 252, 500, 200); lb.HorizontalScrollbar = true; Controls.Add(lb);
            var t = new System.Windows.Forms.Timer { Interval = 250 };
            t.Tick += (s, e) => Refresh_();
            t.Start();
        }

        void Btn(Button b, string text, int x, int y, int w, Action a)
        {
            b.Text = text; b.SetBounds(x, y, w, 26); b.Click += (s, e) => a(); Controls.Add(b);
        }

        void Save()
        {
            st.Server = server.Text.Trim(); st.Name = name.Text.Trim().Length > 0 ? name.Text.Trim() : "Pilot";
            st.Save();
            c.Opt.Server = st.Server; c.Opt.Name = st.Name;
            c.Do(() => c.Eng.Name = st.Name);
        }

        void Answer(bool give)
        {
            c.Do(() => { var r = c.Eng.Requests.FirstOrDefault(); if (r != null) c.Eng.Answer(r, give); });
        }

        void Refresh_()
        {
            var e = c.Eng;
            var s = e.Summary();
            string role = e.Role ?? "no session";
            status.Text = string.Format("{0}  {1}  code {2}  ping {3} ms{4}\r\nsync list {5} ({6}/{7} bound, {8}){9}", role.ToUpperInvariant(), e.Status,
                e.Code != null ? Engine.FormatCode(e.Code) : "-", s["rtt"] ?? "-", e.Role == "guest" ? (e.Synced ? "  SYNCED" : "  waiting for snapshot") : "",
                c.Cfg.Mode, c.Cfg.Bound, c.Cfg.All.Count, c.Cfg.Digest, e.LastError != null ? "  !! " + e.LastError : "");
            sim.Text = "Simulator: " + c.Sim.Status + "   cockpit lamp L:T154X_tu154sc_status = " + c.Sim.Read(ScVars.STATUS);
            if (e.Role != null && e.MyId.HasValue)
                ctl.Text = "YOKE: " + (e.Has("yoke") ? "YOU" : e.NameOf(e.Owners["yoke"])) + "    THROTTLES: " + (e.Has("thr") ? "YOU" : e.NameOf(e.Owners["thr"])) +
                           "    crew: " + string.Join(", ", e.Members.Select(m => Json.S(m, "name") + (Json.B(m, "online") ? "" : " (offline)")));
            else ctl.Text = "";
            var r = e.Requests.FirstOrDefault();
            req.Text = r != null ? r["name"] + " asks for the " + ((string)r["what"] == "yoke" ? "YOKE" : "THROTTLES") : "";
            bGive.Enabled = bKeep.Enabled = r != null;
            bHost.Enabled = bJoin.Enabled = e.Role == null;
            bLeave.Enabled = e.Role != null;
            bTake.Enabled = e.Role == "host";
            lock (log)
            {
                for (; logShown < log.Count; logShown++) lb.Items.Add(log[logShown]);
                if (log.Count < logShown) logShown = log.Count;
            }
            while (lb.Items.Count > 400) lb.Items.RemoveAt(0);
            if (lb.Items.Count > 0) lb.TopIndex = lb.Items.Count - 1;
        }
    }
}
