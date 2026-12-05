// Ties one engine and one simulator layer together. All engine work runs on one thread: either the companion's own
// loop (app) or the caller's Step() (tests). Other threads (UI) post actions with Do().
using System;
using System.Collections.Concurrent;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Threading;

namespace T154SC
{
    public class Options
    {
        public string Server = "";   // no default: from --server or the local settings.json
        public string Name = "Pilot";
        public string CfgPath;             // sync.cfg (byte copy of the X-Plane plugin's list)
        public string MapCsv;              // sc_map.csv (entry -> MSFS variable)
        public string NativeCsv;           // native_sync.csv (optional SimVar overrides)
        public string InputsCsv;           // inputs.csv
        public bool Mock;
        public bool FreezeGuest = true;

        public static string BaseDir { get { return AppDomain.CurrentDomain.BaseDirectory; } }

        /// <summary>Default file locations: next to the exe, else the source tree (sc\bin\..).</summary>
        public void Defaults()
        {
            Func<string, string> first = n => new[] { Path.Combine(BaseDir, n), Path.Combine(BaseDir, "..", n) }
                .Select(Path.GetFullPath).FirstOrDefault(File.Exists);
            if (CfgPath == null) CfgPath = first("sync.cfg") ?? Path.Combine(BaseDir, "sync.cfg");
            if (MapCsv == null) MapCsv = first("sc_map.csv") ?? Path.Combine(BaseDir, "sc_map.csv");
            if (NativeCsv == null) NativeCsv = first("native_sync.csv");
            if (InputsCsv == null) InputsCsv = first("inputs.csv");
        }

        public void ServerAddr(out string host, out int port)
        {
            var s = (Server ?? "").Trim();
            int i = s.LastIndexOf(':');
            host = i > 0 ? s.Substring(0, i) : s;
            if (i <= 0 || !int.TryParse(s.Substring(i + 1), out port)) port = 0;
            // empty host = not configured (connect fails with a clear message)
        }
    }

    public class Companion
    {
        public readonly Options Opt;
        public readonly ISim Sim;
        public readonly Engine Eng;
        public readonly SyncList Cfg;
        readonly ConcurrentQueue<Action> todo = new ConcurrentQueue<Action>();
        readonly Stopwatch clk = Stopwatch.StartNew();
        double last;
        Thread loop;
        volatile bool running;
        public Action<string> Log;
        public Func<ILink> LinkFactory;     // tests: in-process links

        public Companion(Options o, ISim sim = null, Action<string> log = null)
        {
            Opt = o;
            Log = log ?? (s => Trace.WriteLine(s));
            if (!File.Exists(o.CfgPath)) throw new FileNotFoundException("sync.cfg not found: " + o.CfgPath);
            if (!File.Exists(o.MapCsv)) throw new FileNotFoundException("sc_map.csv not found: " + o.MapCsv);
            Cfg = SyncList.Load(o.CfgPath, o.MapCsv, o.NativeCsv);
            if (sim == null)
            {
                if (o.Mock) sim = new MockSim();
                else
                {
                    var scs = new SimConnectSim(InputMap.Load(o.InputsCsv)) { FreezeGuest = o.FreezeGuest };
                    scs.Log = s => Log(s);
                    sim = scs;
                }
            }
            Sim = sim;
            Eng = new Engine(Cfg, sim) { Name = o.Name, Log = s => Log(s) };
            Log(string.Format("tu154sc: sync list {0} entries ({1} bound), digest {2}", Cfg.All.Count, Cfg.Bound, Cfg.Digest));
            foreach (var w in Cfg.Warnings.Take(40)) Log("tu154sc: " + w);
            if (Cfg.Warnings.Count > 40) Log("tu154sc: ... " + (Cfg.Warnings.Count - 40) + " more warnings");
        }

        public void Do(Action a) { todo.Enqueue(a); }

        ILink MakeLink()
        {
            if (LinkFactory != null) return LinkFactory();
            string host; int port;
            Opt.ServerAddr(out host, out port);
            return new NetClient(host, port, Eng.Hello);
        }

        public void Host() { Do(() => Eng.Start("host", MakeLink())); }
        public void Join(string code) { Do(() => Eng.Start("guest", MakeLink(), Engine.CleanCode(code))); }
        public void Leave() { Do(() => Eng.Stop(true)); }

        public double Now { get { return clk.Elapsed.TotalSeconds; } }

        /// <summary>One engine step (call ~60 times per second).</summary>
        public void Step(double now, double dt)
        {
            Action a;
            while (todo.TryDequeue(out a))
            {
                try { a(); } catch (Exception ex) { Log("tu154sc: " + ex.Message); }
            }
            Sim.Pump();
            Eng.Tick(now, dt);
        }

        public void StartLoop()
        {
            running = true;
            loop = new Thread(() =>
            {
                last = Now;
                while (running)
                {
                    double n = Now;
                    try
                    {
                        var ms = Sim as MockSim;
                        if (ms != null) ms.Step(n - last);
                        Step(n, n - last);
                    }
                    catch (Exception ex) { Log("tu154sc: loop: " + ex); }
                    last = n;
                    Thread.Sleep(15);
                }
            }) { IsBackground = true, Name = "tu154sc-engine" };
            loop.Start();
        }

        public void Shutdown()
        {
            Do(() => Eng.Stop(true));
            Thread.Sleep(100);
            running = false;
            if (loop != null) loop.Join(1000);
            var d = Sim as IDisposable;
            if (d != null) d.Dispose();
        }
    }
}
