// Tu-154M native, AVX: port of xp154 Custom Module/main_panel/tcas/ (component `tcas` of main_panel):
//   tcas_panel.lua  power-on reset, ident, rotary wraps, test timeout, panel / RA voice sounds, traffic_det
//   so72_panel.lua  SO-72 transponder (code buttons, ident, self test lamps, co72_mode)
//   tcas_logic.lua  TCAS mode / XPDR mode, fail flags, target table (refresh_data + coor_calc: mark_calc and
//                   tcas_ra_calc are commented out in xp154), range buttons, screen text mode state machine
//   tcas_gau.lua x2 VSI/TCAS gauges (left side 1, right side 2): VVI needle, power, FL text
// Update order = tcas.lua components order (tcas_panel, so72_panel, tcas_logic, tcas_gau L, tcas_gau R).
// Traffic: sim/cockpit2/tcas/targets/* are CORE sim fns (tcas_x ...), MSFS traffic -> requests_CORE_AVX.md AVX-1.
// Drawing (tcas_draw, gauge textures) = GFX from avx_screens.h TcasScreen.
#include "avx.h"
#include "../../core/sc_hooks.h"
#include "avx_screens.h"
#include "avx_sound.h"
#include <cstdio>
#include <cstring>

namespace t154 {
namespace avx {

static TcasScreen gTcas;
const TcasScreen &tcas_screen() { return gTcas; }

namespace tcas {

// Lua tostring() of a number (LuaJIT: "%.14g")
static void luanum(char *b, size_t n, double v) { snprintf(b, n, "%.14g", v); }

static const SimRef s_xpdr_code{"sim/cockpit/radios/transponder_code", -1};
static const SimRef s_xpdr_mode{"sim/cockpit/radios/transponder_mode", -1};
static const SimRef s_xpdr_fail{"sim/operation/failures/rel_xpndr", -1};
static const SimRef s_pkp_fail{"sim/operation/failures/rel_cop_ahz", -1};
static const SimRef s_tcas_filter{"sim/cockpit2/radios/actuators/tcas_filter", -1};
static const SimRef s_alt_src{"sim/cockpit2/radios/actuators/tcas_sys_select", -1};
static const SimRef s_pos_x{"sim/flightmodel/position/local_x", -1};
static const SimRef s_pos_z{"sim/flightmodel/position/local_z", -1};
static const SimRef s_psi{"sim/flightmodel/position/psi", -1};
static const SimRef s_tcas_msg{"sim/cockpit2/tcas/indicators/tcas_message", -1};
static const SimRef s_n1[3] = {{"sim/flightmodel/engine/ENGN_N1_", 0}, {"sim/flightmodel/engine/ENGN_N1_", 1}, {"sim/flightmodel/engine/ENGN_N1_", 2}};
static const SimRef s_peZ{"sim/aircraft/view/acf_peZ", -1};
static const SimRef s_peX{"sim/aircraft/view/acf_peX", -1};
static const SimRef s_head{"sim/graphics/view/pilots_head_psi", -1};
static const SimRef s_static_fail{"sim/operation/failures/rel_static", -1};
static const SimRef s_press_alt{"sim/flightmodel2/position/pressure_altitude", -1};
static const char *const IDENT = "sim/transponder/transponder_ident";
static const char *const TGT[6] = {"sim/cockpit2/tcas/targets/position/x", "sim/cockpit2/tcas/targets/position/y",
                                   "sim/cockpit2/tcas/targets/position/z", "sim/cockpit2/tcas/targets/threat",
                                   "sim/cockpit2/tcas/targets/position/vertical_speed", "sim/cockpit2/tcas/targets/position/ele"};
static D d_vh_eff, d_crew_active, d_tu154sc_active;

static void command_once(const char *c) { run_sim_command(c, BEGIN); run_sim_command(c, END); }

// ======================================== tcas_panel.lua ========================================
namespace panel {
static const double panel_x = 0.15668914, panel_z = -22.983282, dist_gain = 5;
static bool notLoaded; static double start_timer, mode_timer;
static double sw_prev, changes_rot_prev, changes_but_prev, tss_rot_prev; static bool but_prev_nil;
static double text_last, scale_last;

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
static void pan_play(int sl, int sr, double k) {
  double z_pos = s_peZ.get() - 0.6142, x_pos = s_peX.get(), hdg = s_head.get();
  double gl, gr;
  inn_balance(panel_x, panel_z, x_pos, z_pos, hdg, gl, gr);
  gl *= k; gr *= k;
  double dist = 1;
  if (z_pos - panel_z != 0) dist = std::fmin(1, 1 / std::sqrt(std::pow(z_pos - panel_z, 2) + std::pow(x_pos - panel_x, 2)) / dist_gain);
  snd_gain(sl, gl * dist); snd_gain(sr, gr * dist);
  snd_play(sl); snd_play(sr);
}
static void init() {
  notLoaded = true; start_timer = 0; mode_timer = 0;
  sw_prev = 0; changes_rot_prev = 0; changes_but_prev = 0; but_prev_nil = true; tss_rot_prev = 0;
  text_last = get(D_tcas_screen_mode); scale_last = 0;
  static const struct { int id; const char *f; } R[] = {
      {SND_TCAS_SW_L, "Custom Sounds/metal_switch_L.wav"}, {SND_TCAS_SW_R, "Custom Sounds/metal_switch_R.wav"},
      {SND_TCAS_ROT_L, "Custom Sounds/TCAS_rot_L.wav"}, {SND_TCAS_ROT_R, "Custom Sounds/TCAS_rot_R.wav"},
      {SND_TCAS_BTN_L, "Custom Sounds/TCAS_release_L.wav"}, {SND_TCAS_BTN_R, "Custom Sounds/TCAS_release_R.wav"},
      {SND_TSS_ROT_L, "Custom Sounds/tss_rot_L.wav"}, {SND_TSS_ROT_R, "Custom Sounds/tss_rot_R.wav"},
      {SND_TCAS_ADJUST_VS, "Custom Sounds/tcas/ajust_v_speed.wav"}, {SND_TCAS_CLEAR, "Custom Sounds/tcas/clear_conflict.wav"},
      {SND_TCAS_CLIMB, "Custom Sounds/tcas/climb.wav"}, {SND_TCAS_CLIMB_NOW, "Custom Sounds/tcas/climb_now.wav"},
      {SND_TCAS_CLIMB_CROSS, "Custom Sounds/tcas/climb_crossing.wav"}, {SND_TCAS_DESCEND, "Custom Sounds/tcas/descend.wav"},
      {SND_TCAS_DESCEND_CROSS, "Custom Sounds/tcas/descend_crossing.wav"}, {SND_TCAS_DESCEND_NOW, "Custom Sounds/tcas/descend_now.wav"},
      {SND_TCAS_INCREASE_CLIMB, "Custom Sounds/tcas/increase_climb.wav"}, {SND_TCAS_INCREASE_DESCEND, "Custom Sounds/tcas/increase_descend.wav"},
      {SND_TCAS_MAINTAIN_VS, "Custom Sounds/tcas/maintain_v_speed.wav"}, {SND_TCAS_MAINTAIN_CROSS, "Custom Sounds/tcas/maintain_crossing.wav"},
      {SND_TCAS_MONITOR_VS, "Custom Sounds/tcas/monitor_v_speed.wav"}, {SND_TCAS_TEST_PASSED, "Custom Sounds/tcas/tcas_test_passed.wav"},
      {SND_TCAS_TEST_FAIL, "Custom Sounds/tcas/tcas_test_fail.wav"}, {SND_TCAS_TRAFFIC, "Custom Sounds/tcas/traffic.wav"}};
  for (auto &r : R) snd_register(r.id, r.f);
}
static double wrap_rot(double v) {
  while (v > 11) v -= 10;
  while (v < -1) v += 10;
  return v;
}
static void update(double passed) {
  bool power = (get(D_elec_bus115_1_volt) > 110 || get(D_elec_bus115_3_volt) > 110) && get(D_switchers_ovhd_tcas_on) == 1;
  double mode = get(D_tcas_mode_set);
  start_timer += passed;
  if (notLoaded && start_timer > 0.3) {
    if (s_n1[0].get() < 5 && s_n1[1].get() < 5 && s_n1[2].get() < 5) set(D_switchers_tcas_tcas_mode, 0);
    notLoaded = false;
  }
  if (get(D_buttons_tcas_tcas_ident_btn) == 1 && power) command_once(IDENT);
  set(D_switchers_tcas_tcas_rot_big, wrap_rot(get(D_switchers_tcas_tcas_rot_big)));
  set(D_switchers_tcas_tcas_rot_small, wrap_rot(get(D_switchers_tcas_tcas_rot_small)));
  if (get(D_switchers_tcas_tcas_mode) == -1) {
    mode_timer += passed;
    if (mode_timer > 5) set(D_switchers_tcas_tcas_mode, 0);
  } else mode_timer = 0;
  double changes_sw = get(D_simc_switchers_tcas_select);
  double changes_rot = get(D_simc_tcas2000_l1) + get(D_simc_tcas2000_r1) + get(D_simc_tcas2000_l2) + get(D_simc_tcas2000_r2);
  double changes_but = get(D_tcas_tcas_button) + get(D_buttons_tcas_tcas_ident_btn);
  double tss_rotary = get(D_rotary_GNS430_tss_rot);
  if (sw_prev != changes_sw) pan_play(SND_TCAS_SW_L, SND_TCAS_SW_R, 500);
  if (changes_rot_prev != changes_rot) pan_play(SND_TCAS_ROT_L, SND_TCAS_ROT_R, 500);
  if (but_prev_nil || changes_but_prev != changes_but) pan_play(SND_TCAS_BTN_L, SND_TCAS_BTN_R, 500);
  if (tss_rot_prev != tss_rotary) pan_play(SND_TSS_ROT_L, SND_TSS_ROT_R, 200);
  changes_rot_prev = changes_rot; changes_but_prev = changes_but; but_prev_nil = false; sw_prev = changes_sw;
  tss_rot_prev = tss_rotary;
  double text = get(D_tcas_screen_mode);
  double scale = s_tcas_msg.get();
  bool ch = scale != scale_last;
  if (mode >= 3 && scale == 14 && ch) snd_play(SND_TCAS_TRAFFIC);
  if (mode == 4 && scale == 5 && ch) {
    snd_play(SND_TCAS_CLEAR);
    static const int ST[] = {SND_TCAS_TRAFFIC, SND_TCAS_ADJUST_VS, SND_TCAS_CLIMB, SND_TCAS_CLIMB_CROSS, SND_TCAS_CLIMB_NOW,
                             SND_TCAS_DESCEND, SND_TCAS_DESCEND_CROSS, SND_TCAS_DESCEND_NOW, SND_TCAS_INCREASE_CLIMB,
                             SND_TCAS_INCREASE_DESCEND, SND_TCAS_MAINTAIN_VS, SND_TCAS_MAINTAIN_CROSS, SND_TCAS_MONITOR_VS};
    for (int s : ST) snd_stop(s);
  }
  if (mode == 4 && ch) {
    if (scale == 1) snd_play(SND_TCAS_CLIMB);
    if (scale == 2) snd_play(SND_TCAS_CLIMB_CROSS);
    if (scale == 4) snd_play(SND_TCAS_CLIMB_NOW);
    if (scale == 6) snd_play(SND_TCAS_DESCEND);
    if (scale == 7) snd_play(SND_TCAS_DESCEND_CROSS);
    if (scale == 9) snd_play(SND_TCAS_DESCEND_NOW);
    if (scale == 3) snd_play(SND_TCAS_INCREASE_CLIMB);
    if (scale == 8) snd_play(SND_TCAS_INCREASE_DESCEND);
    if (scale == 10) snd_play(SND_TCAS_MONITOR_VS);
    if (scale == 11) snd_play(SND_TCAS_MAINTAIN_VS);
    if (scale == 12) snd_play(SND_TCAS_MAINTAIN_CROSS);
  }
  if (mode == 0 && text == 0 && text_last == 5 && text_last != text)
    snd_play(get(D_tcas_tcas_fail) == 0 ? SND_TCAS_TEST_PASSED : SND_TCAS_TEST_FAIL);
  set(D_tcas_traffic_det, b2i(scale != 5 && scale != 0 && scale < 15));
  text_last = text;
  scale_last = scale;
}
}  // namespace panel

// ======================================== so72_panel.lua ========================================
namespace so72 {
static double buttons_summ_last, code, self_test_cnt; static bool self_test;
static void init() {
  set(D_lights_small_transponder_red, 0);
  set(D_lights_small_transponder_green, 0);
  buttons_summ_last = 0; self_test = false; self_test_cnt = 0;
  code = get(D_ovhd_so72_code);
  gTcas.so72_code_pwr = false;
}
static void update(double passed) {
  double mode = get(D_switchers_ovhd_transponder_mode);
  double fail = get(D_failures_so72_fail);
  bool master_slave = get(D_tu154b2_crew_ismaster) == 1;
  bool power = mode > 0 && get(D_elec_bus27_volt_left) > 13 && get(D_switchers_ovhd_tra_67_on) == 0 && get(D_elec_bus115_1_volt) > 100;
  double xpdr_mode = 0;
  if (power && mode == 5 && fail == 0) xpdr_mode = 2;
  else if (power && mode == 6 && fail == 0) xpdr_mode = 3;
  else if (power) xpdr_mode = 1;
  double sq = code;
  double d1 = std::floor(sq / 1000); sq -= d1 * 1000;
  double d2 = std::floor(sq / 100); sq -= d2 * 100;
  double d3 = std::floor(sq / 10); double d4 = sq - d3 * 10;
  char a[4][24];
  luanum(a[0], 24, d1); luanum(a[1], 24, d2); luanum(a[2], 24, d3); luanum(a[3], 24, d4);
  snprintf(gTcas.so72_code_show, sizeof gTcas.so72_code_show, "%s%s%s%s", a[0], a[1], a[2], a[3]);
  gTcas.so72_code_pwr = power && mode > 4;
  if (!master_slave) s_xpdr_code.set(code);
  code = get(D_ovhd_so72_code);
  double b1 = get(D_buttons_ovhd_transponder_but_1), b2 = get(D_buttons_ovhd_transponder_but_2);
  double b3 = get(D_buttons_ovhd_transponder_but_3), b4 = get(D_buttons_ovhd_transponder_but_4);
  double summ = b1 + b2 + b3 + b4;
  if (power && gTcas.so72_code_pwr && summ > 0 && summ != buttons_summ_last) {
    if (b1 == 1) { d1 += 1; if (d1 > 7) d1 = 0; }
    if (b2 == 1) { d2 += 1; if (d2 > 7) d2 = 0; }
    if (b3 == 1) { d3 += 1; if (d3 > 7) d3 = 0; }
    if (b4 == 1) { d4 += 1; if (d4 > 7) d4 = 0; }
    if (!master_slave) code = d1 * 1000 + d2 * 100 + d3 * 10 + d4;
  }
  buttons_summ_last = summ;
  if (power && mode > 1 && get(D_buttons_ovhd_transponder_sign) == 1) command_once(IDENT);
  if (power && mode > 0 && get(D_buttons_ovhd_transponder_control) == 1) { self_test = true; self_test_cnt = 0; }
  if (self_test && power && mode > 0) {
    self_test_cnt += passed;
    if (self_test_cnt > 0 && self_test_cnt < 30) {
      set(D_lights_small_transponder_red, 1); set(D_lights_small_transponder_green, 0); xpdr_mode = 1;
    } else if (self_test_cnt >= 30 && self_test_cnt < 55 && fail == 0) {
      set(D_lights_small_transponder_red, 0); set(D_lights_small_transponder_green, 1); xpdr_mode = 1;
    } else {
      self_test_cnt = 0; self_test = false;
      set(D_lights_small_transponder_red, 0); set(D_lights_small_transponder_green, 0);
    }
  }
  if (!power) {
    self_test = false; self_test_cnt = 0;
    set(D_lights_small_transponder_red, 0); set(D_lights_small_transponder_green, 0);
  }
  if (!master_slave) { set(D_tcas_co72_mode, xpdr_mode); set(D_ovhd_so72_code, code); }
}
}  // namespace so72

// ======================================== tcas_logic.lua ========================================
namespace logic {
static bool MASTER, power;
static double tcas_mode, passed, refresh_counter;
static double circ[20][3];
static double tx[20], ty[20], tz[20], tm[20], tvs[20], tel[20];   // acf_local_tbl_* (globals in xp154)
static double range, range_timer, dn_btn_last, up_btn_last, test_counter;
static double ident_timer, fnc_but_last, left_btn_last, right_btn_last, enter_btn_last, tcas_rot_big_last;
static double xpdr_last_written;

static void refresh_data() {
  for (int i = 0; i < 20; i++) {
    tx[i] = sim(TGT[0], i); ty[i] = sim(TGT[1], i); tz[i] = sim(TGT[2], i);
    tm[i] = sim(TGT[3], i); tvs[i] = sim(TGT[4], i); tel[i] = sim(TGT[5], i);
  }
  double lx = s_pos_x.get(), lz = s_pos_z.get(), cur = s_psi.get();
  for (int i = 0; i < 20; i++) {
    double b = std::atan2(tx[i] - lx, -tz[i] + lz) * 180 / M_PI - cur;
    while (b > 180) b -= 360;
    while (b < -180) b += 360;
    circ[i][0] = b;
    circ[i][1] = std::sqrt(std::pow(tx[i] - lx, 2) + std::pow(tz[i] - lz, 2));
  }
}
static void coor_calc() {
  double level = get(D_tcas_level_mode);
  for (int i = 0; i < 20; i++) {
    TcasTarget &t = gTcas.targets[i];
    double bearing = circ[i][0], dist = circ[i][1], alt = tel[i];
    double y = dist * std::cos(bearing * M_PI / 180), x = dist * std::sin(bearing * M_PI / 180);
    bool show = tx[i] != 0 && ty[i] != 0 && tz[i] != 0;
    t.x = x; t.y = y; t.z = alt;
    t.mark = tm[i];
    t.rate = 0;
    if (tvs[i] <= -500) t.rate = -1; else if (tvs[i] >= 500) t.rate = 1;
    double alt_own = get(D_gauges_alt_vbe_msl);
    char buf[32];
    if (get(D_tcas_fl_mode) == 0) {
      double as = std::floor((alt * 3.280839895013 - alt_own) / 100);
      const char *sign_mark = as < 0 ? "-" : "+";
      bool ok = (level == 0 && std::fabs(as) <= 27) || (level == -1 && as >= -90 && as <= 27) || (level == 1 && as <= 90 && as >= -27);
      if (ok) {
        luanum(buf, sizeof buf, std::fabs(as));
        char s2[40];
        if (strlen(buf) == 1) snprintf(s2, sizeof s2, "0%s", buf); else snprintf(s2, sizeof s2, "%s", buf);
        snprintf(t.text, sizeof t.text, "%s%s", sign_mark, s2);
      } else { t.text[0] = 0; t.rate = 0; }
    } else {
      double as = std::floor(alt * 3.280839895013 / 100);
      luanum(buf, sizeof buf, as);
      size_t l = strlen(buf);
      if (l == 1) snprintf(t.text, sizeof t.text, "00%s", buf);
      else if (l == 2) snprintf(t.text, sizeof t.text, "0%s", buf);
      else snprintf(t.text, sizeof t.text, "%s", buf);
    }
    if (!show) t.threat = false;
    double filt = 0;
    if (level == 1) filt = 2; else if (level == -1) filt = 3;
    s_tcas_filter.set(filt);
  }
}
static void set_range() {
  range = get(D_tcas_range_set);
  if (!MASTER) return;
  double dn = get(D_buttons_tcas_tcas_rng_dn_btn), up = get(D_buttons_tcas_tcas_rng_up_btn);
  range_timer += passed;
  if (dn != dn_btn_last) { if (dn == 1 && range > 0) range -= 1; range_timer = 0; }
  if (up != up_btn_last) { if (up == 1 && range < 3) range += 1; range_timer = 0; }
  dn_btn_last = dn; up_btn_last = up;
  set(D_tcas_range_set, range);
}
static void tcas_mode_set() {
  double mode = get(D_switchers_tcas_tcas_mode);
  tcas_mode = get(D_tcas_mode_set);
  test_counter += passed;
  if (mode == -1) test_counter = 0;
  if (!MASTER) return;
  double tcas_fail = 0, alt_fail = 0;
  double vbe_side = get(D_switchers_vbe_select);
  if ((get(D_switchers_ovhd_vbe_1_on) == 0 && vbe_side == 0) || (get(D_switchers_ovhd_vbe_2_on) == 0 && vbe_side == 1)) alt_fail = 1;
  s_alt_src.set(vbe_side);
  if (s_pkp_fail.get() > 0 || get(D_switchers_ovhd_pkp_right_on) == 0 || get(D_gauges_alt_radioalt_flag_left) > 0 ||
      get(D_switchers_ovhd_tks_on_2) == 0 || get(D_failures_tks_bgmk1_fail) > 0 || alt_fail > 0 ||
      get(D_simc_tcas2000_tcas_pwr) == 0 || s_xpdr_fail.get() > 0 || get(D_switchers_ovhd_tra_67_on) == 0 ||
      get(D_switchers_ovhd_tcas_on) == 0 || get(D_switchers_ovhd_var_left) == 0)
    tcas_fail = 1;
  set(D_tcas_tcas_fail, tcas_fail);
  set(D_tcas_tcas_alt_fail, alt_fail);
  double rv5 = get(D_misc_rv5_alt_left), rvf = get(D_gauges_alt_radioalt_flag_left);
  if (!power) { mode = 0; tcas_mode = 0; }
  else if (test_counter < 1) tcas_mode = -1;
  else if (mode == 3 || (mode == 4 && (rv5 < 152.4 || rvf == 1))) tcas_mode = 3;
  else if (mode == 4 && (rv5 >= 152.4 && rvf == 0)) tcas_mode = 4;
  else tcas_mode = mode;
  double tcas_int_mode = 0;
  if (!power) tcas_int_mode = 0;
  else if (mode == 0) tcas_int_mode = 1;
  else if (mode == 1) tcas_int_mode = 2;
  else if (mode == 2) tcas_int_mode = 3;
  else if (mode == -1) tcas_int_mode = 4;
  else if (mode == 3) tcas_int_mode = 6;
  else if (mode == 4) tcas_int_mode = 7;
  double so72_mode = get(D_tcas_co72_mode);
  set(D_tcas_mode_set, tcas_mode);
  if (get(D_simc_b2_kontur_70th) != 0) {
    double sg = get(D_anim_show_gns);
    bool gtn = sg == 2 || sg == 3;
    double cur = s_xpdr_mode.get();
    if (gtn && get(D_switchers_ovhd_tra_67_on) > 0 && get(D_tu154b2_crew_ismaster) != 1 && xpdr_last_written >= 0 &&
        std::fabs(cur - xpdr_last_written) > 0.5) {
      if (std::fabs(cur - 1) < 0.5) set(D_simc_tcas2000_mode, 0);
      else if (std::fabs(cur - 2) < 0.5) set(D_simc_tcas2000_mode, 1);
      else if (std::fabs(cur - 3) < 0.5) set(D_simc_tcas2000_mode, 5);
      xpdr_last_written = cur;
      set(D_tcas_xpdr_int_mode, cur);
    } else {
      double out;
      if (get(D_switchers_ovhd_tra_67_on) > 0) {
        if (tcas_mode == -1) out = 4;
        else out = s_xpdr_fail.get() == 0 ? std::fmin(3 + 5 * (1 - tcas_fail), tcas_int_mode) : 0;
      } else out = so72_mode;
      set(D_tcas_xpdr_int_mode, out);
      if (gtn && out >= 6) out = 3;
      s_xpdr_mode.set(out);
      xpdr_last_written = out;
    }
  } else {
    set(D_tcas_xpdr_int_mode, s_xpdr_mode.get());
    xpdr_last_written = -1;
  }
}
static void text_mode() {
  double text = get(D_tcas_screen_mode);
  double fnc = get(D_buttons_tcas_tcas_fcn_btn), left = get(D_buttons_tcas_tcas_left_btn);
  double right = get(D_buttons_tcas_tcas_right_btn), enter = get(D_buttons_tcas_tcas_ent_btn);
  if (ident_timer < 20) ident_timer += passed;
  if (get(D_buttons_tcas_tcas_ident_btn) == 1) ident_timer = 0;
  if (MASTER) {
    bool fp = fnc != fnc_but_last && fnc == 1;
    bool t14 = text == 1 || text == 2 || text == 3 || text == 4;
    if (!power) text = 100;
    else if (s_xpdr_fail.get() > 0) text = -1;
    else if (tcas_mode == -1) text = 5;
    else if (range_timer < 3 && text < 10) text = 6;
    else if (ident_timer < 18 && right_btn_last < 10) text = -10;
    else if (fp && !t14 && text < 10) text = 1;
    else if (fp && text == 1) text = 2;
    else if (fp && text == 2) text = 3;
    else if (fp && text == 3) text = 4;
    else if ((fp && text == 4) || (range_timer > 3 && ident_timer > 5 && !t14 && (text < 10 || (text == 100 && power)))) text = 0;
    bool ep = enter == 1 && enter != enter_btn_last;
    if (text == 0 && ep) text = 11;
    else if (text >= 11 && text <= 14 && ep) text = 0;
    if (text >= 11 && text <= 14) {
      if (right != right_btn_last && right == 1) text += 1;
      else if (left != left_btn_last && left == 1) text -= 1;
      double now = get(D_switchers_tcas_tcas_rot_big);
      text = text + now - tcas_rot_big_last;
      if (text > 14) text = 14; else if (text < 11) text = 11;
      if (fp) text = 0;
      tcas_rot_big_last = now;
    }
  }
  if (text == 1) {
    double lvl = get(D_tcas_level_mode);
    if (right != right_btn_last && right == 1 && lvl < 1) lvl += 1;
    else if (left != left_btn_last && left == 1 && lvl > -1) lvl -= 1;
    if (MASTER) set(D_tcas_level_mode, lvl);
  }
  if (text == 2) {
    double fl = get(D_tcas_fl_mode);
    if (right != right_btn_last && right == 1 && fl < 1) fl += 1;
    else if (left != left_btn_last && left == 1 && fl > 0) fl -= 1;
    if (MASTER) set(D_tcas_fl_mode, fl);
  }
  if (fnc == 1) { range_timer = 10; ident_timer = 10; }
  fnc_but_last = fnc; left_btn_last = left; right_btn_last = right; enter_btn_last = enter;
  if (MASTER) set(D_tcas_screen_mode, text);
}
static void init() {
  MASTER = get(D_tu154b2_crew_ismaster) != 1;
  tcas_mode = get(D_tcas_mode_set); passed = get(D_time_frame_time); power = false; refresh_counter = 0;
  memset(circ, 0, sizeof circ);
  memset(tx, 0, sizeof tx); memset(ty, 0, sizeof ty); memset(tz, 0, sizeof tz);
  memset(tm, 0, sizeof tm); memset(tvs, 0, sizeof tvs); memset(tel, 0, sizeof tel);
  for (auto &t : gTcas.targets) { t = TcasTarget{}; strcpy(t.text, "0"); }
  range = get(D_tcas_range_set); range_timer = 5;
  dn_btn_last = get(D_buttons_tcas_tcas_rng_dn_btn); up_btn_last = get(D_buttons_tcas_tcas_rng_up_btn);
  test_counter = 100; ident_timer = 10;
  fnc_but_last = get(D_buttons_tcas_tcas_fcn_btn); left_btn_last = get(D_buttons_tcas_tcas_left_btn);
  right_btn_last = get(D_buttons_tcas_tcas_right_btn); enter_btn_last = get(D_buttons_tcas_tcas_ent_btn);
  tcas_rot_big_last = get(D_switchers_tcas_tcas_rot_big);
  xpdr_last_written = -1;
}
static void update() {
  MASTER = get(D_tu154b2_crew_ismaster) != 1;
  passed = get(D_time_frame_time);
  refresh_counter += passed;
  power = get(D_elec_bus27_volt_left) > 20 && get(D_switchers_ovhd_tra_67_on) == 1;
  tcas_mode_set();
  double xi = get(D_tcas_xpdr_int_mode);
  if ((refresh_counter >= 1 && xi > 5) || xi == 4) {
    refresh_data();
    coor_calc();
    refresh_counter = 0;
  }
  set_range();
  text_mode();
}
}  // namespace logic

// ======================================== tcas_gau.lua x2 ========================================
namespace gau {
struct Side {
  int side; D bus27, bus115, var_on, vsi_brt, vvi_int2, vvi_int; SimRef vvi;
  double power_cntr, vvi_ms;
};
static Side S[2] = {
  {1, D_elec_bus27_volt_left, D_elec_bus115_1_volt, D_switchers_ovhd_var_left, D_gauges_vsi_vsi_brt_left, D_gauges_vvi_left,
   D_simc_gauges_vvi_left_new, {"sim/cockpit2/gauges/indicators/vvi_fpm_pilot", -1}, 0, 0},
  {2, D_elec_bus27_volt_right, D_elec_bus115_3_volt, D_switchers_ovhd_var_right, D_gauges_vsi_vsi_brt_right, D_gauges_vvi_right,
   D_simc_gauges_vvi_right_new, {"sim/cockpit2/gauges/indicators/vvi_fpm_copilot", -1}, 0, 0}};
static const double VVI_TBL[][2] = {{-30, -170}, {-20, -145}, {-10, -110}, {-5, -60}, {0, 0}, {5, 60}, {10, 110}, {20, 145}, {30, 170}};
static bool session_active() { return schook::session || get(d_crew_active) == 1 || get(d_tu154sc_active) == 1; }
static void update(Side &s, TcasGauge &g, double passed) {
  double flight_level = std::floor(s_press_alt.get() / 100);
  bool power_27 = get(s.bus27) > 13;
  if (get(s.var_on) == 1) s.power_cntr += passed; else s.power_cntr = 0;
  if (s.power_cntr > 10) s.power_cntr = 10;
  if (get(D_tcas_fl_mode) > 0 && get(D_tcas_tcas_alt_fail) == 0) {
    char b[32]; luanum(b, sizeof b, flight_level);
    if (flight_level < 10) snprintf(g.fl_text, sizeof g.fl_text, "000%s", b);
    else if (flight_level < 100) snprintf(g.fl_text, sizeof g.fl_text, "00%s", b);
    else if (flight_level < 1000) snprintf(g.fl_text, sizeof g.fl_text, "0%s", b);
    else snprintf(g.fl_text, sizeof g.fl_text, "%s", b);
  } else g.fl_text[0] = 0;
  g.vvi_power = power_27 && s.power_cntr > 3;
  g.brightness = std::pow(get(s.vsi_brt), 0.8) * b2i(g.vvi_power);
  g.tcas_power = get(s.bus115) > 110 && get(D_switchers_ovhd_tcas_on) == 1 && g.vvi_power;
  g.ta_select = (int)get(D_simc_tcas2000_ta_sel);
  double source_vvi = s.vvi.get();
  if (session_active()) {
    if (get(D_tu154b2_crew_ismaster) == 1) source_vvi = get(s.vvi_int2);
    else set(s.vvi_int2, source_vvi);
  } else if (get(D_tu154b2_crew_ismaster) != 1) set(s.vvi_int2, get(s.vvi_int));
  bool sf = s_static_fail.get() == 6;
  double var = source_vvi * 0.00508 * b2i(!sf);
  double T = get(D_simc_t154cfg_slow_vario) > 0 ? 7 : 0;
  if (passed != 0) s.vvi_ms = passed / (T + passed) * var + s.vvi_ms * T / (T + passed);
  if (s.vvi_ms >= 30) g.vvi_ang_act = 170;
  else if (s.vvi_ms <= -30) g.vvi_ang_act = -170;
  else g.vvi_ang_act = interpolate(VVI_TBL, 9, s.vvi_ms);
  g.vvi_ms = s.vvi_ms;
  if (s.side == 1) set(D_tcas_vvi_left, s.vvi_ms);
  g.level = (int)get(D_tcas_level_mode);
  g.ra_mode = (int)s_tcas_msg.get();
  g.range_show = (int)get(D_tcas_range_set);
  g.mode_show = (int)std::fmin(2 + 2 * (1 - get(D_tcas_tcas_fail)), get(D_tcas_mode_set));
}
static void init() {
  for (int i = 0; i < 2; i++) {
    S[i].power_cntr = 0; S[i].vvi_ms = 0;
    TcasGauge &g = gTcas.gau[i];
    g = TcasGauge{};
    g.mode_show = 3;
  }
}
}  // namespace gau

static void init() {
  d_vh_eff = (D)dyn("tu154b2/custom/sc/vh_eff", 'f');
  d_crew_active = (D)dyn("crewsc/session/active", 'i');
  d_tu154sc_active = (D)dyn("tu154sc/active", 'i');
  panel::init();
  so72::init();
  logic::init();
  gau::init();
}
static void update() {
  double passed = get(D_time_frame_time);
  panel::update(passed);
  so72::update(passed);
  logic::update();
  gau::update(gau::S[0], gTcas.gau[0], passed);
  gau::update(gau::S[1], gTcas.gau[1], passed);
}

}  // namespace tcas
}  // namespace avx
}  // namespace t154

T154_SYSTEM(tcas, ::t154::avx::ORD_TCAS, ::t154::avx::tcas::init, ::t154::avx::tcas::update)
