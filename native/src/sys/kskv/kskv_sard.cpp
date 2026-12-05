// Tu-154M native, stream ENV: port of xp154 Custom Module/kskv/kskv_sard.lua (component 4 of kskv).
// SARD cabin pressurization: cabin air mass from the bleed flow in / out, 2077AT pressure regulators (main / back-up),
// four 4870T outflow valves, ejector on the ground, emergency decompression, ditching (valves closed), open doors and
// windows; drives X-Plane's pressurization (override_pressurization = 1, cabin altitude / vvi / outflow valve) and the
// cabin altitude / vvi / differential gauges.
// xp154's onModuleDone() (override back to 0 when the module unloads) has no native equivalent: the aircraft never
// unloads its systems while flying.
#include <cmath>
#include "../../core/t154.h"
#include "../anim/env_util.h"

namespace t154 { namespace kskv_sard {
using namespace env;

static const Pt var_tbl[] = {{-100000, -21}, {-30, -21}, {-20, -17.5}, {-10, -10}, {10, 10}, {20, 17.5}, {30, 21},
                             {100000, 21}};
static const Pt window_tbl[] = {{-1, 0}, {0, 0}, {0.25, 3}, {1, 300}, {100, 300}};
static const double c_vlv = 5, c_win = 0.0004, A_max = 2.5, MF = 330.0 / 3600, V_cab = 320, R = 287, c_vlv_vac = 0.03,
                    P_eject = 0.01, T_vs = 3, T_amb = 5;
static const char *const AMBIENT_P = "sim/weather/aircraft/barometer_current_pas";

static double ejct, regulator_switched, start_timer, p_ambient_prev, p_cab_prev, T_cab, rho_cab, M_cab, A_vlv_1, A_vlv_2,
    A_vlv_3, A_vlv_4, A_vlv_ejct, A_tot, flow_out, d_p, alt_cab_prev, vs_cab_lp_prev, p_set_prev_1, p_set_prev_2, vs_cab,
    dmp, p_set_1, p_set_2, p_set_3, p_set_4;

static void init() {
  ejct = regulator_switched = start_timer = 0;
  p_ambient_prev = sim(AMBIENT_P);
  p_cab_prev = sim(AMBIENT_P);
  T_cab = (get(D_bleed_cabin_1_temp) + 273 + get(D_bleed_cabin_2_temp) + 273) / 2;
  rho_cab = p_cab_prev / R / T_cab;
  M_cab = V_cab * rho_cab;
  A_vlv_1 = A_vlv_2 = A_vlv_3 = A_vlv_4 = A_vlv_ejct = 0;
  A_tot = 0.005;
  flow_out = d_p = alt_cab_prev = vs_cab_lp_prev = 0;
  p_set_prev_1 = p_set_prev_2 = p_cab_prev;
  vs_cab = dmp = 0;
  p_set_1 = p_set_2 = p_set_3 = p_set_4 = p_ambient_prev;
}

static double lmin(double a, double b) { return b < a ? b : a; }
static double lmax(double a, double b) { return b > a ? b : a; }

// 2077AT cabin pressure regulator: commanded cabin pressure
static double reg_2077AT(double p_set_prev, double p_cab, double p_amb, double tgt_press, double max_diff,
                         double max_rate, double dt, double fail) {
  double p_set = p_set_prev;
  if ((p_set - p_amb) / 101300 < max_diff) p_set = lmax(tgt_press * 133.33, p_amb);
  else p_set = 101325 * max_diff + p_amb;
  if (fail == 1) p_set = p_amb;
  if ((p_set - p_set_prev) > max_rate * 133 * dt) p_set = p_set_prev + max_rate * 133 * dt;
  else if ((p_set - p_set_prev) < -max_rate * 133 * dt) p_set = p_set_prev - max_rate * 133 * dt;
  if (p_set - p_cab > 2000 * max_rate / 0.18) p_set = p_set - (p_set - p_cab) / 40;
  else if (p_set - p_cab < -2000 * max_rate / 0.18) p_set = p_set - (p_set - p_cab) / 40;
  return p_set;
}

// 4870T outflow valve: opening area A_vlv (returned) and its filtered pressure command (p_set_out)
static double valve_4870T(double p_am, double A_vlv, double p_set, double p_set_prev, double p_cab, double dt,
                          double A_max_, double A_ejct, double ejct_, double P_eject_, double dmp_, double fail,
                          double cls, double &p_set_out) {
  const double c_contrl = 20, spr_pre_load = 0.2, spd_vlv_cl = 0.04, spd_vlv_op = 99, c_vlv_spr = 0.018, T = 10,
               p_vlv = 1e-05;
  p_set = p_set * (1 - A_ejct / P_eject_ * ejct_) + p_am * (1 - P_eject_) * A_ejct / P_eject_ * ejct_;
  if ((p_set - p_am) / 101300 > 0.7) p_set = 101325 * 0.7 + p_am;
  else if (p_set / 133 < 500) p_set = 133 * 500;
  if (dmp_ == 1) p_set = p_am;
  else if (fail == 1 || cls == 1) p_set = p_cab;
  p_set = dt / (T + dt) * (p_set) + p_set_prev * T / (T + dt);
  double vlv_spd = (-p_vlv * (p_set - p_cab) - (A_vlv + spr_pre_load) * c_vlv_spr) * c_contrl;
  if (vlv_spd < -spd_vlv_cl) vlv_spd = -spd_vlv_cl;
  else if (vlv_spd > spd_vlv_op) vlv_spd = spd_vlv_op;
  A_vlv = A_vlv + vlv_spd * dt;
  if (A_vlv > A_max_) A_vlv = A_max_;
  else if (A_vlv < 0) A_vlv = 0;
  p_set_out = p_set;
  return A_vlv;
}

static void update() {
  sim_puti("sim/operation/override/override_pressurization", 1);
  const double win1 = interpolate(window_tbl, get(D_anim_cockpit_window_left));
  const double win2 = interpolate(window_tbl, get(D_anim_cockpit_window_right));
  double doors = win1 + win2 + get(D_anim_pax_door_1) * 1000 + get(D_anim_pax_door_2) * 1000 +
                 get(D_anim_pax_door_3) * 1000 + get(D_anim_cargo_1) * 800 + get(D_anim_cargo_2) * 800;
  doors = lmin(doors, 2000);
  const double passed = lmin(1.0 / 20, get(D_time_frame_time));
  if (passed != 0) {
    double p_ambient = sim(AMBIENT_P);
    p_ambient = passed / (T_amb + passed) * (p_ambient) + p_ambient_prev * T_amb / (T_amb + passed);
    if (start_timer < 21) {
      start_timer = start_timer + passed;
      p_ambient = sim(AMBIENT_P);
    }
    const bool power_L = get(D_elec_bus27_volt_left) > 13;
    const double tgt_press_1 = get(D_switchers_sard_sard_cabin_press_set_osn);
    const double max_diff_1 = get(D_switchers_sard_sard_diff_set_osn);
    const double max_rate_1 = (0.5 - 0.18) * get(D_switchers_sard_sard_spd_set_osn) + 0.18;
    const double tgt_press_2 = get(D_switchers_sard_sard_cabin_press_set_dbl);
    const double max_diff_2 = get(D_switchers_sard_sard_diff_set_dbl);
    const double max_rate_2 = (0.5 - 0.18) * get(D_switchers_sard_sard_spd_set_dbl) + 0.18;
    const double flow_in = (get(D_bleed_air_usage_L) + get(D_bleed_air_usage_R)) / 100;
    if (flow_out != flow_out) flow_out = flow_in;
    const double flow_tot = flow_in - flow_out;
    M_cab = M_cab + flow_tot * MF * passed;
    rho_cab = M_cab / V_cab;
    T_cab = (get(D_bleed_cabin_1_temp) + get(D_bleed_cabin_2_temp)) / 2;
    double p_cab = rho_cab * (273 + T_cab) * R;
    const bool eng_running = get(D_gauges_engine_rpm_high_1) > 10;
    if (start_timer < 20) {   // situation start: pressurised with the engines running, else ambient
      if (eng_running) {
        p_cab = p_ambient + 2026;
        T_cab = (25 + 273 + 25 + 273) / 2.0;
        rho_cab = p_cab / R / T_cab;
        M_cab = V_cab * rho_cab;
        A_vlv_ejct = P_eject;
        put(D_simc_b2_airflow_eject_cap, 1);
        put(D_simc_b2_airflow_eject, 1);
      } else {
        p_cab = p_ambient;
        T_cab = sim("sim/weather/temperature_ambient_c") + 273;
        rho_cab = p_cab / R / T_cab;
        M_cab = V_cab * rho_cab;
      }
    }
    d_p = (p_cab_prev - p_ambient) / 101300;
    if (doors > 0) {
      if (p_cab_prev - p_ambient > 0)
        flow_out = std::sqrt(p_cab_prev - p_ambient) / c_vlv * A_tot + ((p_cab_prev - p_ambient)) * c_win * doors;
      else
        flow_out = -std::sqrt(-(p_cab_prev - p_ambient)) / c_vlv * A_tot + ((p_cab_prev - p_ambient)) * c_win * doors;
    } else if (d_p >= 0) {
      flow_out = std::sqrt(p_cab_prev - p_ambient) / c_vlv * A_tot;
    } else if (d_p < -0.015) {
      flow_out = -(std::sqrt(p_ambient - p_cab_prev)) * c_vlv_vac;
    } else if (d_p < 0 && A_tot > 0) {
      flow_out = -(std::sqrt(p_ambient - p_cab_prev)) / c_vlv * A_tot;
    } else {
      flow_out = flow_in;
    }
    const double alt_cab = 145366.45 * (1 - std::pow(p_cab * 0.01 / 1013.25, 0.190284)) * 0.3048;
    const double vs_cab_lp = passed / (T_vs + passed) * (vs_cab) + vs_cab_lp_prev * T_vs / (T_vs + passed);
    vs_cab = (alt_cab - alt_cab_prev) / passed;
    // ejector (ground), emergency decompression, ditching
    if (sim("sim/flightmodel2/gear/tire_vertical_deflection_mtr", 1) > 0.1 && get(D_simc_b2_airflow_eject) > 0 &&
        power_L && get(D_kskv_bleed_avail) > 0) {
      ejct = ejct + passed / 2;
      if (ejct > 1) ejct = 1;
    } else if (ejct > 0) {
      ejct = ejct - passed / 2;
      if (ejct < 0) ejct = 0;
    }
    A_vlv_ejct = A_vlv_ejct + 0.04 * (P_eject * ejct - A_vlv_ejct) * passed;
    const double decomp = get(D_switchers_airbleed_emerg_decompress);
    if (decomp > 0 && power_L) dmp = 1;
    else if (decomp == 0 && power_L) dmp = 0;
    const double cls = get(D_switchers_eng_sard_disable) > 0 && power_L ? 1 : 0;
    const double p_set_main = reg_2077AT(p_set_prev_1, p_cab, p_ambient, tgt_press_1, max_diff_1, max_rate_1, passed,
                                         get(D_failures_srd_regulator_1));
    const double p_set_back = reg_2077AT(p_set_prev_2, p_cab, p_ambient, tgt_press_2, max_diff_2, max_rate_2, passed,
                                         get(D_failures_srd_regulator_2));
    const double dubl = get(D_switchers_airbleed_dubler_on);
    if (dubl == 0 && power_L) regulator_switched = 0;
    else if (dubl == 1 && power_L) regulator_switched = 1;
    double p_cmd = p_set_main;
    if (start_timer < 20) { p_cmd = p_cab; p_set_prev_1 = p_cab; p_set_prev_2 = p_cab; }
    if (regulator_switched == 1) p_cmd = p_set_back;
    const double ej = ejct - regulator_switched;
    A_vlv_1 = valve_4870T(p_ambient, A_vlv_1, p_cmd, p_set_1, p_cab, passed, A_max, A_vlv_ejct, ej, P_eject, dmp,
                          get(D_failures_valve_1), cls, p_set_1);
    A_vlv_2 = valve_4870T(p_ambient, A_vlv_2, p_cmd, p_set_2, p_cab, passed, A_max, A_vlv_ejct, ej, P_eject, dmp,
                          get(D_failures_valve_2), cls, p_set_2);
    A_vlv_3 = valve_4870T(p_ambient, A_vlv_3, p_cmd, p_set_3, p_cab, passed, A_max, A_vlv_ejct, ej, P_eject, dmp,
                          get(D_failures_valve_3), cls, p_set_3);
    A_vlv_4 = valve_4870T(p_ambient, A_vlv_4, p_cmd, p_set_4, p_cab, passed, A_max, A_vlv_ejct, ej, P_eject, dmp,
                          get(D_failures_valve_4), cls, p_set_4);
    if (start_timer < 20) A_vlv_1 = A_vlv_2 = A_vlv_3 = A_vlv_4 = eng_running ? 1.4 : 0;
    A_tot = (A_vlv_1 + A_vlv_2 + A_vlv_3 + A_vlv_4) / 4 + 0.01;
    p_cab_prev = p_cab;
    vs_cab_lp_prev = vs_cab_lp;
    alt_cab_prev = alt_cab;
    p_set_prev_1 = p_set_main;
    p_set_prev_2 = p_set_back;
    p_ambient_prev = p_ambient;
    if (get(D_tu154b2_crew_ismaster) != 1) {
      put(D_gauges_airbleed_cabin_vvi_new, interpolate(var_tbl, vs_cab_lp) * 34 / 4);
      put(D_gauges_airbleed_cabin_alt_new, lmax(lmin(5000, alt_cab), -300) / 1000);
      put(D_gauges_airbleed_cabin_diff_new, d_p);
      sim_set("sim/cockpit/pressure/cabin_vvi_actual_fpm", vs_cab_lp * 196.85);
      sim_set("sim/cockpit/pressure/cabin_altitude_actual_ft", alt_cab * 3.28084);
      sim_set("sim/cockpit/pressure/outflow_valve", A_tot / A_max);
    }
  }
  put(D_lights_sard_panel_lit, get(D_elec_bus115_1_volt) / 115);
}

}}  // namespace t154::kskv_sard

T154_SYSTEM(kskv_sard, 184, ::t154::kskv_sard::init, ::t154::kskv_sard::update)
