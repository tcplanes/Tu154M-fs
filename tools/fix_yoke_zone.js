#!/usr/bin/env node
// fix_yoke_zone.js <model folder> - removes click components whose zones block other controls from the pilot eye:
//   - "YOKE" mouse-drag zones (captain m208, F/O m204): a 10 cm square over each yoke hub, exactly in the line of sight
//     to both PNP (HSI) course / heading knobs, so MSFS gave every knob click to the yoke (03/12 user: "HSI HDG / COURSE
//     clickspots DO NOT WORK"; ray cast with the yoke posed: m208_clk at t 0.60, knob zones m428/m429 at t 1.0).
//     Dragging the yoke with the mouse is not needed (hardware / MSFS controls fly the aircraft).
//   - "switchers spu 4 power" (m463): a zone inside the captain's seat model with no visible switch, in front of the
//     left side-console light rheostats (m298 int / m300 flood; 03/12 user: "this light does not work"). Nothing in the
//     systems app reads switchers/spu_4_power.
// The invisible _clk meshes stay and are inert without a MouseRect. Idempotent. Run after the other click post-passes.
'use strict';
const fs = require('fs'), path = require('path');
const dir = process.argv[2];
if (!dir) { console.error('usage: fix_yoke_zone.js <model folder>'); process.exit(2); }
// [component id pattern, tooltip]: m462 is the real SPU-4 switch on the side console and stays
const KILL = [['CLICK_[^"]*', 'YOKE'], ['CLICK_tu154_cockpit_m463', 'switchers spu 4 power']];
const xp = path.join(dir, fs.readdirSync(dir).find(f => /_interior\.xml$/i.test(f)));
let x = fs.readFileSync(xp, 'utf8'), n = 0;
const esc = (s) => s.replace(/[.*+?^${}()|[\]\\]/g, '\\$&');
for (const [id, tip] of KILL) {
  const re = new RegExp('[ \\t]*<Component ID="' + id + '" Node="[^"]*">(?:(?!</Component>)[\\s\\S])*?<TooltipID>' + esc(tip) +
    '</TooltipID>[\\s\\S]*?</Component>\\r?\\n?', 'g');
  x = x.replace(re, () => { n++; return ''; });
}
fs.writeFileSync(xp, x);
console.log(`fix_yoke_zone: ${n} blocking click zones removed (yoke drag, SPU-4 power)`);
