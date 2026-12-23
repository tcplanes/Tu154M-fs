#!/usr/bin/env python
import sys, struct
import numpy as np
from PIL import Image, PngImagePlugin
Image.MAX_IMAGE_PIXELS = None
png, outs = sys.argv[1], sys.argv[2:]
im = Image.open(png); done = im.info.get('t154_seat_gloss') == '1'; mode = im.mode
a = np.asarray(im.convert('RGB') if mode not in ('RGB', 'RGBA') else im).copy()
if not done:
    x = np.arange(256, dtype=float)
    lut = np.where(x < 179, 156 + np.clip(x - 51, 0, None) * 30 / 128, 186 + (x - 179) * 69 / 76)
    a[..., 1] = np.clip(np.round(lut), 0, 255).astype(np.uint8)[a[..., 1]]
    pi = PngImagePlugin.PngInfo(); pi.add_text('t154_seat_gloss', '1')
    Image.fromarray(a).save(png, pnginfo=pi)
print(png, 'already done' if done else 'roughness lifted', 'roughness percentiles', np.percentile(a[..., 1], [0, 1, 10, 50, 90, 100]))
def lum565(c): return ((c[..., 0] >> 3) << 11) | ((c[..., 1] >> 2) << 5) | (c[..., 2] >> 3)
def bc1(img):
    h, w, _ = img.shape; b = img.reshape(h // 4, 4, w // 4, 4, 3).transpose(0, 2, 1, 3, 4).reshape(-1, 16, 3).astype(np.float32)
    out = np.empty((len(b), 8), np.uint8)
    for s in range(0, len(b), 262144):
        p = b[s:s + 262144]; m = p.mean(1, keepdims=True); d = p - m; ax = np.abs(d).sum(1).argmax(1)
        sg = np.take_along_axis(d, ax[:, None, None].repeat(16, 1), 2); v = (d * np.sign(sg)).sum(1); v /= np.maximum(np.linalg.norm(v, axis=1, keepdims=True), 1e-6)
        t = (d * v[:, None]).sum(2); e = lambda q: np.clip(m[:, 0] + v * q[:, None] + 0.5, 0, 255)
        def q565(c): return (np.round(c[:, 0] * 31 / 255).astype(int) << 11) | (np.round(c[:, 1] * 63 / 255).astype(int) << 5) | np.round(c[:, 2] * 31 / 255).astype(int)
        c0, c1 = q565(e(t.max(1))), q565(e(t.min(1))); sw = c0 < c1; c0, c1 = np.where(sw, c1, c0), np.where(sw, c0, c1)
        un = lambda c: np.stack([(c >> 11) * 255 / 31, ((c >> 5) & 63) * 255 / 63, (c & 31) * 255 / 31], 1)
        p0, p1 = un(c0), un(c1); pal = np.stack([p0, p1, (2 * p0 + p1) / 3, (p0 + 2 * p1) / 3], 1)
        i = ((p[:, :, None] - pal[:, None]) ** 2).sum(3).argmin(2); i[c0 == c1] = 0
        bits = (i.astype(np.uint64) << (2 * np.arange(16, dtype=np.uint64))).sum(1).astype(np.uint32)
        o = out[s:s + len(p)]; o[:, :2] = c0.astype('<u2').view(np.uint8).reshape(-1, 2); o[:, 2:4] = c1.astype('<u2').view(np.uint8).reshape(-1, 2); o[:, 4:] = bits.astype('<u4').view(np.uint8).reshape(-1, 4)
    return out.tobytes()
H = a.shape[0]; lv, cur = [], a[..., :3].astype(np.float32)
while True:
    n = cur.shape[0]; big = cur if n >= 4 else np.repeat(np.repeat(cur, 4 // n, 0), 4 // n, 1)
    lv.append(bc1(np.clip(np.round(big), 0, 255).astype(np.uint8)))
    if n == 1: break
    cur = cur.reshape(n // 2, 2, n // 2, 2, 3).mean((1, 3))
for p in outs:
    b = bytearray(open(p, 'rb').read())
    if b[:4] == b'DDS ':
        assert b[84:88] == b'DXT1'; o = 128; n = struct.unpack('<I', b[28:32])[0]
        for L in range(n): b[o:o + len(lv[L])] = lv[L]; o += len(lv[L])
        assert o == len(b), (o, len(b))
    else:
        fmt, _, w = struct.unpack('<3I', b[12:24]); n = struct.unpack('<I', b[40:44])[0]; assert fmt == 133 and w == H
        for L in range(n):
            o, ln, _ = struct.unpack('<3Q', b[80 + 24 * L:104 + 24 * L]); assert ln == len(lv[L]); b[o:o + ln] = lv[L]
    open(p, 'wb').write(b); print('encoded', p[-60:])
