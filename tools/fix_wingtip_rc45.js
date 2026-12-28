#!/usr/bin/env node
// 29/12 RC-45 (#222, user screenshot: grey patch below the wing skin next to the red tip, does not follow the wing flex).
// 1. The closest interior LOD carries its own copies of the two navigation lamp glasses (glass_m000 / glass_m001). The simulator
//    draws the interior model in the outside view too, and there the copies stay at the unbent wing: up to half a metre below
//    the lifted tip. The exterior model has the real glasses on the tip joint, so the copies are taken out (the nodes stay, empty).
// 2. The lower skin of each tip has an open oval (0.09 x 0.23 m, no lens behind it): the sky shows through it. It is closed
//    with the skin's own vertices and paint, in every exterior LOD.
// 3. The coarser interior LODs (x1..x5) have the same glasses merged into their window glass, without any joint. Their triangles
//    are folded to a point (the index range keeps its length); nothing else of the interior is further out than the fuselage.
// Checks everything first, writes only when all of it is as expected. Safe to run twice.
//   node tools/fix_wingtip_rc45.js <package dir: ...\tu154m-fs-native> [--check]     exit 0 = done / already done, 1 = unexpected
'use strict';
const fs = require('fs'), path = require('path');
const pkg = process.argv[2], CHECK = process.argv.includes('--check');
const die = (m) => { console.error('UNEXPECTED: ' + m); process.exit(1); };
if (!pkg || !fs.existsSync(path.join(pkg, 'SimObjects'))) die('give the package folder');
const dirs = ['common/model', 'model'].map((d) => path.join(pkg, 'SimObjects/Airplanes/TU154M_NATIVE', d)).filter((d) => fs.existsSync(d));
if (dirs.length !== 1) die(`${dirs.length} model folders`);
const md = dirs[0], files = fs.readdirSync(md);
const NC = { SCALAR: 1, VEC2: 2, VEC3: 3, VEC4: 4 }, FLX = /_anim_wing_flx_(left|right)$/;
class Model {
  constructor(f) {
    this.f = f; this.g = JSON.parse(fs.readFileSync(path.join(md, f), 'utf8')); this.N = this.g.nodes;
    if (this.g.buffers.length !== 1) die(f + ': more than one buffer');
    this.binf = path.join(md, this.g.buffers[0].uri); this.bin = fs.readFileSync(this.binf);
    if (this.bin.length !== this.g.buffers[0].byteLength) die(`${f}: .bin has ${this.bin.length} bytes, the model says ${this.g.buffers[0].byteLength}`);
    this.par = {}; this.N.forEach((n, i) => (n.children || []).forEach((c) => { this.par[c] = i; }));
  }
  node(name) { const r = []; this.N.forEach((n, i) => { if (n.name === name) r.push(i); }); if (r.length > 1) die(`${this.f}: ${r.length} nodes ${name}`); return r.length ? r[0] : -1; }
  acc(i) {
    const a = this.g.accessors[i], bv = this.g.bufferViews[a.bufferView], n = NC[a.type], T = { 5120: ['readInt8', 1], 5121: ['readUInt8', 1], 5123: ['readUInt16LE', 2], 5125: ['readUInt32LE', 4], 5126: ['readFloatLE', 4] }[a.componentType];
    const st = bv.byteStride || n * T[1], o = (bv.byteOffset || 0) + (a.byteOffset || 0), out = [];
    for (let k = 0; k < a.count; k++) { const v = []; for (let j = 0; j < n; j++) v.push(this.bin[T[0]](o + k * st + j * T[1])); out.push(n === 1 ? v[0] : v); }
    return out;
  }
  pose(frac) { // wing flex animation at a fraction of its length: node -> rotation
    const o = {}; let len = 0; const an = (this.g.animations || []).filter((a) => FLX.test(a.name));
    for (const a of an) for (const s of a.samplers) len = Math.max(len, ...this.acc(s.input));
    for (const a of an) for (const c of a.channels) {
      if (c.target.path !== 'rotation') die(`${this.f}: ${a.name} moves ${c.target.path}`);
      const s = a.samplers[c.sampler], ti = this.acc(s.input), vo = this.acc(s.output), t = len * frac; let k = 0; while (k < ti.length - 2 && ti[k + 1] < t) k++;
      const f = Math.min(1, Math.max(0, (t - ti[k]) / (ti[k + 1] - ti[k]))), v = vo[k].map((x, j) => x + (vo[k + 1][j] - x) * f), l = Math.hypot(...v); o[c.target.node] = v.map((x) => x / l);
    }
    return o;
  }
  world(i, ov) {
    const loc = (n, r) => { const [x, y, z, w] = r || n.rotation || [0, 0, 0, 1], s = n.scale || [1, 1, 1], t = n.translation || [0, 0, 0];
      return [[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)], [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)], [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]].map((R, k) => [R[0] * s[0], R[1] * s[1], R[2] * s[2], t[k]]); };
    let M = loc(this.N[i], ov[i]);
    while (i in this.par) { i = this.par[i]; const A = loc(this.N[i], ov[i]); M = A.map((r) => [0, 1, 2, 3].map((j) => r[0] * M[0][j] + r[1] * M[1][j] + r[2] * M[2][j] + (j === 3 ? r[3] : 0))); }
    return M;
  }
  prim(i) { const m = this.g.meshes[this.N[i].mesh]; if (m.primitives.length !== 1) die(`${this.f}: ${this.N[i].name} has ${m.primitives.length} parts`); return m.primitives[0]; }
  verts(i, ov) { const M = this.world(i, ov); return this.acc(this.prim(i).attributes.POSITION).map((v) => M.map((r) => r[0] * v[0] + r[1] * v[1] + r[2] * v[2] + r[3])); }
  flexed(i) { const t = new Set(); for (const a of this.g.animations || []) if (FLX.test(a.name)) a.channels.forEach((c) => t.add(c.target.node)); let n = 0; while (i in this.par) { i = this.par[i]; if (t.has(i)) n++; } return n; }
}
const mean = (P) => [0, 1, 2].map((k) => P.reduce((s, v) => s + v[k], 0) / P.length), dist = (a, b) => Math.hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]);
const jobs = [];

// ---- 1. exterior: glasses on the tip joint, oval closed
const ext = files.filter((f) => /^x\d_.*_ext\.gltf$/i.test(f)).sort(); if (ext.length !== 3) die(`${ext.length} exterior LODs`);
const glassAt = [];
for (const f of ext) {
  const m = new Model(f), P = m.pose(0.375); let dirty = false;           // 0.375 = straight wing
  for (const [wing, glass, lamp] of [['wings_m036', 'glass_outside_doors_m006', 'lamps_m010'], ['wings_m022', 'glass_outside_doors_m005', 'lamps_m009']]) {
    const w = m.node(wing), gl = m.node(glass), la = m.node(lamp); if (w < 0 || gl < 0 || la < 0) die(`${f}: ${wing} / ${glass} / ${lamp} missing`);
    if (m.par[gl] !== m.par[w] || m.par[la] !== m.par[w]) die(`${f}: ${glass} / ${lamp} not on the joint of ${wing} (run fix_navlamp_flex.js first)`);
    if (f === ext[0]) glassAt.push(mean(m.verts(gl, P)));
    const p = m.prim(w), V = m.verts(w, P), I = m.acc(p.indices), ex = (p.extras && p.extras.ASOBO_primitive) || {}, side = Math.sign(mean(V)[0]);
    if (ex.StartIndex || ex.BaseVertexIndex || ex.PrimitiveCount !== I.length / 3) die(`${f}: ${wing} index range ${JSON.stringify(ex)}`);
    const R = m.world(w, P), nd = m.acc(p.attributes.NORMAL).map((n) => { const v = R.map((r) => r[0] * n[0] + r[1] * n[1] + r[2] * n[2]); return v[1] / Math.hypot(...v); }); // -1 = facing down
    const C = [18.616 * side, -10.024], near = (v) => Math.abs(v[0] - C[0]) < 0.09 && Math.abs(v[2] - C[1]) < 0.16 && v[1] < -1.3;
    const area = (a, b, c) => (b[0] - a[0]) * (c[2] - a[2]) - (b[2] - a[2]) * (c[0] - a[0]);
    let cover = 0, wind = 0;
    for (let k = 0; k < I.length; k += 3) { const t = [V[I[k]], V[I[k + 1]], V[I[k + 2]]]; if (Math.max(t[0][1], t[1][1], t[2][1]) > -1.3) continue;
      const q = [C[0], 0, C[1]], s = [area(t[0], t[1], q), area(t[1], t[2], q), area(t[2], t[0], q)]; if (s.every((x) => x > 0) || s.every((x) => x < 0)) cover++;
      if (nd[I[k]] < -0.9) wind += Math.sign(area(...t)); }
    if (cover) { console.log(`${f}  ${wing}: oval already closed`); continue; }
    // free edge of the opening (positions welded)
    const key = (i) => V[i].map((x) => Math.round(x * 1e4)).join(), next = new Map(), E = new Set();
    for (let k = 0; k < I.length; k += 3) for (let j = 0; j < 3; j++) E.add(key(I[k + j]) + '|' + key(I[k + (j + 1) % 3]));
    const rep = {}; I.forEach((i) => { rep[key(i)] = i; });
    for (const e of E) { const [a, b] = e.split('|'); if (a !== b && !E.has(b + '|' + a) && near(V[rep[a]]) && near(V[rep[b]])) next.set(a, next.has(a) ? null : b); } // null = edges meet, not a clean rim
    let loop = null;
    for (const s of next.keys()) { const l = []; let k = s; while (k && !l.includes(k)) { l.push(k); k = next.get(k); } if (l.length < 4 || k !== s) continue;
      const Q = l.map((x) => V[rep[x]]), xs = Q.map((v) => v[0]), zs = Q.map((v) => v[2]); // the big opening, not the slits of the thinned-out LODs
      if (Math.max(...xs) - Math.min(...xs) > 0.08 && Math.max(...zs) - Math.min(...zs) > 0.2) { loop = l; break; } }
    if (!loop) die(`${f}: ${wing} no closed rim around the oval`);
    // The cap spans the skin points around the lip that face down (shading and paint continue the skin, slits in the thinned-out
    // lip are covered too); the coarsest LOD has none left, there the rim points themselves are used (best facing copy of each)
    const usedV = [...new Set(I)].filter((i) => near(V[i])), one = new Map(), around = (r) => r.sort((a, b) => Math.atan2(V[a][2] - C[1], V[a][0] - C[0]) - Math.atan2(V[b][2] - C[1], V[b][0] - C[0]));
    const off = (i) => Math.min(...loop.map((k) => dist(V[i], V[rep[k]])));
    for (const i of usedV) if (nd[i] < -0.9 && off(i) < 0.025 && !(one.has(key(i)) && nd[one.get(key(i))] <= nd[i])) one.set(key(i), i);
    let ring = around([...one.values()]);
    if (ring.length < loop.length) ring = around(loop.map((k) => usedV.filter((i) => key(i) === k).sort((a, b) => nd[a] - nd[b])[0]));
    if (ring.length < 4 || ring.length > 16) die(`${f}: ${wing} ring of ${ring.length}`);
    const cap = []; let q = ring.slice();                                 // convex ring: cut the corners off in turn, no long fan
    while (q.length > 3) { const r = []; for (let k = 0; k < q.length; k += 2) { r.push(q[k]); if (k + 1 < q.length) { const c = q[(k + 2) % q.length]; cap.push([q[k], q[k + 1], c]); } } q = r; }
    if (q.length === 3) cap.push(q);
    const good = cap.filter((t) => new Set(t).size === 3).map((t) => (Math.sign(area(V[t[0]], V[t[1]], V[t[2]])) === Math.sign(wind) ? t : [t[0], t[2], t[1]]));
    if (good.length !== ring.length - 2) die(`${f}: ${wing} cap has ${good.length} triangles for a ring of ${ring.length}`);
    const size = good.reduce((s, t) => s + Math.abs(area(V[t[0]], V[t[1]], V[t[2]])) / 2, 0); if (size < 0.012 || size > 0.022) die(`${f}: ${wing} cap area ${size.toFixed(4)} m2`);
    if (m.g.meshes.some((x) => x.primitives.some((y) => y !== p && y.indices === p.indices))) die(`${f}: ${wing} index list is shared`);
    const a = m.g.accessors[p.indices], all = I.concat(...good), B = Buffer.alloc(all.length * 2); if (a.componentType !== 5123) die(`${f}: ${wing} index type`); all.forEach((x, k) => B.writeUInt16LE(x, k * 2));
    const pad = Buffer.alloc((4 - m.bin.length % 4) % 4), tail = Buffer.alloc((4 - B.length % 4) % 4);
    m.g.bufferViews.push({ buffer: 0, byteOffset: m.bin.length + pad.length, byteLength: B.length, target: 34963, name: 'BufferViewIndexU16' });
    m.bin = Buffer.concat([m.bin, pad, B, tail]); m.g.buffers[0].byteLength = m.bin.length;
    a.bufferView = m.g.bufferViews.length - 1; a.byteOffset = 0; a.count = all.length; ex.PrimitiveCount = all.length / 3;
    dirty = true; console.log(`${f}  ${wing}: oval closed, ${good.length} triangles, ${(size * 1e4).toFixed(0)} cm2`);
  }
  if (dirty) { (m.g.extras = m.g.extras || {}).t154_tipoval = 1; jobs.push(m); }
}

// ---- 2. interior: no copies of the lamp glasses
const inn = files.filter((f) => /^x\d_.*_interior\.gltf$/i.test(f)).sort(); if (!inn.length || !/^x0_/.test(inn[0])) die('no x0 interior model');
for (const f of inn) {
  const m = new Model(f), P = m.pose(0.5); let dirty = false;             // 0.5 = straight wing here
  for (const name of ['glass_m000', 'glass_m001']) {
    const i = m.node(name); if (i < 0) { if (f === inn[0]) die(`${f}: ${name} missing`); continue; }
    if (m.N[i].mesh === undefined) { console.log(`${f}  ${name}: already taken out`); continue; }
    if (m.flexed(i) !== 2) die(`${f}: ${name} hangs on ${m.flexed(i)} flex joints`);
    const c = mean(m.verts(i, P)), d = Math.min(...glassAt.map((x) => dist(x, c))); if (d > 0.01) die(`${f}: ${name} is ${d.toFixed(3)} m from the exterior lamp glass`);
    delete m.N[i].mesh; dirty = true; console.log(`${f}  ${name}: copy taken out (${(d * 1000).toFixed(1)} mm from the exterior glass at zero flex)`);
  }
  m.N.forEach((n, i) => {
    if (n.mesh === undefined) return;
    const W = m.world(i, {});
    for (const p of m.g.meshes[n.mesh].primitives) {
      const ex = (p.extras && p.extras.ASOBO_primitive) || {}, a = m.g.accessors[p.indices], V = m.acc(p.attributes.POSITION).map((v) => W[0][0] * v[0] + W[0][1] * v[1] + W[0][2] * v[2] + W[0][3]);
      if (!V.some((x) => Math.abs(x) > 15)) continue;
      const I = m.acc(p.indices), s = ex.StartIndex || 0, b = ex.BaseVertexIndex || 0, c = (ex.PrimitiveCount || I.length / 3) * 3, far = []; let keep = -1;
      for (let k = s; k < s + c; k += 3) { const x = [0, 1, 2].map((j) => Math.abs(V[I[k + j] + b])), nf = x.filter((y) => y > 15).length;
        if (nf === 3) far.push(k); else if (nf) die(`${f}: ${n.name} has a triangle from the cabin to the wing tip`); else if (keep < 0) keep = I[k]; }
      if (!far.length) continue;
      const mat = m.g.materials[p.material].name; if (mat !== 'glass_glass' || far.length > 40 || keep < 0) die(`${f}: ${n.name} ${mat} has ${far.length} triangles at the wing tip`);
      const bv = m.g.bufferViews[a.bufferView], sz = { 5123: 2, 5125: 4 }[a.componentType]; if (!sz || bv.byteStride) die(`${f}: ${n.name} index type`);
      const o = (bv.byteOffset || 0) + (a.byteOffset || 0); for (const k of far) for (let j = 0; j < 3; j++) sz === 2 ? m.bin.writeUInt16LE(keep, o + (k + j) * 2) : m.bin.writeUInt32LE(keep, o + (k + j) * 4);
      dirty = m.binDirty = true; console.log(`${f}  ${n.name}: ${far.length} lamp glass triangles taken out, ${c / 3 - far.length} window triangles kept`);
    }
  });
  m.N.forEach((n, i) => { if (n.mesh !== undefined && m.flexed(i)) die(`${f}: ${n.name} still hangs on a wing flex joint`); });
  if (dirty) { (m.g.extras = m.g.extras || {}).t154_tipglass = 1; m.noBin = !m.binDirty; jobs.push(m); }
}

// ---- 3. write (new file, then rename) and keep layout.json sizes right
if (!jobs.length) { console.log('nothing to do'); process.exit(0); }
if (CHECK) { console.log(`--check: ${jobs.length} files would change`); process.exit(1); }
const put = (f, d) => { fs.writeFileSync(f + '.new', d); fs.renameSync(f + '.new', f); }, done = [];
for (const m of jobs) { if (!m.noBin) { put(m.binf, m.bin); done.push(m.binf); } const f = path.join(md, m.f); put(f, JSON.stringify(m.g)); done.push(f); }
const lf = path.join(pkg, 'layout.json');
if (fs.existsSync(lf)) {
  let t = fs.readFileSync(lf, 'utf8');
  for (const f of done) { const rel = path.relative(pkg, f).replace(/\\/g, '/'), re = new RegExp(`("path":\\s*"${rel.replace(/[.*+?^${}()|[\]\\]/g, '\\$&')}",\\s*"size":\\s*)\\d+`, 'i'); if (!re.test(t)) die('layout.json does not list ' + rel + ' (models are written, refresh layout.json)'); t = t.replace(re, `$1${fs.statSync(f).size}`); }
  put(lf, t);
}
console.log(`${done.length} files written`);
