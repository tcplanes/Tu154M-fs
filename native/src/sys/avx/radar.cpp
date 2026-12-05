// Tu-154M native, AVX: ports of xp154 main_panel/radar/radar.lua (GROZA radar logic), main_panel/radar_kontur.lua
// (Kontur MFI weather radar control), main_panel/wxr_kav.lua (colour WX radar of the GTN750+KAV layout, update part;
// its tu154b2/custom/wxr/* commands are CLICKS) and main_panel/radar_test.lua (test pattern visibility).
// The radar picture itself is the X-Plane EFIS weather radar in xp154: the sim/cockpit2/EFIS/EFIS_weather_* datarefs
// written here are the radar control inputs; MSFS weather returns / sweep come from CORE (requests_CORE_AVX.md AVX-5).
// radar.lua's RADAR.png palette copy (radar_kontur.lua sync_radar_palette) is an X-Plane file trick: not ported (GFX
// owns the colours).
#include "avx.h"
#include "avx_screens.h"
#include "avx_sound.h"

namespace t154 {
namespace avx {

static RadarScreen gR;
const RadarScreen &radar_screen() { return gR; }

namespace radar {
static const SimRef s_n1[3] = {{"sim/flightmodel/engine/ENGN_N1_", 0}, {"sim/flightmodel/engine/ENGN_N1_", 1}, {"sim/flightmodel/engine/ENGN_N1_", 2}};
static const SimRef s_map_mode{"sim/cockpit2/EFIS/map_mode", -1}, s_map_hsi{"sim/cockpit2/EFIS/map_mode_is_HSI", -1},
    s_map_range{"sim/cockpit/switches/EFIS_map_range_selector", -1}, s_wxr_mode{"sim/cockpit2/EFIS/EFIS_weather_mode", -1},
    s_wx_on{"sim/cockpit2/EFIS/EFIS_weather_on", -1}, s_tcas_on{"sim/cockpit2/EFIS/EFIS_tcas_on", -1},
    s_apt_on{"sim/cockpit2/EFIS/EFIS_airport_on", -1}, s_vor_on{"sim/cockpit2/EFIS/EFIS_vor_on", -1},
    s_ndb_on{"sim/cockpit2/EFIS/EFIS_ndb_on", -1}, s_wx_alpha{"sim/cockpit/switches/EFIS_weather_alpha", -1},
    s_fix_on{"sim/cockpit2/EFIS/EFIS_fix_on", -1}, s_page{"sim/cockpit2/EFIS/EFIS_page", 0},
    s_sweep{"sim/cockpit2/EFIS/EFIS_weather_sweep", -1}, s_sweep_spd{"sim/cockpit2/EFIS/EFIS_weather_sweeps_per_sec", -1},
    s_sec_az{"sim/cockpit2/EFIS/EFIS_weather_sector_brg", -1}, s_sec_width{"sim/cockpit2/EFIS/EFIS_weather_sector_width", -1},
    s_drift{"sim/flightmodel2/position/drift_angle", -1}, s_gs{"sim/flightmodel/position/groundspeed", -1},
    s_elev{"sim/cockpit2/EFIS/EFIS_weather_tilt", -1}, s_gain{"sim/cockpit2/EFIS/EFIS_weather_gain", -1},
    s_oat{"sim/weather/aircraft/temperature_ambient_deg_c", -1};
static const double panel_x = -0.02691454, dist_gain = 5;
static double panel_z, sweep_dir, tme, start_timer, power_sw_last, mode_sw_last, range_last, sweep_prev, az_sw_last;
static double brg_set, wx_gain, wx_tilt, wx_mode, wx_az, wx_speed, wx_sect, range;
static bool notLoaded;
static double drift_timer;   // xp154 global (written, never read)

static void zero4(double *a) { for (int i = 0; i < 4; i++) a[i] = 0; }
static void zero203(double *a) { for (int i = 0; i < 203; i++) a[i] = 0; }
// marks arc[ind] (+2 behind the beam) for one range set: Lua 1-based indices -> [i-1]
static void mark(double *a, int ind, double v) {
  a[ind - 1] = v;
  if (sweep_dir == -1 && ind < 202) { a[ind] = v; a[ind + 1] = v; }
  else if (sweep_dir == 1 && ind > 2) { a[ind - 2] = v; a[ind - 3] = v; }
}
// rising / falling edges of a 203-entry 0/1 array -> start / end angle tables (Lua arc_count overflow writes
// past [4] are dropped: a Lua table would grow, the draw only reads 1..4)
static void edges(const double *a, double *s, double *e) {
  int c1 = 1, c2 = 1;
  zero4(s); zero4(e);
  if (a[0] == 1) { s[0] = 1; c1 = 2; }
  for (int i = 2; i <= 203; i++) {
    if (a[i - 1] > a[i - 2]) { if (c1 <= 4) s[c1 - 1] = i; c1++; }
    else if (a[i - 1] < a[i - 2]) { if (c2 <= 4) e[c2 - 1] = i; c2++; }
  }
  if (a[202] == 1 && c2 <= 4) e[c2 - 1] = 203;
}
static void click(int L, int Rr) { snd_panned_click(L, Rr, panel_x, panel_z, dist_gain); }

static void init() {
  RadarScreen &R = gR;
  for (int i = 0; i < 203; i++) { R.arc[i] = R.range_med[i] = R.range_near[i] = R.range_far[i] = 0; R.mask_arr[i] = 1; }
  zero4(R.arc_ang); zero4(R.arc_ang2); zero4(R.ang_med); zero4(R.ang_med2); zero4(R.ang_near); zero4(R.ang_near2); zero4(R.ang_far); zero4(R.ang_far2);
  panel_z = -22.983395; R.sweep = 0; sweep_dir = 0; R.flicker = 0; tme = 0; R.blanking_timer = 0;
  notLoaded = true; start_timer = 0;
  R.mode = 0; R.power_counter = 0; R.power = false; R.brightness = 1; R.sign_brt = 1; R.contrast = 1;
  range = s_map_range.get();
  power_sw_last = 0; mode_sw_last = 0; range_last = 2; sweep_prev = 0; az_sw_last = 0; R.drift_fade_tmr = 0; R.mode_timer = 0;
  brg_set = 0; wx_gain = 1; wx_tilt = 0; wx_mode = 0; wx_az = 0; wx_speed = 0; wx_sect = 101;
  R.brg = 0;   // xp154 global brg starts nil (mode 4 before any other mode errors in Lua); 0 here
  drift_timer = 0;
  snd_register(SND_RLS_ROT_L, "Custom Sounds/plastic_switch_L.wav"); snd_register(SND_RLS_ROT_R, "Custom Sounds/plastic_switch_R.wav");
  snd_register(SND_RLS_BTN_L, "Custom Sounds/plastic_btn_L.wav"); snd_register(SND_RLS_BTN_R, "Custom Sounds/plastic_btn_R.wav");
}

// AVX-5 (CORE 02/12: emulate the sweep in AVX): X-Plane's beam runs side to side over sector_brg +- width / 2, one pass
// per 1 / sweeps_per_sec s, while the weather radar mode is on
static void sweep_emulate(double passed) {
  static double emu_dir = 1;
  double w = s_sec_width.get(), c = s_sec_az.get(), sps = s_sweep_spd.get(), sw = s_sweep.get();
  if (!(w > 0 && sps > 0 && s_wxr_mode.get() > 0)) return;
  double lo = c - w / 2, hi = c + w / 2;
  sw += emu_dir * w * sps * passed;
  if (sw >= hi) { sw = hi; emu_dir = -1; } else if (sw <= lo) { sw = lo; emu_dir = 1; }
  s_sweep.set(sw);
}

static void update() {
  RadarScreen &R = gR;
  bool kav = get(D_anim_kav_mode) == 1;
  double passed = get(D_time_frame_time);
  sweep_emulate(passed);   // every layout (GROZA / Kontur / KAV): the X-Plane beam the radar modules read
  if (get(D_b2_kontur_on) != 0) { R.blanking_timer = 10; return; }
  start_timer += passed;
  if (notLoaded && start_timer > 0.3) {
    if (s_n1[0].get() < 5 && s_n1[1].get() < 5 && s_n1[2].get() < 5) { set(D_switchers_console_rls_on, 0); set(D_switchers_console_rls_distance, 4); }
    notLoaded = false;
  }
  panel_z = get(D_simc_b2_groza_ext) == 1 ? -22.75 : -23;
  double power_switch = get(D_switchers_console_rls_on);
  if (power_switch != power_sw_last) click(SND_RLS_BTN_L, SND_RLS_BTN_R);
  power_sw_last = power_switch;
  double mode = get(D_switchers_console_rls_mode);
  R.mode = (int)mode;
  if (mode != mode_sw_last) click(SND_RLS_ROT_L, SND_RLS_ROT_R);
  range = s_map_range.get();
  if (range != range_last) click(SND_RLS_ROT_L, SND_RLS_ROT_R);
  range_last = range;
  double az_switch = get(D_switchers_console_rls_left) + get(D_switchers_console_rls_right);
  if (az_switch != az_sw_last) click(SND_RLS_BTN_L, SND_RLS_BTN_R);
  az_sw_last = az_switch;
  s_map_mode.set(2); s_map_hsi.set(0); s_page.set(0); s_wx_on.set(1); s_tcas_on.set(0);
  s_apt_on.set(0); s_vor_on.set(0); s_ndb_on.set(0); s_fix_on.set(0);
  if (!kav) s_map_range.set(get(D_switchers_console_rls_distance));
  bool power_el = get(D_elec_bus27_volt_right) > 13 && (get(D_elec_bus36_volt_pts250_1) > 30 || get(D_elec_bus115_3_volt) > 100);
  if (power_switch == 1 && mode == 0 && power_el && R.power_counter < 190) R.power_counter += passed * (0.005 * s_oat.get() + 1.3);
  else if ((power_switch == 0 || !power_el) && R.power_counter > 180) R.power_counter = 180;
  else if ((power_switch == 0 || !power_el) && R.power_counter > 0) R.power_counter -= passed;
  R.power = R.power_counter > 180;
  if (mode_sw_last != mode && (mode_sw_last == 0 || mode_sw_last == 4)) R.mode_timer = 0;
  else if (R.mode_timer < 2) R.mode_timer += passed;
  R.sweep = s_sweep.get();
  double sweep = R.sweep;
  double xmt_work = b2i(get(D_failures_radar_fail) == 0 || get(D_simc_switchers_ovhd_groza_1) > 0);
  double contr = 0.1 + 0.9 * get(D_switchers_console_rls_contr);
  wx_tilt = get(D_switchers_console_rls_tilt) - 40 * b2i(mode == 1 || mode == 4);
  if (mode == 0 || !R.power) {
    wx_mode = 0; wx_gain = 0;
    if (R.blanking_timer < 10) R.blanking_timer += passed;
    wx_speed = 0.01;
  } else if (mode == 1) {
    wx_az = 0; wx_speed = 2.0 / 3; wx_mode = 4 * xmt_work; wx_sect = 104; R.brg = sweep; wx_gain = contr; drift_timer = 0; R.blanking_timer = 0;
  } else if (mode == 2) {
    wx_az = 0; wx_mode = 2 * xmt_work; wx_gain = 1; wx_speed = 2.0 / 3; R.brg = sweep; wx_sect = 104; drift_timer = 0; R.blanking_timer = 0;
  } else if (mode == 3) {
    wx_az = 0; wx_mode = 3 * xmt_work; wx_gain = 1.5; wx_speed = 2.0 / 3; wx_sect = 104; R.brg = sweep; drift_timer = 0; R.blanking_timer = 0;
  } else if (mode == 4) {
    double kn = get(D_switchers_console_rls_contr);
    if (get(D_switchers_console_rls_left) > 0 && R.brg > -110 && brg_set == 0) { R.brg -= passed * (kn * 65 + 5); brg_set = 1; }
    else if (get(D_switchers_console_rls_right) > 0 && R.brg < 110 && brg_set == 0) { R.brg += passed * (kn * 65 + 5); brg_set = 1; }
    else brg_set = 0;
    wx_mode = 4 * xmt_work; wx_gain = 2;
    tme += passed;
    R.blanking_timer = 0;
    double beam_az = R.brg;
    double gsp = s_gs.get() * 3.6;
    double drift = std::fabs(s_drift.get() + beam_az);
    double w = -2.88107401687228928009e-05 * gsp + 1.36596200174569151753e-02 * drift + 4.13359866935963243817e-03 * gsp * drift -
               1.01398890820302947408e-04 * drift * drift;
    double w_dec = w - std::floor(w);
    w = std::floor(w);
    if (w_dec >= 0.5) w += 0.5;
    w = std::fmin(w, 12);
    R.flicker = std::fmin(2, 1 + 1 * std::cos(2 * M_PI * w * tme) + std::fmax(0, 1 - w / 5)) / 2;
    if (R.drift_fade_tmr < 1) { R.drift_fade_tmr += passed / 4; wx_speed = 0.01; }
    else {
      if (R.drift_fade_tmr < 2) {
        zero203(R.range_med); zero4(R.ang_med); zero4(R.ang_med2); zero203(R.range_far); zero4(R.ang_far); zero4(R.ang_far2);
        zero203(R.range_near); zero4(R.ang_near); zero4(R.ang_near2);
        R.drift_fade_tmr = 2;
      }
      wx_az = beam_az; wx_sect = 1; wx_speed = 1;
    }
  }
  int ind_arc = (int)std::floor(101 + sweep) + 1;
  if (ind_arc < 1) ind_arc = 1; else if (ind_arc > 203) ind_arc = 203;   // Lua: out-of-range keys are ignored by the draw
  mark(R.arc, ind_arc, b2i(range == 6));
  if (R.blanking_timer == 0 && mode < 4) {
    edges(R.arc, R.arc_ang, R.arc_ang2);
    mark(R.range_med, ind_arc, b2i(range > 2 && range < 6 && R.mode_timer > 0.05 && mode > 0));
    edges(R.range_med, R.ang_med, R.ang_med2);
    mark(R.range_near, ind_arc, b2i(range == 2 && R.mode_timer > 0.05 && mode > 0));
    edges(R.range_near, R.ang_near, R.ang_near2);
    mark(R.range_far, ind_arc, b2i(range == 6 && R.mode_timer > 0.05 && mode > 0));
    edges(R.range_far, R.ang_far, R.ang_far2);
  }
  if (R.blanking_timer > 10 || !R.power) {
    for (int i = 0; i < 203; i++) R.mask_arr[i] = 1;
    zero203(R.range_med); zero4(R.ang_med); zero4(R.ang_med2); zero203(R.range_far); zero4(R.ang_far); zero4(R.ang_far2);
    zero203(R.range_near); zero4(R.ang_near); zero4(R.ang_near2);
  } else {
    for (int i = 0; i < 203; i++) R.mask_arr[i] = std::fmin(1, R.mask_arr[i] + passed * 0.125);
    int ia = mode == 4 ? 102 - (int)std::floor(R.brg) : 102 - (int)std::floor(sweep);
    if (mode > 0 && ia >= 1 && ia <= 203) mark(R.mask_arr, ia, 0);
  }
  if (mode != 4) R.drift_fade_tmr = 0;
  if (sweep < sweep_prev) sweep_dir = -1; else if (sweep > sweep_prev) sweep_dir = 1;
  sweep_prev = sweep;
  R.sweep_dir = (int)sweep_dir;
  mode_sw_last = mode;
  R.brightness = R.power ? get(D_switchers_console_rls_brt) : 0;
  R.contrast = get(D_switchers_console_rls_contr);
  R.sign_brt = get(D_switchers_console_rls_signs);
  if (R.power) { set(D_lights_small_rls_ready, b2i(mode == 0)); set(D_lights_small_rls_weather, b2i(mode > 0)); }
  else { set(D_lights_small_rls_ready, 0); set(D_lights_small_rls_weather, 0); }
  bool MASTER = get(D_tu154b2_crew_ismaster) != 1;
  if (MASTER && !kav) {
    s_sec_width.set(wx_sect); s_sec_az.set(wx_az); s_elev.set(wx_tilt); s_gain.set(wx_gain); s_wxr_mode.set(wx_mode); s_sweep_spd.set(wx_speed);
  }
  s_wx_alpha.set(1);
  set(D_radio_radar_cc, b2i(power_el) * power_switch);
}
}  // namespace radar

// ======================================== radar_kontur.lua ========================================
namespace kontur {
static const SimRef s_elev{"sim/cockpit2/EFIS/EFIS_weather_tilt", -1}, s_elev_fo{"sim/cockpit2/EFIS/EFIS_weather_tilt_copilot", -1},
    s_elev_set{"sim/cockpit2/EFIS/EFIS_weather_tilt_antenna", -1}, s_gain{"sim/cockpit2/EFIS/EFIS_weather_gain", -1},
    s_gain_fo{"sim/cockpit2/EFIS/EFIS_weather_gain_copilot", -1}, s_wxr_mode{"sim/cockpit2/EFIS/EFIS_weather_mode", -1},
    s_wxr_mode_fo{"sim/cockpit2/EFIS/EFIS_weather_mode_copilot", -1}, s_auto_tilt{"sim/cockpit2/EFIS/EFIS_weather_auto_tilt", -1},
    s_auto_tilt_fo{"sim/cockpit2/EFIS/EFIS_weather_auto_tilt_copilot", -1}, s_az_lim{"sim/cockpit2/EFIS/EFIS_weather_antenna_limit", -1},
    s_gcs{"sim/cockpit2/EFIS/EFIS_weather_gcs", -1}, s_gcs_fo{"sim/cockpit2/EFIS/EFIS_weather_gcs_copilot", -1},
    s_sweep{"sim/cockpit2/EFIS/EFIS_weather_sweeps_per_sec", -1}, s_sec_width{"sim/cockpit2/EFIS/EFIS_weather_sector_width", -1},
    s_stab{"sim/cockpit2/EFIS/EFIS_weather_stab", -1}, s_pkp_fail{"sim/operation/failures/rel_ss_ahz", -1},
    s_az{"sim/cockpit2/EFIS/EFIS_weather_sector_brg", -1}, s_wx_alpha{"sim/cockpit2/EFIS/EFIS_weather_alpha", -1},
    s_wx_alpha_fo{"sim/cockpit2/EFIS/EFIS_weather_alpha_copilot", -1}, s_disp_brt{"sim/cockpit2/switches/instrument_brightness_ratio", 0};
static const SimRef s_range[7] = {{"sim/cockpit2/EFIS/map_range_steps", 1}, {"sim/cockpit2/EFIS/map_range_steps", 2},
                                  {"sim/cockpit2/EFIS/map_range_steps", 3}, {"sim/cockpit2/EFIS/map_range_steps", 4},
                                  {"sim/cockpit2/EFIS/map_range_steps", 5}, {"sim/cockpit2/EFIS/map_range_steps", 6},
                                  {"sim/cockpit2/EFIS/map_range_steps", 7}};
static double knob_1_prev, knob_2_prev, button_timer, button_timer2, button_block_timer, button_block_timer2;
static double wx_gain, wx_tilt, wx_mode, wx_autotilt, test_run, wx_side_prev, wx_alph;
// xp154: button_timer = 0 is set before the "< 3" test, so every release (with the block timer down) arms auto tilt
static void btn_l(Phase ph, void *) {
  if (ph == CONTINUE) button_timer += get(D_time_frame_time);
  else if (ph == END && get(D_simc_kontur_wx_side) == 0) { button_timer = 0; if (button_timer < 3 && button_block_timer <= 0) wx_autotilt = 1; }
}
static void btn_r(Phase ph, void *) {
  if (ph == CONTINUE) button_timer2 += get(D_time_frame_time);
  else if (ph == END && get(D_simc_kontur_wx_side) == 1) { button_timer2 = 0; if (button_timer2 < 3 && button_block_timer2 <= 0) wx_autotilt = 1; }
}
static void init() {
  knob_1_prev = knob_2_prev = button_timer = button_timer2 = button_block_timer = button_block_timer2 = 0;
  wx_gain = 1; wx_tilt = 0; wx_mode = 0; wx_autotilt = 0; test_run = 0; wx_side_prev = 0; wx_alph = 1;
  on_command_name("kontur/info_btn_l", btn_l);
  on_command_name("kontur/info_btn_r", btn_r);
}
static void update() {
  double tilt = s_elev_set.get(), passed = get(D_time_frame_time);
  double gn = get(D_simc_kontur_rru_l), el_knob = get(D_simc_kontur_info_knob2_l);
  double wx_ctr = get(D_simc_kontur_wx_side), menu = get(D_simc_kontur_left_nav_menu), mfi_mode = get(D_simc_kontur_left_wx);
  if (wx_ctr == 1) { gn = get(D_simc_kontur_rru_r); el_knob = get(D_simc_kontur_info_knob2_r); menu = get(D_simc_kontur_right_nav_menu); mfi_mode = get(D_simc_kontur_right_wx); }
  if (wx_ctr != wx_side_prev) knob_2_prev = el_knob;
  double rms = get(D_radar_mode_set);
  if (get(D_b2_kontur_on) == 1) {
    if (mfi_mode > 0 && menu == 0) {
      if (knob_2_prev > el_knob && tilt <= 14.75) {
        if (std::fmod(tilt, 0.25) > 0) tilt = std::floor(tilt / 0.25) * 0.25;
        wx_autotilt = 0; wx_tilt = tilt + 0.25;
      } else if (knob_2_prev < el_knob && tilt >= -14.75) {
        if (std::fmod(tilt, 0.25) > 0) tilt = std::floor(tilt / 0.25) * 0.25;
        wx_autotilt = 0; wx_tilt = tilt - 0.25;
      }
    }
    if (menu > 0 && button_block_timer < 1 && wx_ctr == 0) button_block_timer += passed;
    else if (menu == 0 && button_block_timer > 0) button_block_timer -= passed;
    if (menu > 0 && button_block_timer2 < 1 && wx_ctr == 1) button_block_timer2 += passed;
    else if (menu == 0 && button_block_timer2 > 0) button_block_timer2 -= passed;
    if (wx_mode == 4) wx_gain = gn == 0 ? 1 : gn * 2;
    else wx_gain = 1;
    if (get(D_simc_kontur_weather_sys) == 0 || get(D_elec_bus36_volt_left) < 30) { wx_mode = 0; wx_tilt = 0; test_run = 0; }
    else {
      double test = get(D_simc_kontur_left_wx_test);
      if (test != -1) {
        wx_mode = 0; wx_alph = 0;
        if (test == 1) { wx_autotilt = 0; wx_tilt = 15; test_run = 1; }
      } else {
        if (test_run == 1) { wx_autotilt = 1; test_run = 0; }
        if (rms == 2) { wx_mode = 0; wx_alph = 0; }
        else if (rms == 3) { wx_mode = 2; wx_alph = 1; }
        else if (rms == 4) { wx_mode = 4; wx_alph = 1; }
      }
    }
    s_gcs.set(1); s_gcs_fo.set(1); s_az_lim.set(60);
    knob_1_prev = get(D_simc_kontur_info_knob1_l);
    knob_2_prev = get(D_simc_kontur_info_knob2_l);
    if (wx_ctr == 1) knob_2_prev = get(D_simc_kontur_info_knob2_r);
    wx_side_prev = wx_ctr;
    s_sweep.set(2.0 / 3); s_sec_width.set(60); s_az.set(0);
    double dm = (1 - 0.073 * get(D_simc_kontur_dist_mode_l)) * 1.13;
    static const double RG[7] = {4, 10, 20, 50, 100, 160, 320};
    for (int i = 0; i < 7; i++) s_range[i].set(RG[i] * dm);
    if (get(D_tu154b2_crew_ismaster) != 1) {
      s_elev.set(wx_tilt); s_elev_fo.set(wx_tilt); s_gain.set(wx_gain); s_gain_fo.set(wx_gain);
      s_wxr_mode.set(wx_mode); s_wxr_mode_fo.set(wx_mode); s_auto_tilt.set(wx_autotilt); s_auto_tilt_fo.set(wx_autotilt);
      if (get(D_simc_switchers_ovhd_groza_2) + get(D_b2_kontur_on) > 0 && get(D_switchers_ovhd_pkp_left_on) > 0 && get(D_elec_bus36_volt_left) > 30 &&
          s_pkp_fail.get() == 0)
        s_stab.set(1);
      else s_stab.set(0);
    } else {
      s_elev_fo.set(s_elev.get()); s_gain_fo.set(s_gain.get()); s_wxr_mode_fo.set(s_wxr_mode.get()); s_auto_tilt_fo.set(s_auto_tilt.get());
    }
    s_wx_alpha.set(get(D_simc_kontur_left_taws) > 0 ? 1 : wx_alph);
    s_wx_alpha_fo.set(get(D_simc_kontur_right_taws) > 0 ? 1 : wx_alph);
  } else {
    s_az_lim.set(104); s_gcs.set(0); s_auto_tilt.set(0); s_gcs_fo.set(0); s_auto_tilt_fo.set(0);
    s_range[1].set(30 * 0.688); s_range[2].set(50 * 0.688); s_range[3].set(125 * 0.688); s_range[4].set(250 * 0.688); s_range[5].set(375 * 0.688);
    s_disp_brt.set(1); s_wx_alpha.set(1);
  }
  (void)knob_1_prev;
}
}  // namespace kontur

// ======================================== wxr_kav.lua (update part) ========================================
namespace wxr {
static const SimRef s_mode{"sim/cockpit2/EFIS/EFIS_weather_mode", -1}, s_on{"sim/cockpit2/EFIS/EFIS_weather_on", -1},
    s_tilt{"sim/cockpit2/EFIS/EFIS_weather_tilt", -1}, s_auto_tilt{"sim/cockpit2/EFIS/EFIS_weather_auto_tilt", -1},
    s_gain{"sim/cockpit2/EFIS/EFIS_weather_gain", -1}, s_sec_brg{"sim/cockpit2/EFIS/EFIS_weather_sector_brg", -1},
    s_sec_width{"sim/cockpit2/EFIS/EFIS_weather_sector_width", -1}, s_ant_limit{"sim/cockpit2/EFIS/EFIS_weather_antenna_limit", -1},
    s_sweeps{"sim/cockpit2/EFIS/EFIS_weather_sweeps_per_sec", -1}, s_stab{"sim/cockpit2/EFIS/EFIS_weather_stab", -1},
    s_gcs{"sim/cockpit2/EFIS/EFIS_weather_gcs", -1}, s_range{"sim/cockpit/switches/EFIS_map_range_selector", -1};
static const double RANGES[6] = {10, 20, 40, 80, 160, 320};
static const int XP_MODE[6] = {0, 0, 1, 2, 3, 4};
static void init() { gR.kav_warm = 0; gR.kav_mode = 0; gR.kav_on = false; gR.kav_xpr = 2; gR.kav_rng = 40; gR.kav_reff = 250; }
static void update() {
  RadarScreen &R = gR;
  const int m = 0;   // model(): only model 0 now
  if (get(D_wxr_model) != m && get(D_tu154b2_crew_ismaster) != 1) set(D_wxr_model, m);
  if (get(D_anim_kav_mode) != 1) { R.kav_warm = 0; set(D_wxr_lit, 0); return; }
  int mode = (int)get(D_wxr_mode);
  int xpr = (int)get(D_wxr_range);
  double rng = (xpr >= 0 && xpr <= 5) ? RANGES[xpr] : 0;   // Lua RANGES[xpr + 1] (nil past the table)
  R.kav_mode = mode; R.kav_xpr = xpr; R.kav_rng = rng; R.kav_reff = 250;
  bool powered = get(D_elec_bus27_volt_right) > 13 && (get(D_b2_kontur_on) == 1 || get(D_simc_switchers_ovhd_groza_2) > 0.5);
  bool on = powered && mode > 0;
  R.kav_on = on;
  set(D_wxr_lit, on ? get(D_lights_left_panel_int) : 0);
  if (on) R.kav_warm = std::fmin(R.kav_warm + get(D_time_frame_time), 30); else R.kav_warm = 0;
  int xp = 0;
  if (on && R.kav_warm > 3 && mode >= 0 && mode <= 5) xp = XP_MODE[mode];
  if (get(D_tu154b2_crew_ismaster) != 1) {
    s_on.set(1); s_mode.set(xp); s_sec_brg.set(0); s_sec_width.set(60); s_ant_limit.set(60); s_sweeps.set(0.5); s_auto_tilt.set(0);
    s_tilt.set(get(D_wxr_tilt)); s_gain.set(get(D_wxr_gain)); s_stab.set(get(D_wxr_stab)); s_gcs.set(0); s_range.set(xpr);
  }
}
}  // namespace wxr

// ======================================== radar_test.lua (visibility) ========================================
namespace rtest {
static const SimRef s_wx_mode{"sim/cockpit2/EFIS/EFIS_weather_mode", -1};
static void init() { gR.test_visible[0] = gR.test_visible[1] = false; }
static void update() {
  bool base = s_wx_mode.get() == 0 && get(D_simc_kontur_weather_lit) > 0;
  gR.test_visible[0] = base && (get(D_simc_kontur_left_wx) > 0 || get(D_simc_kontur_left_wx_aux) > 0);
  gR.test_visible[1] = base && (get(D_simc_kontur_right_wx) > 0 || get(D_simc_kontur_right_wx_aux) > 0);
}
}  // namespace rtest

}  // namespace avx
}  // namespace t154

// one TU: registration order radar, radar_kontur, wxr_kav = main_panel.lua order
T154_SYSTEM(radar, ::t154::avx::ORD_RADAR, ::t154::avx::radar::init, ::t154::avx::radar::update)
T154_SYSTEM(radar_kontur, ::t154::avx::ORD_RADAR, ::t154::avx::kontur::init, ::t154::avx::kontur::update)
T154_SYSTEM(wxr_kav, ::t154::avx::ORD_RADAR, ::t154::avx::wxr::init, ::t154::avx::wxr::update)
T154_SYSTEM(radar_test, ::t154::avx::ORD_RADAR_TEST, ::t154::avx::rtest::init, ::t154::avx::rtest::update)
