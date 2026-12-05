// GUARDS post-pass (02/12 night, user test 22:03: "guarded switches cannot be closed or operated"; exe log 9 cap changes,
// 0 switch changes). Ray casts from the crew eyes (scratch natural.js) showed the real cause:
//  - the switch click zones are the X-Plane manipulator QUADS (one flat quad, static): 15..60 % of clicks on the drawn lever
//    hit nothing, and the quad does not cover the lever's other position;
//  - the open cover's zone (its own converted rotation track) hangs in front of the lever: SAU STU open + lever at 0 ->
//    83 % of the clicks on the drawn lever hit the COVER zone (which then shut the cover / flipped the switch).
// Fix (every guard of switch_anim_list.lua that has a drawn cover + drawn lever):
//  GEOMETRY (glTF) - new invisible collision boxes (material TU154_CLICK), the MouseRects move onto them:
//   T154G_<guard>_cov  child of the DRAWN cover's animation node, box fitted to the drawn cover (PCA box, +1 mm): it is
//                      exactly where the cover is drawn, shut or open.
//   T154G_<guard>_sw   static box around the drawn lever / button over ALL its positions (+2.5 mm, >= 8 mm): one target
//                      for both lever positions, never in front of the open cover's drawn shape.
//   T154G_<guard>_p/_m 3-position levers: the same swept box split at the lever's centre position: _p = towards +1, _m = -1.
//   The old zone meshes (tu154_cockpit_mNNN_clk) switch to TU154_HIDDEN (no Collision tag -> not pickable).
//  BEHAVIOUR (XML, regenerated, mouse LeftSingle/LeftRelease == Lock/Unlock in the IMDrag (VR / lock mode) block):
//   cover zone : click toggles the cover (shut -> open, open -> shut). Right click toggles it too.
//   lever zone : cover shut -> the click opens the cover (a crew member lifts the guard first); cover open -> switch acts
//                (2-pos toggle, 3-pos +1/-1 step with return to 0, push button press 1 + release latch -77, spring
//                switch press +-1 / release 0). Right click toggles the cover (shut it from the switch).
//   A press that opened the cover writes nothing to the switch, so its release does nothing either.
//  ANIM: 3-position / spring levers whose L:var is also written -1 lost their -1 position to fix_button_anim's "0 max"
//   clamp; for guard levers it becomes "d -1.5 &gt; *" (keeps -1, still maps the -77 release mark to 0).
// Run LAST, after fix_clicks, fix_hold, fix_button_anim, fix_guards, fix_guard_rclick, fix_guard_proxy_anim, fix_guard_lclick.
// Usage: node tools/fix_guard_zones.js <model dir> [switch_anim_list.lua] [--dry]   (idempotent)
const fs = require('fs'), path = require('path');
const args = process.argv.slice(2).filter(a => !a.startsWith('--'));
const DRY = process.argv.includes('--dry');
const dir = args[0];
const LIST = args[1] || 'C:/Program Files (x86)/Steam/steamapps/common/X-Plane 12/Aircraft$1Tu154M/plugins/sasl/data/modules/Custom Module/switch_anim_list.lua';
const GF = path.join(dir, 'x0_TU154M_2024_interior.gltf'), XF = path.join(dir, 'TU154M_2024_interior.xml');
const g = JSON.parse(fs.readFileSync(GF, 'utf8'));
let xml = fs.readFileSync(XF, 'utf8');
const binPath = path.join(dir, g.buffers[0].uri);
let bin = fs.readFileSync(binPath);
const FPS = 24;
const lvn = d => d.startsWith('tu154b2/custom/') ? 'T154_' + d.slice(15).replace(/\//g, '_') : 'T154X_' + d.replace(/\//g, '_');

// ---------- glTF access ----------
const par = {}; g.nodes.forEach((n, i) => (n.children || []).forEach(c => par[c] = i));
const byName = {}; g.nodes.forEach((n, i) => byName[n.name] = i);
function readAcc(i) {
  const a = g.accessors[i], v = g.bufferViews[a.bufferView];
  const n = { SCALAR: 1, VEC2: 2, VEC3: 3, VEC4: 4 }[a.type];
  const off = (v.byteOffset || 0) + (a.byteOffset || 0), stride = v.byteStride || n * 4;
  const out = [];
  for (let k = 0; k < a.count; k++) { const r = []; for (let j = 0; j < n; j++) r.push(bin.readFloatLE(off + k * stride + j * 4)); out.push(r); }
  return out;
}
const chunks = []; let binLen = bin.length;
function addView(buf, target) {
  const pad = (4 - (binLen % 4)) % 4;
  if (pad) { chunks.push(Buffer.alloc(pad)); binLen += pad; }
  g.bufferViews.push(Object.assign({ buffer: 0, byteOffset: binLen, byteLength: buf.length }, target ? { target } : {}));
  chunks.push(buf); binLen += buf.length;
  return g.bufferViews.length - 1;
}
function addFloatAcc(rows, type, minmax) {
  const n = rows[0].length, buf = Buffer.alloc(rows.length * n * 4);
  rows.forEach((r, k) => r.forEach((x, j) => buf.writeFloatLE(x, (k * n + j) * 4)));
  const acc = { bufferView: addView(buf, 34962), componentType: 5126, count: rows.length, type };
  if (minmax) { acc.min = []; acc.max = []; for (let j = 0; j < n; j++) { acc.min.push(Math.min(...rows.map(r => r[j]))); acc.max.push(Math.max(...rows.map(r => r[j]))); } }
  g.accessors.push(acc); return g.accessors.length - 1;
}
function addIdxAcc(idx) {
  const buf = Buffer.alloc(idx.length * 2); idx.forEach((x, k) => buf.writeUInt16LE(x, k * 2));
  g.accessors.push({ bufferView: addView(buf, 34963), componentType: 5123, count: idx.length, type: 'SCALAR' });
  return g.accessors.length - 1;
}

// ---------- math ----------
const qmat = ([x, y, z, w]) => [1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w), 0, 2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w), 0, 2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y), 0, 0, 0, 0, 1];
function trs(t, r, s) { const m = qmat(r || [0, 0, 0, 1]); const sc = s || [1, 1, 1]; for (let c = 0; c < 3; c++) for (let k = 0; k < 3; k++) m[c * 4 + k] *= sc[c]; const tt = t || [0, 0, 0]; m[12] = tt[0]; m[13] = tt[1]; m[14] = tt[2]; return m; }
function mul(a, b) { const o = new Array(16).fill(0); for (let c = 0; c < 4; c++) for (let r = 0; r < 4; r++) for (let k = 0; k < 4; k++) o[c * 4 + r] += a[k * 4 + r] * b[c * 4 + k]; return o; }
const xf = (m, p) => [m[0] * p[0] + m[4] * p[1] + m[8] * p[2] + m[12], m[1] * p[0] + m[5] * p[1] + m[9] * p[2] + m[13], m[2] * p[0] + m[6] * p[1] + m[10] * p[2] + m[14]];
function inv(m) {   // general 4x4 inverse (column major)
  const a = m, o = new Array(16);
  o[0] = a[5] * a[10] * a[15] - a[5] * a[11] * a[14] - a[9] * a[6] * a[15] + a[9] * a[7] * a[14] + a[13] * a[6] * a[11] - a[13] * a[7] * a[10];
  o[4] = -a[4] * a[10] * a[15] + a[4] * a[11] * a[14] + a[8] * a[6] * a[15] - a[8] * a[7] * a[14] - a[12] * a[6] * a[11] + a[12] * a[7] * a[10];
  o[8] = a[4] * a[9] * a[15] - a[4] * a[11] * a[13] - a[8] * a[5] * a[15] + a[8] * a[7] * a[13] + a[12] * a[5] * a[11] - a[12] * a[7] * a[9];
  o[12] = -a[4] * a[9] * a[14] + a[4] * a[10] * a[13] + a[8] * a[5] * a[14] - a[8] * a[6] * a[13] - a[12] * a[5] * a[10] + a[12] * a[6] * a[9];
  o[1] = -a[1] * a[10] * a[15] + a[1] * a[11] * a[14] + a[9] * a[2] * a[15] - a[9] * a[3] * a[14] - a[13] * a[2] * a[11] + a[13] * a[3] * a[10];
  o[5] = a[0] * a[10] * a[15] - a[0] * a[11] * a[14] - a[8] * a[2] * a[15] + a[8] * a[3] * a[14] + a[12] * a[2] * a[11] - a[12] * a[3] * a[10];
  o[9] = -a[0] * a[9] * a[15] + a[0] * a[11] * a[13] + a[8] * a[1] * a[15] - a[8] * a[3] * a[13] - a[12] * a[1] * a[11] + a[12] * a[3] * a[9];
  o[13] = a[0] * a[9] * a[14] - a[0] * a[10] * a[13] - a[8] * a[1] * a[14] + a[8] * a[2] * a[13] + a[12] * a[1] * a[10] - a[12] * a[2] * a[9];
  o[2] = a[1] * a[6] * a[15] - a[1] * a[7] * a[14] - a[5] * a[2] * a[15] + a[5] * a[3] * a[14] + a[13] * a[2] * a[7] - a[13] * a[3] * a[6];
  o[6] = -a[0] * a[6] * a[15] + a[0] * a[7] * a[14] + a[4] * a[2] * a[15] - a[4] * a[3] * a[14] - a[12] * a[2] * a[7] + a[12] * a[3] * a[6];
  o[10] = a[0] * a[5] * a[15] - a[0] * a[7] * a[13] - a[4] * a[1] * a[15] + a[4] * a[3] * a[13] + a[12] * a[1] * a[7] - a[12] * a[3] * a[5];
  o[14] = -a[0] * a[5] * a[14] + a[0] * a[6] * a[13] + a[4] * a[1] * a[14] - a[4] * a[2] * a[13] - a[12] * a[1] * a[6] + a[12] * a[2] * a[5];
  o[3] = -a[1] * a[6] * a[11] + a[1] * a[7] * a[10] + a[5] * a[2] * a[11] - a[5] * a[3] * a[10] - a[9] * a[2] * a[7] + a[9] * a[3] * a[6];
  o[7] = a[0] * a[6] * a[11] - a[0] * a[7] * a[10] - a[4] * a[2] * a[11] + a[4] * a[3] * a[10] + a[8] * a[2] * a[7] - a[8] * a[3] * a[6];
  o[11] = -a[0] * a[5] * a[11] + a[0] * a[7] * a[9] + a[4] * a[1] * a[11] - a[4] * a[3] * a[9] - a[8] * a[1] * a[7] + a[8] * a[3] * a[5];
  o[15] = a[0] * a[5] * a[10] - a[0] * a[6] * a[9] - a[4] * a[1] * a[10] + a[4] * a[2] * a[9] + a[8] * a[1] * a[6] - a[8] * a[2] * a[5];
  const det = a[0] * o[0] + a[1] * o[4] + a[2] * o[8] + a[3] * o[12];
  return o.map(x => x / det);
}
const sub = (a, b) => a.map((x, i) => x - b[i]), add = (a, b) => a.map((x, i) => x + b[i]), sc = (a, s) => a.map(x => x * s);
const dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
const norm = a => { const l = Math.hypot(...a); return l > 1e-12 ? sc(a, 1 / l) : [1, 0, 0]; };
function slerp(a, b, f) { let d = dot(a, b) + a[3] * b[3]; let bb = b; if (d < 0) bb = b.map(x => -x); const o = a.map((x, i) => x + (bb[i] - x) * f); const l = Math.hypot(...o); return o.map(x => x / l); }
function sampleSampler(s, t) {
  const ts = readAcc(s.input).map(r => r[0]), vs = readAcc(s.output);
  if (t <= ts[0]) return vs[0];
  for (let k = 1; k < ts.length; k++) if (t <= ts[k]) { const f = (t - ts[k - 1]) / (ts[k] - ts[k - 1]); return vs[0].length === 4 ? slerp(vs[k - 1], vs[k], f) : vs[k - 1].map((x, i) => x + (vs[k][i] - x) * f); }
  return vs[vs.length - 1];
}
function world(i, ov) {
  let m = null, k = i;
  while (k !== undefined) {
    const n = g.nodes[k], o = (ov && ov[k]) || {};
    const lm = n.matrix ? n.matrix.slice() : trs(o.translation || n.translation, o.rotation || n.rotation, o.scale || n.scale);
    m = m ? mul(lm, m) : lm; k = par[k];
  }
  return m;
}
function subtreePoints(root, ov, frameInv) {
  const pts = [];
  const walk = k => {
    const n = g.nodes[k];
    if (n.mesh !== undefined && !n.name.startsWith('T154G_')) {
      const m = mul(frameInv, world(k, ov));
      for (const p of g.meshes[n.mesh].primitives) {
        const mat = g.materials[p.material]; if (mat && /CLICK|HIDDEN|INVISIBLE/.test(mat.name)) continue;
        for (const q of readAcc(p.attributes.POSITION)) pts.push(xf(m, q));
      }
    }
    (n.children || []).forEach(walk);
  };
  walk(root); return pts;
}
function readIdx(i) {
  const a = g.accessors[i], v = g.bufferViews[a.bufferView], off = (v.byteOffset || 0) + (a.byteOffset || 0), out = [];
  for (let k = 0; k < a.count; k++) out.push(a.componentType === 5125 ? bin.readUInt32LE(off + k * 4) : a.componentType === 5123 ? bin.readUInt16LE(off + k * 2) : bin.readUInt8(off + k));
  return out;
}
function subtreeTris(root, frameInv) {   // drawn triangles of a subtree in the given frame (rest pose)
  const tris = [];
  const walk = k => {
    const n = g.nodes[k];
    if (n.mesh !== undefined && !n.name.startsWith('T154G_')) {
      const m = mul(frameInv, world(k, {}));
      for (const p of g.meshes[n.mesh].primitives) {
        const mat = g.materials[p.material]; if (mat && /CLICK|HIDDEN|INVISIBLE/.test(mat.name)) continue;
        const P = readAcc(p.attributes.POSITION).map(q => xf(m, q));
        const I = p.indices !== undefined ? readIdx(p.indices) : P.map((_, j) => j);
        for (let j = 0; j + 2 < I.length; j += 3) tris.push([P[I[j]], P[I[j + 1]], P[I[j + 2]]]);
      }
    }
    (n.children || []).forEach(walk);
  };
  walk(root); return tris;
}
function trisMesh(tris) {   // flat, both windings (a click from either side picks it)
  const P = [], N = [], I = [];
  for (const t of tris) {
    const n = norm(cross(sub(t[1], t[0]), sub(t[2], t[0])));
    for (const [q, nn] of [[t, n], [[t[0], t[2], t[1]], sc(n, -1)]]) { const b = P.length; q.forEach(p => { P.push(p); N.push(nn); }); I.push(b, b + 1, b + 2); }
  }
  return { P, N, I };
}
// symmetric 3x3 eigenvectors (Jacobi)
function eig3(A) {
  const a = A.map(r => r.slice()), v = [[1, 0, 0], [0, 1, 0], [0, 0, 1]];
  for (let it = 0; it < 50; it++) {
    let p = 0, q = 1; for (const [i, j] of [[0, 1], [0, 2], [1, 2]]) if (Math.abs(a[i][j]) > Math.abs(a[p][q])) { p = i; q = j; }
    if (Math.abs(a[p][q]) < 1e-14) break;
    const th = 0.5 * Math.atan2(2 * a[p][q], a[q][q] - a[p][p]), c = Math.cos(th), s = Math.sin(th);
    for (let k = 0; k < 3; k++) { const akp = a[k][p], akq = a[k][q]; a[k][p] = c * akp - s * akq; a[k][q] = s * akp + c * akq; }
    for (let k = 0; k < 3; k++) { const apk = a[p][k], aqk = a[q][k]; a[p][k] = c * apk - s * aqk; a[q][k] = s * apk + c * aqk; }
    for (let k = 0; k < 3; k++) { const vkp = v[k][p], vkq = v[k][q]; v[k][p] = c * vkp - s * vkq; v[k][q] = s * vkp + c * vkq; }
  }
  return [0, 1, 2].map(j => ({ val: a[j][j], vec: [v[0][j], v[1][j], v[2][j]] })).sort((x, y) => y.val - x.val);
}
// box = { c, ax:[a1,a2,a3] unit, lo:[..], hi:[..] } (extent along each axis relative to c)
function pcaAxes(pts, first) {
  const c = sc(pts.reduce((s, p) => add(s, p), [0, 0, 0]), 1 / pts.length);
  const C = [[0, 0, 0], [0, 0, 0], [0, 0, 0]];
  for (const p of pts) { const d = sub(p, c); for (let i = 0; i < 3; i++) for (let j = 0; j < 3; j++) C[i][j] += d[i] * d[j]; }
  let ax;
  if (first) {   // first axis forced, the others = PCA in the plane normal to it
    const a1 = norm(first); const e = eig3(C).map(x => x.vec);
    let a2 = e.map(v => sub(v, sc(a1, dot(v, a1)))).sort((x, y) => Math.hypot(...y) - Math.hypot(...x))[0];
    a2 = norm(a2); ax = [a1, a2, cross(a1, a2)];
  } else { const e = eig3(C).map(x => x.vec); ax = [norm(e[0]), norm(e[1])]; ax.push(cross(ax[0], ax[1])); }
  return { c, ax };
}
function fitBox(pts, axes, pad, minHalf) {
  const lo = [1e9, 1e9, 1e9], hi = [-1e9, -1e9, -1e9];
  for (const p of pts) { const d = sub(p, axes.c); for (let j = 0; j < 3; j++) { const s = dot(d, axes.ax[j]); lo[j] = Math.min(lo[j], s); hi[j] = Math.max(hi[j], s); } }
  for (let j = 0; j < 3; j++) {
    lo[j] -= pad; hi[j] += pad;
    const mid = (lo[j] + hi[j]) / 2; if (hi[j] - mid < minHalf) { lo[j] = mid - minHalf; hi[j] = mid + minHalf; }
  }
  return { c: axes.c, ax: axes.ax, lo, hi };
}
function boxCorner(b, sx, sy, sz) { let p = b.c.slice(); for (const [j, s] of [[0, sx], [1, sy], [2, sz]]) p = add(p, sc(b.ax[j], s ? b.hi[j] : b.lo[j])); return p; }
function boxMesh(b) {   // 6 faces x 4 verts, outward CCW
  const P = [], N = [], I = [];
  const ctr = sc(add(boxCorner(b, 0, 0, 0), boxCorner(b, 1, 1, 1)), 0.5);
  for (let j = 0; j < 3; j++) for (const s of [0, 1]) {
    const k1 = (j + 1) % 3, k2 = (j + 2) % 3;
    const q = [];
    for (const [u, v] of [[0, 0], [1, 0], [1, 1], [0, 1]]) { const sel = [0, 0, 0]; sel[j] = s; sel[k1] = u; sel[k2] = v; q.push(boxCorner(b, ...sel)); }
    let n = norm(cross(sub(q[1], q[0]), sub(q[2], q[0])));
    const fc = sc(q.reduce((a, p) => add(a, p), [0, 0, 0]), 0.25);
    if (dot(n, sub(fc, ctr)) < 0) { q.reverse(); n = sc(n, -1); }
    const base = P.length; q.forEach(p => { P.push(p); N.push(n); });
    I.push(base, base + 1, base + 2, base, base + 2, base + 3);
  }
  return { P, N, I };
}

// ---------- materials ----------
const matIdx = n => g.materials.findIndex(m => m.name === n);
const CLK = matIdx('TU154_CLICK');
let HID = matIdx('TU154_HIDDEN');
if (CLK < 0) throw new Error('TU154_CLICK missing - run fix_clicks.js first');
if (HID < 0) { g.materials.push({ name: 'TU154_HIDDEN', extensions: { ASOBO_material_invisible: { enabled: true } } }); HID = g.materials.length - 1; }

// ---------- XML helpers ----------
function animFor(lvar) {
  const re = new RegExp('<ANIM_NAME>([^<]+)</ANIM_NAME>\\s*<ANIM_CODE>\\(L:' + lvar + ', number\\) (?:0 max )?(?:d -1\\.5 &gt; \\* )?(-?[\\d.]+) - ([\\d.]+) / 100 \\*');
  const m = xml.match(re); if (!m) return null;
  const anim = (g.animations || []).find(a => a.name === m[1]); if (!anim) return null;
  return { anim, A: +m[2], B: +m[3], name: m[1], lvar };
}
function animOv(an, v) {
  const ov = {}; if (!an) return ov;
  const t = Math.max(0, Math.min(100, (v - an.A) / an.B * 100)) / FPS;
  for (const c of an.anim.channels) { ov[c.target.node] = ov[c.target.node] || {}; ov[c.target.node][c.target.path] = sampleSampler(an.anim.samplers[c.sampler], t); }
  return ov;
}
const comps = () => [...xml.matchAll(/<Component ID="(CLICK_[^"]+)" Node="([^"]+)">([\s\S]*?)<\/Component>/g)].map(m => ({ id: m[1], node: m[2], body: m[3] }));

// ---------- per-guard plan ----------
const guards = [];
for (const m of fs.readFileSync(LIST, 'utf8').matchAll(/\{ cap = "([^"]+)", sw = "([^"]+)", safe = ([-\d.]+),[^}]*coupled = (true|false) \}/g))
  guards.push({ capD: m[1], swD: m[2], cap: lvn(m[1]), sw: lvn(m[2]), safe: +m[3], coupled: m[4] === 'true' });
// guards outside switch_anim_list.lua (exe sw_panels.cpp guard table): PPN-13 lid over the ABSU / SBK test switches
for (const sw of ['ppn13_absu_test', 'ppn13_sbk_test'])
  guards.push({ capD: 'sim/custom/t154/ppn13_cap', swD: 'sim/custom/t154/' + sw, cap: lvn('sim/custom/t154/ppn13_cap'), sw: lvn('sim/custom/t154/' + sw), safe: 0, coupled: true, key: sw });
// 03/12: pedestal BOOSTERS (BUSTERY) cover over buster_on_1..3. Its old zone (m278_clk) was a static quad from the
// tu154_cockpit.obj cover that xp154 replaces with the cockpit_1_RUS cover: it never followed the drawn cover, so an
// open cover could not be clicked shut. The exe (t154_zmisc.cpp, xp154 zmisc.lua:1090) re-opens it while any booster is OFF.
for (let n = 1; n <= 3; n++)
  guards.push({ capD: 'sim/custom/switchers/console/busters_cap_new', swD: 'tu154b2/custom/switchers/console/buster_on_' + n,
    cap: lvn('sim/custom/switchers/console/busters_cap_new'), sw: lvn('tu154b2/custom/switchers/console/buster_on_' + n), safe: 1, coupled: false,
    key: 'buster_on_' + n, covName: 'BOOSTERS', covNote: ' (shuts only with all 3 boosters ON)', swName: 'booster ' + n });
const report = [], skipped = [], newNodes = new Map();   // name -> {parent, box}
const hiddenOld = new Set();
const allComps = comps();
for (const gd of guards) {
  const capKey = gd.capD.split('/').pop().replace(/_cap(_eng)?$/, ''), key = gd.key || capKey;   // one cover zone per cap
  const ac = animFor('T154X_swanim_' + gd.capD.replace(/\//g, '_'));
  const as = animFor('T154X_swanim_' + gd.swD.replace(/\//g, '_')) || animFor(gd.sw);
  const drawn = an => an ? an.anim.channels.filter(c => !g.nodes[c.target.node].name.startsWith('tu154_cockpit_') && !g.nodes[c.target.node].name.startsWith('T154G_'))
    .map(c => ({ node: c.target.node, path: c.target.path, n: subtreePoints(c.target.node, {}, inv(world(c.target.node, {}))).length })).filter(x => x.n > 0) : [];
  const cv = drawn(ac).sort((a, b) => (b.path === 'rotation') - (a.path === 'rotation') || b.n - a.n)[0];
  const lv = drawn(as).sort((a, b) => b.n - a.n)[0];
  const zones = comps().filter(c => (c.body.includes(`(&gt;L:${gd.sw}, number)`) || c.body.includes(`(&gt;L:${gd.cap}, number)`))
    && !(c.node.startsWith('T154G_') && c.node !== `T154G_${capKey}_cov` && !c.node.startsWith(`T154G_${key}_`)));   // shared cover: not the other switch
  if (!ac || !cv || !as || !lv || !zones.length) { skipped.push(`${key} (${!zones.length ? 'no click zones' : !cv ? 'no drawn cover' : 'no drawn lever'})`); continue; }
  const capNodes = new Set(ac.anim.channels.map(c => c.target.node));
  const underCap = name => { let k = byName[name]; while (k !== undefined) { if (capNodes.has(k)) return true; k = par[k]; } return false; };
  const tip = c => (c.body.match(/<TooltipID>([^<]*)<\/TooltipID>/) || [, ''])[1];
  // classify
  const cls = [];
  for (const c of zones) {
    let kind;
    const mine = c.node.match(/^T154G_.+_(cov|sw|p|m)$/);
    const code = c.body;
    const tog = `(L:${gd.sw}, number) 1 == if{ 0 } els{ 1 } (&gt;L:${gd.sw}, number)`;
    const togm = `(L:${gd.sw}, number) -1 == if{ 0 } els{ -1 } (&gt;L:${gd.sw}, number)`;
    if (mine) kind = { cov: 'cov', sw: c.body.includes('T154G kind=btn') ? 'btn' : 'tog', p: c.body.includes('T154G kind=spr') ? 'spr+' : 'pos+', m: c.body.includes('T154G kind=spr') ? 'spr-' : 'pos-' }[mine[1]];
    else if (underCap(c.node) || /\bcap\b|guard/i.test(tip(c))) kind = 'cov';
    else if (code.includes(togm)) kind = 'pos-';
    else if (code.includes(tog)) kind = 'tog';
    else if (code.includes(`-1 (&gt;L:${gd.sw}, number)`)) kind = 'spr-';
    else if (code.includes(`1 (&gt;L:${gd.sw}, number)`) && code.includes(`-77 (&gt;L:${gd.sw}, number)`)) kind = 'btn';
    else kind = '?';
    cls.push({ c, kind });
  }
  if (cls.some(z => z.kind === 'pos-')) cls.forEach(z => { if (z.kind === 'tog') z.kind = 'pos+'; });
  if (cls.some(z => z.kind === 'spr-')) cls.forEach(z => { if (z.kind === 'btn') z.kind = 'spr+'; });
  const kinds = cls.map(z => z.kind).sort().join(',');
  const okSets = ['cov,tog', 'btn,cov', 'cov,pos+,pos-', 'cov,spr+,spr-'];
  if (!okSets.includes(kinds)) { skipped.push(`${key} (zones ${kinds})`); continue; }
  // name for tooltips
  const swz = cls.find(z => z.kind !== 'cov');
  let name = gd.swName || tip(swz.c).split(/ \(|: | guard:/)[0].trim() || gd.swD.split('/').pop().replace(/_/g, ' ');
  // ---- geometry
  const cvInv = inv(world(cv.node, {}));
  // exact copy of the drawn cover (a box around a hollow cover swallowed the lever behind the open cover)
  newNodes.set(`T154G_${capKey}_cov`, { parent: cv.node, tris: subtreeTris(cv.node, cvInv) });
  // lever / button zone: box around the drawn lever, child of the lever's animation node (moves with the lever; a box
  // swept over both positions of a 60 deg toggle was ~43 mm and covered the neighbouring switches)
  const three = kinds.includes('pos') || kinds.includes('spr');
  const lvPts = subtreePoints(lv.node, {}, inv(world(lv.node, {})));
  if (!three) newNodes.set(`T154G_${key}_sw`, { parent: lv.node, box: fitBox(lvPts, pcaAxes(lvPts), 0.0015, 0.003) });
  else {
    // split along the travel direction (lever frame): the + half steps towards +1, the - half towards -1
    const cen = ps => sc(ps.reduce((s, p) => add(s, p), [0, 0, 0]), 1 / ps.length);
    const wInv0 = inv(world(lv.node, animOv(as, 0)));
    const cw = v => cen(subtreePoints(lv.node, animOv(as, v), wInv0));
    const axes = pcaAxes(lvPts, sub(cw(1), cw(-1)));
    const b = fitBox(lvPts, axes, 0.0015, 0.003);
    const s0 = 0;   // axes.c = lever centroid
    newNodes.set(`T154G_${key}_p`, { parent: lv.node, box: { ...b, lo: [s0, b.lo[1], b.lo[2]], hi: b.hi.slice() } });
    newNodes.set(`T154G_${key}_m`, { parent: lv.node, box: { ...b, lo: b.lo.slice(), hi: [s0, b.hi[1], b.hi[2]] } });
  }
  // ---- behaviour
  const C = `L:${gd.cap}, number`, S = `L:${gd.sw}, number`;
  const capTog = `(${C}) 0.5 &lt; (&gt;${C})`;
  const rclick = `(M:Event) 'RightSingle' scmi 0 == if{ (${C}) 0 == (&gt;${C}) quit } `;   // = fix_guard_rclick.js text (its rerun skips)
  for (const z of cls) {
    const k = z.kind;
    const node = k === 'cov' ? `T154G_${capKey}_cov` : (k === 'pos+' || k === 'spr+') ? `T154G_${key}_p` : (k === 'pos-' || k === 'spr-') ? `T154G_${key}_m` : `T154G_${key}_sw`;
    let flD, flG, codeD, codeG, tt;
    if (k === 'cov') {
      flD = 'LeftSingle+RightSingle'; flG = 'Lock+Unlock';
      codeD = `${rclick}(M:Event) 'LeftSingle' scmi 0 == if{ ${capTog} quit }`;
      codeG = `(M:Event) 'Lock' scmi 0 == if{ ${capTog} quit }`;
      const cn = gd.covName || tip(z.c).split(/ \(| guard:/)[0].replace(/\s*\bcap\b\s*/g, ' ').trim() || name;
      tt = `${cn} guard: click to open / shut${gd.covNote || ''}`;
    } else {
      const act = { tog: `(${S}) 1 == if{ 0 } els{ 1 } (&gt;${S})`, 'pos+': `(${S}) 1 == if{ 0 } els{ 1 } (&gt;${S})`, 'pos-': `(${S}) -1 == if{ 0 } els{ -1 } (&gt;${S})`,
        btn: `1 (&gt;${S})`, 'spr+': `1 (&gt;${S})`, 'spr-': `-1 (&gt;${S})` }[k];
      const rel = { btn: `(${S}) 0 &gt; if{ -77 (&gt;${S}) }`, 'spr+': `(${S}) 0 &gt; if{ -77 (&gt;${S}) }`, 'spr-': `(${S}) 0 &lt; if{ 0 (&gt;${S}) }` }[k];
      const press = ev => `(M:Event) '${ev}' scmi 0 == if{ (${C}) 0.5 &lt; if{ 1 (&gt;${C}) } els{ ${act} } quit }`;
      flD = 'LeftSingle+RightSingle' + (rel ? '+LeftRelease' : ''); flG = 'Lock+Unlock';
      codeD = rclick + press('LeftSingle') + (rel ? ` (M:Event) 'LeftRelease' scmi 0 == if{ ${rel} quit }` : '');
      codeG = press('Lock') + (rel ? ` (M:Event) 'Unlock' scmi 0 == if{ ${rel} quit }` : '');
      const what = { tog: 'click to switch', 'pos+': 'click: to 1 / back to 0', 'pos-': 'click: to -1 / back to 0', btn: 'press', 'spr+': 'hold: +1', 'spr-': 'hold: -1' }[k];
      tt = `${name}: ${what} (guard shut: opens it; right-click: guard)`;
    }
    const mr = `<MouseRect>\n\t\t\t\t<IMCursorsInstances><IMDefault><Cursor>Hand</Cursor></IMDefault><IMDrag><Cursor>Hand</Cursor></IMDrag></IMCursorsInstances>\n` +
      `\t\t\t\t<IMMouseFlagsInstances><IMDefault>${flD}</IMDefault><IMDrag>${flG}</IMDrag></IMMouseFlagsInstances>\n` +
      `\t\t\t\t<IMTooltipsInstances><IMDefault><TooltipID>${tt}</TooltipID></IMDefault></IMTooltipsInstances>\n` +
      `\t\t\t\t<CallbackCode><IMCodeInstances><IMDefault>${codeD}</IMDefault><IMDrag>${codeG}</IMDrag></IMCodeInstances></CallbackCode>\n` +
      `\t\t\t\t<!-- T154G kind=${k.replace(/[+-]/, '')} -->\n\t\t\t</MouseRect>`;
    const oldBlock = `<Component ID="${z.c.id}" Node="${z.c.node}">${z.c.body}</Component>`;
    const newBody = z.c.body.replace(/<MouseRect>[\s\S]*<\/MouseRect>/, mr);
    if (!xml.includes(oldBlock)) throw new Error('component moved: ' + z.c.id);
    xml = xml.replace(oldBlock, () => `<Component ID="${z.c.id}" Node="${node}">${newBody}</Component>`);
    if (!z.c.node.startsWith('T154G_')) hiddenOld.add(z.c.node);
    z.newNode = node;
  }
  // ---- anim: keep the -1 position of 3-position / spring levers (fix_button_anim clamps at 0)
  if (three && as.lvar === gd.sw) {   // levers drawn straight from the clicked L:var (swanim outputs never see -77)
    const re = new RegExp(`<ANIM_CODE>\\(L:${as.lvar}, number\\) (?:0 max )?(?:d -1\\.5 &gt; \\* )?`, 'g');
    xml = xml.replace(re, `<ANIM_CODE>(L:${as.lvar}, number) d -1.5 &gt; * `);
  }
  report.push({ key, coupled: gd.coupled, kinds, zones: cls.map(z => `${z.c.id.replace('CLICK_tu154_cockpit_', '')}:${z.kind}->${z.newNode}`).join(' '), name });
}

// ---------- apply geometry ----------
let made = 0, kept = 0;
const r6 = x => Math.round(x * 1e6) / 1e6;
for (const [name, { parent, box, tris }] of newNodes) {
  const sig = box ? JSON.stringify([box.c, box.ax, box.lo, box.hi].map(a => Array.isArray(a[0]) ? a.map(v => v.map(r6)) : a.map(r6)))
    : "tris:" + tris.length + ":" + tris.flat(2).reduce((h, x) => (h * 31 + Math.round(x * 1e5)) % 1000000007, 7);
  let ni = byName[name];
  if (ni !== undefined && g.nodes[ni].extras && g.nodes[ni].extras.t154_gz === sig && par[ni] === parent) { kept++; continue; }
  const mb = box ? boxMesh(box) : trisMesh(tris);
  const prim = { attributes: { POSITION: addFloatAcc(mb.P, 'VEC3', true), NORMAL: addFloatAcc(mb.N, 'VEC3'), TEXCOORD_0: addFloatAcc(mb.P.map(() => [0, 0]), 'VEC2') }, indices: addIdxAcc(mb.I), material: CLK };
  g.meshes.push({ name, primitives: [prim] });
  if (ni === undefined) {
    g.nodes.push({ name, mesh: g.meshes.length - 1, extensions: { ASOBO_unique_id: { id: 'x0_' + name } }, extras: { t154_gz: sig } });
    ni = g.nodes.length - 1; byName[name] = ni;
  } else {
    g.nodes[ni].mesh = g.meshes.length - 1; g.nodes[ni].extras = { t154_gz: sig };
    if (par[ni] !== undefined) g.nodes[par[ni]].children = g.nodes[par[ni]].children.filter(c => c !== ni);
  }
  (g.nodes[parent].children = g.nodes[parent].children || []).push(ni); par[ni] = parent;
  made++;
}
// old zone meshes -> TU154_HIDDEN (only meshes used by that node alone and drawn with TU154_CLICK)
let hid = 0;
const meshUse = {}; g.nodes.forEach(n => { if (n.mesh !== undefined) meshUse[n.mesh] = (meshUse[n.mesh] || 0) + 1; });
for (const nm of hiddenOld) {
  const n = g.nodes[byName[nm]]; if (!n || n.mesh === undefined || meshUse[n.mesh] !== 1) continue;
  for (const p of g.meshes[n.mesh].primitives) if (p.material === CLK) { p.material = HID; hid++; }
}
console.log(`fix_guard_zones: ${report.length} guards rebuilt, boxes new/changed ${made}, unchanged ${kept}, old zone meshes hidden ${hid}`);
if (skipped.length) console.log('skipped: ' + skipped.join(', '));
try { fs.writeFileSync(path.join(__dirname, "..", "logs", "guard_zones.json"), JSON.stringify(report, null, 1)); } catch (e) {}
if (DRY) { console.log('--dry: nothing written'); process.exit(0); }
if (chunks.length) { bin = Buffer.concat([bin, ...chunks]); g.buffers[0].byteLength = bin.length; fs.writeFileSync(binPath, bin); }
fs.writeFileSync(GF, JSON.stringify(g));
fs.writeFileSync(XF, xml);
