#!/usr/bin/env node
'use strict';
const fs = require('fs'), path = require('path');
const dir = process.argv[2], base = path.join(dir, 'x0_TU154M_2024_interior'), xf = path.join(dir, 'TU154M_2024_interior.xml');
const g = JSON.parse(fs.readFileSync(base + '.gltf', 'utf8')); let bin = fs.readFileSync(base + '.bin'), xs = fs.readFileSync(xf, 'latin1');
const N = g.nodes, par = {}, at = {}; N.forEach((n, i) => { at[n.name] = i; (n.children || []).forEach(c => par[c] = i); });
let gd = false, xd = false, bd = false;
for (const m of g.materials) if (m.name === 'cockpit_chairs_blend_n' && m.alphaMode !== 'MASK') { m.alphaMode = 'MASK'; m.alphaCutoff = 0.5; gd = true; console.log('seats: MASK'); }
const comp = {}, re = /<Component ID="[^"]*" Node="([^"]+)">([\s\S]*?)<\/Component>/g; let m;
while ((m = re.exec(xs))) { const e = m[2].match(/<EMISSIVE_CODE>([\s\S]*?)<\/EMISSIVE_CODE>/); (comp[m[1]] = comp[m[1]] || []).push({ end: m.index + m[0].length, code: e && e[1] }); }
const code = n => ((comp[n] || []).find(c => c.code) || {}).code;
const glows = n => n.mesh != null && g.meshes[n.mesh].primitives.some(p => { const q = g.materials[p.material]; return q && q.emissiveTexture && (q.emissiveFactor || [0]).some(v => v > 0); });
const add = [];
N.forEach((n, i) => {
  if (!n.name || code(n.name) || !glows(n)) return;
  let c = null, p = par[i]; if (/_(part\d+|frame1216)$/.test(n.name)) while (p != null && !(c = code(N[p].name))) p = par[p];
  else if (n.name === 'R_gzr_blank') { const mt = g.meshes[n.mesh].primitives[0].material, cnt = {};
    N.forEach(o => { const k = o.mesh != null && g.meshes[o.mesh].primitives.some(q => q.material === mt) && code(o.name); if (k) cnt[k] = (cnt[k] || 0) + 1; });
    c = Object.keys(cnt).sort((a, b) => cnt[b] - cnt[a])[0]; }
  if (c) add.push([n.name, c]);
});
const ins = (s) => { const k = xs.lastIndexOf('</Component>') + 12; xs = xs.slice(0, k) + s + xs.slice(k); xd = true; };
for (const [n, c] of add) { ins(`\r\n\t\t<Component ID="EMI_${n}" Node="${n}">\r\n\t\t\t<UseTemplate Name="ASOBO_GT_Material_Emissive_Code">\r\n\t\t\t\t<EMISSIVE_CODE>${c}</EMISSIVE_CODE>\r\n\t\t\t</UseTemplate>\r\n\t\t</Component>`); console.log('lamp rule:', n, c); }
const Z = 'tu154_cockpit_m183_clk', K = 'cockpit_1_RUS_m142', NZ = 'cockpit_1_RUS_m142_gsclk';
if (at[Z] != null && at[K] != null && at[NZ] == null) {
  const mul = (a, b) => { const r = Array(16).fill(0); for (let i = 0; i < 4; i++) for (let j = 0; j < 4; j++) for (let k = 0; k < 4; k++) r[j*4+i] += a[k*4+i] * b[j*4+k]; return r; };
  const loc = n => { const [x, y, z, w] = n.rotation || [0, 0, 0, 1], s = n.scale || [1, 1, 1], t = n.translation || [0, 0, 0];
    return [(1-2*(y*y+z*z))*s[0], 2*(x*y+z*w)*s[0], 2*(x*z-y*w)*s[0], 0, 2*(x*y-z*w)*s[1], (1-2*(x*x+z*z))*s[1], 2*(y*z+x*w)*s[1], 0, 2*(x*z+y*w)*s[2], 2*(y*z-x*w)*s[2], (1-2*(x*x+y*y))*s[2], 0, t[0], t[1], t[2], 1]; };
  const W = i => par[i] == null ? loc(N[i]) : mul(W(par[i]), loc(N[i])), ap = (M, p) => [0, 1, 2].map(k => M[k]*p[0] + M[4+k]*p[1] + M[8+k]*p[2] + M[12+k]);
  const read = (a, k, n) => { const bv = g.bufferViews[a.bufferView], o = (bv.byteOffset || 0) + (a.byteOffset || 0) + k * (bv.byteStride || n * 4); return Array.from({ length: n }, (_, j) => bin.readFloatLE(o + 4 * j)); };
  const box = i => { const w = W(i), lo = [9e9, 9e9, 9e9], hi = [-9e9, -9e9, -9e9]; for (const p of g.meshes[N[i].mesh].primitives) { const e = p.extras && p.extras.ASOBO_primitive || {}, a = g.accessors[p.attributes.POSITION], ia = g.accessors[p.indices], ib = g.bufferViews[ia.bufferView], sz = ia.componentType === 5125 ? 4 : 2, io = (ib.byteOffset || 0) + (ia.byteOffset || 0);
      const s = e.StartIndex || 0, c = e.PrimitiveCount * 3 || ia.count; for (let q = s; q < s + c; q++) { const v = (sz === 4 ? bin.readUInt32LE(io + q * 4) : bin.readUInt16LE(io + q * 2)) + (e.BaseVertexIndex || 0), r = ap(w, read(a, v, 3)); r.forEach((x, k) => { lo[k] = Math.min(lo[k], x); hi[k] = Math.max(hi[k], x); }); } } return [lo, hi]; };
  const kb = box(at[K]), zb = box(at[Z]), wz = W(at[Z]);
  const p0 = g.meshes[N[at[Z]].mesh].primitives[0], mid = b => b[0].map((x, k) => (x + b[1][k]) / 2), kc = mid(kb), zc = mid(zb); kc[2] = kb[0][2] - 0.001 - (zb[1][2] - zb[0][2]) / 2;
  const sc = [0, 1].map(k => Math.max(1, (kb[1][k] - kb[0][k]) / (zb[1][k] - zb[0][k])));
  const parts = [], push = buf => { const off = bin.length + parts.reduce((a, b) => a + b.length, 0); const pad = (4 - buf.length % 4) % 4; parts.push(Buffer.concat([buf, Buffer.alloc(pad)])); return off; };
  if (bin.length % 4) parts.push(Buffer.alloc(4 - bin.length % 4));
  const CS = { 5120: 1, 5121: 1, 5122: 2, 5123: 2, 5125: 4, 5126: 4 }, NC = { SCALAR: 1, VEC2: 2, VEC3: 3, VEC4: 4 }, nk = {};
  const e0 = p0.extras.ASOBO_primitive || {}, bvi = e0.BaseVertexIndex || 0, vc = e0.VertexCount || g.accessors[p0.attributes.POSITION].count;
  const names = Object.keys(p0.attributes), L = names.map(k => { const a = g.accessors[p0.attributes[k]]; return CS[a.componentType] * NC[a.type]; }), stride = L.reduce((a, b) => a + ((b + 3) & ~3), 0);
  const vb = Buffer.alloc(stride * vc), offs = []; let o = 0; names.forEach((k, q) => { offs.push(o); const a = g.accessors[p0.attributes[k]], bv = g.bufferViews[a.bufferView], st = bv.byteStride || L[q];
    for (let v = 0; v < vc; v++) { const src = (bv.byteOffset || 0) + (a.byteOffset || 0) + (v + bvi) * st; bin.copy(vb, v * stride + o, src, src + L[q]);
      if (k === 'POSITION') { const w = ap(wz, read(a, v + bvi, 3)); [0, 1, 2].forEach(c => vb.writeFloatLE((k => k < 2 ? (w[k] - zc[k]) * sc[k] : w[k] - zc[k])(c) + 0, v * stride + o + 4 * c)); } } o += (L[q] + 3) & ~3; });
  const ia = g.accessors[p0.indices], ib = g.bufferViews[ia.bufferView], isz = CS[ia.componentType], ic = e0.PrimitiveCount ? e0.PrimitiveCount * 3 : ia.count, is = (ib.byteOffset || 0) + (ia.byteOffset || 0) + (e0.StartIndex || 0) * isz;
  const vo = push(vb), io = push(Buffer.from(bin.subarray(is, is + ic * isz)));
  g.bufferViews.push({ buffer: 0, byteOffset: vo, byteLength: vb.length, byteStride: stride, target: 34962 }, { buffer: 0, byteOffset: io, byteLength: ic * isz, target: 34963 });
  const bvV = g.bufferViews.length - 2, at2 = {}; names.forEach((k, q) => { const a = { ...g.accessors[p0.attributes[k]], bufferView: bvV, byteOffset: offs[q], count: vc }; delete a.min; delete a.max;
    if (k === 'POSITION') { a.min = [0, 1, 2].map(c => Math.min(...Array.from({ length: vc }, (_, v) => vb.readFloatLE(v * stride + offs[q] + 4 * c)))); a.max = [0, 1, 2].map(c => Math.max(...Array.from({ length: vc }, (_, v) => vb.readFloatLE(v * stride + offs[q] + 4 * c)))); }
    g.accessors.push(a); at2[k] = g.accessors.length - 1; });
  const ix = { ...ia, bufferView: bvV + 1, byteOffset: 0, count: ic }; delete ix.min; delete ix.max; g.accessors.push(ix);
  const ex = JSON.parse(JSON.stringify(p0.extras)); delete ex.ASOBO_primitive.StartIndex; delete ex.ASOBO_primitive.BaseVertexIndex; ex.ASOBO_primitive.PrimitiveCount = ic / 3; ex.ASOBO_primitive.VertexCount = vc;
  g.meshes.push({ name: NZ, primitives: [{ attributes: at2, indices: g.accessors.length - 1, material: p0.material, mode: 4, extras: ex }] });
  let root = at[K]; while (par[root] != null) root = par[root];
  const rw = W(root); if ([0, 5, 10].some(k => Math.abs(rw[k] - 1) > 1e-4)) throw new Error('root node is rotated');
  const node = { name: NZ, mesh: g.meshes.length - 1, translation: [kc[0] - rw[12], kc[1] - rw[13], kc[2] - rw[14]], extensions: { ASOBO_unique_id: { id: 'x0_' + NZ } } };
  N.push(node); (N[root].children = N[root].children || []).push(N.length - 1);
  bin = Buffer.concat([bin, ...parts]); g.buffers[0].byteLength = bin.length; gd = bd = true;
  console.log('#225 zone at', kc.map(v => v.toFixed(3)).join(','), 'root', N[root].name, 'scale', sc.map(v => v.toFixed(2)).join(','), 'knob', kb.map(b => b.map(v => v.toFixed(3)).join(',')).join(' .. '), 'old zone', zb.map(b => b.map(v => v.toFixed(3)).join(',')).join(' .. '));
}
if (at[Z] != null && !xs.includes(`Node="${NZ}"`)) {
  const i = xs.indexOf(`Node="${Z}">`), s0 = xs.lastIndexOf('<Component ', i), e0 = xs.indexOf('</Component>', i) + 12, o0 = xs.slice(s0, e0); let old = o0;
  const V = /<VISIBILITY_CODE>[\s\S]*?<\/VISIBILITY_CODE>/, vis = s => `<VISIBILITY_CODE>${s}</VISIBILITY_CODE>`;
  const VT = '<UseTemplate Name="ASOBO_GT_Visibility_Code"><VISIBILITY_CODE></VISIBILITY_CODE></UseTemplate>'; if (!V.test(old)) old = old.replace('</Component>', VT + '</Component>');
  const nw = old.replace(/ID="[^"]*"/, 'ID="CLICK_gs_tas_fms"').replace(`Node="${Z}"`, `Node="${NZ}"`).replace(V, vis('(L:T154_anim_show_gns, number) 0.5 &gt;'));
  xs = xs.slice(0, s0) + old.replace(V, vis('(L:T154_opt_panel_ce, number) 0.5 &lt; (L:T154_anim_show_gns, number) 0.5 &lt; and')) + '\r\n\t\t' + nw + xs.slice(e0); xd = true; console.log('#225 rules written');
}
if (gd) fs.writeFileSync(base + '.gltf', JSON.stringify(g)); if (bd) fs.writeFileSync(base + '.bin', bin); if (xd) fs.writeFileSync(xf, xs, 'latin1');
console.log(dir.slice(-60), gd || xd ? 'written' : 'nothing to do');
