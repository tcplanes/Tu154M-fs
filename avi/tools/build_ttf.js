// Build a TrueType (glyf) font from cubic outlines dumped by otf_outlines.ps1 (CFF/OTF -> TTF for NanoVG / stb_truetype,
// which rejects CFF fonts: the UNS CDU font MS33558C.otf). Cubics -> quadratics (adaptive split, max error 0.5 unit),
// contours reversed to the TrueType clockwise convention. Minimal table set: head hhea maxp OS/2 hmtx cmap(4) loca glyf name post.
// usage: node build_ttf.js <outlines.json> <out.ttf> <family name>
const fs = require('fs');
const [inf, outf, family = 'Converted'] = process.argv.slice(2);
const J = JSON.parse(fs.readFileSync(inf, 'utf8'));
const upem = J.upem;
// ---------------------------------------------------------------- outlines -> TT points
function cubicToQuads(p0, p1, p2, p3, out, depth = 0) {
  // single-quad approximation control point; error estimate from the cubic's third difference
  const cx = (3 * (p1[0] + p2[0]) - p0[0] - p3[0]) / 4, cy = (3 * (p1[1] + p2[1]) - p0[1] - p3[1]) / 4;
  const ex = p3[0] - 3 * p2[0] + 3 * p1[0] - p0[0], ey = p3[1] - 3 * p2[1] + 3 * p1[1] - p0[1];
  const err = Math.sqrt(ex * ex + ey * ey) * Math.sqrt(3) / 36;
  if (err <= 0.5 || depth > 6) { out.push([cx, cy, 0], [p3[0], p3[1], 1]); return; }
  const m = (a, b) => [(a[0] + b[0]) / 2, (a[1] + b[1]) / 2];
  const p01 = m(p0, p1), p12 = m(p1, p2), p23 = m(p2, p3), p012 = m(p01, p12), p123 = m(p12, p23), mid = m(p012, p123);
  cubicToQuads(p0, p01, p012, mid, out, depth + 1); cubicToQuads(mid, p123, p23, p3, out, depth + 1);
}
function contourPoints(c) {
  const pts = []; let cur = null, start = null;
  for (const s of c) {
    if (s[0] === 'M') { cur = [s[1], s[2]]; start = cur; pts.push([cur[0], cur[1], 1]); }
    else if (s[0] === 'L') { cur = [s[1], s[2]]; pts.push([cur[0], cur[1], 1]); }
    else if (s[0] === 'Q') { pts.push([s[1], s[2], 0], [s[3], s[4], 1]); cur = [s[3], s[4]]; }
    else if (s[0] === 'C') { const q = []; cubicToQuads(cur, [s[1], s[2]], [s[3], s[4]], [s[5], s[6]], q); pts.push(...q); cur = [s[5], s[6]]; }
  }
  // drop a closing point equal to the start
  const l = pts[pts.length - 1];
  if (pts.length > 1 && l[2] === 1 && Math.round(l[0]) === Math.round(start[0]) && Math.round(l[1]) === Math.round(start[1])) pts.pop();
  // reverse direction (CFF counter-clockwise outer -> TrueType clockwise), keep point 0 on-curve
  const r = [pts[0], ...pts.slice(1).reverse()];
  return r.map(p => [Math.round(p[0]), Math.round(p[1]), p[2]]);
}
const glyphs = [{ code: -1, adv: Math.round(upem / 2), contours: [] }];   // .notdef
for (const g of J.glyphs.sort((a, b) => a.code - b.code)) glyphs.push({ code: g.code, adv: Math.round(g.adv), contours: g.contours.map(contourPoints).filter(c => c.length >= 2) });
// ---------------------------------------------------------------- binary helpers
class W { constructor() { this.b = []; } u8(v) { this.b.push(v & 255); } u16(v) { this.u8(v >> 8); this.u8(v); } i16(v) { this.u16(v < 0 ? v + 65536 : v); }
  u32(v) { this.u16((v >>> 16) & 65535); this.u16(v & 65535); } bytes(a) { for (const x of a) this.u8(x); } pad() { while (this.b.length % 4) this.u8(0); } buf() { return Buffer.from(this.b); } }
// glyf + loca
const glyf = new W(), loca = [];
let xMinAll = 1e9, yMinAll = 1e9, xMaxAll = -1e9, yMaxAll = -1e9, maxPts = 0, maxCont = 0;
const bboxes = [];
for (const g of glyphs) {
  loca.push(glyf.b.length);
  if (!g.contours.length) { bboxes.push([0, 0, 0, 0]); continue; }
  const all = g.contours.flat();
  const xs = all.map(p => p[0]), ys = all.map(p => p[1]);
  const bb = [Math.min(...xs), Math.min(...ys), Math.max(...xs), Math.max(...ys)]; bboxes.push(bb);
  xMinAll = Math.min(xMinAll, bb[0]); yMinAll = Math.min(yMinAll, bb[1]); xMaxAll = Math.max(xMaxAll, bb[2]); yMaxAll = Math.max(yMaxAll, bb[3]);
  maxPts = Math.max(maxPts, all.length); maxCont = Math.max(maxCont, g.contours.length);
  glyf.i16(g.contours.length); glyf.i16(bb[0]); glyf.i16(bb[1]); glyf.i16(bb[2]); glyf.i16(bb[3]);
  let n = 0; for (const c of g.contours) { n += c.length; glyf.u16(n - 1); }
  glyf.u16(0);                                  // instructionLength
  for (const p of all) glyf.u8(p[2] ? 1 : 0);   // flags: on-curve bit only, 2-byte coords
  let px = 0; for (const p of all) { glyf.i16(p[0] - px); px = p[0]; }
  let py = 0; for (const p of all) { glyf.i16(p[1] - py); py = p[1]; }
  glyf.pad();
}
loca.push(glyf.b.length);
const locaW = new W(); for (const o of loca) locaW.u32(o);
// cmap format 4 (BMP)
const map = glyphs.map((g, i) => [g.code, i]).filter(x => x[0] >= 0 && x[0] <= 0xFFFF).sort((a, b) => a[0] - b[0]);
const segs = []; for (const [c, gi] of map) { const s = segs[segs.length - 1]; if (s && c === s.end + 1 && gi - c === s.delta) s.end = c; else segs.push({ start: c, end: c, delta: gi - c }); }
segs.push({ start: 0xFFFF, end: 0xFFFF, delta: 1 });
const sc = segs.length, sr = 2 * Math.pow(2, Math.floor(Math.log2(sc)));
const c4 = new W(); c4.u16(4); c4.u16(16 + sc * 8); c4.u16(0); c4.u16(sc * 2); c4.u16(sr); c4.u16(Math.log2(sr / 2)); c4.u16(sc * 2 - sr);
for (const s of segs) c4.u16(s.end); c4.u16(0); for (const s of segs) c4.u16(s.start); for (const s of segs) c4.i16(((s.delta + 32768) % 65536) - 32768); for (const s of segs) c4.u16(0);
const cmap = new W(); cmap.u16(0); cmap.u16(2); cmap.u16(0); cmap.u16(3); cmap.u32(20); cmap.u16(3); cmap.u16(1); cmap.u32(20); cmap.bytes(c4.b);
// hmtx
const hmtx = new W(); glyphs.forEach((g, i) => { hmtx.u16(g.adv); hmtx.i16(bboxes[i][0]); });
const advMax = Math.max(...glyphs.map(g => g.adv));
const asc = Math.round(J.ascent), desc = Math.round(J.descent);
// head
const head = new W(); head.u32(0x00010000); head.u32(0x00010000); head.u32(0); head.u32(0x5F0F3CF5); head.u16(0x000B); head.u16(upem);
head.u32(0); head.u32(0); head.u32(0); head.u32(0); head.i16(xMinAll); head.i16(yMinAll); head.i16(xMaxAll); head.i16(yMaxAll);
head.u16(0); head.u16(8); head.i16(2); head.i16(1); head.i16(0);   // macStyle, lowestRecPPEM, fontDirectionHint, indexToLocFormat=1 (long), glyphDataFormat
const hhea = new W(); hhea.u32(0x00010000); hhea.i16(asc); hhea.i16(-desc); hhea.i16(0); hhea.u16(advMax); hhea.i16(Math.min(...bboxes.map(b => b[0])));
hhea.i16(0); hhea.i16(xMaxAll); hhea.i16(1); hhea.i16(0); hhea.i16(0); for (let i = 0; i < 4; i++) hhea.i16(0); hhea.i16(0); hhea.u16(glyphs.length);
const maxp = new W(); maxp.u32(0x00010000); maxp.u16(glyphs.length); maxp.u16(maxPts); maxp.u16(maxCont); maxp.u16(0); maxp.u16(0); maxp.u16(2);
for (let i = 0; i < 8; i++) maxp.u16(0);
const os2 = new W(); os2.u16(3); os2.i16(Math.round(advMax / 2)); os2.u16(400); os2.u16(5); os2.u16(0);
for (let i = 0; i < 10; i++) os2.i16(0); os2.i16(0); for (let i = 0; i < 10; i++) os2.u8(0); for (let i = 0; i < 4; i++) os2.u32(0); os2.bytes([65, 86, 73, 32]);
os2.u16(0x40); os2.u16(map.length ? map[0][0] : 32); os2.u16(map.length ? map[map.length - 1][0] : 126); os2.i16(asc); os2.i16(-desc); os2.i16(0); os2.u16(asc); os2.u16(desc);
os2.u32(1); os2.u32(0); os2.i16(Math.round(J.capHeight * 0.7)); os2.i16(Math.round(J.capHeight)); os2.u16(0); os2.u16(32); os2.u16(0);
const strs = [[1, family], [2, 'Regular'], [3, family + ' (AVI TTF conversion)'], [4, family], [5, 'Version 1.0'], [6, family.replace(/\s/g, '')]];
const name = new W(); name.u16(0); name.u16(strs.length); name.u16(6 + strs.length * 12);
let off = 0; const sdata = [];
for (const [id, s] of strs) { const b = Buffer.from(s, 'utf16le').swap16(); name.u16(3); name.u16(1); name.u16(0x409); name.u16(id); name.u16(b.length); name.u16(off); off += b.length; sdata.push(b); }
for (const b of sdata) name.bytes(b);
const post = new W(); post.u32(0x00030000); post.u32(0); post.i16(-100); post.i16(50); post.u32(1); for (let i = 0; i < 4; i++) post.u32(0);
// ---------------------------------------------------------------- assemble
const tables = { 'OS/2': os2, cmap, glyf, head, hhea, hmtx, loca: locaW, maxp, name, post };
const tags = Object.keys(tables).sort();
const n = tags.length, es = Math.floor(Math.log2(n)), srh = Math.pow(2, es) * 16;
const font = new W(); font.u32(0x00010000); font.u16(n); font.u16(srh); font.u16(es); font.u16(n * 16 - srh);
let offset = 12 + n * 16; const bodies = [];
function csum(buf) { let s = 0; const b = Buffer.concat([buf, Buffer.alloc((4 - buf.length % 4) % 4)]); for (let i = 0; i < b.length; i += 4) s = (s + b.readUInt32BE(i)) >>> 0; return s; }
for (const t of tags) { const b = tables[t].buf(); font.bytes(Buffer.from(t.padEnd(4))); font.u32(csum(b)); font.u32(offset); font.u32(b.length); bodies.push(b); offset += b.length + ((4 - b.length % 4) % 4); }
for (const b of bodies) { font.bytes(b); font.pad(); }
const out = font.buf();
const headOff = 12 + n * 16 + bodies.slice(0, tags.indexOf('head')).reduce((a, b) => a + b.length + ((4 - b.length % 4) % 4), 0);
out.writeUInt32BE((0xB1B0AFBA - csum(out)) >>> 0, headOff + 8);
fs.writeFileSync(outf, out);
console.log(`${outf}: ${glyphs.length} glyphs, ${out.length} bytes, maxPts ${maxPts}, bbox ${xMinAll},${yMinAll}..${xMaxAll},${yMaxAll}`);
