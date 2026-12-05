// COORD post-pass (01/12 night, user test 2: "the switches with guards do not work").
// xp154 coupled guards (switch_anim_list.lua guards, coupled = true): the aircraft logic holds the switch at its safe
// position while the cover is shut (if cap == 0 then set(sw, safe)). In X-Plane the shut cover's manipulator sits in
// front of the lever; in MSFS the lever's MouseRect can win the pick -> the click toggles the switch, the logic reverts
// it, nothing seems to happen and the cover never opens. Now a click on such a switch with its cover shut LIFTS THE
// COVER (as a real crew member would); with the cover open the switch works as before.
// Usage: node tools/fix_guards.js <model dir> [switch_anim_list.lua]   (idempotent)
const fs = require('fs'), path = require('path');
const dir = process.argv[2];
const LIST = process.argv[3] || 'C:/Program Files (x86)/Steam/steamapps/common/X-Plane 12/Aircraft$1Tu154M/plugins/sasl/data/modules/Custom Module/switch_anim_list.lua';
const X = path.join(dir, 'TU154M_2024_interior.xml');
let xml = fs.readFileSync(X, 'utf8');
const bk = path.join(__dirname, '..', 'backup_fixclicks', 'TU154M_2024_interior.pre_guards.xml');
if (!fs.existsSync(bk)) fs.copyFileSync(X, bk);
const lua = fs.readFileSync(LIST, 'utf8');
const guards = [];
for (const m of lua.matchAll(/\{ cap = "([^"]+)", sw = "([^"]+)", safe = ([-\d.]+),[^}]*coupled = (true|false) \}/g))
  if (m[4] === 'true') guards.push({ cap: m[1], sw: m[2] });
// dataref -> L:var as the cockpit XML names it (T154_<rest of tu154b2/custom/...>, else T154X_<dataref>)
const lv = d => d.startsWith('tu154b2/custom/') ? 'T154_' + d.slice(15).replace(/\//g, '_') : 'T154X_' + d.replace(/\//g, '_');
let n = 0, miss = [];
for (const g of guards) {
  const sw = lv(g.sw), cap = lv(g.cap);
  if (!xml.includes(`L:${cap}, number`)) { miss.push('cap ' + cap); continue; }
  const pre = `(M:Event) 'LeftSingle' scmi 0 == (M:Event) 'Lock' scmi 0 == or (L:${cap}, number) 0 == and if{ 1 (&gt;L:${cap}, number) quit } `;
  let hit = 0;
  xml = xml.replace(/<(IMDefault|IMDrag)>([^<]*)<\/\1>/g, (all, tag, code) => {
    if (!code.includes(`(&gt;L:${sw}, number)`) || code.includes(`(&gt;L:${cap}, number)`)) return all;
    hit++;
    return `<${tag}>${pre}${code}</${tag}>`;
  });
  if (hit) n++; else if (!xml.includes(pre)) miss.push('sw ' + sw);
}
fs.writeFileSync(X, xml);
console.log(`fix_guards: ${guards.length} coupled guards, ${n} switches now lift a shut cover first`);
if (miss.length) console.log('not found: ' + miss.join(', '));
