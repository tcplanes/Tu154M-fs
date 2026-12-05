// Offline check for fix_yoke_note.js (read-only):
//  1. the click component exists, its node is a TU154_CLICK (collision) box under the note node, XML block balanced
//  2. ray casts from the captain / FO eyes to points on the note: first hit among pickable (collision-tagged) meshes must be
//     the yoke-note box; also reports the first hit among ALL drawn meshes (occlusion by visible geometry)
//  3. click code run in a small RPN interpreter: slider 8 L:var 0 -> 1 -> 0 (mouse LeftSingle and VR Lock)
//  4. every visibility code that reads L:T154_anim_show_yokes: hidden with show_yokes 0, shown with 1 (other L:vars 0)
// Usage: node tools/check_yoke_note.js [model dir]      exit 0 = all PASS
'use strict';
const fs = require('fs'), path = require('path');
const DIR = process.argv[2] || path.join(__dirname, '..', 'project', 'PackageSources', 'SimObjects', 'Airplanes', 'TU154M_2024', 'common', 'model');
const g = JSON.parse(fs.readFileSync(path.join(DIR, 'x0_TU154M_2024_interior.gltf'), 'utf8'));
const xml = fs.readFileSync(path.join(DIR, 'TU154M_2024_interior.xml'), 'utf8');
const bin = fs.readFileSync(path.join(DIR, g.buffers[0].uri));
const NODE = 'T154N_yoke_note', NOTE = 'ipad_m005', LV = 'L:T154W_sim_cockpit2_switches_custom_slider_on_8';
const EYES = { captain: [0.491, 0.732, 19.383], fo: [-0.491, 0.732, 19.383] };
let fails = 0; const ok = (c, m) => { console.log((c ? 'PASS ' : 'FAIL ') + m); if (!c) fails++; };

// ---- 1. structure
const byName = {}; g.nodes.forEach((n, i) => byName[n.name] = i);
const par = {}; g.nodes.forEach((n, i) => (n.children || []).forEach(c => par[c] = i));
const ni = byName[NODE], note = byName[NOTE];
ok(ni !== undefined && par[ni] === note, `node ${NODE} exists under ${NOTE}`);
const CLK = g.materials.findIndex(m => m.name === 'TU154_CLICK');
ok(ni !== undefined && g.meshes[g.nodes[ni].mesh].primitives.every(p => p.material === CLK), 'box material TU154_CLICK (invisible + Collision)');
const comp = (xml.match(new RegExp(`<Component ID="CLICK_${NODE}" Node="${NODE}">[\\s\\S]*?</Component>`)) || [])[0];
ok(!!comp && (comp.match(/<MouseRect>/g) || []).length === 1 && (comp.match(/<\/MouseRect>/g) || []).length === 1, 'XML component + MouseRect');
ok((xml.match(/<Component\b/g) || []).length === (xml.match(/<\/Component>/g) || []).length, 'XML Component open/close balance');
ok(g.buffers[0].byteLength === bin.length, 'glTF buffer length matches the bin');

// ---- 2. ray casts
const mul = (A, B) => { const C = new Array(16).fill(0); for (let r = 0; r < 4; r++) for (let c = 0; c < 4; c++) for (let k = 0; k < 4; k++) C[c * 4 + r] += A[k * 4 + r] * B[c * 4 + k]; return C; };
function local(n) {
  if (n.matrix) return n.matrix.slice();
  const [x, y, z, w] = n.rotation || [0, 0, 0, 1], [sx, sy, sz] = n.scale || [1, 1, 1], t = n.translation || [0, 0, 0];
  return [(1 - 2 * (y * y + z * z)) * sx, 2 * (x * y + z * w) * sx, 2 * (x * z - y * w) * sx, 0,
    2 * (x * y - z * w) * sy, (1 - 2 * (x * x + z * z)) * sy, 2 * (y * z + x * w) * sy, 0,
    2 * (x * z + y * w) * sz, 2 * (y * z - x * w) * sz, (1 - 2 * (x * x + y * y)) * sz, 0, t[0], t[1], t[2], 1];
}
const W = {};
function world(i) { if (W[i]) return W[i]; const L = local(g.nodes[i]); return (W[i] = par[i] === undefined ? L : mul(world(par[i]), L)); }
const xf = (M, p) => [0, 1, 2].map(r => M[r] * p[0] + M[4 + r] * p[1] + M[8 + r] * p[2] + M[12 + r]);
function acc(i) {
  const a = g.accessors[i], v = g.bufferViews[a.bufferView];
  const n = { SCALAR: 1, VEC2: 2, VEC3: 3, VEC4: 4 }[a.type];
  const cs = a.componentType === 5126 || a.componentType === 5125 ? 4 : a.componentType === 5123 ? 2 : 1;
  const off = (v.byteOffset || 0) + (a.byteOffset || 0), st = v.byteStride || n * cs;
  return { a, f: (k, j) => bin.readFloatLE(off + k * st + j * 4), i: k => cs === 4 ? bin.readUInt32LE(off + k * st) : cs === 2 ? bin.readUInt16LE(off + k * st) : bin.readUInt8(off + k * st) };
}
const isColl = m => { const e = (g.materials[m] || {}).extensions || {}; return !!(e.ASOBO_tags && (e.ASOBO_tags.tags || []).includes('Collision')); };
const isInvis = m => { const e = (g.materials[m] || {}).extensions || {}; return !!(e.ASOBO_material_invisible && e.ASOBO_material_invisible.enabled !== false); };
// world-space triangles per mesh node (+ AABB)
const objs = [];
g.nodes.forEach((n, i) => {
  if (n.mesh === undefined) return;
  const M = world(i);
  for (const p of g.meshes[n.mesh].primitives) {
    if (p.indices === undefined || (p.mode !== undefined && p.mode !== 4)) continue;
    const P = acc(p.attributes.POSITION), I = acc(p.indices);
    const vs = []; for (let k = 0; k < P.a.count; k++) vs.push(xf(M, [P.f(k, 0), P.f(k, 1), P.f(k, 2)]));
    const lo = [1e9, 1e9, 1e9], hi = [-1e9, -1e9, -1e9]; vs.forEach(v => v.forEach((x, j) => { lo[j] = Math.min(lo[j], x); hi[j] = Math.max(hi[j], x); }));
    const ix = []; for (let k = 0; k < I.a.count; k++) ix.push(I.i(k));
    objs.push({ node: n.name, coll: isColl(p.material), invis: isInvis(p.material), vs, ix, lo, hi });
  }
});
function rayBox(o, d, lo, hi, tmax) { let t0 = 0, t1 = tmax; for (let j = 0; j < 3; j++) { const inv = 1 / d[j]; let a = (lo[j] - o[j]) * inv, b = (hi[j] - o[j]) * inv; if (a > b) [a, b] = [b, a]; t0 = Math.max(t0, a); t1 = Math.min(t1, b); if (t0 > t1) return false; } return true; }
function rayTri(o, d, a, b, c) {   // Moller-Trumbore, two-sided
  const e1 = [b[0] - a[0], b[1] - a[1], b[2] - a[2]], e2 = [c[0] - a[0], c[1] - a[1], c[2] - a[2]];
  const p = [d[1] * e2[2] - d[2] * e2[1], d[2] * e2[0] - d[0] * e2[2], d[0] * e2[1] - d[1] * e2[0]];
  const det = e1[0] * p[0] + e1[1] * p[1] + e1[2] * p[2]; if (Math.abs(det) < 1e-12) return -1;
  const s = [o[0] - a[0], o[1] - a[1], o[2] - a[2]], u = (s[0] * p[0] + s[1] * p[1] + s[2] * p[2]) / det; if (u < 0 || u > 1) return -1;
  const q = [s[1] * e1[2] - s[2] * e1[1], s[2] * e1[0] - s[0] * e1[2], s[0] * e1[1] - s[1] * e1[0]];
  const v = (d[0] * q[0] + d[1] * q[1] + d[2] * q[2]) / det; if (v < 0 || u + v > 1) return -1;
  return (e2[0] * q[0] + e2[1] * q[1] + e2[2] * q[2]) / det;
}
function cast(o, target) {
  const d0 = target.map((x, j) => x - o[j]), len = Math.hypot(...d0), d = d0.map(x => x / len);
  let coll = { t: 1e9, n: null }, vis = { t: 1e9, n: null };
  for (const ob of objs) {
    if (!rayBox(o, d, ob.lo, ob.hi, len + 0.05)) continue;
    for (let k = 0; k + 2 < ob.ix.length; k += 3) {
      const t = rayTri(o, d, ob.vs[ob.ix[k]], ob.vs[ob.ix[k + 1]], ob.vs[ob.ix[k + 2]]);
      if (t <= 1e-4) continue;
      if (ob.coll && t < coll.t) coll = { t, n: ob.node };
      if (!ob.invis && t < vis.t) vis = { t, n: ob.node };
    }
  }
  return { coll, vis };
}
const noteObj = objs.find(o => o.node === NOTE);
const samples = [];
for (let k = 0; k + 2 < noteObj.ix.length; k += 3 * 6) {   // every 6th triangle centroid
  const [a, b, c] = [0, 1, 2].map(q => noteObj.vs[noteObj.ix[k + q]]);
  samples.push([0, 1, 2].map(j => (a[j] + b[j] + c[j]) / 3));
}
// criterion: every ray on which the note is the first DRAWN surface (the part of the note the pilot can see) picks the box;
// eyes: the default eyepoint and the same eye leaning 10 cm (left / up / forward)
const LEANS = [[0, 0, 0], [0.1, 0, 0], [0, 0.1, 0], [0, 0, 0.1]];
for (const [who, eye0] of Object.entries(EYES)) for (const ln of LEANS) {
  const eye = eye0.map((x, j) => x + (who === 'fo' && j === 0 ? -ln[j] : ln[j]));
  let seen = 0, hit = 0, all = 0; const others = {}, occl = {};
  for (const s of samples) {
    const r = cast(eye, s);
    if (r.coll.n === NODE) all++;
    if (r.vis.n !== NOTE) { occl[r.vis.n] = (occl[r.vis.n] || 0) + 1; continue; }
    seen++;
    if (r.coll.n === NODE) hit++; else others[r.coll.n] = (others[r.coll.n] || 0) + 1;
  }
  const tag = `${who} eye${ln.some(x => x) ? ' lean ' + JSON.stringify(ln) : ''}`;
  const oc = Object.keys(occl).length ? `; note hidden behind drawn geometry on ${samples.length - seen} rays ${JSON.stringify(occl)}` : '';
  ok(seen > 0 && hit === seen, `${tag}: ${hit}/${seen} rays to the visible note pick the box (all rays: ${all}/${samples.length})` +
    (Object.keys(others).length ? ' other zones: ' + JSON.stringify(others) : '') + oc);
}

// ---- RPN (subset used by the converter / tools)
function rpn(code, L, ev) {
  const t = code.replace(/&gt;/g, '>').replace(/&lt;/g, '<').replace(/&amp;/g, '&').match(/\([^)]*\)|'[^']*'|\S+/g);
  const st = [], R = {}, out = {};
  let i = 0;
  function skip() { let d = 1; while (i < t.length && d) { const x = t[i++]; if (x.endsWith('{')) d++; else if (x === '}') d--; } }
  function run(stopAtClose) {
    while (i < t.length) {
      const x = t[i++];
      if (x === '}') { if (t[i] === 'els{') { i++; skip(); } return; }
      if (x === 'quit') { i = t.length; return; }
      if (x === 'if{') { if (st.pop()) run(true); else { skip(); if (t[i] === 'els{') { i++; run(true); } } continue; }
      if (/^\(>L:/.test(x)) { out[x.slice(2, x.indexOf(',')).trim()] = st.pop(); continue; }
      if (/^\(L:/.test(x)) { st.push(L[x.slice(1, x.indexOf(',')).trim()] || 0); continue; }
      if (x === '(M:Event)') { st.push(ev); continue; }
      if (/^'.*'$/.test(x)) { st.push(x.slice(1, -1)); continue; }
      if (x === 'scmi') { const b = st.pop(), a = st.pop(); st.push(a === b ? 0 : 1); continue; }
      let m;
      if ((m = x.match(/^sp(\d)$/))) { R[m[1]] = st.pop(); continue; }
      if ((m = x.match(/^l(\d)$/))) { st.push(R[m[1]] || 0); continue; }
      const bin2 = { '+': (a, b) => a + b, '-': (a, b) => a - b, '*': (a, b) => a * b, '/': (a, b) => a / b, '==': (a, b) => +(a === b), '!=': (a, b) => +(a !== b),
        '>': (a, b) => +(a > b), '<': (a, b) => +(a < b), '>=': (a, b) => +(a >= b), '<=': (a, b) => +(a <= b), and: (a, b) => +(a && b), or: (a, b) => +(a || b),
        '&&': (a, b) => +(a && b), '||': (a, b) => +(a || b), max: Math.max, min: Math.min };
      if (bin2[x]) { const b = st.pop(), a = st.pop(); st.push(bin2[x](a, b)); continue; }
      if (x === 'not' || x === '!') { st.push(+!st.pop()); continue; }
      if (!isNaN(+x)) { st.push(+x); continue; }
      throw new Error('rpn: unknown token ' + x);
    }
  }
  run(false);
  return { top: st[st.length - 1], out };
}

// ---- 3. click code
const codeOf = tag => (comp.match(new RegExp(`<${tag}>([\\s\\S]*?)</${tag}>`, 'g')) || []).map(s => s.replace(/<\/?\w+>/g, ''));
const cbs = (comp.match(/<IMDefault>(\(M:Event\)[\s\S]*?)<\/IMDefault>/) || [])[1], cbd = (comp.match(/<IMDrag>(\(M:Event\)[\s\S]*?)<\/IMDrag>/) || [])[1];
void codeOf;
const k = LV;
let s1 = rpn(cbs, { [k]: 0 }, 'LeftSingle').out[k], s2 = rpn(cbs, { [k]: 1 }, 'LeftSingle').out[k];
ok(s1 === 1 && s2 === 0, `mouse click toggles ${k}: 0 -> ${s1}, 1 -> ${s2}`);
s1 = rpn(cbd, { [k]: 0 }, 'Lock').out[k]; s2 = rpn(cbd, { [k]: 1 }, 'Lock').out[k];
ok(s1 === 1 && s2 === 0, `VR / lock click toggles: 0 -> ${s1}, 1 -> ${s2}`);
ok(rpn(cbs, { [k]: 0 }, 'LeftRelease').out[k] === undefined, 'release writes nothing');

// ---- 4. yoke visibility
const vis = [...xml.matchAll(/<Component ID="(VIS_[^"]+)" Node="([^"]+)">\s*<UseTemplate Name="ASOBO_GT_Visibility_Code">\s*<VISIBILITY_CODE>([\s\S]*?)<\/VISIBILITY_CODE>/g)].filter(m => m[3].includes('T154_anim_show_yokes'));
let good = 0; const bad = [];
for (const m of vis) {
  const v0 = rpn(m[3], { 'L:T154_anim_show_yokes': 0 }).top, v1 = rpn(m[3], { 'L:T154_anim_show_yokes': 1 }).top;
  if (v0 === 0 && v1 === 1) good++; else bad.push(`${m[2]}: ${v0}/${v1}`);
}
ok(vis.length > 0 && !bad.length, `yoke visibility codes: ${good}/${vis.length} hidden at show_yokes 0, shown at 1${bad.length ? ' bad: ' + bad.join(', ') : ''}`);
// native chain (text check): ext_anim show_yokes = 1 - slider 8, contract row slider 8 kind=sim rw w
const ROOT = path.join(__dirname, '..');
const extAnim = fs.readFileSync(path.join(ROOT, 'native/src/sys/anim/ext_anim.cpp'), 'utf8');
ok(/set\(D_anim_show_yokes, 1 - sim\(SLIDER, 8\)\)/.test(extAnim), 'native ext_anim: show_yokes = 1 - slider 8');
const lvgen = fs.readFileSync(path.join(ROOT, 'native/src/gen/lvars.gen.cpp'), 'utf8');
ok(lvgen.includes('{LV_SIM, 0|LV_W, "sim/cockpit2/switches/custom_slider_on", 8, "T154W_sim_cockpit2_switches_custom_slider_on_8"'), 'native L:var table adopts T154W_..._slider_on_8 (sim write)');
console.log(fails ? `check_yoke_note: ${fails} FAIL` : 'check_yoke_note: all PASS');
process.exit(fails ? 1 : 0);
