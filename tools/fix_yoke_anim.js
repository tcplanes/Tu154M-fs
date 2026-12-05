#!/usr/bin/env node
// fix_yoke_anim.js <model folder> - the cockpit yoke / pedals animate from the pilot's raw input that the systems app
// publishes (L:T154_YOKE_IN_X / _Y / _Z, same units and sign as A:YOKE X/Y POSITION and A:RUDDER PEDAL POSITION),
// instead of the MSFS control position. The yoke then follows the hand at once while the control surfaces lag behind
// through the booster model (absu_servo.cpp; 03/12 user: "the yoke moves, but controls physically take longer time to
// respond"). Only ANIM_CODE is touched. Idempotent.
'use strict';
const fs = require('fs'), path = require('path');
const dir = process.argv[2];
if (!dir) { console.error('usage: fix_yoke_anim.js <model folder>'); process.exit(2); }
const xp = path.join(dir, fs.readdirSync(dir).find(f => /_interior\.xml$/i.test(f)));
let x = fs.readFileSync(xp, 'utf8'), n = 0;
const MAP = [['(A:YOKE Y POSITION, percent over 100)', '(L:T154_YOKE_IN_Y, number)'],
  ['(A:YOKE X POSITION, percent over 100)', '(L:T154_YOKE_IN_X, number)'],
  ['(A:RUDDER PEDAL POSITION, percent over 100)', '(L:T154_YOKE_IN_Z, number)']];
x = x.replace(/<ANIM_CODE>[^<]*<\/ANIM_CODE>/g, (m) => {
  let r = m;
  for (const [a, b] of MAP) if (r.includes(a)) { r = r.split(a).join(b); n++; }
  return r;
});
fs.writeFileSync(xp, x);
console.log(`fix_yoke_anim: ${n} yoke / pedal animations now follow the raw pilot input`);
