// BR-TEST - view stream client (BRIDGE.md, bridge/PROTOCOL_VIEW.md): connects to Tu154M_Systems.exe's WebSocket
// (127.0.0.1:47155), decodes the tile messages into a framebuffer per gauge, measures tiles / bytes per second and
// writes the reconstructed frame as PNG; --compare checks it pixel-equal against a desk render (t154n render).
//
//   node native/test/bridge/view_client.js [--url ws://127.0.0.1:47155/] [--gauge 0|1] [--seconds 10]
//        [--out frame.png] [--compare desk.png] [--crop x,y,w,h] [--json stats.json] [--wait s] [--quiet]
//   node native/test/bridge/view_client.js --selftest      (in-process WS server + QOI/raw tiles, no exe needed)
//
// Wire (little endian, binary messages):
//   URL path selects the gauge: /panel (0), /efb (1); a bare ws://host:port/ gets the path from --gauge
//   server: u8 0 hello, u8 gauge, u16 w, u16 h, u16 tile, u8 version, u8 flags
//   server: u8 type=1, u8 gauge, u16 count, u32 frame, u8 last, u8 0, count x { u16 x, u16 y, u16 w, u16 h, u8 enc, u32 len, len bytes }
//           enc 0 raw RGBA (straight alpha), 1 QOI, 2 solid (len 4: one RGBA pixel)
//   client: u8 type=2 (full-frame request), u8 gauge        client: u8 type=3 (mouse), u8 gauge, u8 kind, f32 x, f32 y, u32 flags
// QOI tiles: a complete QOI image ("qoif" header) or the bare chunk stream (w x h from the tile header); both accepted.
'use strict';
const fs = require('fs'), zlib = require('zlib'), path = require('path');
const SIZE = { 0: [4096, 3096], 1: [1536, 1536] };

// ---- QOI ------------------------------------------------------------------------------------------------------------
function qoiDecode(buf, w, h) {
  let p = 0;
  if (buf.length >= 14 && buf.toString('latin1', 0, 4) === 'qoif') { w = buf.readUInt32BE(4); h = buf.readUInt32BE(8); p = 14; }
  const out = Buffer.alloc(w * h * 4), idx = new Uint8Array(256);
  let r = 0, g = 0, b = 0, a = 255, run = 0;
  const end = buf.length - (p === 14 ? 8 : 0);
  for (let o = 0; o < out.length; o += 4) {
    if (run > 0) run--;
    else if (p < end) {
      const b1 = buf[p++];
      if (b1 === 0xfe) { r = buf[p++]; g = buf[p++]; b = buf[p++]; }
      else if (b1 === 0xff) { r = buf[p++]; g = buf[p++]; b = buf[p++]; a = buf[p++]; }
      else if ((b1 & 0xc0) === 0x00) { const i = b1 * 4; r = idx[i]; g = idx[i + 1]; b = idx[i + 2]; a = idx[i + 3]; }
      else if ((b1 & 0xc0) === 0x40) { r = (r + ((b1 >> 4) & 3) - 2) & 255; g = (g + ((b1 >> 2) & 3) - 2) & 255; b = (b + (b1 & 3) - 2) & 255; }
      else if ((b1 & 0xc0) === 0x80) { const b2 = buf[p++], vg = (b1 & 0x3f) - 32; r = (r + vg - 8 + ((b2 >> 4) & 15)) & 255; g = (g + vg) & 255; b = (b + vg - 8 + (b2 & 15)) & 255; }
      else run = b1 & 0x3f;
      const hp = ((r * 3 + g * 5 + b * 7 + a * 11) % 64) * 4;
      idx[hp] = r; idx[hp + 1] = g; idx[hp + 2] = b; idx[hp + 3] = a;
    }
    out[o] = r; out[o + 1] = g; out[o + 2] = b; out[o + 3] = a;
  }
  return { w, h, px: out };
}
function qoiEncode(px, w, h, header) {   // test encoder (reference algorithm)
  const o = [], idx = new Uint8Array(256);
  let pr = 0, pg = 0, pb = 0, pa = 255, run = 0;
  const n = w * h * 4;
  for (let i = 0; i < n; i += 4) {
    const r = px[i], g = px[i + 1], b = px[i + 2], a = px[i + 3];
    if (r === pr && g === pg && b === pb && a === pa) { run++; if (run === 62 || i === n - 4) { o.push(0xc0 | (run - 1)); run = 0; } continue; }
    if (run > 0) { o.push(0xc0 | (run - 1)); run = 0; }
    const hp = ((r * 3 + g * 5 + b * 7 + a * 11) % 64);
    if (idx[hp * 4] === r && idx[hp * 4 + 1] === g && idx[hp * 4 + 2] === b && idx[hp * 4 + 3] === a) o.push(hp);
    else {
      idx[hp * 4] = r; idx[hp * 4 + 1] = g; idx[hp * 4 + 2] = b; idx[hp * 4 + 3] = a;
      if (a === pa) {
        const vr = ((r - pr + 384) & 255) - 128, vg = ((g - pg + 384) & 255) - 128, vb = ((b - pb + 384) & 255) - 128, vgr = vr - vg, vgb = vb - vg;
        if (vr > -3 && vr < 2 && vg > -3 && vg < 2 && vb > -3 && vb < 2) o.push(0x40 | ((vr + 2) << 4) | ((vg + 2) << 2) | (vb + 2));
        else if (vgr > -9 && vgr < 8 && vg > -33 && vg < 32 && vgb > -9 && vgb < 8) o.push(0x80 | (vg + 32), ((vgr + 8) << 4) | (vgb + 8));
        else o.push(0xfe, r, g, b);
      } else o.push(0xff, r, g, b, a);
    }
    pr = r; pg = g; pb = b; pa = a;
  }
  const body = Buffer.from(o);
  if (!header) return body;
  const hd = Buffer.alloc(14); hd.write('qoif', 0, 'latin1'); hd.writeUInt32BE(w, 4); hd.writeUInt32BE(h, 8); hd[12] = 4; hd[13] = 0;
  return Buffer.concat([hd, body, Buffer.from([0, 0, 0, 0, 0, 0, 0, 1])]);
}

// ---- PNG (RGBA8 / RGB8, non-interlaced) -----------------------------------------------------------------------------
const CRC = (() => { const t = new Int32Array(256); for (let n = 0; n < 256; n++) { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1; t[n] = c; } return t; })();
const crc32 = b => { let c = -1; for (let i = 0; i < b.length; i++) c = CRC[(c ^ b[i]) & 255] ^ (c >>> 8); return (c ^ -1) >>> 0; };
function pngWrite(file, px, w, h) {
  const raw = Buffer.alloc((w * 4 + 1) * h);
  for (let y = 0; y < h; y++) px.copy(raw, y * (w * 4 + 1) + 1, y * w * 4, (y + 1) * w * 4);
  const chunk = (t, d) => { const l = Buffer.alloc(4); l.writeUInt32BE(d.length); const td = Buffer.concat([Buffer.from(t, 'latin1'), d]); const c = Buffer.alloc(4); c.writeUInt32BE(crc32(td)); return Buffer.concat([l, td, c]); };
  const ih = Buffer.alloc(13); ih.writeUInt32BE(w, 0); ih.writeUInt32BE(h, 4); ih[8] = 8; ih[9] = 6;
  fs.writeFileSync(file, Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk('IHDR', ih), chunk('IDAT', zlib.deflateSync(raw, { level: 3 })), chunk('IEND', Buffer.alloc(0))]));
}
function pngRead(file) {
  const b = fs.readFileSync(file);
  let p = 8, w = 0, h = 0, ct = 0;
  const idat = [];
  while (p < b.length) {
    const len = b.readUInt32BE(p), t = b.toString('latin1', p + 4, p + 8), d = b.subarray(p + 8, p + 8 + len);
    if (t === 'IHDR') { w = d.readUInt32BE(0); h = d.readUInt32BE(4); ct = d[9]; if (d[8] !== 8 || d[12] !== 0 || (ct !== 6 && ct !== 2)) throw new Error(file + ': only 8-bit RGB/RGBA non-interlaced PNG'); }
    else if (t === 'IDAT') idat.push(d);
    p += 12 + len;
  }
  const bpp = ct === 6 ? 4 : 3, stride = w * bpp, raw = zlib.inflateSync(Buffer.concat(idat)), out = Buffer.alloc(w * h * 4);
  let prev = Buffer.alloc(stride);
  for (let y = 0; y < h; y++) {
    const f = raw[y * (stride + 1)], line = Buffer.from(raw.subarray(y * (stride + 1) + 1, (y + 1) * (stride + 1)));
    for (let x = 0; x < stride; x++) {
      const a = x >= bpp ? line[x - bpp] : 0, up = prev[x], c = x >= bpp ? prev[x - bpp] : 0;
      let v = line[x];
      if (f === 1) v += a; else if (f === 2) v += up; else if (f === 3) v += (a + up) >> 1;
      else if (f === 4) { const pp = a + up - c, pa = Math.abs(pp - a), pb = Math.abs(pp - up), pc = Math.abs(pp - c); v += pa <= pb && pa <= pc ? a : pb <= pc ? up : c; }
      line[x] = v & 255;
    }
    for (let x = 0; x < w; x++) { const s = x * bpp, o = (y * w + x) * 4; out[o] = line[s]; out[o + 1] = line[s + 1]; out[o + 2] = line[s + 2]; out[o + 3] = bpp === 4 ? line[s + 3] : 255; }
    prev = line;
  }
  return { w, h, px: out };
}

// ---- stream decoder -------------------------------------------------------------------------------------------------
class ViewState {
  constructor() { this.fb = {}; this.stats = { msgs: 0, tiles: 0, bytes: 0, raw: 0, qoi: 0, rawBytes: 0, errors: [], perSec: [] }; this.sec = { tiles: 0, bytes: 0 }; }
  frame(g) { if (!this.fb[g]) { const [w, h] = SIZE[g] || [4096, 4096]; this.fb[g] = { w, h, px: Buffer.alloc(w * h * 4) }; } return this.fb[g]; }
  message(buf) {
    const s = this.stats;
    s.msgs++; s.bytes += buf.length; this.sec.bytes += buf.length;
    if (buf.length >= 10 && buf[0] === 0) {   // hello: u8 0, u8 gauge, u16 w, u16 h, u16 tile, u8 version, u8 flags
      const g = buf[1], w = buf.readUInt16LE(2), h = buf.readUInt16LE(4);
      if (!this.fb[g] || this.fb[g].w !== w || this.fb[g].h !== h) this.fb[g] = { w, h, px: Buffer.alloc(w * h * 4) };
      this.hello = { gauge: g, w, h, tile: buf.readUInt16LE(6), version: buf[8], flags: buf[9] };
      return;
    }
    // tiles: u8 1, u8 gauge, u16 count, u32 frame, u8 last (1 = frame complete), u8 0
    if (buf.length < 10 || buf[0] !== 1) { s.errors.push(`message type ${buf[0]} (${buf.length} B)`); return; }
    const g = buf[1], n = buf.readUInt16LE(2), F = this.frame(g);
    this.lastFrame = buf.readUInt32LE(4);
    let p = 10;
    for (let i = 0; i < n; i++) {
      if (p + 13 > buf.length) { s.errors.push(`truncated tile header ${i}/${n}`); return; }
      const x = buf.readUInt16LE(p), y = buf.readUInt16LE(p + 2), w = buf.readUInt16LE(p + 4), h = buf.readUInt16LE(p + 6), enc = buf[p + 8], len = buf.readUInt32LE(p + 9);
      p += 13;
      const data = buf.subarray(p, p + len);
      p += len;
      if (data.length !== len) { s.errors.push(`truncated tile data ${i}/${n}`); return; }
      if (x + w > F.w || y + h > F.h) { s.errors.push(`tile ${x},${y} ${w}x${h} outside ${F.w}x${F.h}`); continue; }
      let px;
      if (enc === 0) { if (len !== w * h * 4) { s.errors.push(`raw tile ${len} B != ${w}x${h}x4`); continue; } px = data; s.raw++; }
      else if (enc === 1) { const q = qoiDecode(data, w, h); if (q.w !== w || q.h !== h) { s.errors.push(`QOI ${q.w}x${q.h} != tile ${w}x${h}`); continue; } px = q.px; s.qoi++; }
      else if (enc === 2) { if (len !== 4) { s.errors.push(`solid tile ${len} B != 4`); continue; } px = Buffer.alloc(w * h * 4); for (let k = 0; k < w * h; k++) data.copy(px, k * 4); s.solid = (s.solid || 0) + 1; }
      else { s.errors.push(`tile encoding ${enc}`); continue; }
      for (let r = 0; r < h; r++) px.copy(F.px, ((y + r) * F.w + x) * 4, r * w * 4, (r + 1) * w * 4);
      s.tiles++; this.sec.tiles++; s.rawBytes += w * h * 4;
    }
    if (p !== buf.length) s.errors.push(`${buf.length - p} trailing bytes`);
  }
  tick() { this.stats.perSec.push(this.sec); this.sec = { tiles: 0, bytes: 0 }; }
}

function compare(a, b, crop) {
  let [x0, y0, w, h] = crop || [0, 0, Math.min(a.w, b.w), Math.min(a.h, b.h)];
  let diff = 0, first = null, maxd = 0;
  for (let y = y0; y < y0 + h; y++) for (let x = x0; x < x0 + w; x++) {
    const i = (y * a.w + x) * 4, j = (y * b.w + x) * 4;
    const d = Math.max(Math.abs(a.px[i] - b.px[j]), Math.abs(a.px[i + 1] - b.px[j + 1]), Math.abs(a.px[i + 2] - b.px[j + 2]), Math.abs(a.px[i + 3] - b.px[j + 3]));
    if (d) { diff++; maxd = Math.max(maxd, d); if (!first) first = [x, y]; }
  }
  return { sizeEqual: a.w === b.w && a.h === b.h, pixels: w * h, diff, maxd, first };
}

// ---- run ------------------------------------------------------------------------------------------------------------
async function connect(opt) {   // --wait s: retry until the server is up (the exe starts at the same time)
  const until = Date.now() + (opt.wait || 0) * 1000;
  for (;;) {
    const ws = new WebSocket(opt.url);
    ws.binaryType = 'arraybuffer';
    const ok = await new Promise(r => { ws.onopen = () => r(true); ws.onerror = () => r(false); });
    if (ok) return ws;
    if (Date.now() > until) throw new Error('websocket ' + opt.url + ': cannot connect');
    await new Promise(r => setTimeout(r, 250));
  }
}
async function run(opt) {
  const st = new ViewState();
  // the server picks the gauge from the URL path ("efb" or "gauge=1" -> EFB, anything else -> panel)
  if (/^wss?:\/\/[^/]+\/?$/.test(opt.url)) opt.url = opt.url.replace(/\/?$/, '/') + (opt.gauge ? 'efb' : 'panel');
  const ws = await connect(opt);
  const t0 = Date.now();
  await new Promise((res, rej) => {
    const timer = setInterval(() => st.tick(), 1000);
    const stop = setTimeout(() => ws.close(), opt.seconds * 1000);
    ws.send(Buffer.from([2, opt.gauge]));
    ws.onmessage = e => st.message(Buffer.from(e.data));
    // the exe ending (socket reset after its last frame) is the normal end of a gate run: keep what arrived
    ws.onerror = e => { clearInterval(timer); clearTimeout(stop); if (st.stats.msgs) { st.stats.endedBy = 'error: ' + (e.message || 'socket'); res(); } else rej(new Error('websocket ' + opt.url + ': ' + (e.message || 'error'))); };
    ws.onclose = () => { clearInterval(timer); clearTimeout(stop); res(); };
  });
  const secs = (Date.now() - t0) / 1000, s = st.stats;
  const res = { url: opt.url, gauge: opt.gauge, hello: st.hello, lastFrame: st.lastFrame, endedBy: s.endedBy || 'close', seconds: +secs.toFixed(2), msgs: s.msgs, tiles: s.tiles, raw: s.raw, qoi: s.qoi, solid: s.solid || 0, bytes: s.bytes,
    tilesPerSec: +(s.tiles / secs).toFixed(1), bytesPerSec: Math.round(s.bytes / secs), ratio: s.rawBytes ? +(s.bytes / s.rawBytes).toFixed(3) : 0,
    perSec: s.perSec, errors: s.errors.slice(0, 20) };
  const F = st.fb[opt.gauge];
  if (opt.out && F) pngWrite(opt.out, F.px, F.w, F.h);
  if (opt.compare && F) res.compare = compare(F, pngRead(opt.compare), opt.crop);
  return res;
}

// ---- self-test: minimal WS server (RFC 6455, binary frames) in process ------------------------------------------------
function wsServer(onClient) {
  const http = require('http'), crypto = require('crypto');
  const srv = http.createServer();
  srv.on('upgrade', (req, sock) => {
    const acc = crypto.createHash('sha1').update(req.headers['sec-websocket-key'] + '258EAFA5-E914-47DA-95CA-C5AB0DC85B11').digest('base64');
    sock.write(`HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: ${acc}\r\n\r\n`);
    const send = (b, op = 2) => {
      const n = b.length, h = n < 126 ? Buffer.from([0x80 | op, n]) : n < 65536 ? Buffer.from([0x80 | op, 126, n >> 8, n & 255]) : (() => { const x = Buffer.alloc(10); x[0] = 0x80 | op; x[1] = 127; x.writeBigUInt64BE(BigInt(n), 2); return x; })();
      sock.write(Buffer.concat([h, b]));
    };
    let acc2 = Buffer.alloc(0);
    sock.on('data', d => {
      acc2 = Buffer.concat([acc2, d]);
      while (acc2.length >= 2) {
        let n = acc2[1] & 127, p = 2;
        if (n === 126) { n = acc2.readUInt16BE(2); p = 4; } else if (n === 127) { n = Number(acc2.readBigUInt64BE(2)); p = 10; }
        if (acc2.length < p + 4 + n) break;
        const mask = acc2.subarray(p, p + 4), pl = Buffer.from(acc2.subarray(p + 4, p + 4 + n));
        for (let i = 0; i < n; i++) pl[i] ^= mask[i & 3];
        const op = acc2[0] & 15;
        acc2 = acc2.subarray(p + 4 + n);
        if (op === 8) { send(Buffer.alloc(0), 8); sock.end(); return; }
        onClient.message && onClient.message(pl, send, sock);
      }
    });
    sock.on('error', () => {});
  });
  return srv;
}
function tileMsg(gauge, tiles) {
  const parts = [Buffer.from([1, gauge, tiles.length & 255, tiles.length >> 8, 7, 0, 0, 0, 1, 0])];
  for (const t of tiles) { const h = Buffer.alloc(13); h.writeUInt16LE(t.x, 0); h.writeUInt16LE(t.y, 2); h.writeUInt16LE(t.w, 4); h.writeUInt16LE(t.h, 6); h[8] = t.enc; h.writeUInt32LE(t.data.length, 9); parts.push(h, t.data); }
  return Buffer.concat(parts);
}
async function selftest() {
  const [W, H] = SIZE[1], img = Buffer.alloc(W * H * 4);
  for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) { const o = (y * W + x) * 4; img[o] = (x * 7) & 255; img[o + 1] = (y * 3) & 255; img[o + 2] = ((x >> 6) * 40 + (y >> 6) * 9) & 255; img[o + 3] = (x + y) % 97 ? 255 : 128; }
  for (let y = 300; y < 700; y++) img.fill(0, (y * W + 200) * 4, (y * W + 900) * 4);   // flat area (QOI runs)
  const tmp = path.join(__dirname, '..', 'out_bridge', 'selftest');
  fs.mkdirSync(tmp, { recursive: true });
  const ref = path.join(tmp, 'view_selftest_ref.png');
  pngWrite(ref, img, W, H);
  let i = 0;
  const srv = wsServer({ message: (pl, send, sock) => {
    if (pl[0] !== 2 || pl[1] !== 1) return;
    const hl = Buffer.alloc(10); hl[0] = 0; hl[1] = 1; hl.writeUInt16LE(W, 2); hl.writeUInt16LE(H, 4); hl.writeUInt16LE(64, 6); hl[8] = 1;
    send(hl);
    const T = 64, tiles = [];
    for (let ty = 0; ty < H; ty += T) for (let tx = 0; tx < W; tx += T) {
      const w = Math.min(T, W - tx), h = Math.min(T, H - ty), px = Buffer.alloc(w * h * 4);
      for (let r = 0; r < h; r++) img.copy(px, r * w * 4, ((ty + r) * W + tx) * 4, ((ty + r) * W + tx + w) * 4);
      const k = i++ % 3, solid = px.every((v, j) => v === px[j & 3]);
      tiles.push(solid ? { x: tx, y: ty, w, h, enc: 2, data: px.subarray(0, 4) } : { x: tx, y: ty, w, h, enc: k ? 1 : 0, data: k === 0 ? px : qoiEncode(px, w, h, k === 1) });
      if (tiles.length === 100) send(tileMsg(1, tiles.splice(0)));
    }
    if (tiles.length) send(tileMsg(1, tiles));
    setTimeout(() => sock.end(Buffer.from([0x88, 0])), 300);
  } });
  await new Promise(r => srv.listen(0, '127.0.0.1', r));
  const res = await run({ url: `ws://127.0.0.1:${srv.address().port}/`, gauge: 1, seconds: 5, out: path.join(tmp, 'view_selftest_out.png'), compare: ref });
  srv.close();
  const ok = res.compare && res.compare.diff === 0 && !res.errors.length && res.tiles === Math.ceil(W / 64) * Math.ceil(H / 64);
  console.log(`view_client selftest: ${ok ? 'PASS' : 'FAIL'} (${res.tiles} tiles raw ${res.raw} qoi ${res.qoi}, ${res.bytes} B, ratio ${res.ratio}, diff px ${res.compare && res.compare.diff}, errors ${res.errors.length}${res.errors.length ? ': ' + res.errors[0] : ''})`);
  return ok;
}

if (require.main === module) {
  const av = process.argv.slice(2), opt = { url: 'ws://127.0.0.1:47155/', gauge: 0, seconds: 10 };
  for (let i = 0; i < av.length; i++) {
    const a = av[i];
    if (a === '--selftest') opt.selftest = true; else if (a === '--url') opt.url = av[++i]; else if (a === '--gauge') opt.gauge = +av[++i];
    else if (a === '--seconds') opt.seconds = +av[++i]; else if (a === '--out') opt.out = av[++i]; else if (a === '--compare') opt.compare = av[++i];
    else if (a === '--crop') opt.crop = av[++i].split(',').map(Number); else if (a === '--json') opt.json = av[++i]; else if (a === '--wait') opt.wait = +av[++i]; else if (a === '--quiet') opt.quiet = true;
    else { console.error('unknown option ' + a); process.exit(2); }
  }
  (opt.selftest ? selftest().then(ok => process.exit(ok ? 0 : 1)) : run(opt).then(res => {
    if (opt.json) fs.writeFileSync(opt.json, JSON.stringify(res, null, 1));
    const c = res.compare;
    console.log(`VIEW gauge ${res.gauge}: ${res.tiles} tiles in ${res.msgs} msgs, ${res.tilesPerSec} tiles/s, ${(res.bytesPerSec / 1024).toFixed(1)} KB/s, wire/raw ${res.ratio}` +
      (c ? `; compare: ${c.diff ? `FAIL ${c.diff}/${c.pixels} px differ (max ${c.maxd}, first ${c.first})` : 'PASS pixel-equal'}${c.sizeEqual ? '' : ' (size differs)'}` : '') +
      (res.errors.length ? `; ${res.errors.length} errors: ${res.errors[0]}` : ''));
    process.exit((c && c.diff) || res.errors.length ? 1 : 0);
  })).catch(e => { console.error('VIEW FAIL: ' + e.message); process.exit(1); });
}
module.exports = { qoiDecode, qoiEncode, pngRead, pngWrite, ViewState, compare };
