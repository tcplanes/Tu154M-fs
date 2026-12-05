// Tu-154M native, stream ENV: port of xp154 Custom Module/kskv/kskv_panel.lua (component 1 of kskv).
// What is left after the CLICKS stream (startup reset, cap guards, air_valve_both gang) and the sound port: the
// system temperature selector (needle jitter restart), the panel lamps (overheat, bleed fail / closed, cabin pressure
// alarms blinking 0.3 s) and the gauges (air flow, cockpit / cabin / system temperature needles with jitter).
// xp154 quirk kept: tme_cab1 = tme_cp + passed * tme_lk_cab.
#include <cmath>
#include "../../core/t154.h"
#include "../anim/env_util.h"

namespace t154 { namespace kskv_panel {
using namespace env;

static const Pt air_gau_tbl[] = {{-100000, -160}, {0, -160}, {300, -145}, {400, -136}, {600, -107}, {700, -90},
                                 {900, -45},      {1200, 48}, {1300, 86},  {1500, 160}, {1600, 190}, {10000000, 190}};
static const Pt air_temp_tbl[] = {{-100000, -105}, {-65, -105}, {-60, -100}, {-30, -48}, {0, 0},
                                  {30, 48},        {60, 82},    {70, 92},    {100, 100}, {10000000, 100}};

static double passed, tme, tme_cp, tme_cab1, tme_lk, tme_lk_cp, tme_lk_cab, tme_dir, power27_L_prev, system_t_prev;
static double cab_P_counter, cab_P_lit, cab_high_counter, cab_high_lit, sys_temp_select_last;
static double flow_angle_L_act, flow_angle_R_act, cocpit_t_ang_act, cabin_t_ang_act, sys_t_act, sim_start_timer;

static void init() {
  tme = tme_cp = tme_cab1 = tme_lk = tme_lk_cp = tme_lk_cab = tme_dir = power27_L_prev = system_t_prev = 0;
  cab_P_counter = cab_P_lit = cab_high_counter = cab_high_lit = 0;
  sys_temp_select_last = get(D_switchers_airbleed_sys_temp_select);
  flow_angle_L_act = flow_angle_R_act = -160;
  cocpit_t_ang_act = cabin_t_ang_act = -105;
  sys_t_act = -70;
  sim_start_timer = 0;
}

static double lmax(double a, double b) { return b > a ? b : a; }
static double lmin(double a, double b) { return b < a ? b : a; }

static void rotary_sw() {
  const double sel = get(D_switchers_airbleed_sys_temp_select);
  if (sel != sys_temp_select_last && get(D_elec_bus27_volt_left) > 12) { tme = 0; tme_lk = 0; }
  sys_temp_select_last = sel;
}

static void blink(bool on, double &counter, double &lit) {
  if (on) counter = counter + passed;
  else { counter = 0; lit = 0; }
  if (on && counter > 0.3) { lit = std::fabs(1 - lit); counter = 0; }
}

static void lamps() {
  const double day_night = 1 - get(D_lights_day_night_set) * 0.25;
  const double power27_L = get(D_elec_bus27_volt_left), power27_R = get(D_elec_bus27_volt_right);
  const double test_btn = get(D_buttons_lamp_test_srd) * lmax((power27_R - 10) / 18.5, 0);
  const double test_btn_frnt = get(D_buttons_lamp_test_front);
  const double lamps_brt = lmax((lmax(power27_L, power27_R) - 10) / 18.5, 0);
  const bool overheat = get(D_bleed_cold_tube1_t) > 55 || get(D_bleed_cold_tube2_t) > 55 ||
                        get(D_bleed_cabin1_tube_t) > 55 || get(D_bleed_cabin2_tube_t) > 55 ||
                        get(D_bleed_cockpit_tube_t) > 55;
  put(D_lights_small_skv_overheat, lmax(bool2int(overheat) * lamps_brt, test_btn));
  put(D_lights_small_skv_overpress_left, lmax(0, test_btn));
  put(D_lights_small_skv_overpress_right, lmax(0, test_btn));
  put(D_lights_small_skv_tail_temp, lmax(0, test_btn));
  put(D_lights_small_skv_bleed_fail_1,
      lmax(bool2int(get(D_switchers_airbleed_eng_valve_1) == 1 && get(D_failures_airbleed_1) == 1 && power27_L > 10) *
               lamps_brt, test_btn));
  put(D_lights_small_skv_bleed_fail_2,
      lmax(bool2int(get(D_switchers_airbleed_eng_valve_2) == 1 && get(D_failures_airbleed_2) == 1 && power27_R > 10) *
               lamps_brt, test_btn));
  put(D_lights_small_skv_bleed_fail_3,
      lmax(bool2int(get(D_switchers_airbleed_eng_valve_3) == 1 && get(D_failures_airbleed_3) == 1 && power27_R > 10) *
               lamps_brt, test_btn));
  put(D_lights_small_skv_bleed_closed_1,
      lmax(bool2int(get(D_bleed_eng_airvalve_1) < 0.5 && power27_L > 10) * lamps_brt, test_btn));
  put(D_lights_small_skv_bleed_closed_2,
      lmax(bool2int(get(D_bleed_eng_airvalve_2) < 0.5 && power27_R > 10) * lamps_brt, test_btn));
  put(D_lights_small_skv_bleed_closed_3,
      lmax(bool2int(get(D_bleed_eng_airvalve_3) < 0.5 && power27_R > 10) * lamps_brt, test_btn));

  const double buzz_test = get(D_buttons_eng_srd_buzzer_test);
  const bool low_cab_P = get(D_gauges_airbleed_cabin_alt_new) * 1000 > 3300 || buzz_test == 1;
  blink(low_cab_P, cab_P_counter, cab_P_lit);
  const bool high_cab_P = get(D_gauges_airbleed_cabin_diff_new) > 0.72 || buzz_test == 1;
  blink(high_cab_P, cab_high_counter, cab_high_lit);
  put(D_alarm_main_pressure, bool2int(low_cab_P || high_cab_P));
  put(D_lights_small_srd_low_press, lmax(cab_P_lit * lamps_brt, 0));
  put(D_lights_small_srd_overpress, lmax(cab_high_lit * lamps_brt, 0));
  put(D_lights_cockpit_p_low, lmax(cab_P_lit * lamps_brt * day_night, test_btn_frnt));
}

static double needle(double act, double tgt) {   // flow needle: faster down than up
  const double d = tgt - act;
  if (d < 0) return act + sign(d) * lmin(std::fabs(d), 20) * passed * 4;
  return act + sign(d) * lmin(std::fabs(d), 10) * passed * 2;
}

static void gauges() {
  if (get(D_elec_bus27_volt_left) - power27_L_prev > 12) {   // power on: needles jitter again
    tme = tme_cp = tme_cab1 = tme_lk = tme_lk_cp = tme_lk_cab = 0;
  }
  power27_L_prev = get(D_elec_bus27_volt_left);
  flow_angle_L_act = needle(flow_angle_L_act, interpolate(air_gau_tbl, get(D_bleed_air_usage_L)));
  flow_angle_R_act = needle(flow_angle_R_act, interpolate(air_gau_tbl, get(D_bleed_air_usage_R)));
  put(D_gauges_airbleed_air_flow_1, flow_angle_L_act);
  put(D_gauges_airbleed_air_flow_2, flow_angle_R_act);

  double cockpit_t_ang = -105, cabin_t_ang = -105;
  if (get(D_elec_bus27_volt_right) > 13) {
    cockpit_t_ang = interpolate(air_temp_tbl, get(D_bleed_cockpit_temp));
    cabin_t_ang = interpolate(air_temp_tbl, get(D_switchers_airbleed_cabin_sel) == 1 ? get(D_bleed_cabin_1_temp)
                                                                                   : get(D_bleed_cabin_2_temp));
  }
  if (tme_cp < 4) tme_cp = tme_cp + passed * tme_lk_cp;
  if (tme_cab1 < 4) tme_cab1 = tme_cp + passed * tme_lk_cab;
  if (std::fabs(cockpit_t_ang - cocpit_t_ang_act) < 5) tme_lk_cp = 1;
  if (std::fabs(cabin_t_ang - cabin_t_ang_act) < 5) tme_lk_cab = 1;
  const double needle_jit_cp = std::cos(10 * tme_cp) * std::exp(-5 * tme_cp);
  const double needle_jit_cab1 = std::cos(11 * tme_cab1) * std::exp(-5 * tme_cab1);
  cockpit_t_ang = cockpit_t_ang + 10 * needle_jit_cp;
  cabin_t_ang = cabin_t_ang + 10 * needle_jit_cab1;
  cocpit_t_ang_act = cocpit_t_ang_act + (cockpit_t_ang - cocpit_t_ang_act) * passed * 10;
  cabin_t_ang_act = cabin_t_ang_act + (cabin_t_ang - cabin_t_ang_act) * passed * 10;
  put(D_gauges_airbleed_cockpit_temp, cocpit_t_ang_act);
  put(D_gauges_airbleed_cabin_temp, cabin_t_ang_act);

  double system_t = -75;
  const double sel = get(D_switchers_airbleed_sys_temp_select);
  if (get(D_elec_bus27_volt_right) > 13) {
    if (sel == 0) system_t = get(D_bleed_door_heat_tube_t);
    else if (sel == 1) system_t = get(D_bleed_cockpit_tube_t);
    else if (sel == 2) system_t = get(D_bleed_cabin1_tube_t);
    else if (sel == 3) system_t = get(D_bleed_cabin2_tube_t);
    else if (sel == 4) system_t = get(D_bleed_cold_tube1_t);
    else system_t = get(D_bleed_cold_tube2_t);
  }
  if (system_t < -75) system_t = -75;
  else if (system_t > 155) system_t = 155;
  if (system_t < system_t_prev - 5) tme_dir = -1;
  else if (system_t > system_t_prev + 5) tme_dir = 1;
  system_t_prev = system_t;
  if (tme < 4) tme = tme + passed * tme_lk;
  if (std::fabs(system_t - sys_t_act) < 25) tme_lk = 1;
  const double needle_jit = std::cos(15 * tme) * std::exp(-5 * tme);
  system_t = system_t + 20 * needle_jit * tme_dir;
  sys_t_act = sys_t_act + (system_t - sys_t_act) * passed * 15;
  put(D_gauges_airbleed_system_temp, sys_t_act);
}

static void update() {
  passed = get(D_time_frame_time);
  sim_start_timer = sim_start_timer + passed;
  if (sim_start_timer > 0.3) {
    rotary_sw();
    lamps();
  }
  gauges();
}

}}  // namespace t154::kskv_panel

T154_SYSTEM(kskv_panel, 181, ::t154::kskv_panel::init, ::t154::kskv_panel::update)
