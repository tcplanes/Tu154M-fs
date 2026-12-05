// Writes the ENV test scenarios (scenarios/env_*.txt): fire_system, antiice, kskv, msrp. node gen_env_scenarios.js
// Header lines: "# systems:" = native systems to run (C++), "# modules:" = tu154 files under Custom Module (Lua oracle).
'use strict';
const fs = require('fs'), path = require('path');
const T = __dirname;
const w = (name, lines) => fs.writeFileSync(path.join(T, 'scenarios', name), lines.join('\n') + '\n');
const C = 'tu154b2/custom/';

// ---------------------------------------------------------------------------------------------------- fire_system
{
  const L = ['# systems: fire_panel fire_logic', '# modules: fire_system/fire_panel.lua fire_system/fire_logic.lua'];
  const s = (n, v) => L.push(`set ${n} ${v}`);
  const run = (n, dt = 0.02) => L.push(`run ${n} ${dt}`);
  for (let i = 0; i < 3; i++) s(`sim/flightmodel/engine/ENGN_N1_[${i}]`, 50);   // no startup reset in the oracle
  s(C + 'switchers/eng/fire_buzzer_cap', 1);
  run(5);
  s(C + 'elec/bus27_volt_left', 27); s(C + 'elec/bus27_volt_right', 27.5);
  run(5);
  s(C + 'switchers/eng/fire_main_switch', 1); s('sim/custom/b2/azs_fireext1', 1); s('sim/custom/b2/azs_fireext2', 1);
  s(C + 'switchers/eng/fire_buzzer', 1);
  run(20);
  s(C + 'buttons/lamp_test_fire_panel', 1); run(5); s(C + 'buttons/lamp_test_fire_panel', 0); run(3);
  s(C + 'buttons/eng/ext_test', 1); run(5); s(C + 'buttons/eng/ext_test', 0); run(3);
  // sensor test: azs 1 off so the test groups count
  s('sim/custom/b2/azs_fireext1', 0); run(5);
  for (let g = 0; g <= 4; g++) for (let t = 0; t <= 5; t += 1) {
    s(C + 'switchers/eng/fire_place_sel', g); s(C + 'switchers/eng/fire_sensor_sel', t); run(30, 0.0167);
  }
  s(C + 'switchers/eng/fire_buzzer', 0); s(C + 'switchers/eng/fire_place_sel', 2); s(C + 'switchers/eng/fire_sensor_sel', 1); run(40);
  s(C + 'switchers/eng/fire_buzzer', 1); run(40);
  s(C + 'switchers/eng/fire_place_sel', 0); s(C + 'switchers/eng/fire_sensor_sel', 0);
  s('sim/custom/b2/azs_fireext1', 1); run(10);
  // reset the valves the tests opened: power cycle
  s(C + 'switchers/eng/fire_main_switch', 0); run(3); s(C + 'switchers/eng/fire_main_switch', 1); run(3);
  // engine 1 fire: detection, automatic bottle 1, extinguishing delay
  s(C + 'fuel/fire_vlv_open_1', 1);
  s('sim/operation/failures/rel_engfir0', 6); run(400);
  s(C + 'buttons/eng/fire_ext_2', 1); run(3); s(C + 'buttons/eng/fire_ext_2', 0); run(300);
  s('sim/operation/failures/rel_engfir0', 6); run(20);
  s(C + 'buttons/eng/fire_ext_3', 1); run(3); s(C + 'buttons/eng/fire_ext_3', 0); run(400);
  // failure repaired -> reset of the extinguishing state
  s('sim/operation/failures/rel_engfir0', 0);
  s('sim/operation/failures/rel_engfai0', 6); run(10); s('sim/operation/failures/rel_engfai0', 0); run(10);
  // EFB refills the bottles, several fires at once
  for (const n of ['ext_used_1', 'ext_used_2', 'ext_used_3']) s(C + 'fire/' + n, 0);
  s(C + 'fuel/fire_vlv_open_1', 0);
  for (let seed = 0; seed < 6; seed++) {
    s('sim/operation/failures/rel_engfir1', 6); s('sim/operation/failures/rel_engfir2', 6); s('sim/operation/failures/rel_engfir3', 6);
    run(60);
    s(C + 'buttons/eng/fire_ext_2', 1); run(2); s(C + 'buttons/eng/fire_ext_2', 0); run(30);
    s(C + 'buttons/eng/fire_ext_3', 1); run(2); s(C + 'buttons/eng/fire_ext_3', 0); run(400);
    for (const n of ['ext_used_1', 'ext_used_2', 'ext_used_3', 'eng2_ext_used', 'eng3_ext_used', 'apu_ext_used']) s(C + 'fire/' + n, 0);
    run(5);
  }
  s('sim/operation/failures/rel_engfir1', 0); s('sim/operation/failures/rel_engfir2', 0); s('sim/operation/failures/rel_engfir3', 0);
  L.push('cmd sim/operation/fix_all_systems 0', 'cmd sim/operation/fix_all_systems 2'); run(5);
  // manual halon buttons, neutral gas
  for (const b of ['fire_eng1_button', 'fire_eng2_button', 'fire_eng3_button', 'fire_apu_button']) {
    s('sim/custom/b2/' + b, 1); run(3); s('sim/custom/b2/' + b, 0); run(10);
  }
  s(C + 'buttons/eng/neutral_gas', 1); run(3); s(C + 'buttons/eng/neutral_gas', 0); run(5);
  // smoke detector tests
  for (const b of [C + 'buttons/eng/smoke_test', 'sim/custom/buttons/eng/smoke_test_1', 'sim/custom/buttons/eng/smoke_test_6',
    'sim/custom/b2/smoke_1_button', 'sim/custom/b2/smoke_2_button']) {
    s(b, 1); run(80); s(b, 0); run(10);
  }
  // lamps: night, vibration, bus voltages, front lamp test
  s(C + 'lights/day_night_set', 1); s(C + 'lights/engines/eng2_dangerous_vibro', 1); run(5);
  s(C + 'elec/bus27_volt_right', 20); s(C + 'buttons/lamp_test_fire_panel', 1); run(5); s(C + 'buttons/lamp_test_fire_panel', 0);
  s(C + 'elec/bus27_volt_left', 12); run(10);
  s(C + 'elec/bus27_volt_left', 27); s(C + 'switchers/eng/fire_main_switch', 0); run(10);
  s('tu154b2/crew/ismaster', 1); run(5);
  w('env_fire.txt', L);
}

// ---------------------------------------------------------------------------------------------------- antiice
for (const warm of [false, true]) {
  const L = ['# systems: antiice_panel antiice_logic antiice_fails',
    '# modules: antiice/antiice_panel.lua antiice/antiice_logic.lua antiice/antiice_fails.lua'];
  const s = (n, v) => L.push(`set ${n} ${v}`);
  const run = (n, dt = 0.1) => L.push(`run ${n} ${dt}`);
  for (let i = 0; i < 3; i++) s(`sim/flightmodel/engine/ENGN_N1_[${i}]`, 50);
  s('sim/weather/aircraft/temperature_leadingedge_deg_c', warm ? 12 : -12);
  s('sim/flightmodel2/gear/tire_vertical_deflection_mtr[1]', 0.05);
  s('sim/weather/aircraft/snow_on_aircraft_ratio', 0.4);
  s(C + 'bleed/cockpit_temp', 18);
  if (warm) s('sim/flightmodel/engine/ENGN_N2_[0]', 60);
  run(1, 0.02); run(30, 0.05);
  s(C + 'elec/bus27_volt_left', 27); s(C + 'elec/bus27_volt_right', 27); s(C + 'elec/bus115_1_volt', 115);
  s(C + 'elec/bus115_2_volt', 115); s(C + 'elec/bus115_3_volt', 115);
  run(80);   // past start_timer 5 s
  // SOI-21: test, detection
  s(C + 'switchers/eng/soi21_on', 1); run(20);
  s(C + 'buttons/eng/soi21_test', 1); run(1); s(C + 'buttons/eng/soi21_test', 0); run(900);
  s('sim/flightmodel/failures/aoa_ice3', 0.1); run(50); s('sim/flightmodel/failures/aoa_ice3', 0); run(1500);
  s(C + 'failures/rio_fail', 1); s('sim/flightmodel/failures/aoa_ice3', 0.1); run(20); s(C + 'failures/rio_fail', 0); run(20);
  s('sim/flightmodel/failures/aoa_ice3', 0); s(C + 'buttons/eng/soi21_test', 1); run(3); s(C + 'buttons/eng/soi21_test', 0);
  s(C + 'elec/bus27_volt_right', 0); run(5); s(C + 'elec/bus27_volt_right', 27);
  // window heat (thermal model), pitot heat (probes burn out after a long time without airflow)
  s(C + 'switchers/ovhd/window_heat_1', 1); s(C + 'switchers/ovhd/window_heat_2', -1); s(C + 'switchers/ovhd/window_heat_3', 1);
  s(C + 'switchers/ovhd/pitot_heat_1', 1); s(C + 'switchers/ovhd/pitot_heat_2', -1); s(C + 'switchers/ovhd/pitot_heat_3', 1);
  run(3000, 0.5);
  s(C + 'failures/window_heat_fail_3', 1); s('sim/flightmodel2/gear/tire_vertical_deflection_mtr[1]', 0.3);
  s('sim/flightmodel2/position/true_airspeed', 220); s('sim/flightmodel/position/indicated_airspeed', 280);
  s('sim/flightmodel/failures/ice_delta', 0.001);
  run(1500, 0.5);
  s(C + 'switchers/ovhd/window_heat_1', 0); s(C + 'switchers/ovhd/window_heat_2', 1); run(600, 0.5);
  // engine inlets, wing / stab, slat heat on the ground
  for (let i = 1; i <= 3; i++) s(C + `gauges/engine/rpm_high_${i}`, 40 + 20 * i);
  s(C + 'switchers/eng/antiice_eng_1', 1); s(C + 'switchers/eng/antiice_eng_2', 1); run(10, 0.05);
  s(C + 'switchers/eng/antiice_eng_3', 1); s(C + 'switchers/eng/antiice_wing', 1); run(800, 0.1);
  s('sim/operation/failures/rel_ice_inlet_heat2', 6); s('sim/operation/failures/rel_ice_surf_heat', 6); run(100);
  s(C + 'switchers/eng/antiice_eng_1', 0); s(C + 'switchers/eng/antiice_wing', 0); run(400);
  s('sim/flightmodel2/gear/tire_vertical_deflection_mtr[1]', 0.05);
  s(C + 'switchers/eng/antiice_slats', 1); run(1800, 0.1);
  s(C + 'elec/pos_block', 1); run(10); s(C + 'elec/pos_block', 0); run(400);
  s('sim/custom/t154gnd/snow_fuse', 0.5); run(10);
  // random failures: certain-ish with failures_enabled 16, then disabled -> reset
  s(C + 'failures/failures_enabled', 16); run(3000, 0.1);
  s(C + 'failures/failures_enabled', 0); run(10);
  s(C + 'elec/bus27_volt_left', 0); s(C + 'elec/bus27_volt_right', 0); run(50);
  s('tu154b2/crew/ismaster', 1); run(5);
  w(warm ? 'env_antiice_warm.txt' : 'env_antiice.txt', L);
}

// ---------------------------------------------------------------------------------------------------- kskv
for (const v of [{ name: 'env_kskv', real: 0, warm: false }, { name: 'env_kskv_reg', real: 1, warm: false },
  { name: 'env_kskv_warm', real: 0, warm: true }]) {
  const L = ['# systems: kskv_panel kskv_bleed kskv_cond kskv_sard kskv_fails',
    '# modules: kskv/kskv_panel.lua kskv/kskv_bleed.lua kskv/kskv_cond.lua kskv/kskv_sard.lua kskv/kskv_fails.lua'];
  const s = (n, x) => L.push(`set ${n} ${x}`);
  const run = (n, dt = 0.05) => L.push(`run ${n} ${dt}`);
  const A = C + 'switchers/airbleed/';
  for (let i = 0; i < 3; i++) s(`sim/flightmodel/engine/ENGN_N1_[${i}]`, 50);
  for (const c of ['dubler_on_cap', 'emerg_decompress_cap']) s(A + c, 1);
  s(C + 'switchers/eng/sard_disable_cap', 1);
  s('sim/custom/t154cfg/apu_heat_start', v.real);
  const amb = (t, p, rho, alt) => {
    s('sim/weather/temperature_ambient_c', t); s('sim/cockpit2/temperature/outside_air_LE_temp_degc', t + 2);
    s('sim/weather/aircraft/temperature_leadingedge_deg_c', t + 2); s('sim/weather/aircraft/barometer_current_pas', p);
    s('sim/weather/rho', rho); s('sim/flightmodel2/position/pressure_altitude', alt);
  };
  amb(v.warm ? 28 : -5, 101325, 1.225, 0);
  s('sim/flightmodel2/gear/tire_vertical_deflection_mtr[1]', 0.2);
  if (v.warm) for (let i = 1; i <= 3; i++) s(C + `gauges/engine/rpm_high_${i}`, 75);
  run(1, 0.02); run(30, 0.02);
  s(C + 'elec/bus27_volt_left', 27); s(C + 'elec/bus27_volt_right', 27); s(C + 'elec/bus115_1_volt', 115);
  s(C + 'elec/bus115_3_volt', 115);
  run(500);   // past the 20 s start timers
  // APU bleed, packs on, automatic regulation
  s(C + 'eng/apu_n1', 100); s(C + 'eng/apu_air_doors', 1);
  s(A + 'psvp_left_on', 1); s(A + 'psvp_right_on', 1); s(A + 'air_valve_left', 1); s(A + 'air_valve_right', 1);
  s('sim/custom/b2/art', 1);
  for (const m of ['left_sys_mode_set', 'right_sys_mode_set', 'cockpit_mode_set', 'cabin1_mode_set', 'cabin2_mode_set']) s(A + m, 1);
  s(A + 'left_sys_temp_set', 15); s(A + 'right_sys_temp_set', 10); s(A + 'cockpit_temp_set', 22); s(A + 'cabin1_temp_set', 20);
  s(A + 'cabin2_temp_set', 24); s(C + 'switchers/eng/door_heat', 1);
  run(3000, 0.1);
  // engines, bleed valves, start system, ejector
  for (let i = 1; i <= 3; i++) { s(C + `gauges/engine/rpm_high_${i}`, 60 + 8 * i); s(A + `eng_valve_${i}`, 1); }
  s(C + 'start/start_sys_work', 1); run(100, 0.1); s(C + 'start/start_sys_work', 0);
  s('sim/custom/b2/airflow_eject', 1); s('sim/flightmodel2/position/true_airspeed', 0);
  run(2000, 0.1);
  s(C + 'eng/apu_air_doors', 0); s(C + 'eng/apu_n1', 0); run(600, 0.1);
  // manual modes, VVR "cold" hold (all to cold), cabin 1 hold
  for (const [m, x] of [['left_sys_mode_set', 3], ['right_sys_mode_set', 2], ['cockpit_mode_set', 3], ['cabin1_mode_set', 2], ['cabin2_mode_set', 3]])
    s(A + m, x);
  run(600, 0.1);
  s('sim/custom/b2/vvr_1', 2); run(70, 0.1); s('sim/custom/b2/vvr_1', 0); run(30, 0.1);
  for (const m of ['left_sys_mode_set', 'right_sys_mode_set', 'cockpit_mode_set', 'cabin1_mode_set', 'cabin2_mode_set']) s(A + m, 1);
  s(A + 'cabin1_mode_set', 2); run(70, 0.1); s(A + 'cabin1_mode_set', 1); run(30, 0.1);
  // doors / windows on the ground, ARD heat
  s(C + 'anim/pax_door_1', 1); s(C + 'anim/cockpit_door', 1); s(C + 'anim/cockpit_window_left', 0.5); run(300, 0.1);
  s(C + 'anim/pax_door_1', 0); s(C + 'anim/cockpit_door', 0); s(C + 'anim/cockpit_window_left', 0); run(50, 0.1);
  s(C + 'switchers/eng/tail_temp_heat', 1); s(C + 'payload/zone_1', 2000); s(C + 'payload/zone_4', 3000);
  // flight: climb to 9 km, SARD program
  s('sim/flightmodel2/gear/tire_vertical_deflection_mtr[1]', 0); s('sim/custom/b2/airflow_eject', 0);
  s(C + 'switchers/sard/sard_cabin_press_set_osn', 760); s(C + 'switchers/sard/sard_diff_set_osn', 0.63);
  s(C + 'switchers/sard/sard_spd_set_osn', 0.5); s(C + 'switchers/sard/sard_cabin_press_set_dbl', 740);
  s(C + 'switchers/sard/sard_diff_set_dbl', 0.6); s(C + 'switchers/sard/sard_spd_set_dbl', 0.2);
  s('sim/flightmodel/position/indicated_airspeed', 280); s('sim/flightmodel2/position/true_airspeed', 200);
  for (let k = 1; k <= 30; k++) {
    const alt = k * 1000, p = 101325 * Math.pow(1 - 2.25577e-5 * alt * 0.3048, 5.25588);
    amb(-5 - k * 1.8, p, 1.225 * p / 101325, alt);
    run(200, 0.1);
  }
  run(1500, 0.1);
  s(A + 'dubler_on', 1); run(600, 0.1); s(A + 'dubler_on', 0);
  s(C + 'failures/valve_2', 1); s(C + 'failures/srd_regulator_1', 1); run(600, 0.1);
  s(C + 'failures/valve_2', 0); s(C + 'failures/srd_regulator_1', 0); run(300, 0.1);
  s(C + 'buttons/eng/srd_buzzer_test', 1); s(C + 'buttons/lamp_test_srd', 1); s(C + 'buttons/lamp_test_front', 1); run(40);
  s(C + 'buttons/eng/srd_buzzer_test', 0); s(C + 'buttons/lamp_test_srd', 0); s(C + 'buttons/lamp_test_front', 0); run(10);
  for (let k = 0; k <= 5; k++) { s(A + 'sys_temp_select', k); run(100); }
  s(A + 'cabin_sel', 1); run(100);
  s(C + 'failures/airbleed_2', 1); s(C + 'failures/tth_left_fail', 1); run(500, 0.1);
  s(C + 'failures/airbleed_2', 0); s(C + 'failures/tth_left_fail', 0);
  s(A + 'emerg_decompress', 1); run(600, 0.1); s(A + 'emerg_decompress', 0); run(300, 0.1);
  s(C + 'switchers/eng/sard_disable', 1); run(300, 0.1); s(C + 'switchers/eng/sard_disable', 0);
  s(C + 'failures/psvp_fail_left', 1); run(300, 0.1); s(C + 'failures/psvp_fail_left', 0);
  // descent with a fast rate
  for (let k = 29; k >= 0; k -= 3) {
    const alt = k * 1000, p = 101325 * Math.pow(1 - 2.25577e-5 * alt * 0.3048, 5.25588);
    amb(-5 - k * 1.8, p, 1.225 * p / 101325, alt);
    run(100, 0.1);
  }
  s('sim/flightmodel2/gear/tire_vertical_deflection_mtr[1]', 0.2); run(600, 0.1);
  s(C + 'startup/cold_seq', 1); run(50);
  s(C + 'failures/failures_enabled', 16); run(3000, 0.1); s(C + 'failures/failures_enabled', 0); run(10);
  s(C + 'elec/bus27_volt_left', 0); s(C + 'elec/bus27_volt_right', 0); run(100); s(C + 'elec/bus27_volt_left', 27); run(200);
  s('tu154b2/crew/ismaster', 1); run(10);
  L.push('frame 0'); L.push('frame 0.3');
  w(v.name + '.txt', L);
}

// ---------------------------------------------------------------------------------------------------- msrp
{
  const L = ['# systems: msrp_panel msrp_logic', '# modules: msrp/msrp_panel.lua msrp/msrp_logic.lua'];
  const s = (n, x) => L.push(`set ${n} ${x}`);
  const run = (n, dt = 0.05) => L.push(`run ${n} ${dt}`);
  const E = C + 'switchers/eng/';
  for (let i = 0; i < 3; i++) s(`sim/flightmodel/engine/ENGN_N1_[${i}]`, 50);
  run(10);
  s(C + 'elec/bus27_volt_left', 27); s(C + 'elec/bus27_volt_right', 27); run(40);
  s(E + 'msrp_mlp_1', 0); s(E + 'msrp_mlp_2', 0); s(E + 'msrp_main_switch', 1); run(100);
  s(C + 'buttons/lamp_test_msrp', 1); run(10); s(C + 'buttons/lamp_test_msrp', 0);
  s(E + 'msrp_night_day', 1); s(C + 'switchers/ovhd/mars_on', 1); run(20);
  s('sim/flightmodel2/gear/on_ground[1]', 1); run(20);
  // MLP 2 on the ground: recording starts, lamps blink
  s(E + 'msrp_mlp_2', 1); run(400);
  // data for the rows
  const vals = {
    'sim/time/total_flight_time_sec': 1234.567, 'sim/cockpit2/clock_timer/zulu_time_hours': 9,
    'sim/cockpit2/clock_timer/zulu_time_minutes': 5, 'sim/cockpit2/clock_timer/zulu_time_seconds': 42,
    'sim/flightmodel/position/latitude': 55.9726123456, 'sim/flightmodel/position/longitude': 37.4146987654,
    'sim/flightmodel/position/true_psi': 245.678, 'sim/flightmodel/position/elevation': 1234.5678,
    [C + 'gyro/mgv_contr_pitch']: 3.456, [C + 'gyro/mgv_contr_roll']: -12.345,
    'sim/cockpit2/gauges/indicators/sideslip_degrees': -0.004, [C + 'controlls/yoke_pitch']: 0.123,
    [C + 'controlls/yoke_roll']: -0.456, [C + 'controlls/pedals']: 0.05, [C + 'trimmers/int_pitch_trim']: -0.2,
    [C + 'gauges/misc/stab_ind']: -3.5, [C + 'gauges/misc/flap_left_ind']: 28, [C + 'gauges/misc/flap_right_ind']: 28,
    'sim/flightmodel2/controls/slat1_deploy_ratio': 1, 'sim/flightmodel/controls/wing3l_ail1def': 2.5,
    'sim/flightmodel/controls/hstab1_elv1def': -4.2, 'sim/flightmodel/controls/vstab2_rud1def': 1.1,
    'sim/flightmodel/controls/wing2l_spo1def': 10, 'sim/flightmodel2/wing/speedbrake1_deg[1]': 25,
    'sim/weather/barometer_sealevel_inhg': 29.5, [C + 'misc/rv5_alt_left']: 456.78,
    'sim/cockpit2/gauges/indicators/vvi_fpm_pilot': -800, [C + 'gauges/misc/aoa_ind']: 5.5,
    [C + 'gauges/misc/gforce_ind']: 1.13, [C + 'svs/machno']: 0.7812, [C + 'tks/course_gmk']: 123.4,
    [C + 'tks/course_gpk']: 125.9, [C + 'radio/nav1_cs']: -0.3, [C + 'radio/nav1_gs']: 0.4,
    [C + 'radio/nav1_cs_flag']: 1, 'sim/weather/wind_direction_degt': 270.5, 'sim/weather/wind_speed_kt': 15.3,
    [C + 'gauges/engine/rpm_high_1']: 88.123, [C + 'gauges/engine/rpm_high_2']: 87.9, [C + 'gauges/engine/rpm_high_3']: 88.4,
    'sim/flightmodel/engine/ENGN_propmode[1]': 3, [C + 'gauges/eng/fuel_flow_1']: 2345.67,
    'sim/flightmodel/weight/m_total': 87654.3, [C + 'misc/cg_pos_actual']: 25.4, 'sim/flightmodel/weight/m_fuel_total': 23456.7,
    'sim/flightmodel2/gear/tire_vertical_deflection_mtr[2]': 0.2, 'sim/flightmodel2/gear/deploy_ratio[0]': 1,
    'sim/flightmodel2/gear/deploy_ratio[1]': 1, 'sim/flightmodel2/gear/deploy_ratio[2]': 1,
    [C + 'absu/roll_main_mode']: 2, [C + 'absu/pitch_main_mode']: 3, 'sim/cockpit/misc/middle_marker_lit': 1,
  };
  for (const [n, x] of Object.entries(vals)) s(n, x);
  run(100);
  s(E + 'msrp_mlp_2', 0); s('sim/cockpit2/gauges/indicators/airspeed_kts_pilot', 140); s('sim/flightmodel2/gear/on_ground[1]', 0);
  s('sim/cockpit/misc/middle_marker_lit', 0); s('sim/cockpit/misc/outer_marker_lit', 1);
  for (let k = 0; k < 30; k++) {   // changing values
    s('sim/flightmodel/position/elevation', 1234.5678 + k * 37.31); s(C + 'gyro/mgv_contr_roll', -12.345 + k * 0.917);
    s('sim/time/total_flight_time_sec', 1234.567 + k * 1.37); run(25);
  }
  s('sim/cockpit2/gauges/indicators/airspeed_kts_pilot', 0); run(60);   // stops, new file name
  s(E + 'msrp_route_one', 1); run(30); s(E + 'msrp_mlp_1', 1); run(200);
  s(E + 'msrp_main_switch', 0); run(40); s(C + 'elec/gen2_work', 1); run(40);
  s(C + 'elec/bus27_volt_right', 0); run(40); s(C + 'elec/bus27_volt_left', 0); run(40);
  w('env_msrp.txt', L);
}
