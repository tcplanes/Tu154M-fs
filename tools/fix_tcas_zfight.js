// fix_tcas_zfight.js - interior model post-pass: screens that z-fight with the geometry right behind them.
// 03/12 user: "TCAS display twitching / flashing", then "tcas and efb also twitch when viewed from great distance".
//  1. Captain / FO TCAS-VSI screens (xp154 tu154_cockpit.obj TRIS 2070, TU154_PANEL, gltf node tu154_cockpit_m103,
//     panel UV x 17..482 / 526..991, y-up 49..524) lie 0.07..0.28 mm in front of the panel back plate
//     (cockpit_front_panel_RUS m007). X-Plane resolves it by draw order; MSFS z-fights. The screens move TCAS_MM forward,
//     and the TCAS glass in front of each screen (cockpit_glass, 1.2..1.6 mm in front) moves the same amount so it
//     stays in front.
//  2. Laptop EFB screen (TU154_EFB nodes tu154_cockpit_m1015 / m1016, landscape / portrait) lies 0.32 mm in front of the
//     laptop lid (ipad_m004). The screen and its click boxes (_clk, 1.0 mm in front) move EFB_MM forward.
// Depth precision drops with distance, so the gaps are 1.5 mm and more (0.8 mm was still twitching from far away).
// Only POSITION bytes in the .bin change. Idempotent: each mesh stores the shift it already got (mesh.extras), a rerun
// with bigger targets adds only the difference.
//   node tools\fix_tcas_zfight.js [model dir] [--dry]
// Run after the converter, any order with the other fix_* passes (before fix_anim_extrap, like the rest).
'use strict';
const fs = require('fs'), path = require('path');
const ROOT = path.join(__dirname, '..');
const args = process.argv.slice(2);
const DIR = args.find(a => !a.startsWith('--')) || path.join(ROOT, 'project/PackageSources/SimObjects/Airplanes/TU154M_2024/common/model');
const DRY = args.includes('--dry');
const GLTF = path.join(DIR, 'x0_TU154M_2024_interior.gltf'), BIN = path.join(DIR, 'x0_TU154M_2024_interior.bin');
const BACKUP = path.join(process.env.USERPROFILE || '%USERPROFILE%', 'Documents', 'Tu154M_MSFS_backup_0410_comp', 'tcas_zfight_0312');
const W = 4096, H = 3096, TCAS_MM = 1.6, EFB_MM = 1.5;
const SIDES = [{ u0: 15, u1: 485, c: [0.388, 0.474, 20.188] }, { u0: 524, u1: 995, c: [-0.616, 0.420, 20.181] }];
const EFB_NODES = ['tu154_cockpit_m1015', 'tu154_cockpit_m1016', 'tu154_cockpit_m1015_clk', 'tu154_cockpit_m1016_clk'];

const G = JSON.parse(fs.readFileSync(GLTF, 'utf8'));
const B = fs.readFileSync(BIN);
const par = {}; G.nodes.forEach((n, i) => (n.children || []).forEach(c => par[c] = i));
const meshUsers = {}; G.nodes.forEach(n => { if (n.mesh !== undefined) meshUsers[n.mesh] = (meshUsers[n.mesh] || 0) + 1; });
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
function toLocalDir(M, d) {   // inverse of the 3x3 part applied to a world vector
  const a = M[0], b = M[4], c = M[8], e = M[1], f = M[5], g = M[9], h = M[2], i = M[6], k = M[10];
  const det = a * (f * k - g * i) - b * (e * k - g * h) + c * (e * i - f * h);
  const inv = [(f * k - g * i) / det, (c * i - b * k) / det, (b * g - c * f) / det, (g * h - e * k) / det, (a * k - c * h) / det, (c * e - a * g) / det, (e * i - f * h) / det, (b * h - a * i) / det, (a * f - b * e) / det];
  return [inv[0] * d[0] + inv[1] * d[1] + inv[2] * d[2], inv[3] * d[0] + inv[4] * d[1] + inv[5] * d[2], inv[6] * d[0] + inv[7] * d[1] + inv[8] * d[2]];
}
function view(i) {
  const a = G.accessors[i], bv = G.bufferViews[a.bufferView];
  const n = { SCALAR: 1, VEC2: 2, VEC3: 3, VEC4: 4 }[a.type];
  const cs = a.componentType === 5126 || a.componentType === 5125 ? 4 : a.componentType === 5123 ? 2 : 1;
  return { a, off: (bv.byteOffset || 0) + (a.byteOffset || 0), st: bv.byteStride || n * cs, cs };
}
const rdF = (v, k, j) => B.readFloatLE(v.off + k * v.st + j * 4);
const rdI = (v, k) => v.cs === 4 ? B.readUInt32LE(v.off + k * v.st) : v.cs === 2 ? B.readUInt16LE(v.off + k * v.st) : B.readUInt8(v.off + k * v.st);
const sub = (a, b) => [a[0] - b[0], a[1] - b[1], a[2] - b[2]];
const cr = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
const dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
const len = a => Math.hypot(a[0], a[1], a[2]);

// triangle list of a node: {prim views, I, P(world)}
function nodeTris(ni) {
  const n = G.nodes[ni]; if (n.mesh === undefined) return [];
  const M = worldM(ni), out = [];
  G.meshes[n.mesh].primitives.forEach((p, pi) => {
    if (p.indices === undefined) return;
    const pv = view(p.attributes.POSITION), ix = view(p.indices);
    const uv = p.attributes.TEXCOORD_0 !== undefined ? view(p.attributes.TEXCOORD_0) : null;
    for (let t = 0; t + 2 < ix.a.count; t += 3) {
      const I = [rdI(ix, t), rdI(ix, t + 1), rdI(ix, t + 2)];
      out.push({ ni, pi, pv, ix, uv, I, P: I.map(i => xf(M, [rdF(pv, i, 0), rdF(pv, i, 1), rdF(pv, i, 2)])),
        UV: uv ? I.map(i => [rdF(uv, i, 0) * W, H - rdF(uv, i, 1) * H]) : null, mat: G.materials[p.material] && G.materials[p.material].name });
    }
  });
  return out;
}
function normalOf(tris) {
  let n = [0, 0, 0];
  for (const t of tris) { const c = cr(sub(t.P[1], t.P[0]), sub(t.P[2], t.P[0])); n = [n[0] + c[0], n[1] + c[1], n[2] + c[2]]; }
  n = n.map(x => x / len(n));
  return n[2] > 0 ? n.map(x => -x) : n;   // towards the pilot (MSFS +z is forward)
}
// moves the vertices of the selected triangles (one node) by mm along n; refuses shared vertices
const jobs = [];
function plan(ni, sel, n, key, target, label) {
  const mesh = G.meshes[G.nodes[ni].mesh];
  if (meshUsers[G.nodes[ni].mesh] > 1) throw new Error(label + ': mesh used by several nodes');
  const done = (mesh.extras && mesh.extras[key]) || 0, delta = target - done;
  const verts = new Map();   // pi -> Set
  for (const t of sel) { if (!verts.has(t.pi)) verts.set(t.pi, new Set()); t.I.forEach(i => verts.get(t.pi).add(i)); }
  const selKey = new Set(sel.map(t => t.pi + ':' + t.I.join(',')));
  for (const t of nodeTris(ni)) {
    if (selKey.has(t.pi + ':' + t.I.join(','))) continue;
    const vs = verts.get(t.pi); if (vs && t.I.some(i => vs.has(i))) throw new Error(label + ': vertex shared with other geometry');
  }
  let nv = 0; for (const s of verts.values()) nv += s.size;
  console.log(label + ': ' + sel.length + ' tris, ' + nv + ' verts, ' + done + ' -> ' + target + ' mm, normal ' + n.map(x => x.toFixed(3)).join(','));
  if (Math.abs(delta) > 1e-9) jobs.push({ ni, verts, n, key, target, delta, mesh, sel });
}

const nodeIdx = name => { const i = G.nodes.findIndex(n => n.name === name); if (i < 0) throw new Error('no node ' + name); return i; };
// ---- 1. TCAS screens + glass
const m103 = nodeIdx('tu154_cockpit_m103');
const m103tris = nodeTris(m103);
const m103done = (G.meshes[G.nodes[m103].mesh].extras || {}).t154_tcas_zfight_mm_15 ?? (G.meshes[G.nodes[m103].mesh].extras || {}).t154_tcas_zfight_mm ?? ((G.meshes[G.nodes[m103].mesh].extras || {}).t154_tcas_zfight ? 0.8 : 0);
if (G.meshes[G.nodes[m103].mesh].extras && G.meshes[G.nodes[m103].mesh].extras.t154_tcas_zfight && G.meshes[G.nodes[m103].mesh].extras.t154_tcas_zfight_mm === undefined)
  G.meshes[G.nodes[m103].mesh].extras.t154_tcas_zfight_mm = 0.8;   // first version (flag only) moved 0.8 mm
const scrSel = [];
for (const S of SIDES) {
  const sel = m103tris.filter(t => t.UV.every(q => q[0] >= S.u0 && q[0] <= S.u1 && q[1] >= 45 && q[1] <= 530) && t.P.every(p => len(sub(p, S.c)) < 0.06));
  if (sel.length !== 14) throw new Error('TCAS side ' + S.u0 + ': ' + sel.length + ' screen triangles (expected 14)');
  const n = normalOf(sel);
  // glass: within 2.5 mm of the ORIGINAL screen plane, over the screen
  const p0 = sel[0].P[0].map((x, j) => x - n[j] * m103done / 1000);
  let e1 = sub(sel[0].P[1], sel[0].P[0]); e1 = e1.map(x => x / len(e1)); const e2 = cr(n, e1);
  const pr = p => { const d = sub(p, p0); return [dot(d, e1), dot(d, e2)]; };
  let b = [1e9, 1e9, -1e9, -1e9];
  sel.forEach(t => t.P.forEach(p => { const q = pr(p); b = [Math.min(b[0], q[0]), Math.min(b[1], q[1]), Math.max(b[2], q[0]), Math.max(b[3], q[1])]; }));
  const glass = new Map();
  G.nodes.forEach((nd, ni) => {
    if (nd.mesh === undefined || !/glass/i.test(nd.name)) return;
    const tl = nodeTris(ni);
    for (const t of tl) {
      if (!/glass/i.test(t.mat || '')) continue;
      if (!t.P.every(p => len(sub(p, S.c)) < 0.07)) continue;
      const d = t.P.map(p => dot(sub(p, p0), n) * 1000), q = t.P.map(pr);
      const glassDone = (G.meshes[nd.mesh].extras || {}).t154_tcas_glass_mm || 0;
      if (!d.every(x => x - glassDone > 0.5 && x - glassDone < 2.5)) continue;
      if (!q.every(a => a[0] > b[0] - 0.004 && a[0] < b[2] + 0.004 && a[1] > b[1] - 0.004 && a[1] < b[3] + 0.004)) continue;
      if (!glass.has(ni)) glass.set(ni, []); glass.get(ni).push(t);
    }
  });
  if (!glass.size) throw new Error('TCAS side ' + S.u0 + ': no glass found');
  scrSel.push(...sel);
  plan(m103, sel, n, 't154_tcas_zfight_mm_' + S.u0, TCAS_MM, 'TCAS screen ' + S.u0);
  for (const [ni, tris] of glass) plan(ni, tris, n, 't154_tcas_glass_mm', TCAS_MM, 'TCAS glass ' + S.u0 + ' (' + G.nodes[ni].name + ')');
}
// per-side keys on m103: seed them from the old single value
{ const ex = G.meshes[G.nodes[m103].mesh].extras || {};
  for (const S of SIDES) if (ex['t154_tcas_zfight_mm_' + S.u0] === undefined && m103done) {
    const j = jobs.find(j => j.key === 't154_tcas_zfight_mm_' + S.u0); if (j) j.delta = TCAS_MM - m103done;
    if (!j && TCAS_MM !== m103done) throw new Error('seed');
  } }
// ---- 2. EFB screen + click boxes
const efbScreen = nodeTris(nodeIdx('tu154_cockpit_m1015'));
const nE = normalOf(efbScreen);
for (const name of EFB_NODES) { const ni = nodeIdx(name); plan(ni, nodeTris(ni), nE, 't154_efb_zfight_mm', EFB_MM, 'EFB ' + name); }

if (!jobs.length) { console.log('fix_tcas_zfight: already applied'); process.exit(0); }
if (DRY) { jobs.forEach(j => console.log('  would move ' + G.nodes[j.ni].name + ' ' + j.delta.toFixed(2) + ' mm')); process.exit(0); }
fs.mkdirSync(BACKUP, { recursive: true });
const bk = path.join(BACKUP, path.basename(BIN) + '.pre_v2');
if (!fs.existsSync(bk)) { fs.copyFileSync(BIN, bk); fs.copyFileSync(GLTF, path.join(BACKUP, path.basename(GLTF) + '.pre_v2')); }
const movedV = new Set();   // landscape / portrait EFB nodes share one POSITION accessor: move each vertex once
for (const j of jobs) {
  const dl = toLocalDir(worldM(j.ni), j.n);
  for (const [pi, vs] of j.verts) {
    const p = G.meshes[G.nodes[j.ni].mesh].primitives[pi], pv = view(p.attributes.POSITION), a = pv.a;
    for (const i of vs) { const vk = p.attributes.POSITION + ":" + i; if (movedV.has(vk)) continue; movedV.add(vk); for (let k = 0; k < 3; k++) {
      const v = rdF(pv, i, k) + dl[k] * j.delta / 1000;
      B.writeFloatLE(v, pv.off + i * pv.st + k * 4);
      if (a.min && v < a.min[k]) a.min[k] = v;
      if (a.max && v > a.max[k]) a.max[k] = v;
    } }
  }
  j.mesh.extras = Object.assign(j.mesh.extras || {}, { [j.key]: j.target });
  console.log('moved ' + G.nodes[j.ni].name + ' ' + j.delta.toFixed(2) + ' mm');
}
fs.writeFileSync(BIN, B);
fs.writeFileSync(GLTF, JSON.stringify(G));
console.log('fix_tcas_zfight: done');
