// In-process copy of the relay (server.py, proto 1) on 127.0.0.1 for the offline tests: same hello / welcome /
// members / need_full / routing ("to", "oh", "f") / bye / grace rules. Test hooks: Kick(id) drops a member's socket.
using System;
using System.Collections.Generic;
using System.Linq;
using System.Net;
using System.Net.Sockets;
using System.Security.Cryptography;
using System.Threading;

namespace T154SC.Tests
{
    public class MockRelay
    {
        const string ALPHA = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
        readonly TcpListener l = new TcpListener(IPAddress.Loopback, 0);
        readonly object lk = new object();
        readonly Dictionary<string, Session> sessions = new Dictionary<string, Session>();
        public int Port;
        public long Frames;
        public readonly List<string> Seen = new List<string>();   // message types relayed

        class Conn
        {
            public TcpClient T; public NetworkStream S; public readonly object W = new object(); public bool Closed;
            public void Send(Dictionary<string, object> m)
            {
                var b = Wire.Pack(m);
                lock (W) { if (Closed) return; try { S.Write(b, 0, b.Length); } catch (Exception) { Close(); } }
            }
            public void Close() { Closed = true; try { T.Close(); } catch (Exception) { } }
        }

        class Member
        {
            public int Id; public string Name, Role, Token = Guid.NewGuid().ToString("N"); public Conn C;
            public bool Online { get { return C != null && !C.Closed; } }
            public Dictionary<string, object> Info() { return Json.Obj("id", Id, "name", Name, "role", Role, "online", Online); }
        }

        class Session
        {
            public string Code; public Dictionary<int, Member> M = new Dictionary<int, Member>(); public Member Host; public int Next = 2;
            public Dictionary<string, object> Meta;
            public IEnumerable<Member> Guests { get { return M.Values.Where(x => x.Role == "guest"); } }
            public Dictionary<string, object> Info() { return Json.Obj("t", "members", "members", M.Values.Select(x => (object)x.Info()).ToList(), "host_online", Host.Online); }
            public void Broadcast(Dictionary<string, object> m, Member ex = null) { foreach (var x in M.Values.ToList()) if (x.Online && x != ex) x.C.Send(m); }
        }

        public void Start()
        {
            l.Start();
            Port = ((IPEndPoint)l.LocalEndpoint).Port;
            new Thread(() =>
            {
                while (true)
                {
                    TcpClient t;
                    try { t = l.AcceptTcpClient(); } catch (Exception) { return; }
                    new Thread(() => Handle(t)) { IsBackground = true }.Start();
                }
            }) { IsBackground = true }.Start();
        }

        public void Stop() { try { l.Stop(); } catch (Exception) { } lock (lk) foreach (var s in sessions.Values) foreach (var m in s.M.Values) if (m.C != null) m.C.Close(); }

        public void Kick(int memberId)
        {
            lock (lk) foreach (var s in sessions.Values) { Member m; if (s.M.TryGetValue(memberId, out m) && m.C != null) m.C.Close(); }
        }

        string NewCode()
        {
            var rng = new RNGCryptoServiceProvider(); var b = new byte[12];
            rng.GetBytes(b);
            return new string(b.Select(x => ALPHA[x % ALPHA.Length]).ToArray());
        }

        void Handle(TcpClient t)
        {
            t.NoDelay = true;
            var c = new Conn { T = t, S = t.GetStream() };
            var fb = new FrameBuffer();
            var buf = new byte[65536];
            Member me = null; Session s = null;
            try
            {
                while (true)
                {
                    int n = c.S.Read(buf, 0, buf.Length);
                    if (n <= 0) break;
                    foreach (var m in fb.Feed(buf, n))
                    {
                        Interlocked.Increment(ref Frames);
                        lock (lk)
                        {
                            if (me == null)
                            {
                                if (!Hello(c, m, out me, out s)) { c.Close(); return; }
                                continue;
                            }
                            if (!OnMsg(s, me, m)) { c.Close(); return; }
                        }
                    }
                }
            }
            catch (Exception) { }
            finally
            {
                lock (lk)
                {
                    if (me != null && me.C == c && sessions.ContainsKey(s.Code))
                    {
                        me.C = null;
                        if (me.Role == "host") s.Broadcast(Json.Obj("t", "host", "online", false));
                        s.Broadcast(s.Info());
                    }
                }
                c.Close();
            }
        }

        bool Hello(Conn c, Dictionary<string, object> h, out Member me, out Session s)
        {
            me = null; s = null;
            if (Json.S(h, "t") != "hello" || Json.I(h, "proto") != 1) { c.Send(Json.Obj("t", "error", "msg", "protocol mismatch, update the plugin")); return false; }
            var role = Json.S(h, "role");
            var name = (Json.S(h, "name") ?? "pilot");
            var code = new string((Json.S(h, "code") ?? "").ToUpperInvariant().Where(char.IsLetterOrDigit).ToArray());
            var token = Json.S(h, "token") ?? "";
            if (role == "host" && code.Length == 0)
            {
                var host = new Member { Id = 1, Name = name, Role = "host", C = c };
                s = new Session { Code = NewCode(), Host = host, Meta = Json.O(h, "meta") ?? new Dictionary<string, object>() };
                s.M[1] = host;
                sessions[s.Code] = s;
                c.Send(Json.Obj("t", "welcome", "role", "host", "id", 1, "code", s.Code, "token", host.Token, "resumed", false, "meta", s.Meta));
                c.Send(s.Info());
                me = host;
                return true;
            }
            if (!sessions.TryGetValue(code, out s)) { c.Send(Json.Obj("t", "error", "msg", "no session with code " + code)); return false; }
            if (role == "host")
            {
                if (token != s.Host.Token) { c.Send(Json.Obj("t", "error", "msg", "wrong host token")); return false; }
                if (s.Host.C != null && s.Host.C != c) s.Host.C.Close();
                s.Host.C = c;
                if (Json.O(h, "meta") != null) s.Meta = Json.O(h, "meta");
                c.Send(Json.Obj("t", "welcome", "role", "host", "id", 1, "code", s.Code, "token", s.Host.Token, "resumed", true, "meta", s.Meta));
                s.Broadcast(s.Info());
                s.Broadcast(Json.Obj("t", "host", "online", true), s.Host);
                foreach (var g in s.Guests) if (g.Online) c.Send(Json.Obj("t", "need_full", "to", g.Id));
                me = s.Host;
                return true;
            }
            if (role != "guest") { c.Send(Json.Obj("t", "error", "msg", "bad role")); return false; }
            var mm = token.Length > 0 ? s.Guests.FirstOrDefault(g => g.Token == token) : null;
            bool resumed = mm != null;
            if (mm == null)
            {
                if (s.M.Count >= 8) { c.Send(Json.Obj("t", "error", "msg", "session full")); return false; }
                mm = new Member { Id = s.Next++, Name = name, Role = "guest" };
                s.M[mm.Id] = mm;
            }
            if (mm.C != null && mm.C != c) mm.C.Close();
            mm.C = c; mm.Name = name;
            c.Send(Json.Obj("t", "welcome", "role", "guest", "id", mm.Id, "code", s.Code, "token", mm.Token, "resumed", resumed, "meta", s.Meta, "host_online", s.Host.Online));
            s.Broadcast(s.Info());
            if (s.Host.Online) s.Host.C.Send(Json.Obj("t", "need_full", "to", mm.Id));
            me = mm;
            return true;
        }

        bool OnMsg(Session s, Member m, Dictionary<string, object> msg)
        {
            var t = Json.S(msg, "t");
            lock (Seen) Seen.Add(t);
            if (t == "ping") { m.C.Send(Json.Obj("t", "pong", "c", msg.ContainsKey("c") ? msg["c"] : null, "s", 0.0)); return true; }
            if (t == "bye")
            {
                if (m.Role == "host")
                {
                    s.Broadcast(Json.Obj("t", "closed", "msg", "host ended the session"), m);
                    foreach (var g in s.Guests) if (g.Online) g.C.Close();
                    sessions.Remove(s.Code);
                }
                else { s.M.Remove(m.Id); s.Broadcast(s.Info(), m); }
                m.C.Send(Json.Obj("t", "bye"));
                return false;
            }
            if (t == "req_full" && m.Role == "guest") { if (s.Host.Online) s.Host.C.Send(Json.Obj("t", "need_full", "to", m.Id)); return true; }
            msg["f"] = m.Id;
            if (m.Role == "host")
            {
                var to = Json.I(msg, "to");
                if (to.HasValue) { Member g; if (s.M.TryGetValue(to.Value, out g) && g.Online) g.C.Send(msg); }
                else foreach (var g in s.Guests) if (g.Online) g.C.Send(msg);
            }
            else
            {
                bool oh = Json.B(msg, "oh");
                msg.Remove("oh");
                if (oh) { if (s.Host.Online) s.Host.C.Send(msg); }
                else s.Broadcast(msg, m);
            }
            return true;
        }
    }
}
