// Gate for the Plane Maker quad model (pm_visibility_lib.js) against boxes measured on Panel_Preview_0.png (X-Plane's own render
// of the panel, x 0..3071, y 0..2047) and against SASL rects of the same instruments. Exit code = failures.
const fs = require('fs');
const { pmQuad } = require('./pm_visibility_lib.js');
const inst = JSON.parse(fs.readFileSync('%USERPROFILE%/Documents/Tu154M_MSFS/avi/work/pm_inst.json', 'utf8'));
const GEN = 'C:/Program Files (x86)/Steam/steamapps/common/X-Plane 12/Aircraft$1Tu154M/cockpit_3d/generic/';
const size = im => { const b = fs.readFileSync(GEN + im + '.png'); return [b.readUInt32BE(16), b.readUInt32BE(20)]; };
const bbox = i => { const q = pmQuad(i, size(i.image)); const xs = q.map(v => v[0]), ys = q.map(v => v[1]); return [Math.min(...xs), Math.min(...ys), Math.max(...xs), Math.max(...ys)]; };
let pass = 0, fail = 0;
function check(tag, i, want, tol) {
  const b = bbox(i), ok = b.every((v, k) => Math.abs(v - want[k]) <= tol);
  ok ? pass++ : fail++;
  console.log(`${ok ? 'PASS' : 'FAIL'} ${tag}: quad ${b.map(Math.round).join(',')} vs ${want.join(',')} (tol ${tol})`);
}
const find = (name, img, x) => inst.find(i => i.name === name && i.image === img && (x === undefined || i.pos[0] === x));
// measured on the preview (avi/work/crop.js, 100 px grid): black box 1503..2003 x 35..435 = TRANSAS black + glass_GNS
check('TRANSAS black (KONTUR/bg_black2 @1776,-59, CORNERS + SIZE 1.03)', find('black', 'KONTUR/bg_black2', 1776), [1503, 35, 2003, 435], 6);
check('glass_GNS (GLASS/glass SIZE 0.5, corners not scaled by SIZE)', find('glass_GNS', 'GLASS/glass'), [1503, 35, 2003, 435], 12);
// VBE face: SASL vbe_altimeter L {733,839,424,424}, R {1166,839,424,424} -> PM bg 448 px centred on the same centre
check('VBE L bg centre = SASL rect centre', find('VBE_TEST_BG', 'VBE2A/bg', 941), [945 - 226, 1051 - 226, 945 + 226, 1051 + 226], 8);
check('VBE R bg centre = SASL rect centre', find('VBE_TEST_BG', 'VBE2A/bg', 1373), [1378 - 226, 1051 - 226, 1378 + 226, 1051 + 226], 8);
// TCAS-2000 head: bg inside the black screen of Panel.png (1087..1357 x 228..382)
const tb = bbox(find('bg', 'TCAS/tcasbg')); const inside = tb[0] >= 1087 && tb[2] <= 1357 && tb[1] >= 228 && tb[3] <= 382;
inside ? pass++ : fail++; console.log(`${inside ? 'PASS' : 'FAIL'} TCAS head bg ${tb.map(Math.round).join(',')} inside the Panel.png screen 1087,228..1357,382`);
console.log(`RESULT pm_geom pass=${pass} fail=${fail}`);
process.exit(fail);
