// Tu-154M native, AVX: port of xp154 Custom Module/main_panel/kav485.lua (KAV-485 altitude / VS indicator, captain,
// show_gns 3 GTN750+KAV and 4 UNS-1+KAV). The commands and the parts of update() they depend on (kav_mode, power edge,
// BARO push / VS select / self-test / DA timers) are in sys/clicks/cmd_avionics.cpp (CLICKS, order 5); the shared
// locals are clicks::KavState. This system is the rest of update(): ВБЭ altitude link, air data, photocell, alerter and
// the display (tu154b2/custom/kav/dig[16], ann[16], vs_ang, bug_ang, alt_ft, alert, vs_fpm, bug_fpm, bright).
#include "avx.h"
#include "avx_sound.h"
#include "../clicks/clicks_state.h"
#include <cstdio>
#include <cstring>

namespace t154 {
namespace avx {

namespace kav {

static const double HPA_PER_INHG = 33.8639;
static const int BLANK = 10, MINUS = 11;
static double Dg[16], An[16];       // Lua D[1..16], A[1..16] -> index 0..15
static double alt_act, vs_act, flash_t, last_sel;
static bool disp_was_on;            // xp154 was_powered as seen by the display branch (the clicks part clears its own)
static bool link_valid;
static double link_ft, link_m;
static const SimRef s_static_fail{"sim/operation/failures/rel_static", -1};
static const SimRef s_vvi{"sim/cockpit2/gauges/indicators/vvi_fpm_pilot", -1};
static const SimRef s_oat{"sim/cockpit2/temperature/outside_air_temp_degc", -1};
static const SimRef s_sun{"sim/graphics/scenery/sun_pitch_degrees", -1};

static bool powered() {
  bool sw = (get(D_b2_kontur_on) == 1 && get(D_switchers_ovhd_uvid_on) == 1) ||
            (get(D_b2_kontur_on) != 1 && get(D_simc_switchers_ovhd_groza_1) > 0.5);
  return get(D_anim_show_gns) >= 3 && get(D_elec_bus27_volt_left) > 13 && sw;
}

static void put_number(double value, int first, int last, int sign_slot /* -1 = nil */) {
  double n = std::floor(std::fabs(value) + 0.5);
  int slots = last - first + 1;
  char s[48];
  snprintf(s, sizeof s, "%.0f", n);
  int len = (int)strlen(s);
  if (len > slots) { for (int i = 0; i < slots; i++) s[i] = '9'; s[slots] = 0; len = slots; }
  for (int i = 0; i <= slots - 1; i++) {
    int ch_i = len - (slots - 1 - i);   // 1-based
    Dg[first + i] = ch_i >= 1 ? (double)(s[ch_i - 1] - '0') : BLANK;
  }
  if (sign_slot >= 0) Dg[sign_slot] = value < -0.5 ? MINUS : BLANK;
  else if (value < -0.5) {
    int lead = last - len;
    if (lead >= first) Dg[lead] = MINUS;
  }
}
static void all(double val, int from, int to, double *arr) { for (int i = from; i <= to; i++) arr[i] = val; }
static void flush() {
  for (int i = 0; i < 16; i++) { seta(DA_kav_dig, i, Dg[i]); seta(DA_kav_ann, i, An[i]); }
}
static double pressure_alt(double p, double pset) {
  if (p <= 0 || pset <= 0) return 0;
  return 145442.16 * (1 - std::pow(p / pset, 0.190263));
}
static double phi(double fpm) {
  double a = std::fabs(fpm), p;
  if (a <= 1000) p = a / 1000 * 55; else p = 55 + std::fmin(a - 1000, 2500) / 2500 * 55;
  return fpm < 0 ? -p : p;
}

static void alt_link() {
  if (get(D_anim_show_gns) < 3 || get(D_tu154b2_crew_ismaster) == 1 || get(D_elec_bus27_volt_left) <= 13 ||
      get(D_switchers_ovhd_vbe_1_on) != 1) { link_valid = false; return; }
  double ft = get(D_kav_sel_alt), m = get(D_gauges_alt_vbe_flightlevel_left);
  if (!link_valid) {
    if (m > 1) set(D_kav_sel_alt, std::floor(m / 0.3048 / 10 + 0.5) * 10);
    else set(D_gauges_alt_vbe_flightlevel_left, std::fmax(0, std::fmin(12200, ft * 0.3048)));
  } else if (std::fabs(ft - link_ft) > 1) {
    set(D_gauges_alt_vbe_flightlevel_left, std::fmax(0, std::fmin(12200, ft * 0.3048)));
  } else if (std::fabs(m - link_m) > 0.5) {
    set(D_kav_sel_alt, std::floor(m / 0.3048 / 10 + 0.5) * 10);
  }
  link_valid = true;
  link_ft = get(D_kav_sel_alt); link_m = get(D_gauges_alt_vbe_flightlevel_left);
}

static void init() {
  snd_register(SND_KAV_ALERT, "Custom Sounds/kav_alert.wav");
  for (int i = 0; i < 16; i++) { Dg[i] = BLANK; An[i] = 0; }
  alt_act = vs_act = flash_t = last_sel = 0;
  disp_was_on = false; link_valid = false; link_ft = link_m = 0;
  flush();   // blank display until powered
}

static void update() {
  clicks::KavState &K = clicks::kav_state();
  double dt = get(D_time_frame_time);
  set(D_anim_kav_mode, b2i(get(D_anim_show_gns) >= 3));
  alt_link();
  bool on = powered();
  if (!on) {
    if (disp_was_on) {
      all(BLANK, 0, 15, Dg); all(0, 0, 15, An); flush();
      set(D_kav_bright, 0); set(D_kav_alert, 0); set(D_kav_vs_fpm, 0); set(D_kav_bug_fpm, 7000);
      disp_was_on = false;
    }
    return;
  }
  disp_was_on = true;   // power-up self test / invalid baro reset: clicks part (K.test_timer = 8)

  bool failed = get(D_failures_uvid15_fail) == 1;
  double p = get(D_svs_p_s_smoothed);
  double pset = get(D_kav_baro_inhg) * 3386.389;
  double alt = pressure_alt(p, pset);
  if (s_static_fail.get() != 6) alt_act = alt_act + (alt - alt_act) * std::fmin(1, dt * 6);
  double vs = s_vvi.get();
  if (get(D_tu154b2_crew_ismaster) == 1) vs = get(D_gauges_vvi_left);
  vs_act = vs_act + (vs - vs_act) * std::fmin(1, dt * 4);
  set(D_kav_alt_ft, alt_act);

  set(D_kav_bright, 0.55 + 0.45 * std::fmax(0, std::fmin(1, (s_sun.get() + 6) / 12)));

  bool alert = false;
  double sel = get(D_kav_sel_alt);
  if (sel != last_sel) {
    K.captured = false; K.deviation = false; K.capture_flash = 0;
    K.outside_1000 = true;
    last_sel = sel;
  }
  if (get(D_kav_alt_armed) == 1 && !failed) {
    double d = std::fabs(alt_act - sel);
    if (!K.captured) {
      if (d > 1000) K.outside_1000 = true;
      else if (d > 200) {
        if (K.outside_1000) snd_play(SND_KAV_ALERT);
        K.outside_1000 = false;
        alert = true;
      } else {
        K.captured = true; K.capture_flash = 2; K.outside_1000 = false;
      }
    } else {
      if (d > 200) {
        if (!K.deviation) snd_play(SND_KAV_ALERT);
        K.deviation = true;
      } else K.deviation = false;
    }
    if (K.capture_flash > 0) { K.capture_flash -= dt; alert = true; }
    if (K.deviation) { flash_t = lua_mod(flash_t + dt, 1); alert = flash_t < 0.5; }
  } else {
    K.captured = false; K.deviation = false;
  }
  set(D_kav_alert, b2i(alert));

  bool inhg_mode = get(D_kav_baro_unit) == 0;
  if (K.test_timer > 5) {
    all(8, 0, 4, Dg); all(8, 6, 14, Dg); Dg[5] = MINUS;
    all(1, 0, 15, An);
    set(D_kav_vs_ang, 0); set(D_kav_bug_ang, 0);
    set(D_kav_vs_fpm, 0); set(D_kav_bug_fpm, 0);
    flush();
    return;
  }
  bool show_da = K.test_timer > 0 || K.da_timer > 0;
  all(0, 0, 15, An);
  An[0] = 1;
  An[5] = inhg_mode ? 1 : 0;
  An[6] = inhg_mode ? 0 : 1;
  An[7] = inhg_mode ? 1 : 0;
  An[8] = get(D_kav_alt_armed);
  An[9] = get(D_kav_vs_bug_on);
  An[10] = b2i(alert);
  An[13] = b2i(K.std_on);
  if (failed) {
    Dg[0] = BLANK; Dg[1] = 12; Dg[2] = 13; Dg[3] = 14; Dg[4] = 15;
    An[12] = 1;
    set(D_kav_vs_fpm, 0);
  } else {
    double shown;
    if (show_da) {
      double pa = pressure_alt(p, 101325);
      double isa = 15 - 1.98 * pa / 1000;
      shown = pa + 118.8 * (s_oat.get() - isa);
      shown = std::floor(shown / 100 + 0.5) * 100;
      An[11] = 1;
    } else shown = std::floor(alt_act / 20 + 0.5) * 20;
    put_number(shown, 0, 4, -1);
    An[14] = 1;
    set(D_kav_vs_ang, phi(vs_act));
    set(D_kav_vs_fpm, vs_act);
  }
  An[2] = 1;
  if (K.vs_select) { put_number(get(D_kav_sel_vs), 6, 10, 5); An[4] = 1; }
  else { put_number(sel, 6, 10, 5); An[3] = 1; }
  if (get(D_kav_vs_bug_on) == 1) set(D_kav_bug_fpm, get(D_kav_sel_vs)); else set(D_kav_bug_fpm, 7000);
  if (inhg_mode) put_number(get(D_kav_baro_inhg) * 100, 11, 14, -1);
  else put_number(get(D_kav_baro_inhg) * HPA_PER_INHG, 11, 14, -1);
  flush();
}

}  // namespace kav
}  // namespace avx
}  // namespace t154

T154_SYSTEM(kav485, ::t154::avx::ORD_KAV, ::t154::avx::kav::init, ::t154::avx::kav::update)
