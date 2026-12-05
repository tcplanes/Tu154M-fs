// fix_panel_holes.js - interior model post-pass (03/12, user flight report "weird issues on nav selectors").
// X-Plane ATTR_cockpit triangles show the 2D panel texture, which is transparent wherever Panel.png has alpha 0 and
// nothing (Plane Maker instrument / SASL screen / avionics device) draws. xp154 uses such triangles as invisible geometry,
// e.g. the boxes on the overhead DME-VOR / mile-km selector panels (px 1912..1998 x 1077..1170, both sides).
// MSFS renders TU154_PANEL opaque (VCockpit background), so they show as black boxes / plates.
// This pass deletes TU154_PANEL triangles whose UV footprint is entirely alpha 0 in Panel.png AND overlaps no rect the
// exe draws (contract/panel_rects.csv rows that are not pm_panel summaries + every Plane Maker instrument rect from
// native/src/gfx/pm_data.gen.h). Everything visible in X-Plane stays.
//   node tools\fix_panel_holes.js [model dir] [--dry]
// Idempotent (mesh.extras.t154_panel_holes). Run after the converter, any order with the other fix_* passes.
'use strict';
const fs = require('fs'), path = require('path'), zlib = require('zlib');
const ROOT = path.join(__dirname, '..');
const args = process.argv.slice(2);
const DIR = args.find(a => !a.startsWith('--')) || path.join(ROOT, 'project/PackageSources/SimObjects/Airplanes/TU154M_2024/common/model');
const DRY = args.includes('--dry');
const PANEL_PNG = 'C:/Program Files (x86)/Steam/steamapps/common/X-Plane 12/Aircraft$1Tu154M/cockpit_3d/-PANELS-/Panel.png';
const TW = 4096, TH = 3096;
const GLTF = path.join(DIR, 'x0_TU154M_2024_interior.gltf'), BIN = path.join(DIR, 'x0_TU154M_2024_interior.bin');
const g = JSON.parse(fs.readFileSync(GLTF, 'utf8'));
let bin = fs.readFileSync(BIN);

// ---- Panel.png alpha (rows top-down = v_gltf * TH)
function png(file) {
  const b = fs.readFileSync(file); let p = 8, w, h, ct, bd; const id = [];
  while (p < b.length) { const len = b.readUInt32BE(p), ty = b.toString('ascii', p + 4, p + 8);
    if (ty === 'IHDR') { w = b.readUInt32BE(p + 8); h = b.readUInt32BE(p + 12); bd = b[p + 16]; ct = b[p + 17]; }
    if (ty === 'IDAT') id.push(b.slice(p + 8, p + 8 + len)); p += 12 + len; }
  if (bd !== 8 || ct !== 6) throw new Error('Panel.png: expected 8-bit RGBA');
  const st = w * 4, raw = zlib.inflateSync(Buffer.concat(id)), A = new Uint8Array(w * h);
  let prev = Buffer.alloc(st), pos = 0;
  for (let y = 0; y < h; y++) {
    const f = raw[pos++], c = Buffer.from(raw.slice(pos, pos + st)); pos += st;
    for (let x = 0; x < st; x++) { const a = x >= 4 ? c[x - 4] : 0, u = prev[x], d = x >= 4 ? prev[x - 4] : 0; let v = c[x];
      if (f === 1) v += a; else if (f === 2) v += u; else if (f === 3) v += (a + u) >> 1;
      else if (f === 4) { const q = a + u - d, pa = Math.abs(q - a), pb = Math.abs(q - u), pc = Math.abs(q - d); v += pa <= pb && pa <= pc ? a : pb <= pc ? u : d; }
      c[x] = v & 255; }
    for (let x = 0; x < w; x++) A[y * w + x] = c[x * 4 + 3];
    prev = c;
  }
  return { w, h, A };
}
const P = png(PANEL_PNG);
if (P.w !== TW || P.h !== TH) throw new Error('Panel.png size ' + P.w + 'x' + P.h);

// ---- drawn rects (y up, panel px) -> top-down
const drawn = [];
for (const line of fs.readFileSync(path.join(ROOT, 'contract/panel_rects.csv'), 'utf8').split(/\r?\n/).slice(1)) {
  const c = line.split(','); if (c[1] !== 'TU154_PANEL' || c[0] === 'PANEL' || /pm_panel/.test(line)) continue;
  drawn.push({ id: c[0], x: +c[4], y: +c[5], w: +c[6], h: +c[7] });
}
const pm = fs.readFileSync(path.join(ROOT, 'native/src/gfx/pm_data.gen.h'), 'utf8');
const ent = pm.slice(pm.indexOf('kEnt[] = {'));
for (const r of ent.split('\n').slice(1)) {
  if (r.startsWith('};')) break;
  const m = r.match(/\{\s*\d+,\s*\d+,\s*(-?[\d.]+)f?,\s*(-?[\d.]+)f?,\s*(-?[\d.]+)f?,\s*(-?[\d.]+)f?/);
  if (m) drawn.push({ id: 'pm', x: +m[1], y: +m[2], w: +m[3], h: +m[4] });
}
const pad = 4;
const overlapsDrawn = (x0, y0, x1, y1) => {   // top-down px box
  const yu0 = TH - y1, yu1 = TH - y0;
  return drawn.some(r => x0 < r.x + r.w + pad && x1 > r.x - pad && yu0 < r.y + r.h + pad && yu1 > r.y - pad);
};
const allTransparent = (x0, y0, x1, y1) => {
  const X0 = Math.max(0, Math.floor(x0) - 1), X1 = Math.min(TW - 1, Math.ceil(x1) + 1), Y0 = Math.max(0, Math.floor(y0) - 1), Y1 = Math.min(TH - 1, Math.ceil(y1) + 1);
  for (let y = Y0; y <= Y1; y++) for (let x = X0; x <= X1; x++) if (P.A[y * TW + x] > 0) return false;
  return true;
};

// ---- glTF
const mat = g.materials.findIndex(m => m.name === 'TU154_PANEL');
if (mat < 0) { console.log('no TU154_PANEL material'); process.exit(0); }
const NC = { SCALAR: 1, VEC2: 2, VEC3: 3 };
const RD = { 5126: ['readFloatLE', 4], 5125: ['readUInt32LE', 4], 5123: ['readUInt16LE', 2], 5121: ['readUInt8', 1] };
function rd(i) { const a = g.accessors[i], bv = g.bufferViews[a.bufferView], n = NC[a.type], [fn, sz] = RD[a.componentType];
  const st = bv.byteStride || n * sz, off = (bv.byteOffset || 0) + (a.byteOffset || 0), o = [];
  for (let k = 0; k < a.count; k++) for (let j = 0; j < n; j++) o.push(bin[fn](off + k * st + j * sz)); return o; }
const chunks = []; let binLen = bin.length;
function addIdx(arr) {
  const buf = Buffer.alloc(arr.length * 4); arr.forEach((v, k) => buf.writeUInt32LE(v, k * 4));
  const padb = (4 - binLen % 4) % 4; if (padb) { chunks.push(Buffer.alloc(padb)); binLen += padb; }
  g.bufferViews.push({ buffer: 0, byteOffset: binLen, byteLength: buf.length, target: 34963 }); chunks.push(buf); binLen += buf.length;
  g.accessors.push({ bufferView: g.bufferViews.length - 1, componentType: 5125, count: arr.length, type: 'SCALAR', min: [Math.min(...arr)], max: [Math.max(...arr)] });
  return g.accessors.length - 1;
}
let removed = 0, kept = 0, meshesTouched = 0, skippedDone = 0;
const report = [];
g.meshes.forEach((me, mi) => {
  if (!me.primitives.some(p => p.material === mat)) return;
  if (me.extras && me.extras.t154_panel_holes) { skippedDone++; return; }
  const node = g.nodes.find(n => n.mesh === mi);
  let touched = false;
  me.primitives = me.primitives.filter(p => {
    if (p.material !== mat) return true;
    const uv = rd(p.attributes.TEXCOORD_0), ix = rd(p.indices), keep = [];
    let rm = 0;
    for (let t = 0; t < ix.length; t += 3) {
      const us = [0, 1, 2].map(j => uv[ix[t + j] * 2] * TW), vs = [0, 1, 2].map(j => uv[ix[t + j] * 2 + 1] * TH);
      const x0 = Math.min(...us), x1 = Math.max(...us), y0 = Math.min(...vs), y1 = Math.max(...vs);
      if (x0 >= 0 && x1 <= TW && y0 >= 0 && y1 <= TH && allTransparent(x0, y0, x1, y1) && !overlapsDrawn(x0, y0, x1, y1)) {
        rm++; report.push(`${node ? node.name : 'mesh' + mi}: tri ${t / 3} px ${Math.round(x0)},${Math.round(y0)}..${Math.round(x1)},${Math.round(y1)}`);
      } else keep.push(ix[t], ix[t + 1], ix[t + 2]);
    }
    removed += rm; kept += keep.length / 3;
    if (!rm) return true;
    touched = true;
    if (!keep.length) return false;
    if (!DRY) p.indices = addIdx(keep);
    return true;
  });
  if (touched) { meshesTouched++; if (!DRY) me.extras = Object.assign({}, me.extras, { t154_panel_holes: 1 }); }
  if (touched && !me.primitives.length && node && !DRY) {   // nothing left: keep the node (XML may reference it), drop its mesh
    me.primitives = []; delete node.mesh; node.extras = Object.assign({}, node.extras, { t154_panel_holes_emptied: 1 });
  }
});
if (process.env.T154_VERBOSE || DRY) report.forEach(r => console.log('  ' + r));
console.log(`TU154_PANEL triangles removed ${removed}, kept ${kept}, meshes changed ${meshesTouched}, already done ${skippedDone}` + (DRY ? ' (dry run)' : ''));
if (!DRY && removed) {
  // a glTF mesh must have >= 1 primitive: remove emptied meshes from the list and renumber
  const dead = new Set(); g.meshes.forEach((m, i) => { if (!m.primitives.length) dead.add(i); });
  if (dead.size) {
    const map = []; let k = 0; g.meshes.forEach((m, i) => { map[i] = dead.has(i) ? -1 : k++; });
    g.meshes = g.meshes.filter((m, i) => !dead.has(i));
    for (const n of g.nodes) if (n.mesh !== undefined) n.mesh = map[n.mesh];
  }
  const nb = Buffer.concat([bin, ...chunks]); g.buffers[0].byteLength = nb.length;
  fs.writeFileSync(BIN, nb); fs.writeFileSync(GLTF, JSON.stringify(g));
  console.log(`written: bin ${bin.length} -> ${nb.length} bytes, gltf (${dead.size} emptied meshes removed)`);
}
