// Tu-154M native, AVX: port of xp154 Custom Module/main_panel/taws/ (component `taws` of main_panel, SRPBZ / TAWS).
// taws.lua has no update(): SASL updateAll runs its children in order: taws_panel, taws_logic, taws_warn_logic,
// taws_sound, scr_welcome, scr_map_side (capt 0), scr_map_side (capt 1), scr_test. scr_map_top / scr_clock /
// scr_game / taws_msg are commented out in taws.lua and not ported.
// Terrain: sasl.probeTerrain -> avx::terrain_msl() (AVX-3); no provider = probe missed (xp154's miss branches).
// Screens -> avx_screens.h TawsScreen, sounds -> avx_sound.h (TAWS phrase slots).
#include "avx.h"
#include "avx_screens.h"
#include "avx_sound.h"
#include <cstdio>
#include <cstring>

namespace t154 {
namespace avx {

static TawsScreen gTaws;
const TawsScreen &taws_screen() { return gTaws; }

namespace taws {

static const SimRef s_peZ{"sim/aircraft/view/acf_peZ", -1};
static const SimRef s_peX{"sim/aircraft/view/acf_peX", -1};
static const SimRef s_head{"sim/graphics/view/pilots_head_psi", -1};
static const SimRef s_gpws{"sim/cockpit2/annunciators/GPWS", -1};
static const SimRef s_onground{"sim/flightmodel/failures/onground_all", -1};
static const SimRef s_svs_fail{"sim/operation/failures/rel_adc_comp", -1};
static const SimRef s_vbe_fail{"sim/operation/failures/rel_cop_alt", -1};
static const SimRef s_terr_cpt{"sim/cockpit2/EFIS/EFIS_terrain_on", -1};
static const SimRef s_terr_fo{"sim/cockpit2/EFIS/EFIS_terrain_on_copilot", -1};
static const SimRef s_elev{"sim/flightmodel/position/elevation", -1};
static const SimRef s_lat{"sim/flightmodel/position/latitude", -1};
static const SimRef s_lon{"sim/flightmodel/position/longitude", -1};
static const SimRef s_gear[3] = {{"sim/aircraft/parts/acf_gear_deploy", 0}, {"sim/aircraft/parts/acf_gear_deploy", 1}, {"sim/aircraft/parts/acf_gear_deploy", 2}};
static const SimRef s_defl[3] = {{"sim/flightmodel2/gear/tire_vertical_deflection_mtr", 0}, {"sim/flightmodel2/gear/tire_vertical_deflection_mtr", 1}, {"sim/flightmodel2/gear/tire_vertical_deflection_mtr", 2}};
static const SimRef s_flapL{"sim/flightmodel/controls/wing1l_fla1def", -1};
static const SimRef s_flapR{"sim/flightmodel/controls/wing1r_fla1def", -1};
static const SimRef s_terr_alt[4] = {{"sim/cockpit2/EFIS/EFIS_terrain_altitudes", 0}, {"sim/cockpit2/EFIS/EFIS_terrain_altitudes", 1}, {"sim/cockpit2/EFIS/EFIS_terrain_altitudes", 2}, {"sim/cockpit2/EFIS/EFIS_terrain_altitudes", 3}};
static const SimRef s_ext_view{"sim/graphics/view/view_is_external", -1};
static const SimRef s_rng_l{"sim/cockpit2/EFIS/map_range", -1};
static const SimRef s_rng_r{"sim/cockpit2/EFIS/map_range_copilot", -1};
static D d_voice_lang;

// probe at X-Plane local offset (dx, dz) from the aircraft: true + ground MSL altitude
static bool probe(double dx, double dz, double *alt) {
  double la, lo;
  local_offset_to_latlon(s_lat.get(), s_lon.get(), dx, dz, &la, &lo);
  return terrain_msl(la, lo, alt);
}

// ======================================== taws_panel.lua ========================================
namespace panel {
static const double panel_x = 0.2526137, panel_z = -23.014328, dist_gain = 5;
static double but_up_last;
static double pull_up_lit, pull_up_counter, cal_lit, cal_counter, car_lit, car_counter, terrain_lit, terrain_counter,
    gs_lit, gs_counter, fail_lit, fail_counter, kav_terrain_lit, kav_terrain_counter;
static void inn_balance(double src_x, double src_z, double x, double z, double cam_hdg, double &L, double &R) {
  double dist = std::sqrt(std::pow(src_x - x, 2) + std::pow(src_z - z, 2));
  if (dist < 1) dist = 1;
  double a = cam_hdg + std::atan2(x - src_x, z - src_z) * 180 / M_PI;
  while (a > 180) a -= 360;
  while (a < -180) a += 360;
  L = 0.2 / std::pow(dist, 2) + (1 + std::sin(a * M_PI / 180));
  R = 0.2 / std::pow(dist, 2) + (1 + std::sin(-a * M_PI / 180));
  if (L > 1) L = 1;
  if (R > 1) R = 1;
}
static void init() {
  but_up_last = get(D_taws_taws_button);
  pull_up_lit = pull_up_counter = cal_lit = cal_counter = car_lit = car_counter = terrain_lit = terrain_counter = 0;
  gs_lit = gs_counter = fail_lit = fail_counter = kav_terrain_lit = kav_terrain_counter = 0;
  snd_register(SND_TAWS_BTN_L, "Custom Sounds/TCAS_click_L.wav");
  snd_register(SND_TAWS_BTN_R, "Custom Sounds/TCAS_click_R.wav");
}
static void blink(bool on, double passed, double &counter, double &lit) {
  counter += passed;
  if (on && counter > 0.5) { lit = 1 - lit; counter = 0; }
  else if (!on) lit = 0;
}
static void update(double passed) {
  double sw = get(D_taws_taws_button) + get(D_buttons_ovhd_egpws_control);
  if (but_up_last != sw) {
    double z_pos = s_peZ.get() - 0.6142, x_pos = s_peX.get(), hdg = s_head.get(), gl, gr;
    inn_balance(panel_x, panel_z, x_pos, z_pos, hdg, gl, gr);
    gl *= 1000; gr *= 1000;
    double dist = 1;
    if (z_pos - panel_z != 0) dist = std::fmin(1, 1 / std::sqrt(std::pow(z_pos - panel_z, 2) + std::pow(x_pos - panel_x, 2)) / dist_gain);
    snd_gain(SND_TAWS_BTN_L, gl * dist); snd_gain(SND_TAWS_BTN_R, gr * dist);
    snd_play(SND_TAWS_BTN_L); snd_play(SND_TAWS_BTN_R);
  }
  but_up_last = sw;
  // lamps()
  double test_btn = get(D_buttons_lamp_test_front) * std::fmax((get(D_elec_bus27_volt_right) - 10) / 18.5, 0);
  double day_night = 1 - get(D_lights_day_night_set) * 0.25;
  double lamps_brt = std::fmax((std::fmax(get(D_elec_bus27_volt_left), get(D_elec_bus27_volt_right)) - 10) / 18.5, 0) * day_night;
  double msg = get(D_taws_taws_message), ssos = get(D_simc_ssos_alarm), alarm = get(D_switchers_ovhd_egpws_alarm_1);
  blink(msg == 1, passed, pull_up_counter, pull_up_lit);
  set(D_lights_pull_up, std::fmax(pull_up_lit * lamps_brt * alarm, test_btn));
  blink(get(D_taws_taws_alt_left) == 1 || ssos == 1, passed, cal_counter, cal_lit);
  set(D_lights_check_alt_left, std::fmax(cal_lit * lamps_brt * alarm, test_btn));
  blink(get(D_taws_taws_alt_right) == 1 || ssos == 1, passed, car_counter, car_lit);
  set(D_lights_check_alt_right, std::fmax(car_lit * lamps_brt * alarm, test_btn));
  blink(msg == 4 || msg == 5 || msg == 6 || get(D_taws_mode_set) == 5, passed, terrain_counter, terrain_lit);
  double wt = std::fmax(terrain_lit * lamps_brt * alarm, test_btn);
  if (get(D_anim_kav_mode) == 1 && get(D_anim_show_taws) == 0) {
    if (s_gpws.get() == 1) {
      kav_terrain_counter += passed;
      if (kav_terrain_counter > 0.5) { kav_terrain_lit = 1 - kav_terrain_lit; kav_terrain_counter = 0; }
    } else kav_terrain_lit = 0;
    wt = std::fmax(kav_terrain_lit * lamps_brt, test_btn);
  }
  set(D_lights_warning_terrain, wt);
  blink(msg == 13, passed, gs_counter, gs_lit);
  set(D_lights_gs_low, std::fmax(gs_lit * lamps_brt * alarm, test_btn));
  double ms = get(D_taws_mode_set);
  blink(ms == 5 || ms == 10, passed, fail_counter, fail_lit);
  set(D_lights_srpbz_fail, std::fmax(fail_lit * lamps_brt, test_btn));
  if (get(D_rotary_srpbz_brightness) < 0.1) set(D_rotary_srpbz_brightness, 0.1);
}
}  // namespace panel

// ======================================== taws_logic.lua ========================================
namespace logic {
static double sns_timer, sppz_fail, rppz_fail, taws_rdy, egpws_control_last;
static void init() { sns_timer = 0; sppz_fail = rppz_fail = taws_rdy = 0; egpws_control_last = 0; }
static void update(double passed) {
  if (get(D_tu154b2_crew_ismaster) == 1) return;
  bool power = get(D_elec_bus27_volt_left) > 13 && get(D_kontur_srpbz) == 1 && get(D_anim_show_taws) == 1;
  if (!power) {
    set(D_taws_mode_set, 0); set(D_taws_distance_set, 1); set(D_taws_taws_cc, 0);
    if (sns_timer > 0) sns_timer -= passed;
    sppz_fail = 1; rppz_fail = 1; taws_rdy = 0;
    s_terr_cpt.set(0); s_terr_fo.set(0);
  } else {
    if (sns_timer < 20) sns_timer += passed;
    double cm = get(D_taws_mode_set);
    if (cm == 0) set(D_taws_mode_set, 4);
    double but_view_now = get(D_buttons_srpbz_but_view);
    bool svs_power = get(D_switchers_ovhd_svs_on) == 1 && get(D_elec_bus27_volt_left) > 13 && get(D_elec_bus36_volt_left) > 30 &&
                     get(D_elec_bus115_1_volt) > 100 && s_svs_fail.get() == 0;
    bool vbe_power = get(D_elec_bus27_volt_left) > 13 && get(D_switchers_ovhd_vbe_2_on) == 1 && s_vbe_fail.get() < 6;
    bool rv_power = get(D_elec_bus27_volt_right) > 13 && get(D_elec_bus115_3_volt) > 100 && get(D_switchers_ovhd_rv5_2_on) == 1 &&
                    get(D_failures_rv2_fail) == 0;
    sppz_fail = 1 - b2i((rv_power && vbe_power && svs_power) || cm == 5);
    rppz_fail = b2i(sns_timer < 9 || get(D_nvu_diss_mode) == 0 || cm == 5 || get(D_tks_fail_left) == 1);
    if ((cm > 0 && cm < 4) || cm == 10) {
      if (sns_timer < 9) set(D_taws_mode_set, 3);
      if (sns_timer > 9 && get(D_taws_mode_set) == 3) set(D_taws_mode_set, 1);
      double t = get(D_buttons_ovhd_egpws_control);
      if (t == 1 && egpws_control_last == 0 && s_onground.get() == 1 && cm != 5) set(D_taws_mode_set, 5);
      egpws_control_last = t;
      if (get(D_failures_taws_fail) == 1 || (!svs_power && !rv_power && !vbe_power && get(D_nvu_diss_mode) == 0)) set(D_taws_mode_set, 10);
      else if (cm == 10 && get(D_failures_taws_fail) == 0) set(D_taws_mode_set, 1);
    }
    (void)but_view_now;   // xp154: but_view_last = but_view_now only (mode 6 / map-top view is not used)
    s_terr_cpt.set(get(D_simc_kontur_left_taws) == 1 && taws_rdy == 1 ? 1 : 0);
    s_terr_fo.set(get(D_simc_kontur_right_taws) == 1 && taws_rdy == 1 ? 1 : 0);
    set(D_taws_taws_cc, 1.5);
    taws_rdy = b2i((cm == 1 || cm == 5) && sns_timer > 9);
  }
  set(D_taws_disp_rdy, taws_rdy);
  set(D_taws_sppz_fail, sppz_fail);
  set(D_taws_rppz_fail, rppz_fail);
}
}  // namespace logic

// ======================================== taws_warn_logic.lua ========================================
namespace warn {
static double rv_last, sm_rv_vvi, too_low_flaps_timer, elev_last, mode7_counter, res_left, res_ctr, res_right;
static bool mode7_left_done, mode7_center_done, mode7_right_done;
static double sound_counter, flight_phase, last_flight_phase;
static bool mode_1_2_active, mode_3_active, mode_4_active, mode_5_active, mode_7_active;
static double alt_prev, sm_vbe_vvi, elev_now;

static void toggle(Phase ph, void *) { if (ph == BEGIN) set(D_taws_srpbz_off, 1 - get(D_taws_srpbz_off)); }
static void init() {
  rv_last = get(D_misc_rv5_alt_right); sm_rv_vvi = 0; too_low_flaps_timer = 0; elev_last = s_elev.get();
  mode7_counter = 0; mode7_left_done = mode7_center_done = mode7_right_done = false; res_left = res_ctr = res_right = 0;
  sound_counter = 2; flight_phase = 0; last_flight_phase = 0;
  mode_1_2_active = mode_3_active = mode_4_active = false; mode_5_active = true; mode_7_active = false;
  alt_prev = 0; sm_vbe_vvi = 0; elev_now = 0;
  set(D_taws_srpbz_off, 1);   // createGlobalPropertyi(..., 1)
  on_command(C_taws_srpbz_toggle, toggle);
}
static void split(double v, double &k, double &h) { k = std::floor(v * 0.001); h = std::floor((v - k * 1000) * 0.2) * 5; }
// one mode-7 probe vector (left / centre / right), returns the result for that vector (xp154 res_* keeps its value
// when no break and the last row is inside x_7: "else res = 0" only past x_7)
static void m7_vector(double &res, double dir, double side, double max_dist, double acf_alt, const double *X, const double *Y) {
  const int rows = 30;
  double dir_x = std::sin(dir), dir_z = -std::cos(dir), right_x = -dir_z, right_z = dir_x;
  for (int row = 1; row <= rows; row++) {
    double dist = max_dist * row / rows;
    double dx = dir_x * dist + right_x * side, dz = dir_z * dist + right_z * side;
    double g, gnd_alt = -acf_alt;
    if (probe(dx, dz, &g)) gnd_alt = g - acf_alt;
    // X: x_1, x_3, x_4, x_5, x_6, x_7 ; Y: y_0, y_1, y_2, y_3, y_4, y_5, y_6, y_7
    if (dist < X[0]) { if (gnd_alt > line(dist, 0, Y[0], X[0], Y[1])) { res = 2; break; } }
    else if (dist < X[1]) { if (gnd_alt > line(dist, X[0], Y[1], X[1], Y[2])) { res = 2; break; } }
    else if (dist < X[2]) { if (gnd_alt > line(dist, X[1], Y[3], X[2], Y[4])) { res = 2; break; } }
    if (dist < X[3]) { if (gnd_alt > line(dist, 0, Y[0], X[3], Y[5])) { res = 1; break; } }
    else if (dist < X[4]) { if (gnd_alt > Y[5]) { res = 1; break; } }
    else if (dist < X[5]) { if (gnd_alt > line(dist, X[4], Y[6], X[5], Y[7])) { res = 1; break; } }
    else res = 0;
  }
}
static void phr(double msg, double n, double eng, double alarm) {
  if (msg >= 0) set(D_taws_taws_message, msg);
  set(D_sounds_taws_rus_phrase, n * (1 - eng) * alarm);
  set(D_sounds_taws_eng_phrase, n * eng * alarm);
}
static void update() {
  if (get(D_taws_srpbz_off) == 1) {
    set(D_taws_taws_message, 0); set(D_sounds_taws_rus_phrase, 0); set(D_sounds_taws_eng_phrase, 0);
    set(D_taws_taws_alt_left, 0); set(D_taws_taws_alt_right, 0);
    return;
  }
  double mode = get(D_taws_mode_set);
  double sppz_fail = get(D_taws_sppz_fail), rppz_fail = get(D_taws_rppz_fail);
  const bool MASTER = true;
  if (mode > 0) {
    for (int s = 0; s < 2; s++) {
      double dm = get(s == 0 ? D_simc_kontur_dist_mode_l : D_simc_kontur_dist_mode_r);
      double elev_taws = s_elev.get() * (1 + 2.28084 * b2i(dm == 1));
      double elev_max = s_terr_alt[s == 0 ? 1 : 3].get() * (1 - 0.6952 * b2i(dm == 0));
      double elev_min = s_terr_alt[s == 0 ? 0 : 2].get() * (1 - 0.6952 * b2i(dm == 0));
      double a1k, a100, mx1k, mx100, mn1k, mn100;
      split(elev_taws, a1k, a100); split(elev_max, mx1k, mx100); split(elev_min, mn1k, mn100);
      set(s == 0 ? D_taws_elev_1000_l : D_taws_elev_1000_r, a1k);
      set(s == 0 ? D_taws_elev_100_l : D_taws_elev_100_r, a100);
      if (get(s == 0 ? D_simc_kontur_left_taws : D_simc_kontur_right_taws) == 1) {
        set(s == 0 ? D_taws_max_l_1000 : D_taws_max_r_1000, mx1k);
        set(s == 0 ? D_taws_max_l : D_taws_max_r, mx100);
        set(s == 0 ? D_taws_min_l_1000 : D_taws_min_r_1000, mn1k);
        set(s == 0 ? D_taws_min_l : D_taws_min_r, mn100);
      }
    }
  }
  if (mode > 0 && mode < 4 && get(D_anim_show_taws) == 1) {
    elev_now = s_elev.get();
    double passed = get(D_time_frame_time);
    double baro_alt = get(D_gauges_alt_vbe_msl), rv_alt = get(D_misc_rv5_alt_right);
    double vvi_rv = 0, baro_vvi = 0;
    if (passed != 0) { vvi_rv = (rv_alt - rv_last) / passed; baro_vvi = (baro_alt - alt_prev) / passed; }
    rv_last = rv_alt; alt_prev = baro_alt;
    sm_rv_vvi = sm_rv_vvi + (vvi_rv - sm_rv_vvi) * passed * 0.5;
    sm_vbe_vvi = sm_vbe_vvi + (baro_vvi - sm_vbe_vvi) * passed * 0.5;
    double mach = get(D_svs_machno);
    bool gears = s_gear[0].get() > 0.98 && s_gear[1].get() > 0.98 && s_gear[2].get() > 0.98;
    bool flaps = s_flapL.get() > 35 && s_flapR.get() > 35;
    bool flaps_warn = get(D_switchers_ovhd_egpws_alarm_2) == 1;
    double GSlope = get(D_radio_nav1_gs), GSflag = get(D_radio_nav1_gs_flag);
    bool gear_touch = s_defl[1].get() > 0.05 || s_defl[2].get() > 0.05;
    bool eng_TO = (b2i(get(D_controlls_throttle_1) > 0.77) + b2i(get(D_controlls_throttle_2) > 0.77) + b2i(get(D_controlls_throttle_3) > 0.77)) > 1;
    if (gear_touch) flight_phase = 0;
    else if (gears && eng_TO && !gear_touch && rv_alt < 500 && last_flight_phase == 0) flight_phase = 1;
    else if (!gears && rv_alt >= 500) flight_phase = 2;
    else if ((gears || flaps) && rv_alt > 500) flight_phase = 3;
    else if (gears && flaps && rv_alt <= 500) flight_phase = 4;
    else if (last_flight_phase == 4 && eng_TO) flight_phase = 5;
    set(D_taws_phase, flight_phase);
    last_flight_phase = flight_phase;
    if (!gear_touch && rv_alt > 30) mode_1_2_active = true; else if (gear_touch) mode_1_2_active = false;
    mode_3_active = (flight_phase == 1 && rv_alt >= 30 && rv_alt <= 350) || (flight_phase == 5 && rv_alt >= 15 && rv_alt <= 350);
    mode_4_active = flight_phase != 0 && flight_phase != 1 && flight_phase != 5;
    if (get(D_buttons_ovhd_egpws_contr_gs) == 1) mode_5_active = false;
    if (!gears || gear_touch) mode_5_active = true;
    if (rv_alt > 130) mode_7_active = true;
    if ((gears && flaps && rv_alt < 130) || get(D_switchers_ovhd_egpws_relief) == 0 || gear_touch || (std::fabs(GSlope) < 0.7 && GSflag == 0))
      mode_7_active = false;
    double m1 = 0;
    if (rv_alt <= 750 && rv_alt >= 15 && mode_1_2_active && sppz_fail == 0) {
      if (-sm_rv_vvi > line(rv_alt, 15, 6.3, 750, 36)) m1 = 2;
      else if (-sm_rv_vvi > line(rv_alt, 15, 5.1, 750, 25)) m1 = 1;
    }
    double m2A = 0, he = 500;
    if (mach >= 0.45) he = 750; else if (mach > 0.35) he = line(mach, 0.35, 500, 0.45, 750);
    if (rv_alt <= he && rv_alt >= 15 && !flaps && mode_1_2_active) {
      if (-sm_rv_vvi > line(rv_alt, 15, 10.4, 750, 26)) too_low_flaps_timer += passed; else too_low_flaps_timer = 0;
    } else too_low_flaps_timer = 0;
    if (too_low_flaps_timer > 2 && sppz_fail == 0) m2A = 2; else if (too_low_flaps_timer > 0.1) m2A = 1;
    double m2B = 0, e2B = 60;
    if (-baro_vvi >= 5) e2B = 180; else if (-baro_vvi > 2) e2B = line(-baro_vvi, 2, 60, 5, 180);
    if (rv_alt <= 250 && rv_alt >= e2B && flaps && mode_1_2_active && sppz_fail == 0)
      if (-sm_rv_vvi > line(rv_alt, 60, 11.4, 250, 15.4)) m2B = gears ? 1 : 2;
    double m3A = 0, m3B = 0;
    if (mode_3_active && sppz_fail == 0) if (-baro_vvi > line(rv_alt, 15, 0.5, 350, 4)) m3A = 1;
    double m4A = 0;
    if (!gears && mode_4_active && sppz_fail == 0) {
      if (mach <= 0.35 && rv_alt <= 150 && rv_alt >= 15) m4A = 1;
      else if (mach >= 0.45 && rv_alt <= 300 && rv_alt >= 15) m4A = 2;
      else if (mach > 0.35 && mach < 0.45 && rv_alt >= 15 && rv_alt < line(mach, 0.35, 150, 0.45, 300)) m4A = 2;
    }
    double m4B = 0;
    if (gears && !flaps && mode_4_active && sppz_fail == 0) {
      if (mach <= 0.317 && rv_alt <= 60 && rv_alt >= 15) m4B = 1;
      else if (mach >= 0.45 && rv_alt <= 300 && rv_alt >= 15) m4B = 2;
      else if (mach > 0.317 && mach < 0.45 && rv_alt >= 15 && rv_alt < line(mach, 0.317, 60, 0.45, 300)) m4B = 2;
    }
    double m5 = 0, gs_vol = 1;
    if (rv_alt <= 300 && rv_alt > 150 && GSlope < -120.0 / 250 && gears && mode_5_active && sppz_fail == 0 && flight_phase != 5) { m5 = 1; gs_vol = 0.5; }
    else if (rv_alt <= 150 && rv_alt >= 60 && GSlope < -120.0 / 250 && gears && mode_5_active && sppz_fail == 0 && flight_phase != 5) { m5 = 1; gs_vol = 1; }
    else if (rv_alt >= 30 && rv_alt < 60 && GSlope < line(rv_alt, 30, -200.0 / 250, 60, -120.0 / 250) && gears && mode_5_active && sppz_fail == 0 && flight_phase != 5) { m5 = 1; gs_vol = 1; }
    set(D_taws_gs_msg_vol, gs_vol);
    double m6 = 0;
    bool qfe = get(D_switchers_ovhd_egpws_mode) == 1;
    double aL = get(D_gauges_alt_vbe_alt_left), aR = get(D_gauges_alt_vbe_alt_right);
    if (rv_alt >= 15 && rv_alt <= 250 && aL > line(rv_alt, 15, 70, 250, 595) && qfe && gears && sppz_fail == 0) { m6 = 1; set(D_taws_taws_alt_left, 1); }
    else set(D_taws_taws_alt_left, 0);
    if (rv_alt >= 15 && rv_alt <= 250 && aR > line(rv_alt, 15, 70, 250, 595) && qfe && gears && sppz_fail == 0) { m6 = 1; set(D_taws_taws_alt_right, 1); }
    else set(D_taws_taws_alt_right, 0);
    // mode 7
    double gps_vvi = 0;
    if (passed != 0) gps_vvi = (elev_now - elev_last) / passed;
    elev_last = elev_now;
    double hl = 30;
    if (flight_phase == 2 && gps_vvi >= -2) hl = 215;
    else if (flight_phase == 2 && gps_vvi < -2) hl = 150;
    else if (flight_phase == 3 && gps_vvi >= -2) hl = 105;
    else if (flight_phase == 3 && gps_vvi < -2) hl = 90;
    else if (flight_phase == 4 && gps_vvi >= -2) hl = 50;
    else if (flight_phase == 4 && gps_vvi < -2) hl = 30;
    mode7_counter += passed;
    double GS = get(D_nvu_diss_groundspeed) / 3.6;
    if (GS < 1) GS = 0;
    double acf_alt = s_elev.get();
    double max_dist = GS * 60;
    double y0 = -hl, y1 = y0 + gps_vvi * 15 * 1.1, y2 = y1 + gps_vvi * 15, y3 = gps_vvi * 30;
    double y4 = y3 + GS * 20 * std::sin(6 * M_PI / 180), y5 = y0 + gps_vvi * 35 * 1.1, y6 = gps_vvi * 45;
    double y7 = y6 + GS * 15 * std::sin(6 * M_PI / 180);
    const double X[6] = {GS * 15, GS * 30, GS * 50, GS * 35, GS * 45, GS * 60};
    const double Y[8] = {y0, y1, y2, y3, y4, y5, y6, y7};
    double crs = get(D_tks_kln_psi) + get(D_nvu_diss_slip_angle);
    if (mode7_counter < 0.3 && mode7_counter > 0.25 && !mode7_left_done && mode_7_active) {
      mode7_center_done = false; mode7_right_done = false;
      m7_vector(res_left, (crs - 3) * M_PI / 180, -250, max_dist, acf_alt, X, Y);
      mode7_left_done = true;
    } else if (mode7_counter < 0.6 && mode7_counter > 0.55 && !mode7_center_done && mode_7_active) {
      mode7_left_done = false; mode7_right_done = false;
      m7_vector(res_ctr, crs * M_PI / 180, 0, max_dist, acf_alt, X, Y);
      mode7_center_done = true;
    } else if (mode7_counter < 0.9 && mode7_counter > 0.85 && !mode7_right_done && mode_7_active) {
      mode7_left_done = false; mode7_center_done = false;
      m7_vector(res_right, (crs + 3) * M_PI / 180, 250, max_dist, acf_alt, X, Y);
      mode7_right_done = true;
      mode7_counter = 0;
    }
    if (!mode_7_active) { res_left = res_ctr = res_right = 0; }
    if (mode7_counter > 1) mode7_counter = 0;
    double m7 = 0;
    if (rppz_fail == 0) m7 = std::fmax(res_left, std::fmax(res_ctr, res_right));
    double eng = get(D_simc_kontur_dist_mode_l), alarm = get(D_switchers_ovhd_egpws_alarm_1);
    bool rppz_ok = get(D_egpws_dis_rppz) < 1;
    auto co = [&](double lo, double hi) { return baro_vvi < 0 && rv_alt > lo && rv_alt < hi; };
    if ((m1 == 2 || m2A == 2 || m2B == 2 || m7 == 2) && sound_counter < 0 && MASTER && rppz_ok) { phr(1, 14, eng, alarm); sound_counter = 1.5; }
    else if (co(4.8, 5.2) && sound_counter < 0 && eng == 0 && MASTER) { set(D_sounds_taws_rus_phrase, 1 * (1 - eng)); sound_counter = 1; }
    else if (co(9.8, 10.2) && sound_counter < 0 && eng == 0 && MASTER) { set(D_sounds_taws_rus_phrase, 2 * (1 - eng)); sound_counter = 1; }
    else if (co(14.8, 15.2) && sound_counter < 0 && eng == 0 && MASTER) { set(D_sounds_taws_rus_phrase, 3 * (1 - eng)); sound_counter = 1; }
    else if (co(19.8, 20.2) && sound_counter < 0 && eng == 0 && MASTER) { set(D_sounds_taws_rus_phrase, 4 * (1 - eng)); sound_counter = 1; }
    else if (co(24.8, 25.2) && sound_counter < 0 && eng == 0 && MASTER) { set(D_sounds_taws_rus_phrase, 5 * (1 - eng)); sound_counter = 1; }
    else if (co(29.8, 30.2) && sound_counter < 0 && eng == 0 && MASTER) { set(D_sounds_taws_rus_phrase, 6 * (1 - eng)); sound_counter = 1; }
    else if (co(39.8, 40.2) && sound_counter < 0 && eng == 0 && MASTER) { set(D_sounds_taws_rus_phrase, 7 * (1 - eng)); sound_counter = 1; }
    else if (co(49.8, 50.2) && sound_counter < 0 && eng == 0 && MASTER) { set(D_sounds_taws_rus_phrase, 8 * (1 - eng)); sound_counter = 1; }
    else if (co(59.8, 60.2) && eng == 0 && sound_counter < 0 && MASTER) { set(D_sounds_taws_rus_phrase, 9 * (1 - eng)); set(D_sounds_taws_eng_phrase, 9 * eng); sound_counter = 1; }
    else if (co(15, 15.45) && eng == 1 && sound_counter < 0 && MASTER) { set(D_sounds_taws_eng_phrase, 1 * eng); sound_counter = 1; }
    else if ((m2A == 1 || m2B == 1) && sound_counter <= 0 && MASTER && rppz_ok) { phr(4, 16, eng, alarm); sound_counter = 2; }
    else if (m7 == 1 && sound_counter <= 0 && MASTER && rppz_ok) { phr(5, 17, eng, alarm); sound_counter = 2; }
    else if ((m4A == 2 || m4B == 2) && sound_counter <= 0 && MASTER && rppz_ok) { phr(6, 20, eng, alarm); sound_counter = 2; }
    else if (co(149.8, 150.2) && eng == 0 && sound_counter <= 0 && MASTER) { set(D_sounds_taws_rus_phrase, 10 * (1 - eng)); set(D_sounds_taws_eng_phrase, 10 * eng); sound_counter = 2; }
    else if (co(60.7, 61.1) && sound_counter <= 0 && eng == 1 && MASTER) { set(D_sounds_taws_eng_phrase, 2 * eng); sound_counter = 1; }
    else if (co(152, 153) && sound_counter <= 0 && eng == 1 && MASTER) { set(D_sounds_taws_eng_phrase, 3 * eng); sound_counter = 1; }
    else if (co(304, 306) && sound_counter <= 0 && eng == 1 && MASTER) { set(D_sounds_taws_eng_phrase, 4 * eng); sound_counter = 2; }
    else if (m4A == 1 && sound_counter <= 0 && MASTER && get(D_egpws_dis_gear) < 1) { phr(8, 19, eng, alarm); sound_counter = 3; }
    else if (m4B == 1 && sound_counter <= 0 && flaps_warn && MASTER && get(D_egpws_dis_flaps) < 1) { phr(9, 18, eng, alarm); sound_counter = 3; }
    else if (m6 == 1 && sound_counter <= 0 && MASTER) { phr(10, 11, eng, alarm); sound_counter = 2; }
    else if (m1 == 1 && sound_counter <= 0 && MASTER && rppz_ok) { phr(11, 15, eng, alarm); sound_counter = 2; }
    else if ((m3A == 1 || m3B == 1) && sound_counter <= 0 && MASTER && rppz_ok) { phr(12, 12, eng, alarm); sound_counter = 2.5; }
    else if (m5 == 1 && get(D_egpws_dis_gs) < 1 && sound_counter <= 0 && MASTER) { phr(13, 13, eng, alarm); sound_counter = 2; }
    else if (sound_counter <= 0 && MASTER) { set(D_taws_taws_message, 0); set(D_sounds_taws_rus_phrase, 0); set(D_sounds_taws_eng_phrase, 0); }
    sound_counter -= passed;
  } else if (mode == 0 || (mode == 4 && MASTER)) {
    set(D_taws_taws_message, 0); set(D_sounds_taws_rus_phrase, 0); set(D_sounds_taws_eng_phrase, 0);
    set(D_taws_taws_alt_left, 0); set(D_taws_taws_alt_right, 0);
  }
}
}  // namespace warn

// ======================================== taws_sound.lua ========================================
namespace sound {
static const char *const ENG[21] = {"", "alt_50", "alt_200", "alt_500", "alt_1000", "", "", "", "", "", "", "check_alt", "dont_sink",
                                    "glideslope", "pull_up", "sink_rate", "terrain", "terrain_ahead", "too_low_flaps", "too_low_gear", "too_low_terrain"};
static const char *const RUS[21] = {"", "alt_5", "alt_10", "alt_15", "alt_20", "alt_25", "alt_30", "alt_40", "alt_50", "alt_60", "alt_150",
                                    "check_alt", "dont_sink", "glideslope", "pull_up", "sink_rate", "terrain", "terrain_ahead", "too_low_flaps",
                                    "too_low_gear", "too_low_terrain"};
static char files[21 * 3 + 5][64];
static void init() {
  for (int i = 1; i <= 20; i++) {
    if (ENG[i][0]) { snprintf(files[i], 64, "Custom Sounds/taws/eng/%s.wav", ENG[i]); snd_register(SND_TAWS_ENG0 + i, files[i]); }
    snprintf(files[21 + i], 64, "Custom Sounds/taws/rus/%s.wav", RUS[i]); snd_register(SND_TAWS_RUS0 + i, files[21 + i]);
    snprintf(files[42 + i], 64, "Custom Sounds/taws/pol/%s.wav", RUS[i]); snd_register(SND_TAWS_POL0 + i, files[42 + i]);
  }
  static const char *PE[5] = {"", "alt_ft_50", "alt_ft_200", "alt_ft_500", "alt_ft_1000"};
  for (int i = 1; i <= 4; i++) { snprintf(files[63 + i], 64, "Custom Sounds/taws/pol/%s.wav", PE[i]); snd_register(SND_TAWS_POLENG0 + i, files[63 + i]); }
}
// polish(): tu154b2/custom/lang/voice_lang == 3 (the pol/ file may be missing in xp154: then the rus / eng sample;
// SND falls back to that file when the pol/ one does not exist in its package)
static bool polish() { return get(d_voice_lang) == 3; }
static void update() {
  if (get(D_taws_srpbz_off) == 1) {
    if (get(D_sounds_taws_rus_phrase) != 0) set(D_sounds_taws_rus_phrase, 0);
    if (get(D_sounds_taws_eng_phrase) != 0) set(D_sounds_taws_eng_phrase, 0);
    return;
  }
  if (get(D_egpws_dis_sound) >= 1) return;
  bool ext = s_ext_view.get() != 0;
  if (get(D_simc_kontur_dist_mode_l) == 1 && !ext) {
    int num = (int)get(D_sounds_taws_eng_phrase);
    if (num != 0 && polish()) {
      if (num >= 1 && num <= 4) { snd_play(SND_TAWS_POLENG0 + num); num = 0; }
      else if (num >= 11 && num <= 20) { snd_play(SND_TAWS_POL0 + num); num = 0; }
    }
    if (num >= 1 && num <= 20 && ENG[num][0]) snd_play(SND_TAWS_ENG0 + num);
    set(D_sounds_taws_eng_phrase, 0);
  } else if (!ext) {
    int num = (int)get(D_sounds_taws_rus_phrase);
    if (num != 0 && polish() && num >= 1 && num <= 20) { snd_play(SND_TAWS_POL0 + num); num = 0; }
    if (num >= 1 && num <= 20) snd_play(SND_TAWS_RUS0 + num);
    set(D_sounds_taws_rus_phrase, 0);
  }
}
}  // namespace sound

// ======================================== scr_welcome.lua ========================================
namespace welcome {
static double time_counter;
static void init() {
  time_counter = 0; gTaws.welcome_work = get(D_taws_mode_set) == 4; gTaws.welcome_brt = gTaws.welcome_brt_fo = 0.8;
  gTaws.welcome_phase = 0; strcpy(gTaws.counter_text, "0  0  0");
}
static void update(double passed) {
  double cm = get(D_taws_mode_set);
  gTaws.welcome_work = cm == 4;
  time_counter += passed;
  if (!gTaws.welcome_work) { gTaws.welcome_brt = 0; gTaws.welcome_brt_fo = 0; time_counter = 0; return; }
  gTaws.welcome_brt = get(D_simc_kontur_kntr_1_brt_sw);
  gTaws.welcome_brt_fo = get(D_simc_kontur_kntr_2_brt_sw);
  if (cm == 0) time_counter = 0;
  if (time_counter < 1) gTaws.welcome_phase = 0;
  else if (time_counter >= 8) { gTaws.welcome_phase = 6; set(D_taws_mode_set, 1); set(D_taws_distance_set, 1); }
  double count = std::floor(std::fmax(0, 5 - (time_counter - 24)));
  snprintf(gTaws.counter_text, sizeof gTaws.counter_text, "0  1  %.14g", count);
}
}  // namespace welcome

// ======================================== scr_map_side.lua x2 ========================================
namespace side {
static const int rows = 60, rows_zone = 20;
struct St {
  int capt; D max_m, min_m, max_m_1000, min_m_1000, dist_mode;
  double temp[60], time_counter, elev_last, elev_last2;
};
static St S[2] = {{0, D_taws_max_r, D_taws_min_r, D_taws_max_r_1000, D_taws_min_r_1000, D_simc_kontur_dist_mode_r, {}, 0, 0, 0},
                  {1, D_taws_max_l, D_taws_min_l, D_taws_max_l_1000, D_taws_min_l_1000, D_simc_kontur_dist_mode_l, {}, 0, 0, 0}};
static void init() {
  for (int k = 0; k < 2; k++) {
    St &s = S[k]; TawsSide &o = gTaws.side[k];
    for (int i = 0; i < rows; i++) { o.height[i] = -5000; s.temp[i] = -5000; }
    for (int i = 0; i < 40; i++) { o.zone[i] = 0; o.zone2[i] = 0; }
    s.time_counter = 0; s.elev_last = s.elev_last2 = s_elev.get();
    o.brightness = 0.8; o.distance = 10; o.vvi = 0; o.GS = get(D_nvu_diss_groundspeed); strcpy(o.range_text, " 20");
    o.screen_work = ((get(D_simc_kontur_left_taws) == 2 && s.capt == 1) || (get(D_simc_kontur_right_taws) == 2 && s.capt == 0)) &&
                    get(D_taws_disp_rdy) == 1 && get(D_taws_mode_set) != 5;
    o.env_work = o.screen_work && get(D_taws_rppz_fail) == 0;
  }
}
static void update(St &s, TawsSide &o, double passed) {
  o.screen_work = ((get(D_simc_kontur_left_taws) == 2 && s.capt == 1) || (get(D_simc_kontur_right_taws) == 2 && s.capt == 0)) &&
                  get(D_taws_disp_rdy) == 1 && get(D_taws_mode_set) != 5;
  o.env_work = o.screen_work && get(D_taws_rppz_fail) == 0;
  if (!o.screen_work) {
    o.brightness = 0; s.time_counter = 0;
    for (int i = 0; i < rows; i++) o.height[i] = -5000;
  } else o.brightness = s.capt == 0 ? get(D_simc_kontur_kntr_2_brt_sw) : get(D_simc_kontur_kntr_1_brt_sw);
  double dist = s.capt == 0 ? s_rng_r.get() : s_rng_l.get();
  static const double DIST[8] = {0, 8, 20, 40, 100, 200, 320, 640};
  static const char *const RT[8] = {"", "4", "10", "20", "50", "100", "160", "320"};
  static const char *const RT2[8] = {"", "2", "5", "10", "25", "50", "80", "160"};
  int di = (int)dist;
  if (dist == di && di >= 1 && di <= 7) { o.distance = DIST[di]; snprintf(o.range_text, sizeof o.range_text, "%s", RT[di]); }
  if (get(s.dist_mode) == 1) {
    o.distance = o.distance * (1 - 0.073);
    if (dist == di && di >= 1 && di <= 7) snprintf(o.range_text, sizeof o.range_text, "%s", RT2[di]);
  }
  for (int i = 0; i < rows; i++) { o.height[i] = s.temp[i]; s.temp[i] = -660 + (i + 1) * 1320.0 / 80; }
  double elev_now = s_elev.get();
  double gps_vvi = 0;
  if (passed != 0) gps_vvi = (elev_now - s.elev_last) / passed;
  s.elev_last = elev_now;
  if (o.screen_work && s.time_counter > 1) {
    double dir = (get(D_tks_kln_psi) + get(D_nvu_diss_slip_angle)) * M_PI / 180;
    double GS = get(D_nvu_diss_groundspeed) / 3.6;
    if (GS < 1) GS = 0;
    o.GS = GS;
    double dir_x = std::sin(dir), dir_z = -std::cos(dir);
    double acf_alt = s_elev.get();
    double height = o.distance * 1000;
    double prof_max = 0, prof_min = 9999;
    for (int row = 1; row <= rows; row++) {
      double alt;
      if (!probe(dir_x * height * row / rows, dir_z * height * row / rows, &alt)) break;   // goto error
      if (alt < prof_min) prof_min = alt;
      if (alt > prof_max) prof_max = alt;
      if (row == rows && prof_min == 9999) prof_min = prof_max;
      o.height[row - 1] = alt - acf_alt;
    }
    o.vvi = elev_now - s.elev_last2;
    s.elev_last2 = elev_now;
    double fp = get(D_taws_phase);
    double GSe = std::fmax(GS, 50);
    double hl = 30;
    if (fp == 2 && gps_vvi >= -2) hl = 215;
    else if (fp == 2 && gps_vvi < -2) hl = 150;
    else if (fp == 3 && gps_vvi >= -2) hl = 105;
    else if (fp == 3 && gps_vvi < -2) hl = 90;
    else if (fp == 4 && gps_vvi >= -2) hl = 50;
    else if (fp == 4 && gps_vvi < -2) hl = 30;
    double y0 = -hl, y1 = y0 + gps_vvi * 15 * 1.1, y2 = y1 + gps_vvi * 15, y3 = gps_vvi * 30;
    double y4 = y3 + GSe * 20 * std::sin(6 * M_PI / 180), y5 = y0 + gps_vvi * 35 * 1.1, y6 = gps_vvi * 45;
    double y7 = y6 + GSe * 15 * std::sin(6 * M_PI / 180);
    double x1 = GSe * 15, x3 = GSe * 30, x4 = GSe * 50, x5 = GSe * 35, x6 = GSe * 45, x7 = GSe * 60;
    for (int j = 1; j <= rows_zone; j++) {
      int a = 2 * (j - 1), b = 2 * (j - 1) + 1;
      o.zone[a] = 800.0 * (j - 1) / rows_zone; o.zone[b] = 0;
      o.zone2[a] = 800.0 * (j - 1) / rows_zone; o.zone2[b] = 0;
      double zx = dir_x * o.distance * 1000 * (j - 1) / rows_zone, zz = dir_z * o.distance * 1000 * (j - 1) / rows_zone;
      for (int row = 0; row <= rows; row++) {
        double dz = GSe * 60 * row / rows;
        double g, gnd_alt = -acf_alt;
        if (probe(zx + dir_x * dz, zz + dir_z * dz, &g)) gnd_alt = g;
        double za = -gnd_alt;
        if (dz < x1) za = line(dz, 0, y0, x1, y1) - gnd_alt;
        else if (dz < x3) za = line(dz, x1, y1, x3, y2) - gnd_alt;
        else if (dz < x4) za = line(dz, x3, y3, x4, y4) - gnd_alt;
        if (o.zone[b] < (-za) / 1000 * 600) o.zone[b] = (-za) / 1000 * 600;
        za = -gnd_alt;
        if (dz < x5) za = line(dz, 0, y0, x5, y5) - gnd_alt;
        else if (dz < x6) za = y5 - gnd_alt;
        else if (dz < x7) za = line(dz, x6, y6, x7, y7) - gnd_alt;
        if (o.zone2[b] < (-za) / 1000 * 600) o.zone2[b] = (-za) / 1000 * 600;
      }
      o.zone[b] = clampd(o.zone[b] - elev_now / 1000 * 600 + 300, -10, 610);
      o.zone2[b] = clampd(o.zone2[b] - elev_now / 1000 * 600 + 300, -10, 610);
    }
    s.time_counter = 0;
    double dm = b2i(get(s.dist_mode) == 1);
    double emax = prof_max * (1 + 2.28084 * dm), emin = std::fmax(0, prof_min * (1 + 2.28084 * dm));
    double mx1k = std::floor(emax * 0.001), mx100 = std::floor((emax - mx1k * 1000) * 0.2) * 5;
    double mn1k = std::floor(emin * 0.001), mn100 = std::floor((emin - mn1k * 1000) * 0.2) * 5;
    set(s.max_m_1000, mx1k); set(s.max_m, mx100); set(s.min_m_1000, mn1k); set(s.min_m, mn100);
  }
  s.time_counter += passed;
}
}  // namespace side

// ======================================== scr_test.lua ========================================
namespace test {
static double gs_msg_counter, sound_counter, time_counter;
static void init() { gs_msg_counter = 1; sound_counter = 1; time_counter = 0; gTaws.test_work = get(D_taws_mode_set) == 5; gTaws.test_brt = 0.8; gTaws.test_msg = "ТЕСТ - КОНТРОЛЬ"; }
static void update(double passed) {
  gTaws.test_work = get(D_taws_mode_set) == 5;
  double eng = get(D_simc_kontur_dist_mode_l);
  gTaws.test_msg = eng == 1 ? "SYSTEM  -  TEST" : "ТЕСТ - КОНТРОЛЬ";
  if (!gTaws.test_work) { gTaws.test_brt = 0; time_counter = 0; }
  else {
    gTaws.test_brt = get(D_rotary_srpbz_brightness);
    if (get(D_buttons_ovhd_egpws_control) == 0) {
      set(D_taws_taws_message, 0); set(D_sounds_taws_rus_phrase, 0); set(D_sounds_taws_eng_phrase, 0);
      set(D_taws_mode_set, 1); time_counter = 0;
    } else if (time_counter >= 0 && time_counter < 4) {
      set(D_taws_taws_message, 0); set(D_sounds_taws_rus_phrase, 0); set(D_sounds_taws_eng_phrase, 0);
    } else if (time_counter < 10) {
      set(D_taws_taws_message, 1);
      if (gs_msg_counter < 0) { set(D_sounds_taws_rus_phrase, 14 * (1 - eng)); set(D_sounds_taws_eng_phrase, 14 * eng); gs_msg_counter = 2; }
      else { set(D_sounds_taws_rus_phrase, 0); set(D_sounds_taws_eng_phrase, 0); }
      sound_counter = 0.2;
    } else {
      set(D_taws_taws_message, 0); set(D_sounds_taws_rus_phrase, 0); set(D_sounds_taws_eng_phrase, 0);
      set(D_taws_mode_set, 1);
    }
  }
  gs_msg_counter -= passed; sound_counter -= passed; time_counter += passed;
}
}  // namespace test

static void init() {
  d_voice_lang = (D)dyn("tu154b2/custom/lang/voice_lang", 'i');
  panel::init(); logic::init(); warn::init(); sound::init(); welcome::init(); side::init(); test::init();
}
static void update() {
  double passed = get(D_time_frame_time);
  panel::update(passed);
  logic::update(passed);
  warn::update();
  sound::update();
  welcome::update(passed);
  side::update(side::S[0], gTaws.side[0], passed);
  side::update(side::S[1], gTaws.side[1], passed);
  test::update(passed);
}

}  // namespace taws
}  // namespace avx
}  // namespace t154

T154_SYSTEM(taws, ::t154::avx::ORD_TAWS, ::t154::avx::taws::init, ::t154::avx::taws::update)
