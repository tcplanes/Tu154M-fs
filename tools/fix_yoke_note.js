// YOKE NOTE post-pass (03/12 user request): a click on the small taped paper note with the laptop EFB login ("pilot / lot",
// xp154 ipad.obj TRIS 12735 540, static, on the left side panel below the tablet) shows / hides BOTH yokes.
// xp154: the yokes' ANIM_hide 0 0 tu154b2/custom/anim/show_yokes (already converted to visibility codes on
// L:T154_anim_show_yokes); show_yokes is computed every frame by ext_anim.lua as 1 - sim/cockpit2/switches/custom_slider_on[8]
// (native: src/sys/anim/ext_anim.cpp), toggled in xp154 by the 2D ground panel. So the click toggles slider 8 exactly like
// the ground panel: L:T154W_sim_cockpit2_switches_custom_slider_on_8 (contract/ckpt_drefs.csv row kind=sim idx 8, rw w ->
// native core adopts it into sim slider 8). Default slider 0 -> yokes shown; xp154 does not save it (X-Plane resets it).
//  GEOMETRY: node T154N_yoke_note = child of ipad_m005 (the note mesh, mesh-local frame), an invisible collision box
//            (material TU154_CLICK) fitted to the note plane: note extent + 4 mm, 2 mm behind .. 6 mm in front.
//  XML     : Component CLICK_T154N_yoke_note with a MouseRect (LeftSingle toggle; Lock in the IMDrag / VR block).
// Run after fix_clicks (needs TU154_CLICK) ... fix_guard_zones -> fix_tcas_cover -> fix_yoke_note -> fix_anim_extrap (last).
// Usage: node tools/fix_yoke_note.js [model dir] [--dry]     (idempotent: box signature in node extras, XML block replaced)
'use strict';
const fs = require('fs'), path = require('path');
const args = process.argv.slice(2);
const DRY = args.includes('--dry');
const DIR = args.find(a => !a.startsWith('--')) ||
  path.join(__dirname, '..', 'project', 'PackageSources', 'SimObjects', 'Airplanes', 'TU154M_2024', 'common', 'model');
const GF = path.join(DIR, 'x0_TU154M_2024_interior.gltf'), XF = path.join(DIR, 'TU154M_2024_interior.xml');
const BACKUP = path.join(process.env.USERPROFILE || '%USERPROFILE%', 'Documents', 'Tu154M_MSFS_backup_0410_comp', 'yoke_note_0312');
const NOTE = 'ipad_m005', NODE = 'T154N_yoke_note', COMP = 'CLICK_' + NODE;
const LV = 'L:T154W_sim_cockpit2_switches_custom_slider_on_8';
const EYE = [0.491, 0.732, 19.383];   // captain eye, model frame (cameras.cfg eyepoint ft -> m, glTF x = left)

const g = JSON.parse(fs.readFileSync(GF, 'utf8'));
let xml = fs.readFileSync(XF, 'utf8');
const binPath = path.join(DIR, g.buffers[0].uri);
let bin = fs.readFileSync(binPath);
const byName = {}; g.nodes.forEach((n, i) => byName[n.name] = i);
const par = {}; g.nodes.forEach((n, i) => (n.children || []).forEach(c => par[c] = i));
const ni0 = byName[NOTE];
if (ni0 === undefined || g.nodes[ni0].mesh === undefined) { console.error('fix_yoke_note: note node ' + NOTE + ' missing'); process.exit(2); }
const CLK = g.materials.findIndex(m => m.name === 'TU154_CLICK');
if (CLK < 0) { console.error('fix_yoke_note: TU154_CLICK missing - run fix_clicks.js first'); process.exit(2); }

// ---- note triangles (mesh-local) ----
function acc(i) {
  const a = g.accessors[i], v = g.bufferViews[a.bufferView];
  const n = { SCALAR: 1, VEC2: 2, VEC3: 3, VEC4: 4 }[a.type];
  const cs = a.componentType === 5126 || a.componentType === 5125 ? 4 : a.componentType === 5123 ? 2 : 1;
  const off = (v.byteOffset || 0) + (a.byteOffset || 0), st = v.byteStride || n * cs;
  const rd = k => cs === 4 && a.componentType === 5126 ? Array.from({ length: n }, (_, j) => bin.readFloatLE(off + k * st + j * 4))
    : [cs === 4 ? bin.readUInt32LE(off + k * st) : cs === 2 ? bin.readUInt16LE(off + k * st) : bin.readUInt8(off + k * st)];
  return { count: a.count, rd };
}
const tris = [];
for (const p of g.meshes[g.nodes[ni0].mesh].primitives) {
  const P = acc(p.attributes.POSITION), I = acc(p.indices);
  for (let t = 0; t + 2 < I.count; t += 3) tris.push([0, 1, 2].map(q => P.rd(I.rd(t + q)[0])));
}
const sub = (a, b) => a.map((x, j) => x - b[j]), add = (a, b) => a.map((x, j) => x + b[j]), sc = (a, s) => a.map(x => x * s);
const dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
const norm = a => sc(a, 1 / Math.hypot(...a));
// plane normal: area-weighted triangle normals; facing the eye (node chain is translation only: local = model axes)
let nrm = [0, 0, 0], ctr = [0, 0, 0], area = 0;
for (const [a, b, c] of tris) { const cr = cross(sub(b, a), sub(c, a)); const s = Math.hypot(...cr) / 2; nrm = add(nrm, cr); ctr = add(ctr, sc(add(add(a, b), c), s / 3)); area += s; }
nrm = norm(nrm); ctr = sc(ctr, 1 / area);
function worldOf(i) { let t = [0, 0, 0]; for (let k = i; k !== undefined; k = par[k]) { const n = g.nodes[k]; if (n.rotation || n.matrix || n.scale) throw new Error('fix_yoke_note: rotated parent ' + n.name); if (n.translation) t = add(t, n.translation); } return t; }
const off = worldOf(ni0);
if (dot(nrm, sub(EYE, add(ctr, off))) < 0) nrm = sc(nrm, -1);
// in-plane axes: principal direction of the vertices projected on the plane
const pts = tris.flat();
let ref = Math.abs(nrm[1]) < 0.9 ? [0, 1, 0] : [1, 0, 0];
let e1 = norm(cross(ref, nrm)), e2 = cross(nrm, e1);
let sxx = 0, sxy = 0, syy = 0;
for (const p of pts) { const d = sub(p, ctr), x = dot(d, e1), y = dot(d, e2); sxx += x * x; sxy += x * y; syy += y * y; }
const ang = 0.5 * Math.atan2(2 * sxy, sxx - syy);
const u = norm(add(sc(e1, Math.cos(ang)), sc(e2, Math.sin(ang)))), v = cross(nrm, u);
const ax = [u, v, nrm], lo = [1e9, 1e9, 1e9], hi = [-1e9, -1e9, -1e9];
for (const p of pts) for (let j = 0; j < 3; j++) { const s = dot(sub(p, ctr), ax[j]); lo[j] = Math.min(lo[j], s); hi[j] = Math.max(hi[j], s); }
lo[0] -= 0.004; hi[0] += 0.004; lo[1] -= 0.004; hi[1] += 0.004; lo[2] -= 0.002; hi[2] += 0.006;
const box = { c: ctr, ax, lo, hi };
const r6 = x => Math.round(x * 1e6) / 1e6;
const sig = JSON.stringify([box.c.map(r6), box.ax.map(a => a.map(r6)), box.lo.map(r6), box.hi.map(r6)]);

function corner(sx, sy, sz) { let p = box.c.slice(); [sx, sy, sz].forEach((s, j) => { p = add(p, sc(box.ax[j], s ? box.hi[j] : box.lo[j])); }); return p; }
function boxMesh() {   // 6 faces x 4 verts, outward CCW
  const P = [], N = [], I = [];
  const mid = sc(add(corner(0, 0, 0), corner(1, 1, 1)), 0.5);
  for (let j = 0; j < 3; j++) for (const s of [0, 1]) {
    const k1 = (j + 1) % 3, k2 = (j + 2) % 3, q = [];
    for (const [a, b] of [[0, 0], [1, 0], [1, 1], [0, 1]]) { const sel = [0, 0, 0]; sel[j] = s; sel[k1] = a; sel[k2] = b; q.push(corner(...sel)); }
    let n = norm(cross(sub(q[1], q[0]), sub(q[2], q[0])));
    if (dot(n, sub(sc(q.reduce((a, p) => add(a, p), [0, 0, 0]), 0.25), mid)) < 0) { q.reverse(); n = sc(n, -1); }
    const base = P.length; q.forEach(p => { P.push(p); N.push(n); });
    I.push(base, base + 1, base + 2, base, base + 2, base + 3);
  }
  return { P, N, I };
}

// ---- glTF: node / mesh ----
const chunks = []; let binLen = bin.length;
function addView(buf, target) {
  const pad = (4 - (binLen % 4)) % 4;
  if (pad) { chunks.push(Buffer.alloc(pad)); binLen += pad; }
  g.bufferViews.push({ buffer: 0, byteOffset: binLen, byteLength: buf.length, target });
  chunks.push(buf); binLen += buf.length;
  return g.bufferViews.length - 1;
}
function addFloat(rows, type, mm) {
  const n = rows[0].length, buf = Buffer.alloc(rows.length * n * 4);
  rows.forEach((r, k) => r.forEach((x, j) => buf.writeFloatLE(x, (k * n + j) * 4)));
  const a = { bufferView: addView(buf, 34962), componentType: 5126, count: rows.length, type };
  if (mm) { a.min = [0, 1, 2].map(j => Math.min(...rows.map(r => r[j]))); a.max = [0, 1, 2].map(j => Math.max(...rows.map(r => r[j]))); }
  g.accessors.push(a); return g.accessors.length - 1;
}
function addIdx(idx) {
  const buf = Buffer.alloc(idx.length * 2); idx.forEach((x, k) => buf.writeUInt16LE(x, k * 2));
  g.accessors.push({ bufferView: addView(buf, 34963), componentType: 5123, count: idx.length, type: 'SCALAR' });
  return g.accessors.length - 1;
}
let ni = byName[NODE], geo = 'unchanged';
if (!(ni !== undefined && g.nodes[ni].extras && g.nodes[ni].extras.t154_yn === sig && par[ni] === ni0)) {
  const mb = boxMesh();
  const prim = { attributes: { POSITION: addFloat(mb.P, 'VEC3', true), NORMAL: addFloat(mb.N, 'VEC3'), TEXCOORD_0: addFloat(mb.P.map(() => [0, 0]), 'VEC2') },
    indices: addIdx(mb.I), material: CLK };
  g.meshes.push({ name: NODE, primitives: [prim] });
  if (ni === undefined) {
    g.nodes.push({ name: NODE, mesh: g.meshes.length - 1, extensions: { ASOBO_unique_id: { id: 'x0_' + NODE } }, extras: { t154_yn: sig } });
    ni = g.nodes.length - 1;
  } else {
    g.nodes[ni].mesh = g.meshes.length - 1; g.nodes[ni].extras = { t154_yn: sig };
    if (par[ni] !== undefined) g.nodes[par[ni]].children = g.nodes[par[ni]].children.filter(c => c !== ni);
  }
  (g.nodes[ni0].children = g.nodes[ni0].children || []).push(ni);
  if (!g.extensionsUsed.includes('ASOBO_unique_id')) g.extensionsUsed.push('ASOBO_unique_id');
  geo = 'written';
}

// ---- XML: click component ----
const code = `(M:Event) 'LeftSingle' scmi 0 == if{ (${LV}, number) 1 == if{ 0 } els{ 1 } (&gt;${LV}, number) quit }`;
const block = [
  `<Component ID="${COMP}" Node="${NODE}">`,
  '\t\t\t<MouseRect>',
  '\t\t\t\t<IMCursorsInstances><IMDefault><Cursor>Hand</Cursor></IMDefault><IMDrag><Cursor>Hand</Cursor></IMDrag></IMCursorsInstances>',
  '\t\t\t\t<IMMouseFlagsInstances><IMDefault>LeftSingle</IMDefault><IMDrag>Lock+Unlock</IMDrag></IMMouseFlagsInstances>',
  '\t\t\t\t<IMTooltipsInstances><IMDefault><TooltipID>Show / hide yokes</TooltipID></IMDefault></IMTooltipsInstances>',
  `\t\t\t\t<CallbackCode><IMCodeInstances><IMDefault>${code}</IMDefault><IMDrag>${code.replace("'LeftSingle'", "'Lock'")}</IMDrag></IMCodeInstances></CallbackCode>`,
  '\t\t\t</MouseRect>',
  '\t\t</Component>'].join('\n');
const reOld = new RegExp(`<Component ID="${COMP}"[\\s\\S]*?</Component>`);
let xmlState;
if (reOld.test(xml)) {
  const old = xml.match(reOld)[0];
  xmlState = old === block ? 'unchanged' : 'replaced';
  if (old !== block) xml = xml.replace(reOld, block);
} else {
  const at = xml.indexOf('<Component ID="CLICK_');
  if (at < 0) { console.error('fix_yoke_note: no CLICK_ component anchor in the XML'); process.exit(2); }
  xml = xml.slice(0, at) + block + '\n\t\t' + xml.slice(at);
  xmlState = 'inserted';
}

const ext = box.hi.map((h, j) => ((h - box.lo[j]) * 1000).toFixed(0)).join(' x ');
console.log(`fix_yoke_note: note ${NOTE} (${tris.length} tris), box ${ext} mm, geometry ${geo}, XML ${xmlState} -> ${LV}`);
if (DRY) { console.log('--dry: nothing written'); process.exit(0); }
if (geo === 'unchanged' && xmlState === 'unchanged') process.exit(0);
fs.mkdirSync(BACKUP, { recursive: true });
for (const f of [GF, XF, binPath]) { const b = path.join(BACKUP, path.basename(f)); if (!fs.existsSync(b)) fs.copyFileSync(f, b); }
if (chunks.length) { bin = Buffer.concat([bin, ...chunks]); g.buffers[0].byteLength = bin.length; fs.writeFileSync(binPath, bin); }
fs.writeFileSync(GF, JSON.stringify(g));
fs.writeFileSync(XF, xml);
