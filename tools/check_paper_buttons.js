#!/usr/bin/env node
'use strict';
const fs = require('fs'), path = require('path');
const DIR = process.argv[2], ROOT = path.join(__dirname, '..');
const gf = fs.readdirSync(DIR).find(f => /^x0_.*_interior\.gltf$/.test(f));
const g = JSON.parse(fs.readFileSync(path.join(DIR, gf), 'utf8')), bin = fs.readFileSync(path.join(DIR, g.buffers[0].uri));
const xml = fs.readFileSync(path.join(DIR, fs.readdirSync(DIR).find(f => /_interior\.xml$/i.test(f))), 'utf8');
let fails = 0; const ok = (c, m) => { console.log((c ? 'PASS ' : 'FAIL ') + m); if (!c) fails++; };
const Z = ['prev', 'next', 'remove'], SHEET = 'tu154_cockpit_m1021';
const par = new Map(); g.nodes.forEach((n, i) => (n.children || []).forEach(c => par.set(c, i)));
const mul = (A, B) => { const C = new Array(16).fill(0); for (let r = 0; r < 4; r++) for (let c = 0; c < 4; c++) for (let k = 0; k < 4; k++) C[c * 4 + r] += A[k * 4 + r] * B[c * 4 + k]; return C; };
function local(n) {
  if (n.matrix) return n.matrix;
  const [x, y, z, w] = n.rotation || [0, 0, 0, 1], [a, b, c] = n.scale || [1, 1, 1], t = n.translation || [0, 0, 0];
  return [(1 - 2 * (y * y + z * z)) * a, 2 * (x * y + z * w) * a, 2 * (x * z - y * w) * a, 0, 2 * (x * y - z * w) * b, (1 - 2 * (x * x + z * z)) * b, 2 * (y * z + x * w) * b, 0,
    2 * (x * z + y * w) * c, 2 * (y * z - x * w) * c, (1 - 2 * (x * x + y * y)) * c, 0, t[0], t[1], t[2], 1];
}
for (const i of new Set(g.animations.filter(a => a.name === 'XP_sim_custom_other_navi_seat_move').flatMap(a => a.channels.map(c => c.target.node)))) g.nodes[i].translation = [0.0023, 0.0009, -0.0672];
const W = []; const world = i => W[i] || (W[i] = par.has(i) ? mul(world(par.get(i)), local(g.nodes[i])) : local(g.nodes[i]));
const xf = (M, p) => [0, 1, 2].map(r => M[r] * p[0] + M[4 + r] * p[1] + M[8 + r] * p[2] + M[12 + r]);
function rd(i) {
  const a = g.accessors[i], v = g.bufferViews[a.bufferView], n = { SCALAR: 1, VEC2: 2, VEC3: 3, VEC4: 4 }[a.type], cs = { 5126: 4, 5125: 4, 5123: 2, 5122: 2 }[a.componentType] || 1;
  const o = (v.byteOffset || 0) + (a.byteOffset || 0), st = v.byteStride || n * cs, out = [];
  for (let k = 0; k < a.count; k++) { const q = o + k * st; out.push(a.componentType === 5126 ? Array.from({ length: n }, (_, j) => bin.readFloatLE(q + j * 4)) : cs === 4 ? bin.readUInt32LE(q) : cs === 2 ? bin.readUInt16LE(q) : bin[q]); }
  return out;
}
const tag = (m, k) => { const e = (g.materials[m] || {}).extensions || {}; return k === 'c' ? !!(e.ASOBO_tags && (e.ASOBO_tags.tags || []).includes('Collision')) : !!e.ASOBO_material_invisible; };

ok(g.buffers[0].byteLength === bin.length && g.bufferViews.every(v => (v.byteOffset || 0) + v.byteLength <= bin.length), 'buffer length / views inside the bin');
{ const s = g.bufferViews.map(v => [v.byteOffset || 0, (v.byteOffset || 0) + v.byteLength]).sort((a, b) => a[0] - b[0]); ok(s.every((v, i) => !i || v[0] >= s[i - 1][1]), 'buffer views do not overlap'); }
const comps = new Map();
for (const m of xml.matchAll(/<Component ID="([^"]*)" Node="([^"]*)">([\s\S]*?)<\/Component>/g)) { if (!comps.has(m[2])) comps.set(m[2], ''); comps.set(m[2], comps.get(m[2]) + m[3]); }
const sheetVis = (comps.get(SHEET).match(/<VISIBILITY_CODE>[\s\S]*?<\/VISIBILITY_CODE>/) || [])[0];
for (const z of Z) {
  const n = g.nodes.filter(x => x.name === 'T154N_paper_' + z), p = n[0] && g.meshes[n[0].mesh].primitives[0], c = comps.get('T154N_paper_' + z) || '';
  if (!p) { ok(false, z + ' zone missing'); continue; }
  const I = rd(p.indices), P = rd(p.attributes.POSITION), a = g.accessors[p.attributes.POSITION], e = p.extras.ASOBO_primitive;
  ok(n.length === 1 && g.materials[p.material].name === 'TU154_CLICK' && I.length === 12 && e.PrimitiveCount === 4 && (e.VertexCount == null || e.VertexCount === 4) &&
    [0, 1, 2].every(k => a.min[k] === Math.min(...P.map(q => q[k])) && a.max[k] === Math.max(...P.map(q => q[k]))) &&
    (c.match(/<MouseRect>/g) || []).length === 1 && c.includes('T154C_tu154b2_custom_efb_win_kb_' + z) && c.includes(sheetVis), z + ': mesh, counts, min/max, MouseRect, visibility = the sheet\'s');
}
ok(/HIDE_CLICK_tu154_cockpit_m1021"[\s\S]{0,300}?<Code>0<\/Code>/.test(xml), 'page-wide proxy hidden');
const cpp = fs.readFileSync(path.join(ROOT, 'native/src/gfx/efb/apps_kneeboard.cpp'), 'utf8'), gm = fs.readFileSync(path.join(ROOT, 'native/src/gfx/gfx_main.cpp'), 'utf8');
ok(cpp.includes('KB_PW / 2 - (nbuttons() * 120 - 30) / 2.f') && cpp.includes('rrect(bx, y + 1222 * k, 90 * k, 60 * k') && cpp.includes('int nbuttons() { return 3; }') &&
  gm.includes('{"tu154b2/efb_paper", PANEL, 3080, 1700, 1008, 604.8f'), 'button / device rectangles in the sources are those of the tool');
const num = (re, w) => { const m = cpp.match(re); if (!m) { console.error('cannot read ' + w + ' from apps_kneeboard.cpp'); process.exit(2); } return m.slice(1).map(Number); };
const [NB] = num(/int nbuttons\(\) \{ return (\d+); \}/, 'nbuttons'), [STEP, SPACE] = num(/btn_x0\(\) \{ return KB_PW \/ 2 - \(nbuttons\(\) \* (\d+) - (\d+)\) \/ 2\.f; \}/, 'btn_x0');
const [BY, BW, BH] = num(/rrect\(bx, y \+ (\d+) \* k, (\d+) \* k, (\d+) \* k/, 'button rect'), BX = 720 / 2 - (NB * STEP - SPACE) / 2;
console.log(`drawn buttons (device px): x ${[0, 1, 2].map(b => BX + b * STEP).join(' / ')}, y ${BY}, ${BW} x ${BH}`);
const objs = [];
g.nodes.forEach((n, i) => { if (n.mesh == null) return; const M = world(i);
  for (const p of g.meshes[n.mesh].primitives) { if (p.indices == null || (p.mode != null && p.mode !== 4)) continue;
    const V = rd(p.attributes.POSITION).map(q => xf(M, q)), lo = [0, 1, 2].map(j => V.reduce((s, v) => Math.min(s, v[j]), 1e9)), hi = [0, 1, 2].map(j => V.reduce((s, v) => Math.max(s, v[j]), -1e9));
    objs.push({ n: n.name, c: tag(p.material, 'c'), inv: tag(p.material, 'i'), V, I: rd(p.indices), lo, hi }); } });
const sub = (a, b) => a.map((x, i) => x - b[i]), dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2], cr = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
function tri(o, d, a, b, c) { const e1 = sub(b, a), e2 = sub(c, a), p = cr(d, e2), t = dot(e1, p); if (Math.abs(t) < 1e-14) return -1; const s = sub(o, a), u = dot(s, p) / t; if (u < 0 || u > 1) return -1; const q = cr(s, e1), v = dot(d, q) / t; return v < 0 || u + v > 1 ? -1 : dot(e2, q) / t; }
function hits(o, to) { const d = sub(to, o), r = [];
  for (const b of objs) { let t0 = 0, t1 = 1.001; for (let j = 0; j < 3; j++) { let x = (b.lo[j] - o[j]) / d[j], y = (b.hi[j] - o[j]) / d[j]; if (x > y) [x, y] = [y, x]; t0 = Math.max(t0, x - 1e-9); t1 = Math.min(t1, y + 1e-9); } if (t0 > t1) continue;
    let m = 9; for (let k = 0; k < b.I.length; k += 3) { const t = tri(o, d, b.V[b.I[k]], b.V[b.I[k + 1]], b.V[b.I[k + 2]]); if (t > 1e-4 && t < m) m = t; } if (m < 1.0005) r.push({ t: m, b }); }
  return r.sort((x, y) => x.t - y.t); }
const FT = 0.3048, E0 = [63.592, -1.610, 2.400];
const cams = { Captain: [0, 0, 0], 'First Officer': [0.981, 0, 0], Navigator: [0.5, 0, -0.4], 'Flight Engineer': [0.478, 0.028, -1.194], Pedestal: [0.477, -0.13, 0.3], 'Centre Console': [0.477, -0.097, 0.478] };
const cfg = path.join(DIR, '../config/cameras.cfg'), cfg0 = path.join(DIR, '../cameras.cfg'), cf = [cfg, cfg0].find(f => fs.existsSync(f));
if (cf) { const s = fs.readFileSync(cf, 'utf8'); for (const k in cams) { const m = s.match(new RegExp('Title = "' + k + '"[\\s\\S]*?InitialXyz = ([-\\d., ]+)')); if (m) cams[k] = m[1].split(',').map(Number); } }
const S = g.nodes.findIndex(n => n.name === SHEET), sp = rd(g.meshes[g.nodes[S].mesh].primitives[0].attributes.POSITION).map(p => xf(world(S), p));
const sx = Math.max(...sp.map(p => p[0])), sw = sx - Math.min(...sp.map(p => p[0])), sz = Math.max(...sp.map(p => p[2])), sh = sz - Math.min(...sp.map(p => p[2])), sy = sp[0][1];
const dev = (x, y) => [sx - x / 720 * sw, sy, sz - y / 1296 * sh];
const LV = { 'L:T154_anim_show_gns': 4, 'L:T154_efb_win_kb_vis': 1 };
function rpn(code) {
  const t = code.replace(/&gt;/g, '>').replace(/&lt;/g, '<').replace(/&amp;/g, '&').match(/\([^)]*\)|\S+/g) || [], st = [], R = {}; let i = 0, bad = false;
  const skip = () => { let d = 1; while (i < t.length && d) { const x = t[i++]; if (x.endsWith('{')) d++; else if (x === '}') d--; } };
  const F = { '+': (a, b) => a + b, '-': (a, b) => a - b, '*': (a, b) => a * b, '/': (a, b) => a / b, '==': (a, b) => +(a === b), '!=': (a, b) => +(a !== b), '>': (a, b) => +(a > b), '<': (a, b) => +(a < b),
    '>=': (a, b) => +(a >= b), '<=': (a, b) => +(a <= b), and: (a, b) => +(a && b), or: (a, b) => +(a || b), '&&': (a, b) => +(a && b), '||': (a, b) => +(a || b), max: Math.max, min: Math.min };
  while (i < t.length) { const x = t[i++]; let m;
    if (x === '}') { if (t[i] === 'els{') { i++; skip(); } }
    else if (x === 'if{') { if (!st.pop()) { skip(); if (t[i] === 'els{') i++; } }
    else if (/^\(L:/.test(x)) st.push(LV[x.slice(1).split(/[,)]/)[0].trim()] || 0);
    else if ((m = x.match(/^sp(\d)$/))) R[m[1]] = st.pop(); else if ((m = x.match(/^l(\d)$/))) st.push(R[m[1]] || 0);
    else if (F[x]) { const b = st.pop(), a = st.pop(); st.push(F[x](a, b)); } else if (x === 'not' || x === '!') st.push(+!st.pop()); else if (x === 'abs') st.push(Math.abs(st.pop()));
    else if (!isNaN(+x)) st.push(+x); else bad = true; }
  return bad ? null : st.pop();
}
const visMemo = new Map();
function shown(n) { if (!visMemo.has(n)) visMemo.set(n, ![...(comps.get(n) || '').matchAll(/<VISIBILITY_CODE>([\s\S]*?)<\/VISIBILITY_CODE>|<Visibility>[\s\S]*?<Code>([\s\S]*?)<\/Code>/g)].some(m => rpn(m[1] || m[2]) === 0)); return visMemo.get(n); }
const live = n => { const c = comps.get(n) || ''; return /<MouseRect>/.test(c) && !/<Disabled>True/.test(c) && !/<Code>0<\/Code>|<VISIBILITY_CODE>0<\/VISIBILITY_CODE>/.test(c); };
const pick = objs.filter(b => shown(b.n)); objs.length = 0; objs.push(...pick);
const ALL = []; for (const fx of [0.02, 0.5, 0.98]) for (const fy of [0.02, 0.5, 0.98]) ALL.push([fx, fy]);
function shoot(eye, b, st, rays = ALL) {
  for (const [fx, fy] of rays) {
    const h = hits(eye, dev(BX + STEP * b + BW * fx, BY + BH * fy)), zn = 'T154N_paper_' + Z[b], z = h.find(x => x.b.n === zn), zt = z ? z.t : 1;
    const dr = h.filter(x => !x.b.inv && x.b.n !== SHEET && x.t < zt - 1e-6), first = h.find(x => x.b.c && live(x.b.n));
    for (const x of h) if (x.b.c && !live(x.b.n) && x.t < zt - 1e-6) st.inert[x.b.n] = (st.inert[x.b.n] || 0) + 1;
    for (const x of dr) st.drawn[x.b.n] = (st.drawn[x.b.n] || 0) + 1;
    if (first && first.b.n === zn) st.hit++; else if (dr.length) st.hidden++; else { st.miss++; const k = first ? first.b.n : '-'; st.wrong[k] = (st.wrong[k] || 0) + 1; }
  }
}
console.log('eye              button  hit  hidden  miss (of 9)   wrong zone   inert Collision meshes in front   drawn meshes in front');
for (const [who, c] of Object.entries(cams)) {
  const eye = [-(E0[1] * FT + c[0]), E0[2] * FT + c[1], E0[0] * FT + c[2]], nw = () => ({ hit: 0, hidden: 0, miss: 0, wrong: {}, inert: {}, drawn: {} });
  Z.forEach((z, b) => { const s = nw(); shoot(eye, b, s);
    ok(s.miss === 0, `${who.padEnd(16)} ${z.padEnd(7)} ${s.hit}  ${s.hidden}  ${s.miss}   ${JSON.stringify(s.wrong)}   ${JSON.stringify(s.inert)}   ${JSON.stringify(s.drawn)}`); });
  const s = nw(); for (const x of [-0.4, 0, 0.4]) for (const [y, f] of [[0.3, 0], [0, 0.4], [-0.2, -0.2]]) Z.forEach((_, b) => shoot([eye[0] + x, eye[1] + y, eye[2] + f], b, s, [[0.02, 0.02], [0.98, 0.98]]));
  ok(s.miss === 0 && s.hit > 0, `${who.padEnd(16)} leaning (9 eyes, 54 rays): hit ${s.hit}, hidden ${s.hidden}, miss ${s.miss} ${JSON.stringify(s.wrong)}`);
}
console.log(fails ? `${fails} FAILED` : 'ALL PASS'); process.exit(fails ? 1 : 0);
