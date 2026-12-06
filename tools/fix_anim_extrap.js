// fix_anim_extrap.js - model post-pass (INST audit 03/12): X-Plane extrapolates OBJ animations past their first / last
// key without limit (only flat end keys clamp). The converter (ckpt/tools/tu/xpbake.py EXTEND_SPANS = 2) baked that
// extrapolation for +-2 key spans only, so every two-key "rate" animation is pinned once its dataref leaves
// [lo - 2*range, hi + 2*range]: e.g. PKP pitch / roll (keys 0..1 = 1.5 deg / 1 deg per unit -> pinned at +-3 deg),
// PNP compass cards, course arrows, RMI / USh needles, KM-5 ... (779 tracks at [-2..3]).
//
// For each ASOBO_GT_Anim_Code whose ANIM_CODE is the converter's plain form
//     (L:NAME, number) A - B / F * 0 max F min        (value range A..A+B -> frames 0..F, time = frame / 24)
// and whose glTF track has a NON-FLAT end segment (= an extrapolated end), the end is re-baked further out:
//   rotation    : the end segment's rotation continued (quaternion power) up to +-540 deg more, keys every <= 30 deg
//   translation : the end segment continued linearly by 10x the track's value range
// then the ANIM_CODE gets the new A / B (frames / length unchanged; ANIM_LAG, if any, scaled to keep its speed).
// Values inside the old range animate exactly as before. Switch anims (swanim/...) are left alone.
// Idempotent: processed animations carry extras.t154_extrap and are skipped on a re-run.
//
//   node tools\fix_anim_extrap.js <model dir> [--dry] [--only <regex on ANIM_NAME>]
// Model dir = ...\TU154M_2024\common\model (x0_TU154M_2024_interior.gltf/.bin + TU154M_2024_interior.xml).
// Run LAST, after the converter and the fix_* click tools (they do not touch animation samplers).
'use strict';
const fs = require('fs'), path = require('path');

const args = process.argv.slice(2);
const dir = args.find(a => !a.startsWith('--') && !/^\^|\$$/.test(a) && fs.existsSync(a));
if (!dir) { console.error('usage: node fix_anim_extrap.js <model dir> [--dry] [--only <regex>]'); process.exit(2); }
const DRY = args.includes('--dry');
const oi = args.indexOf('--only');
const ONLY = oi >= 0 ? new RegExp(args[oi + 1]) : null;
// 04/12 user ("cannot switch this to pos": PNP-right indication selector stuck at AZ-II): multi-position selectors whose
// positions go past the converter's [-2..3] swanim range froze at position 3 (X-Plane extrapolates the rotation).
// These switch anims ARE extended (digit wheels / turn handle are not in the list). 06/12 GitHub #9: ARK hundreds drum
// (1..17) and ones knob (0..9) stopped at 4 / 3 -> added. 06/12 user: MSRP date / flight-number wheels "only scrolled up to 3" -> added.
const SW_EXTEND = /^XP_swanim_tu154b2_custom_switchers_(airbleed_sys_temp_select|console_absu_speed_mode|console_nvu_param_sel|console_nvu_turn_sel|eng_bus115_amp_sel|eng_bus115_volt_sel|eng_bus27_volt_sel|eng_bus36_volt_sel|eng_fire_place_sel|eng_fire_sensor_sel|ovhd_transponder_mode|spu_1_source|ovhd_ark_[12]_(hundr|ones)_(left|right)|eng_msrp_(date|month|year)_(one|ten)|eng_msrp_route_(one|ten|hun))$/;
const ROT_EXT_DEG = 540, ROT_STEP_DEG = 30, TRANS_EXT = 10;

const GLTF = path.join(dir, 'x0_TU154M_2024_interior.gltf'), BIN = path.join(dir, 'x0_TU154M_2024_interior.bin');
const XML = path.join(dir, 'TU154M_2024_interior.xml');
const g = JSON.parse(fs.readFileSync(GLTF, 'utf8'));
let bin = fs.readFileSync(BIN);
let xml = fs.readFileSync(XML, 'utf8');

// ---- XML: anim code table ------------------------------------------------------------------------------------------
const num = s => +s;
const RE_BLOCK = /<UseTemplate Name="ASOBO_GT_Anim_Code">([\s\S]*?)<\/UseTemplate>/g;
const RE_CODE = /^\(([LA]:[A-Za-z0-9_ ]+, [a-z ]+)\) (-?[0-9.eE+-]+) - (-?[0-9.eE+-]+) \/ ([0-9.]+) \* 0 max ([0-9.]+) min$/;
const codes = new Map();   // ANIM_NAME -> {A, B, F}
for (const m of xml.matchAll(RE_BLOCK)) {
  const nm = (m[1].match(/<ANIM_NAME>([^<]*)<\/ANIM_NAME>/) || [])[1];
  const code = (m[1].match(/<ANIM_CODE>([^<]*)<\/ANIM_CODE>/) || [])[1];
  if (!nm || !code) continue;
  const c = code.trim().match(RE_CODE);
  if (!c || c[4] !== c[5]) continue;
  if (codes.has(nm)) { codes.set(nm, null); continue; }   // ambiguous: skip
  codes.set(nm, { A: num(c[2]), B: num(c[3]), F: num(c[4]), lvar: c[1] });
}

// ---- glTF accessor helpers ------------------------------------------------------------------------------------------
const NC = { SCALAR: 1, VEC3: 3, VEC4: 4 };
function readAcc(i) {
  const a = g.accessors[i], bv = g.bufferViews[a.bufferView], n = NC[a.type];
  if (a.componentType !== 5126 || !n) throw new Error('accessor ' + i + ' not float');
  const stride = bv.byteStride || n * 4, off = (bv.byteOffset || 0) + (a.byteOffset || 0), out = [];
  for (let k = 0; k < a.count; k++) { const r = []; for (let j = 0; j < n; j++) r.push(bin.readFloatLE(off + k * stride + j * 4)); out.push(r); }
  return out;
}
const chunks = [];
let binLen = bin.length;
function addAcc(rows, type) {
  const n = NC[type], buf = Buffer.alloc(rows.length * n * 4);
  rows.forEach((r, k) => r.forEach((v, j) => buf.writeFloatLE(v, (k * n + j) * 4)));
  const pad = (4 - (binLen % 4)) % 4;
  if (pad) { chunks.push(Buffer.alloc(pad)); binLen += pad; }
  g.bufferViews.push({ buffer: 0, byteOffset: binLen, byteLength: buf.length });
  chunks.push(buf); binLen += buf.length;
  const acc = { bufferView: g.bufferViews.length - 1, componentType: 5126, count: rows.length, type };
  if (type === 'SCALAR') { acc.min = [Math.min(...rows.map(r => r[0]))]; acc.max = [Math.max(...rows.map(r => r[0]))]; }
  g.accessors.push(acc);
  return g.accessors.length - 1;
}

// ---- quaternion helpers ([x, y, z, w]) -----------------------------------------------------------------------------
const qmul = (a, b) => [a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1], a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0],
  a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3], a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2]];
const qinv = q => { const n = q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]; return [-q[0] / n, -q[1] / n, -q[2] / n, q[3] / n]; };
const qnorm = q => { const n = Math.hypot(...q); return q.map(x => x / n); };
function qangle(d) { d = d[3] < 0 ? d.map(x => -x) : d; return 2 * Math.atan2(Math.hypot(d[0], d[1], d[2]), d[3]); }   // rad, 0..pi
function qpow(d, s) {
  d = d[3] < 0 ? d.map(x => -x) : d;
  const ang = qangle(d), sn = Math.hypot(d[0], d[1], d[2]);
  if (sn < 1e-12) return [0, 0, 0, 1];
  const ax = [d[0] / sn, d[1] / sn, d[2] / sn], h = ang * s / 2;
  return [ax[0] * Math.sin(h), ax[1] * Math.sin(h), ax[2] * Math.sin(h), Math.cos(h)];
}
const qdot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
function slerp(a, b, t) { if (qdot(a, b) < 0) b = b.map(x => -x); return qnorm(qmul(a, qpow(qmul(qinv(a), b), t))); }

// ---- main ----------------------------------------------------------------------------------------------------------
const rep = { matched: 0, done: 0, skipped: {}, list: [] };
const skip = (why) => { rep.skipped[why] = (rep.skipped[why] || 0) + 1; };
const xmlEdits = new Map();   // ANIM_NAME -> {A, B, oldSpan}

for (const an of g.animations) {
  const c = codes.get(an.name);
  if (c === undefined) { skip('no plain code'); continue; }
  if (c === null) { skip('ambiguous code'); continue; }
  if (ONLY && !ONLY.test(an.name)) continue;
  if (an.extras && an.extras.t154_extrap) { skip('already done'); continue; }
  if (/swanim/.test(c.lvar) && !SW_EXTEND.test(an.name)) { skip('switch anim'); continue; }
  rep.matched++;
  const T = c.F / 24;
  const inputs = new Set(an.samplers.map(s => s.input));
  if (inputs.size !== 1) { skip('mixed inputs'); continue; }
  const tin = readAcc([...inputs][0]).map(r => r[0]);
  if (tin.length < 2 || Math.abs(tin[tin.length - 1] - T) > 1e-3 * T || Math.abs(tin[0]) > 1e-3 * T) { skip('time span != code'); continue; }
  if (an.samplers.some(s => (s.interpolation || 'LINEAR') !== 'LINEAR')) { skip('not linear'); continue; }
  const paths = an.channels.map(ch => ch.target.path);
  if (paths.some(p => p !== 'rotation' && p !== 'translation')) { skip('scale/weights channel'); continue; }
  const vals = tin.map(t => c.A + t / T * c.B);
  const v0 = vals[0], vN = vals[vals.length - 1];
  // per sampler: outputs, path, end slopes
  const S = an.samplers.map((s, si) => {
    const p = an.channels.find(ch => ch.sampler === si).target.path;
    const out = readAcc(s.output);
    const n = out.length;
    const seg = (a, b) => p === 'rotation' ? qangle(qmul(qinv(out[a]), out[b])) * 180 / Math.PI
                                         : Math.hypot(...out[b].map((x, j) => x - out[a][j]));
    const loMag = seg(0, 1), hiMag = seg(n - 2, n - 1);
    const loRate = loMag / Math.abs(vals[1] - vals[0]), hiRate = hiMag / Math.abs(vals[n - 1] - vals[n - 2]);
    const flatEps = p === 'rotation' ? 1e-4 : 1e-7;
    return { p, out, lo: loMag > flatEps, hi: hiMag > flatEps, loRate, hiRate };
  });
  if (!S.some(s => s.lo || s.hi)) { skip('flat ends'); continue; }
  if (S.some(s => s.out.length !== vals.length)) { skip('count mismatch'); continue; }
  // extension in value units per end (largest needed by any sampler), number of steps
  let dLo = 0, dHi = 0, nLo = 1, nHi = 1;
  const range = Math.abs(vN - v0);
  for (const s of S) {
    if (s.lo) {
      const d = s.p === 'rotation' ? ROT_EXT_DEG / s.loRate : TRANS_EXT * range;
      dLo = Math.max(dLo, d);
    }
    if (s.hi) {
      const d = s.p === 'rotation' ? ROT_EXT_DEG / s.hiRate : TRANS_EXT * range;
      dHi = Math.max(dHi, d);
    }
  }
  for (const s of S) if (s.p === 'rotation') {
    if (s.lo) nLo = Math.max(nLo, Math.ceil(s.loRate * dLo / ROT_STEP_DEG));
    if (s.hi) nHi = Math.max(nHi, Math.ceil(s.hiRate * dHi / ROT_STEP_DEG));
  }
  if (nLo > 2000 || nHi > 2000) { skip('too many keys'); continue; }
  const dir = Math.sign(vN - v0);   // value direction along time
  const grid = [];
  if (dLo > 0) for (let i = nLo; i >= 1; i--) grid.push({ v: v0 - dir * dLo * i / nLo, end: 'lo' });
  vals.forEach((v, k) => grid.push({ v, k }));
  if (dHi > 0) for (let i = 1; i <= nHi; i++) grid.push({ v: vN + dir * dHi * i / nHi, end: 'hi' });
  const LO = grid[0].v, HI = grid[grid.length - 1].v;
  const newT = grid.map(gp => [(gp.v - LO) / (HI - LO) * T]);
  // outputs
  const newOut = S.map(s => {
    const n = s.out.length, rows = [];
    for (const gp of grid) {
      if (gp.k !== undefined) { rows.push(s.out[gp.k]); continue; }
      const lo = gp.end === 'lo';
      const a = lo ? 0 : n - 2, b = lo ? 1 : n - 1;
      const extOK = lo ? s.lo : s.hi;
      if (!extOK) { rows.push(s.out[lo ? 0 : n - 1]); continue; }   // flat end: X-Plane clamps too
      const t = (gp.v - vals[a]) / (vals[b] - vals[a]);
      if (s.p === 'rotation') rows.push(slerp(s.out[a], s.out[b], t));
      else rows.push(s.out[a].map((x, j) => x + (s.out[b][j] - x) * t));
    }
    if (s.p === 'rotation') for (let i = 1; i < rows.length; i++) if (qdot(rows[i - 1], rows[i]) < 0) rows[i] = rows[i].map(x => -x);
    return rows;
  });
  const vA = Math.min(LO, HI), vB = Math.max(LO, HI);
  rep.list.push(`${an.name}: [${c.A}..${c.A + c.B}] -> [${+vA.toFixed(4)}..${+vB.toFixed(4)}] keys ${vals.length}->${grid.length}`);
  rep.done++;
  if (DRY) continue;
  // the code maps A..A+B -> 0..F along time; keep the time direction: value at t=0 is LO
  const ti = addAcc(newT, 'SCALAR');
  an.samplers.forEach((s, si) => { s.input = ti; s.output = addAcc(newOut[si], S[si].p === 'rotation' ? 'VEC4' : 'VEC3'); });
  an.extras = Object.assign({}, an.extras, { t154_extrap: 1 });
  xmlEdits.set(an.name, { A: LO, B: HI - LO, oldSpan: c.B });
}

// ---- pass 2: shared timelines (03/12 user report: N2 tach needles stuck at ~56 %) ----------------------------------
// One glTF animation per dataref drives every object that animates it. When another object (e.g. the B2 tach in
// cockpit_1_RUS, keyframe table 0..110) widened the timeline, a two-key track (eng_gauges_M rpm_high 0..20 -> 62 deg)
// kept the converter's 2-span extension and then went FLAT, so pass 1 saw "flat ends". If the channel's source OBJ
// animates that dataref only with two-key ANIM_rotate / ANIM_trans (no keyframe table = X-Plane extrapolates without
// limit), the channel gets its own input: its linear line continued over the whole timeline (rotation keys <= 30 deg).
const XPDIR = 'C:/Program Files (x86)/Steam/steamapps/common/X-Plane 12/Aircraft$1Tu154M';
const objCache = {};
function objOps(base) {   // dataref -> {two, kf}
  if (base in objCache) return objCache[base];
  const f = [path.join(XPDIR, base + '.obj'), path.join(XPDIR, 'objects', base + '.obj')].find(p => fs.existsSync(p));
  if (!f) return objCache[base] = null;
  const info = {};
  for (const raw of fs.readFileSync(f, 'latin1').split(/\r?\n/)) {
    const t = raw.trim().split(/\s+/);
    let d = null, kind = null;
    if (t[0] === 'ANIM_rotate' && t.length >= 9) { d = t[8]; kind = 'two'; }
    else if (t[0] === 'ANIM_trans' && t.length >= 10 && t[9] !== 'none') { d = t[9]; kind = 'two'; }
    else if (t[0] === 'ANIM_rotate_begin' && t[4]) { d = t[4]; kind = 'kf'; }
    else if (t[0] === 'ANIM_trans_begin' && t[1]) { d = t[1]; kind = 'kf'; }
    if (d) { const k = d.replace(/[^A-Za-z0-9]/g, '_'); (info[k] = info[k] || { two: 0, kf: 0 })[kind]++; }
  }
  return objCache[base] = info;
}
const rep2 = [];
for (const an of g.animations) {
  const c = codes.get(an.name);
  if (!c || (ONLY && !ONLY.test(an.name)) || /swanim/.test(c.lvar)) continue;   // listed selectors: pass 1 only
  const doneList = (an.extras && an.extras.t154_extrap2) || [];
  const dref = an.name.replace(/^XP_/, '');
  const T = c.F / 24;
  // current code (pass 1 may have widened it in this run)
  const e1 = xmlEdits.get(an.name), A = e1 ? e1.A : c.A, B = e1 ? e1.B : c.B;
  for (const ch of an.channels) {
    if (ch.target.path !== 'rotation' && ch.target.path !== 'translation') continue;
    const nm = g.nodes[ch.target.node].name;
    if (doneList.includes(nm)) continue;
    const info = objOps(nm.replace(/_[am]\d+(_clk)?$/, ''));
    const ops = info && info[dref];
    if (!ops || ops.kf || !ops.two) continue;
    const s = an.samplers[ch.sampler];
    if ((s.interpolation || 'LINEAR') !== 'LINEAR') continue;
    const ti = readAcc(s.input).map(r => r[0]), out = readAcc(s.output), n = out.length;
    const isRot = ch.target.path === 'rotation';
    const vals = ti.map(t => A + t / T * B);
    const mag = (a, b) => isRot ? qangle(qmul(qinv(out[a]), out[b])) * 180 / Math.PI : Math.hypot(...out[b].map((x, j) => x - out[a][j]));
    const flat = (a, b) => mag(a, b) < (isRot ? 1e-4 : 1e-7);
    if (!flat(0, 1) && !flat(n - 2, n - 1)) continue;   // both ends move: pass 1's business
    // reference segment: the largest non-flat segment (a two-key track is one straight line)
    let best = -1, bm = 0;
    for (let k = 0; k < n - 1; k++) { const m = mag(k, k + 1); if (m > bm && Math.abs(vals[k + 1] - vals[k]) > 1e-9) { bm = m; best = k; } }
    if (best < 0) continue;
    const va = vals[best], vb = vals[best + 1], qa = out[best], qb = out[best + 1];
    const rate = bm / Math.abs(vb - va);
    // the existing keys must lie on that line (else it is not a plain two-key track: leave it)
    const at = v => { const t = (v - va) / (vb - va); return isRot ? slerp(qa, qb, t) : qa.map((x, j) => x + (qb[j] - x) * t); };
    let onLine = true, moving = 0;
    for (let k = 0; k < n && onLine; k++) {
      if (k < n - 1 && !flat(k, k + 1)) moving++;
      const p = at(vals[k]);
      if (k > 0 && k < n - 1 && !flat(k - 1, k) && !flat(k, k + 1)) {
        const d = isRot ? qangle(qmul(qinv(p), out[k])) * 180 / Math.PI : Math.hypot(...p.map((x, j) => x - out[k][j]));
        if (d > (isRot ? 0.05 : 1e-4)) onLine = false;
      }
    }
    if (!onLine || !moving) { rep2.push(`  skip ${an.name} ${nm}: not a straight two-key track`); continue; }
    // dense time grid over the whole timeline
    const vmin = Math.min(vals[0], vals[n - 1]), vmax = Math.max(vals[0], vals[n - 1]);
    const steps = isRot ? Math.min(4000, Math.ceil(rate * (vmax - vmin) / ROT_STEP_DEG)) : 1;
    const tset = new Set(ti.map(t => +t.toFixed(6)));
    for (let i = 0; i <= steps; i++) tset.add(+(T * i / steps).toFixed(6));
    const times = [...tset].sort((a, b) => a - b);
    const rows = times.map(t => at(A + t / T * B));
    if (isRot) for (let i = 1; i < rows.length; i++) if (qdot(rows[i - 1], rows[i]) < 0) rows[i] = rows[i].map(x => -x);
    rep2.push(`  ${an.name} ${nm} ${ch.target.path}: ${n} -> ${times.length} keys, ${isRot ? rate.toFixed(3) + ' deg' : rate.toExponential(3) + ' m'}/unit over [${+vmin.toFixed(3)}..${+vmax.toFixed(3)}]`);
    if (DRY) continue;
    s.input = addAcc(times.map(t => [t]), 'SCALAR');
    s.output = addAcc(rows, isRot ? 'VEC4' : 'VEC3');
    an.extras = Object.assign({}, an.extras, { t154_extrap2: doneList.concat([nm]) });
    doneList.push(nm);
    rep.done2 = (rep.done2 || 0) + 1;
  }
}
if (rep2.length) { console.log(`pass 2 (shared timelines): ${rep2.filter(l => !/skip/.test(l)).length} channels` + (DRY ? ' (dry run)' : '')); rep2.forEach(l => console.log(l)); }

// ---- XML rewrite ---------------------------------------------------------------------------------------------------
const fmt = v => String(+v.toPrecision(10));
let nx = 0;
if (!DRY && xmlEdits.size) {
  xml = xml.replace(RE_BLOCK, (blk, body) => {
    const nm = (body.match(/<ANIM_NAME>([^<]*)<\/ANIM_NAME>/) || [])[1];
    const e = nm && xmlEdits.get(nm);
    if (!e) return blk;
    nx++;
    let b = body.replace(/<ANIM_CODE>([^<]*)<\/ANIM_CODE>/, (m0, code) => {
      const c = code.trim().match(RE_CODE);
      return `<ANIM_CODE>(${c[1]}) ${fmt(e.A)} - ${fmt(e.B)} / ${c[4]} * 0 max ${c[5]} min</ANIM_CODE>`;
    });
    b = b.replace(/<ANIM_LAG>([^<]*)<\/ANIM_LAG>/, (m0, lag) => `<ANIM_LAG>${fmt(num(lag) * Math.abs(e.oldSpan / e.B))}</ANIM_LAG>`);
    return '<UseTemplate Name="ASOBO_GT_Anim_Code">' + b + '</UseTemplate>';
  });
}

console.log(`anim codes (plain form): ${[...codes.values()].filter(Boolean).length}, animations matched ${rep.matched}, re-baked ${rep.done}` +
  (DRY ? ' (dry run)' : `, XML codes rewritten ${nx}`));
console.log('skipped:', JSON.stringify(rep.skipped));
if (process.env.T154_VERBOSE || DRY) for (const l of rep.list) console.log('  ' + l);
if (!DRY && (rep.done || rep.done2)) {
  if (nx !== xmlEdits.size) { console.error(`XML rewrite mismatch ${nx} != ${xmlEdits.size}: nothing written`); process.exit(1); }
  const nb = Buffer.concat([bin, ...chunks]);
  g.buffers[0].byteLength = nb.length;
  fs.writeFileSync(BIN, nb);
  fs.writeFileSync(GLTF, JSON.stringify(g));
  fs.writeFileSync(XML, xml);
  console.log(`written: bin ${bin.length} -> ${nb.length} bytes, gltf, xml`);
}
