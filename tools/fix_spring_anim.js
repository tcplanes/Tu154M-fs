// 03/12 post-pass (user: FE "switches do not work when pulled downwards" - APU air bleed, KRANY PODDUVA left/right).
// fix_button_anim.js clamps every ANIM_CODE whose L:var ever receives -1 or -77 with "0 max" (hides the release latch).
// For dataref L:vars (T154_ / T154X_) -1 is a REAL position: the down half of 3-position / spring toggles. The clamp froze
// those levers at centre when pulled down (the value -1 still reached the systems, the lever never moved).
// Fix: for those L:vars "0 max " -> "d -1.5 &gt; * " (keeps -1, still hides -77 -> 0). Command L:vars (T154C_, release
// marker -1) keep the clamp. L:vars that are also written below -1 (other than -77) are left alone.
// Usage: node tools/fix_spring_anim.js <model dir> [--dry]   (idempotent; run AFTER fix_button_anim.js - a rerun of
// fix_button_anim re-adds "0 max " in front; this pass strips it again)
const fs = require('fs'), path = require('path');
const X = path.join(process.argv[2], 'TU154M_2024_interior.xml');
const DRY = process.argv.includes('--dry');
let xml = fs.readFileSync(X, 'utf8');
const writes = {};
for (const m of xml.matchAll(/(-?\d+(?:\.\d+)?) \(&gt;L:(T154[A-Z]*_[A-Za-z0-9_]+), number\)/g)) (writes[m[2]] = writes[m[2]] || new Set()).add(+m[1]);
const springs = Object.keys(writes).filter(v => !v.startsWith('T154C_') && writes[v].has(-1) && ![...writes[v]].some(x => x < -1 && x !== -77));
let fixed = 0, kept = 0; const list = [];
for (const v of springs) {
  const re = new RegExp(`<ANIM_CODE>\\(L:${v}, number\\) (?:0 max )?(?:d -1\\.5 &gt; \\* )?(?:0 max )?`, 'g');
  xml = xml.replace(re, all => {
    const want = `<ANIM_CODE>(L:${v}, number) d -1.5 &gt; * `;
    if (all === want) { kept++; return all; }
    if (!/0 max /.test(all)) return all;   // anim never clamped: nothing to undo
    fixed++; list.push(v); return want;
  });
}
console.log(`fix_spring_anim: ${springs.length} dataref L:vars with a -1 position, ${fixed} anim codes unclamped, ${kept} already ok`);
if (list.length) console.log('  ' + list.join(' '));
if (!DRY && fixed) fs.writeFileSync(X, xml);
