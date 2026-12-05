// COORD post-pass (02/12 22:40 live: still 0 DOM mouse events on the EFB gauge after fix_efb_screen_mouse v2). MSFS picks
// the mouse ray only against meshes whose material carries ASOBO_tags "Collision" (the guard click boxes, TU154_CLICK, have
// it; TU154_HIDDEN without it is not pickable). The EFB screen material TU154_EFB had no tag -> the click went through the
// screen and never reached the VCockpit gauge. Adds the tag to the listed materials.
// Usage: node tools/fix_efb_collision.js <model dir> [material ...]   (default TU154_EFB; idempotent)
const fs = require('fs'), path = require('path');
const F = path.join(process.argv[2], 'x0_TU154M_2024_interior.gltf');
const MATS = process.argv.length > 3 ? process.argv.slice(3) : ['TU154_EFB'];
const g = JSON.parse(fs.readFileSync(F, 'utf8'));
let n = 0;
for (const name of MATS) {
  const m = g.materials.find(x => x.name === name);
  if (!m) { console.log('no material', name); continue; }
  m.extensions = m.extensions || {};
  const t = m.extensions.ASOBO_tags = m.extensions.ASOBO_tags || { tags: [] };
  if (!t.tags.includes('Collision')) { t.tags.push('Collision'); n++; }
}
g.extensionsUsed = g.extensionsUsed || [];
if (!g.extensionsUsed.includes('ASOBO_tags')) g.extensionsUsed.push('ASOBO_tags');
fs.writeFileSync(F, JSON.stringify(g));
console.log(`fix_efb_collision: Collision tag added to ${n} material(s) (${MATS.join(', ')})`);
