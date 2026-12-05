// COORD post-pass (01/12 user test 1): make every cockpit click zone pickable in MSFS 2024.
//  - TU154_INVISIBLE gets ASOBO_tags ["Collision"] (invisible meshes are only clickable with the collision flag).
//  - New material TU154_CLICK = invisible + collision.
//  - Every click node whose mesh uses TU154_PANEL/TU154_EFB (X-Plane ATTR_cockpit manip quads) gets a CHILD node
//    "<name>_clk" (same geometry, TU154_CLICK, 1 mm toward the front face) and the MouseRect component moves to it.
//    Clicks on a VCockpit material go to the gauge, not to MouseRects - that is why nothing was clickable.
//  - Click quads outside every real screen rect (contract/panel_rects.csv) switch their visual material to plain
//    invisible: in X-Plane those panel areas are transparent; in MSFS they showed as brown boxes.
// Usage: node tools/fix_clicks.js <model dir>   (idempotent; writes .bak_fixclicks once)
const fs = require('fs'), path = require('path');
const dir = process.argv[2];
const G = path.join(dir, 'x0_TU154M_2024_interior.gltf'), X = path.join(dir, 'TU154M_2024_interior.xml');
const B = path.join(dir, 'x0_TU154M_2024_interior.bin');
for (const f of [G, X]) { const bk = path.join(__dirname, '..', 'backup_fixclicks', path.basename(f)); if (!fs.existsSync(bk)) { fs.mkdirSync(path.dirname(bk), { recursive: true }); fs.copyFileSync(f, bk); } }
const g = JSON.parse(fs.readFileSync(G, 'utf8')); let xml = fs.readFileSync(X, 'utf8');
const bin = fs.readFileSync(B);
const add = e => { if (!g.extensionsUsed.includes(e)) g.extensionsUsed.push(e); };
add('ASOBO_tags'); add('ASOBO_material_invisible');
const matIdx = n => g.materials.findIndex(m => m.name === n);
const inv = matIdx('TU154_INVISIBLE');
g.materials[inv].extensions = Object.assign(g.materials[inv].extensions || {}, { ASOBO_tags: { tags: ['Collision'] } });
let clk = matIdx('TU154_CLICK');
if (clk < 0) { g.materials.push({ name: 'TU154_CLICK', extensions: { ASOBO_material_invisible: { enabled: true }, ASOBO_tags: { tags: ['Collision'] } } }); clk = g.materials.length - 1; }
let hid = matIdx('TU154_HIDDEN');
if (hid < 0) { g.materials.push({ name: 'TU154_HIDDEN', extensions: { ASOBO_material_invisible: { enabled: true } } }); hid = g.materials.length - 1; }
const screenMats = new Set([matIdx('TU154_PANEL'), matIdx('TU154_EFB')]);
// screen rects (PANEL texture px, y from top as in the csv) - skip the whole-panel row
const rects = fs.readFileSync(path.join(__dirname, '..', 'contract', 'panel_rects.csv'), 'utf8').trim().split(/\r?\n/).slice(1)
  .map(l => l.split(',')).filter(c => c[0] !== 'PANEL' && c[1] === 'TU154_PANEL')
  .map(c => ({ id: c[0], x: +c[4], y: +c[5], w: +c[6], h: +c[7] }));
function readVec(acc, i) {
  const a = g.accessors[acc], bv = g.bufferViews[a.bufferView], n = a.type === 'VEC3' ? 3 : 2;
  const st = bv.byteStride || n * 4, o = (bv.byteOffset || 0) + (a.byteOffset || 0) + i * st;
  const r = []; for (let k = 0; k < n; k++) r.push(bin.readFloatLE(o + 4 * k)); return r;
}
function uvBox(prim) {
  const a = g.accessors[prim.attributes.TEXCOORD_0]; let x0 = 1e9, y0 = 1e9, x1 = -1e9, y1 = -1e9;
  for (let i = 0; i < a.count; i++) { const [u, v] = readVec(prim.attributes.TEXCOORD_0, i); const px = u * 4096, py = (1 - v) * 3096; // csv rects: X-Plane panel px, y from the bottom
    x0 = Math.min(x0, px); x1 = Math.max(x1, px); y0 = Math.min(y0, py); y1 = Math.max(y1, py); }
  return { x0, y0, x1, y1 };
}
// Content test: Panel.png alpha under the quad (>5 % of texels) OR overlap with a real device/screen rect.
// R13_SMALL / R16_ND are excluded: most X-Plane click proxies are UV-mapped into those transparent corners.
const pan = require('./png_alpha.js')('C:/Program Files (x86)/Steam/steamapps/common/X-Plane 12/Aircraft$1Tu154M/cockpit_3d/-PANELS-/Panel.png');
const PROXY_RECTS = new Set(['R13_SMALL', 'R16_ND']);
function inScreen(b) {
  let tot = 0, op = 0;
  for (let y = Math.max(0, b.y0 | 0); y < Math.min(3096, b.y1); y += 2)
    for (let x = Math.max(0, b.x0 | 0); x < Math.min(4096, b.x1); x += 2) { tot++; if (pan.A[(3095 - y) * 4096 + x] > 8) op++; }
  if (tot && op / tot > 0.05) return true;
  return rects.some(r => !PROXY_RECTS.has(r.id) && b.x0 < r.x + r.w && b.x1 > r.x && b.y0 < r.y + r.h && b.y1 > r.y);
}
const ids = [...xml.matchAll(/<Component ID="(CLICK_[^"]+)" Node="([^"]+)"/g)];
let moved = 0, hidden = 0, kept = 0;
for (const [, cid, nodeName] of ids) {
  if (nodeName.endsWith('_clk')) continue;
  const ni = g.nodes.findIndex(n => n.name === nodeName); if (ni < 0) continue;
  const node = g.nodes[ni]; if (node.mesh == null) continue;
  const mesh = g.meshes[node.mesh];
  if (!mesh.primitives.some(p => screenMats.has(p.material))) continue;
  // child collision copy
  const nrm = readVec(mesh.primitives[0].attributes.NORMAL, 0);
  g.meshes.push({ name: nodeName + '_clk', primitives: mesh.primitives.map(p => ({ attributes: p.attributes, indices: p.indices, material: clk })) });
  g.nodes.push({ name: nodeName + '_clk', mesh: g.meshes.length - 1, translation: nrm.map(c => c * 0.001),
    extensions: { ASOBO_unique_id: { id: 'x0_' + nodeName + '_clk' } } });
  (node.children = node.children || []).push(g.nodes.length - 1);
  xml = xml.replace(`<Component ID="${cid}" Node="${nodeName}">`, `<Component ID="${cid}" Node="${nodeName}_clk">`);
  moved++;
  // visual: transparent unless it overlaps a real screen
  const vis = mesh.primitives.filter(p => screenMats.has(p.material));
  if (vis.every(p => !inScreen(uvBox(p)))) { vis.forEach(p => { p.material = hid; }); hidden++; } else kept++;
}
// 01/12 user test 2: MSFS 2024's default cockpit interaction is "Lock" mode, which runs the IMDrag block, where a press
// arrives as 'Lock' and a release as 'Unlock' (the working form). LeftSingle/LeftRelease in IMDrag never fire.
let lockFixed = 0;
const toLock = s => s.replace(/\bLeftSingle\b/g, 'Lock').replace(/\bLeftRelease\b/g, 'Unlock');
xml = xml.replace(/(<IMMouseFlagsInstances>[\s\S]*?<IMDrag>)([^<]*)(<\/IMDrag>)/g, (m, a, f, c) => { lockFixed++; f = toLock(f); if (!/\bUnlock\b/.test(f)) f += '+Unlock'; return a + f + c; })
  .replace(/(<IMCodeInstances>[\s\S]*?<IMDrag>)([\s\S]*?)(<\/IMDrag>)/g, (m, a, code, c) => a + code.replace(/'LeftSingle'/g, "'Lock'").replace(/'LeftRelease'/g, "'Unlock'") + c);
fs.writeFileSync(G, JSON.stringify(g)); fs.writeFileSync(X, xml);
console.log(JSON.stringify({ clickCopies: moved, visualsHidden: hidden, screenVisualsKept: kept, rects: rects.length, lockModeRects: lockFixed }));
