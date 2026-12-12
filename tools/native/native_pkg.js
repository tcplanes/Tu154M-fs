'use strict';
const fs = require('fs');
const path = require('path');
const [src, out, wasm, spb] = process.argv.slice(2);
if (!src || !out || !wasm || !spb) { console.error('usage: node native_pkg.js <src pkg> <out dir> <wasm> <spb>'); process.exit(2); }
for (const f of [src, wasm, spb]) if (!fs.existsSync(f)) { console.error('missing: ' + f); process.exit(3); }
if (fs.existsSync(out)) fs.rmSync(out, { recursive: true, force: true });

const TITLE = 'Tu154M for MSFS';
const CLASSIC = !fs.existsSync(path.join(src, 'SimObjects/Airplanes/TU154M_2024/common'));
const SO_REL = 'SimObjects/Airplanes/TU154M_NATIVE';
const PANEL_REL = CLASSIC ? `${SO_REL}/panel` : `${SO_REL}/common/panel`;
const SASL_OLD = 'html_ui/Pages/VCockpit/Instruments/TU154N/SASL/', SASL_NEW = 'html_ui/TU154N/';
const shortRel = r => r.startsWith('xp/Aircraft/tu154m/plugins/sasl/data/modules/Custom Module/') ? 'c/' + r.slice(59)
  : r.startsWith('xp/Aircraft/tu154m/') ? 'x/' + r.slice(19) : r;
const mapPath = rel => {
  let r = rel;
  if (r.startsWith('SimObjects/Airplanes/TU154M_2024/')) {
    r = SO_REL + '/' + r.slice('SimObjects/Airplanes/TU154M_2024/'.length);
    r = r.replace('/presets/TU154M/TU154M_2024/', '/presets/TU154M/TU154M_NATIVE/');
  }
  if (r.startsWith('html_ui/Pages/VCockpit/Instruments/TU154M/Bridge/')) return null;
  if (r.startsWith('html_ui/Pages/VCockpit/Instruments/TU154M/')) r = 'html_ui/Pages/VCockpit/Instruments/TU154N/' + r.slice('html_ui/Pages/VCockpit/Instruments/TU154M/'.length);
  if (r.startsWith(SASL_OLD)) r = SASL_NEW + shortRel(r.slice(SASL_OLD.length));
  if (r.startsWith('html_ui/InGamePanels/T154M_Menu/')) {
    if (r.endsWith('/T154M_Share.js')) return null;
    r = 'html_ui/InGamePanels/T154N_Menu/' + r.slice('html_ui/InGamePanels/T154M_Menu/'.length);
  }
  if (r === 'html_ui/icons/toolbar/ICON_TOOLBAR_T154M.svg') r = 'html_ui/icons/toolbar/ICON_TOOLBAR_T154N.svg';
  if (r.startsWith('InGamePanels/')) return null;
  if (r.startsWith(PANEL_REL + '/') && /\/(panel\.cfg|[^/]+\.wasm)$/.test(r)) return null;
  if (r === 'layout.json' || r === 'manifest.json') return null;
  return r;
};
const menuEdit = s => s
  .replace('panel-id="PANEL_T154M_MENU"', 'panel-id="PANEL_T154N_MENU"')
  .replace(/\s*<script type="text\/javascript" src="\.\/T154M_Share\.js"><\/script>/, '')
  .replace(/\s*<button data-tab="sc">[\s\S]*?<\/button>/, '')
  .replace('<label>Systems app</label>', '<label>Systems module</label>');
const edits = CLASSIC ? {
  [`${SO_REL}/aircraft.cfg`]: s => s
    .replace(/^title = "Tupolev Tu-154M \(tcplanes\)/mg, 'title = "' + TITLE)
    .replace(/^ui_createdby = ".*"$/mg, 'ui_createdby = "Tu154M for MSFS"')
    .replace(/^ui_variation = "(.*)"$/mg, (m, v) => `ui_variation = "${v} - native"`)
    .replace(/^description = "(.*)"$/mg, (m, d) => `description = "${d.replace(' by tcplanes', '')} Native in-sim systems (no systems app)."`),
  'html_ui/InGamePanels/T154N_Menu/T154M_Menu.html': menuEdit,
} : {
  'presets/TU154M/TU154M_NATIVE/config/aircraft.cfg': s => s
    .replace(/^title = ".*"$/m, `title = "${TITLE}"`)
    .replace(/^ui_createdby = ".*"$/m, 'ui_createdby = "Tu154M for MSFS"')
    .replace(/^ui_variation = ".*"$/m, 'ui_variation = "Native"')
    .replace(/^description = "(.*)"$/m, (m, d) => `description = "${d.replace(' by tcplanes', '')} Native in-sim systems (no systems app)."`),
  'html_ui/InGamePanels/T154N_Menu/T154M_Menu.html': menuEdit,
};
let n = 0, bytes = 0, edited = [];
(function walk(d) {
  for (const e of fs.readdirSync(d, { withFileTypes: true })) {
    const f = path.join(d, e.name);
    if (e.isDirectory()) { walk(f); continue; }
    const rel = path.relative(src, f).split(path.sep).join('/');
    const to = mapPath(rel);
    if (!to) continue;
    const dst = path.join(out, to);
    fs.mkdirSync(path.dirname(dst), { recursive: true });
    const key = Object.keys(edits).find(k => to.endsWith(k));
    if (key) {
      const s0 = fs.readFileSync(f, 'latin1');
      const s1 = edits[key](s0);
      if (s1 === s0) { console.error('edit had no effect: ' + to); process.exit(4); }
      fs.writeFileSync(dst, s1, 'latin1');
      edited.push(to);
    } else {
      try { fs.linkSync(f, dst); } catch { fs.copyFileSync(f, dst); }
    }
    n++; bytes += fs.statSync(dst).size;
  }
})(src);
if (edited.length !== Object.keys(edits).length) { console.error('not every edit applied: ' + edited.join(', ')); process.exit(5); }

const menuJs = path.join(out, 'html_ui/InGamePanels/T154N_Menu/T154M_Menu.js');
if (/T154SC_|scInit|Share\./.test(fs.readFileSync(menuJs, 'latin1'))) console.log('note: T154M_Menu.js mentions shared cockpit names (left as is)');

const so = path.join(out, SO_REL);
if (!CLASSIC && !fs.existsSync(path.join(so, 'presets/TU154M/TU154M_NATIVE/config/aircraft.cfg'))) { console.error('preset not where expected'); process.exit(6); }
if (CLASSIC && !fs.existsSync(path.join(so, 'aircraft.cfg'))) { console.error('2020 aircraft.cfg not where expected'); process.exit(6); }
const panel = path.join(out, PANEL_REL);
fs.mkdirSync(panel, { recursive: true });
fs.copyFileSync(wasm, path.join(panel, 'tu154_native.wasm'));
const NOG = process.env.T154N_NO_GAUGE === '1' ? '; TEST no gauge: ' : '';
fs.writeFileSync(path.join(panel, 'panel.cfg'), [
  `; Tupolev Tu-154M native (tu154m-fs-native, MSFS ${CLASSIC ? 2020 : 2024}): all systems + screens run in the gauge module tu154_native.wasm`,
  '; (no systems app). VCockpit01 = the X-Plane panel texture 1:1 (4096 x 3096), VCockpit02 = the EFB / laptop (1536 x 1536).',
  '[VCockpit01]', 'size_mm = 4096,3096', 'pixel_size = 4096,3096', 'texture = TU154_PANEL', 'background_color = 0,0,0',
  NOG + 'htmlgauge00 = WasmInstrument/WasmInstrument.html?wasm_module=tu154_native.wasm&wasm_gauge=tu154_panel, 0,0,4096,3096', '',
  '[VCockpit02]', 'size_mm = 1536,1536', 'pixel_size = 1536,1536', 'texture = TU154_EFB', 'background_color = 0,0,0',
  NOG + 'htmlgauge00 = WasmInstrument/WasmInstrument.html?wasm_module=tu154_native.wasm&wasm_gauge=tu154_efb, 0,0,1536,1536', '',
  '; KLN 90B + GROZA option: the separate falcon71 KLN 90B package (not bundled), loaded by KLN90B_int (not installed:',
  '; a download message on the KLN screen). Screen material TU154_KLN on the add-on KLN quad.',
  '[VCockpit03]', 'size_mm = 860,388', 'pixel_size = 860,388', 'texture = TU154_KLN', 'background_color = 0,0,0',
  'htmlgauge00 = NavSystems/TU154N_KLN/KLN90B_int/KLN90B_int.html, 0,0,860,388', ''].join('\r\n'));
{ let px = fs.readFileSync(path.join(__dirname, 'kln_ext/panel.xml'), 'utf8');
  if (CLASSIC) px = px.replace('<ElectricitySimVar>L:T154_KLN90B_ELEC</ElectricitySimVar>', '<ElectricitySimVar>CIRCUIT ON:11</ElectricitySimVar>');
  fs.writeFileSync(path.join(panel, 'panel.xml'), px); }
{ const kd = path.join(out, 'html_ui/Pages/VCockpit/Instruments/NavSystems/TU154N_KLN/KLN90B_int'); fs.mkdirSync(kd, { recursive: true });
  fs.copyFileSync(path.join(__dirname, 'kln_ext/KLN90B_int.html'), path.join(kd, 'KLN90B_int.html')); }
if (!CLASSIC) for (const t of ['thumbnail.png', 'thumbnail_button.png', 'thumbnail_side.png']) {
  const b = path.join(so, 'liveries/TU154M/Blank/thumbnail', t);
  if (fs.existsSync(b)) fs.copyFileSync(b, path.join(so, 'presets/TU154M/TU154M_NATIVE/thumbnail', t));
}
if (!CLASSIC) require('child_process').execFileSync(process.execPath, [path.join(__dirname, '../add_lang_presets.js'), so], { stdio: 'inherit' });
// MSFS 2024: the cockpit language is picked with the EN / PL variants (presets) above, so only the plain Blank livery
// ships; the "Blank [EN/PL cockpit]" liveries stay in the project for the MSFS 2020 port (no variants there)
if (!CLASSIC) for (const lv of ['Blank_EN', 'Blank_PL']) fs.rmSync(path.join(so, 'liveries/TU154M', lv), { recursive: true, force: true });
fs.mkdirSync(path.join(out, 'InGamePanels'), { recursive: true });
fs.copyFileSync(spb, path.join(out, 'InGamePanels/t154n-menu.spb'));
{ const prof = path.join(__dirname, 'ground_profile.cfg');
  const to = CLASSIC ? [so] : [path.join(so, 'presets/TU154M/TU154M_NATIVE/config'), path.join(so, 'common/config')];
  for (const d of to) { fs.mkdirSync(d, { recursive: true }); fs.copyFileSync(prof, path.join(d, 'gsx.cfg')); } }

{ const tsrc = process.env.T154N_TDB || path.join(process.env.USERPROFILE || '', 'Documents/Tu154M_terrain_src/tdb');
  if (fs.existsSync(tsrc)) {
    const td = path.join(out, SASL_NEW + 'tdb'); fs.mkdirSync(td, { recursive: true });
    for (const f of fs.readdirSync(tsrc)) if (/^B-?\d+_-?\d+\.bin$/.test(f)) fs.copyFileSync(path.join(tsrc, f), path.join(td, f));
  } else console.log('WARNING: no terrain database at ' + tsrc + ' (TAWS look-ahead will miss)');
}
const files = [];
(function walk(d) {
  for (const e of fs.readdirSync(d, { withFileTypes: true })) {
    const f = path.join(d, e.name);
    if (e.isDirectory()) { walk(f); continue; }
    const rel = path.relative(out, f).split(path.sep).join('/');
    const st = fs.statSync(f);
    files.push({ path: rel, size: st.size, date: Math.round((st.mtimeMs + 11644473600000) * 10000) });
  }
})(out);
files.sort((a, b) => a.path.localeCompare(b.path));
{ const MAXREL = 110, longp = files.filter(f => f.path.length > MAXREL);
  if (longp.length) { console.error(`paths over ${MAXREL} characters (MSFS 2020 MAX_PATH): ` + longp.slice(0, 10).map(f => f.path.length + ' ' + f.path).join('\n  ')); process.exit(7); } }
const total = files.reduce((s, f) => s + f.size, 0);
const man = JSON.parse(fs.readFileSync(path.join(src, 'manifest.json'), 'utf8'));
man.title = CLASSIC ? `${TITLE} - MSFS 2020` : TITLE;
if (man.creator) man.creator = man.creator.replace(/^tcplanes/, 'Tu154M for MSFS');
man.total_package_size = String(total);
fs.writeFileSync(path.join(out, 'layout.json'), JSON.stringify({ content: files }, null, 2));
fs.writeFileSync(path.join(out, 'manifest.json'), JSON.stringify(man, null, 2));
console.log(`tu154m-fs-native${CLASSIC ? ' (MSFS 2020)' : ''}: ${files.length} files, ${(total / 1048576).toFixed(0)} MB, edited: ${edited.join(', ')}`);
