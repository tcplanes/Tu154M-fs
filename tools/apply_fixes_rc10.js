// Apply the 03/12 late-evening fixes to the INSTALLED aircraft + systems app (run only with MSFS and the exe closed):
//   - HSI (PNP) course / heading knobs: the yoke mouse-drag zones (and a phantom SPU-4 zone inside the captain's seat that
//     covered the left side-console light rheostats) removed (tools/fix_yoke_zone.js)
//   - yoke / pedals animate from the raw pilot input L:T154_YOKE_IN_X/Y/Z (tools/fix_yoke_anim.js); the exe moves the
//     surfaces through a slower booster with a rate limit (absu_servo.cpp, dataref absu/servo_lag)
//   - logo lights: lightdefs 12/13 (the xp154 generic[0] tail-logo lamps) were Type 8 (wing) -> Type 9 (logo); the exe now
//     sends LOGO_LIGHTS_SET from the tail light switch (fns.cpp generic_lights)
//   - toolbar menu: panel text fields hand the keyboard back to MSFS (FOCUS / UNFOCUS_INPUT_FIELD, blur on Enter / Esc /
//     mouse leave)
//   - exe (native/build/br_rc10): the above + EFB password "pilot" (login pilot / pilot)
//   NOT here: the paper note texture (ipad.png: "pass: pilot", "CLICK HERE TO HIDE YOKES") needs a package build
//   (fspackagetool converts it to KTX2).
// Usage: node tools/apply_fixes_rc10.js [package folder]    (folder = release staging copy: no exe install, no sim check)
'use strict';
const fs = require('fs'), path = require('path'), cp = require('child_process'), os = require('os');
const ROOT = path.join(__dirname, '..');
const STAGE = process.argv[2] ? path.resolve(process.argv[2]) : null;
if (!STAGE) {
  const running = cp.execSync('tasklist /FO CSV /NH', { encoding: 'utf8' }).toLowerCase();
  for (const p of ['FlightSimulator2024.exe', 'Tu154M_Systems.exe', 'fspackagetool.exe'])
    if (running.includes('"' + p.toLowerCase() + '"')) { console.error(`apply_fixes_rc10: ${p} is running - close it first`); process.exit(2); }
}
const PKG = STAGE || path.join(process.env.APPDATA, 'Microsoft Flight Simulator 2024/Packages/Community/tu154m-fs');
const COMMON = 'SimObjects/Airplanes/TU154M_2024/common';
const MENU = 'html_ui/InGamePanels/T154M_Menu/T154M_Menu.js';
const BK = path.join(os.homedir(), 'Documents/Tu154M_MSFS_backup_0410_comp', STAGE ? 'apply_rc10_stage' : 'apply_rc10');
fs.mkdirSync(BK, { recursive: true });
const CHANGED = [COMMON + '/model/TU154M_2024_interior.xml', COMMON + '/config/systems.cfg', MENU];
for (const r of [...CHANGED, 'layout.json', 'manifest.json']) {
  const d = path.join(BK, r.replace(/\//g, '__'));
  if (!fs.existsSync(d)) fs.copyFileSync(path.join(PKG, r), d);
}
const BIN = path.join(process.env.LOCALAPPDATA, 'Tu154M_Systems/bin/Tu154M_Systems.exe');
if (!STAGE && fs.existsSync(BIN) && !fs.existsSync(path.join(BK, 'Tu154M_Systems.exe'))) fs.copyFileSync(BIN, path.join(BK, 'Tu154M_Systems.exe'));

const MODEL = path.join(PKG, COMMON, 'model');
console.log(cp.execFileSync('node', [path.join(ROOT, 'tools/fix_yoke_zone.js'), MODEL], { encoding: 'utf8' }).trim());
console.log(cp.execFileSync('node', [path.join(ROOT, 'tools/fix_yoke_anim.js'), MODEL], { encoding: 'utf8' }).trim());
for (const r of [COMMON + '/config/systems.cfg', MENU]) fs.copyFileSync(path.join(ROOT, 'project/PackageSources', r), path.join(PKG, r));
// paper note texture, converted by the package build (project/Packages) - only when that build is newer than the PNG
const TEX = COMMON + '/texture/IPAD.PNG.KTX2', BUILT = path.join(ROOT, 'project/Packages/tu154m-fs');
const PNG = path.join(ROOT, 'project/PackageSources', COMMON, 'texture/ipad.png');
if (fs.existsSync(path.join(BUILT, TEX)) && fs.statSync(path.join(BUILT, TEX)).mtimeMs > fs.statSync(PNG).mtimeMs - 5000) {   // the build stamps the source's time
  for (const r of [TEX, TEX + '.json']) {
    const d = path.join(BK, r.replace(/\//g, '__'));
    if (!fs.existsSync(d)) fs.copyFileSync(path.join(PKG, r), d);
    fs.copyFileSync(path.join(BUILT, r), path.join(PKG, r));
    CHANGED.push(r);
  }
  console.log('note texture installed from the package build');
} else console.log('note texture: no package build newer than ipad.png - skipped');

const L = JSON.parse(fs.readFileSync(path.join(PKG, 'layout.json'), 'utf8'));
for (const r of CHANGED) {
  const st = fs.statSync(path.join(PKG, r)), e = L.content.find(x => x.path === r);
  if (!e) throw new Error('layout.json has no ' + r);
  e.size = st.size; e.date = Number(BigInt(Math.round(st.mtimeMs)) * 10000n + 116444736000000000n);
}
fs.writeFileSync(path.join(PKG, 'layout.json'), JSON.stringify(L, null, 2));
const M = JSON.parse(fs.readFileSync(path.join(PKG, 'manifest.json'), 'utf8'));
M.total_package_size = String(L.content.reduce((a, x) => a + x.size, 0) + fs.statSync(path.join(PKG, 'layout.json')).size).padStart(20, '0');
fs.writeFileSync(path.join(PKG, 'manifest.json'), JSON.stringify(M, null, 2));
if (!STAGE) fs.copyFileSync(path.join(ROOT, 'native/build/br_rc10/Tu154M_Systems.exe'), BIN);
console.log('apply_fixes_rc10: done (backups in ' + BK + '). Replace your Desktop Tu154M_Systems.exe with native/build/br_rc10/Tu154M_Systems.exe too.');
