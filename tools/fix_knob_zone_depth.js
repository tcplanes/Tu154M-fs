#!/usr/bin/env node
// COORD post-pass (03/12 night, user: "HSI cannot set course / heading! no clickspots"). The click quads of the PNP (HSI)
// course and heading knobs (tu154_cockpit_m428..m431_clk) were converted at the panel plane, ~2 cm BEHIND the knobs'
// front faces (glTF z 20.171 vs knob front 20.147; the pilot looks along +z). MSFS picks the nearest mesh, so the knob
// mesh itself hid the zone. Each listed quad is moved along z so that its nearest face sits GAP in front of the front
// face of the knob it belongs to (vertex positions + accessor min/max in the interior .bin/.gltf).
// Usage: node tools/fix_knob_zone_depth.js [modelDir] [--dry]     (idempotent: a quad already in front is left alone)
'use strict';
const fs = require('fs'), path = require('path'), os = require('os');
const DIR = process.argv.slice(2).find(a => !a.startsWith('--')) ||
  path.join(__dirname, '../project/PackageSources/SimObjects/Airplanes/TU154M_2024/common/model');
const DRY = process.argv.includes('--dry');
const GAP = 0.004;
// click quad -> knob mesh(es) it must sit in front of
const PAIRS = [
  ['tu154_cockpit_m429_clk', ['cockpit_1_RUS_m286']],   // PNP L course (pkp_obs_knob_L)
  ['tu154_cockpit_m428_clk', ['cockpit_1_RUS_m287']],   // PNP L heading bug (pkp_helper_course_L)
  ['tu154_cockpit_m430_clk', ['cockpit_1_RUS_m172']],   // PNP R course (pkp_obs_knob_R)
  ['tu154_cockpit_m431_clk', ['cockpit_1_RUS_m170']],   // PNP R heading bug (pkp_helper_course_R)
];
const gf = fs.readdirSync(DIR).find(f => /^x0_.*_interior\.gltf$/.test(f));
const GLTF = path.join(DIR, gf), BIN = path.join(DIR, gf.replace(/\.gltf$/, '.bin'));
const g = JSON.parse(fs.readFileSync(GLTF, 'utf8'));
let bin = fs.readFileSync(BIN);
const parent = new Map();
g.nodes.forEach((n, i) => (n.children || []).forEach(c => parent.set(c, i)));
const mul = (a, b) => { const r = new Array(16).fill(0); for (let i = 0; i < 4; i++) for (let j = 0; j < 4; j++) for (let k = 0; k < 4; k++) r[j * 4 + i] += a[k * 4 + i] * b[j * 4 + k]; return r; };
function local(n) {
  if (n.matrix) return n.matrix;
  const t = n.translation || [0, 0, 0], q = n.rotation || [0, 0, 0, 1], s = n.scale || [1, 1, 1], [x, y, z, w] = q;
  const R = [1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w), 0, 2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w), 0, 2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y), 0, 0, 0, 0, 1];
  for (let c = 0; c < 3; c++) for (let r = 0; r < 3; r++) R[c * 4 + r] *= s[c];
  R[12] = t[0]; R[13] = t[1]; R[14] = t[2]; return R;
}
function world(i) { const ch = []; for (let k = i; k != null; k = parent.get(k)) ch.unshift(k); let M = [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1]; for (const k of ch) M = mul(M, local(g.nodes[k])); return M; }
function posAcc(i) { const n = g.nodes[i]; return g.meshes[n.mesh].primitives[0].attributes.POSITION; }
// give node i's mesh its own POSITION data (a copy appended to the .bin) when the accessor or mesh is shared
function ownPositions(i) {
  const n = g.nodes[i];
  if (g.nodes.filter(m => m.mesh === n.mesh).length > 1) {   // mesh shared by several nodes -> clone the mesh
    g.meshes.push(JSON.parse(JSON.stringify(g.meshes[n.mesh]))); n.mesh = g.meshes.length - 1;
  }
  const prim = g.meshes[n.mesh].primitives[0], ai = prim.attributes.POSITION;
  let users = 0;
  for (const m of g.meshes) for (const p of m.primitives) for (const v of Object.values(p.attributes)) if (v === ai) users++;
  if (users === 1 && g.accessors.filter(a => a.bufferView === g.accessors[ai].bufferView).length === 1) return ai;
  const a = g.accessors[ai], v = g.bufferViews[a.bufferView], o = (v.byteOffset || 0) + (a.byteOffset || 0), st = v.byteStride || 12;
  const data = Buffer.alloc(a.count * 12);
  for (let k = 0; k < a.count; k++) for (let j = 0; j < 3; j++) data.writeFloatLE(bin.readFloatLE(o + k * st + 4 * j), k * 12 + 4 * j);
  const pad = (4 - (bin.length % 4)) % 4, off = bin.length + pad;
  bin = Buffer.concat([bin, Buffer.alloc(pad), data]);
  g.buffers[0].byteLength = bin.length;
  g.bufferViews.push({ buffer: 0, byteOffset: off, byteLength: data.length, target: 34962 });
  g.accessors.push({ bufferView: g.bufferViews.length - 1, byteOffset: 0, componentType: 5126, count: a.count, type: 'VEC3', min: a.min, max: a.max });
  prim.attributes.POSITION = g.accessors.length - 1;
  return prim.attributes.POSITION;
}
function read(ai) {
  const a = g.accessors[ai], v = g.bufferViews[a.bufferView], o = (v.byteOffset || 0) + (a.byteOffset || 0), st = v.byteStride || 12;
  return { a, o, st, P: [...Array(a.count)].map((_, k) => [0, 1, 2].map(j => bin.readFloatLE(o + k * st + 4 * j))) };
}
const toW = (M, p) => [0, 1, 2].map(c => M[c] * p[0] + M[4 + c] * p[1] + M[8 + c] * p[2] + M[12 + c]);
const idx = nm => { const i = g.nodes.findIndex(n => n.name === nm); if (i < 0) throw new Error('node not found: ' + nm); return i; };
let moved = 0;
for (const [clk, knobs] of PAIRS) {
  const ci = idx(clk), Mc = world(ci);
  const front = Math.min(...knobs.map(k => { const ki = idx(k), Mk = world(ki); return Math.min(...read(posAcc(ki)).P.map(p => toW(Mk, p)[2])); }));
  const W0 = read(posAcc(ci)).P.map(p => toW(Mc, p));
  const near = Math.min(...W0.map(p => p[2])), far = Math.max(...W0.map(p => p[2]));
  const target = front - GAP;               // nearest face of the quad
  if (far <= target + 1e-6) { console.log(`${clk}: already in front (z ${far.toFixed(4)} <= ${target.toFixed(4)})`); continue; }
  const r = read(DRY ? posAcc(ci) : ownPositions(ci));
  const dz = target - far;                  // world z shift (quad stays flat)
  // world delta -> local delta: solve M3 * d = [0,0,dz]
  const m = [[Mc[0], Mc[4], Mc[8]], [Mc[1], Mc[5], Mc[9]], [Mc[2], Mc[6], Mc[10]]];
  const det = m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) + m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
  const inv = [[(m[1][1] * m[2][2] - m[1][2] * m[2][1]) / det, (m[0][2] * m[2][1] - m[0][1] * m[2][2]) / det, (m[0][1] * m[1][2] - m[0][2] * m[1][1]) / det],
               [(m[1][2] * m[2][0] - m[1][0] * m[2][2]) / det, (m[0][0] * m[2][2] - m[0][2] * m[2][0]) / det, (m[0][2] * m[1][0] - m[0][0] * m[1][2]) / det],
               [(m[1][0] * m[2][1] - m[1][1] * m[2][0]) / det, (m[0][1] * m[2][0] - m[0][0] * m[2][1]) / det, (m[0][0] * m[1][1] - m[0][1] * m[1][0]) / det]];
  const d = [0, 1, 2].map(rw => inv[rw][2] * dz);
  r.P.forEach((p, k) => { for (let j = 0; j < 3; j++) { p[j] += d[j]; bin.writeFloatLE(p[j], r.o + k * r.st + 4 * j); } });
  r.a.min = [0, 1, 2].map(j => Math.min(...r.P.map(p => p[j])));
  r.a.max = [0, 1, 2].map(j => Math.max(...r.P.map(p => p[j])));
  console.log(`${clk}: z ${near.toFixed(4)}..${far.toFixed(4)} -> front of knob ${front.toFixed(4)} (moved ${dz.toFixed(4)} m)`);
  moved++;
}
if (!DRY && moved) {
  const bk = path.join(os.homedir(), 'Documents/Tu154M_MSFS_backup_0410_comp', 'knob_zone_depth_0312');
  fs.mkdirSync(bk, { recursive: true });
  for (const f of [GLTF, BIN]) { const d = path.join(bk, path.basename(path.dirname(DIR)) + '_' + path.basename(f)); if (!fs.existsSync(d)) fs.copyFileSync(f, d); }
  fs.writeFileSync(BIN, bin);
  fs.writeFileSync(GLTF, JSON.stringify(g));
}
console.log(`fix_knob_zone_depth: ${moved} zone(s) moved${DRY ? ' (dry)' : ''}`);
