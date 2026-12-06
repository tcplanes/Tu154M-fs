// fix_msrp_dials.js - model post-pass (06/12 user: "MSRP date/time/flight # impossible to control ... no rhyme or reason to
// the way numbers moved ... could we have regular mouse wheel change"). The MSRP digit wheels (date, month, year, flight
// number) came from X-Plane drag_axis manipulators: LeftDrag added 110 x the vertical mouse movement, so a small drag
// skipped several digits and left fractional values. Each wheel is now a plain counter:
//   mouse wheel up / left click = +1, mouse wheel down / right click = -1, wrapping 0..9 (the core wraps 0..9 as well).
// Idempotent (marker: the mouse flags LeftSingle+RightSingle+WheelUp+WheelDown+Leave). Run after fix_clicks / fix_hold / fix_left_only (they rebuild the
// click components), before fix_anim_extrap is irrelevant (it does not touch MouseRects).
//   node tools\fix_msrp_dials.js <model dir> [--dry]
'use strict';
const fs = require('fs'), path = require('path');
const dir = process.argv[2];
if (!dir || !fs.existsSync(dir)) { console.error('usage: node fix_msrp_dials.js <model dir> [--dry]'); process.exit(2); }
const DRY = process.argv.includes('--dry');
const XML = path.join(dir, 'TU154M_2024_interior.xml');
let xml = fs.readFileSync(XML, 'utf8');
const DIALS = ['date_ten', 'date_one', 'month_ten', 'month_one', 'year_ten', 'year_one', 'route_hun', 'route_ten', 'route_one'];
let n = 0, done = 0;
for (const d of DIALS) {
  const L = `L:T154_switchers_eng_msrp_${d}, number`;
  const re = new RegExp(`(<MouseRect>\\s*<IMCursorsInstances><IMDefault><Cursor>)[^<]*(</Cursor></IMDefault></IMCursorsInstances>\\s*<IMMouseFlagsInstances><IMDefault>)[^<]*(</IMDefault></IMMouseFlagsInstances>\\s*<IMTooltipsInstances>.*?</IMTooltipsInstances>\\s*<CallbackCode><IMCodeInstances><IMDefault>)([^<]*)(</IMDefault>)`, 's');
  // find the MouseRect whose callback writes this dial
  let found = false;
  xml = xml.replace(/<MouseRect>[\s\S]*?<\/MouseRect>/g, mr => {
    if (found || !mr.includes(`(&gt;${L})`) || !mr.includes("'WheelUp'")) return mr;
    found = true;
    if (mr.includes('LeftSingle+RightSingle+WheelUp+WheelDown+Leave')) { done++; return mr; }
    const up = `(${L}) near 11 + 10 % (&gt;${L})`;
    const dn = `(${L}) near 19 + 10 % (&gt;${L})`;
    const code = `(M:Event) 'WheelUp' scmi 0 == (M:Event) 'LeftSingle' scmi 0 == or if{ ${up} quit } ` +
                 `(M:Event) 'WheelDown' scmi 0 == (M:Event) 'RightSingle' scmi 0 == or if{ ${dn} quit }`;
    const out = mr.replace(re, (m, a, b, c, _old, e) => `${a}Hand${b}LeftSingle+RightSingle+WheelUp+WheelDown+Leave${c}${code}${e}`);
    if (out !== mr) n++;
    else console.error('  pattern mismatch for', d);
    return out;
  });
  if (!found) console.error('  no click component for', d);
}
console.log(`msrp dials: ${n} rewritten, ${done} already done`);
if (!DRY && n) fs.writeFileSync(XML, xml);
