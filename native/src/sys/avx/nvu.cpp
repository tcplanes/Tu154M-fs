// Tu-154M native, AVX: port of xp154 Custom Module/main_panel/nvu/ (component `nvu` of main_panel).
// nvu.lua has no update(): children in order nvu_panel, nvu_logic, moving_map (PA-3). The flight plan editor window
// (fpln_editor.lua + editor/*) is UI: its model operations are nvu_plan_*() below, the window is GFX/EFB.
// PA-3 map rendering (drawMap / tiles / custom scroll PNGs) is GFX; the layout numbers it needs (marks, map_end) are
// computed here exactly as moving_map.lua's updateMarks / drawMap / drawMapEnding do.
#include "avx.h"
#include "avx_screens.h"
#include "avx_sound.h"
#include "nvu.h"
#include "navdb.h"
#include <cstdio>
#include <cstring>

namespace t154 {
namespace avx {

static NvuScreen gNvu;
const NvuScreen &nvu_screen() { return gNvu; }

namespace nvu {
static bool navplan_changed = true;   // nvu.lua defineProperty("nvu_navplan_changed", 1)
static void invalidate_map();

// ======================================== nvu_panel.lua ========================================
namespace panel {
static const double panel_x = 0.1375566, panel_z = -22.65726, dist_gain = 5;
static bool notLoaded;
static double start_timer, Z1_act, S1_act, Z2_act, S2_act, switchers_summ, but_summ, rot_summ;
static const SimRef s_n1[3] = {{"sim/flightmodel/engine/ENGN_N1_", 0}, {"sim/flightmodel/engine/ENGN_N1_", 1}, {"sim/flightmodel/engine/ENGN_N1_", 2}};

// digit_counter_09
static void dc(double value, double &x1, double &x10, double &x100, double &x1000) {
  x1 = lua_mod(value, 10);
  x10 = std::floor(lua_mod(value, 100) * 0.1) + std::fmax(x1 - 9, 0);
  x100 = std::floor(lua_mod(value, 1000) * 0.01) + std::fmax(x10 - 9, 0);
  x1000 = std::floor(lua_mod(value, 10000) * 0.001) + std::fmax(x100 - 9, 0);
}
struct Out { D p1, p10, p100, p1000, m1, m10, m100, m1000, minus_cap, plus_cap; bool floor_m1; };
static const Out O_cZ1{D_nvu_current_Z1_1, D_nvu_current_Z1_10, D_nvu_current_Z1_100, D_nvu_current_Z1_1000, D_nvu_current_Z1_min_1,
                       D_nvu_current_Z1_min_10, D_nvu_current_Z1_min_100, D_nvu_current_Z1_min_1000, D_nvu_z1_minus_cap, D_nvu_z1_plus_cap, false};
static const Out O_cS1{D_nvu_current_S1_1, D_nvu_current_S1_10, D_nvu_current_S1_100, D_nvu_current_S1_1000, D_nvu_current_S1_min_1,
                       D_nvu_current_S1_min_10, D_nvu_current_S1_min_100, D_nvu_current_S1_min_1000, D_nvu_s1_minus_cap, D_nvu_s1_plus_cap, true};
static const Out O_cZ2{D_nvu_current_Z2_1, D_nvu_current_Z2_10, D_nvu_current_Z2_100, D_nvu_current_Z2_1000, D_nvu_current_Z2_min_1,
                       D_nvu_current_Z2_min_10, D_nvu_current_Z2_min_100, D_nvu_current_Z2_min_1000, D_nvu_z2_minus_cap, D_nvu_z2_plus_cap, true};
static const Out O_cS2{D_nvu_current_S2_1, D_nvu_current_S2_10, D_nvu_current_S2_100, D_nvu_current_S2_1000, D_nvu_current_S2_min_1,
                       D_nvu_current_S2_min_10, D_nvu_current_S2_min_100, D_nvu_current_S2_min_1000, D_nvu_s2_minus_cap, D_nvu_s2_plus_cap, true};
static const Out O_nZ1{D_nvu_next_Z1_1, D_nvu_next_Z1_10, D_nvu_next_Z1_100, D_nvu_next_Z1_1000, D_nvu_next_Z1_min_1,
                       D_nvu_next_Z1_min_10, D_nvu_next_Z1_min_100, D_nvu_next_Z1_min_1000, D_nvu_z1_next_minus_cap, D_nvu_z1_next_plus_cap, true};
static const Out O_nS1{D_nvu_next_S1_1, D_nvu_next_S1_10, D_nvu_next_S1_100, D_nvu_next_S1_1000, D_nvu_next_S1_min_1,
                       D_nvu_next_S1_min_10, D_nvu_next_S1_min_100, D_nvu_next_S1_min_1000, D_nvu_s1_next_minus_cap, D_nvu_s1_next_plus_cap, true};
static const Out O_nZ2{D_nvu_next_Z2_1, D_nvu_next_Z2_10, D_nvu_next_Z2_100, D_nvu_next_Z2_1000, D_nvu_next_Z2_min_1,
                       D_nvu_next_Z2_min_10, D_nvu_next_Z2_min_100, D_nvu_next_Z2_min_1000, D_nvu_z2_next_minus_cap, D_nvu_z2_next_plus_cap, true};
static const Out O_nS2{D_nvu_next_S2_1, D_nvu_next_S2_10, D_nvu_next_S2_100, D_nvu_next_S2_1000, D_nvu_next_S2_min_1,
                       D_nvu_next_S2_min_10, D_nvu_next_S2_min_100, D_nvu_next_S2_min_1000, D_nvu_s2_next_minus_cap, D_nvu_s2_next_plus_cap, true};
static void put(const Out &o, double v) {
  double a, b, c, d;
  dc(v, a, b, c, d);
  set(o.p1, std::floor(a * 10) / 10); set(o.p10, b); set(o.p100, c); set(o.p1000, d);
  dc(-v, a, b, c, d);
  set(o.m1, o.floor_m1 ? std::floor(a * 10) / 10 : a); set(o.m10, b); set(o.m100, c); set(o.m1000, d);
  set(o.minus_cap, std::fmin(1, 1 + std::fmax(-1, -v)));
  set(o.plus_cap, std::fmin(1, 1 + std::fmax(-1, v)));
}
static void follow(double &act, double cur, double passed) {
  double d = cur - act;
  if (d > 1) act += passed * 20; else if (d < -1) act -= passed * 20; else act += d * passed * 20;
}
static void init() {
  notLoaded = true; start_timer = 0; Z1_act = S1_act = Z2_act = S2_act = 0; switchers_summ = but_summ = rot_summ = 0;
  snd_register(SND_NVU_ROT_L, "Custom Sounds/plastic_switch_L.wav"); snd_register(SND_NVU_ROT_R, "Custom Sounds/plastic_switch_R.wav");
  snd_register(SND_NVU_SW_L, "Custom Sounds/metal_switch_L.wav"); snd_register(SND_NVU_SW_R, "Custom Sounds/metal_switch_R.wav");
  snd_register(SND_NVU_BTN_L, "Custom Sounds/plastic_btn_L.wav"); snd_register(SND_NVU_BTN_R, "Custom Sounds/plastic_btn_R.wav");
}
static void update(double passed) {
  // counters()
  follow(Z1_act, get(D_nvu_current_Z1), passed); put(O_cZ1, Z1_act);
  follow(S1_act, get(D_nvu_current_S1), passed); put(O_cS1, S1_act);
  follow(Z2_act, get(D_nvu_current_Z2), passed); put(O_cZ2, Z2_act);
  follow(S2_act, get(D_nvu_current_S2), passed); put(O_cS2, S2_act);
  put(O_nZ1, get(D_nvu_next_Z1)); put(O_nS1, get(D_nvu_next_S1));
  put(O_nZ2, get(D_nvu_next_Z2)); put(O_nS2, get(D_nvu_next_S2));
  {
    double a, b, c, d;
    dc(get(D_nvu_zpu1) * 10, a, b, c, d);
    set(D_nvu_zpu1_01, a); set(D_nvu_zpu1_1, b); set(D_nvu_zpu1_10, c); set(D_nvu_zpu1_100, d);
    dc(get(D_nvu_zpu2) * 10, a, b, c, d);
    set(D_nvu_zpu2_01, a); set(D_nvu_zpu2_1, b); set(D_nvu_zpu2_10, c); set(D_nvu_zpu2_100, d);
  }
  // switchers(), buttons(), rotary()
  double summ = get(D_switchers_console_nvu_power_on) + get(D_switchers_console_nvu_calc_on) + get(D_switchers_console_nvu_corr_on);
  if (summ != switchers_summ) snd_panned_click(SND_NVU_SW_L, SND_NVU_SW_R, panel_x, panel_z, dist_gain);
  switchers_summ = summ;
  summ = get(D_buttons_nvu_nvu_left_btn) + get(D_buttons_nvu_nvu_ctr_btn) + get(D_buttons_nvu_nvu_right_btn) + get(D_buttons_nvu_zpu_1_left_btn) +
         get(D_buttons_nvu_zpu_1_ctr_btn) + get(D_buttons_nvu_zpu_1_right_btn);
  summ = summ + get(D_buttons_nvu_zpu_2_left_btn) + get(D_buttons_nvu_zpu_2_ctr_btn) + get(D_buttons_nvu_zpu_2_right_btn);
  if (summ != but_summ) snd_panned_click(SND_NVU_BTN_L, SND_NVU_BTN_R, panel_x, panel_z, dist_gain);
  but_summ = summ;
  summ = get(D_switchers_console_nvu_param_sel) + get(D_switchers_console_nvu_turn_sel);
  if (summ != rot_summ) snd_panned_click(SND_NVU_ROT_L, SND_NVU_ROT_R, panel_x, panel_z, dist_gain);
  rot_summ = summ;
  // lamps()
  double test_btn = get(D_buttons_lamp_test_front) * std::fmax((get(D_elec_bus27_volt_right) - 10) / 18.5, 0);
  double day_night = 1 - get(D_lights_day_night_set) * 0.25;
  double v27 = std::fmax(get(D_elec_bus27_volt_left), get(D_elec_bus27_volt_right));
  double lamps_brt = std::fmax((v27 - 10) / 18.5, 0) * day_night;
  double small = std::fmax((v27 - 10) / 18.5, 0);
  double mode = get(D_nvu_nvu_mode), active = get(D_nvu_nvu_active), fail = get(D_nvu_nvu_fail);
  set(D_lights_small_nvu_on, b2i(mode > 0 && fail == 0) * small);
  set(D_lights_small_nvu_corr, b2i(mode == 3) * small);
  set(D_lights_nvu_1_active, b2i(active == 1 && mode > 0) * small);
  set(D_lights_nvu_2_active, b2i(active == 2 && mode > 0) * small);
  set(D_lights_nvu_fail, std::fmax(b2i(fail == 1) * lamps_brt, test_btn));
  set(D_lights_nvu_vor_automat, std::fmax(get(D_failures_nvu_vor_avtomat_fail) * lamps_brt, test_btn));
  set(D_lights_correct_on, std::fmax(b2i(mode == 3 && get(D_rsbn_distance) != 0) * lamps_brt, test_btn));
  set(D_lights_change_ch_o, std::fmax(b2i(get(D_nvu_nvu_changing_ort) == 1) * lamps_brt, test_btn));
  // BDK corrector
  double knob = get(D_gauges_misc_compas_knob);
  set(D_gauges_misc_compas_small_needle, knob);
  set(D_gauges_misc_compas_big_needle, knob * 36);
  double ma = get(D_gauges_console_map_angle);
  while (ma > 360) ma -= 360;
  while (ma < 0) ma += 360;
  set(D_gauges_console_map_angle, ma);
  start_timer += passed;
  if (notLoaded && start_timer > 0.3) {
    if (s_n1[0].get() < 5 && s_n1[1].get() < 5 && s_n1[2].get() < 5) set(D_switchers_console_nvu_power_on, 0);
    notLoaded = false;
  }
}
}  // namespace panel

// ======================================== nvu_logic.lua ========================================
namespace logic {
static bool nvu_switched;
static double change_cho_timer, change_timer, groundspeed, diss_wind_speed, diss_wind_dir;
static void init() {
  nvu_switched = false; change_cho_timer = 10; change_timer = 0; groundspeed = 0;
  diss_wind_speed = get(D_nvu_diss_wind_spd) / 3.6;
  diss_wind_dir = get(D_nvu_diss_wind_course) - get(D_tks_course_gpk);
}
static void lim(double &v) { if (v > 9999) v = 9999; else if (v < -9999) v = -9999; }
static void update(double passed) {
  bool MASTER = get(D_tu154b2_crew_ismaster) != 1;
  bool power = get(D_switchers_console_nvu_power_on) == 1 && get(D_elec_bus27_volt_left) > 13 && get(D_elec_bus36_volt_left) > 30 &&
               get(D_elec_bus115_1_volt) > 100;
  bool fail = get(D_failures_nvu_fail) == 1;
  set(D_nvu_nvu_cc, b2i(power));
  bool calc_on = get(D_switchers_console_nvu_calc_on) == 1, corr_on = get(D_switchers_console_nvu_corr_on) == 1;
  double dist = get(D_rsbn_distance);
  int mode = 0;
  if (power) {
    mode = 1;
    if (calc_on && !fail) mode = 2;
    if (corr_on && dist > 0.1 && !fail && get(D_failures_rsbn_rec) > 0) mode = 3;
  }
  double cZ1 = get(D_nvu_current_Z1), cS1 = get(D_nvu_current_S1), nZ1 = get(D_nvu_next_Z1), nS1 = get(D_nvu_next_S1);
  double cZ2 = get(D_nvu_current_Z2), cS2 = get(D_nvu_current_S2), nZ2 = get(D_nvu_next_Z2), nS2 = get(D_nvu_next_S2);
  double active = get(D_nvu_nvu_active);
  change_timer += passed;
  if (power) {
    double selector = get(D_switchers_console_nvu_turn_sel);
    double dist_sel = std::fmax(selector, 0) * 5;
    if (active == 1 && (change_timer > 5 || selector == -1)) {
      if (cS1 >= -dist_sel && dist_sel > 0) active = 2;
      else if (cS1 >= -dist_sel - 2 && dist_sel > 0) change_cho_timer = 0;
      else if (!nvu_switched && selector == -1) { nvu_switched = true; active = 2; change_cho_timer = 0; }
      change_timer = 0;
    } else if (active == 2 && (change_timer > 5 || selector == -1)) {
      if (cS2 >= -dist_sel && dist_sel > 0) active = 1;
      else if (cS2 >= -dist_sel - 2 && dist_sel > 0) change_cho_timer = 0;
      else if (!nvu_switched && selector == -1) { nvu_switched = true; active = 1; change_cho_timer = 0; }
      change_timer = 0;
    }
    if (selector >= 0) nvu_switched = false;
  }
  change_cho_timer += passed;
  if (MASTER) set(D_nvu_nvu_changing_ort, change_cho_timer < 10 ? 1 : 0);
  double zpu_1 = get(D_nvu_zpu1), zpu_2 = get(D_nvu_zpu2);
  if (power) {
    zpu_1 += (get(D_buttons_nvu_zpu_1_right_btn) - get(D_buttons_nvu_zpu_1_left_btn)) * (0.5 + 30 * get(D_buttons_nvu_zpu_1_ctr_btn)) * passed;
    zpu_2 += (get(D_buttons_nvu_zpu_2_right_btn) - get(D_buttons_nvu_zpu_2_left_btn)) * (0.5 + 30 * get(D_buttons_nvu_zpu_2_ctr_btn)) * passed;
  }
  if (zpu_1 > 360) zpu_1 -= 360; else if (zpu_1 < 0) zpu_1 += 360;
  if (zpu_2 > 360) zpu_2 -= 360; else if (zpu_2 < 0) zpu_2 += 360;
  if (MASTER) { set(D_nvu_zpu1, zpu_1); set(D_nvu_zpu2, zpu_2); }
  double step = (get(D_buttons_nvu_nvu_right_btn) - get(D_buttons_nvu_nvu_left_btn)) * (1 + 19 * get(D_buttons_nvu_nvu_ctr_btn)) * passed;
  double ps = get(D_switchers_console_nvu_param_sel);
  if (active == 1 && power) {
    if (ps == -4 || ps == 4) cZ1 += step;
    else if (ps == -3 || ps == 3) cS1 += step;
    else if (ps == -2) nZ1 += step;
    else if (ps == -1) nS1 += step;
    else if (ps == 1) nS2 += step;
    else if (ps == 2) nZ2 += step;
  } else if (active == 2 && power) {
    if (ps == -4 || ps == 4) cZ2 += step;
    else if (ps == -3 || ps == 3) cS2 += step;
    else if (ps == -2) nZ2 += step;
    else if (ps == -1) nS2 += step;
    else if (ps == 1) nS1 += step;
    else if (ps == 2) nZ1 += step;
  }
  double gpk = get(D_tks_course_gpk), corr = get(D_gauges_misc_compas_knob), slip = get(D_nvu_diss_slip_angle);
  double TAS = get(D_svs_true_airspeed);
  const double R = M_PI / 180;
  if (power) {
    if (get(D_switchers_ovhd_nvu_calc_set) != 1) {
      diss_wind_dir += (get(D_button_console_wind_course_right) - get(D_button_console_wind_course_left)) *
                       (1 + 9 * get(D_button_console_wind_course_ctr)) * passed * 3;
      diss_wind_speed += (get(D_button_console_wind_spd_right) - get(D_button_console_wind_spd_left)) *
                         (1 + 9 * get(D_button_console_wind_spd_ctr)) * passed * 0.7;
      if (diss_wind_speed > 300) diss_wind_speed = 300; else if (diss_wind_speed < 0) diss_wind_speed = 0;
      double a = diss_wind_speed * std::sin(diss_wind_dir * R), b = TAS / 3.6 + diss_wind_speed * std::cos(diss_wind_dir * R);
      groundspeed = std::sqrt(a * a + b * b) * 3.6 / 3600;
      // (xp154: wind_dir_act / wind_spd_act smoothing computed but never written: no effect)
      set(D_nvu_diss_wind_course, diss_wind_dir + gpk);
      slip = std::atan2(diss_wind_speed * std::sin(diss_wind_dir * R), diss_wind_speed * std::cos(diss_wind_dir * R) + TAS) / R;
      set(D_nvu_diss_wind_spd, diss_wind_speed * 3.6);
    } else {
      groundspeed = get(D_nvu_diss_groundspeed) / 3600;
      slip = get(D_nvu_diss_slip_angle);
      double gs = groundspeed * 3600;
      double a = gs * std::sin(slip * R), b = gs * std::cos(slip * R) - TAS;
      diss_wind_speed = std::sqrt(a * a + b * b) / 3.6;
      diss_wind_dir = std::atan2(a, b) / R;
      set(D_nvu_diss_wind_spd, diss_wind_speed * 3.6);
      set(D_nvu_diss_wind_course, diss_wind_dir + gpk);
    }
  }
  if (mode == 2) {
    if (active == 1) {
      double dcr = (gpk + corr + slip - zpu_1) * R;
      cS1 += groundspeed * std::cos(dcr) * passed;
      cZ1 += groundspeed * std::sin(dcr) * passed;
      double dz = (zpu_1 - zpu_2) * R;
      cS2 = nS2 + cS1 * std::cos(dz) - cZ1 * std::sin(dz);
      cZ2 = nZ2 + cS1 * std::sin(dz) + cZ1 * std::cos(dz);
    } else if (active == 2) {
      double dcr = (gpk + corr + slip - zpu_2) * R;
      cS2 += groundspeed * std::cos(dcr) * passed;
      cZ2 += groundspeed * std::sin(dcr) * passed;
      double dz = (zpu_2 - zpu_1) * R;
      cS1 = nS1 + cS2 * std::cos(dz) - cZ2 * std::sin(dz);
      cZ1 = nZ1 + cS2 * std::sin(dz) + cZ2 * std::cos(dz);
    }
  } else if (mode == 3) {
    double alpha = (get(D_rsbn_azimuth) - get(D_gauges_console_map_angle)) * R;
    double Sr = dist * std::cos(alpha), Zr = dist * std::sin(alpha);
    auto pull = [&](double cur, double tgt) { return cur + std::fmax(std::fmin((tgt - cur) * passed * 20, passed * 20), passed * -20); };
    if (active == 1) {
      cS1 = pull(cS1, nS1 + Sr); cZ1 = pull(cZ1, nZ1 + Zr);
      double dz = (zpu_1 - zpu_2) * R;
      cS2 = nS2 + cS1 * std::cos(dz) - cZ1 * std::sin(dz);
      cZ2 = nZ2 + cS1 * std::sin(dz) + cZ1 * std::cos(dz);
    } else if (active == 2) {
      cS2 = pull(cS2, nS2 + Sr); cZ2 = pull(cZ2, nZ2 + Zr);
      double dz = (zpu_2 - zpu_1) * R;
      cS1 = nS1 + cS2 * std::cos(dz) - cZ2 * std::sin(dz);
      cZ1 = nZ1 + cS2 * std::sin(dz) + cZ2 * std::cos(dz);
    }
  }
  lim(cS1); lim(cZ1); lim(nS1); lim(nZ1); lim(cS2); lim(cZ2); lim(nS2); lim(nZ2);
  if (MASTER) {
    if (active == 1) { set(D_nvu_nvu_res_course, zpu_1 + corr); set(D_nvu_nvu_res_z, cZ1); }
    else if (active == 2) { set(D_nvu_nvu_res_course, zpu_2 + corr); set(D_nvu_nvu_res_z, cZ2); }
    set(D_nvu_nvu_fail, b2i(power && fail));
    set(D_nvu_nvu_mode, mode);
    set(D_nvu_nvu_active, active);
    set(D_nvu_current_Z1, cZ1); set(D_nvu_current_S1, cS1); set(D_nvu_next_Z1, nZ1); set(D_nvu_next_S1, nS1);
    set(D_nvu_current_Z2, cZ2); set(D_nvu_current_S2, cS2); set(D_nvu_next_Z2, nZ2); set(D_nvu_next_S2, nS2);
  }
}
}  // namespace logic

// ======================================== moving_map.lua (PA-3) ========================================
namespace pa3 {
static const double MAP_W = 2048, SCALE_KM = MAP_W / 160 / 2, SCALE_ALT = MAP_W / 40 / 2;
static const double GLOBAL_SCALE = 2, CURSOR_MAX = 160, MANUAL_SCROLL_SPEED = 100, MANUAL_CURSOR_SPEED = 300;
static const double BASE_CURRENT_DRAW = 0.05, CURSOR_MOTOR_CURRENT = 0.12, SCROLL_MOTOR_CURRENT = 0.18, LEG_CHANGE_CURRENT = 0.25;
static const double MARK_OFFSET = 22, AIRPORT_CHART_HEIGHT = 3200;
static const double GAP = 580 * SCALE_KM;
static double SCROLL_MAX = 30000 * GLOBAL_SCALE;   // xp154 SCROLL_MAX = PA3_MAP_HEIGHT at load (not updated later)
static double map_height;                          // PA3_MAP_HEIGHT (grows by 4096 in drawMap)
static double MAP_END;
static int Coupled, FindMark, nvu_switch, nvu_switch_arm;
static double cursor_offset, prev_pos, leg_transition_timer, prev_cursor_pos, prev_scroll_pos, invalidate_timer;
static bool needs_redraw, custom_active;
static double scale(double km) { return km * SCALE_KM; }
static void find_mark() {
  NvuScreen &M = gNvu;
  M.scroll_pos += MANUAL_SCROLL_SPEED;
  if (M.scroll_pos > SCROLL_MAX) { M.scroll_pos = SCROLL_MAX; FindMark = 0; }
  const double radius = 100;
  double cur = M.scroll_pos;
  for (int i = 0; i < M.n_marks; i++) {
    double mark = M.marks[i] + MARK_OFFSET;
    if (std::fabs(cur - mark) <= radius) {
      if (!(prev_pos != 0 && std::fabs(cur - prev_pos) <= radius)) {
        set(D_nvu_pa3_scroll_offset, mark);
        FindMark = 0; Coupled = 1; nvu_switch = 0; prev_pos = 0;
        break;
      }
    }
  }
}
// drawMap() layout pass (only the numbers: MAP_END, PA3_MAP_HEIGHT growth); runs when the map is dirty
static void layout() {
  if (!needs_redraw) return;
  if (custom_active) return;
  NvuScreen &M = gNvu;
  int n = M.n_legs;
  if (n > 0) {
    double y = scale(400);
    if (M.dep.valid) y = y + AIRPORT_CHART_HEIGHT + GAP / 2;
    for (int i = 0; i < n; i++) {
      double y_end = y + scale(M.legs[i].S);
      y = y_end + GAP;
      if (y > map_height) map_height += 4096;
    }
    if (M.arr.valid) y += AIRPORT_CHART_HEIGHT;
    MAP_END = y + 400 * SCALE_KM + 800;
  }
  M.map_end = MAP_END;
  needs_redraw = false;
}
static void update_marks() {
  NvuScreen &M = gNvu;
  if (!navplan_changed) return;
  M.n_marks = 0;
  double y = scale(400);
  invalidate_map();   // xp154: buildNavaidCache() first (invalidateMap rebuilds it again below)
  if (M.dep.valid) y = y + AIRPORT_CHART_HEIGHT + GAP / 2;
  for (int i = 0; i < M.n_legs && M.n_marks < 12; i++) {
    double y_end = y + scale(M.legs[i].S);
    M.marks[M.n_marks++] = y_end;
    y = y_end + GAP;
  }
  if (M.arr.valid && M.n_marks < 12) M.marks[M.n_marks++] = y + AIRPORT_CHART_HEIGHT;
  navplan_changed = false;
}
static void cmd_open_editor(Phase ph, void *) { if (ph == END) gNvu.editor_visible = !gNvu.editor_visible; }
static void cmd_save_scroll(Phase ph, void *) { if (ph == END) log("PA-3: save scroll is a GFX/X-Plane feature (no-op)"); }
// custom scrolls (pa3/scroll_XX.png) are not shipped: xp154 logs "No custom scrolls" and returns
static void cmd_cycle(Phase ph, void *) { if (ph == END) {} }
static void cmd_reset(Phase ph, void *) {
  if (ph == END) { custom_active = false; navplan_changed = true; update_marks(); }
}
static void cmd_redraw(Phase ph, void *) { if (ph == END) invalidate_map(); }
static void init() {
  map_height = 30000 * GLOBAL_SCALE; SCROLL_MAX = map_height; MAP_END = 0;
  Coupled = FindMark = 0; nvu_switch = 0; nvu_switch_arm = 1;
  cursor_offset = prev_pos = leg_transition_timer = prev_cursor_pos = prev_scroll_pos = invalidate_timer = 0;
  needs_redraw = true; custom_active = false;
  gNvu.cursor_pos = 0; gNvu.scroll_pos = 600;
  on_command(C_nvu_pa3_open_editor, cmd_open_editor);
  on_command(C_nvu_pa3_save_scroll, cmd_save_scroll);
  on_command(C_nvu_pa3_cycle_scroll_left, cmd_cycle);
  on_command(C_nvu_pa3_cycle_scroll_right, cmd_cycle);
  on_command(C_nvu_pa3_reset_scroll, cmd_reset);
  on_command(C_nvu_pa3_redraw, cmd_redraw);
}
static void update(double passed) {
  NvuScreen &M = gNvu;
  bool MASTER = get(D_tu154b2_crew_ismaster) != 1;
  invalidate_timer += passed;
  if (invalidate_timer >= get(D_nvu_pa3_draw_interval)) invalidate_timer -= get(D_nvu_pa3_draw_interval);
  if (MASTER) update_marks();
  bool has_power = get(D_switchers_nvu_pa3_power_sw) == 1 && get(D_elec_bus27_volt_left) > 13 && get(D_elec_bus36_volt_left) > 30 &&
                   get(D_simc_b2_kontur_70th) == 0;
  if (MASTER) set(D_nvu_pa3_power, has_power ? 1 : 0);
  double current_draw = 0;
  if (MASTER) set(D_nvu_pa3_mode, get(D_switchers_nvu_pa3_mode_sw));
  if (get(D_simc_b2_kontur_70th) == 0) set(D_switchers_nav_select, 0);
  if (has_power) {
    current_draw = BASE_CURRENT_DRAW;
    double active_set = get(D_nvu_nvu_active);
    if (MASTER && FindMark == 1) find_mark();
    double cz, cs;
    if (active_set == 1) { cz = get(D_nvu_current_Z1); cs = get(D_nvu_current_S1); }
    else { cz = get(D_nvu_current_Z2); cs = get(D_nvu_current_S2); }
    double leg_change = get(D_nvu_nvu_changing_ort);
    if (leg_change == 1 && nvu_switch == 0 && nvu_switch_arm == 1) {
      nvu_switch_arm = 0; nvu_switch = 1;
      // handleLegChange()
      prev_pos = M.scroll_pos; Coupled = 0; FindMark = 1; nvu_switch = 1;
    }
    if (leg_change == 0 && nvu_switch_arm == 0) nvu_switch_arm = 1;
    if (leg_transition_timer > 0) {
      leg_transition_timer -= passed;
      if (leg_transition_timer < 0) leg_transition_timer = 0;
      current_draw += LEG_CHANGE_CURRENT;
    }
    if (Coupled == 1) M.cursor_pos = cz + cursor_offset;
    if (get(D_buttons_nvu_pa3_release_btn) == 1) FindMark = 1;
    if (get(D_buttons_nvu_pa3_cursor_left_btn) == 1) { Coupled = 0; M.cursor_pos -= MANUAL_CURSOR_SPEED * passed; }
    else if (get(D_buttons_nvu_pa3_cursor_right_btn) == 1) { Coupled = 0; M.cursor_pos += MANUAL_CURSOR_SPEED * passed; }
    if (MASTER) set(D_nvu_pa3_zmax, std::fabs(M.cursor_pos) >= CURSOR_MAX * 0.98 ? 1 : 0);
    if (std::fabs(M.cursor_pos - prev_cursor_pos) > 0.01) current_draw += CURSOR_MOTOR_CURRENT;
    prev_cursor_pos = M.cursor_pos;
    if (Coupled == 1) {
      double sc = get(D_nvu_pa3_mode) == 1 ? SCALE_ALT : SCALE_KM;
      M.scroll_pos = get(D_nvu_pa3_scroll_offset) + cs * sc;
    }
    if (get(D_buttons_nvu_pa3_scroll_down_btn) == 1) { Coupled = 0; M.scroll_pos -= MANUAL_SCROLL_SPEED; }
    else if (get(D_buttons_nvu_pa3_scroll_up_btn) == 1) { Coupled = 0; M.scroll_pos += MANUAL_SCROLL_SPEED; }
    if (std::fabs(M.scroll_pos - prev_scroll_pos) > 0.1) current_draw += SCROLL_MOTOR_CURRENT;
    prev_scroll_pos = M.scroll_pos;
    double nc = get(D_nvu_nvu_cc);
    if (MASTER) set(D_nvu_nvu_cc, nc + current_draw);
    if (get(D_nvu_pa3_mode) == 1) M.cursor_pos *= 4;
    M.scroll_pos = clampd(M.scroll_pos, 600, MAP_END);
    M.cursor_pos = clampd(M.cursor_pos, -CURSOR_MAX, CURSOR_MAX);
  } else if (MASTER) set(D_nvu_pa3_zmax, 0);
  double sa = get(D_nvu_pa3_scroll);
  double t = (sa + (M.scroll_pos - sa) * 0.1) * 100;
  sa = (t < 0 ? std::ceil(t) : std::floor(t)) / 100;   // truncate2 (math.modf)
  if (MASTER) set(D_nvu_pa3_scroll, sa);
  double ca = get(D_nvu_pa3_cursor);
  ca = ca + (M.cursor_pos - ca) * 0.1;
  if (MASTER) set(D_nvu_pa3_cursor, ca);
  layout();
}
}  // namespace pa3

// invalidateMap(): dirty map + rebuild the navaid cache (navaid_cache.lua: nvu_cache.cpp)
static void invalidate_map() {
  pa3::needs_redraw = true;
  gNvu.redraw_serial++;
  nvu_build_navaid_cache(gNvu);
}

static void init() {
  gNvu = NvuScreen{};
  static const double S[3] = {400, 320, 532}, DT[3] = {12, 350, 23};
  gNvu.n_legs = 3;
  for (int i = 0; i < 3; i++) { gNvu.legs[i].name[0] = 0; gNvu.legs[i].S = S[i]; gNvu.legs[i].Z = 0; gNvu.legs[i].DTK = DT[i]; }
  navplan_changed = true;
  panel::init(); logic::init(); pa3::init();
  nvu_build_navaid_cache(gNvu);   // onModuleInit
}
static void update() {
  double passed = get(D_time_frame_time);
  // native: the nav database loads asynchronously (xp154 had it at load): rebuild the PA-3 cache once it is complete
  static bool db_done = false;
  if (!db_done && navdb::all_loaded()) { db_done = true; invalidate_map(); }
  panel::update(passed);
  logic::update(passed);
  pa3::update(passed);
}

}  // namespace nvu

// ---- flight plan editor model (fpln_editor.lua addLeg / removeLeg = redrawMap only, loadFPLN = changed + redraw) ----
bool nvu_plan_add_leg() {
  if (gNvu.n_legs >= 10) return false;
  NvuLeg &l = gNvu.legs[gNvu.n_legs++];
  l.name[0] = 0; l.S = 100; l.Z = 0; l.DTK = 0;
  nvu::invalidate_map();
  return true;
}
void nvu_plan_remove_leg() {
  if (gNvu.n_legs > 0) gNvu.n_legs--;
  nvu::invalidate_map();
}
NvuScreen &nvu_plan_edit() { return gNvu; }
void nvu_plan_changed() { nvu::navplan_changed = true; nvu::invalidate_map(); }
void nvu_plan_redraw() { nvu::invalidate_map(); }

}  // namespace avx
}  // namespace t154

T154_SYSTEM(nvu, ::t154::avx::ORD_NVU, ::t154::avx::nvu::init, ::t154::avx::nvu::update)
