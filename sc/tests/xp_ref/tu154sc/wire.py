"""Wire format shared by the plugin and the relay: 4-byte big-endian length, 1 flag byte (bit 0 = zlib), JSON."""
import json
import struct
import zlib

PROTO = 1
MAX_FRAME = 16 << 20


def pack(obj):
    data = json.dumps(obj, separators=(",", ":")).encode("utf-8")
    flags = 0
    if len(data) > 1024:
        z = zlib.compress(data, 6)
        if len(z) < len(data):
            data, flags = z, 1
    return struct.pack(">IB", len(data), flags) + data


class FrameBuffer:
    """Accumulates socket bytes and yields complete messages."""

    def __init__(self):
        self.buf = bytearray()

    def feed(self, data):
        self.buf += data
        out = []
        while len(self.buf) >= 5:
            n, flags = struct.unpack(">IB", self.buf[:5])
            if n > MAX_FRAME:
                raise ValueError("frame too large")
            if len(self.buf) < 5 + n:
                break
            payload = bytes(self.buf[5:5 + n])
            del self.buf[:5 + n]
            if flags & 1:
                payload = zlib.decompress(payload)
            out.append(json.loads(payload.decode("utf-8")))
        return out
