// fm_tune_1204.js [--community] : 04/12 night flight-test calibration of the MSFS flight model to the real Tu-154M
// (practical aerodynamics book 1997 tables 1 / 4 / 5) and the X-Plane tu154-M lift curves (RC7 circuit traces):
//   - clean lift table: XP body-alpha slope 0.058/deg (CL 0.144 at 0), AUASP point CL 0.80 ~11.3 deg (book V_AUASP
//     320 km/h at 80 t), CLmax 1.01 at 15.5 deg (book Vs 285 km/h at 80 t). MSFS adds ~0.10 (tail/body) to the table.
//   - flap lift per detent: XP CL at alpha 0 (f15 0.53, f28 0.76, f36 0.81, f45 0.98)
//   - induced drag x2.4 (MSFS e_eff ~2.6 measured; book clean Kmax 16.5 at CL 0.6), slat drag 0.071 -> ~0.008,
//     TE flap drag scaled to the book polars (f28 gear up CD0 ~0.076, f45 gear down 0.138, Kmax 7 / 5.6)
//   - D-30KU-154 spool: idle -> take-off ~10 s (fuel flow controller gains)
// Values are set by key (idempotent). Writes project/PackageSources; --community also the installed package (+ layout.json).
'use strict';
const fs = require('fs'), path = require('path');
const ROOT = path.join(__dirname, '..');
const REL = 'SimObjects/Airplanes/TU154M_2024/common/config';
const T = require('./fm_tune_values.json');
function setKey(txt, section, key, val) {
  const eol = txt.includes('\r\n') ? '\r\n' : '\n';   // keep the generator's line endings
  const lines = txt.split(/\r?\n/); let sec = null, done = false;
  for (let i = 0; i < lines.length; i++) {
    const m = lines[i].match(/^\s*\[([^\]]+)\]/); if (m) { sec = m[1]; continue; }
    if (sec !== section) continue;
    const k = lines[i].match(/^\s*([A-Za-z0-9_.\-]+)\s*=/);
    if (k && k[1] === key) { lines[i] = `${key} = ${val}`; done = true; break; }
  }
  if (!done) throw new Error(`[${section}] ${key} not found`);
  return lines.join(eol);
}
function apply(dir) {
  for (const [file, sections] of Object.entries(T.files)) {
    const p = path.join(dir, REL, file); let t = fs.readFileSync(p, 'utf8');
    for (const [sec, kv] of Object.entries(sections)) for (const [k, v] of Object.entries(kv)) t = setKey(t, sec, k, v);
    fs.writeFileSync(p, t); console.log('fm_tune: ' + p);
  }
}
apply(path.join(ROOT, 'project/PackageSources'));
if (process.argv.includes('--community')) {
  const PKG = path.join(process.env.APPDATA, 'Microsoft Flight Simulator 2024/Packages/Community/tu154m-fs');
  apply(PKG);
  const L = JSON.parse(fs.readFileSync(path.join(PKG, 'layout.json'), 'utf8'));
  for (const file of Object.keys(T.files)) {
    const r = REL + '/' + file, st = fs.statSync(path.join(PKG, r)), e = L.content.find(x => x.path.toLowerCase() === r.toLowerCase());
    e.size = st.size; e.date = Number(BigInt(Math.round(st.mtimeMs)) * 10000n + 116444736000000000n);
  }
  fs.writeFileSync(path.join(PKG, 'layout.json'), JSON.stringify(L, null, 2));
  const M = JSON.parse(fs.readFileSync(path.join(PKG, 'manifest.json'), 'utf8'));
  M.total_package_size = String(L.content.reduce((a, x) => a + x.size, 0) + fs.statSync(path.join(PKG, 'layout.json')).size).padStart(20, '0');
  fs.writeFileSync(path.join(PKG, 'manifest.json'), JSON.stringify(M, null, 2));
  console.log('fm_tune: installed package + layout.json updated');
}
