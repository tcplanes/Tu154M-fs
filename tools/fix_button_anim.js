// COORD post-pass (02/12 user test: "push buttons are clicked not into, but out; when holding the button keep it pressed
// (SOGLASOVANIE / TKS align)"):
//  1. the release latch writes -77 (datarefs) / -1 (commands) into the L:var that also drives the button animation ->
//     the anim went to its most-out key. Every ANIM_CODE that reads such an L:var now clamps it at 0 first.
//  2. momentary buttons released on 'Leave' too: the click proxy is a child of the moving button, so the press itself could
//     fire Leave while the mouse was still held. Release now only on LeftRelease / Unlock (MSFS keeps delivering mouse
//     events to the pressed MouseRect). Usage: node tools/fix_button_anim.js <model dir> (idempotent)
const fs = require('fs'), path = require('path');
const X = path.join(process.argv[2], 'TU154M_2024_interior.xml');
let xml = fs.readFileSync(X, 'utf8');
const marked = new Set();
for (const m of xml.matchAll(/-(?:77|1) \(&gt;L:(T154[A-Z]*_[A-Za-z0-9_]+), number\)/g)) marked.add(m[1]);
let a = 0;
xml = xml.replace(/<ANIM_CODE>\(L:(T154[A-Z]*_[A-Za-z0-9_]+), number\) (?!0 max )/g, (all, v) => marked.has(v) ? (a++, `<ANIM_CODE>(L:${v}, number) 0 max `) : all);
let r = 0;
xml = xml.split("(M:Event) 'LeftRelease' scmi 0 == (M:Event) 'Leave' scmi 0 == or if{").join("(M:Event) 'LeftRelease' scmi 0 == if{");
xml = xml.split("(M:Event) 'Unlock' scmi 0 == (M:Event) 'Leave' scmi 0 == or if{").join("(M:Event) 'Unlock' scmi 0 == if{");
r = (fs.readFileSync(X, 'utf8').match(/'Leave' scmi 0 == or if\{/g) || []).length;
fs.writeFileSync(X, xml);
console.log(`fix_button_anim: ${marked.size} latched L:vars, ${a} anim codes clamped, ${r} Leave releases removed`);
