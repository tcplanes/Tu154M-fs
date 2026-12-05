// Tu-154M MSFS (03/12): remove the two see-through TU154_PANEL quads that cover the TCAS / VSI screens.
// xp154 tu154_cockpit.obj TRIS 2298 84 (ATTR_hard block after the TCAS screens TRIS 2070): two quads 1 mm in front of the
// captain / FO TCAS-VSI screens, UV panel px 435..575 / 583..723 x 558..777 (y up). In X-Plane that panel region is
// alpha 0 (cockpit_3d/-PANELS-/Panel.png), so the quads are invisible and the TCAS screen behind shows. In MSFS the
// TU154_PANEL material is OPAQUE: the quads show the empty panel background and the TCAS screens look black.
// Fix: the quads' triangles are made degenerate in x0_TU154M_2024_interior.bin (index bytes only, in place; the .gltf JSON
// is not touched). Idempotent: already degenerate triangles are skipped. Backup of the .bin before the first change.
//   node tools/fix_tcas_cover.js            (re-run after any interior reconvert)
'use strict';
const fs = require('fs'), path = require('path');
const ROOT = path.join(__dirname, '..');
const DIR = path.join(ROOT, 'project', 'PackageSources', 'SimObjects', 'Airplanes', 'TU154M_2024', 'common', 'model');
const GLTF = path.join(DIR, 'x0_TU154M_2024_interior.gltf'), BIN = path.join(DIR, 'x0_TU154M_2024_interior.bin');
const BACKUP = path.join(process.env.USERPROFILE || '%USERPROFILE%', 'Documents', 'Tu154M_MSFS_backup_0410_comp', 'tcas_cover_0310');
const W = 4096, H = 3096;
const RECT = [433, 727, 554, 781];        // panel px x0 x1 y0 y1 (y up): both cover quads, nothing else (checked: 28 tris)
const EXPECT = 28;                         // TRIS 2298 84 = 28 triangles

const G = JSON.parse(fs.readFileSync(GLTF, 'utf8'));
const B = fs.readFileSync(BIN);
const mat = G.materials.findIndex(m => m.name === 'TU154_PANEL');
if (mat < 0) { console.error('no TU154_PANEL material'); process.exit(2); }
function view(i) {
  const a = G.accessors[i], bv = G.bufferViews[a.bufferView];
  const n = { SCALAR: 1, VEC2: 2, VEC3: 3, VEC4: 4 }[a.type];
  const cs = a.componentType === 5126 || a.componentType === 5125 ? 4 : a.componentType === 5123 ? 2 : 1;
  return { a, off: (bv.byteOffset || 0) + (a.byteOffset || 0), st: bv.byteStride || n * cs, cs };
}
const rdF = (v, k, j) => B.readFloatLE(v.off + k * v.st + j * 4);
const rdI = (v, k) => v.cs === 4 ? B.readUInt32LE(v.off + k * v.st) : v.cs === 2 ? B.readUInt16LE(v.off + k * v.st) : B.readUInt8(v.off + k * v.st);
const wrI = (v, k, x) => v.cs === 4 ? B.writeUInt32LE(x, v.off + k * v.st) : v.cs === 2 ? B.writeUInt16LE(x, v.off + k * v.st) : B.writeUInt8(x, v.off + k * v.st);
const inR = (u, vv) => { const x = u * W, y = (1 - vv) * H; return x >= RECT[0] && x <= RECT[1] && y >= RECT[2] && y <= RECT[3]; };

const todo = []; let already = 0;
G.meshes.forEach(m => m.primitives.forEach(p => {
  if (p.material !== mat || p.indices === undefined) return;
  const uv = view(p.attributes.TEXCOORD_0), ix = view(p.indices);
  for (let t = 0; t + 2 < ix.a.count; t += 3) {
    const i0 = rdI(ix, t), i1 = rdI(ix, t + 1), i2 = rdI(ix, t + 2);
    if (![i0, i1, i2].every(i => inR(rdF(uv, i, 0), rdF(uv, i, 1)))) continue;
    if (i0 === i1 && i1 === i2) { already++; continue; }
    todo.push({ mesh: m.name, ix, t, i0 });
  }
}));
console.log(`fix_tcas_cover: ${todo.length} cover triangles to remove, ${already} already removed (${todo.map(x => x.mesh).filter((v, i, a) => a.indexOf(v) === i).join(', ') || '-'})`);
if (todo.length + already !== EXPECT) {
  console.error(`expected ${EXPECT} triangles in the cover rect, found ${todo.length + already}: interior changed, check before writing`);
  process.exit(3);
}
if (!todo.length) process.exit(0);
fs.mkdirSync(BACKUP, { recursive: true });
const bk = path.join(BACKUP, 'x0_TU154M_2024_interior.bin');
if (!fs.existsSync(bk)) fs.copyFileSync(BIN, bk);
for (const d of todo) { wrI(d.ix, d.t + 1, d.i0); wrI(d.ix, d.t + 2, d.i0); }
const tmp = BIN + '.' + process.pid + '.tmp';
fs.writeFileSync(tmp, B); fs.renameSync(tmp, BIN);
console.log(`fix_tcas_cover: removed ${todo.length} triangles (backup ${bk})`);
