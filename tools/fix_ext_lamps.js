// fix_ext_lamps.js - exterior model post-pass (03/12 user flight report: "glowing pair under the nose, odd geometry").
// xp154 drives its retractable landing lamps through X-Plane gear slots 3..6 (lights_system/ext_lights.lua:
// acf_gear_deploy[3]/[5] = left nose/wing lamp, [4]/[6] = right, 0..1 at 0.1/s from the landing-light extend switches).
// The converter mapped those anims to A:GEAR CENTER/LEFT/RIGHT POSITION, so with the gear down every lamp hung out
// 85 deg (lit by the taxi switches) on the ground. The native exe already computes the same values
// (sys/lights/ext_lights.cpp -> tu154b2/custom/anim/light_open_left/right); contract/ext_drefs.csv exports them as
// L:T154_anim_light_open_left/right (gen_core EXT-1). This pass points the four anims there (stowed while the exe is
// not publishing).
//   node tools\fix_ext_lamps.js [model dir] [--dry]        idempotent
'use strict';
const fs = require('fs'), path = require('path');
const args = process.argv.slice(2);
const DIR = args.find(a => !a.startsWith('--')) || path.join(__dirname, '..', 'project/PackageSources/SimObjects/Airplanes/TU154M_2024/common/model');
const DRY = args.includes('--dry');
const XML = path.join(DIR, 'TU154M_2024_ext.xml');
let xml = fs.readFileSync(XML, 'utf8');
const SIDE = { 3: 'left', 5: 'left', 4: 'right', 6: 'right' };
let n = 0, done = 0;
xml = xml.replace(/(<ANIM_NAME>XP_sim_aircraft_parts_acf_gear_deploy_([3-6])<\/ANIM_NAME>\s*<ANIM_CODE>)([^<]*)(<\/ANIM_CODE>)/g, (m, a, idx, code, z) => {
  const lv = `L:T154_anim_light_open_${SIDE[idx]}`;
  if (code.includes(lv)) { done++; return m; }
  const tail = code.match(/\s(-?[\d.]+ - -?[\d.]+ \/ [\d.]+ \* 0 max [\d.]+ min)\s*$/);
  if (!tail) throw new Error('unexpected code for gear_deploy_' + idx + ': ' + code);
  n++;
  console.log(`  gear_deploy_${idx}: ${code.trim()}  ->  ${lv}`);
  return `${a}(L:T154_HOST_READY) if{ (${lv}) } els{ 0 } ${tail[1]}${z}`;
});
console.log(`landing lamp anims rewritten ${n}, already done ${done}` + (DRY ? ' (dry run)' : ''));
if (n + done !== 4) { console.error('expected 4 acf_gear_deploy_3..6 anims, found ' + (n + done)); process.exit(1); }
if (!DRY && n) fs.writeFileSync(XML, xml);
