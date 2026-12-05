// COORD post-pass (02/12 user test 2: "you can open the guards but not close them and not switch the switch behind the
// cover"; host_clicks.txt: after cap=1 no click reached the cap or the switch). The click proxy of a guard cover
// (tu154_cockpit_aXXXX -> mNNN_clk) has its OWN rotation track, converted from the X-Plane manipulator object with a
// different keyframe table than the visible cover (cockpit_*_aYYYY): both are at the same angle with the cover shut, but
// open the visible cover is at about -75 deg and the proxy at -120 deg -> the open cover has no click area where it is
// drawn, and the misplaced proxy sits elsewhere.
// Fix: for every guard of switch_anim_list.lua whose cover animation drives a visible node and a proxy node, both about
// the same single axis, the proxy track is rebuilt from the visible track: angle_p(t) = angle_v(t) - angle_v(tc) +
// angle_p(tc), tc = time of the shut cover (cap 0) from the ANIM_CODE mapping. New output accessors are appended to the bin.
// Usage: node tools/fix_guard_proxy_anim.js <model dir> [switch_anim_list.lua]   (idempotent: marks rebuilt samplers)
const fs = require('fs'), path = require('path');
const dir = process.argv[2];
const LIST = process.argv[3] || 'C:/Program Files (x86)/Steam/steamapps/common/X-Plane 12/Aircraft$1Tu154M/plugins/sasl/data/modules/Custom Module/switch_anim_list.lua';
const GF = path.join(dir, 'x0_TU154M_2024_interior.gltf');
const XF = path.join(dir, 'TU154M_2024_interior.xml');
const g = JSON.parse(fs.readFileSync(GF, 'utf8'));
const xml = fs.readFileSync(XF, 'utf8');
const binPath = path.join(dir, g.buffers[0].uri);
let bin = fs.readFileSync(binPath);
const FPS = 24;

function readAcc(i) {
  const a = g.accessors[i], v = g.bufferViews[a.bufferView];
  const n = { SCALAR: 1, VEC2: 2, VEC3: 3, VEC4: 4 }[a.type];
  const off = (v.byteOffset || 0) + (a.byteOffset || 0), stride = v.byteStride || n * 4;
  const out = [];
  for (let k = 0; k < a.count; k++) { const r = []; for (let j = 0; j < n; j++) r.push(bin.readFloatLE(off + k * stride + j * 4)); out.push(r); }
  return out;
}
const chunks = [];
let binLen = bin.length;
function addAcc(rows, type) {
  const n = rows[0].length, buf = Buffer.alloc(rows.length * n * 4);
  rows.forEach((r, k) => r.forEach((x, j) => buf.writeFloatLE(x, (k * n + j) * 4)));
  const pad = (4 - (binLen % 4)) % 4;
  if (pad) { chunks.push(Buffer.alloc(pad)); binLen += pad; }
  g.bufferViews.push({ buffer: 0, byteOffset: binLen, byteLength: buf.length });
  chunks.push(buf); binLen += buf.length;
  const mn = [], mx = [];
  for (let j = 0; j < n; j++) { mn.push(Math.min(...rows.map(r => r[j]))); mx.push(Math.max(...rows.map(r => r[j]))); }
  g.accessors.push({ bufferView: g.bufferViews.length - 1, componentType: 5126, count: rows.length, type, min: mn, max: mx });
  return g.accessors.length - 1;
}
// quaternion about a single principal axis -> (axis index, angle); null if not single-axis
function axisOf(rows) {
  const s = [0, 0, 0];
  for (const q of rows) for (let j = 0; j < 3; j++) s[j] += Math.abs(q[j]);
  const ax = s.indexOf(Math.max(...s));
  for (const q of rows) for (let j = 0; j < 3; j++) if (j !== ax && Math.abs(q[j]) > 1e-3) return -1;
  return ax;
}
function angles(rows, ax) {   // unwrapped
  const out = []; let prev = null;
  for (const q of rows) {
    let a = 2 * Math.atan2(q[ax], q[3]);
    if (prev !== null) { while (a - prev > Math.PI) a -= 2 * Math.PI; while (a - prev < -Math.PI) a += 2 * Math.PI; }
    out.push(a); prev = a;
  }
  return out;
}
function sample(ts, as, t) {
  if (t <= ts[0]) return as[0];
  for (let k = 1; k < ts.length; k++) if (t <= ts[k]) { const f = (t - ts[k - 1]) / (ts[k] - ts[k - 1]); return as[k - 1] + (as[k] - as[k - 1]) * f; }
  return as[as.length - 1];
}
const lua = fs.readFileSync(LIST, 'utf8');
let fixed = 0; const skip = [];
for (const m of lua.matchAll(/\{ cap = "([^"]+)", sw = "([^"]+)"/g)) {
  const cap = m[1];
  // glTF animation name: the ANIM_NAME of the ANIM_CODE that reads L:T154X_swanim_<cap> (long names are shortened + hashed)
  const lvn = 'T154X_swanim_' + cap.replace(/\//g, '_');
  const nm = xml.match(new RegExp('<ANIM_NAME>([^<]+)</ANIM_NAME>\\s*<ANIM_CODE>\\(L:' + lvn + ', number\\)'));
  const an = nm ? nm[1] : 'XP_swanim_' + cap.replace(/\//g, '_');
  const anim = (g.animations || []).find(a => a.name === an);
  if (!anim) { skip.push(cap + ' (no anim)'); continue; }
  const rot = anim.channels.filter(c => c.target.path === 'rotation');
  const vis = rot.find(c => !g.nodes[c.target.node].name.startsWith('tu154_cockpit_'));
  const prx = rot.filter(c => g.nodes[c.target.node].name.startsWith('tu154_cockpit_a'));
  if (!vis || !prx.length) { skip.push(cap + ' (no visible/proxy pair)'); continue; }
  // closed time from the ANIM_CODE: (L:...swanim_<cap>) A - B / 100 * ... -> frame = (0 - A) / B * 100
  const lv = 'T154X_swanim_' + cap.replace(/\//g, '_');
  const re = new RegExp('<ANIM_CODE>\\(L:' + lv + ', number\\) (-?[\\d.]+) - ([\\d.]+) / 100 \\*');
  const am = xml.match(re);
  if (!am) { skip.push(cap + ' (no ANIM_CODE)'); continue; }
  const tc = (0 - parseFloat(am[1])) / parseFloat(am[2]) * 100 / FPS;
  const vs = anim.samplers[vis.sampler];
  const vt = readAcc(vs.input).map(r => r[0]), vq = readAcc(vs.output);
  const vax = axisOf(vq);
  if (vax < 0) { skip.push(cap + ' (visible not single-axis)'); continue; }
  const va = angles(vq, vax), vc = sample(vt, va, tc);
  for (const pc of prx) {
    const ps = anim.samplers[pc.sampler];
    if (ps.extras && ps.extras.t154_guard_fix) continue;
    const pt = readAcc(ps.input).map(r => r[0]), pq = readAcc(ps.output);
    const pax = axisOf(pq);
    if (pax !== vax) { skip.push(cap + ' (proxy axis differs)'); continue; }
    const pa = angles(pq, pax), pcA = sample(pt, pa, tc);
    const outRows = va.map(a => { const b = a - vc + pcA; const q = [0, 0, 0, Math.cos(b / 2)]; q[pax] = Math.sin(b / 2); return q; });
    anim.samplers.push({ input: vs.input, output: addAcc(outRows, 'VEC4'), interpolation: vs.interpolation || 'LINEAR', extras: { t154_guard_fix: 1 } });
    pc.sampler = anim.samplers.length - 1;
    // keep the original sampler marked too, so a rerun skips this channel
    ps.extras = Object.assign({}, ps.extras, { t154_guard_fix_orig: 1 });
    fixed++;
  }
}
// rerun guard: channels already pointing at a fixed sampler are skipped above via the sampler extras
if (chunks.length) {
  bin = Buffer.concat([bin, ...chunks]);
  g.buffers[0].byteLength = bin.length;
  fs.writeFileSync(binPath, bin);
}
fs.writeFileSync(GF, JSON.stringify(g));
console.log(`fix_guard_proxy_anim: ${fixed} proxy tracks rebuilt; skipped ${skip.length}${skip.length ? ': ' + skip.slice(0, 12).join(', ') : ''}`);
