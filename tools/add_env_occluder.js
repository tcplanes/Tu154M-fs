// add_env_occluder.js - interior model post-pass (03/12, user: "snow particles are going through the cockpit").
// MSFS hides rain / snow / trees inside a cockpit only where an EnvironmentOccluder mesh covers it
// (SDK: Cockpit collision meshes and occluders - a volume over the whole cockpit, normals facing OUT, LOD0 only,
// material extension ASOBO_material_environment_occluder {enabled:true}). xp154 has no such mesh (X-Plane has no need).
// This pass lofts a closed volume from the cockpit shell (material cockpit_2): every SLICE m along z the convex hull of
// the shell's cross-section, sampled at K angles around a fixed axis and pulled INSET m inwards, plus end caps.
// Adds node T154N_env_occluder (child of the interior root node), material T154_ENV_OCCLUDER, and appends the buffers
// to x0_TU154M_2024_interior.bin. Idempotent (node name).
//   node tools\add_env_occluder.js [model dir] [--dry]
// Run after the converter, any order with the other fix_* passes (before fix_anim_extrap, like the rest).
'use strict';
const fs = require('fs'), path = require('path');
const ROOT = path.join(__dirname, '..');
const args = process.argv.slice(2);
const DIR = args.find(a => !a.startsWith('--')) || path.join(ROOT, 'project/PackageSources/SimObjects/Airplanes/TU154M_2024/common/model');
const DRY = args.includes('--dry');
const GLTF = path.join(DIR, 'x0_TU154M_2024_interior.gltf'), BIN = path.join(DIR, 'x0_TU154M_2024_interior.bin');
const BACKUP = path.join(process.env.USERPROFILE || '%USERPROFILE%', 'Documents', 'Tu154M_MSFS_backup_0410_comp', 'env_occluder_0312');
const SHELL_MAT = 'cockpit_2', NODE = 'T154N_env_occluder', MAT = 'T154_ENV_OCCLUDER', EXT = 'ASOBO_material_environment_occluder';
const SLICE = 0.10, BAND = 0.15, K = 48, INSET = 0.020, SMOOTH = 2;   // SMOOTH: outer envelope over this + the next 2 rings FORWARD (the shell mesh is not complete in every slice; forward = narrower, so the volume never pokes out of the tapering nose / windshield)

const G = JSON.parse(fs.readFileSync(GLTF, 'utf8'));
let B = fs.readFileSync(BIN);
if (G.nodes.some(n => n.name === NODE)) { console.log('add_env_occluder: already applied'); process.exit(0); }
const par = {}; G.nodes.forEach((n, i) => (n.children || []).forEach(c => par[c] = i));
function trs(n) {
  if (n.matrix) return n.matrix.slice();
  const t = n.translation || [0, 0, 0], r = n.rotation || [0, 0, 0, 1], sc = n.scale || [1, 1, 1]; const [x, y, z, w] = r;
  return [(1 - 2 * (y * y + z * z)) * sc[0], 2 * (x * y + z * w) * sc[0], 2 * (x * z - y * w) * sc[0], 0,
    2 * (x * y - z * w) * sc[1], (1 - 2 * (x * x + z * z)) * sc[1], 2 * (y * z + x * w) * sc[1], 0,
    2 * (x * z + y * w) * sc[2], 2 * (y * z - x * w) * sc[2], (1 - 2 * (x * x + y * y)) * sc[2], 0, t[0], t[1], t[2], 1];
}
function mul(A, Bm) { const o = new Array(16); for (let c = 0; c < 4; c++) for (let r = 0; r < 4; r++) { let v = 0; for (let k = 0; k < 4; k++) v += A[k * 4 + r] * Bm[c * 4 + k]; o[c * 4 + r] = v; } return o; }
function worldM(ni) { let M = trs(G.nodes[ni]); for (let i = par[ni]; i !== undefined; i = par[i]) M = mul(trs(G.nodes[i]), M); return M; }
const xf = (M, p) => [M[0] * p[0] + M[4] * p[1] + M[8] * p[2] + M[12], M[1] * p[0] + M[5] * p[1] + M[9] * p[2] + M[13], M[2] * p[0] + M[6] * p[1] + M[10] * p[2] + M[14]];
function view(i) {
  const a = G.accessors[i], bv = G.bufferViews[a.bufferView];
  const n = { SCALAR: 1, VEC2: 2, VEC3: 3, VEC4: 4 }[a.type];
  const cs = a.componentType === 5126 || a.componentType === 5125 ? 4 : a.componentType === 5123 ? 2 : 1;
  return { a, off: (bv.byteOffset || 0) + (a.byteOffset || 0), st: bv.byteStride || n * cs, cs };
}

// ---- shell vertices (world)
const shellMat = G.materials.findIndex(m => m.name === SHELL_MAT);
if (shellMat < 0) { console.error('no material ' + SHELL_MAT); process.exit(2); }
const pts = [];
G.nodes.forEach((n, ni) => {
  if (n.mesh === undefined) return;
  const prims = G.meshes[n.mesh].primitives.filter(p => p.material === shellMat);
  if (!prims.length) return;
  const M = worldM(ni);
  for (const p of prims) { const pv = view(p.attributes.POSITION); for (let i = 0; i < pv.a.count; i++) pts.push(xf(M, [B.readFloatLE(pv.off + i * pv.st), B.readFloatLE(pv.off + i * pv.st + 4), B.readFloatLE(pv.off + i * pv.st + 8)])); }
});
let z0 = Infinity, z1 = -Infinity, cy = 0;
pts.forEach(p => { z0 = Math.min(z0, p[2]); z1 = Math.max(z1, p[2]); cy += p[1]; });
cy /= pts.length;
const AX = [0, cy];   // loft axis (x 0, mean shell height)
console.log('shell: ' + pts.length + ' verts, z ' + z0.toFixed(3) + '..' + z1.toFixed(3) + ', axis y ' + cy.toFixed(3));

function hull(P) {   // monotone chain, CCW
  P = P.slice().sort((a, b) => a[0] - b[0] || a[1] - b[1]);
  const c = (o, a, b) => (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0]);
  const lo = [], up = [];
  for (const p of P) { while (lo.length >= 2 && c(lo[lo.length - 2], lo[lo.length - 1], p) <= 0) lo.pop(); lo.push(p); }
  for (let i = P.length - 1; i >= 0; i--) { const p = P[i]; while (up.length >= 2 && c(up[up.length - 2], up[up.length - 1], p) <= 0) up.pop(); up.push(p); }
  return lo.slice(0, -1).concat(up.slice(0, -1));
}
function rayHull(H, ang) {   // distance from AX to the hull boundary along ang
  const d = [Math.cos(ang), Math.sin(ang)]; let best = 0;
  for (let i = 0; i < H.length; i++) {
    const a = H[i], b = H[(i + 1) % H.length], e = [b[0] - a[0], b[1] - a[1]], w = [a[0] - AX[0], a[1] - AX[1]];
    const den = d[0] * e[1] - d[1] * e[0]; if (Math.abs(den) < 1e-12) continue;
    const t = (w[0] * e[1] - w[1] * e[0]) / den, s = (w[0] * d[1] - w[1] * d[0]) / den;
    if (t > 0 && s >= -1e-9 && s <= 1 + 1e-9) best = Math.max(best, t);
  }
  return best;
}
// ---- rings
const zs = []; for (let z = z0 + 0.02; z < z1 - 0.02; z += SLICE) zs.push(z); zs.push(z1 - 0.02);
const rings = [];
for (const z of zs) {
  const P = pts.filter(p => Math.abs(p[2] - z) <= BAND).map(p => [p[0], p[1]]);
  if (P.length < 8) { rings.push(null); continue; }
  const H = hull(P), r = [];
  let ok = true;
  for (let k = 0; k < K; k++) { const a = 2 * Math.PI * k / K, d = rayHull(H, a); if (d <= INSET) ok = false; r.push(Math.max(d - INSET, 0.01)); }
  rings.push(ok ? { z, r } : null);
}
for (let i = 0; i < rings.length; i++) if (!rings[i]) {   // fill gaps from the nearest valid ring
  let j = 1; while (!rings[i - j] && !rings[i + j] && j < rings.length) j++;
  const src = rings[i - j] || rings[i + j]; if (!src) { console.error('no valid cross-section'); process.exit(3); }
  rings[i] = { z: zs[i], r: src.r.slice() };
}
{ const raw = rings.map(R => R.r.slice());
  for (let i = 0; i < rings.length; i++) for (let k = 0; k < K; k++) { let m = 0; for (let j = i; j <= Math.min(rings.length - 1, i + SMOOTH); j++) m = Math.max(m, raw[j][k]); rings[i].r[k] = m; } }
console.log('rings: ' + rings.length + ' x ' + K + ', radius ' + Math.min(...rings.flatMap(r => r.r)).toFixed(2) + '..' + Math.max(...rings.flatMap(r => r.r)).toFixed(2));

// ---- mesh (world), then local to the parent node
const pos = [], nrm = [], idx = [];
const ringStart = [];
for (const R of rings) {
  ringStart.push(pos.length / 3);
  for (let k = 0; k < K; k++) { const a = 2 * Math.PI * k / K; pos.push(AX[0] + Math.cos(a) * R.r[k], AX[1] + Math.sin(a) * R.r[k], R.z); nrm.push(Math.cos(a), Math.sin(a), 0); }
}
for (let i = 0; i + 1 < rings.length; i++) for (let k = 0; k < K; k++) {
  const a = ringStart[i] + k, b = ringStart[i] + (k + 1) % K, c = ringStart[i + 1] + k, d = ringStart[i + 1] + (k + 1) % K;
  idx.push(a, b, d, a, d, c);
}
for (const [ri, nz] of [[0, -1], [rings.length - 1, 1]]) {   // caps
  const R = rings[ri], c0 = pos.length / 3; pos.push(AX[0], AX[1], R.z); nrm.push(0, 0, nz);
  const s = pos.length / 3;
  for (let k = 0; k < K; k++) { const a = 2 * Math.PI * k / K; pos.push(AX[0] + Math.cos(a) * R.r[k], AX[1] + Math.sin(a) * R.r[k], R.z); nrm.push(0, 0, nz); }
  for (let k = 0; k < K; k++) idx.push(c0, s + k, s + (k + 1) % K);
}
// winding: make every face normal point away from the volume centre (outward)
const ctr = [AX[0], AX[1], (z0 + z1) / 2];
let flipped = 0;
for (let t = 0; t < idx.length; t += 3) {
  const P = i => [pos[i * 3], pos[i * 3 + 1], pos[i * 3 + 2]];
  const A = P(idx[t]), Bv = P(idx[t + 1]), C = P(idx[t + 2]);
  const e1 = [Bv[0] - A[0], Bv[1] - A[1], Bv[2] - A[2]], e2 = [C[0] - A[0], C[1] - A[1], C[2] - A[2]];
  const n = [e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]];
  const m = [(A[0] + Bv[0] + C[0]) / 3 - ctr[0], (A[1] + Bv[1] + C[1]) / 3 - ctr[1], (A[2] + Bv[2] + C[2]) / 3 - ctr[2]];
  if (n[0] * m[0] + n[1] * m[1] + n[2] * m[2] < 0) { const x = idx[t + 1]; idx[t + 1] = idx[t + 2]; idx[t + 2] = x; flipped++; }
}
const rootNi = G.nodes.findIndex(n => n.name === 'TU154M_2024_interior');
if (rootNi < 0) { console.error('no interior root node'); process.exit(2); }
const RM = worldM(rootNi);
if (Math.abs(RM[0] - 1) + Math.abs(RM[5] - 1) + Math.abs(RM[10] - 1) > 1e-6) { console.error('interior root is rotated/scaled'); process.exit(2); }
for (let i = 0; i < pos.length; i += 3) { pos[i] -= RM[12]; pos[i + 1] -= RM[13]; pos[i + 2] -= RM[14]; }
const nv = pos.length / 3;
console.log('occluder: ' + nv + ' verts, ' + idx.length / 3 + ' tris (' + flipped + ' rewound outward)');
if (DRY) { if (process.env.T154_OCC_DUMP) fs.writeFileSync(process.env.T154_OCC_DUMP, JSON.stringify(rings)); process.exit(0); }

// ---- append buffers
fs.mkdirSync(BACKUP, { recursive: true });
for (const f of [GLTF, BIN]) { const d = path.join(BACKUP, path.basename(f)); if (!fs.existsSync(d)) fs.copyFileSync(f, d); }
const pad = b => { const r = b.length % 4; return r ? Buffer.concat([b, Buffer.alloc(4 - r)]) : b; };
B = pad(B);
const add = (buf, target) => { const off = B.length; B = pad(Buffer.concat([B, buf])); G.bufferViews.push(Object.assign({ buffer: 0, byteOffset: off, byteLength: buf.length }, target ? { target } : {})); return G.bufferViews.length - 1; };
const f32 = a => { const b = Buffer.alloc(a.length * 4); a.forEach((v, i) => b.writeFloatLE(v, i * 4)); return b; };
const u32 = a => { const b = Buffer.alloc(a.length * 4); a.forEach((v, i) => b.writeUInt32LE(v, i * 4)); return b; };
const u16 = a => { const b = Buffer.alloc(a.length * 2); a.forEach((v, i) => b.writeUInt16LE(v, i * 2)); return b; };   // 03/12: MSFS compiler, uint16 like the converter
const mn = [0, 1, 2].map(j => Math.min(...pos.filter((_, i) => i % 3 === j))), mx = [0, 1, 2].map(j => Math.max(...pos.filter((_, i) => i % 3 === j)));
const accP = G.accessors.push({ bufferView: add(f32(pos), 34962), componentType: 5126, count: nv, type: 'VEC3', min: mn, max: mx }) - 1;
const accN = G.accessors.push({ bufferView: add(f32(nrm), 34962), componentType: 5126, count: nv, type: 'VEC3' }) - 1;
const accT = G.accessors.push({ bufferView: add(f32(new Array(nv * 2).fill(0)), 34962), componentType: 5126, count: nv, type: 'VEC2' }) - 1;
const accI = G.accessors.push({ bufferView: add(u16(idx), 34963), componentType: 5123, count: idx.length, type: 'SCALAR' }) - 1;
const matI = G.materials.push({ name: MAT, pbrMetallicRoughness: { baseColorFactor: [1, 1, 1, 1], metallicFactor: 0, roughnessFactor: 1 },
  extensions: { [EXT]: { enabled: true } } }) - 1;
G.extensionsUsed = G.extensionsUsed || []; if (!G.extensionsUsed.includes(EXT)) G.extensionsUsed.push(EXT);
const meshI = G.meshes.push({ name: NODE, primitives: [{ attributes: { POSITION: accP, NORMAL: accN, TEXCOORD_0: accT }, indices: accI, material: matI }] }) - 1;
const nodeI = G.nodes.push({ name: NODE, mesh: meshI, extensions: { ASOBO_unique_id: { id: 'x0_' + NODE } } }) - 1;
G.nodes[rootNi].children = (G.nodes[rootNi].children || []).concat([nodeI]);
G.buffers[0].byteLength = B.length;
fs.writeFileSync(BIN, B);
fs.writeFileSync(GLTF, JSON.stringify(G));
console.log('add_env_occluder: node ' + NODE + ' added (material ' + MAT + ', ' + EXT + ')');
