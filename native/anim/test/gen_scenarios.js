// Writes the ANIM test scenarios (scenarios/*.txt) from the generated swanim list. node gen_scenarios.js
'use strict';
const fs = require('fs'), path = require('path');
const T = __dirname;
const H = fs.readFileSync(path.join(T, '../../src/sys/anim/swanim_list.gen.h'), 'utf8');
const E = [...H.matchAll(/\{"([^"]+)", (-?\d+|D_\w+), '(\w)', (true|false), (-?\d+), ([-\d.]+)\}/g)]
  .map(m => ({ name: m[1], cap: m[4] === 'true', gcap: +m[5], safe: +m[6] }));
if (E.length < 400) throw new Error('list parse ' + E.length);
const S = {};
const drefs = require('../../src/gen/drefs.json');
const def = n => (drefs.custom[n] && typeof drefs.custom[n].def === 'number') ? drefs.custom[n].def : 0;
const w = (name, lines) => { fs.writeFileSync(path.join(T, 'scenarios', name), lines.join('\n') + '\n'); S[name] = lines.length; };
const dts = [1 / 60, 1 / 30, 0.0137, 0.05, 1 / 144];

// 1. every switch / cover: snap phase with values set before load, then flip and multi-position travel
{
  const L = ['# all swanim entries: snap (saved state) then flips at several frame rates'];
  const cur = {};
  E.forEach((e, i) => { cur[e.name] = def(e.name); if (i % 3 === 0) { cur[e.name] = 1 - cur[e.name]; L.push(`set ${e.name} ${cur[e.name]}`); } });
  L.push('run 160 0.02');                                      // 3.2 s: past SNAP_TIME
  E.forEach((e, i) => {
    const dt = dts[i % dts.length];
    const v = cur[e.name] >= 0.5 ? 0 : 1;
    L.push(`set ${e.name} ${v}`, `run 4 ${dt}`);
    if (!e.cap && i % 7 === 0) L.push(`set ${e.name} -1`, `run 3 ${dt}`, `set ${e.name} 2`, `run 12 ${dt}`);  // multi-position
    if (i % 5 === 0) L.push(`set ${e.name} ${1 - v}`, `run 2 ${dt}`, `set ${e.name} ${v}`);           // reversal mid-travel
    L.push(`run 30 ${dt}`);
  });
  w('swanim_all.txt', L);
}
// 2. guards: every coupled cover/switch pair
{
  const L = ['# coupled guards: close cover over a wrong switch (push), click under closed cover (hold), lift mid-close'];
  L.push('run 160 0.02');
  const pairs = E.map((e, i) => ({ e, i })).filter(x => x.e.gcap >= 0);
  pairs.forEach(({ e }, k) => {
    const cap = E[e.gcap].name, bad = e.safe === 0 ? 1 : 0, dt = dts[k % dts.length];
    L.push(`# ${e.name} under ${cap}`);
    L.push(`set ${cap} 1`, `run 40 ${dt}`, `set ${e.name} ${bad}`, `run 15 ${dt}`);
    // cover closes; the aircraft logic forces the switch safe a few frames later -> pushed by the cover
    L.push(`set ${cap} 0`, `run 3 ${dt}`, `set ${e.name} ${e.safe}`, `run 40 ${dt}`);
    // click under the closed cover, logic reverts after 0.1 s (no motion), then one that stays (moves after hold)
    L.push(`set ${e.name} ${bad}`, `run 6 0.02`, `set ${e.name} ${e.safe}`, `run 20 ${dt}`);
    L.push(`set ${e.name} ${bad}`, `run 30 0.02`, `set ${e.name} ${e.safe}`, `run 30 ${dt}`);
    // open, set wrong, close, cover lifted mid-way (push released -> normal flip)
    L.push(`set ${cap} 1`, `run 40 ${dt}`, `set ${e.name} ${bad}`, `run 10 ${dt}`, `set ${cap} 0`, `set ${e.name} ${e.safe}`,
      `run 6 0.02`, `set ${cap} 1`, `run 40 ${dt}`);
    // switch flipped when the cover is almost down (quick 50 ms flip)
    L.push(`set ${e.name} ${bad}`, `run 10 ${dt}`, `set ${cap} 0`, `run 15 0.02`, `set ${e.name} ${e.safe}`, `run 30 0.02`);
  });
  w('swanim_guards.txt', L);
}
// 3. frame time edge cases (dt 0 = pause, dt > 0.25 = hitch) on a few entries
{
  const L = ['# frame-time guard of switch_anim (dt <= 0 or > 0.25 -> 0.02)', 'run 160 0.02'];
  for (const e of E.slice(0, 40)) L.push(`set ${e.name} 1`);
  L.push('run 3 0', 'run 2 0.3');
  for (const e of E.slice(0, 40)) L.push(`set ${e.name} 0`);
  L.push('frame 0.25', 'run 5 0.02');
  for (const e of E.slice(0, 40)) L.push(`set ${e.name} 1`);
  L.push('frame 0.255', 'run 20 0.02');
  w('swanim_dt.txt', L);
}
// 4. animation/ext_anim + rain_mask + vent
{
  const sl = i => `sim/cockpit2/switches/custom_slider_on[${i}]`;
  const L = ['# ext_anim, rain_mask, vent'];
  L.push('set tu154b2/custom/elec/bus27_volt_left 27', 'set tu154b2/custom/elec/bus27_volt_right 27',
    'set tu154b2/custom/sc/gear_defl_eff_0 0.2', 'set tu154b2/custom/sc/gear_defl_eff_1 0.25', 'set tu154b2/custom/sc/gear_defl_eff_2 0.3',
    'set sim/flightmodel2/gear/deploy_ratio[0] 1', 'set sim/flightmodel2/gear/deploy_ratio[1] 1', 'set sim/flightmodel2/gear/deploy_ratio[2] 1',
    'set sim/flightmodel2/gear/eagle_claw_angle_deg[1] 3', 'set sim/flightmodel2/gear/eagle_claw_angle_deg[2] -2',
    'set sim/flightmodel2/gear/tire_steer_command_deg[0] 12.5', 'set sim/flightmodel/controls/vstab2_rud1def 7',
    'set tu154b2/custom/controlls/elev_L_phys -4', 'set tu154b2/custom/controlls/elev_R_phys -3.5',
    'set sim/flightmodel2/wing/wing_tip_deflection_deg[0] 0.8', 'set sim/flightmodel2/misc/gforce_normal 1.2',
    'set sim/flightmodel/weight/m_fuel[4] 4000', 'set sim/flightmodel/weight/m_fuel[5] 4100',
    'set sim/flightmodel/position/indicated_airspeed 140', 'set sim/flightmodel/controls/wing3l_ail1def 5',
    'set sim/flightmodel/controls/wing3r_ail1def -5', 'set sim/flightmodel/position/true_airspeed 30',
    'set tu154b2/custom/controlls/revers_L 0.4', 'set tu154b2/custom/controlls/revers_R 0.8', 'set tu154b2/custom/controlls/brake_emerg 0.6',
    'set tu154b2/custom/sc/rev_eff_0 1', 'set tu154b2/custom/sc/rev_eff_2 0.7', 'set tu154b2/custom/gauges/engine/rpm_high_1 60',
    'set tu154b2/custom/gauges/engine/rpm_high_3 80');
  L.push('run 30 0.02');
  // all sliders open on the ground (no pressure)
  for (let i = 0; i < 12; i++) L.push(`set ${sl(i)} 1`);
  L.push('set tu154b2/custom/switchers/ovhd/vent_1 1', 'set tu154b2/custom/switchers/ovhd/vent_3 1',
    'set tu154b2/custom/anim/table_up_L 1', 'set tu154b2/custom/switchers/wiper_left -1', 'set tu154b2/custom/switchers/wiper_right 1');
  L.push('run 400 0.0167');                                     // windows fully open -> rain_mask fake wipers run
  L.push('set tu154b2/custom/switchers/wiper_left 0', 'set tu154b2/custom/elec/bus115_3_volt 0', 'run 100 0.02');
  for (let i = 0; i < 12; i++) L.push(`set ${sl(i)} 0`);
  L.push('set tu154b2/custom/switchers/ovhd/vent_1 0', 'set tu154b2/custom/anim/table_up_L 0', 'set tu154b2/custom/anim/table_up_R 1');
  L.push('run 400 0.0333');
  // pressurised: openings refused, sliders reset; gear retraction; TAS sweep through the friction table
  L.push('set tu154b2/custom/gauges/airbleed/cabin_diff_new 0.3');
  for (let i = 0; i < 12; i++) L.push(`set ${sl(i)} 1`);
  L.push('run 5 0.02', 'set tu154b2/custom/gauges/airbleed/cabin_diff_new 0.03', 'run 200 0.02');
  for (let k = 0; k <= 20; k++) L.push(`set sim/flightmodel2/gear/deploy_ratio[1] ${(1 - k / 20).toFixed(3)}`,
    `set sim/flightmodel2/gear/deploy_ratio[2] ${(1 - k / 22).toFixed(3)}`, `set sim/flightmodel/position/true_airspeed ${-400 + k * 30}`,
    `set tu154b2/custom/sc/gear_defl_eff_1 ${(-1.5 + k * 0.15).toFixed(3)}`, 'run 3 0.02');
  L.push('set sim/flightmodel/position/true_airspeed 200000', 'run 2 0.02', 'run 3 0', 'run 50 0.1');
  w('ext_anim.txt', L);
}
console.log(Object.entries(S).map(([k, v]) => `${k}: ${v} lines`).join('\n'));
