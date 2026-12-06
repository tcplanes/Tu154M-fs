// Post-pass (06/12 user: "hold the arrow on the com radios to speed up the tuning"): the VHF tuning knob zones
// (L:T154C_t154_vhf_* counters, left = down, right = up) also set a HELD flag L:T154R_<command> on press and clear it on
// release / leave; sys/misc/vhf_hold.cpp repeats the command while the flag is held (after 0.45 s, faster after 1.5 s).
// Handles both the compact (project) and the pretty-printed &apos; (built package) XML. Idempotent (marker = L:T154R_).
// Run after fix_clicks / fix_hold. Usage: node tools/fix_vhf_hold.js <model dir>
const fs = require('fs'), path = require('path');
const X = path.join(process.argv[2], 'TU154M_2024_interior.xml');
let xml = fs.readFileSync(X, 'utf8');
let n = 0;
const reL = /(?:'|&apos;)LeftSingle(?:'|&apos;) scmi 0 == if\{ /g, reR = /(?:'|&apos;)RightSingle(?:'|&apos;) scmi 0 == if\{ /g;
xml = xml.replace(/<MouseRect>([\s\S]*?)<\/MouseRect>/g, (all, body) => {
  if (!/T154C_t154_vhf_/.test(body) || body.includes('L:T154R_')) return all;
  const left = body.match(/(?:'|&apos;)LeftSingle(?:'|&apos;) scmi 0 == if\{ \(L:T154C_(t154_vhf_[a-z0-9_]+), number\)/);
  const right = body.match(/(?:'|&apos;)RightSingle(?:'|&apos;) scmi 0 == if\{ \(L:T154C_(t154_vhf_[a-z0-9_]+), number\)/);
  if (!left || !right) return all;
  const L = left[1], R = right[1];
  const q = body.includes('&apos;') ? '&apos;' : "'";
  let b = body.replace(/(<IMMouseFlagsInstances>\s*<IMDefault>)([^<]*)(<\/IMDefault>)/, (m, a, f, c) => a + f + '+LeftRelease+RightRelease+Leave' + c);
  b = b.replace(reL, m => `${m}1 (&gt;L:T154R_${L}, number) `);
  b = b.replace(reR, m => `${m}1 (&gt;L:T154R_${R}, number) `);
  const clr = `0 (&gt;L:T154R_${L}, number) 0 (&gt;L:T154R_${R}, number) quit }`;
  const add = ` (M:Event) ${q}LeftRelease${q} scmi 0 == if{ ${clr} (M:Event) ${q}RightRelease${q} scmi 0 == if{ ${clr} (M:Event) ${q}Leave${q} scmi 0 == if{ ${clr}`;
  b = b.replace(/(<CallbackCode>\s*<IMCodeInstances>\s*<IMDefault>[^<]*)(<\/IMDefault>)/, (m, a, c) => a + add + c);
  n++;
  return `<MouseRect>${b}</MouseRect>`;
});
fs.writeFileSync(X, xml);
console.log(`fix_vhf_hold: ${n} VHF knob zones`);
