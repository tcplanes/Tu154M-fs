"""Background network client: one reader thread, one writer thread, automatic reconnect.

The simulator thread never touches the socket: it calls send() (non-blocking, queued) and polls() the
inbound queue once per frame. Connection events arrive as pseudo messages {"t": "_link", "up": bool, "why": str}.
"""
import queue
import socket
import threading
import time

from . import wire


class NetClient:
    def __init__(self, server, port, hello_fn):
        self.server, self.port = server, port
        self.hello_fn = hello_fn          # called on every (re)connect, returns the hello dict
        self.inq = queue.Queue()
        self.outq = queue.Queue(20000)
        self.stop_ev = threading.Event()
        self.sock = None
        self.lock = threading.Lock()
        self.connected = False
        self.rtt = None
        self.fatal = None                 # set when the server refused us (no reconnect)
        self.t_read = threading.Thread(target=self._run, name="tu154sc-net", daemon=True)
        self.t_write = threading.Thread(target=self._writer, name="tu154sc-tx", daemon=True)

    # ---- public (simulator thread) ----
    def start(self):
        self.t_read.start()
        self.t_write.start()

    def send(self, obj):
        if not self.connected:
            return False
        try:
            self.outq.put_nowait(wire.pack(obj))
            return True
        except queue.Full:
            return False

    def poll(self, limit=400):
        out = []
        for _ in range(limit):
            try:
                out.append(self.inq.get_nowait())
            except queue.Empty:
                break
        return out

    def close(self, bye=True):
        if bye and self.connected:
            try:
                with self.lock:
                    if self.sock:
                        self.sock.sendall(wire.pack({"t": "bye"}))
            except OSError:
                pass
        self.stop_ev.set()
        self._drop()
        try:
            self.outq.put_nowait(None)
        except queue.Full:
            pass

    # ---- threads ----
    def _drop(self):
        with self.lock:
            s, self.sock = self.sock, None
            self.connected = False
        if s:
            try:
                s.close()
            except OSError:
                pass

    def _run(self):
        backoff = 1.0
        while not self.stop_ev.is_set():
            try:
                s = socket.create_connection((self.server, self.port), timeout=6)
                s.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
                s.settimeout(1.0)
                s.sendall(wire.pack(self.hello_fn()))
                with self.lock:
                    self.sock = s
                    self.connected = True
                self.inq.put({"t": "_link", "up": True, "why": "connected"})
                backoff = 1.0
                fb = wire.FrameBuffer()
                last_rx = time.monotonic()
                while not self.stop_ev.is_set():
                    try:
                        data = s.recv(65536)
                    except socket.timeout:
                        if time.monotonic() - last_rx > 12:
                            raise ConnectionError("server silent")
                        continue
                    if not data:
                        raise ConnectionError("closed by server")
                    last_rx = time.monotonic()
                    for m in fb.feed(data):
                        t = m.get("t")
                        if t == "pong":
                            c = m.get("c")
                            if isinstance(c, (int, float)):
                                self.rtt = time.monotonic() - c
                            continue
                        if t == "error":
                            self.fatal = m.get("msg", "error")
                        self.inq.put(m)
                    if self.fatal:
                        raise ConnectionError(self.fatal)
            except (OSError, ConnectionError, ValueError) as e:
                why = str(e) or e.__class__.__name__
            self._drop()
            if self.stop_ev.is_set():
                break
            self.inq.put({"t": "_link", "up": False, "why": why})
            if self.fatal:
                break
            self.stop_ev.wait(backoff)
            backoff = min(backoff * 2, 8.0)

    def _writer(self):
        last_ping = 0.0
        while not self.stop_ev.is_set():
            try:
                b = self.outq.get(timeout=0.5)
            except queue.Empty:
                b = False
            if b is None:
                break
            now = time.monotonic()
            pkt = []
            if b:
                pkt.append(b)
            if self.connected and now - last_ping > 2.0:
                pkt.append(wire.pack({"t": "ping", "c": now}))
                last_ping = now
            if not pkt:
                continue
            with self.lock:
                s = self.sock
            if not s:
                continue      # dropped while offline; the host re-sends state on reconnect (full sync)
            try:
                s.sendall(b"".join(pkt))
            except OSError:
                self._drop()
