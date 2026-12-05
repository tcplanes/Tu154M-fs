// Tu-154M MSFS: shared cockpit crew figures (04/12, user: "Avatars should be supported same as in xplane"). Node, idempotent
// post-pass on the interior model.   node tools\port_avatars.js [model dir] [--check]
//
// Own geometry, generated here (nothing third-party): a seated pilot built from elliptic tubes and ellipsoids, one per crew
// seat, parented to the seat's innermost animated node so the figure slides with the seat:
//   seat 0 captain (cockpit_chairs left_seat_pos), 1 first officer (right_seat_pos), 2 navigator (navi_seat_move),
//   3 flight engineer (eng_seat_move, faces the engineer panel on the right wall).
// As the X-Plane shared cockpit figures: 4 looks (moustache / beard x sweater / shirt), 4 skin x 4 hair tones, a painted
// clothing design (64 x 64 tsd1 design, front + back), a name tag above the head and a head that follows the remote pilot's
// view. Tu154M_Systems.exe (bridge/share_link.cpp) drives per seat s:
//   L:T154SC_AV<s>_ON / _LOOK / _SKIN / _HAIR / _TAG / _YAW (deg, -100..100, + = figure's left) / _PITCH (deg, -45..45, + = up)
// Clothing and tag sample the free TU154_PANEL area (2048..3072 x 0..512 px) the exe paints (src/gfx/scr_crew.cpp,
// src/core/crew_av.h): seat s cell (2048 + 256 s, 0, 256, 256) = the design, (2048 + 256 s, 256, 256, 64) = the tag.
// The clothing UVs are the X-Plane canvas projection of the STANDING pose (design column = 2.2 cm across the figure, row =
// 2.31 cm down from 3 rows above the collar to the soles; front col 0 = the figure's right, back col 0 = its left), then
// the figure is bent into the seated pose, so a design looks the same as on the X-Plane figures.
// Idempotent: appended ranges in asset.extras.t154_avatars, XML between <!-- T154_AVATARS begin/end -->.
'use strict';
const fs = require('fs'), path = require('path');

const PKG = path.join(__dirname, '..', 'project', 'PackageSources', 'SimObjects', 'Airplanes', 'TU154M_2024', 'common');
const MODEL = process.argv[2] && !process.argv[2].startsWith('--') ? path.resolve(process.argv[2]) : path.join(PKG, 'model');
const CHECK = process.argv.includes('--check');
const OBJ = process.argv.includes('--obj') ? process.argv[process.argv.indexOf('--obj') + 1] : null;   // debug: dump seat 0 as .obj

// ---- seats (frames of the seat nodes; measured from the cockpit_chairs meshes: cushion top, backrest front) ----------------
const SEATS = [
  { name: 'captain', parent: 'cockpit_chairs_a0035', hip: [0.49, -1.95 + 0.08, 20.90 + 0.12], yaw: 0, tagYaw: -135, fit: [0, -0.10, -0.205] },
  { name: 'first_officer', parent: 'cockpit_chairs_a0001', hip: [-0.51, -1.95 + 0.08, 20.90 + 0.12], yaw: 0, tagYaw: 135, fit: [0, -0.10, -0.205] },
  { name: 'navigator', parent: 'cockpit_chairs_a0084', hip: [0.01, -1.99 + 0.08, 20.34 + 0.12], yaw: 0, tagYaw: 0, fit: [-0.019, -0.10, -0.045] },
  { name: 'engineer', parent: 'cockpit_chairs_a0060', hip: [-0.33 - 0.12, -1.86 + 0.08, 19.68], yaw: -90, tagYaw: 127, fit: [0, 0, 0] },
];
// 04/12 user: "the head should be where I actually am": figures at 92 % and moved by fit (m, chair frame = model frame:
// x left, y up, z forward) so the eyes sit at the cockpit camera eye point (cameras.cfg eyepoint + InitialXyz; measured
// at rest seat animations: captain / FO eyes were 0.20 m high and 0.20 m forward, 0.18 m in front of the backrest).
// The engineer camera is in the aisle, not on his seat: only scaled. The lean offsets (exe) add to this.
const FIG_SCALE = 0.92;
const SKIN = [[237, 189, 153], [246, 212, 192], [196, 146, 104], [112, 74, 52]];
const HAIR = [[84, 56, 36], [36, 33, 31], [226, 190, 118], [176, 174, 170]];
const AX = 2048, AY = 0, CELL = 256, TAG_Y = 256, TAG_H = 64, TW = 4096, TH = 3096;
const CW = 0.022, RH = 0.0231, TOP = 64 * RH;   // design column width, row height, height of row 0's top edge (standing)

// ---- small vector helpers -------------------------------------------------------------------------------------------------
const rotX = (v, deg) => { const a = deg * Math.PI / 180, c = Math.cos(a), s = Math.sin(a); return [v[0], v[1] * c - v[2] * s, v[1] * s + v[2] * c]; };
const add = (a, b) => [a[0] + b[0], a[1] + b[1], a[2] + b[2]];
const sub = (a, b) => [a[0] - b[0], a[1] - b[1], a[2] - b[2]];
const norm = (v) => { const l = Math.hypot(v[0], v[1], v[2]) || 1; return [v[0] / l, v[1] / l, v[2] / l]; };
const lin = (c) => c.map((x) => Math.pow(x / 255, 2.2));   // sRGB -> linear baseColorFactor

// ---- part builders (standing pose, figure frame: +z forward, +x = the figure's left, y up, floor y = 0) -------------------
// A part = {pos:[], nrm:[], idx:[]}. Tubes run along y with elliptic sections; ellipsoids by latitude / longitude.
function part() { return { pos: [], nrm: [], idx: [] }; }
function tube(P, rings, seg = 18, capTop = true, capBot = true) {
  const base = P.pos.length / 3;
  for (const r of rings) for (let k = 0; k < seg; k++) {
    const a = k / seg * Math.PI * 2, ca = Math.cos(a), sa = Math.sin(a);
    P.pos.push(r.c[0] + r.rx * sa, r.y, r.c[2] + r.rz * ca);
    const n = norm([sa / r.rx, 0, ca / r.rz]); P.nrm.push(...n);
  }
  for (let i = 0; i + 1 < rings.length; i++) for (let k = 0; k < seg; k++) {
    const a = base + i * seg + k, b = base + i * seg + (k + 1) % seg, c = base + (i + 1) * seg + k, d = base + (i + 1) * seg + (k + 1) % seg;
    // rings go downward (y decreasing): keep counter-clockwise seen from outside
    if (rings[i + 1].y < rings[i].y) P.idx.push(a, c, b, b, c, d); else P.idx.push(a, b, c, b, d, c);
  }
  const cap = (r, up) => {
    const ci = P.pos.length / 3; P.pos.push(r.c[0], r.y, r.c[2]); P.nrm.push(0, up ? 1 : -1, 0);
    const ri = P.pos.length / 3;
    for (let k = 0; k < seg; k++) { const a = k / seg * Math.PI * 2; P.pos.push(r.c[0] + r.rx * Math.sin(a), r.y, r.c[2] + r.rz * Math.cos(a)); P.nrm.push(0, up ? 1 : -1, 0); }
    for (let k = 0; k < seg; k++) { const a = ri + k, b = ri + (k + 1) % seg; if (up) P.idx.push(ci, a, b); else P.idx.push(ci, b, a); }
  };
  const top = rings[0].y > rings[rings.length - 1].y ? rings[0] : rings[rings.length - 1];
  const bot = top === rings[0] ? rings[rings.length - 1] : rings[0];
  if (capTop) cap(top, true);
  if (capBot) cap(bot, false);
  return P;
}
// ellipsoid; keep(v_rel) decides per vertex (quads with all four kept are emitted)
function ellipsoid(P, c, r, lat = 14, lon = 20, keep = null) {
  const base = P.pos.length / 3, ok = [];
  for (let i = 0; i <= lat; i++) {
    const th = i / lat * Math.PI, st = Math.sin(th), ct = Math.cos(th);
    for (let k = 0; k <= lon; k++) {
      const ph = k / lon * Math.PI * 2, rel = [r[0] * st * Math.sin(ph), r[1] * ct, r[2] * st * Math.cos(ph)];
      P.pos.push(c[0] + rel[0], c[1] + rel[1], c[2] + rel[2]);
      P.nrm.push(...norm([rel[0] / (r[0] * r[0]), rel[1] / (r[1] * r[1]), rel[2] / (r[2] * r[2])]));
      ok.push(!keep || keep(rel));
    }
  }
  const W = lon + 1;
  for (let i = 0; i < lat; i++) for (let k = 0; k < lon; k++) {
    const a = i * W + k, b = a + 1, cc = a + W, d = cc + 1;
    if (!(ok[a] && ok[b] && ok[cc] && ok[d])) continue;
    P.idx.push(base + a, base + cc, base + b, base + b, base + cc, base + d);
  }
  return P;
}
// a rigid transform of a part's vertices (in place)
function xform(P, f, fn) { for (let i = 0; i < P.pos.length; i += 3) { const v = f([P.pos[i], P.pos[i + 1], P.pos[i + 2]]); P.pos[i] = v[0]; P.pos[i + 1] = v[1]; P.pos[i + 2] = v[2]; const n = fn([P.nrm[i], P.nrm[i + 1], P.nrm[i + 2]]); P.nrm[i] = n[0]; P.nrm[i + 1] = n[1]; P.nrm[i + 2] = n[2]; } return P; }
function merge(...parts) { const M = part(); for (const p of parts) { const o = M.pos.length / 3; M.pos.push(...p.pos); M.nrm.push(...p.nrm); for (const i of p.idx) M.idx.push(i + o); } return M; }

// ---- the figure -------------------------------------------------------------------------------------------------------------
// standing joints
const J = { P: [0, 0.86, 0], N: [0, 1.47, 0], S: 0.27, SY: 1.37, E: 1.07, AX: 0.29, HX: 0.09, HY: 0.86, KY: 0.47 };
const POSE = { torso: -8, upper: -33, fore: -80, thigh: -85, shin: -15 };
function figure() {
  // clothing parts, each with its own rigid seated transform; UVs come from the standing pose (kept in .stand)
  const P = J.P;
  const torsoT = (v) => add(P, rotX(sub(v, P), POSE.torso));
  const torsoN = (n) => rotX(n, POSE.torso);
  const cloth = [];
  const addCloth = (p, f, fn, leg = false) => { p.stand = p.pos.slice(); p.leg = leg; xform(p, f, fn); cloth.push(p); };
  // torso: hips -> shoulders (front = +z)
  addCloth(tube(part(), [
    { y: 1.425, c: [0, 0, -0.005], rx: 0.10, rz: 0.075 }, { y: 1.40, c: [0, 0, -0.005], rx: 0.17, rz: 0.095 },
    { y: 1.36, c: [0, 0, 0], rx: 0.215, rz: 0.11 }, { y: 1.28, c: [0, 0, 0.005], rx: 0.205, rz: 0.125 },
    { y: 1.18, c: [0, 0, 0.01], rx: 0.185, rz: 0.125 }, { y: 1.04, c: [0, 0, 0.005], rx: 0.16, rz: 0.11 },
    { y: 0.92, c: [0, 0, 0], rx: 0.17, rz: 0.115 }, { y: 0.80, c: [0, 0, -0.01], rx: 0.165, rz: 0.11 }], 24), torsoT, torsoN);
  for (const sd of [1, -1]) {
    const S = [sd * J.S, J.SY, 0], E = [sd * J.AX, J.E, 0];
    const S2 = torsoT(S), E2 = add(S2, rotX(sub(E, S), POSE.upper));
    // upper arm (shoulder ball included)
    addCloth(merge(ellipsoid(part(), [sd * 0.25, 1.36, 0], [0.065, 0.06, 0.07], 8, 14),
      tube(part(), [{ y: 1.37, c: [sd * 0.283, 0, 0], rx: 0.052, rz: 0.055 }, { y: 1.22, c: [sd * 0.286, 0, 0], rx: 0.048, rz: 0.05 },
        { y: 1.06, c: [sd * J.AX, 0, 0], rx: 0.044, rz: 0.046 }], 14)),
      (v) => add(S2, rotX(sub(v, S), POSE.upper)), (n) => rotX(n, POSE.upper));
    // forearm (elbow ball) down to the cuff
    addCloth(merge(ellipsoid(part(), [sd * J.AX, 1.07, 0], [0.045, 0.045, 0.047], 8, 12),
      tube(part(), [{ y: 1.08, c: [sd * J.AX, 0, 0], rx: 0.043, rz: 0.045 }, { y: 0.83, c: [sd * J.AX, 0, 0], rx: 0.036, rz: 0.037 }], 14)),
      (v) => add(E2, rotX(sub(v, E), POSE.fore)), (n) => rotX(n, POSE.fore));
    // thigh (hip ball) and shin + shoe
    const H = [sd * J.HX, J.HY, 0], K = [sd * J.HX, J.KY, 0], K2 = add(H, rotX(sub(K, H), POSE.thigh));
    addCloth(merge(ellipsoid(part(), [sd * 0.088, 0.84, -0.005], [0.09, 0.07, 0.10], 8, 14),
      tube(part(), [{ y: 0.90, c: [sd * 0.088, 0, 0], rx: 0.088, rz: 0.095 }, { y: 0.66, c: [sd * 0.088, 0, 0.005], rx: 0.075, rz: 0.08 },
        { y: 0.46, c: [sd * 0.088, 0, 0.01], rx: 0.06, rz: 0.064 }], 16)),
      (v) => add(H, rotX(sub(v, H), POSE.thigh)), (n) => rotX(n, POSE.thigh), true);
    addCloth(merge(ellipsoid(part(), [sd * 0.088, 0.47, 0.01], [0.06, 0.06, 0.064], 8, 12),
      tube(part(), [{ y: 0.48, c: [sd * 0.088, 0, 0.01], rx: 0.058, rz: 0.062 }, { y: 0.30, c: [sd * 0.088, 0, -0.005], rx: 0.052, rz: 0.058 },
        { y: 0.12, c: [sd * 0.088, 0, 0], rx: 0.042, rz: 0.045 }], 14),
      ellipsoid(part(), [sd * 0.088, 0.055, 0.06], [0.05, 0.05, 0.13], 8, 14)),
      (v) => add(K2, rotX(sub(v, K), POSE.shin)), (n) => rotX(n, POSE.shin), true);
  }
  // hands (skin): on the forearm transform
  const hands = [];
  for (const sd of [1, -1]) {
    const S = [sd * J.S, J.SY, 0], E = [sd * J.AX, J.E, 0];
    const S2 = torsoT(S), E2 = add(S2, rotX(sub(E, S), POSE.upper));
    const h = ellipsoid(part(), [sd * J.AX, 0.765, 0.008], [0.024, 0.075, 0.046], 8, 12);
    hands.push(xform(h, (v) => add(E2, rotX(sub(v, E), POSE.fore)), (n) => rotX(n, POSE.fore)));
  }
  // head group, relative to the neck pivot N (seated head upright; the yaw / pitch nodes sit at N')
  const N = J.N, N2 = torsoT(N);
  const rel = (p) => xform(p, (v) => sub(v, N), (n) => n);
  const neck = tube(part(), [{ y: 1.52, c: [0, 0, 0.0], rx: 0.05, rz: 0.052 }, { y: 1.36, c: [0, 0, -0.005], rx: 0.056, rz: 0.058 }], 14, false, false);
  const HC = [0, 1.605, 0.012];
  const skinHead = rel(merge(neck, ellipsoid(part(), HC, [0.078, 0.108, 0.095], 16, 22),
    ellipsoid(part(), [0, 1.588, 0.103], [0.015, 0.026, 0.022], 6, 8),                                      // nose
    ellipsoid(part(), [0.077, 1.60, 0.0], [0.013, 0.028, 0.019], 6, 8), ellipsoid(part(), [-0.077, 1.60, 0.0], [0.013, 0.028, 0.019], 6, 8)));
  const eyes = rel(merge(ellipsoid(part(), [0.03, 1.617, 0.084], [0.011, 0.008, 0.007], 6, 8), ellipsoid(part(), [-0.03, 1.617, 0.084], [0.011, 0.008, 0.007], 6, 8),
    ellipsoid(part(), [0.031, 1.636, 0.087], [0.019, 0.004, 0.006], 4, 8), ellipsoid(part(), [-0.031, 1.636, 0.087], [0.019, 0.004, 0.006], 4, 8)));   // brows
  const hair = rel(ellipsoid(part(), [0, 1.613, 0.004], [0.085, 0.113, 0.102], 16, 22, (r) => r[1] > -0.012 + 0.5 * r[2]));
  const mst = rel(ellipsoid(part(), [0, 1.556, 0.093], [0.03, 0.008, 0.013], 6, 10));
  const beard = rel(merge(ellipsoid(part(), HC, [0.082, 0.113, 0.1], 16, 22, (r) => r[1] < -0.03 && r[2] > -0.035 + 0.25 * Math.max(0, -r[1] - 0.06)),
    ellipsoid(part(), [0, 1.556, 0.094], [0.032, 0.009, 0.014], 6, 10)));
  return { cloth, hands: merge(...hands), skinHead, eyes, hair, mst, beard, neckPivot: N2 };
}

// clothing UVs: per triangle the side (front / back) from its standing face normal, then the canvas projection
function clothMesh(parts, seat) {
  const pos = [], nrm = [], uv = [], idx = [];
  for (const p of parts) {
    const map = new Map();
    for (let t = 0; t < p.idx.length; t += 3) {
      const ia = p.idx[t], ib = p.idx[t + 1], ic = p.idx[t + 2];
      const sv = (i) => [p.stand[i * 3], p.stand[i * 3 + 1], p.stand[i * 3 + 2]];
      const a = sv(ia), b = sv(ib), c = sv(ic);
      const fz = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]);   // z of the standing face normal
      const zc = (a[2] + b[2] + c[2]) / 3;
      const front = Math.abs(fz) > 1e-9 ? fz > 0 : zc >= 0;
      for (const i of [ia, ib, ic]) {
        const key = i * 2 + (front ? 0 : 1);
        if (!map.has(key)) {
          const s = sv(i);
          let col = front ? (s[0] + 16 * CW) / CW : (16 * CW - s[0]) / CW;
          col = Math.min(31.999, Math.max(0.001, col)) + (front ? 0 : 32);
          const row = Math.min(63.999, Math.max(0.001, (TOP - s[1]) / RH));
          const px = AX + seat * CELL + col * (CELL / 64), py = AY + row * (CELL / 64);
          map.set(key, pos.length / 3);
          pos.push(p.pos[i * 3], p.pos[i * 3 + 1], p.pos[i * 3 + 2]); nrm.push(p.nrm[i * 3], p.nrm[i * 3 + 1], p.nrm[i * 3 + 2]);
          uv.push(px / TW, py / TH);
        }
        idx.push(map.get(key));
      }
    }
  }
  return { pos, nrm, uv, idx };
}
// the name tag plate: front face (+z) and a mirrored back face, so the name reads from both sides
function tagMesh(seat) {
  const w = 0.28, h = 0.07, u0 = (AX + seat * CELL) / TW, u1 = (AX + seat * CELL + CELL) / TW, v0 = TAG_Y / TH, v1 = (TAG_Y + TAG_H) / TH;
  const pos = [-w / 2, -h / 2, 0.001, w / 2, -h / 2, 0.001, w / 2, h / 2, 0.001, -w / 2, h / 2, 0.001,
    w / 2, -h / 2, -0.001, -w / 2, -h / 2, -0.001, -w / 2, h / 2, -0.001, w / 2, h / 2, -0.001];
  const nrm = [0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, -1, 0, 0, -1, 0, 0, -1, 0, 0, -1];
  const uv = [u0, v1, u1, v1, u1, v0, u0, v0, u0, v1, u1, v1, u1, v0, u0, v0];
  return { pos, nrm, uv, idx: [0, 1, 2, 0, 2, 3, 4, 5, 6, 4, 6, 7] };
}

// ---- glTF / XML -------------------------------------------------------------------------------------------------------------
function build() {
  const gltfPath = path.join(MODEL, 'x0_TU154M_2024_interior.gltf'), binPath = path.join(MODEL, 'x0_TU154M_2024_interior.bin');
  const xmlPath = path.join(MODEL, 'TU154M_2024_interior.xml');
  const j = JSON.parse(fs.readFileSync(gltfPath, 'utf8'));
  let bin = fs.readFileSync(binPath), xml = fs.readFileSync(xmlPath, 'utf8');
  // undo a previous run
  const M = j.asset.extras && j.asset.extras.t154_avatars;
  if (M) {
    for (const n of j.nodes) if (n.children) n.children = n.children.filter((c) => c < M.nodes);
    j.nodes.length = M.nodes; j.meshes.length = M.meshes; j.materials.length = M.materials; j.accessors.length = M.accessors;
    j.bufferViews.length = M.bufferViews; j.animations.length = M.animations;
    for (const n of j.nodes) if (n.children && !n.children.length) delete n.children;
    bin = bin.subarray(0, M.bin);
    delete j.asset.extras.t154_avatars;
  }
  xml = xml.replace(/\s*<!-- T154_AVATARS begin -->[\s\S]*?<!-- T154_AVATARS end -->/, '');
  const mark = { nodes: j.nodes.length, meshes: j.meshes.length, materials: j.materials.length, accessors: j.accessors.length,
    bufferViews: j.bufferViews.length, animations: j.animations.length, bin: bin.length };
  const chunks = [bin]; let binLen = bin.length;
  const pad4 = () => { const p = (4 - binLen % 4) % 4; if (p) { chunks.push(Buffer.alloc(p)); binLen += p; } };
  function addAcc(arr, type, ctype, target, minmax) {
    const n = { SCALAR: 1, VEC2: 2, VEC3: 3, VEC4: 4 }[type];
    const buf = Buffer.alloc(arr.length * 4);
    arr.forEach((v, i) => (ctype === 5125 ? buf.writeUInt32LE(v, i * 4) : buf.writeFloatLE(v, i * 4)));
    pad4();
    const bv = { buffer: 0, byteLength: buf.length, byteOffset: binLen }; if (target) bv.target = target;
    chunks.push(buf); binLen += buf.length; j.bufferViews.push(bv);
    const a = { bufferView: j.bufferViews.length - 1, componentType: ctype, count: arr.length / n, type };
    if (minmax) { const mn = Array(n).fill(Infinity), mx = Array(n).fill(-Infinity); arr.forEach((v, i) => { const k = i % n; if (v < mn[k]) mn[k] = v; if (v > mx[k]) mx[k] = v; }); a.min = mn; a.max = mx; }
    j.accessors.push(a); return j.accessors.length - 1;
  }
  const geo = (g) => { const a = { POSITION: addAcc(g.pos, 'VEC3', 5126, 34962, true), NORMAL: addAcc(g.nrm, 'VEC3', 5126, 34962) };
    if (g.uv) a.TEXCOORD_0 = addAcc(g.uv, 'VEC2', 5126, 34962); return { attributes: a, indices: addAcc(g.idx, 'SCALAR', 5125, 34963) }; };
  const mesh = (name, g, mat) => { j.meshes.push({ name, primitives: [{ attributes: g.attributes, indices: g.indices, material: mat, mode: 4 }] }); return j.meshes.length - 1; };
  const mat = (name, m) => { j.materials.push(Object.assign({ name, alphaMode: 'OPAQUE', doubleSided: false, emissiveFactor: [0, 0, 0], extras: {} }, m)); return j.materials.length - 1; };
  let uid = 0;
  const node = (name, o = {}) => { j.nodes.push(Object.assign({ name, extensions: { ASOBO_unique_id: { id: 'x0_' + name } } }, o)); uid++; return j.nodes.length - 1; };
  const child = (p, c) => { (j.nodes[p].children = j.nodes[p].children || []).push(c); };
  // the TU154_PANEL texture (the exe's dynamic panel texture)
  const panelMat = j.materials.find((m) => m.name === 'TU154_PANEL');
  if (!panelMat) throw new Error('no TU154_PANEL material');
  const ptex = panelMat.pbrMetallicRoughness.baseColorTexture.index;
  const pbr = (c, r = 0.75) => ({ pbrMetallicRoughness: { baseColorFactor: [...lin(c), 1], metallicFactor: 0, roughnessFactor: r } });
  const mSkin = SKIN.map((c, i) => mat('T154AV_skin' + i, pbr(c, 0.62)));
  const mHair = HAIR.map((c, i) => mat('T154AV_hair' + i, pbr(c, 0.8)));
  const mEyes = mat('T154AV_eyes', pbr([28, 24, 22], 0.35));
  const mCloth = mat('T154AV_cloth', { pbrMetallicRoughness: { baseColorFactor: [1, 1, 1, 1], baseColorTexture: { index: ptex }, metallicFactor: 0, roughnessFactor: 0.85 } });
  const mTag = mat('T154AV_tag', { alphaMode: 'MASK', alphaCutoff: 0.5, emissiveFactor: [40, 40, 40], emissiveTexture: { index: ptex },
    pbrMetallicRoughness: { baseColorFactor: [1, 1, 1, 1], baseColorTexture: { index: ptex }, metallicFactor: 0, roughnessFactor: 0.6 } });

  const F = figure();
  // shared geometry (all seats): skin / hair / eyes / beard / moustache (the tone = the material only)
  const gHands = geo(F.hands), gHead = geo(F.skinHead), gEyes = geo(F.eyes), gHair = geo(F.hair), gMst = geo(F.mst), gBeard = geo(F.beard);
  const meshTone = (nm, g, mats) => mats.map((m, i) => mesh(nm + i, g, m));
  const mHands = meshTone('T154AV_hands', gHands, mSkin), mHead = meshTone('T154AV_head', gHead, mSkin);
  const mHairM = meshTone('T154AV_hair', gHair, mHair), mMst = meshTone('T154AV_mst', gMst, mHair), mBeard = meshTone('T154AV_beard', gBeard, mHair);
  const mEyesM = mesh('T154AV_eyes', gEyes, mEyes);
  const P0 = J.P;   // figure origin = the hip pivot
  const shift = (v) => sub(v, P0);
  const vis = [], animXml = [];
  const FPS = 24, LEN = 100;
  const qy = (deg) => { const a = deg * Math.PI / 360; return [0, Math.sin(a), 0, Math.cos(a)]; };
  const qx = (deg) => { const a = deg * Math.PI / 360; return [Math.sin(a), 0, 0, Math.cos(a)]; };
  const qz = (deg) => { const a = deg * Math.PI / 360; return [0, 0, Math.sin(a), Math.cos(a)]; };
  let tris = 0;
  SEATS.forEach((S, s) => {
    const parent = j.nodes.findIndex((n, i) => i < mark.nodes && n.name === S.parent);
    if (parent < 0) throw new Error('seat node missing: ' + S.parent);
    const L = (k) => `L:T154SC_AV${s}_${k}`;
    // body (the hip pivot at the origin)
    const cm = clothMesh(F.cloth, s);
    // 05/12 (in-sim check: leaning forward slid the whole figure out of the seat and the head floated ahead on its neck): the
    // legs stay on the seat, the upper body tilts about the hip pivot (L:..._LP pitch, + = forward; _LR roll, + = figure's left)
    const cmLegs = clothMesh(F.cloth.filter((p) => p.leg), s), cmUp = clothMesh(F.cloth.filter((p) => !p.leg), s);
    for (const g of [cmLegs, cmUp]) for (let i = 0; i < g.pos.length; i += 3) { const v = shift([g.pos[i], g.pos[i + 1], g.pos[i + 2]]); g.pos[i] = v[0]; g.pos[i + 1] = v[1]; g.pos[i + 2] = v[2]; }
    for (let i = 0; i < cm.pos.length; i += 3) { const v = shift([cm.pos[i], cm.pos[i + 1], cm.pos[i + 2]]); cm.pos[i] = v[0]; cm.pos[i + 1] = v[1]; cm.pos[i + 2] = v[2]; }
    tris += cm.idx.length / 3;
    if (OBJ && s === 0) dumpObj(OBJ, cm, F);
    const root = node(`${S.name}`, { translation: [0, 1, 2].map((k) => S.hip[k] + S.fit[k]), rotation: qy(S.yaw), scale: [FIG_SCALE, FIG_SCALE, FIG_SCALE] });
    child(parent, root);
    vis.push({ node: j.nodes[root].name, code: `(${L('ON')}) 0 &gt;` });
    // 05/12 user: "the whole avatar should move when I move in the cockpit": the body follows the pilot's camera offset
    // (BX / BY / BZ, m in the seat frame, exe: share_link.cpp avatars_publish); the head lean (DX..DZ) adds to it
    const bodyX = node(`${S.name}_move_x`); child(root, bodyX);
    const bodyY = node(`${S.name}_move_y`); child(bodyX, bodyY);
    const bodyZ = node(`${S.name}_move_z`); child(bodyY, bodyZ);
    const legs = node(`${S.name}_legs`, { mesh: mesh('T154AV_legs_' + S.name, geo(cmLegs), mCloth) }); child(bodyZ, legs);
    const leanR = node(`${S.name}_lean_roll`); child(bodyZ, leanR);
    const leanP = node(`${S.name}_lean_pitch`); child(leanR, leanP);
    const body = node(`${S.name}_body`, { mesh: mesh('T154AV_body_' + S.name, geo(cmUp), mCloth) }); child(leanP, body);
    const handsG = node(`${S.name}_hands`, { translation: [0, -P0[1], 0] }); child(leanP, handsG);
    mHands.forEach((m, i) => { const n = node(`${S.name}_hands_t${i}`, { mesh: m }); child(handsG, n); vis.push({ node: j.nodes[n].name, code: `(${L('SKIN')}) ${i} ==` }); });
    // head: yaw then pitch about the neck pivot
    // 04/12 user: head where the pilot actually is - lean offsets (m, seat frame: x = figure's left, y up, z forward)
    const posX = node(`${S.name}_head_dx`); child(leanP, posX);
    const posY = node(`${S.name}_head_dy`); child(posX, posY);
    const posZ = node(`${S.name}_head_dz`); child(posY, posZ);
    // 05/12: the head keeps its own orientation when the upper body tilts (un-pitch / un-roll at the neck pivot = inverse LP / LR)
    const neckN = node(`${S.name}_head_neck`, { translation: shift(F.neckPivot) }); child(posZ, neckN);
    const unP = node(`${S.name}_head_unpitch`); child(neckN, unP);
    const unR = node(`${S.name}_head_unroll`); child(unP, unR);
    const yawN = node(`${S.name}_head_yaw`); child(unR, yawN);
    const pitN = node(`${S.name}_head_pitch`); child(yawN, pitN);
    mHead.forEach((m, i) => { const n = node(`${S.name}_head_t${i}`, { mesh: m }); child(pitN, n); vis.push({ node: j.nodes[n].name, code: `(${L('SKIN')}) ${i} ==` }); });
    mHairM.forEach((m, i) => { const n = node(`${S.name}_hair_t${i}`, { mesh: m }); child(pitN, n); vis.push({ node: j.nodes[n].name, code: `(${L('HAIR')}) ${i} ==` }); });
    const eyes = node(`${S.name}_eyes`, { mesh: mEyesM }); child(pitN, eyes);
    const bg = node(`${S.name}_beard`); child(pitN, bg);
    vis.push({ node: j.nodes[bg].name, code: `(${L('LOOK')}) 1 == (${L('LOOK')}) 3 == or` });
    mBeard.forEach((m, i) => { const n = node(`${S.name}_beard_t${i}`, { mesh: m }); child(bg, n); vis.push({ node: j.nodes[n].name, code: `(${L('HAIR')}) ${i} ==` }); });
    const mg = node(`${S.name}_moustache`); child(pitN, mg);
    vis.push({ node: j.nodes[mg].name, code: `(${L('LOOK')}) 1 == (${L('LOOK')}) 3 == or !` });
    mMst.forEach((m, i) => { const n = node(`${S.name}_moustache_t${i}`, { mesh: m }); child(mg, n); vis.push({ node: j.nodes[n].name, code: `(${L('HAIR')}) ${i} ==` }); });
    // name tag above the head
    const tagN = node(`${S.name}_tag`, { mesh: mesh('T154AV_tag_' + S.name, geo(tagMesh(s)), mTag), translation: [0, 1.0, -0.06], rotation: qy(S.tagYaw) });
    child(leanP, tagN);
    vis.push({ node: j.nodes[tagN].name, code: `(${L('TAG')}) 0 &gt;` });
    // head animations: frame 0..100 = yaw -100..100 deg / pitch -45..45 deg
    const anim = (nm, nodeI, lo, hi, q, path = 'rotation', key = nm.slice(nm.lastIndexOf('_') + 1)) => {
      const times = [], vals = [];
      for (let k = 0; k <= 10; k++) { const v = lo + (hi - lo) * k / 10; times.push(k * LEN / 10 / FPS); vals.push(...q(v)); }
      j.animations.push({ name: nm, extras: { t154_extrap: 1, t154_extrap2: ['avatar'] }, channels: [{ sampler: 0, target: { node: nodeI, path } }],
        samplers: [{ input: addAcc(times, 'SCALAR', 5126, null, true), interpolation: 'LINEAR', output: addAcc(vals, path === 'rotation' ? 'VEC4' : 'VEC3', 5126, null) }] });
      return `\t\t\t<UseTemplate Name="ASOBO_GT_Anim_Code">\n\t\t\t\t<ANIM_NAME>${nm}</ANIM_NAME>\n` +
        `\t\t\t\t<ANIM_CODE>(${L(key)}) ${lo} - ${hi - lo} / ${LEN} * 0 max ${LEN} min</ANIM_CODE>\n\t\t\t\t<ANIM_LENGTH>${LEN}</ANIM_LENGTH>\n\t\t\t</UseTemplate>`;
    };
    animXml.push(anim(`T154AV_${s}_YAW`, yawN, -100, 100, (v) => qy(v)));
    animXml.push(anim(`T154AV_${s}_PITCH`, pitN, -45, 45, (v) => qx(-v)));
    animXml.push(anim(`T154AV_${s}_DX`, posX, -0.3, 0.3, (v) => [v, 0, 0], 'translation'));
    animXml.push(anim(`T154AV_${s}_DY`, posY, -0.3, 0.3, (v) => [0, v, 0], 'translation'));
    animXml.push(anim(`T154AV_${s}_DZ`, posZ, -0.3, 0.3, (v) => [0, 0, v], 'translation'));
    animXml.push(anim(`T154AV_${s}_LP`, leanP, -30, 45, (v) => qx(v)));
    animXml.push(anim(`T154AV_${s}_LR`, leanR, -35, 35, (v) => qz(-v)));
    animXml.push(anim(`T154AV_${s}_HUP`, unP, -30, 45, (v) => qx(-v), 'rotation', 'LP'));
    animXml.push(anim(`T154AV_${s}_HUR`, unR, -35, 35, (v) => qz(v), 'rotation', 'LR'));
    animXml.push(anim(`T154AV_${s}_BX`, bodyX, -2.5, 2.5, (v) => [v, 0, 0], 'translation'));
    animXml.push(anim(`T154AV_${s}_BY`, bodyY, -1.2, 1.2, (v) => [0, v, 0], 'translation'));
    animXml.push(anim(`T154AV_${s}_BZ`, bodyZ, -4.5, 4.5, (v) => [0, 0, v], 'translation'));
  });
  // MSFS: a child's own visibility code REPLACES its parents' (04/12 user: "Crew avatars" off left faces and hands), so
  // every gated child repeats the seat-on condition (and the beard / moustache group's look condition)
  for (const v of vis) {
    const m = /^(.*)_(hands|head|hair|beard|moustache|tag)(_t\d)?$/.exec(v.node);
    if (!m) continue;
    const lv = (k) => `(L:T154SC_AV${SEATS.findIndex((S) => S.name === m[1])}_${k})`;
    let c = `${lv('ON')} 0 &gt; ${v.code} and`;
    const beard = `${lv('LOOK')} 1 == ${lv('LOOK')} 3 == or`;
    if (m[2] === 'beard' && m[3]) c += ` ${beard} and`;
    if (m[2] === 'moustache' && m[3]) c += ` ${beard} ! and`;
    v.code = c;
  }
  const visC = vis.map((v) => `\t\t<Component ID="VIS_${v.node}" Node="${v.node}">\n\t\t\t<UseTemplate Name="ASOBO_GT_Visibility_Code">\n\t\t\t\t<VISIBILITY_CODE>${v.code}</VISIBILITY_CODE>\n\t\t\t</UseTemplate>\n\t\t</Component>`);
  const block = `\n\t\t<!-- T154_AVATARS begin -->\n\t\t<!-- generated by tools/port_avatars.js (shared cockpit crew figures, own geometry) -->\n` +
    `\t\t<Component ID="T154_AVATARS_ANIMATIONS">\n${animXml.join('\n')}\n\t\t</Component>\n${visC.join('\n')}\n\t\t<!-- T154_AVATARS end -->`;
  const endB = xml.lastIndexOf('</Behaviors>');
  if (endB < 0) throw new Error('no </Behaviors>');
  xml = xml.slice(0, endB).replace(/\s*$/, '') + block + '\n\t' + xml.slice(endB);
  pad4();
  const outBin = Buffer.concat(chunks);
  j.buffers[0].byteLength = outBin.length;
  j.asset.extras = Object.assign(j.asset.extras || {}, { t154_avatars: mark });
  // sanity
  for (const a of j.accessors) { const bv = j.bufferViews[a.bufferView]; if (bv.byteOffset + bv.byteLength > outBin.length) throw new Error('accessor out of bin'); }
  for (const n of j.nodes) for (const c of n.children || []) if (!j.nodes[c]) throw new Error('bad child ' + c);
  const ids = new Set(); for (const n of j.nodes) { const id = n.extensions && n.extensions.ASOBO_unique_id && n.extensions.ASOBO_unique_id.id; if (id) { if (ids.has(id)) throw new Error('dup id ' + id); ids.add(id); } }
  const names = new Set(); for (const n of j.nodes.slice(mark.nodes)) { if (names.has(n.name)) throw new Error('dup node name ' + n.name); names.add(n.name); }
  const open = (xml.match(/<Component\b/g) || []).length, close = (xml.match(/<\/Component>/g) || []).length, self = (xml.match(/<Component\b[^>]*\/>/g) || []).length;
  if (open - self !== close) throw new Error(`xml Component balance ${open}-${self} vs ${close}`);
  const per = F.cloth.reduce((a, p) => a + p.idx.length / 3, 0) + [F.hands, F.skinHead, F.hair, F.beard, F.mst, F.eyes].reduce((a, p) => a + p.idx.length / 3, 0);
  console.log(`avatars: ${SEATS.length} seats, ${j.nodes.length - mark.nodes} nodes, ${j.meshes.length - mark.meshes} meshes, ~${Math.round(per)} tris per figure (body ${tris / SEATS.length}), ${vis.length} visibility gates, ${j.animations.length - mark.animations} animations`);
  if (CHECK) { console.log('--check: nothing written'); return; }
  fs.writeFileSync(binPath, outBin);
  fs.writeFileSync(gltfPath, JSON.stringify(j));
  fs.writeFileSync(xmlPath, xml);
  console.log('written: ' + [gltfPath, binPath, xmlPath].map((p) => path.basename(p)).join(', '));
}
// debug: one seated figure as Wavefront OBJ (body + head parts at the neck pivot)
function dumpObj(file, cm, F) {
  const out = [], vt = [];
  let o = 1;
  const put = (g, off, name) => { out.push('o ' + name); for (let i = 0; i < g.pos.length; i += 3) out.push(`v ${g.pos[i] + off[0]} ${g.pos[i + 1] + off[1]} ${g.pos[i + 2] + off[2]}`);
    for (let i = 0; i < g.idx.length; i += 3) out.push(`f ${g.idx[i] + o} ${g.idx[i + 1] + o} ${g.idx[i + 2] + o}`); o += g.pos.length / 3; };
  put(cm, [0, 0, 0], 'body');
  put(F.hands, [0, -J.P[1], 0], 'hands');
  const np = sub(F.neckPivot, J.P);
  for (const [nm, g] of [['head', F.skinHead], ['hair', F.hair], ['beard', F.beard], ['eyes', F.eyes]]) put(g, np, nm);
  fs.writeFileSync(file, out.join('\n') + '\n');
  void vt;
}
build();
