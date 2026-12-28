#!/usr/bin/env node
'use strict';
const fs = require('fs'), path = require('path');
const DRY = process.argv.includes('--dry'), root = process.argv.slice(2).find(a => !a.startsWith('--'));
const die = m => { console.error('fix_rc45_ring: ' + m); process.exit(1); };
if (!root || !fs.existsSync(root)) die('usage: node tools/fix_rc45_ring.js <package or model dir> [--dry]');
if (/[\\/]community[\\/]/i.test(fs.realpathSync(root) + path.sep)) die('refusing a Community folder');
const X0 = 'x0_TU154M_2024_interior.gltf', dirs = [];
(function walk(d) { const es = fs.readdirSync(d, { withFileTypes: true }); if (es.some(e => e.name === X0)) dirs.push(d); for (const e of es) if (e.isDirectory() && !/^(html_ui|texture.*|sound.*|effects)$/i.test(e.name)) walk(path.join(d, e.name)); })(root);
if (dirs.length !== 1) die(`${dirs.length} model folders with ${X0} under ${root}`);
const LL = 'inst90_llights_left_panel_int_lit', BL = 'inst90_blend_ll_custom_light_no_LIT_lit';
const V378 = [0.37803, 0.50511, 20.20085], V400 = [0.40008, 0.50511, 20.20085], VL = [0.37959, 0.50577, 20.20093], VM = [0.3891, 0.50696, 20.20113], VR = [0.3985, 0.50577, 20.20093];
const AP = [0.3819, 0.41388, 20.18814], AM = [0.38821, 0.41481, 20.18814], AQ = [0.39453, 0.41388, 20.18814], mid = (a, b) => a.map((x, i) => (x + b[i]) / 2);
const X1Q = [0.3950, 0.4143, 20.1870];
const JOBS = {
  x0: [
    ['I_inst90_vsi_m000', LL, [
      [[0.37801, 0.50602, 20.19437], 1, V378, [0.153, 0.3372]], [[0.37959, 0.50669, 20.19446], 3, VL, [0.1488, 0.3363]],
      [[0.38661, 0.50757, 20.19458], 3, mid(VL, VM), [0.1352, 0.3354]], [[0.3891, 0.50788, 20.19463], 2, VM, [0.1216, 0.3346]],
      [[0.39603, 0.507, 20.1945], 3, mid(VM, VR), [0.108, 0.3354]], [[0.3985, 0.50669, 20.19446], 2, VR, [0.0944, 0.3363]],
      [[0.4001, 0.50602, 20.19437], 2, V400, [0.0897, 0.3372]],
      [[0.37977, 0.50511, 20.20085], 2, VL, [0.3672, 0.3282]], [[0.3891, 0.50511, 20.20088], 2, VM, [0.3423, 0.3266]], [[0.39832, 0.50511, 20.20085], 3, [0.3985, 0.5057, 20.20092], [0.3177, 0.3282]]]],
    ['I_inst90_vsi_m003_part2', BL, [[[0.3467, 0.50576, 20.1927], 1, [0.3467, 0.5095, 20.19323], null], [[0.4297, 0.50576, 20.1927], 1, [0.4297, 0.5095, 20.19323], null]]],
    ['I_inst90_alt_m000', LL, [
      [[0.38112, 0.41404, 20.18698], 2, mid([0.37905, 0.41461, 20.18293], AP), null], [[0.38023, 0.41428, 20.18525], 1, AP, null],
      [[0.38419, 0.41483, 20.18533], 4, mid(AP, AM), null], [[0.38821, 0.41535, 20.1854], 2, AM, null],
      [[0.39317, 0.41466, 20.18531], 3, mid(AM, AQ), null], [[0.39611, 0.41428, 20.18525], 2, AQ, null]]],
    ['I_inst90_alt_m011', BL, [
      [[0.38811, 0.41382, 20.18856], 3, [0.38811, 0.41465, 20.18868], [0.583, 0.3265]], [[0.3883, 0.41382, 20.18856], 2, [0.3883, 0.41465, 20.18868], [0.5825, 0.3265]]]]],
  x1: [
    ['I_inst90_vsi_m000', LL, [
      [[0.37787, 0.50637, 20.19441], 4, [0.3786, 0.50528, 20.20088], [0.153, 0.3372]], [[0.4002, 0.50626, 20.1944], 1, V400, [0.0897, 0.3372]]]],
    ['I_inst90_vsi_m002', BL, [[[0.3467, 0.50576, 20.1927], 1, [0.3467, 0.5095, 20.19323], null], [[0.4297, 0.50576, 20.1927], 1, [0.4297, 0.5095, 20.19323], null]]],
    ['I_inst90_alt_m002', LL, [
      [[0.38016, 0.41486, 20.18534], 1, [0.3818, 0.41397, 20.18813], null], [[0.39615, 0.41448, 20.18529], 4, X1Q, null]]]] };
const f2h = f => { const b = Buffer.alloc(4); b.writeFloatLE(f); const x = b.readUInt32LE(0), e = ((x >>> 23) & 255) - 112, m = x & 0x7fffff; if (f < 0 || e <= 0 || e >= 31) die('uv ' + f); return (e << 10) + ((m + 0x1000) >>> 13); };
const TOL = 2.5e-5, near = (a, b) => a.every((x, i) => Math.abs(x - b[i]) < TOL), out = [];
for (const x of Object.keys(JOBS)) {
  const base = path.join(dirs[0], x + '_TU154M_2024_interior'), g = JSON.parse(fs.readFileSync(base + '.gltf', 'utf8')), bin = fs.readFileSync(base + '.bin'), N = g.nodes, par = {};
  N.forEach((n, i) => (n.children || []).forEach(c => par[c] = i));
  let done = 0, todo = 0; const writes = [];
  for (const [node, mat, pts] of JOBS[x]) {
    const ni = N.findIndex(n => n.name === node); if (ni < 0) die(`${x}: node ${node} not found`);
    const T = [0, 0, 0]; for (let q = ni; q != null; q = par[q]) { if (N[q].rotation || N[q].scale || N[q].matrix) die(`${x}: ${N[q].name} is not a pure translation`); (N[q].translation || [0, 0, 0]).forEach((v, k) => T[k] += v); }
    const ps = g.meshes[N[ni].mesh].primitives.filter(p => g.materials[p.material].name === mat); if (ps.length !== 1) die(`${x}: ${node}: ${ps.length} primitives with ${mat}`);
    const p = ps[0], e = (p.extras && p.extras.ASOBO_primitive) || {}, view = (ai, ct, type) => { const a = g.accessors[ai], bv = g.bufferViews[a.bufferView]; if (a.componentType !== ct || a.type !== type || !(bv.byteStride === 36 || (!bv.byteStride && bv.name === 'BufferViewVertexND'))) die(`${x}: ${node}: accessor layout`);
      return { a, at: k => (bv.byteOffset || 0) + (a.byteOffset || 0) + k * 36 }; };
    const P = view(p.attributes.POSITION, 5126, 'VEC3'), U = ['TEXCOORD_0', 'TEXCOORD_1'].filter(k => p.attributes[k] != null).map(k => view(p.attributes[k], 5122, 'VEC2'));
    const b0 = e.BaseVertexIndex || 0, vc = e.VertexCount || P.a.count, get = k => [0, 1, 2].map(c => bin.readFloatLE(P.at(k) + 4 * c) + T[c]);
    const all = Array.from({ length: vc }, (_, k) => k + b0), pos = all.map(get);
    const hit = pts.map(([o]) => all.filter((_, i) => near(pos[i], o)));
    if (hit.every(h => !h.length)) { for (const [, , t] of pts) if (!pos.some(q => near(q, t))) die(`${x}: ${node}: neither the cut nor the closed ring found`); done++; continue; }
    pts.forEach(([o, n, t, uv], i) => { if (hit[i].length !== n) die(`${x}: ${node}: ${hit[i].length} vertices at ${o}, expected ${n}`);
      for (const k of hit[i]) { const l = t.map((v, c) => v - T[c]); if (l.some((v, c) => v < P.a.min[c] - 1e-6 || v > P.a.max[c] + 1e-6)) die(`${x}: ${node}: ${t} outside the accessor's bounds`); writes.push(() => { l.forEach((v, c) => bin.writeFloatLE(v, P.at(k) + 4 * c)); if (uv) for (const u of U) uv.forEach((v, c) => bin.writeUInt16LE(f2h(v), u.at(k) + 2 * c)); }); } });
    todo++;
  }
  if (done && todo) die(`${x}: only part of the ring is already closed`);
  out.push({ x, base, bin, writes });
}
for (const { x, base, bin, writes } of out) { writes.forEach(w => w()); if (writes.length && !DRY) fs.writeFileSync(base + '.bin', bin); console.log(`${x}: ${writes.length ? writes.length + ' vertices moved' + (DRY ? ' (dry run)' : '') : 'nothing to do'}`); }
