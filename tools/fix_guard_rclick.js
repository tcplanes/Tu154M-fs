// COORD post-pass (02/12 user test: "cannot close guarded switches, SAU STU not operable"): an open cover's click zone sits
// behind its switch's zone, so the cover could not be shut again. RIGHT CLICK on a guarded switch or on its cover now
// toggles the cover (all guards of switch_anim_list.lua). Usage: node tools/fix_guard_rclick.js <model dir> [list] (idempotent)
const fs = require('fs'), path = require('path');
const dir = process.argv[2];
const LIST = process.argv[3] || 'C:/Program Files (x86)/Steam/steamapps/common/X-Plane 12/Aircraft$1Tu154M/plugins/sasl/data/modules/Custom Module/switch_anim_list.lua';
const X = path.join(dir, 'TU154M_2024_interior.xml');
let xml = fs.readFileSync(X, 'utf8');
const lua = fs.readFileSync(LIST, 'utf8');
const lv = d => d.startsWith('tu154b2/custom/') ? 'T154_' + d.slice(15).replace(/\//g, '_') : 'T154X_' + d.replace(/\//g, '_');
let n = 0, z = 0;
for (const m of lua.matchAll(/\{ cap = "([^"]+)", sw = "([^"]+)"/g)) {
  const cap = lv(m[1]), sw = lv(m[2]);
  if (!xml.includes(`L:${cap}, number`)) continue;
  const pre = `(M:Event) 'RightSingle' scmi 0 == if{ (L:${cap}, number) 0 == (&gt;L:${cap}, number) quit } `;
  let hit = 0;
  xml = xml.replace(/<IMDefault>([^<]*)<\/IMDefault>/g, (all, code) => {
    if (code.includes(pre)) return all;
    if (!code.includes(`(&gt;L:${sw}, number)`) && !code.includes(`(&gt;L:${cap}, number)`)) return all;
    hit++; return `<IMDefault>${pre}${code}</IMDefault>`;
  });
  if (hit) { n++; z += hit; }
}
fs.writeFileSync(X, xml);
console.log(`fix_guard_rclick: ${n} guards, ${z} click zones`);
// mouse flags: the MouseRect must listen to RightSingle
let xf = fs.readFileSync(X, 'utf8'), f = 0;
xf = xf.replace(/<MouseRect>[\s\S]*?<\/MouseRect>/g, b => {
  if (!b.includes("'RightSingle' scmi 0 == if{ (L:")) return b;
  return b.replace(/<IMMouseFlagsInstances><IMDefault>([^<]*)<\/IMDefault>/, (a, fl) => fl.includes('RightSingle') ? a : (f++, `<IMMouseFlagsInstances><IMDefault>${fl}+RightSingle</IMDefault>`));
});
fs.writeFileSync(X, xf);
console.log(`fix_guard_rclick: RightSingle flag on ${f} MouseRects`);
