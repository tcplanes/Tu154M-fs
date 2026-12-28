'use strict';
const fs = require('fs'), path = require('path');
const dir = process.argv[2], CHECK = process.argv.includes('--check');
if (!dir) { console.error('usage: split_skin_decals.js <model dir> [--check]'); process.exit(2); }
const NODE = 'fuselage_m001', DECAL = 'fuselage_blend_ds_lit_n', KID = NODE + '_decals', MAXTRI = 16;
const inBlock = ([u, v]) => u > 0.30 && v > 0.54;
const SZ = { 5120: 1, 5121: 1, 5122: 2, 5123: 2, 5125: 4, 5126: 4 }, NC = { SCALAR: 1, VEC2: 2, VEC3: 3, VEC4: 4, MAT4: 16 };
const h2f = h => { const s = h & 0x8000 ? -1 : 1, e = (h >> 10) & 31, m = h & 1023; return e ? s * 2 ** (e - 15) * (1 + m / 1024) : s * 2 ** -14 * m / 1024; };
const sub = (a, b) => [a[0] - b[0], a[1] - b[1], a[2] - b[2]], dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
function insert(M, vi, buf) {
  const g = M.g, v = g.bufferViews[vi], at = (v.byteOffset || 0) + v.byteLength, rel = v.byteLength, lead = v.byteStride ? 0 : at % 2;
  const later = g.bufferViews.filter((w, i) => i !== vi && (w.byteOffset || 0) >= at), pad = (4 - (lead + buf.length) % 4) % 4;
  M.bin = Buffer.concat([M.bin.subarray(0, at), Buffer.alloc(lead), buf, Buffer.alloc(pad), M.bin.subarray(at)]);
  for (const w of later) w.byteOffset += lead + buf.length + pad;
  v.byteLength += lead + buf.length; g.buffers[0].byteLength = M.bin.length; return rel + lead;
}
function run(f) {
  const file = path.join(dir, f), M = { g: JSON.parse(fs.readFileSync(file, 'utf8')) }, g = M.g, binFile = path.join(dir, g.buffers[0].uri);
  M.bin = fs.readFileSync(binFile);
  const ni = g.nodes.findIndex(n => n.name === NODE), dm = g.materials.findIndex(m => m.name === DECAL); if (ni < 0 || dm < 0) throw new Error(`${f}: ${NODE} / ${DECAL} missing`);
  if (!((g.materials[dm].extensions || {}).ASOBO_material_blend_gbuffer)) throw new Error(`${f}: ${DECAL} is not a decal, run fix_ext_decals.js first`);
  const mesh = g.meshes[g.nodes[ni].mesh], prims = mesh.primitives, A = prims[0].attributes, ai = prims[0].indices;
  if (prims.some(p => p.indices !== ai || JSON.stringify(p.attributes) !== JSON.stringify(A))) throw new Error(`${f}: ${NODE} primitives do not share accessors`);
  if (g.meshes.some(m => m !== mesh && m.primitives.some(p => p.indices === ai)) || g.nodes.filter(n => n.mesh === g.nodes[ni].mesh).length !== 1) throw new Error(`${f}: ${NODE} data is shared`);
  const P = g.accessors[A.POSITION], T0 = g.accessors[A.TEXCOORD_0], NA = g.accessors[A.NORMAL], I = g.accessors[ai], pv = g.bufferViews[P.bufferView], iv = g.bufferViews[I.bufferView], S = pv.byteStride;
  if (!S || I.componentType !== 5123 || T0.componentType !== 5122 || NA.componentType !== 5120 || Object.values(A).some(i => g.accessors[i].bufferView !== P.bufferView)) throw new Error(`${f}: vertex layout`);
  const vo = (pv.byteOffset || 0) + (P.byteOffset || 0), io = (iv.byteOffset || 0) + (I.byteOffset || 0), rel = a => a.byteOffset - (P.byteOffset || 0);
  const pos = v => [0, 1, 2].map(j => M.bin.readFloatLE(vo + v * S + 4 * j)), uv = v => [0, 1].map(j => h2f(M.bin.readUInt16LE(vo + v * S + rel(T0) + 2 * j)));
  const nrm = v => [0, 1, 2].map(j => M.bin.readInt8(vo + v * S + rel(NA) + j));
  let end = 0; const T = [];
  prims.forEach((p, pi) => { const x = p.extras.ASOBO_primitive, s = x.StartIndex || 0; if (x.BaseVertexIndex || s !== end) throw new Error(`${f}: index ranges`); end = s + x.PrimitiveCount * 3;
    for (let k = s; k < end; k += 3) { const id = [0, 1, 2].map(j => M.bin.readUInt16LE(io + 2 * (k + j))); T.push({ pi, id, p: id.map(pos), b: id.map(uv).filter(inBlock).length }); } });
  if (end !== I.count) throw new Error(`${f}: index count`);
  const par = [], keyOf = new Map(), find = x => { while (par[x] !== x) x = par[x] = par[par[x]]; return x; };
  for (const t of T) { t.k = t.id.map((v, j) => { const k = [...t.p[j].map(c => Math.round(c * 5000)), ...uv(v).map(c => Math.round(c * 4000))].join(); if (!keyOf.has(k)) { keyOf.set(k, par.length); par.push(par.length); } return keyOf.get(k); }); for (const k of t.k) par[find(k)] = find(t.k[0]); }
  const pieces = new Map(); for (const t of T) { const c = find(t.k[0]); if (!pieces.has(c)) pieces.set(c, []); pieces.get(c).push(t); }
  let np = 0; for (const L of pieces.values()) { const n = L.filter(t => t.b === 3).length; if (!n) continue;
    if (n !== L.length || n > MAXTRI) throw new Error(`${f}: ${n} of ${L.length} connected skin triangles use the placard block, not a patch`); np++; for (const t of L) t.d = 1; }
  const D = T.filter(t => t.d), R = T.filter(t => !t.d); if (!D.length) { console.log(f, g.nodes.some(n => n.name === KID) ? 'done already' : 'no placards in the skin'); return 0; }
  if (CHECK) { console.log(`${f}: ${D.length} placard triangles still in the opaque skin`); return 1; }
  const max = /^x0/.test(f) ? 0.03 : 0.6; let deep = 0;
  for (const t of D) { const n = [0, 0, 0]; for (const v of t.id) nrm(v).forEach((c, j) => { n[j] += c; }); const l = Math.hypot(...n), d = n.map(c => -c / l), o = [0, 1, 2].map(j => (t.p[0][j] + t.p[1][j] + t.p[2][j]) / 3 - d[j] * 0.03); let best = 9;
    for (const q of R) { const e1 = sub(q.p[1], q.p[0]), e2 = sub(q.p[2], q.p[0]), h = cross(d, e2), a = dot(e1, h); if (Math.abs(a) < 1e-12) continue; const s = sub(o, q.p[0]), u = dot(s, h) / a; if (u < 0 || u > 1) continue; const c = cross(s, e1), w = dot(d, c) / a; if (w < 0 || u + w > 1) continue; const r = dot(e2, c) / a; if (r > 0 && r < best) best = r; }
    if (best - 0.03 > max) throw new Error(`${f}: no skin behind a patch triangle at ${o.map(c => c.toFixed(2))}`); deep = Math.max(deep, best - 0.03); }
  let k = 0; prims.forEach((p, pi) => { const L = R.filter(t => t.pi === pi), x = p.extras.ASOBO_primitive; if (!L.length) throw new Error(`${f}: empty skin primitive`); if (k) x.StartIndex = k; x.PrimitiveCount = L.length; for (const t of L) for (const v of t.id) M.bin.writeUInt16LE(v, io + 2 * k++); });
  I.count = k; if (I.min) { const ids = R.flatMap(t => t.id); I.min = [ids.reduce((a, b) => Math.min(a, b))]; I.max = [ids.reduce((a, b) => Math.max(a, b))]; }
  const map = new Map(); for (const t of D) for (const v of t.id) if (!map.has(v)) map.set(v, map.size);
  const vb = Buffer.alloc(map.size * S); for (const [v, i] of map) M.bin.copy(vb, i * S, vo + v * S, vo + (v + 1) * S);
  const ib = Buffer.alloc(D.length * 6); D.forEach((t, i) => t.id.forEach((v, j) => ib.writeUInt16LE(map.get(v), 6 * i + 2 * j)));
  const vr = insert(M, P.bufferView, vb), ir = insert(M, I.bufferView, ib), at = {}, name = s => s && s.replace(NODE, KID);
  for (const [key, i] of Object.entries(A)) { const a = JSON.parse(JSON.stringify(g.accessors[i])); a.byteOffset = vr + rel(g.accessors[i]); a.count = map.size; if (a.name) a.name = name(a.name);
    if (key === 'POSITION') { const Q = [...map.values()].map(i => [0, 1, 2].map(j => vb.readFloatLE(i * S + 4 * j))); a.min = [0, 1, 2].map(j => Math.min(...Q.map(q => q[j]))); a.max = [0, 1, 2].map(j => Math.max(...Q.map(q => q[j]))); } else { delete a.min; delete a.max; }
    at[key] = g.accessors.push(a) - 1; }
  const ia = JSON.parse(JSON.stringify(I)); ia.byteOffset = ir; ia.count = D.length * 3; ia.min = [0]; ia.max = [map.size - 1]; if (ia.name) ia.name = name(ia.name);
  const pr = JSON.parse(JSON.stringify(prims[0])); pr.attributes = at; pr.indices = g.accessors.push(ia) - 1; pr.material = dm; const x = pr.extras.ASOBO_primitive; delete x.StartIndex; x.PrimitiveCount = D.length; x.VertexCount = map.size;
  g.meshes.push({ name: KID, primitives: [pr] }); const kid = { name: KID, mesh: g.meshes.length - 1 }, u = 'ASOBO_unique_id', ex = g.nodes[ni].extensions; if (ex && ex[u]) kid.extensions = { [u]: { id: `${ex[u].id}_decals` } };
  g.nodes.push(kid); (g.nodes[ni].children = g.nodes[ni].children || []).push(g.nodes.length - 1);
  for (const a of g.accessors) { if (a.bufferView == null) continue; const v = g.bufferViews[a.bufferView], e = SZ[a.componentType] * NC[a.type]; if ((a.byteOffset || 0) + (a.count - 1) * (v.byteStride || e) + e > v.byteLength || ((v.byteOffset || 0) + (a.byteOffset || 0)) % SZ[a.componentType]) throw new Error(`${f}: accessor ${a.name} outside its view / misaligned`); }
  const V = g.bufferViews.slice().sort((a, b) => (a.byteOffset || 0) - (b.byteOffset || 0)); V.forEach((v, i) => { if ((v.byteOffset || 0) + v.byteLength > (i + 1 < V.length ? V[i + 1].byteOffset : M.bin.length)) throw new Error(`${f}: bufferView overlap`); });
  fs.writeFileSync(binFile, M.bin); fs.writeFileSync(file, JSON.stringify(g));
  console.log(`${f}: ${np} placards (${D.length} triangles, ${map.size} vertices) -> ${KID}, ${R.length} skin triangles stay, skin at most ${(deep * 1000).toFixed(0)} mm behind`); return 0;
}
const files = fs.readdirSync(dir).filter(f => /^x\d_.*_ext\.gltf$/i.test(f)).sort(); if (!files.length) { console.error('no x*_ext.gltf in ' + dir); process.exit(2); }
process.exit(files.map(run).some(Boolean) ? 1 : 0);
