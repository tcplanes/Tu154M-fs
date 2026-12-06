// xp154 xtlua/init/scripts/T154.btwo: AUASP (AoA) needle smoothing, misc caps (elevator trim PK, gen bus auto, RV-5
// lamp limits, SRD buzzer, ARD flood), nav TO/FROM lamp hold on the front lamp test, APU fire crane, SD-67 DME
// (nav 5/6 frequency rounding / wrap, power, distance, damped drum digits), 27 V / VU ammeter needles, APU RAP
// selector, KURS-MP course flip, RT-12 / gear fan caps, startup-running defaults.
// Kept as xp154:
//  - `simDR_nav_dme_mhz = simDR_nav_mhz` assigns an array wrapper to an array dataref global: XTLua's wrap_dref_any
//    __set returns early once .arr is cached -> no effect, no error (the rest of after_physics runs).
//  - damping_1_di2 / damping_2_di2 typos: the second digit never gets the 88 kick.
//  - revers*_lit_* and stp_eng*_temp_podsh are Lua locals / stray globals with no dataref -> no output, not ported.
//  - needle_27_volt_loc never changes (0): the 27 V needle decays toward 0.
#include "xt.h"
#include "../avx/navdb.h"
#include <cmath>
#include <cstdio>

namespace t154 {
namespace xt {
namespace {

// sim datarefs (X-Plane names, read through sim())
const char *const NAV_MHZ = "sim/cockpit2/radios/actuators/nav_frequency_Mhz";
const char *const NAV_KHZ = "sim/cockpit2/radios/actuators/nav_frequency_khz";
const char *const NAV_POWER = "sim/cockpit2/radios/actuators/nav_power";
const char *const NAV_HAS_DME = "sim/cockpit2/radios/indicators/nav_has_dme";
const char *const NAV_DIST = "sim/cockpit2/radios/indicators/nav_dme_distance_nm";
const char *const KMP1_CRS = "sim/cockpit/radios/nav1_obs_degm";
const char *const KMP2_CRS = "sim/cockpit/radios/nav2_obs_degm";
const char *const HSI_SEL = "sim/cockpit/switches/HSI_selector";
const char *const ARD_BRT = "sim/cockpit2/switches/instrument_brightness_ratio";
const char *const WHEEL_GND = "sim/flightmodel2/gear/on_ground";
const char *const STARTUP_RUNNING = "sim/operation/prefs/startup_running";
const char *const VR_ON = "sim/graphics/VR/enabled";

// tu154b2/... and sim/custom/... datarefs (resolved by name in the chunk)
D d_auasp, d_auasp_ctr, d_sc_ismaster, d_sc_nose_defl, d_auasp_new;
D d_elev1_pk, d_elev2_pk, d_elev1_pk_cap, d_elev2_pk_cap, d_gen_auto[3], d_gen_auto_cap[3];
D d_front_lamp_test, d_nav1_to, d_nav2_to, d_nav1_from, d_nav2_from;
D d_rv5_1_lit, d_rv5_2_lit, d_rv5_1_lim, d_rv5_2_lim, d_srd_buzzer, d_srd_buzzer_cap, d_groza_ext, d_groza_rot;
D d_bus27_volt, d_ard_lit_set, d_fire_ng, d_fire_ng_cap, d_airflow_eject_cap, d_airflow_eject;
D d_fp_reverse_1, d_fp_reverse_3, d_front_opora, d_back_opora, d_opora_sel;
D d_apu_crane, d_apu_crane_cap, d_apu_p_fuel;
D d_apu_rap_sel, d_apu_rap_sel_move, d_sel_27_amp, d_bat_amp[4], d_vu1_amp, d_vu2_amp, d_vu_res_amp;
D d_needle_27_volt, d_needle_27_amp, d_needle_vu1, d_needle_vu2, d_needle_vu_res;
D d_nav1_rotary, d_sd75_1, d_sd75_2, d_36vl, d_36vr, d_temp_cockpit, d_sd_mode;
D d_sd1_test, d_sd2_test, d_sd1_blank, d_sd2_blank, d_sd1_reserv, d_sd2_reserv, d_sd1_km, d_sd2_km, d_dig1[4], d_dig2[4];
D d_kmp1_dir, d_kmp2_dir;
D d_eng_temp_ctrl[3], d_vvr1, d_vvr2, d_art, d_vibro_pwr[3];
D d_rt12_dis[3], d_rt12_cap[3], d_gear_fan;
D d_azs_fireext1, d_azs_fireext2, d_flaps_power;

// locals
double nav1_to_loc, nav2_to_loc, nav1_from_loc, nav2_from_loc;
double auasp_loc, auasp_delta;
double revers1_on, revers1_set, revers3_on, revers3_set, opora_sel_loc;
double aircraft_loaded, sel_27_amp_loc, needle_27_volt_loc, apu_rap_sel_move_loc;
double kmp1_dir_loc, kmp2_dir_loc;
double mhz1, mhz2, khz1, khz2, sd1_run, sd2_run;
double dig1_loc[4], dig2_loc[4], dig1_loc1[4], dig2_loc1[4], damp1[4], damp2[4];

void auasp() {
  auasp_delta = auasp_loc - xg(d_auasp_new);
  double nose_gnd = sim(WHEEL_GND, 0);
  if (xg(d_sc_ismaster) == 1) nose_gnd = xg(d_sc_nose_defl) > 0.001 ? 1 : 0;
  if (std::fabs(xg(d_auasp_ctr)) > 0) auasp_loc = xg(d_auasp);
  else if (nose_gnd < 1) auasp_loc = xg(d_auasp);
  if (auasp_delta > 0.3) xs(d_auasp_new, xg(d_auasp_new) + std::fabs(auasp_delta) * 0.15);
  else if (auasp_delta < 0) xs(d_auasp_new, xg(d_auasp_new) - std::fabs(auasp_delta) * 0.15);
}

void misc() {
  if (xg(d_elev1_pk_cap) < 1) xs(d_elev1_pk, 0);
  if (xg(d_elev2_pk_cap) < 1) xs(d_elev2_pk, 0);
  for (int i = 0; i < 3; ++i)
    if (xg(d_gen_auto_cap[i]) < 1) xs(d_gen_auto[i], 0);
  if (xg(d_front_lamp_test) < 1) {
    nav1_to_loc = xg(d_nav1_to); nav2_to_loc = xg(d_nav2_to);
    nav1_from_loc = xg(d_nav1_from); nav2_from_loc = xg(d_nav2_from);
  } else {
    xs(d_nav1_to, nav1_to_loc); xs(d_nav2_to, nav2_to_loc);
    xs(d_nav1_from, nav1_from_loc); xs(d_nav2_from, nav2_from_loc);
  }
  if (xg(d_rv5_1_lit) > xg(d_rv5_1_lim)) xs(d_rv5_1_lit, xg(d_rv5_1_lim));
  if (xg(d_rv5_2_lit) > xg(d_rv5_2_lim)) xs(d_rv5_2_lit, xg(d_rv5_2_lim));
  sim_set(HSI_SEL, 0);
  if (xg(d_srd_buzzer_cap) < 1) xs(d_srd_buzzer, 1);
  if (xg(d_groza_ext) < 1) xs(d_groza_rot, 0);
  sim_set(ARD_BRT, xg(d_bus27_volt) > 5 ? xg(d_ard_lit_set) : 0, 30);
}

void data() {
  if (aircraft_loaded > 0) {
    if (sim(STARTUP_RUNNING) > 0) {
      for (int i = 0; i < 3; ++i) { xs(d_eng_temp_ctrl[i], 1); xs(d_vibro_pwr[i], 1); }
      xs(d_vvr1, 1); xs(d_vvr2, 1); xs(d_art, 1);
    }
    aircraft_loaded = 0;
  }
  // bus36: local only
}

void eng() {
  // reverse lamp blink state: Lua locals with no dataref output (kept for fidelity of the state machine)
  if (xg(d_fp_reverse_1) > 0 && revers1_set < 1) { revers1_on = 3; revers1_set = 1; }
  else if (xg(d_fp_reverse_1) < 1) { revers1_on = 0; revers1_set = 0; }
  if (xg(d_fp_reverse_3) > 0 && revers3_set < 1) { revers3_on = 3; revers3_set = 1; }
  else if (xg(d_fp_reverse_3) < 1) { revers3_on = 0; revers3_set = 0; }
  if (revers1_on > 0.1) revers1_on -= 3 * sp();
  if (revers3_on > 0.1) revers3_on -= 3 * sp();
  if (sim(VR_ON) == 0) {
    if (xg(d_front_opora) > 0) { opora_sel_loc = 1; xs(d_opora_sel, 1); }
    else if (xg(d_back_opora) > 0) { opora_sel_loc = 1; xs(d_opora_sel, -1); }
    else if (opora_sel_loc > 0) { opora_sel_loc = 0; xs(d_opora_sel, 0); }
  }
}

void apu() {
  xs(d_apu_crane, 1);
  xs(d_apu_crane_cap, 0);
  if (xg(d_apu_crane) < 1) xs(d_apu_p_fuel, 0);
}

void bleed() { if (xg(d_airflow_eject_cap) < 1) xs(d_airflow_eject, 0); }
void fire_system() { if (xg(d_fire_ng_cap) < 1) xs(d_fire_ng, 0); }

void needle(D n, double target, double gain) {
  const double delta = target - xg(n);
  if (delta > 0.01) xs(n, xg(n) + std::fabs(delta) * gain);
  else if (delta < 0) xs(n, xg(n) - std::fabs(delta) * gain);
}

void elec() {
  const double mv = xg(d_apu_rap_sel_move), sel = xg(d_apu_rap_sel);
  if (mv > 0) {
    if (sel == 0 && apu_rap_sel_move_loc < 1) { xs(d_apu_rap_sel, sel + 1); apu_rap_sel_move_loc = 1; }
    else if (sel == -1 && apu_rap_sel_move_loc < 1) { xs(d_apu_rap_sel, sel + 2); apu_rap_sel_move_loc = 1; }
  } else if (mv < 0) {
    if (sel > -1 && apu_rap_sel_move_loc < 1) { xs(d_apu_rap_sel, sel - 1); apu_rap_sel_move_loc = 1; }
    else if (sel == -1 && apu_rap_sel_move_loc < 1) { xs(d_apu_rap_sel, sel + 1); apu_rap_sel_move_loc = 1; }
  } else {
    apu_rap_sel_move_loc = 0;
  }
  const double s27 = xg(d_sel_27_amp);
  if (sel_27_amp_loc - s27 > 0.5) sel_27_amp_loc -= 0.05;
  else if (sel_27_amp_loc - s27 < -0.5) sel_27_amp_loc += 0.05;
  else sel_27_amp_loc = s27;
  needle(d_needle_27_volt, needle_27_volt_loc, 0.15);
  double amp = 0;
  if (xg(d_bus27_volt) > 0) {
    for (int i = 0; i < 4; ++i)
      if (sel_27_amp_loc == i) amp = std::fmin(xg(d_bat_amp[i]), 500);
  }
  needle(d_needle_27_amp, amp, 0.15);
  needle(d_needle_vu1, std::fmin(xg(d_vu1_amp), 400), 0.08);
  needle(d_needle_vu2, std::fmin(xg(d_vu2_amp), 400), 0.08);
  needle(d_needle_vu_res, std::fmin(xg(d_vu_res_amp), 400), 0.08);
}

void sd_run(double &run, D sd75, D v36) {
  if (xg(sd75) > 0 && xg(v36) > 5) { if (run > 0) run -= 1.1 * sp(); }
  else if (xg(d_temp_cockpit) < 23) run = 25 - xg(d_temp_cockpit);
  else run = 2;
}
void sd_dist(int nav, double run, D reserv, D test, D blank, D km) {
  if (xg(reserv) < 1 && run < 1) {
    sim_set(NAV_POWER, 1, nav);
    if (xg(test) > 0) { xs(km, 206.7 / (1.852 - 0.852 * xg(d_sd_mode))); xs(blank, 0); }
    else if (sim(NAV_HAS_DME, nav) > 0) { xs(km, sim(NAV_DIST, nav) * (1 + 0.852 * xg(d_sd_mode))); xs(blank, 0); }
    else if (xg(d_sd2_test) < 1) xs(blank, 1);   // xp154 checks sd67_2_test for both units
  } else {
    xs(blank, 1);
    sim_set(NAV_POWER, 0, nav);
  }
}
void digits(double km, double *loc) {
  loc[0] = std::floor(km * 0.01);
  loc[1] = std::floor(km * 0.1) - loc[0] * 10;
  loc[2] = std::floor(km) - loc[1] * 10 - loc[0] * 100;
  loc[3] = std::floor(km * 10) - loc[0] * 1000 - loc[1] * 100 - loc[2] * 10;
}
void drums(const double *loc, double *loc1, double *damp, const D *out) {
  for (int i = 0; i < 4; ++i) {
    const double d = loc[i] - loc1[i];
    if (d > 0) loc1[i] += 11 * std::fabs(d) * sp();
    else if (d < 0.02) loc1[i] -= 11 * std::fabs(d) * sp();
    else loc1[i] = loc[i];
  }
  for (int i = 0; i < 4; ++i)   // digit 2: damping_N_di2 typo, never kicked
    if (i != 1 && std::fabs(loc[i] - loc1[i]) > 0.5 && damp[i] == -25) damp[i] = 88;
  for (int i = 0; i < 4; ++i) damp[i] = damp[i] > -25 ? damp[i] - 100 * sp() : -25;
  for (int i = 0; i < 4; ++i)
    xs(out[i], loc1[i] + (std::cos(damp[i] / 10) + 0.8) * 1.6 * (1 - ((88 - (damp[i] + 13)) * 0.01)));
}

// 06/12 user (native: "no nav displays", both SD-67 blank): the SD-67 sets are X-Plane nav receivers 5 / 6 (own
// frequency). MSFS has only NAV 1 / 2, so nav_has_dme / nav_dme_distance_nm [4], [5] stayed 0 -> display blank. They are
// worked out here from the nav database: nearest DME on the set frequency, slant range, within radio line of sight.
void dme_emulate(int n) {
  static double last[6] = {-9, -9, -9, -9, -9, -9};
  const double t = sim("sim/time/total_running_time_sec");
  if (std::fabs(t - last[n]) < 0.5) return;
  last[n] = t;
  const int f = (int)std::lround(sim(NAV_MHZ, n) * 100 + sim(NAV_KHZ, n) / 10);
  double lat = sim("sim/flightmodel/position/latitude"), lon = sim("sim/flightmodel/position/longitude");
  const double alt_m = sim("sim/flightmodel/position/elevation");
  bool ok = false; double slant = 0;
  const int ref = avx::navdb::find(nullptr, nullptr, &lat, &lon, &f, avx::navdb::T_DME);
  const avx::navdb::Rec *rc = ref >= 0 ? avx::navdb::rec(ref) : nullptr;
  if (rc && rc->freq == f && (rc->type & avx::navdb::T_DME)) {
    const double R = 3440.065, d2r = M_PI / 180;
    const double dla = (rc->lat - lat) * d2r, dlo = (rc->lon - lon) * d2r;
    const double a = std::sin(dla / 2) * std::sin(dla / 2) + std::cos(lat * d2r) * std::cos(rc->lat * d2r) * std::sin(dlo / 2) * std::sin(dlo / 2);
    const double g = 2 * R * std::asin(std::sqrt(std::fmin(1.0, a)));
    const double dz = (alt_m - rc->elev_m) / 1852;
    slant = std::sqrt(g * g + dz * dz);
    const double los = 1.23 * (std::sqrt(std::fmax(0.0, alt_m / 0.3048)) + std::sqrt(std::fmax(0.0, rc->elev_m / 0.3048)));
    ok = slant <= std::fmin(199.0, std::fmax(30.0, los));
  }
  sim_set(NAV_HAS_DME, ok ? 1 : 0, n);
  sim_set(NAV_DIST, ok ? slant : 0, n);
}

void sd67() {
  dme_emulate(4);
  dme_emulate(5);
  for (int n = 4; n <= 5; ++n) sim_set(NAV_KHZ, std::floor(sim(NAV_KHZ, n) / 5 + 0.5) * 5, n);
  for (int n = 4; n <= 5; ++n) {
    if (sim(NAV_MHZ, n) < 108) sim_set(NAV_MHZ, 117, n);
    if (sim(NAV_MHZ, n) > 117) sim_set(NAV_MHZ, 108, n);
  }
  if (mhz1 - sim(NAV_MHZ, 4) != 0 && khz1 - sim(NAV_KHZ, 4) == 0) {
    mhz1 = sim(NAV_MHZ, 4); xs(d_nav1_rotary, xg(d_nav1_rotary) + 300);
  }
  if (mhz2 - sim(NAV_MHZ, 5) != 0 && khz2 - sim(NAV_KHZ, 5) == 0) {
    mhz2 = sim(NAV_MHZ, 5); xs(d_nav1_rotary, xg(d_nav1_rotary) + 300);
  }
  if (khz1 - sim(NAV_KHZ, 4) != 0) {
    sim_set(NAV_MHZ, mhz1, 4); khz1 = sim(NAV_KHZ, 4); xs(d_nav1_rotary, xg(d_nav1_rotary) + 300);
  }
  if (khz2 - sim(NAV_KHZ, 5) != 0) {
    sim_set(NAV_MHZ, mhz2, 5); khz2 = sim(NAV_KHZ, 5); xs(d_nav1_rotary, xg(d_nav1_rotary) + 300);
  }
  sd_run(sd1_run, d_sd75_1, d_36vl);
  sd_run(sd2_run, d_sd75_2, d_36vr);
  sd_dist(4, sd1_run, d_sd1_reserv, d_sd1_test, d_sd1_blank, d_sd1_km);
  sd_dist(5, sd2_run, d_sd2_reserv, d_sd2_test, d_sd2_blank, d_sd2_km);
  // simDR_nav_dme_mhz / _khz = array wrapper: no-op in XTLua
  digits(xg(d_sd1_km), dig1_loc);
  digits(xg(d_sd2_km), dig2_loc);
  drums(dig1_loc, dig1_loc1, damp1, d_dig1);
  drums(dig2_loc, dig2_loc1, damp2, d_dig2);
}

void kmp_flip(const char *crs) {
  const double c = sim(crs);
  sim_set(crs, c > 179 ? c - 180 : c + 180);
}
void kursmp() {
  if (xg(d_kmp1_dir) > 0 && kmp1_dir_loc < 1) { kmp_flip(KMP1_CRS); kmp1_dir_loc = 1; }
  if (xg(d_kmp1_dir) < 1 && kmp1_dir_loc > 0) { kmp_flip(KMP1_CRS); kmp1_dir_loc = 0; }
  if (xg(d_kmp2_dir) > 0 && kmp2_dir_loc < 1) { kmp_flip(KMP2_CRS); kmp2_dir_loc = 1; }
  if (xg(d_kmp2_dir) < 1 && kmp2_dir_loc > 0) { kmp_flip(KMP2_CRS); kmp2_dir_loc = 0; }
}

void stp_test() {
  for (int i = 0; i < 3; ++i)
    if (xg(d_rt12_cap[i]) < 1) xs(d_rt12_dis[i], 0);
  if (xg(d_gear_fan) > 0 && xg(d_rt12_cap[1]) > 0.6) xs(d_rt12_cap[1], 0.6);
  // bus27 < 5 branch only resets Lua locals / stray globals
}

void chunk() {
  char b[96];
  d_auasp = xd("tu154b2/custom/gauges/misc/aoa_ind");
  d_auasp_ctr = xd("tu154b2/custom/switchers/ovhd/auasp_contr");
  d_sc_ismaster = xd("tu154b2/crew/ismaster");
  d_sc_nose_defl = xd("tu154b2/custom/sc/gear_defl_eff_0");
  d_auasp_new = xd("sim/custom/gauges/misc/aoa_ind_new");
  d_elev1_pk = xd("sim/custom/b2/elev_trimm_1_pk");
  d_elev2_pk = xd("sim/custom/b2/elev_trimm_2_pk");
  d_elev1_pk_cap = xd("sim/custom/b2/elev_trimm_1_pk_cap");
  d_elev2_pk_cap = xd("sim/custom/b2/elev_trimm_2_pk_cap");
  for (int i = 0; i < 3; ++i) {
    std::snprintf(b, sizeof b, "sim/custom/elec/gen_%d_bus_auto", i + 1); d_gen_auto[i] = xd(b);
    std::snprintf(b, sizeof b, "sim/custom/elec/gen_%d_bus_auto_cap", i + 1); d_gen_auto_cap[i] = xd(b);
    std::snprintf(b, sizeof b, "sim/custom/b2/rt12_%d_dis", i + 1); d_rt12_dis[i] = xd(b);
    std::snprintf(b, sizeof b, "sim/custom/b2/rt12_%d_dis_cap", i + 1); d_rt12_cap[i] = xd(b);
    std::snprintf(b, sizeof b, "sim/custom/gauges/eng/eng%d_temp_ctrl", i + 1); d_eng_temp_ctrl[i] = xd(b);
    std::snprintf(b, sizeof b, "sim/custom/gauges/eng/vibro_pwr%d", i + 1); d_vibro_pwr[i] = xd(b);
  }
  for (int i = 0; i < 4; ++i) {
    std::snprintf(b, sizeof b, "tu154b2/custom/elec/bat_amp_tot_%d", i + 1); d_bat_amp[i] = xd(b);
    std::snprintf(b, sizeof b, "sim/custom/b2/sd67_1_dig%d", i + 1); d_dig1[i] = xd(b);
    std::snprintf(b, sizeof b, "sim/custom/b2/sd67_2_dig%d", i + 1); d_dig2[i] = xd(b);
  }
  d_front_lamp_test = xd("tu154b2/custom/buttons/lamp_test_front");
  d_nav1_to = xd("tu154b2/custom/lights/small/nav_1_to");
  d_nav2_to = xd("tu154b2/custom/lights/small/nav_2_to");
  d_nav1_from = xd("tu154b2/custom/lights/small/nav_1_from");
  d_nav2_from = xd("tu154b2/custom/lights/small/nav_2_from");
  d_rv5_1_lit = xd("tu154b2/custom/lights/small/rv5_left_dh");
  d_rv5_2_lit = xd("tu154b2/custom/lights/small/rv5_right_dh");
  d_rv5_1_lim = xd("sim/custom/b2/rv5_1_lit_lim");
  d_rv5_2_lim = xd("sim/custom/b2/rv5_2_lit_lim");
  d_srd_buzzer = xd("tu154b2/custom/switchers/eng/srd_buzzer");
  d_srd_buzzer_cap = xd("tu154b2/custom/switchers/eng/srd_buzzer_cap");
  d_groza_ext = xd("sim/custom/b2/groza_ext");
  d_groza_rot = xd("sim/custom/b2/groza_rot");
  d_bus27_volt = xd("tu154b2/custom/elec/bus27_volt_right");
  d_ard_lit_set = xd("sim/custom/lights/ard_panel_flood_set");
  d_fire_ng = xd("tu154b2/custom/buttons/eng/neutral_gas");
  d_fire_ng_cap = xd("tu154b2/custom/switchers/airbleed/heat_close_cap");
  d_airflow_eject_cap = xd("sim/custom/b2/airflow_eject_cap");
  d_airflow_eject = xd("sim/custom/b2/airflow_eject");
  d_fp_reverse_1 = xd("tu154b2/custom/lights/fp_reverse_1");
  d_fp_reverse_3 = xd("tu154b2/custom/lights/fp_reverse_3");
  d_front_opora = xd("sim/custom/gauges/eng/front_opora_push_vibro");
  d_back_opora = xd("sim/custom/gauges/eng/back_opora_push_vibro");
  d_opora_sel = xd("sim/custom/gauges/eng/opora_sel_vibro");
  d_apu_crane = xd("sim/custom/b2/apu_fire_crane");
  d_apu_crane_cap = xd("sim/custom/b2/apu_fire_crane_cap");
  d_apu_p_fuel = xd("tu154b2/custom/eng/apu_fuel_p");
  d_apu_rap_sel = xd("sim/custom/gauges/elec/apu_rap_sel");
  d_apu_rap_sel_move = xd("sim/custom/gauges/elec/apu_rap_sel_move");
  d_sel_27_amp = xd("tu154b2/custom/switchers/eng/bus27_amp2_sel");
  d_vu1_amp = xd("tu154b2/custom/elec/vu1_amp");
  d_vu2_amp = xd("tu154b2/custom/elec/vu2_amp");
  d_vu_res_amp = xd("tu154b2/custom/elec/vu_res_amp");
  d_needle_27_volt = xd("sim/custom/gauges/elec/bus27_volt_needle");
  d_needle_27_amp = xd("sim/custom/gauges/elec/bus27_amp_needle");
  d_needle_vu1 = xd("sim/custom/gauges/elec/vu1_amp_needle");
  d_needle_vu2 = xd("sim/custom/gauges/elec/vu2_amp_needle");
  d_needle_vu_res = xd("sim/custom/gauges/elec/vu_res_amp_needle");
  d_nav1_rotary = xd("tu154b2/custom/rotary/ovhd/nav_1_right");
  d_sd75_1 = xd("tu154b2/custom/switchers/ovhd/sd75_1_on");
  d_sd75_2 = xd("tu154b2/custom/switchers/ovhd/sd75_2_on");
  d_36vl = xd("tu154b2/custom/elec/bus36_volt_left");
  d_36vr = xd("tu154b2/custom/elec/bus36_volt_right");
  d_temp_cockpit = xd("tu154b2/custom/gauges/airbleed/cockpit_temp");
  d_sd_mode = xd("sim/custom/t154cfg/hide_autoladder");
  d_sd1_test = xd("sim/custom/b2/sd67_1_test");
  d_sd2_test = xd("sim/custom/b2/sd67_2_test");
  d_sd1_blank = xd("sim/custom/b2/sd67_1_blank");
  d_sd2_blank = xd("sim/custom/b2/sd67_2_blank");
  d_sd1_reserv = xd("sim/custom/b2/sd67_1_dme_reserv");
  d_sd2_reserv = xd("sim/custom/b2/sd67_2_dme_reserv");
  d_sd1_km = xd("sim/custom/b2/sd67_1_dist_km");
  d_sd2_km = xd("sim/custom/b2/sd67_2_dist_km");
  d_kmp1_dir = xd("sim/custom/b2/kurs_mp_1_dir");
  d_kmp2_dir = xd("sim/custom/b2/kurs_mp_2_dir");
  d_vvr1 = xd("sim/custom/b2/vvr_1");
  d_vvr2 = xd("sim/custom/b2/vvr_2");
  d_art = xd("sim/custom/b2/art");
  d_gear_fan = xd("tu154b2/custom/switchers/eng/gear_fan");
  d_azs_fireext1 = xd("sim/custom/b2/azs_fireext1");
  d_azs_fireext2 = xd("sim/custom/b2/azs_fireext2");
  d_flaps_power = xd("sim/custom/b2/flaps_power");

  xs(d_azs_fireext1, 1); xs(d_azs_fireext2, 1); xs(d_flaps_power, 1);
  xs(d_ard_lit_set, 0.6); xs(d_rv5_1_lim, 1); xs(d_rv5_2_lim, 1);
  nav1_to_loc = nav2_to_loc = nav1_from_loc = nav2_from_loc = 0;
  auasp_loc = auasp_delta = 0;
  revers1_on = revers1_set = revers3_on = revers3_set = opora_sel_loc = 0;
  aircraft_loaded = sel_27_amp_loc = needle_27_volt_loc = apu_rap_sel_move_loc = 0;
  kmp1_dir_loc = kmp2_dir_loc = 0;
  mhz1 = sim(NAV_MHZ, 4); mhz2 = sim(NAV_MHZ, 5);
  khz1 = sim(NAV_KHZ, 4); khz2 = sim(NAV_KHZ, 5);
  sd1_run = sd2_run = 0;
  for (int i = 0; i < 4; ++i) {
    dig1_loc[i] = dig2_loc[i] = dig1_loc1[i] = dig2_loc1[i] = 0;
    damp1[i] = damp2[i] = -25;
  }
}

void aircraft_load() { aircraft_loaded = 1; }

void after_physics() {
  auasp();
  misc();
  data();
  eng();
  apu();
  bleed();
  fire_system();
  sd67();
  elec();
  kursmp();
  stp_test();
}

}  // namespace
T154_XT_SCRIPT(btwo, "T154.btwo", P_BTWO, chunk, aircraft_load, nullptr, after_physics)
}  // namespace xt
}  // namespace t154
