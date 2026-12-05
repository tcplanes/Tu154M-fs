// COORD post-pass (02/12 22:05 user test: "sau stu works but cannot be disengaged"; exe log: 9 cap changes, 0 switch
// changes -> the cover's click zone catches every click, the switch zone underneath is never hit).
// The cover zone now does both: LEFT click on a shut cover opens it, LEFT click on an open cover flips the switch (same
// code as the switch's own zone), RIGHT click opens / shuts the cover (fix_guard_rclick.js). Only 2-position 0/1 switches
// whose switch zone has the plain toggle are changed; tooltips say so.
// Usage: node tools/fix_guard_lclick.js <model dir> [switch_anim_list.lua]   (idempotent)
const fs = require('fs'), path = require('path');
const dir = process.argv[2];
const LIST = process.argv[3] || 'C:/Program Files (x86)/Steam/steamapps/common/X-Plane 12/Aircraft$1Tu154M/plugins/sasl/data/modules/Custom Module/switch_anim_list.lua';
const X = path.join(dir, 'TU154M_2024_interior.xml');
let xml = fs.readFileSync(X, 'utf8');
const lua = fs.readFileSync(LIST, 'utf8');
const lv = d => d.startsWith('tu154b2/custom/') ? 'T154_' + d.slice(15).replace(/\//g, '_') : 'T154X_' + d.replace(/\//g, '_');
const esc = s => s.replace(/[.*+?^${}()|[\]\\]/g, '\\$&');
let n = 0, skipped = [];
for (const m of lua.matchAll(/\{ cap = "([^"]+)", sw = "([^"]+)"/g)) {
  const cap = lv(m[1]), sw = lv(m[2]);
  if (!xml.includes(`L:${cap}, number`)) continue;
  const toggle = `(L:${sw}, number) 1 == if{ 0 } els{ 1 } (&gt;L:${sw}, number)`;
  if (!xml.includes(toggle)) { skipped.push(sw); continue; }
  // cover zone: LeftSingle / Lock toggles the cap
  const capTog = `(L:${cap}, number) 1 == if{ 0 } els{ 1 } (&gt;L:${cap}, number)`;
  const neu = `(L:${cap}, number) 0 == if{ 1 (&gt;L:${cap}, number) } els{ ${toggle} }`;
  let hit = 0;
  for (const ev of ['LeftSingle', 'Lock']) {
    const re = new RegExp(esc(`(M:Event) '${ev}' scmi 0 == if{ ${capTog} quit }`), 'g');
    xml = xml.replace(re, () => { hit++; return `(M:Event) '${ev}' scmi 0 == if{ ${neu} quit }`; });
  }
  if (hit) n++;
}
// tooltips of the cover zones
let t = 0;
xml = xml.replace(/ \(click: open\/close cover\)/g, () => { t++; return ' (left: open cover, then flip switch; right-click: close cover)'; });
fs.writeFileSync(X, xml);
console.log(`fix_guard_lclick: ${n} guard covers now flip their switch when open; ${t} tooltips; skipped (not 0/1 toggle): ${skipped.length}${skipped.length ? ' ' + skipped.join(', ') : ''}`);
