#!/usr/bin/env node
const fs = require('fs'), path = require('path');
const file = process.argv[2], g = JSON.parse(fs.readFileSync(file, 'utf8'));
if (g.extras && g.extras.t154_navflex) { console.log('already applied'); process.exit(0); }
const bin = fs.readFileSync(path.join(path.dirname(file), g.buffers[0].uri));
function acc(i) { const a = g.accessors[i], bv = g.bufferViews[a.bufferView], n = {SCALAR: 1, VEC2: 2, VEC3: 3, VEC4: 4}[a.type];
  if (a.componentType !== 5126) return null; const st = bv.byteStride || n * 4, off = (bv.byteOffset || 0) + (a.byteOffset || 0), o = [];
  for (let k = 0; k < a.count; k++) { const v = []; for (let j = 0; j < n; j++) v.push(bin.readFloatLE(off + k * st + j * 4)); o.push(n === 1 ? v[0] : v); } return o; }
const N = g.nodes; let par = {};
const reindex = () => { par = {}; N.forEach((n, i) => (n.children || []).forEach(c => par[c] = i)); };
reindex();
function pose(fr) { const o = {}; for (const a of g.animations) { if (!(a.name in fr)) continue; const t = fr[a.name] / 100 * 4.1666667;
  for (const c of a.channels) { const s = a.samplers[c.sampler], ti = acc(s.input), vo = acc(s.output); let k = 0; while (k < ti.length - 2 && ti[k + 1] < t) k++;
    const f = ti.length < 2 ? 0 : Math.min(1, Math.max(0, (t - ti[k]) / (ti[k + 1] - ti[k] || 1))); const A = vo[k], B = vo[Math.min(k + 1, vo.length - 1)];
    let v = A.map((x, j) => x + (B[j] - x) * f); if (c.target.path === 'rotation') { const l = Math.hypot(...v); v = v.map(x => x / l); }
    (o[c.target.node] = o[c.target.node] || {})[c.target.path] = v; } } return o; }
function mat(n, ov) { const t = (ov && ov.translation) || n.translation || [0, 0, 0], r = (ov && ov.rotation) || n.rotation || [0, 0, 0, 1], s = n.scale || [1, 1, 1]; const [x, y, z, w] = r;
  const R = [[1-2*(y*y+z*z), 2*(x*y-z*w), 2*(x*z+y*w)], [2*(x*y+z*w), 1-2*(x*x+z*z), 2*(y*z-x*w)], [2*(x*z-y*w), 2*(y*z+x*w), 1-2*(x*x+y*y)]];
  return [0, 1, 2].map(i => [R[i][0]*s[0], R[i][1]*s[1], R[i][2]*s[2], t[i]]).concat([[0, 0, 0, 1]]); }
function mul(A, B) { return A.map(r => [0, 1, 2, 3].map(j => r[0]*B[0][j] + r[1]*B[1][j] + r[2]*B[2][j] + r[3]*B[3][j])); }
function world(i, ov) { let M = mat(N[i], ov[i]), j = i; while (j in par) { j = par[j]; M = mul(mat(N[j], ov[j]), M); } return M; }
function inv(M) {
  const R = [0, 1, 2].map(i => [0, 1, 2].map(j => M[j][i])), t = [0, 1, 2].map(i => -(R[i][0]*M[0][3] + R[i][1]*M[1][3] + R[i][2]*M[2][3]));
  return [0, 1, 2].map(i => [R[i][0], R[i][1], R[i][2], t[i]]).concat([[0, 0, 0, 1]]); }
function quat(M) { const m = M, tr = m[0][0] + m[1][1] + m[2][2]; let x, y, z, w;
  if (tr > 0) { const s = Math.sqrt(tr + 1) * 2; w = 0.25 * s; x = (m[2][1] - m[1][2]) / s; y = (m[0][2] - m[2][0]) / s; z = (m[1][0] - m[0][1]) / s; }
  else if (m[0][0] > m[1][1] && m[0][0] > m[2][2]) { const s = Math.sqrt(1 + m[0][0] - m[1][1] - m[2][2]) * 2; w = (m[2][1] - m[1][2]) / s; x = 0.25 * s; y = (m[0][1] + m[1][0]) / s; z = (m[0][2] + m[2][0]) / s; }
  else if (m[1][1] > m[2][2]) { const s = Math.sqrt(1 + m[1][1] - m[0][0] - m[2][2]) * 2; w = (m[0][2] - m[2][0]) / s; x = (m[0][1] + m[1][0]) / s; y = 0.25 * s; z = (m[1][2] + m[2][1]) / s; }
  else { const s = Math.sqrt(1 + m[2][2] - m[0][0] - m[1][1]) * 2; w = (m[1][0] - m[0][1]) / s; x = (m[0][2] + m[2][0]) / s; y = (m[1][2] + m[2][1]) / s; z = 0.25 * s; }
  return [x, y, z, w]; }
const NEU = {XP_tu154b2_custom_anim_wing_flx_left: 37.5, XP_tu154b2_custom_anim_wing_flx_right: 37.5};
const ov = pose(NEU);
function centre(i) { const M = world(i, ov), P = acc(g.meshes[N[i].mesh].primitives[0].attributes.POSITION); const c = [0, 0, 0];
  P.forEach(v => { for (let r = 0; r < 3; r++) c[r] += (M[r][0]*v[0] + M[r][1]*v[1] + M[r][2]*v[2] + M[r][3]) / P.length; }); return c; }
const moved = [];
for (const lamp of ['lamps_m010', 'lamps_m009']) {
  const li = N.findIndex(n => n.name === lamp); if (li < 0) throw new Error(lamp);
  const lc = centre(li);
  let best = 1e9, wnode = -1;
  N.forEach((n, i) => { if (n.mesh === undefined || !/^wings_m\d+$/.test(n.name)) return; const M = world(i, ov), P = acc(g.meshes[n.mesh].primitives[0].attributes.POSITION);
    for (const v of P) { const d = Math.hypot(...[0, 1, 2].map(r => M[r][0]*v[0] + M[r][1]*v[1] + M[r][2]*v[2] + M[r][3] - lc[r])); if (d < best) { best = d; wnode = i; } } });
  const target = par[wnode];
  const group = [li];
  N.forEach((n, i) => { if (n.mesh !== undefined && /^glass_outside/.test(n.name) && i !== li) { const c = centre(i); if (Math.hypot(c[0] - lc[0], c[1] - lc[1], c[2] - lc[2]) < 0.2) group.push(i); } });
  const Wt = world(target, ov), Wti = inv(Wt);
  for (const i of group) {
    const L = mul(Wti, world(i, ov));
    const old = par[i]; N[old].children = N[old].children.filter(c => c !== i); if (!N[old].children.length) delete N[old].children;
    (N[target].children = N[target].children || []).push(i);
    N[i].translation = [L[0][3], L[1][3], L[2][3]]; N[i].rotation = quat(L); delete N[i].scale;
    moved.push(`${N[i].name}: ${N[old].name} -> ${N[target].name} (wing mesh ${N[wnode].name}, ${best.toFixed(2)} m)`);
  }
  reindex();
}
g.extras = g.extras || {}; g.extras.t154_navflex = moved;
fs.writeFileSync(file, JSON.stringify(g));
moved.forEach(m => console.log(m));
