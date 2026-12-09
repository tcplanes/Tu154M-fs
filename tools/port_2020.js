'use strict';
const fs = require('fs'), path = require('path'), cp = require('child_process');
const ROOT = path.join(__dirname, '..');
const SRC = path.join(ROOT, 'project');
const OUT = path.join(ROOT, 'project2020');
const SO = path.join(SRC, 'PackageSources', 'SimObjects', 'Airplanes', 'TU154M_2024');
const DST = path.join(OUT, 'PackageSources', 'SimObjects', 'Airplanes', 'TU154M_2024');

function rm(p) { fs.rmSync(p, { recursive: true, force: true }); }
function copyDir(a, b, filter) {
  fs.mkdirSync(b, { recursive: true });
  for (const e of fs.readdirSync(a, { withFileTypes: true })) {
    const s = path.join(a, e.name), d = path.join(b, e.name);
    if (filter && !filter(s, e)) continue;
    if (e.isDirectory()) copyDir(s, d, filter);
    else fs.copyFileSync(s, d);
  }
}
function readCfg(p) {
  const out = []; let cur = ['', []];
  out.push(cur);
  for (const l of fs.readFileSync(p, 'utf8').replace(/^﻿/, '').split(/\r?\n/)) {
    const m = /^\s*\[([^\]]+)\]/.exec(l);
    if (m) { cur = [m[1], []]; out.push(cur); } else cur[1].push(l);
  }
  return out;
}
function kv(lines) {
  const m = new Map();
  for (const l of lines) { const x = /^\s*([A-Za-z0-9_.]+)\s*=\s*(.*?)\s*$/.exec(l.replace(/;.*$/, '')); if (x) m.set(x[1].toLowerCase(), [x[1], x[2]]); }
  return m;
}

rm(OUT);
fs.mkdirSync(DST, { recursive: true });

fs.writeFileSync(path.join(OUT, 'Tu154M.xml'), fs.readFileSync(path.join(SRC, 'Tu154M.xml'), 'utf8'));
fs.mkdirSync(path.join(OUT, 'PackageDefinitions'), { recursive: true });
let pd = fs.readFileSync(path.join(SRC, 'PackageDefinitions', 'tu154m-fs.xml'), 'utf8');
pd = pd.replace('<Type>ModularSimObject</Type>', '<Type>SimObject</Type>');
if (!pd.includes('<Type>SimObject</Type>')) throw new Error('package definition: SimObject group not found');
pd = pd.replace('<Title>Tupolev Tu-154M (tcplanes)</Title>', '<Title>Tupolev Tu-154M (tcplanes) - MSFS 2020</Title>');
pd = pd.replace('    </AssetGroups>', `        <AssetGroup Name="effects">
            <Type>Copy</Type>
            <Flags>
                <FSXCompatibility>false</FSXCompatibility>
            </Flags>
            <AssetDir>PackageSources\\effects\\</AssetDir>
            <OutputDir>effects\\</OutputDir>
        </AssetGroup>
    </AssetGroups>`);
fs.writeFileSync(path.join(OUT, 'PackageDefinitions', 'tu154m-fs.xml'), pd);
const pdDir = path.join(SRC, 'PackageDefinitions', 'tu154m-fs');
if (fs.existsSync(pdDir)) copyDir(pdDir, path.join(OUT, 'PackageDefinitions', 'tu154m-fs'));

copyDir(path.join(SRC, 'PackageSources', 'html_ui'), path.join(OUT, 'PackageSources', 'html_ui'));
copyDir(path.join(SRC, 'PackageSources', 'InGamePanels'), path.join(OUT, 'PackageSources', 'InGamePanels'));
copyDir(path.join(SO, 'common', 'effects'), path.join(OUT, 'PackageSources', 'effects'));

const C = path.join(SO, 'common');
for (const d of ['model', 'panel', 'sound', 'effects', 'texture', 'texture.PL', 'texture.EN']) if (fs.existsSync(path.join(C, d)))
  copyDir(path.join(C, d), path.join(DST, d), (s, e) => !(e.isFile() && /\.wasm$/i.test(e.name)));
for (const f of fs.readdirSync(path.join(C, 'flt'))) fs.copyFileSync(path.join(C, 'flt', f), path.join(DST, f));
if (false) {
  const SCR = ['TU154_PANEL', 'TU154_EFB'];
  const pc = path.join(DST, 'panel', 'panel.cfg');
  let t = fs.readFileSync(pc, 'utf8'), n = 0;
  for (const s of SCR) t = t.replace(new RegExp(`^(\\s*texture\\s*=\\s*)${s}\\s*$`, 'mg'), (m, a) => { n++; return a + '$' + s; });
  if (n !== SCR.length) throw new Error(`panel.cfg: ${n} of ${SCR.length} screen textures renamed`);
  fs.writeFileSync(pc, t);
  let g = 0;
  for (const f of fs.readdirSync(path.join(DST, 'model')).filter(f => /\.gltf$/i.test(f))) {
    const p = path.join(DST, 'model', f); let j = fs.readFileSync(p, 'utf8'), k = 0;
    for (const s of SCR) j = j.split(`"uri":"../texture/${s}.png"`).join((k++, `"uri":"../texture/$${s}.png"`));
    if (j.includes('$TU154_')) { fs.writeFileSync(p, j); g++; }
  }
  if (!g) throw new Error('no model uses the screen textures');
  for (const s of SCR) for (const x of ['.png', '.png.xml']) if (fs.existsSync(path.join(DST, 'texture', s + x))) fs.copyFileSync(path.join(DST, 'texture', s + x), path.join(DST, 'texture', '$' + s + x));
}
const POINT_2024 = /^(\s*(?:point|interactive_point)\.\d+\s*=\s*)Name:\s*[^#]*#Properties:\s*/i;
let pointsFixed = 0;
for (const f of fs.readdirSync(path.join(C, 'config'))) {
  if (f.toLowerCase() === 'aircraft.cfg') continue;
  const t = fs.readFileSync(path.join(C, 'config', f), 'utf8').split(/\r?\n/)
    .map(l => { if (!POINT_2024.test(l)) return l; pointsFixed++; return l.replace(POINT_2024, '$1'); });
  fs.writeFileSync(path.join(DST, f), t.join('\r\n'));
}
if (!pointsFixed) throw new Error('no 2024 contact points found - check flight_model.cfg');

const elec2020 = require('./elec2020.js');
{
  const f = path.join(DST, 'systems.cfg');
  fs.writeFileSync(f, elec2020(fs.readFileSync(f, 'utf8')));
}

const common = readCfg(path.join(C, 'config', 'aircraft.cfg'));
const preset = readCfg(path.join(SO, 'presets', 'TU154M', 'TU154M_2024', 'config', 'aircraft.cfg'));
const base = kv((preset.find(s => /^FLTSIM\.0$/i.test(s[0])) || ['', []])[1]);
const liveries = fs.readdirSync(path.join(SO, 'liveries', 'TU154M')).filter(n => fs.existsSync(path.join(SO, 'liveries', 'TU154M', n, 'livery.cfg')));
liveries.sort((a, b) => (a === 'Blank' ? -1 : b === 'Blank' ? 1 : a.localeCompare(b)));
let cfg = '; Tupolev Tu-154M (tcplanes) - MSFS 2020 SimObject, generated by tools/port_2020.js from the MSFS 2024 project - do not edit.\n\n';
for (const [name, lines] of common) {
  if (!name) { continue; }
  cfg += `[${name}]\n` + lines.join('\n').replace(/\n+$/, '') + '\n\n';
}
const thumbs = [];
liveries.forEach((lv, n) => {
  const L = path.join(SO, 'liveries', 'TU154M', lv);
  const lc = readCfg(path.join(L, 'livery.cfg'));
  const gen = kv((lc.find(s => /^GENERAL$/i.test(s[0])) || ['', []])[1]);
  const own = kv((lc.find(s => /^FLTSIM\.0$/i.test(s[0])) || ['', []])[1]);
  const m = new Map(base);
  for (const [k, v] of own) m.set(k, v);
  const lname = gen.has('name') ? gen.get('name')[1].replace(/^"|"$/g, '') : lv;
  m.set('title', ['title', `"Tupolev Tu-154M (tcplanes) ${lname}"`]);
  const beige = /\[PL cockpit\]/i.test(lname), english = /\[EN cockpit\]/i.test(lname);
  m.set('ui_variation', ['ui_variation', `"${lname.replace(/\s*\[(PL|EN) cockpit\]/i, '')} - ${beige ? 'beige (PL) cockpit' : english ? 'green cockpit, English labels' : 'green cockpit'}"`]);
  m.set('model', ['model', '""']); m.set('panel', ['panel', '""']); m.set('sound', ['sound', '""']);
  m.set('texture', ['texture', `"${lv}"`]);
  m.delete('targeted_specializations');
  cfg += `[FLTSIM.${n}]\n` + [...m.values()].map(([k, v]) => `${k} = ${v}`).join('\n') + '\n\n';
  const T = path.join(DST, 'texture.' + lv);
  fs.mkdirSync(T, { recursive: true });
  for (const sub of ['texture.exterior', 'texture.interior']) {
    const sd = path.join(L, sub);
    if (fs.existsSync(sd)) copyDir(sd, T, (s, e) => !(e.isFile() && e.name.toLowerCase() === 'texture.cfg'));
  }
  const icfg = path.join(L, 'texture.interior', 'texture.cfg'), itx = fs.existsSync(icfg) ? fs.readFileSync(icfg, 'utf8') : '';
  const ov = /texture\.PL/i.test(itx) ? 'texture.PL' : /texture\.EN/i.test(itx) ? 'texture.EN' : '';
  fs.writeFileSync(path.join(T, 'texture.cfg'), '[fltsim]\n' + (ov ? 'fallback.1=..\\' + ov + '\nfallback.2=..\\texture\n' : 'fallback.1=..\\texture\n'));
  const th = path.join(L, 'thumbnail', 'thumbnail.png');
  if (fs.existsSync(th)) thumbs.push([th, path.join(T, 'thumbnail.jpg')]);
  const ts = path.join(L, 'thumbnail', 'thumbnail_side.png');
  if (fs.existsSync(ts)) thumbs.push([ts, path.join(T, 'thumbnail_small.jpg')]);
});
fs.writeFileSync(path.join(DST, 'aircraft.cfg'), cfg);

if (thumbs.length) {
  const ps = thumbs.map(([a, b]) => `$i=[System.Drawing.Image]::FromFile('${a}'); $i.Save('${b}', [System.Drawing.Imaging.ImageFormat]::Jpeg); $i.Dispose()`).join('; ');
  cp.execFileSync('powershell', ['-NoProfile', '-Command', 'Add-Type -AssemblyName System.Drawing; ' + ps], { stdio: 'inherit' });
}

for (const f of fs.readdirSync(path.join(DST, 'model')).filter(f => /_(ext|interior).gltf$/i.test(f))) {
  const p = path.join(DST, 'model', f); const g = JSON.parse(fs.readFileSync(p, 'utf8')); let n = 0;
  for (const m of g.materials || []) {
    const e = m.extensions && m.extensions.ASOBO_material_windshield_v3; if (!e) continue;
    const r = m.extensions.ASOBO_material_rain_options || {};
    m.extensions.ASOBO_material_windshield = { rainDropScale: r.rainDropScale || 1.0 };
    delete m.extensions.ASOBO_material_windshield_v3; delete m.extensions.ASOBO_material_rain_options; n++;
  }
  if (!n) continue;
  g.animations = (g.animations || []).filter(a => !/^T154_wiper_glass_/.test(a.name));
  if (!g.animations.some(a => a.extensions && a.extensions.ASOBO_property_animation)) g.extensionsUsed = g.extensionsUsed.filter(x => x !== 'ASOBO_property_animation');
  const ti = g.textures.length - 1;
  if (/^T154_wiper_mask(_int)?$/.test(g.images[g.textures[ti].source].name)) { g.images.pop(); const sm = g.textures.pop().sampler; if (sm === g.samplers.length - 1) g.samplers.pop(); }
  g.extensionsUsed = g.extensionsUsed.filter(x => x !== 'ASOBO_material_windshield_v3' && x !== 'ASOBO_material_rain_options');
  if (!g.extensionsUsed.includes('ASOBO_material_windshield')) g.extensionsUsed.push('ASOBO_material_windshield');
  fs.writeFileSync(p, JSON.stringify(g)); console.log('windshield 2020:', f, n, 'materials');
}
{ const xp = path.join(DST, 'model', 'TU154M_2024_ext.xml'); const x = fs.readFileSync(xp, 'utf8');
  fs.writeFileSync(xp, x.replace(/\t\t<Component ID="T154_WIPER_GLASS">[\s\S]*?<\/Component>\r?\n/, '')); }
fs.rmSync(path.join(DST, 'texture', 'T154_wiper_mask.png'), { force: true });
fs.rmSync(path.join(DST, 'texture', 'T154_wiper_mask.png.xml'), { force: true });
for (const x of ['.png', '.png.xml']) fs.rmSync(path.join(DST, 'texture', 'T154_wiper_mask_int' + x), { force: true });
{ const xp = path.join(DST, 'model', 'TU154M_2024_interior.xml'); const x = fs.readFileSync(xp, 'utf8');
  fs.writeFileSync(xp, x.replace(/\t\t<Component ID="T154_WIPER_GLASS_INT">[\s\S]*?<\/Component>\r?\n/, '')); }
for (const d of [path.join(DST, "effects"), path.join(OUT, "PackageSources", "effects")]) if (fs.existsSync(d))
  for (const f of fs.readdirSync(d).filter(f => /\.fx$/i.test(f))) { const p = path.join(d, f); const t = fs.readFileSync(p, "utf8"); const u = t.replace(/^Texture=fx_0\.png\r?\n/gim, ""); if (u !== t) fs.writeFileSync(p, u); }
for (const d of [path.join(DST, "effects"), path.join(OUT, "PackageSources", "effects")]) if (fs.existsSync(d))
  require("child_process").execFileSync(process.execPath, [path.join(__dirname, "fx2020.js"), d], { stdio: "inherit" });
console.log(`project2020: ${pointsFixed} contact / interactive points converted, ${liveries.length} liveries (${liveries.join(', ')}), aircraft.cfg ${cfg.length} bytes`);
require("child_process").execFileSync(process.execPath, [path.join(__dirname, "add_crew_2020.js"), DST], { stdio: "inherit" });
