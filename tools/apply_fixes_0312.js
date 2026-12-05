// Apply the 03/12 evening fixes to the INSTALLED aircraft + systems app (run only with MSFS and the exe closed):
//   - cockpit: only left click (and right click on knobs) acts - IMDrag/Lock removed (tools/fix_left_only.js)
//   - sound: gear-airflow / air-con / landing-light / de-ice loops get a volume (L:T154SND_*_G) instead of full volume
//   - flight_model.cfg: aileron_to_spoileron_gain 1 (copied from project/)
//   - exe (native/build/br_merge): slats retract again, aileron Mach schedule + booster lag, sound levels,
//     MSFS trim keys/buttons/wheels drive the Tu-154 trim motors (sc_keys.cpp + trimmers.cpp)
//   - cockpit: HSI (PNP) course / heading knob click zones moved in front of the knobs (tools/fix_knob_zone_depth.js)
//   - fonts: own t154_seg7.ttf / t154_morse.ttf added (the new exe uses them instead of digital7 / morse; Verdana ->
//     Inter, AVIA -> DejaVu Sans Mono, both already in the package)
// Usage: node tools/apply_fixes_0312.js            Backups: Documents/Tu154M_MSFS_backup_0410_comp/apply_0312/
'use strict';
const fs = require('fs'), path = require('path'), cp = require('child_process'), os = require('os');
const ROOT = path.join(__dirname, '..');
// node tools/apply_fixes_0312.js <package folder>   = apply to a release staging copy instead (no exe install, no sim check)
const STAGE = process.argv[2] ? path.resolve(process.argv[2]) : null;
if (!STAGE) {
  const running = cp.execSync('tasklist /FO CSV /NH', { encoding: 'utf8' });
  for (const p of ['FlightSimulator2024.exe', 'Tu154M_Systems.exe', 'fspackagetool.exe'])
    if (running.toLowerCase().includes('"' + p.toLowerCase() + '"')) { console.error(`apply_fixes_0312: ${p} is running - close it first`); process.exit(2); }
}
const PKG = STAGE || path.join(process.env.APPDATA, 'Microsoft Flight Simulator 2024/Packages/Community/tu154m-fs');
const COMMON = 'SimObjects/Airplanes/TU154M_2024/common';
const BK = path.join(os.homedir(), 'Documents/Tu154M_MSFS_backup_0410_comp', STAGE ? 'apply_0312_stage' : 'apply_0312');
fs.mkdirSync(BK, { recursive: true });
const rels = [COMMON + '/model/TU154M_2024_interior.xml', COMMON + '/sound/sound.xml', COMMON + '/config/flight_model.cfg',
  COMMON + '/model/x0_TU154M_2024_interior.gltf', COMMON + '/model/x0_TU154M_2024_interior.bin', 'layout.json', 'manifest.json'];
const CHANGED = rels.slice(0, 5);
for (const r of rels) { const d = path.join(BK, r.replace(/\//g, '__')); if (!fs.existsSync(d)) fs.copyFileSync(path.join(PKG, r), d); }
const BIN = path.join(process.env.LOCALAPPDATA, 'Tu154M_Systems/bin/Tu154M_Systems.exe');
if (!STAGE && !fs.existsSync(path.join(BK, "Tu154M_Systems.exe"))) fs.copyFileSync(BIN, path.join(BK, "Tu154M_Systems.exe"));

// 1. cockpit clicks (left click only) + HSI course / heading knob zones in front of the knobs
console.log(cp.execFileSync('node', [path.join(ROOT, 'tools/fix_left_only.js'), path.join(PKG, COMMON, 'model')], { encoding: 'utf8' }).trim());
console.log(cp.execFileSync('node', [path.join(ROOT, 'tools/fix_knob_zone_depth.js'), path.join(PKG, COMMON, 'model')], { encoding: 'utf8' }).trim());
// 2. sound levels
const sx = path.join(PKG, COMMON, 'sound/sound.xml');
let s = fs.readFileSync(sx, 'utf8'), n = 0;
for (const id of ['gear_noise', 'air_cond', 'lights_noise', 'deice_air']) {
  if (s.includes(`T154SND_${id}_G`)) continue;
  const re = new RegExp('(LocalVar="T154SND_' + id + '_LP"[^>]*><Range LowerBound="0.5" UpperBound="1.5"/>)(</Sound>)');
  s = s.replace(re, (m, a, b) => { n++; return a + `<VolumeCurve LocalVar="T154SND_${id}_G"><Point SimValue="0" Output="0"/><Point SimValue="1" Output="100"/></VolumeCurve>` + b; });
}
fs.writeFileSync(sx, s);
console.log(`sound.xml: ${n} level curves added`);
// 3. flight model
fs.copyFileSync(path.join(ROOT, 'project/PackageSources', COMMON, 'config/flight_model.cfg'), path.join(PKG, COMMON, 'config/flight_model.cfg'));
// 3b. own display fonts (the new exe draws DME / ILS / TCAS digits and NVU Morse idents with them; GPL pass 03/12)
const CMREL = 'html_ui/Pages/VCockpit/Instruments/TU154M/SASL/xp/Aircraft/tu154m/plugins/sasl/data/modules/Custom Module/';
for (const f of ['t154_seg7.ttf', 't154_morse.ttf']) {
  fs.copyFileSync(path.join(ROOT, 'project/PackageSources', CMREL + f), path.join(PKG, CMREL + f));
  CHANGED.push(CMREL + f);
}
// 4. layout.json / manifest sizes
const L = JSON.parse(fs.readFileSync(path.join(PKG, 'layout.json'), 'utf8'));
for (const r of CHANGED) if (!L.content.find(x => x.path === r)) L.content.push({ path: r, size: 0, date: 0 });
for (const r of CHANGED) {
  const st = fs.statSync(path.join(PKG, r)), e = L.content.find(x => x.path === r);
  if (!e) throw new Error('layout.json has no ' + r);
  e.size = st.size; e.date = Number(BigInt(Math.round(st.mtimeMs)) * 10000n + 116444736000000000n);
}
fs.writeFileSync(path.join(PKG, 'layout.json'), JSON.stringify(L, null, 2));
const M = JSON.parse(fs.readFileSync(path.join(PKG, 'manifest.json'), 'utf8'));
M.total_package_size = String(L.content.reduce((a, x) => a + x.size, 0) + fs.statSync(path.join(PKG, 'layout.json')).size).padStart(20, '0');
fs.writeFileSync(path.join(PKG, 'manifest.json'), JSON.stringify(M, null, 2));
// 5. systems app
if (!STAGE) fs.copyFileSync(path.join(ROOT, "native/build/br_merge/Tu154M_Systems.exe"), BIN);
console.log('apply_fixes_0312: done (backups in ' + BK + '). Start Tu154M_Systems.exe, then MSFS.');
