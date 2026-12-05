#!/usr/bin/env node
// Generates the two display fonts of the systems app from scratch (own work, GPL-3.0, no third-party outlines):
//   t154_seg7.ttf  - 7-segment digits for the DME / ILS / TCAS / SO-72 readouts. It replaces digital7.ttf (Style-7,
//                    no open licence) and keeps its metrics (2048 upem, digit ink 123..905 x 0..1434, advance 1028,
//                    '1' 376, '3'/'7' 931) so scr_radio.cpp / scr_tcas.cpp lay the digits out unchanged.
//   t154_morse.ttf - Morse ident font for the NVU PA-3 map. It replaces morse.ttf (origin unknown) with the same
//                    geometry (1024 upem, unit 128: dot 1u, dash 4u, element gap 2u, side bearing 1u, bar y 256..384).
// Usage: node native/tools/gen_free_fonts.js [outDir]   (default: the Custom Module folder of the package sources)
'use strict';
const fs = require('fs'), path = require('path');
const OUT = process.argv[2] || path.join(__dirname, '../../project/PackageSources/html_ui/Pages/VCockpit/Instruments/TU154M/SASL/xp/Aircraft/tu154m/plugins/sasl/data/modules/Custom Module');

// ---- minimal TrueType writer: glyphs = list of polygons (on-curve points, clockwise = filled) ----------------------
function ttf({ family, upem, asc, desc, glyphs }) {   // glyphs: [{ch, adv, polys}] ; glyph 0 = .notdef
  const all = [{ ch: null, adv: Math.round(upem / 2), polys: [] }, ...glyphs];
  const glyf = [], loca = [0];
  let xMin = 0, yMin = 0, xMax = 0, yMax = 0, maxPts = 0, maxCont = 0;
  for (const g of all) {
    if (!g.polys.length) { loca.push(loca[loca.length - 1]); g.lsb = 0; continue; }
    const P = g.polys.map(p => p.map(([x, y]) => [Math.round(x), Math.round(y)]));
    const xs = P.flat().map(p => p[0]), ys = P.flat().map(p => p[1]);
    const bb = [Math.min(...xs), Math.min(...ys), Math.max(...xs), Math.max(...ys)];
    g.lsb = bb[0]; xMin = Math.min(xMin, bb[0]); yMin = Math.min(yMin, bb[1]); xMax = Math.max(xMax, bb[2]); yMax = Math.max(yMax, bb[3]);
    const n = P.reduce((a, p) => a + p.length, 0); maxPts = Math.max(maxPts, n); maxCont = Math.max(maxCont, P.length);
    const parts = [];
    const hdr = Buffer.alloc(10); hdr.writeInt16BE(P.length, 0); bb.forEach((v, k) => hdr.writeInt16BE(v, 2 + 2 * k)); parts.push(hdr);
    const ends = Buffer.alloc(2 * P.length); let e = -1; P.forEach((p, k) => { e += p.length; ends.writeUInt16BE(e, 2 * k); }); parts.push(ends);
    parts.push(Buffer.from([0, 0]));                               // no instructions
    parts.push(Buffer.alloc(n, 1));                                // flags: on-curve, 16-bit deltas
    const xy = Buffer.alloc(4 * n); let lx = 0, ly = 0, o = 0;
    for (const p of P) for (const [x] of p) { xy.writeInt16BE(x - lx, o); lx = x; o += 2; }
    for (const p of P) for (const [, y] of p) { xy.writeInt16BE(y - ly, o); ly = y; o += 2; }
    parts.push(xy);
    let b = Buffer.concat(parts); if (b.length % 4) b = Buffer.concat([b, Buffer.alloc(4 - b.length % 4)]);
    glyf.push(b); loca.push(loca[loca.length - 1] + b.length);
  }
  const N = all.length, T = {};
  T.glyf = Buffer.concat(glyf);
  T.loca = Buffer.alloc(4 * (N + 1)); loca.forEach((v, i) => T.loca.writeUInt32BE(v, 4 * i));
  T.hmtx = Buffer.alloc(4 * N); all.forEach((g, i) => { T.hmtx.writeUInt16BE(g.adv, 4 * i); T.hmtx.writeInt16BE(g.lsb, 4 * i + 2); });
  const head = Buffer.alloc(54);
  head.writeUInt32BE(0x00010000, 0); head.writeUInt32BE(0x00010000, 4); head.writeUInt32BE(0x5F0F3CF5, 12);
  head.writeUInt16BE(0x000B, 16); head.writeUInt16BE(upem, 18);
  [xMin, yMin, xMax, yMax].forEach((v, k) => head.writeInt16BE(v, 36 + 2 * k));
  head.writeUInt16BE(8, 46); head.writeInt16BE(2, 48); head.writeInt16BE(1, 50); T.head = head;   // long loca
  const hhea = Buffer.alloc(36);
  hhea.writeUInt32BE(0x00010000, 0); hhea.writeInt16BE(asc, 4); hhea.writeInt16BE(desc, 6);
  hhea.writeUInt16BE(Math.max(...all.map(g => g.adv)), 10); hhea.writeInt16BE(xMin, 12); hhea.writeInt16BE(0, 14); hhea.writeInt16BE(xMax, 16);
  hhea.writeInt16BE(1, 18); hhea.writeUInt16BE(N, 34); T.hhea = hhea;
  const maxp = Buffer.alloc(32); maxp.writeUInt32BE(0x00010000, 0); maxp.writeUInt16BE(N, 4); maxp.writeUInt16BE(maxPts, 6);
  maxp.writeUInt16BE(maxCont, 8); maxp.writeUInt16BE(2, 14); T.maxp = maxp;
  const post = Buffer.alloc(32); post.writeUInt32BE(0x00030000, 0); T.post = post;
  // cmap: format 4, one segment per mapped char (+ terminator)
  const cm = all.map((g, i) => [g.ch, i]).filter(([c]) => c != null).map(([c, i]) => [c.charCodeAt(0), i]).sort((a, b) => a[0] - b[0]);
  const segs = [...cm.map(([c, i]) => [c, c, (i - c) & 0xffff]), [0xffff, 0xffff, 1]], S = segs.length;
  const f4 = Buffer.alloc(16 + 8 * S); let sr = 1; while (sr * 2 <= S) sr *= 2;
  f4.writeUInt16BE(4, 0); f4.writeUInt16BE(f4.length, 2); f4.writeUInt16BE(2 * S, 6); f4.writeUInt16BE(2 * sr, 8);
  f4.writeUInt16BE(Math.log2(sr), 10); f4.writeUInt16BE(2 * S - 2 * sr, 12);
  segs.forEach(([s, e, d], k) => { f4.writeUInt16BE(e, 14 + 2 * k); f4.writeUInt16BE(s, 16 + 2 * S + 2 * k); f4.writeUInt16BE(d, 16 + 4 * S + 2 * k); });
  T.cmap = Buffer.concat([Buffer.from([0, 0, 0, 1, 0, 3, 0, 1, 0, 0, 0, 12]), f4]);
  const names = [[1, family], [2, 'Regular'], [4, family], [6, family.replace(/\s/g, '')], [0, 'Generated by gen_free_fonts.js, GPL-3.0']];
  const strs = names.map(([, s]) => Buffer.from(s, 'utf16le').swap16());
  const nm = Buffer.alloc(6 + 12 * names.length); nm.writeUInt16BE(names.length, 2); nm.writeUInt16BE(nm.length, 4);
  let so = 0; names.forEach(([id], k) => { const o = 6 + 12 * k; nm.writeUInt16BE(3, o); nm.writeUInt16BE(1, o + 2); nm.writeUInt16BE(0x409, o + 4);
    nm.writeUInt16BE(id, o + 6); nm.writeUInt16BE(strs[k].length, o + 8); nm.writeUInt16BE(so, o + 10); so += strs[k].length; });
  T.name = Buffer.concat([nm, ...strs]);
  const tags = Object.keys(T).sort(), nt = tags.length;
  let off = 12 + 16 * nt; const dir = Buffer.alloc(off); dir.writeUInt32BE(0x00010000, 0); dir.writeUInt16BE(nt, 4);
  let es = 1; while (es * 2 <= nt) es *= 2; dir.writeUInt16BE(16 * es, 6); dir.writeUInt16BE(Math.log2(es), 8); dir.writeUInt16BE(16 * nt - 16 * es, 10);
  const body = [];
  const sum = b => { let s = 0; const p = Buffer.concat([b, Buffer.alloc((4 - b.length % 4) % 4)]); for (let i = 0; i < p.length; i += 4) s = (s + p.readUInt32BE(i)) >>> 0; return s; };
  tags.forEach((t, k) => { const b = T[t]; const o = 12 + 16 * k; dir.write(t, o, 'ascii'); dir.writeUInt32BE(sum(b), o + 4); dir.writeUInt32BE(off, o + 8); dir.writeUInt32BE(b.length, o + 12);
    body.push(Buffer.concat([b, Buffer.alloc((4 - b.length % 4) % 4)])); off += body[body.length - 1].length; });
  const font = Buffer.concat([dir, ...body]);
  const hoff = 12 + 16 * nt + body.slice(0, tags.indexOf('head')).reduce((a, b) => a + b.length, 0);
  font.writeUInt32BE((0xB1B0AFBA - sum(font)) >>> 0, hoff + 8);
  return font;
}

// ---- 7-segment font ---------------------------------------------------------------------------------------------------
const rect = (x0, y0, x1, y1) => [[x0, y0], [x0, y1], [x1, y1], [x1, y0]];   // clockwise (y up)
function seg7(x0, x1, segs) {        // segment letters a..g over the box x0..x1 x 0..1434
  const y0 = 0, y1 = 1434, ym = 717, t = 130, g = 14, h = t / 2, P = [];
  const hor = (y) => [[x0 + h + g, y], [x0 + t + g, y + h], [x1 - t - g, y + h], [x1 - h - g, y], [x1 - t - g, y - h], [x0 + t + g, y - h]];
  const ver = (x, ya, yb) => [[x, ya + h + g], [x - h, ya + t + g], [x - h, yb - t - g], [x, yb - h - g], [x + h, yb - t - g], [x + h, ya + t + g]];
  const S = { a: hor(y1 - h), g: hor(ym), d: hor(y0 + h), f: ver(x0 + h, ym, y1), b: ver(x1 - h, ym, y1), e: ver(x0 + h, y0, ym), c: ver(x1 - h, y0, ym) };
  for (const s of segs) P.push(S[s]);
  return P;
}
const DIG = { 0: 'abcdef', 1: 'bc', 2: 'abged', 3: 'abgcd', 4: 'fgbc', 5: 'afgcd', 6: 'afgedc', 7: 'abc', 8: 'abcdefg', 9: 'abcdfg',
  A: 'abcefg', b: 'cdefg', C: 'adef', c: 'deg', d: 'bcdeg', E: 'adefg', F: 'aefg', H: 'bcefg', h: 'cefg', L: 'def', n: 'ceg',
  o: 'cdeg', P: 'abefg', r: 'eg', t: 'defg', U: 'bcdef', u: 'cde', y: 'bcdfg', J: 'bcde', S: 'afgcd' };
const segGlyphs = [];
for (const [ch, s] of Object.entries(DIG)) {
  if (ch === '1') { segGlyphs.push({ ch, adv: 376, polys: s.split('').map(k => seg7(253 - 782, 253, k)[0]) }); continue; }
  const narrow = ch === '3' || ch === '7';
  segGlyphs.push({ ch, adv: narrow ? 931 : 1028, polys: seg7(123, narrow ? 807 : 905, s) });
}
for (const [a, b] of [['B', 'b'], ['D', 'd'], ['N', 'n'], ['O', 'o'], ['R', 'r'], ['T', 't'], ['Y', 'y'], ['G', '6'], ['I', '1'], ['Z', '2']])
  segGlyphs.push({ ...segGlyphs.find(g => g.ch === b), ch: a });
for (const ch of 'abcdefhnortuy') if (!segGlyphs.find(g => g.ch === ch)) { const u = segGlyphs.find(g => g.ch === ch.toUpperCase()); if (u) segGlyphs.push({ ...u, ch }); }
segGlyphs.push({ ch: '-', adv: 831, polys: [rect(123, 651, 709, 782)] });
segGlyphs.push({ ch: '.', adv: 144, polys: [rect(7, 3, 137, 133)] });
segGlyphs.push({ ch: ':', adv: 376, polys: [rect(123, 300, 253, 430), rect(123, 1000, 253, 1130)] });
segGlyphs.push({ ch: ' ', adv: 614, polys: [] });

// ---- Morse font -------------------------------------------------------------------------------------------------------
const MORSE = { A: '.-', B: '-...', C: '-.-.', D: '-..', E: '.', F: '..-.', G: '--.', H: '....', I: '..', J: '.---', K: '-.-', L: '.-..',
  M: '--', N: '-.', O: '---', P: '.--.', Q: '--.-', R: '.-.', S: '...', T: '-', U: '..-', V: '...-', W: '.--', X: '-..-', Y: '-.--',
  Z: '--..', 0: '-----', 1: '.----', 2: '..---', 3: '...--', 4: '....-', 5: '.....', 6: '-....', 7: '--...', 8: '---..', 9: '----.' };
const U = 128, morseGlyphs = [];
for (const [ch, code] of Object.entries(MORSE)) {
  let x = U; const polys = [];
  for (const e of code) { const w = e === '.' ? U : 4 * U; polys.push(rect(x, 2 * U, x + w, 3 * U)); x += w + 2 * U; }
  const g = { ch, adv: x - U, polys };
  morseGlyphs.push(g);
  if (/[A-Z]/.test(ch)) morseGlyphs.push({ ...g, ch: ch.toLowerCase() });
}
morseGlyphs.push({ ch: ' ', adv: 640, polys: [] });

fs.mkdirSync(OUT, { recursive: true });
fs.writeFileSync(path.join(OUT, 't154_seg7.ttf'), ttf({ family: 'T154 Seg7', upem: 2048, asc: 1770, desc: -357, glyphs: segGlyphs }));
fs.writeFileSync(path.join(OUT, 't154_morse.ttf'), ttf({ family: 'T154 Morse', upem: 1024, asc: 640, desc: 0, glyphs: morseGlyphs }));
console.log(`gen_free_fonts: t154_seg7.ttf (${segGlyphs.length} glyphs), t154_morse.ttf (${morseGlyphs.length} glyphs) -> ${OUT}`);
