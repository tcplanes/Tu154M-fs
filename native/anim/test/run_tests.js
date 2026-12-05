// Tu-154M native, stream ANIM: desktop tests. Builds the C++ anim systems with a test core, runs every scenario in
// scenarios/ through the C++ build and through the original tu154-M Lua (oracle.lua on host lua51.exe), and compares
// every code-written value at every frame (exact for integers, 1e-9 relative for floats).
//   node native/anim/test/run_tests.js [scenario-name-filter]
'use strict';
const fs = require('fs'), path = require('path'), cp = require('child_process');
const T = __dirname, ROOT = path.join(T, '..', '..', '..');
const XP = process.env.T154_XP_DIR || 'C:/Program Files (x86)/Steam/steamapps/common/X-Plane 12/Aircraft$1Tu154M';
const MODS = XP + '/plugins/sasl/data/modules';
const LUA = path.join(ROOT, 'host/build/host/lua51.exe');
const OUT = path.join(T, 'out');
fs.mkdirSync(OUT, { recursive: true });
// same order as the native T154_SYSTEM orders: vent (main_panel, 95), ext_anim 110, rain_mask 111, switch_anim 1000
const MODULES = ['Custom Module/main_panel/vent.lua', 'Custom Module/animation/ext_anim.lua',
  'Custom Module/animation/rain_mask.lua', 'Custom Module/switch_anim.lua'];

const drefs = require(path.join(ROOT, 'native/src/gen/drefs.json'));
let defs = 'return {\n';
for (const [n, d] of Object.entries(drefs.custom)) if (typeof d.def === 'number' && d.def !== 0) defs += `[${JSON.stringify(n)}]=${d.def},\n`;
defs += '}, {\n';
for (const [n, d] of Object.entries(drefs.custom)) if (d.type === 'i') defs += `[${JSON.stringify(n)}]="i",\n`;
// X-Plane int sim datarefs the ENV ports write (C++: env::sim_puti)
for (const n of ['sim/operation/failures/rel_engfir0', 'sim/operation/failures/rel_engfir1', 'sim/operation/failures/rel_engfir2',
  'sim/operation/failures/rel_engfir3', 'sim/cockpit2/engine/actuators/fire_extinguisher_on', 'sim/cockpit2/ice/ice_AOA_heat_on_stby',
  'sim/cockpit2/ice/ice_AOA_heat_on', 'sim/cockpit2/ice/ice_AOA_heat_on_copilot', 'sim/cockpit2/ice/ice_TAT_heat_on',
  'sim/cockpit2/ice/ice_pitot_heat_on_pilot', 'sim/cockpit2/ice/ice_pitot_heat_on_copilot', 'sim/cockpit2/ice/ice_pitot_heat_on_standby',
  'sim/operation/failures/rel_ice_pitot_heat1', 'sim/operation/failures/rel_ice_pitot_heat2', 'sim/operation/failures/rel_ice_pitot_heat_stby',
  'sim/operation/failures/rel_ice_inlet_heat', 'sim/operation/failures/rel_ice_inlet_heat2', 'sim/operation/failures/rel_ice_inlet_heat3',
  'sim/operation/failures/rel_ice_surf_heat', 'sim/operation/failures/rel_ice_surf_heat2', 'sim/cockpit2/ice/ice_inlet_heat_on_per_engine',
  'sim/cockpit2/ice/ice_surfce_heat_on', 'sim/cockpit2/ice/ice_tail_heat_on', 'sim/cockpit2/bleedair/actuators/engine_bleed_sov',
  'sim/operation/override/override_pressurization'])
  defs += `[${JSON.stringify(n)}]="i",\n`;
fs.writeFileSync(path.join(OUT, 'defaults.lua'), defs + '}\n');

if (!process.env.NOBUILD) {
  const r = cp.spawnSync('cmd', ['/c', path.join(T, 'build.cmd')], { encoding: 'utf8' });
  if (r.status !== 0) { console.log(r.stdout, r.stderr); process.exit(1); }
}

function parse(file) {                       // -> array of Map(name -> value) per frame, values carried forward
  const frames = []; let cur = new Map();
  for (const l of fs.readFileSync(file, 'utf8').split(/\r?\n/)) {
    if (!l) continue;
    if (l.startsWith('F ')) { cur = new Map(cur); frames.push(cur); continue; }
    const i = l.lastIndexOf(' ');
    cur.set(l.slice(0, i), Number(l.slice(i + 1)));
  }
  return frames;
}
const close = (a, b) => a === b || (Number.isNaN(a) && Number.isNaN(b)) ||
  Math.abs(a - b) <= 1e-9 * Math.max(1, Math.abs(a), Math.abs(b));

const filt = process.argv[2] || '';
let fail = 0, total = 0;
for (const f of fs.readdirSync(path.join(T, 'scenarios')).filter(f => f.endsWith('.txt') && f.includes(filt)).sort()) {
  total++;
  const scen = path.join(T, 'scenarios', f), base = path.join(OUT, f.replace(/\.txt$/, ''));
  const hdr = fs.readFileSync(scen, 'utf8').match(/^# modules:(.*)$/m);
  const mods = hdr ? hdr[1].trim().split(/\s+/).map(m => 'Custom Module/' + m) : MODULES;
  // recorder files (msrp): C++ writes ./work/black_box/ (cwd = out/cpp_run), the oracle out/oracle_acf/black_box/
  const recC = path.join(OUT, 'cpp_run', 'work', 'black_box'), recL = path.join(OUT, 'oracle_acf', 'black_box');
  for (const d of [recC, recL]) { fs.rmSync(d, { recursive: true, force: true }); fs.mkdirSync(d, { recursive: true }); }
  let r = cp.spawnSync(path.join(OUT, 'anim_test.exe'), [scen, base + '.cpp.log'],
    { encoding: 'utf8', cwd: path.join(OUT, 'cpp_run') });
  if (r.status !== 0) { console.log(`${f}: C++ run failed`, r.stderr); fail++; continue; }
  r = cp.spawnSync(LUA, [path.join(T, 'oracle.lua'), MODS, path.join(OUT, 'defaults.lua'), scen, base + '.lua.log', ...mods],
    { encoding: 'utf8' });
  if (r.status !== 0) { console.log(`${f}: Lua oracle failed`, r.stdout, r.stderr); fail++; continue; }
  const A = parse(base + '.cpp.log'), B = parse(base + '.lua.log');
  const errs = [];
  if (A.length !== B.length) errs.push(`frame count ${A.length} vs lua ${B.length}`);
  let checked = 0, moving = new Set();
  for (let k = 0; k < Math.min(A.length, B.length) && errs.length < 12; k++) {
    const names = new Set([...A[k].keys(), ...B[k].keys()]);
    for (const n of names) {
      const a = A[k].get(n), b = B[k].get(n);
      checked++;
      if (a === undefined || b === undefined || !close(a, b)) { errs.push(`frame ${k + 1} ${n}: c++ ${a} lua ${b}`); if (errs.length >= 12) break; }
      if (k > 0 && A[k - 1].get(n) !== a) moving.add(n);
    }
  }
  const swMoving = [...moving].filter(n => n.startsWith('swanim/')).length;
  const fC = fs.readdirSync(recC).sort(), fL = fs.readdirSync(recL).sort();
  if (fC.join() !== fL.join()) errs.push(`recorder files: c++ [${fC}] lua [${fL}]`);
  else for (const n of fC) {
    const a = fs.readFileSync(path.join(recC, n), 'utf8'), b = fs.readFileSync(path.join(recL, n), 'utf8');
    if (a !== b) {
      const la = a.split('\n'), lb = b.split('\n'); let k = 0; while (k < la.length && la[k] === lb[k]) k++;
      errs.push(`recorder ${n} line ${k + 1}:\n    c++ ${la[k]}\n    lua ${lb[k]}`);
    } else if (a.length) console.log(`     recorder ${n}: ${a.split('\n').length - 1} lines identical`);
  }
  if (errs.length) { fail++; console.log(`FAIL ${f}\n  ` + errs.join('\n  ')); }
  else console.log(`ok   ${f}: ${A.length} frames, ${checked} values, ${moving.size} outputs moved (${swMoving} swanim)`);
}
console.log(`${total - fail}/${total} scenarios match the tu154 Lua oracle`);
process.exit(fail ? 1 : 0);
