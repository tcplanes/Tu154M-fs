// Background relay client = netclient.py: one reader thread, one writer thread, automatic reconnect with backoff,
// ping every 2 s, "server silent" after 12 s. The engine thread never touches the socket: Send() queues, Poll() drains.
// Link events arrive as pseudo messages {"t":"_link","up":bool,"why":str}.
using System;
using System.Collections.Concurrent;
using System.Collections.Generic;
using System.Diagnostics;
using System.Net.Sockets;
using System.Threading;

namespace T154SC
{
    public interface ILink
    {
        bool Send(Dictionary<string, object> obj);
        List<Dictionary<string, object>> Poll(int limit = 400);
        void Close(bool bye);
        bool Connected { get; }
        double? Rtt { get; }
        string Fatal { get; }
        void Start();
    }

    public class NetClient : ILink
    {
        readonly string server;
        readonly int port;
        readonly Func<Dictionary<string, object>> hello;
        readonly ConcurrentQueue<Dictionary<string, object>> inq = new ConcurrentQueue<Dictionary<string, object>>();
        readonly BlockingCollection<byte[]> outq = new BlockingCollection<byte[]>(20000);
        readonly ManualResetEvent stop = new ManualResetEvent(false);
        readonly object lk = new object();
        readonly Stopwatch clock = Stopwatch.StartNew();
        TcpClient sock;
        volatile bool connected;
        Thread tr, tw;
        public double? Rtt { get; private set; }
        public string Fatal { get; private set; }
        public bool Connected { get { return connected; } }

        public NetClient(string server, int port, Func<Dictionary<string, object>> hello)
        {
            this.server = server; this.port = port; this.hello = hello;
        }

        double Now { get { return clock.Elapsed.TotalSeconds; } }

        public void Start()
        {
            tr = new Thread(Run) { IsBackground = true, Name = "tu154sc-net" };
            tw = new Thread(Writer) { IsBackground = true, Name = "tu154sc-tx" };
            tr.Start(); tw.Start();
        }

        public bool Send(Dictionary<string, object> obj)
        {
            if (!connected) return false;
            return outq.TryAdd(Wire.Pack(obj));
        }

        public List<Dictionary<string, object>> Poll(int limit = 400)
        {
            var o = new List<Dictionary<string, object>>();
            Dictionary<string, object> m;
            while (o.Count < limit && inq.TryDequeue(out m)) o.Add(m);
            return o;
        }

        public void Close(bool bye)
        {
            if (bye && connected)
            {
                try
                {
                    lock (lk)
                    {
                        if (sock != null)
                        {
                            var b = Wire.Pack(Json.Obj("t", "bye"));
                            sock.GetStream().Write(b, 0, b.Length);
                        }
                    }
                }
                catch (Exception) { }
            }
            stop.Set();
            Drop();
            outq.TryAdd(null);
        }

        void Drop()
        {
            TcpClient s;
            lock (lk) { s = sock; sock = null; connected = false; }
            if (s != null) try { s.Close(); } catch (Exception) { }
        }

        void Link(bool up, string why)
        {
            inq.Enqueue(Json.Obj("t", "_link", "up", up, "why", why));
        }

        void Run()
        {
            double backoff = 1.0;
            while (!stop.WaitOne(0))
            {
                string why = "closed";
                try
                {
                    var s = new TcpClient();
                    var ar = s.BeginConnect(server, port, null, null);
                    if (!ar.AsyncWaitHandle.WaitOne(6000)) { s.Close(); throw new SocketException(10060); }
                    s.EndConnect(ar);
                    s.NoDelay = true;
                    s.ReceiveTimeout = 1000;
                    var st = s.GetStream();
                    var hb = Wire.Pack(hello());
                    st.Write(hb, 0, hb.Length);
                    lock (lk) { sock = s; connected = true; }
                    Link(true, "connected");
                    backoff = 1.0;
                    var fb = new FrameBuffer();
                    double lastRx = Now;
                    var buf = new byte[65536];
                    while (!stop.WaitOne(0))
                    {
                        int n;
                        try { n = st.Read(buf, 0, buf.Length); }
                        catch (System.IO.IOException ex)
                        {
                            var se = ex.InnerException as SocketException;
                            if (se != null && se.SocketErrorCode == SocketError.TimedOut)
                            {
                                if (Now - lastRx > 12) throw new Exception("server silent");
                                continue;
                            }
                            throw;
                        }
                        if (n <= 0) throw new Exception("closed by server");
                        lastRx = Now;
                        foreach (var m in fb.Feed(buf, n))
                        {
                            var t = Json.S(m, "t");
                            if (t == "pong")
                            {
                                var c = Json.D(m, "c");
                                if (c.HasValue) Rtt = Now - c.Value;
                                continue;
                            }
                            if (t == "error") Fatal = Json.S(m, "msg") ?? "error";
                            inq.Enqueue(m);
                        }
                        if (Fatal != null) throw new Exception(Fatal);
                    }
                }
                catch (Exception ex)
                {
                    why = ex.Message;
                }
                Drop();
                if (stop.WaitOne(0)) break;
                Link(false, why);
                if (Fatal != null) break;
                stop.WaitOne(TimeSpan.FromSeconds(backoff));
                backoff = Math.Min(backoff * 2, 8.0);
            }
        }

        void Writer()
        {
            double lastPing = 0;
            while (!stop.WaitOne(0))
            {
                byte[] b;
                bool got = outq.TryTake(out b, 500);
                if (got && b == null) break;
                double now = Now;
                var pkt = new List<byte[]>();
                if (got) pkt.Add(b);
                // batch whatever else is already queued (one write per wakeup)
                byte[] more;
                while (pkt.Count < 256 && outq.TryTake(out more))
                {
                    if (more == null) { stop.Set(); break; }
                    pkt.Add(more);
                }
                if (connected && now - lastPing > 2.0)
                {
                    pkt.Add(Wire.Pack(Json.Obj("t", "ping", "c", now)));
                    lastPing = now;
                }
                if (pkt.Count == 0) continue;
                TcpClient s;
                lock (lk) s = sock;
                if (s == null) continue;      // dropped while offline: the host re-sends state on reconnect (full sync)
                try
                {
                    var st = s.GetStream();
                    foreach (var p in pkt) st.Write(p, 0, p.Length);
                }
                catch (Exception) { Drop(); }
            }
        }
    }
}
