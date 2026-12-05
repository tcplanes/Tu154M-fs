// BR-VIEW offline gate: replay a recorded view stream (gfx_shot `vrec`: [u32 len][message]...) through the gauge's own
// decoder (html_ui/.../TU154M/Bridge/T154BridgeCore.js) into a framebuffer and compare it with the exe's final frame
// (`vref`: straight RGBA, alpha-0 pixels zeroed). Exit 0 = identical.
//   node view_replay.js native/gfx/out/view_panel.rec native/gfx/out/view_panel.rgba
'use strict';
const fs = require('fs'), path = require('path'), zlib = require('zlib');
const Core = require(path.join(__dirname, '..', '..', '..', 'project', 'PackageSources', 'html_ui', 'Pages', 'VCockpit', 'Instruments', 'TU154M', 'Bridge', 'T154BridgeCore.js'));
const rec = fs.readFileSync(process.argv[2]), ref = fs.readFileSync(process.argv[3]);
let W = 0, H = 0, fb = null, frames = 0;
const bufs = {};
const sink = {
  hello(g, w, h) { W = w; H = h; fb = Buffer.alloc(w * h * 4); },
  buffer(w, h) { const k = w + 'x' + h; return bufs[k] || (bufs[k] = new Uint8Array(w * h * 4)); },
  tile(x, y, w, h, b) { for (let r = 0; r < h; r++) fb.set(b.subarray(r * w * 4, (r + 1) * w * 4), ((y + r) * W + x) * 4); },
  frame() { frames++; },
  png(x, y, w, h, bytes) {   // enc 3 (PNG clients): a full PNG decoder path (RGBA8, filters 0-4) like the browser's
    pngTiles++; pngBytes += bytes.length;
    const b = Buffer.from(bytes);
    if (b.readUInt32BE(0) !== 0x89504e47) throw new Error('bad PNG signature');
    let o = 8, pw = 0, ph = 0; const idat = [];
    while (o < b.length) {
      const n = b.readUInt32BE(o), t = b.toString('latin1', o + 4, o + 8), d = b.subarray(o + 8, o + 8 + n);
      if (zlib.crc32 && (zlib.crc32(b.subarray(o + 4, o + 8 + n)) >>> 0) !== b.readUInt32BE(o + 8 + n)) throw new Error('PNG CRC ' + t);
      if (t === 'IHDR') { pw = d.readUInt32BE(0); ph = d.readUInt32BE(4); if (d[8] !== 8 || d[9] !== 6) throw new Error('not RGBA8'); }
      if (t === 'IDAT') idat.push(d);
      o += 12 + n;
    }
    if (pw !== w || ph !== h) throw new Error('PNG size ' + pw + 'x' + ph + ' != tile ' + w + 'x' + h);
    const raw = zlib.inflateSync(Buffer.concat(idat)), st = w * 4, px = Buffer.alloc(st * h);
    for (let r = 0; r < h; r++) {
      const f = raw[r * (st + 1)], s = raw.subarray(r * (st + 1) + 1, (r + 1) * (st + 1)), q = px.subarray(r * st, (r + 1) * st), u = r ? px.subarray((r - 1) * st, r * st) : null;
      for (let i = 0; i < st; i++) {
        const a = i >= 4 ? q[i - 4] : 0, bb = u ? u[i] : 0, c = u && i >= 4 ? u[i - 4] : 0;
        let p = s[i];
        if (f === 1) p += a; else if (f === 2) p += bb; else if (f === 3) p += (a + bb) >> 1;
        else if (f === 4) { const e = a + bb - c, pa = Math.abs(e - a), pb = Math.abs(e - bb), pc = Math.abs(e - c); p += pa <= pb && pa <= pc ? a : pb <= pc ? bb : c; }
        q[i] = p & 255;
      }
    }
    for (let r = 0; r < h; r++) fb.set(px.subarray(r * st, (r + 1) * st), ((y + r) * W + x) * 4);
  },
};
let pngTiles = 0, pngBytes = 0;
const st = new Core.Stream(sink);
const t0 = process.hrtime.bigint();
for (let o = 0; o + 4 <= rec.length;) { const n = rec.readUInt32LE(o); st.handle(rec.subarray(o + 4, o + 4 + n)); o += 4 + n; }
const ms = Number(process.hrtime.bigint() - t0) / 1e6;
for (let i = 0; i < fb.length; i += 4) if (!fb[i + 3]) fb[i] = fb[i + 1] = fb[i + 2] = 0;
let diff = 0;
if (fb.length !== ref.length) { console.log(`size mismatch ${fb.length} vs ${ref.length}`); process.exit(1); }
for (let i = 0; i < fb.length; i += 4) if (fb[i] !== ref[i] || fb[i + 1] !== ref[i + 1] || fb[i + 2] !== ref[i + 2] || fb[i + 3] !== ref[i + 3]) diff++;
console.log(`${path.basename(process.argv[2])}: ${W}x${H}, ${st.messages} messages, ${frames} frames, ${st.tiles} tiles, ` +
  `${(st.bytes / 1048576).toFixed(1)} MB${pngTiles ? ` (${pngTiles} PNG tiles, avg ${(pngBytes / pngTiles / 1024).toFixed(1)} KB)` : ''}, decode ${ms.toFixed(0)} ms -> ${diff ? 'FAIL ' + diff + ' pixels differ' : 'PASS (1:1)'}`);
process.exit(diff ? 1 : 0);
