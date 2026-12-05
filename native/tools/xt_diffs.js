// XTLUA stream: the reference-diff rows (xt_refdiff.cmd output) of the datarefs a set of xp154 XTLua scripts write.
//   node native/tools/xt_diffs.js <script,script,...|all> [--all-rows]
//   script = folder name without "T154." (e.g. tcasCAS67,radio); "all" = every ported script (src/sys/xt/t154_*.cpp)
// Lists each dataref the scripts write (xp154 writers from native/clicks/scan.json) with its diff status: = identical,
// end= different but equal at the end, DIFF different at the end, - not in the traces. Also lists other writers.
'use strict';
const fs = require('fs'), path = require('path');
const N = path.join(__dirname, '..');
const scan = JSON.parse(fs.readFileSync(path.join(N, 'clicks', 'scan.json'), 'utf8'));
let arg = process.argv[2] || 'all';
const allRows = process.argv.includes('--all-rows');
const PORTED = {   // src file -> xp154 folder
  arm406: 'arm406', config_i: 'config_i', xsmooth_lights_blink: 'xsmooth_lights_blink', egpws: 'egpws', ubs: 'ubs',
  vbe_cm: 'vbe_cm', radio: 'radio', zzgnd_tech: 'zzgnd_tech', tcas: 'tcasCAS67', systems: 'systems',
  zsmooth_lights: 'zsmooth_lights', ipad: 'ipad', zmisc: 'zmisc', zmisc2: 'zmisc2', zmisc3: 'zmisc3', btwo: 'btwo',
  kontur: 'kontur', config: 'config', ipad_s: 'ipad_s'};
let scripts;
if (arg === 'all') {
  scripts = fs.readdirSync(path.join(N, 'src', 'sys', 'xt')).map(f => f.match(/^t154_(.*)\.cpp$/)).filter(Boolean)
    .map(m => PORTED[m[1]]).filter(Boolean);
} else scripts = arg.split(',');
const re = new RegExp('^xtlua/T154\\.(' + scripts.map(s => s.replace(/\./g, '\\.')).join('|') + ')/');
const diff = new Map();
const csv = fs.readFileSync(path.join(N, 'build', 'desk_xtlua', 'ref', 'ref_diff.csv'), 'utf8').split(/\r?\n/).slice(1);
for (const l of csv) {
  const m = l.match(/^([^,]+),(\d),([^,]+),"([^"]*)","([^"]*)",(\w+)/);
  if (m) diff.set(m[1], { frame: m[3], nat: m[4], lua: m[5], end: m[6] });
}
const trace = fs.readFileSync(path.join(N, 'build', 'desk_xtlua', 'ref', 'lua_trace.txt'), 'utf8');
const inTrace = n => trace.includes('\n' + n + '=');
let ok = 0, endEq = 0, bad = 0, missing = 0;
const rows = [];
for (const [name, ws] of Object.entries(scan.writers)) {
  const mine = ws.filter(w => re.test(w));
  if (!mine.length) continue;
  const others = [...new Set(ws.filter(w => !re.test(w)).map(w => w.split(':')[0]))];
  const d = diff.get(name);
  let st;
  if (d) { if (d.end === 'equal') { st = 'end='; endEq++; } else { st = 'DIFF'; bad++; } }
  else if (inTrace(name)) { st = '='; ok++; }
  else { st = '-'; missing++; }
  if (allRows || st === 'DIFF' || st === 'end=')
    rows.push(`${st.padEnd(5)} ${name}${d ? `  first ${d.frame}: ${d.nat} | ${d.lua}` : ''}${others.length ? '   [also: ' + others.join(' ') + ']' : ''}`);
}
console.log(rows.sort().join('\n'));
console.log(`XTDIFF ${scripts.join(',')}: ${ok} identical, ${endEq} equal at the end, ${bad} different at the end, ${missing} not traced`);
