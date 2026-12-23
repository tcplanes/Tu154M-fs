#include <cmath>
#include "../../core/t154.h"
#include "../anim/env_util.h"
#include "../../core/core_int.h"

namespace t154 { namespace antiice_logic {
using namespace env;

static const Pt wing_heat_tbl[] = {{-100, 0}, {0, 0}, {55, 150}, {85, 300}, {10000000, 300}};

static const char *const LE_TEMP = "sim/weather/aircraft/temperature_leadingedge_deg_c";
static const char *const FAIL_PITOT1 = "sim/operation/failures/rel_ice_pitot_heat1";
static const char *const FAIL_PITOT2 = "sim/operation/failures/rel_ice_pitot_heat2";
static const char *const FAIL_PITOT3 = "sim/operation/failures/rel_ice_pitot_heat_stby";
static const char *const INLET = "sim/cockpit2/ice/ice_inlet_heat_on_per_engine";

static const double so_threshold = 0.05;
static const double d = 20.0 / 1000, L_win = 0.63, A = 0.3, window_amps = 6, temp_thres = 25, c_heat = 740,
                    c_cond_air = 0.026, c_trans_air = 10, Pr = 0.718, rho = 2500;
static const double m = A * d * rho;

static Rng rng;
static double ice_work_timer, ice_test_timer, so_ht, vna1, vna2, vna3, pos_stab, tme, start_timer;
static bool notLoaded;
static Rng warm_rng;
static double soi_heat, soi_warm, soi_off;
static double draw_warm() { return 30 + 30 * (1 - std::sqrt(warm_rng.rnd(0, 1000) / 1000.0)); }
static double Q1, Q2, Q3, Q4, temp1, temp2, temp3, temp4, power1, power2, power3, ppd_temp_1, ppd_temp_2, ppd_temp_3;

static void init() {
  rng.seed("antiice_logic");
  warm_rng.seed("soi21_warmup");
  soi_heat = soi_off = 0; soi_warm = draw_warm();
  ice_work_timer = ice_test_timer = so_ht = vna1 = vna2 = vna3 = pos_stab = tme = start_timer = 0;
  notLoaded = true;
  const double le = sim(LE_TEMP);
  Q1 = Q2 = Q3 = Q4 = m * c_heat * (le + 273);
  temp1 = temp2 = temp3 = temp4 = le;
  power1 = power2 = power3 = 0;
  ppd_temp_1 = temp1; ppd_temp_2 = temp2; ppd_temp_3 = temp3;
}

static double vna_step(double v, double sw, double passed) {
  if (sw > 0 && v < 1) { v = v + passed * 2; if (v > 1) v = 1; }
  else if (sw == 0 && v > 0) { v = v - passed * 2; if (v < 0) v = 0; }
  return v;
}

static double win_power(double sw, bool p27, bool p115, bool grnd, double fail) {
  if (sw == 1 && p27 && p115) return window_amps * (200 - 80 * bool2int(grnd)) * (1 - fail);
  if (sw == -1 && p27 && p115) return window_amps * 120 * (1 - fail);
  return 0;
}

static double mx3(double a, double b, double c) { double r = a; if (b > r) r = b; if (c > r) r = c; return r; }

static void update() {
  if (get(D_tu154b2_crew_ismaster) == 1) return;
  const double passed = get(D_time_frame_time);
  const bool power27_L = get(D_elec_bus27_volt_left) > 13;
  const bool power27_R = get(D_elec_bus27_volt_right) > 13;
  const bool power115_1 = get(D_elec_bus115_1_volt) > 100;
  const bool power115_3 = get(D_elec_bus115_3_volt) > 100;
  const double out_term = sim(LE_TEMP);
  const bool grnd = sim("sim/flightmodel2/gear/tire_vertical_deflection_mtr", 1) < 0.1;

  if (get(D_buttons_eng_soi21_test) == 1) ice_test_timer = 80 + rng.rnd(-2, 2);
  const double so_ice = sim("sim/flightmodel/failures/aoa_ice3");
  so_ht = 0;
  if (power27_L && power27_R && get(D_switchers_eng_soi21_on) == 1) {
    soi_off = 0;
    if (soi_heat < soi_warm) soi_heat += passed;
    if (ice_test_timer > 0) {
      put(D_antiice_ice_detect_ok, bool2int(ice_test_timer < 50 && get(D_failures_rio_fail) != 1));
      put(D_antiice_ice_detected, ice_test_timer > 72 ? 1 : 0);
      ice_test_timer = ice_test_timer - passed;
      if (ice_test_timer <= rng.rnd(10)) ice_test_timer = 0;
    } else {
      so_ht = bool2int(so_ice > so_threshold || ice_work_timer > 100);
      sim_puti("sim/cockpit2/ice/ice_AOA_heat_on_stby", so_ht);
      if (so_ice > so_threshold && get(D_failures_rio_fail) != 1) ice_work_timer = 140;
      else if (ice_work_timer > 0) ice_work_timer = ice_work_timer - passed;
      put(D_antiice_ice_detected, bool2int(ice_work_timer > 0));
      put(D_antiice_ice_detect_ok, bool2int(soi_heat >= soi_warm && get(D_failures_rio_fail) != 1));
    }
  } else {
    ice_work_timer = 0;
    ice_test_timer = 0;
    if (soi_heat > 0 && (soi_off += passed) > 3) { soi_heat = soi_off = 0; soi_warm = draw_warm(); }
    sim_puti("sim/cockpit2/ice/ice_AOA_heat_on_stby", 0);
    put(D_antiice_ice_detect_ok, 0);
    put(D_antiice_ice_detected, 0);
  }
  so_ht = so_ht * 10 + get(D_switchers_eng_soi21_on);

  const double p_elec_1 = win_power(get(D_switchers_ovhd_window_heat_1), power27_L, power115_1, grnd,
                                    get(D_failures_window_heat_fail_1));
  const double p_elec_2 = win_power(get(D_switchers_ovhd_window_heat_2), power27_R, power115_3, grnd,
                                    get(D_failures_window_heat_fail_2));
  const double p_elec_3 = win_power(get(D_switchers_ovhd_window_heat_3), power27_R, power115_3, grnd,
                                    get(D_failures_window_heat_fail_3));
  if (temp1 < temp_thres - 3) power1 = 1; else if (temp1 > temp_thres) power1 = 0;
  if (temp2 < temp_thres - 3.2) power2 = 1; else if (temp2 > temp_thres) power2 = 0;
  if (temp3 < temp_thres - 4) power3 = 1; else if (temp3 > temp_thres) power3 = 0;

  const double temp_cab = get(D_bleed_cockpit_temp);
  const double v = std::fabs(sim("sim/flightmodel2/position/true_airspeed"));
  const double Re_out = 1.225 * v * L_win / 1.85508e-5;
  const double Nu_out = 0.037 * std::pow(Re_out, 0.8) * Pr /
                        (1 + 2.443 * std::pow(Re_out, -0.1) * (std::pow(Pr, (2.0 / 3)) - 1));
  double h_out = Nu_out / L_win * c_cond_air;
  h_out = 10 > h_out ? 10 : (h_out == h_out ? h_out : 10);
  Q1 = Q1 + (-h_out * A * (temp1 - out_term) + p_elec_1 * power1 - c_trans_air * A * (temp1 - temp_cab)) * passed;
  Q2 = Q2 + (-h_out * A * (temp2 - out_term) + p_elec_2 * power2 - c_trans_air * A * (temp2 - temp_cab)) * passed;
  Q3 = Q3 + (-h_out * A * (temp3 - out_term) + p_elec_3 * power3 - c_trans_air * A * (temp3 - temp_cab)) * passed;
  Q4 = Q4 + (-h_out * A * (temp4 - out_term) - c_trans_air * A * (temp4 - temp_cab)) * passed;
  temp1 = Q1 / m / c_heat - 273;
  temp2 = Q2 / m / c_heat - 273;
  temp3 = Q3 / m / c_heat - 273;
  temp4 = Q4 / m / c_heat - 273;
  const double window_left_on = bool2int(temp1 > 0), window_right_on = bool2int(temp2 > 0),
               window_ctr_on = bool2int(temp3 > 0), window_rest_on = bool2int(temp4 > 0);
  const double rate_left = 1690 / ((temp1 > 0.1 ? temp1 : 0.1) + 0.06897);
  const double rate_right = 1690 / ((temp2 > 0.1 ? temp2 : 0.1) + 0.06897);
  const double rate_ctr = 1690 / ((temp3 > 0.1 ? temp3 : 0.1) + 0.06897);
  const double rate_rest = 1690 / ((temp4 > 0.1 ? temp4 : 0.1) + 0.06897);

  static double prev_fail[3] = {0, 0, 0};
  const double fails[3] = {sim(FAIL_PITOT1), sim(FAIL_PITOT2), sim(FAIL_PITOT3)};
  double *const probe_t[3] = {&ppd_temp_1, &ppd_temp_2, &ppd_temp_3};
  for (int i = 0; i < 3; i++) {
    if (prev_fail[i] == 6 && fails[i] != 6) *probe_t[i] = out_term;
    prev_fail[i] = fails[i];
  }
  const double pitot_sw_1 = bool2int(get(D_switchers_ovhd_pitot_heat_1) > 0 && sim(FAIL_PITOT1) != 6 && power27_L);
  const double pitot_sw_2 = bool2int(get(D_switchers_ovhd_pitot_heat_2) > 0 && sim(FAIL_PITOT2) != 6 && power27_R);
  const double pitot_sw_3 = bool2int(get(D_switchers_ovhd_pitot_heat_3) > 0 && sim(FAIL_PITOT3) != 6 && power27_L);
  const double icing = sim("sim/flightmodel/failures/ice_delta");
  const double c_ice = 1 + 1 * (icing > 0 ? icing : 0) / 0.0007;
  const double kv = (0.1 + 0.01 * std::pow(v * 3.6, 0.5));
  ppd_temp_1 = ppd_temp_1 - ((ppd_temp_1 - out_term) * kv * c_ice - pitot_sw_1 * 13) * passed * 0.008;
  ppd_temp_2 = ppd_temp_2 - ((ppd_temp_2 - out_term) * kv * c_ice - pitot_sw_2 * 13) * passed * 0.008;
  ppd_temp_3 = ppd_temp_3 - ((ppd_temp_3 - out_term) * kv * c_ice - pitot_sw_3 * 13) * passed * 0.008;
  if (power27_L) {
    sim_puti("sim/cockpit2/ice/ice_AOA_heat_on", pitot_sw_1);
    sim_puti("sim/cockpit2/ice/ice_TAT_heat_on", 1);
    put(D_antiice_ai_27_L_cc, 5.5 * pitot_sw_1 + so_ht + 6 * pitot_sw_3);
  } else {
    sim_puti("sim/cockpit2/ice/ice_AOA_heat_on", 0);
    put(D_antiice_ai_27_L_cc, 0);
  }
  if (power27_R) {
    sim_puti("sim/cockpit2/ice/ice_AOA_heat_on_copilot", pitot_sw_2);
    put(D_antiice_ai_27_R_cc, 5.6 * pitot_sw_2);
  } else {
    sim_puti("sim/cockpit2/ice/ice_AOA_heat_on_copilot", 0);
    put(D_antiice_ai_27_R_cc, 0);
  }
  sim_puti("sim/cockpit2/ice/ice_pitot_heat_on_pilot", bool2int(ppd_temp_1 > 1));
  sim_puti("sim/cockpit2/ice/ice_pitot_heat_on_standby", bool2int(ppd_temp_2 > 1));
  sim_puti("sim/cockpit2/ice/ice_pitot_heat_on_copilot", bool2int(ppd_temp_3 > 1));
#ifdef _MSFS_WASM
  static double pitot_sync_t = 0;
  pitot_sync_t += passed;
  if (pitot_sync_t >= 1) {
    pitot_sync_t = 0;
    const bool want = ppd_temp_1 > 1 || ppd_temp_2 > 1 || ppd_temp_3 > 1;
    if ((plat::calc_num("(A:PITOT HEAT, bool)") > 0.5) != want) plat::calc(want ? "1 (>K:PITOT_HEAT_SET)" : "0 (>K:PITOT_HEAT_SET)");
  }
#endif
  if (ppd_temp_1 > 97) sim_puti(FAIL_PITOT1, 6);
  if (ppd_temp_2 > 98) sim_puti(FAIL_PITOT2, 6);
  if (ppd_temp_3 > 95) sim_puti(FAIL_PITOT3, 6);

  if (start_timer > 5) {
    put(D_antiice_left_window_heat, window_left_on);
    put(D_antiice_ctr_window_heat, window_right_on);
    put(D_antiice_right_window_heat, window_ctr_on);
    put(D_antiice_cockpit_windows_heat, window_rest_on);
    put(D_antiice_left_window_rate, rate_left);
    put(D_antiice_ctr_window_rate, rate_right);
    put(D_antiice_right_window_rate, rate_ctr);
    put(D_antiice_cockpit_windows_rate, rate_rest);
    put(D_antiice_side_windows_rate, rate_rest / 4);
    put(D_antiice_ai_115_1_cc, power1 * window_amps * bool2int(p_elec_1 > 0));
    put(D_antiice_ai_115_3_cc,
        power2 * window_amps * 2 / 3 * bool2int(p_elec_2 > 0) + power3 * window_amps * bool2int(p_elec_3 > 0));
  } else if (start_timer > 1) {
    const double init_rate = 4;
    double init_rate2 = 0.25 * sim("sim/weather/aircraft/snow_on_aircraft_ratio") + 0.05;
    if (out_term > 0) init_rate2 = 0;
    else if (out_term > -20) init_rate2 = (0.05 * out_term + 1) * init_rate2 + 0.1;
    else init_rate2 = 0.1;
    sim_set("sim/flightmodel/failures/window_ice_added_delta", init_rate2);
    put(D_antiice_cockpit_windows_heat, 1);
    put(D_antiice_cockpit_windows_rate, init_rate);
    put(D_antiice_side_windows_rate, init_rate / 4);
  }

  vna1 = vna_step(vna1, get(D_switchers_eng_antiice_eng_1), passed);
  vna2 = vna_step(vna2, get(D_switchers_eng_antiice_eng_2), passed);
  vna3 = vna_step(vna3, get(D_switchers_eng_antiice_eng_3), passed);
  pos_stab = vna_step(pos_stab, get(D_switchers_eng_antiice_wing), passed);

  const double rpm_h1 = get(D_gauges_engine_rpm_high_1), rpm_h2 = get(D_gauges_engine_rpm_high_2),
               rpm_h3 = get(D_gauges_engine_rpm_high_3);
  const double f_in1 = sim("sim/operation/failures/rel_ice_inlet_heat");
  const double f_in2 = sim("sim/operation/failures/rel_ice_inlet_heat2");
  const double f_in3 = sim("sim/operation/failures/rel_ice_inlet_heat3");
  const bool rpm_1 = rpm_h1 > 50 && vna1 == 1;
  sim_puti(INLET, bool2int(f_in1 != 6 && rpm_1 && power27_L) * vna1, 0);
  put(D_antiice_eng_heat_open_1, bool2int(f_in1 != 6 && power27_L) * vna1);
  const bool rpm_2 = rpm_h2 > 50 && vna2 == 1;
  sim_puti(INLET, bool2int(rpm_2 && power27_R) * vna2 * bool2int(f_in2 != 6), 1);
  put(D_antiice_eng_heat_open_2, bool2int(f_in2 != 6 && power27_R) * vna2);
  const bool rpm_3 = rpm_h3 > 50 && vna3 == 1;
  sim_puti(INLET, bool2int(rpm_3 && power27_R) * vna3 * bool2int(f_in3 != 6), 2);
  put(D_antiice_eng_heat_open_3, bool2int(f_in3 != 6 && power27_R) * vna3);
  put(D_antiice_stab_heat_open, bool2int(power27_L || power27_R) * pos_stab);
  const double wing_heat =
      bool2int((power27_L || power27_R) && sim("sim/operation/failures/rel_ice_surf_heat") < 6) * pos_stab;
  const double slat_heat = bool2int(get(D_elec_bus115_2_volt) > 110 && (power27_L || power27_R) &&
                                    sim("sim/operation/failures/rel_ice_surf_heat2") < 6 && grnd &&
                                    get(D_elec_pos_block) == 0) *
                           get(D_switchers_eng_antiice_slats);
  double slat_lamp = 0;
  if (slat_heat > 0 && tme < 154) tme = tme + passed;
  else tme = 0;
  double slat_amp = 15;
  if (tme < 38.5) { slat_amp = slat_amp + 43 * 2; slat_lamp = slat_heat; }
  else if (tme < 38.5 * 2) slat_amp = slat_amp + 41 * 2;
  else if (tme < 38.5 * 3) slat_amp = slat_amp + 34 * 2;
  else if (tme < 38.5 * 4) slat_amp = slat_amp + 36 * 2;

  const double ias = sim("sim/flightmodel/position/indicated_airspeed");
  const double wing_t_1 = interpolate(wing_heat_tbl, rpm_h1) * bool2int(rpm_1);
  const double wing_t_2 = interpolate(wing_heat_tbl, rpm_h2) * bool2int(rpm_2);
  const double wing_t_3 = interpolate(wing_heat_tbl, rpm_h3) * bool2int(rpm_3);
  const double wt = mx3(wing_t_1, wing_t_2, wing_t_3);
  double wing_tube = get(D_antiice_wing_heat_t);
  wing_tube = wing_tube + (out_term - wing_tube) * passed * 0.1 * (1 + ias / 200);
  wing_tube = wing_tube + (wing_heat * wt - wing_tube) * passed * 0.1;
  double stab_tube = get(D_antiice_stab_heat_t);
  stab_tube = stab_tube + (out_term - stab_tube) * passed * 0.1 * (1 + ias / 300);
  stab_tube = stab_tube + (wing_heat * wt - stab_tube) * passed * 0.1;
  const double stab_ht = bool2int(stab_tube > 60);

  if (notLoaded && start_timer > 5) {
    const double le = sim(LE_TEMP);
    if (sim("sim/flightmodel/engine/ENGN_N2_", 0) < 20) {
      Q1 = Q2 = Q3 = Q4 = m * c_heat * (le + 273);
      temp1 = temp2 = temp3 = temp4 = le;
      ppd_temp_1 = ppd_temp_2 = ppd_temp_3 = le;
    } else {
      Q1 = Q2 = Q3 = Q4 = m * c_heat * (20 + 273);
      temp1 = le;
      temp2 = temp3 = temp4 = 20;
      ppd_temp_1 = ppd_temp_2 = ppd_temp_3 = 20;
    }
    notLoaded = false;
    sim_set("sim/flightmodel/failures/window_ice_added_delta", 0);
  }
  start_timer = start_timer + passed;

  const double fus_snow = get(D_simc_t154gnd_snow_fuse);
  if (fus_snow > 0.01) {
    sim_set("sim/flightmodel/failures/frm_ice", fus_snow / 5);
    sim_set("sim/flightmodel/failures/frm_ice2", fus_snow / 5);
    sim_set("sim/flightmodel/failures/tail_ice", fus_snow / 5);
    sim_set("sim/flightmodel/failures/tail_ice2", fus_snow / 5);
  }
  sim_puti("sim/cockpit2/ice/ice_surfce_heat_on", slat_heat);
  put(D_antiice_wing_heating, wing_heat);
  put(D_antiice_slat_heating, slat_lamp);
  put(D_antiice_ai_115_2_cc, slat_heat * slat_amp);
  put(D_antiice_wing_heat_t, wing_tube);
  put(D_antiice_stab_heat_t, stab_tube);
  sim_puti("sim/cockpit2/ice/ice_tail_heat_on", stab_ht);
}

}}

T154_SYSTEM(antiice_logic, 222, ::t154::antiice_logic::init, ::t154::antiice_logic::update)
