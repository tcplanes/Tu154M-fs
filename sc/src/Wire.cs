// Relay wire format (PROTOCOL.md section 1): 4-byte big-endian length, 1 flag byte (bit 0 = zlib), JSON (UTF-8).
// Frames over 1024 bytes are zlib-compressed when that is smaller, exactly like wire.py / server.py.
using System;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Text;

namespace T154SC
{
    public static class Wire
    {
        public const int PROTO = 1;
        public const int MAX_FRAME = 16 << 20;

        public static byte[] Pack(object obj)
        {
            byte[] data = Encoding.UTF8.GetBytes(Json.Write(obj));
            byte flags = 0;
            if (data.Length > 1024)
            {
                byte[] z = ZlibCompress(data);
                if (z.Length < data.Length) { data = z; flags = 1; }
            }
            var o = new byte[5 + data.Length];
            o[0] = (byte)(data.Length >> 24); o[1] = (byte)(data.Length >> 16);
            o[2] = (byte)(data.Length >> 8); o[3] = (byte)data.Length;
            o[4] = flags;
            Buffer.BlockCopy(data, 0, o, 5, data.Length);
            return o;
        }

        public static byte[] ZlibCompress(byte[] data)
        {
            using (var ms = new MemoryStream())
            {
                ms.WriteByte(0x78); ms.WriteByte(0x9C);
                using (var ds = new DeflateStream(ms, CompressionLevel.Optimal, true))
                    ds.Write(data, 0, data.Length);
                uint a = Adler32(data);
                ms.WriteByte((byte)(a >> 24)); ms.WriteByte((byte)(a >> 16));
                ms.WriteByte((byte)(a >> 8)); ms.WriteByte((byte)a);
                return ms.ToArray();
            }
        }

        public static byte[] ZlibDecompress(byte[] data)
        {
            if (data.Length < 6 || (data[0] & 0x0F) != 8) throw new InvalidDataException("not zlib");
            using (var src = new MemoryStream(data, 2, data.Length - 6))
            using (var ds = new DeflateStream(src, CompressionMode.Decompress))
            using (var o = new MemoryStream())
            {
                ds.CopyTo(o);
                return o.ToArray();
            }
        }

        static uint Adler32(byte[] d)
        {
            uint a = 1, b = 0;
            foreach (byte x in d) { a = (a + x) % 65521; b = (b + a) % 65521; }
            return (b << 16) | a;
        }
    }

    /// <summary>Accumulates socket bytes and yields complete messages.</summary>
    public class FrameBuffer
    {
        byte[] buf = new byte[65536];
        int len;

        public List<Dictionary<string, object>> Feed(byte[] data, int n)
        {
            if (len + n > buf.Length)
            {
                var nb = new byte[Math.Max(buf.Length * 2, len + n)];
                Buffer.BlockCopy(buf, 0, nb, 0, len);
                buf = nb;
            }
            Buffer.BlockCopy(data, 0, buf, len, n);
            len += n;
            var outl = new List<Dictionary<string, object>>();
            int p = 0;
            while (len - p >= 5)
            {
                int fl = (buf[p] << 24) | (buf[p + 1] << 16) | (buf[p + 2] << 8) | buf[p + 3];
                if (fl < 0 || fl > Wire.MAX_FRAME) throw new InvalidDataException("frame too large");
                if (len - p < 5 + fl) break;
                var payload = new byte[fl];
                Buffer.BlockCopy(buf, p + 5, payload, 0, fl);
                bool z = (buf[p + 4] & 1) != 0;
                p += 5 + fl;
                if (z) payload = Wire.ZlibDecompress(payload);
                var m = Json.Parse(Encoding.UTF8.GetString(payload)) as Dictionary<string, object>;
                if (m != null) outl.Add(m);
            }
            if (p > 0)
            {
                Buffer.BlockCopy(buf, p, buf, 0, len - p);
                len -= p;
            }
            return outl;
        }
    }
}
