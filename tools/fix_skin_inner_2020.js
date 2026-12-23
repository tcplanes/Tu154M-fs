'use strict';
const fs = require('fs'), path = require('path');
const dir = process.argv[2], DRY = process.argv.includes('--dry');
if (!dir) { console.error('usage: fix_skin_inner_2020.js <model dir> [--dry]'); process.exit(2); }
const NODES = ['fuselage_m001', 'fuselage_m002', 'fuselage_m003', 'fuselage_m004'];
const BOX = { x: 2.1, y0: -2.1, y1: 2.3, z0: -14.5, z1: 22.7 };
const INNER = 't154_skin_inner', DS = 'fuselage_ds_lit_n', SS = 'fuselage_lit_n';
const STRIDE = 36;
const sub = (a, b) => [a[0] - b[0], a[1] - b[1], a[2] - b[2]], dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];

function world(g) {
  const par = {}; g.nodes.forEach((n, i) => (n.children || []).forEach(c => { par[c] = i; }));
  return i => { const t = [0, 0, 0]; for (let k = i; k != null; k = par[k]) { const n = g.nodes[k];
    if (n.matrix || n.scale || (n.rotation && Math.abs(n.rotation[3]) < 0.99999)) throw new Error(`${n.name}: rotated / scaled node`);
    (n.translation || []).forEach((v, j) => { t[j] += v; }); } return t; };
}
function insert(M, vi, buf) {
  const g = M.g, v = g.bufferViews[vi], at = (v.byteOffset || 0) + v.byteLength, rel = v.byteLength;
  const lead = (4 - at % 4) % 4 && !v.byteStride ? (at % 2) : 0;
  const later = g.bufferViews.filter((w, i) => i !== vi && (w.byteOffset || 0) >= at);
  const pad = (4 - (lead + buf.length) % 4) % 4;
  M.bin = Buffer.concat([M.bin.subarray(0, at), Buffer.alloc(lead), buf, Buffer.alloc(pad), M.bin.subarray(at)]);
  for (const w of later) w.byteOffset += lead + buf.length + pad;
  v.byteLength += lead + buf.length;
  g.buffers[0].byteLength = M.bin.length;
  return rel + lead;
}
function addKid(g, ni, name, primitives) {
  g.meshes.push({ name, primitives }); g.nodes.push({ name, mesh: g.meshes.length - 1 });
  (g.nodes[ni].children = g.nodes[ni].children || []).push(g.nodes.length - 1);
}
function repair(g) {
  let n = 0; for (let i = 0, e = g.nodes.length; i < e; i++) { const m = g.meshes[g.nodes[i].mesh]; if (!m) continue;
    const L = m.primitives.filter(p => p.material != null && g.materials[p.material].name === INNER); if (!L.length || L.length === m.primitives.length) continue;
    m.primitives = m.primitives.filter(p => !L.includes(p)); addKid(g, i, g.nodes[i].name.replace(/(\.\d+)?$/, '_inner$1'), L); n++; }
  return n;
}
function run(f) {
  const M = { g: JSON.parse(fs.readFileSync(path.join(dir, f), 'utf8')), bin: fs.readFileSync(path.join(dir, f.replace(/\.gltf$/i, '.bin'))) };
  const g = M.g; let mi = n => g.materials.findIndex(m => m.name === n);
  if (mi(INNER) >= 0) { const n = repair(g); console.log(f, n ? `lining moved to its own mesh: ${n}` : 'done already'); if (n && !DRY) fs.writeFileSync(path.join(dir, f), JSON.stringify(g)); return n; }
  const ds = mi(DS), ss = mi(SS); if (ds < 0 || ss < 0) throw new Error(`${f}: fuselage materials not found`);
  const core = m => { const c = JSON.parse(JSON.stringify(m)); delete c.name; delete c.doubleSided; if (c.extensions) { delete c.extensions.ASOBO_material_flip_back_face; if (!Object.keys(c.extensions).length) delete c.extensions; } if (!c.alphaMode) c.alphaMode = 'OPAQUE'; return JSON.stringify(c, Object.keys(c).sort()) + JSON.stringify([c.pbrMetallicRoughness, c.normalTexture, c.occlusionTexture, c.emissiveTexture, c.emissiveFactor, c.extensions]); };
  if (core(g.materials[ds]) !== core(g.materials[ss])) throw new Error(`${f}: ${SS} differs from ${DS}`);
  const W = world(g), parts = [];
  for (const nn of NODES) {
    const ni = g.nodes.findIndex(n => n.name === nn); if (ni < 0) throw new Error(`${f}: ${nn} missing`);
    const mesh = g.meshes[g.nodes[ni].mesh], pr = mesh.primitives[0];
    if (mesh.primitives.length !== 1 || pr.material !== ds) throw new Error(`${f}: ${nn} is not one ${DS} primitive`);
    const A = pr.attributes, P = g.accessors[A.POSITION], I = g.accessors[pr.indices], pv = g.bufferViews[P.bufferView], iv = g.bufferViews[I.bufferView];
    if (pv.byteStride !== STRIDE || I.componentType !== 5123 || g.accessors[A.NORMAL].componentType !== 5120) throw new Error(`${f}: ${nn} vertex layout`);
    const vo = (pv.byteOffset || 0) + (P.byteOffset || 0), io = (iv.byteOffset || 0) + (I.byteOffset || 0), no = g.accessors[A.NORMAL].byteOffset - (P.byteOffset || 0);
    const ap = pr.extras.ASOBO_primitive; if (ap.StartIndex || ap.PrimitiveCount * 3 !== I.count) throw new Error(`${f}: ${nn} index range`);
    if (g.meshes.some(m => m !== mesh && m.primitives.some(q => q.indices === pr.indices))) throw new Error(`${f}: ${nn} shares its indices`);
    const t = W(ni), T = [];
    for (let k = 0; k < I.count; k += 3) {
      const id = [0, 1, 2].map(j => M.bin.readUInt16LE(io + 2 * (k + j)));
      const p = id.map(v => [0, 1, 2].map(j => M.bin.readFloatLE(vo + v * STRIDE + 4 * j) + t[j]));
      const n = [0, 0, 0]; for (const v of id) for (let j = 0; j < 3; j++) n[j] += M.bin.readInt8(vo + v * STRIDE + no + j);
      const l = Math.hypot(...n) || 1; T.push({ id, p, n: n.map(x => x / l), c: [0, 1, 2].map(j => (p[0][j] + p[1][j] + p[2][j]) / 3) });
    }
    parts.push({ nn, mesh, pr, A, vo, io, vi: P.bufferView, ii: I.bufferView, T });
  }
  const all = [].concat(...parts.map(p => p.T)).map(t => ({ a: t.p[0], e1: sub(t.p[1], t.p[0]), e2: sub(t.p[2], t.p[0]), n: t.n, z0: Math.min(t.p[0][2], t.p[1][2], t.p[2][2]), z1: Math.max(t.p[0][2], t.p[1][2], t.p[2][2]) }));
  const BIN = 0.5, bins = new Map(), seen = new Int32Array(all.length); let stamp = 0;
  all.forEach((q, i) => { q.i = i; for (let b = Math.floor(q.z0 / BIN); b <= Math.floor(q.z1 / BIN); b++) { if (!bins.has(b)) bins.set(b, []); bins.get(b).push(q); } });
  const near = (z0, z1) => { const r = []; stamp++; for (let b = Math.floor(z0 / BIN); b <= Math.floor(z1 / BIN); b++) for (const q of bins.get(b) || []) if (seen[q.i] !== stamp) { seen[q.i] = stamp; r.push(q); } return r; };
  const hit = (o, d, list, max, any) => {
    let best = max, bq = null;
    for (const q of list) {
      const h0 = d[1] * q.e2[2] - d[2] * q.e2[1], h1 = d[2] * q.e2[0] - d[0] * q.e2[2], h2 = d[0] * q.e2[1] - d[1] * q.e2[0];
      const a = q.e1[0] * h0 + q.e1[1] * h1 + q.e1[2] * h2; if (a > -1e-12 && a < 1e-12) continue;
      const s0 = o[0] - q.a[0], s1 = o[1] - q.a[1], s2 = o[2] - q.a[2], u = (s0 * h0 + s1 * h1 + s2 * h2) / a; if (u < 0 || u > 1) continue;
      const q0 = s1 * q.e1[2] - s2 * q.e1[1], q1 = s2 * q.e1[0] - s0 * q.e1[2], q2 = s0 * q.e1[1] - s1 * q.e1[0];
      const v = (d[0] * q0 + d[1] * q1 + d[2] * q2) / a; if (v < 0 || u + v > 1) continue;
      const r = (q.e2[0] * q0 + q.e2[1] * q1 + q.e2[2] * q2) / a; if (r > 0 && r < best) { best = r; bq = q; if (any) break; }
    }
    return bq && { r: best, q: bq };
  };
  const seeds = []; for (let z = -14; z <= 20.4; z += 0.8) for (const x of z > 19.2 ? [0] : [-0.9, 0, 0.9]) for (const y of [-0.2, 0.6]) seeds.push([x, y, z]);
  const enclosed = t => {
    const c = t.c; if (Math.abs(c[0]) > BOX.x || c[1] < BOX.y0 || c[1] > BOX.y1 || c[2] < BOX.z0 || c[2] > BOX.z1) return false;
    const d = t.n.map(x => -x), o = c.map((x, j) => x + d[j] * 0.004), h = hit(o, d, near(o[2] - (d[2] < 0 ? 5 : 0) * -d[2] - 0.01, o[2] + (d[2] > 0 ? 5 : 0) * d[2] + 0.01), 5);
    if (h && dot(h.q.n, d) > 0) return true;
    const pts = [c, ...t.p.map(p => p.map((x, j) => 0.8 * x + 0.2 * c[j]))];
    for (const s of seeds) { if (Math.abs(s[2] - c[2]) > 3) continue;
      for (const p of pts) { const e = sub(p, s); if (dot(e, t.n) <= 0) continue; if (!hit(s, e, near(Math.min(s[2], p[2]), Math.max(s[2], p[2])), 0.999, true)) return true; } }
    return false;
  };
  let nt = 0, nv = 0, tot = 0; const lin = { name: INNER, pbrMetallicRoughness: { baseColorFactor: [0.1, 0.105, 0.11, 1], metallicFactor: 0, roughnessFactor: 0.95 } };
  g.materials.push(lin); const inner = g.materials.length - 1;
  const jobs = [];
  for (const p of parts) {
    const H = [], R = []; for (const t of p.T) (enclosed(t) ? H : R).push(t);
    tot += p.T.length; nt += H.length; if (!H.length) throw new Error(`${f}: ${p.nn}: no skin triangle selected`);
    [...R, ...H].forEach((t, k) => t.id.forEach((v, j) => M.bin.writeUInt16LE(v, p.io + 2 * (3 * k + j))));
    const map = new Map(), vs = [];
    for (const t of H) for (const v of t.id) if (!map.has(v)) { map.set(v, vs.length); vs.push(v); }
    const vb = Buffer.alloc(vs.length * STRIDE), no = g.accessors[p.A.NORMAL].byteOffset - (g.accessors[p.A.POSITION].byteOffset || 0);
    vs.forEach((v, k) => { M.bin.copy(vb, k * STRIDE, p.vo + v * STRIDE, p.vo + (v + 1) * STRIDE);
      for (let j = 0; j < 3; j++) vb.writeInt8(Math.max(-127, -vb.readInt8(k * STRIDE + no + j)), k * STRIDE + no + j); });
    const ib = Buffer.alloc(H.length * 6); H.forEach((t, k) => [t.id[0], t.id[2], t.id[1]].forEach((v, j) => ib.writeUInt16LE(map.get(v), 6 * k + 2 * j)));
    nv += vs.length; jobs.push({ p, nR: R.length, nH: H.length, vb, ib, n: vs.length });
  }
  for (const { p, nR, nH, vb, ib, n } of jobs) {
    const vr = insert(M, p.vi, vb), ir = insert(M, p.ii, ib), po = g.accessors[p.A.POSITION].byteOffset || 0, at = {};
    for (const [k, ai] of Object.entries(p.A)) {
      const a = JSON.parse(JSON.stringify(g.accessors[ai])); a.byteOffset = vr + (a.byteOffset || 0) - po; a.count = n; if (a.name) a.name = a.name.replace(/_vertices/, '_inner_vertices');
      if (k === 'POSITION') { a.min = [1e9, 1e9, 1e9]; a.max = [-1e9, -1e9, -1e9]; for (let v = 0; v < n; v++) for (let j = 0; j < 3; j++) { const x = vb.readFloatLE(v * STRIDE + 4 * j); a.min[j] = Math.min(a.min[j], x); a.max[j] = Math.max(a.max[j], x); } }
      g.accessors.push(a); at[k] = g.accessors.length - 1;
    }
    const ia = JSON.parse(JSON.stringify(g.accessors[p.pr.indices])); ia.byteOffset = ir; ia.count = nH * 3; delete ia.min; delete ia.max; if (ia.name) ia.name = ia.name.replace(/_indices/, '_inner_indices');
    g.accessors.push(ia);
    const skin = JSON.parse(JSON.stringify(p.pr)), lining = JSON.parse(JSON.stringify(p.pr));
    skin.material = ss; skin.extras.ASOBO_primitive.PrimitiveCount = nH; if (nR) skin.extras.ASOBO_primitive.StartIndex = nR * 3;
    p.pr.extras.ASOBO_primitive.PrimitiveCount = nR;
    lining.attributes = at; lining.indices = g.accessors.length - 1; lining.material = inner; lining.extras.ASOBO_primitive.PrimitiveCount = nH;
    if (lining.extras.ASOBO_primitive.VertexCount) lining.extras.ASOBO_primitive.VertexCount = n;
    p.mesh.primitives = [...(nR ? [p.pr] : []), skin];
    addKid(g, g.nodes.findIndex(q => q.name === p.nn), p.nn + '_inner', [lining]);
  }
  const SZ = { 5120: 1, 5121: 1, 5122: 2, 5123: 2, 5125: 4, 5126: 4 }, NC = { SCALAR: 1, VEC2: 2, VEC3: 3, VEC4: 4, MAT4: 16 };
  for (const a of g.accessors) { if (a.bufferView == null) continue; const v = g.bufferViews[a.bufferView], e = SZ[a.componentType] * NC[a.type]; if ((a.byteOffset || 0) + (a.count - 1) * (v.byteStride || e) + e > v.byteLength) throw new Error(`${f}: accessor ${a.name} outside its view`);
    if (((v.byteOffset || 0) + (a.byteOffset || 0)) % SZ[a.componentType]) throw new Error(`${f}: accessor ${a.name} misaligned`); }
  const vs = g.bufferViews.slice().sort((a, b) => (a.byteOffset || 0) - (b.byteOffset || 0)); vs.forEach((v, i) => { const e = (v.byteOffset || 0) + v.byteLength; if (e > (i + 1 < vs.length ? vs[i + 1].byteOffset : M.bin.length)) throw new Error(`${f}: bufferView overlap`); });
  console.log(`${f}: ${nt} of ${tot} skin triangles lined, +${nv} vertices, bin ${M.bin.length}${DRY ? ' (dry run, not written)' : ''}`);
  if (!DRY) { fs.writeFileSync(path.join(dir, f.replace(/\.gltf$/i, '.bin')), M.bin); fs.writeFileSync(path.join(dir, f), JSON.stringify(g)); }
  return 1;
}
const files = fs.readdirSync(dir).filter(f => /^x\d_.*_ext\.gltf$/i.test(f)).sort();
if (!files.length) { console.error('no x*_ext.gltf in ' + dir); process.exit(2); }
for (const f of files) run(f);
