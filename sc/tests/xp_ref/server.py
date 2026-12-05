#!/usr/bin/env python3
"""Tu-154 shared cockpit relay server.

One session per host. The host gets a short join code; guests join with that code. The server only relays
messages (it does not interpret aircraft state):
  host  -> all guests (or one guest when the message has "to")
  guest -> host and the other guests (messages with "oh": 1 go to the host only)
Every relayed message gets "f" = sender member id.

Robustness:
  * a session survives HOST_GRACE seconds without its host; the host resumes with its code + token
  * a guest that drops keeps its member id for GUEST_GRACE seconds and resumes with its token
  * whenever a guest (re)joins while the host is online, or the host comes back, the host is asked
    for a full snapshot for that guest ({"t":"need_full","to":id})
  * idle connections (no frame for IDLE_TIMEOUT s; clients ping every 2 s) are closed

Wire format: 4-byte big-endian length, 1 flag byte (bit 0 = zlib), JSON (UTF-8).
Run: python3 server.py --port PORT   (see start.sh / stop.sh)
"""
import argparse
import asyncio
import json
import logging
import os
import secrets
import struct
import time
import zlib

PROTO = 1
MAX_FRAME = 16 << 20
HOST_GRACE = 900.0
GUEST_GRACE = 300.0
IDLE_TIMEOUT = 25.0
HELLO_TIMEOUT = 10.0
MAX_MEMBERS = 8
MAX_SESSIONS = 300
MAX_CONN_PER_IP = 12
SEND_QUEUE = 4000
CODE_ALPHA = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789"
CODE_LEN = 12          # shown as ABCD-EFGH-JKLM; dashes / spaces / case are ignored when joining

log = logging.getLogger("tu154sc")


def pack(obj):
    data = json.dumps(obj, separators=(",", ":")).encode("utf-8")
    flags = 0
    if len(data) > 1024:
        z = zlib.compress(data, 6)
        if len(z) < len(data):
            data, flags = z, 1
    return struct.pack(">IB", len(data), flags) + data


async def read_frame(reader):
    hdr = await reader.readexactly(5)
    n, flags = struct.unpack(">IB", hdr)
    if n > MAX_FRAME:
        raise ValueError("frame too large")
    data = await reader.readexactly(n)
    if flags & 1:
        data = zlib.decompress(data)
    msg = json.loads(data.decode("utf-8"))
    if not isinstance(msg, dict):
        raise ValueError("not an object")
    return msg


class Conn:
    def __init__(self, reader, writer):
        self.reader, self.writer = reader, writer
        self.q = asyncio.Queue(SEND_QUEUE)
        self.closed = False
        self.last_rx = time.monotonic()
        peer = writer.get_extra_info("peername") or ("?", 0)
        self.ip = peer[0]
        self.task = asyncio.ensure_future(self._writer())

    async def _writer(self):
        try:
            while True:
                b = await self.q.get()
                if b is None:
                    break
                self.writer.write(b)
                if self.q.empty():
                    await self.writer.drain()
        except Exception:
            pass
        finally:
            self.closed = True
            try:
                self.writer.close()
            except Exception:
                pass

    def send_bytes(self, b):
        if self.closed:
            return
        try:
            self.q.put_nowait(b)
        except asyncio.QueueFull:
            log.warning("send queue full for %s, closing", self.ip)
            self.close()

    def send(self, obj):
        self.send_bytes(pack(obj))

    def close(self):
        if not self.closed:
            self.closed = True
            try:
                self.q.put_nowait(None)
            except asyncio.QueueFull:
                try:
                    self.writer.close()
                except Exception:
                    pass


class Member:
    def __init__(self, mid, name, role):
        self.id, self.name, self.role = mid, name, role
        self.token = secrets.token_hex(16)
        self.conn = None
        self.offline_since = None

    @property
    def online(self):
        return self.conn is not None and not self.conn.closed

    def info(self):
        return {"id": self.id, "name": self.name, "role": self.role, "online": self.online}


class Session:
    def __init__(self, code, host, meta):
        self.code = code
        self.members = {host.id: host}
        self.host = host
        self.next_id = 2
        self.meta = meta  # aircraft / cfg info from the host, shown to guests
        self.host_lost_at = None
        self.created = time.time()

    def guests(self):
        return [m for m in self.members.values() if m.role == "guest"]

    def info(self):
        return {"t": "members", "members": [m.info() for m in self.members.values()],
                "host_online": self.host.online}

    def broadcast(self, obj, exclude=None):
        b = pack(obj)
        for m in self.members.values():
            if m.online and m is not exclude:
                m.conn.send_bytes(b)


class Server:
    def __init__(self):
        self.sessions = {}
        self.per_ip = {}

    def new_code(self):
        for _ in range(1000):
            c = "".join(secrets.choice(CODE_ALPHA) for _ in range(CODE_LEN))
            if c not in self.sessions:
                return c
        raise RuntimeError("no free code")

    async def handle(self, reader, writer):
        try:
            import socket
            writer.get_extra_info("socket").setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        except Exception:
            pass
        conn = Conn(reader, writer)
        n = self.per_ip.get(conn.ip, 0)
        if n >= MAX_CONN_PER_IP:
            conn.send({"t": "error", "msg": "too many connections"})
            conn.close()
            return
        self.per_ip[conn.ip] = n + 1
        member = session = None
        try:
            hello = await asyncio.wait_for(read_frame(reader), HELLO_TIMEOUT)
            member, session = self.on_hello(conn, hello)
            if not member:
                return
            while True:
                msg = await asyncio.wait_for(read_frame(reader), IDLE_TIMEOUT)
                conn.last_rx = time.monotonic()
                if not self.on_msg(session, member, msg):
                    break
        except (asyncio.IncompleteReadError, ConnectionError, asyncio.TimeoutError):
            pass
        except Exception as e:
            log.warning("connection %s: %s", conn.ip, e)
        finally:
            self.per_ip[conn.ip] = max(0, self.per_ip.get(conn.ip, 1) - 1)
            if member is not None and member.conn is conn:
                self.on_drop(session, member)
            conn.close()

    def on_hello(self, conn, h):
        if h.get("t") != "hello" or int(h.get("proto", 0)) != PROTO:
            conn.send({"t": "error", "msg": "protocol mismatch, update the plugin"})
            conn.close()
            return None, None
        role = h.get("role")
        name = str(h.get("name") or "pilot")[:24]
        code = "".join(ch for ch in str(h.get("code") or "").upper() if ch.isalnum())
        token = str(h.get("token") or "")
        if role == "host" and not code:
            if len(self.sessions) >= MAX_SESSIONS:
                conn.send({"t": "error", "msg": "server full"})
                conn.close()
                return None, None
            host = Member(1, name, "host")
            s = Session(self.new_code(), host, h.get("meta") or {})
            self.sessions[s.code] = s
            host.conn = conn
            conn.send({"t": "welcome", "role": "host", "id": 1, "code": s.code, "token": host.token,
                       "resumed": False, "meta": s.meta})
            conn.send(s.info())
            log.info("session %s created by %s (%s)", s.code, name, conn.ip)
            return host, s
        s = self.sessions.get(code)
        if not s:
            conn.send({"t": "error", "msg": "no session with code %s" % code})
            conn.close()
            return None, None
        if role == "host":
            if token != s.host.token:
                conn.send({"t": "error", "msg": "wrong host token"})
                conn.close()
                return None, None
            old = s.host.conn
            s.host.conn, s.host.offline_since, s.host_lost_at = conn, None, None
            if old and old is not conn:
                old.close()
            if h.get("meta"):
                s.meta = h.get("meta")
            conn.send({"t": "welcome", "role": "host", "id": 1, "code": s.code, "token": s.host.token,
                       "resumed": True, "meta": s.meta})
            s.broadcast(s.info())
            s.broadcast({"t": "host", "online": True}, exclude=s.host)
            for g in s.guests():
                if g.online:
                    conn.send({"t": "need_full", "to": g.id})
            log.info("session %s: host resumed (%s)", s.code, conn.ip)
            return s.host, s
        if role != "guest":
            conn.send({"t": "error", "msg": "bad role"})
            conn.close()
            return None, None
        m = None
        if token:
            m = next((g for g in s.guests() if g.token == token), None)
        resumed = m is not None
        if m is None:
            if len(s.members) >= MAX_MEMBERS:
                conn.send({"t": "error", "msg": "session full"})
                conn.close()
                return None, None
            m = Member(s.next_id, name, "guest")
            s.next_id += 1
            s.members[m.id] = m
        old = m.conn
        m.conn, m.offline_since, m.name = conn, None, name
        if old and old is not conn:
            old.close()
        conn.send({"t": "welcome", "role": "guest", "id": m.id, "code": s.code, "token": m.token,
                   "resumed": resumed, "meta": s.meta,
                   "host_online": s.host.online})
        s.broadcast(s.info())
        if s.host.online:
            s.host.conn.send({"t": "need_full", "to": m.id})
        log.info("session %s: guest %d %s joined (%s)", s.code, m.id, name, conn.ip)
        return m, s

    def on_msg(self, s, m, msg):
        t = msg.get("t")
        if t == "ping":
            m.conn.send({"t": "pong", "c": msg.get("c"), "s": time.time()})
            return True
        if t == "bye":
            if m.role == "host":
                s.broadcast({"t": "closed", "msg": "host ended the session"}, exclude=m)
                for g in s.guests():
                    if g.online:
                        g.conn.close()
                self.sessions.pop(s.code, None)
                log.info("session %s closed by host", s.code)
            else:
                s.members.pop(m.id, None)
                s.broadcast(s.info(), exclude=m)
                log.info("session %s: guest %d left", s.code, m.id)
            m.conn.send({"t": "bye"})
            return False
        if t == "req_full" and m.role == "guest":
            if s.host.online:
                s.host.conn.send({"t": "need_full", "to": m.id})
            return True
        msg["f"] = m.id
        if m.role == "host":
            to = msg.get("to")
            if to is not None:
                g = s.members.get(int(to))
                if g and g.online:
                    g.conn.send(msg)
            else:
                b = pack(msg)
                for g in s.guests():
                    if g.online:
                        g.conn.send_bytes(b)
        else:
            if msg.pop("oh", 0):
                if s.host.online:
                    s.host.conn.send(msg)
            else:
                s.broadcast(msg, exclude=m)
        return True

    def on_drop(self, s, m):
        if s.code not in self.sessions:
            return
        m.conn = None
        m.offline_since = time.time()
        if m.role == "host":
            s.host_lost_at = time.time()
            s.broadcast({"t": "host", "online": False})
            log.info("session %s: host lost", s.code)
        else:
            log.info("session %s: guest %d dropped", s.code, m.id)
        s.broadcast(s.info())

    async def janitor(self):
        while True:
            await asyncio.sleep(5)
            now = time.time()
            for code, s in list(self.sessions.items()):
                if s.host_lost_at and now - s.host_lost_at > HOST_GRACE:
                    s.broadcast({"t": "closed", "msg": "host did not come back"})
                    for g in s.guests():
                        if g.online:
                            g.conn.close()
                    self.sessions.pop(code, None)
                    log.info("session %s expired", code)
                    continue
                changed = False
                for g in s.guests():
                    if not g.online and g.offline_since and now - g.offline_since > GUEST_GRACE:
                        s.members.pop(g.id, None)
                        changed = True
                if changed:
                    s.broadcast(s.info())


async def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--host", default="0.0.0.0")
    ap.add_argument("--port", type=int, required=True)
    a = ap.parse_args()
    logging.basicConfig(level=logging.INFO, format="%(asctime)s %(levelname)s %(message)s")
    srv = Server()
    server = await asyncio.start_server(srv.handle, a.host, a.port)
    asyncio.ensure_future(srv.janitor())
    log.info("tu154sc relay listening on %s:%d (pid %d)", a.host, a.port, os.getpid())
    async with server:
        await server.serve_forever()


if __name__ == "__main__":
    try:
        asyncio.run(main())
    except KeyboardInterrupt:
        pass
