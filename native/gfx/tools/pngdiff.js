// GFX: compare two PNGs written by desk_render png_write (8-bit RGBA, filter 1 = Sub on every row)
// node pngdiff.js a.png b.png -> mean abs diff, % pixels differing by > 16 in any channel
'use strict';
const fs = require('fs'), zlib = require('zlib');
function read(p) {
  const b = fs.readFileSync(p); let o = 8, w = 0, h = 0; const idat = [];
  while (o < b.length) {
    const n = b.readUInt32BE(o), t = b.toString('latin1', o + 4, o + 8), d = b.subarray(o + 8, o + 8 + n);
    if (t === 'IHDR') { w = d.readUInt32BE(0); h = d.readUInt32BE(4); }
    if (t === 'IDAT') idat.push(d);
    o += 12 + n;
  }
  const raw = zlib.inflateSync(Buffer.concat(idat)), px = Buffer.alloc(w * h * 4), st = w * 4;
  for (let y = 0; y < h; y++) {
    const f = raw[y * (st + 1)], r = raw.subarray(y * (st + 1) + 1, (y + 1) * (st + 1)), q = px.subarray(y * st, (y + 1) * st);
    const up = y ? px.subarray((y - 1) * st, y * st) : null;
    for (let i = 0; i < st; i++) {
      const a = i >= 4 ? q[i - 4] : 0, u = up ? up[i] : 0, c = (up && i >= 4) ? up[i - 4] : 0;
      let v = r[i];
      if (f === 1) v += a; else if (f === 2) v += u; else if (f === 3) v += (a + u) >> 1;
      else if (f === 4) { const pp = a + u - c, pa = Math.abs(pp - a), pb = Math.abs(pp - u), pc = Math.abs(pp - c); v += (pa <= pb && pa <= pc) ? a : pb <= pc ? u : c; }
      q[i] = v & 255;
    }
  }
  return { w, h, px };
}
module.exports = read;
if (require.main === module) {
  const A = read(process.argv[2]), B = read(process.argv[3]);
  if (A.w !== B.w || A.h !== B.h) { console.log('size differs'); process.exit(1); }
  let sum = 0, big = 0;
  for (let i = 0; i < A.px.length; i += 4) {
    let m = 0;
    for (let k = 0; k < 3; k++) { const d = Math.abs(A.px[i + k] - B.px[i + k]); sum += d; if (d > m) m = d; }
    if (m > 16) big++;
  }
  console.log(`${process.argv[3]}: mean ${(sum / (A.px.length / 4 * 3)).toFixed(3)}, >16: ${(100 * big / (A.px.length / 4)).toFixed(3)} %`);
}
