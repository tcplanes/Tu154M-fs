// MSFS 2020 package from the MSFS 2024 project (05/12 user: "release this aircraft also for FS2020").
// The 2024 project is a modular SimObject (common / presets / liveries); MSFS 2020 wants a classic SimObject:
//   SimObjects\Airplanes\TU154M_2024\aircraft.cfg   [GENERAL]... from common\config\aircraft.cfg + one [FLTSIM.n] per livery
//                                     *.cfg, model\, panel\, sound\, effects\, *.flt, texture\, texture.PL\
//                                     texture.<livery>\  = the livery's exterior textures (+ interior), texture.cfg fallbacks,
//                                                          thumbnail.jpg
// The folder keeps the name TU154M_2024: the systems exe and the model mirror recognise the aircraft by it.
// html_ui and the toolbar panel are copied as they are. Output: project2020\ (build: tools\build_package_2020.ps1).
//   node tools/port_2020.js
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
// cfg: sections in order, each [name, lines[]]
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

// ---- project + package definition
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

// ---- html_ui, toolbar panel, effects (package level: 2020 looks light effects up there)
copyDir(path.join(SRC, 'PackageSources', 'html_ui'), path.join(OUT, 'PackageSources', 'html_ui'));
copyDir(path.join(SRC, 'PackageSources', 'InGamePanels'), path.join(OUT, 'PackageSources', 'InGamePanels'));
copyDir(path.join(SO, 'common', 'effects'), path.join(OUT, 'PackageSources', 'effects'));

// ---- SimObject body
const C = path.join(SO, 'common');
for (const d of ['model', 'panel', 'sound', 'effects', 'texture', 'texture.PL'])
  copyDir(path.join(C, d), path.join(DST, d), (s, e) => !(e.isFile() && /\.wasm$/i.test(e.name)));   // panel = HTML bridge gauges, no wasm
for (const f of fs.readdirSync(path.join(C, 'flt'))) fs.copyFileSync(path.join(C, 'flt', f), path.join(DST, f));
// 05/12 (MSFS 2020: the screens the systems app draws stayed blank): MSFS 2020 binds a VCockpit to a model texture only
// through a '$' name (panel.cfg texture = $NAME, material texture $NAME); MSFS 2024 also takes the plain name
// 05/12 later: WRONG - with the plain names the RC-20 package draws the UNS / MFD screens in MSFS 2020 (sim-checked); disabled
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
    // (05/12: clamping the emissive factors to 1 was sim-tested in MSFS 2020 - no visible change, screens still dark, reverted)
    if (j.includes('$TU154_')) { fs.writeFileSync(p, j); g++; }
  }
  if (!g) throw new Error('no model uses the screen textures');
  for (const s of SCR) for (const x of ['.png', '.png.xml']) if (fs.existsSync(path.join(DST, 'texture', s + x))) fs.copyFileSync(path.join(DST, 'texture', s + x), path.join(DST, 'texture', '$' + s + x));
}
// 05/12 user (MSFS 2020: no gear, falls through the ground): MSFS 2024 writes contact / interactive points as a hashmap
// (point.N = Name:Nose #Properties: 1, ...); MSFS 2020 reads only the plain list (point.N = 1, ...) and drops the others
const POINT_2024 = /^(\s*(?:point|interactive_point)\.\d+\s*=\s*)Name:\s*[^#]*#Properties:\s*/i;
let pointsFixed = 0;
for (const f of fs.readdirSync(path.join(C, 'config'))) {
  if (f.toLowerCase() === 'aircraft.cfg') continue;
  const t = fs.readFileSync(path.join(C, 'config', f), 'utf8').split(/\r?\n/)
    .map(l => { if (!POINT_2024.test(l)) return l; pointsFixed++; return l.replace(POINT_2024, '$1'); });
  fs.writeFileSync(path.join(DST, f), t.join('\r\n'));
}
if (!pointsFixed) throw new Error('no 2024 contact points found - check flight_model.cfg');

// 05/12 user (MSFS 2020: engines do not start, starter dead): MSFS 2024 writes [ELECTRICAL] as named parts joined by line.N
// (supplier/consumer configs, #Connection:A,B); MSFS 2020 reads the buses but none of the parts, so nothing had power
// (starters, fuel pumps, lights). Rewritten in the MSFS 2020 format (circuit/battery/alternator/externalpower with Connections)
const elec2020 = require('./elec2020.js');
{
  const f = path.join(DST, 'systems.cfg');
  fs.writeFileSync(f, elec2020(fs.readFileSync(f, 'utf8')));
}

// ---- aircraft.cfg: common sections + one FLTSIM per livery (preset FLTSIM.0 as the base, livery keys on top)
const common = readCfg(path.join(C, 'config', 'aircraft.cfg'));
const preset = readCfg(path.join(SO, 'presets', 'TU154M', 'TU154M_2024', 'config', 'aircraft.cfg'));
const base = kv((preset.find(s => /^FLTSIM\.0$/i.test(s[0])) || ['', []])[1]);
const liveries = fs.readdirSync(path.join(SO, 'liveries', 'TU154M')).filter(n => fs.existsSync(path.join(SO, 'liveries', 'TU154M', n, 'livery.cfg')));
// Blank first (the default), then the others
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
  // 05/12 user: the MSFS 2020 selector lists liveries by ui_variation - say which cockpit each one has
  const beige = /\[PL cockpit\]/i.test(lname);
  m.set('ui_variation', ['ui_variation', `"${lname.replace(/\s*\[PL cockpit\]/i, '')} - ${beige ? 'beige (PL) cockpit' : 'green cockpit'}"`]);
  m.set('model', ['model', '""']); m.set('panel', ['panel', '""']); m.set('sound', ['sound', '""']);
  m.set('texture', ['texture', `"${lv}"`]);
  m.delete('targeted_specializations');
  cfg += `[FLTSIM.${n}]\n` + [...m.values()].map(([k, v]) => `${k} = ${v}`).join('\n') + '\n\n';
  // texture.<livery>: exterior (+ interior) overrides, fallbacks to the PL cockpit set (PL liveries) and the common set
  const T = path.join(DST, 'texture.' + lv);
  fs.mkdirSync(T, { recursive: true });
  for (const sub of ['texture.exterior', 'texture.interior']) {
    const sd = path.join(L, sub);
    if (fs.existsSync(sd)) copyDir(sd, T, (s, e) => !(e.isFile() && e.name.toLowerCase() === 'texture.cfg'));
  }
  const pl = fs.existsSync(path.join(L, 'texture.interior', 'texture.cfg')) && /texture\.PL/i.test(fs.readFileSync(path.join(L, 'texture.interior', 'texture.cfg'), 'utf8'));
  fs.writeFileSync(path.join(T, 'texture.cfg'), '[fltsim]\n' + (pl ? 'fallback.1=..\\texture.PL\nfallback.2=..\\texture\n' : 'fallback.1=..\\texture\n'));
  const th = path.join(L, 'thumbnail', 'thumbnail.png');
  if (fs.existsSync(th)) thumbs.push([th, path.join(T, 'thumbnail.jpg')]);
  const ts = path.join(L, 'thumbnail', 'thumbnail_side.png');
  if (fs.existsSync(ts)) thumbs.push([ts, path.join(T, 'thumbnail_small.jpg')]);
});
fs.writeFileSync(path.join(DST, 'aircraft.cfg'), cfg);

// thumbnails: MSFS 2020 reads JPG (System.Drawing, no extra tools)
if (thumbs.length) {
  const ps = thumbs.map(([a, b]) => `$i=[System.Drawing.Image]::FromFile('${a}'); $i.Save('${b}', [System.Drawing.Imaging.ImageFormat]::Jpeg); $i.Dispose()`).join('; ');
  cp.execFileSync('powershell', ['-NoProfile', '-Command', 'Add-Type -AssemblyName System.Drawing; ' + ps], { stdio: 'inherit' });
}
console.log(`project2020: ${pointsFixed} contact / interactive points converted, ${liveries.length} liveries (${liveries.join(', ')}), aircraft.cfg ${cfg.length} bytes`);
