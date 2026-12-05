#!/usr/bin/env node
// backups go to Documents/Tu154M_MSFS_backup_0410_comp: stray files in PackageSources break the ModularSimObject lister
// fix_ils_facing.js [modelDir] [--dry] - Tu-154M MSFS (03/12, user: "the nav displays frequency do not work").
// The two overhead ILS frequency windows (DME-VOR panels, tu154_cockpit_m546 / m547, device rects ils_display_l/r) are
// wound facing up/forward, AWAY from the crew (normal 0,+0.85,+0.53; the working VHF-2 window m566 faces 0,-0.91,-0.41).
// X-Plane drew them anyway, MSFS back-face culls them, so the windows stayed black although the exe draws the frequency.
// Fix: the TU154_PANEL material itself is made double-sided (its index accessors are shared by ~300 primitives, so the
// bin is not rewound).
// v1 (03/12 18:00) gave those two primitives a CLONED material of the same name: MSFS binds the VCockpit render target
// (panel.cfg texture = TU154_PANEL) to ONE material of that name, so the ILS windows lit and every other panel screen
// (UNS, MFD, radar, TCAS/VSI, DME, KUS...) went black (user 03/12 18:45). This version undoes the clone. Never add a
// second material named TU154_PANEL / TU154_EFB. Idempotent (material extras.t154_ils_facing = 2).
const fs = require('fs'), path = require('path');
const DIR = process.argv.slice(2).find(a => !a.startsWith('--')) ||
  path.join(__dirname, '../project/PackageSources/SimObjects/Airplanes/TU154M_2024/common/model');
const DRY = process.argv.includes('--dry');
const GLTF = fs.readdirSync(DIR).map(f => path.join(DIR, f)).find(f => /^x0_.*_interior\.gltf$/.test(path.basename(f)));
const g = JSON.parse(fs.readFileSync(GLTF, 'utf8'));
const named = g.materials.map((m, i) => [m, i]).filter(([m]) => m.name === 'TU154_PANEL');
const orig = named.find(([m]) => !(m.extras && m.extras.t154_ils_facing === 1));
if (!orig) { console.error('fix_ils_facing: original TU154_PANEL material not found'); process.exit(2); }
const [om, oi] = orig;
let changed = 0;
// undo v1 clones: point their primitives back to the original material, then drop the clone(s) (only if last)
const clones = named.filter(([m]) => m.extras && m.extras.t154_ils_facing === 1).map(([, i]) => i);
for (const mesh of g.meshes) for (const p of mesh.primitives) if (clones.includes(p.material)) { p.material = oi; changed++; }
for (const ci of clones.sort((a, b) => b - a)) {
  if (ci !== g.materials.length - 1) { console.error(`fix_ils_facing: clone material ${ci} is not last - not removed`); process.exit(3); }
  g.materials.pop(); changed++;
}
if (!om.doubleSided || !(om.extras && om.extras.t154_ils_facing === 2)) {
  om.doubleSided = true; om.extras = Object.assign({}, om.extras, { t154_ils_facing: 2 }); changed++;
}
if (g.materials.filter(m => m.name === 'TU154_PANEL').length !== 1) { console.error('fix_ils_facing: TU154_PANEL not unique'); process.exit(4); }
console.log(`fix_ils_facing: ${changed} change(s); TU154_PANEL (material ${oi}) double-sided, unique${changed ? '' : ' (already applied)'}${DRY ? ' (dry)' : ''}`);
if (changed && !DRY) {
  const bk = path.join(require('os').homedir(), 'Documents/Tu154M_MSFS_backup_0410_comp/x0_interior.gltf.pre_ils_facing_v2');
  if (!fs.existsSync(bk)) fs.copyFileSync(GLTF, bk);
  fs.writeFileSync(GLTF, JSON.stringify(g));
}
