// Tu-154M native, INST: port of xp154 main_panel/radio/course_mp.lua update() (Kurs-MP NAV1 / NAV2: power, knob tuning,
// DME distance, VOR bearing, CDI / GS bars and flags, OBS counters, TO/FROM lamps, ILS detection).
// Knob / switch / button sounds -> SND. math.random -> rnd01 (ref diff cannot match the noise terms).
#include "inst.h"
#include "inst_display.h"
#include <cstdio>
namespace t154 { namespace inst { namespace course_mp {
struct Ids {
  SimRef frequency, v_plank, h_plank, cr_flag, gs_flag, nav_deg, sim_fail, distance, obs, kursmp_pow;
  D nav_fail, dme_fail, sd75_on, curs_np_on, bus36, bus115, nav_pow_cc, nav_mode, nav_man_auto, nav_mile_km, nav_left, nav_right,
    but1, but2, but3, nav_course, vor_dme, vor_bear, nav_cs, nav_gs, nav_cs_flag, nav_gs_flag, c1, c10, c100, to_lit, from_lit, sta_type;
};
static const Ids kIds[2] = {
  {"sim/cockpit2/radios/actuators/nav1_frequency_hz", "sim/cockpit2/radios/indicators/nav1_hdef_dots_pilot",
   "sim/cockpit2/radios/indicators/nav1_vdef_dots_pilot", "sim/cockpit2/radios/indicators/nav1_flag_from_to_pilot",
   "sim/cockpit/radios/nav1_CDI", "sim/cockpit2/radios/indicators/nav1_relative_bearing_deg", "sim/operation/failures/rel_nav1",
   "sim/cockpit2/radios/indicators/nav1_dme_distance_nm", "sim/cockpit2/radios/actuators/nav1_obs_deg_mag_pilot",
   "sim/cockpit2/radios/actuators/nav1_power",
   D_failures_nav1_fail, D_failures_dme1_fail, D_switchers_ovhd_sd75_1_on, D_switchers_ovhd_curs_np_on_1, D_elec_bus36_volt_pts250_2,
   D_elec_bus115_1_volt, D_radio_nav1_pow_cc, D_switchers_nav_1_mode, D_switchers_nav_1_man_auto, D_switchers_nav_1_mile_km,
   D_rotary_ovhd_nav_1_left, D_rotary_ovhd_nav_1_right, D_buttons_ovhd_nav_1_but_1, D_buttons_ovhd_nav_1_but_2, D_buttons_ovhd_nav_1_but_3,
   D_rotary_console_nav_1_course, D_radio_vor_dme_1, D_radio_vor_bear_1, D_radio_nav1_cs, D_radio_nav1_gs, D_radio_nav1_cs_flag,
   D_radio_nav1_gs_flag, D_rotary_console_nav_1_course_1, D_rotary_console_nav_1_course_10, D_rotary_console_nav_1_course_100,
   D_lights_small_nav_1_to, D_lights_small_nav_1_from, D_radio_ils_left},
  {"sim/cockpit2/radios/actuators/nav2_frequency_hz", "sim/cockpit2/radios/indicators/nav2_hdef_dots_pilot",
   "sim/cockpit2/radios/indicators/nav2_vdef_dots_pilot", "sim/cockpit2/radios/indicators/nav2_flag_from_to_pilot",
   "sim/cockpit/radios/nav2_CDI", "sim/cockpit2/radios/indicators/nav2_relative_bearing_deg", "sim/operation/failures/rel_nav2",
   "sim/cockpit2/radios/indicators/nav2_dme_distance_nm", "sim/cockpit2/radios/actuators/nav2_obs_deg_mag_pilot",
   "sim/cockpit2/radios/actuators/nav2_power",
   D_failures_nav2_fail, D_failures_dme2_fail, D_switchers_ovhd_sd75_2_on, D_switchers_ovhd_curs_np_on_2, D_elec_bus36_volt_right,
   D_elec_bus115_3_volt, D_radio_nav2_pow_cc, D_switchers_nav_2_mode, D_switchers_nav_2_man_auto, D_switchers_nav_2_mile_km,
   D_rotary_ovhd_nav_2_left, D_rotary_ovhd_nav_2_right, D_buttons_ovhd_nav_2_but_1, D_buttons_ovhd_nav_2_but_2, D_buttons_ovhd_nav_2_but_3,
   D_rotary_console_nav_2_course, D_radio_vor_dme_2, D_radio_vor_bear_2, D_radio_nav2_cs, D_radio_nav2_gs, D_radio_nav2_cs_flag,
   D_radio_nav2_gs_flag, D_rotary_console_nav_2_course_1, D_rotary_console_nav_2_course_10, D_rotary_console_nav_2_course_100,
   D_lights_small_nav_2_to, D_lights_small_nav_2_from, D_radio_ils_right},
};
struct St { double knob_last_L, knob_last_R, dist_now, bearing, dir_ran, course, glidesl, obs_knob_last; double pend_v = 0, pend_t = -10; };
static St st[2];
static CourseMpDisplay disp[2];

static bool isIls(double freq) {
  if (10810 > freq || 11195 < freq) return false;
  double q = freq / 100, f = q - std::trunc(q);   // math.modf
  double v = std::floor(f * 10 + 0.001);
  return lmod(v, 2) == 1;
}
// LuaJIT tostring of a number (%.14g)
static int lnum(char *b, size_t n, double v) { return std::snprintf(b, n, "%.14g", v); }

void init() {
  for (int i = 0; i < 2; i++) {
    St &s = st[i]; const Ids &I = kIds[i];
    s.knob_last_L = G(I.nav_left); s.knob_last_R = G(I.nav_right);
    s.dist_now = 0; s.bearing = rnd_int(-180, 180); s.dir_ran = 1; s.course = 0; s.glidesl = 0; s.obs_knob_last = 0;
    disp[i].power = false; disp[i].freq_show[0] = 0;
  }
}
static void upd(int n) {
  const Ids &I = kIds[n]; St &s = st[n]; CourseMpDisplay &d = disp[n];
  sim_set(I.sim_fail, 0);
  bool MASTER = G(D_tu154b2_crew_ismaster) != 1;
  double passed = dt();
  bool FAIL = G(I.nav_fail) == 1;
  double freq = sim(I.frequency);
  // 06/12 user ("radios stuck on pretuned frequencies"): this ran sim_set(frequency) EVERY frame from the read-back. MSFS
  // reports a tuned frequency a few frames after the K: event, so the next frame read the old value and sent it again
  // (K: rows are change-only, old != last sent) -> knob steps were undone (desk: 30 events, back on the old frequency), and
  // so was any other tuner (UNS NAV). Now: our own value counts for 1.5 s until MSFS reports it, and the frequency is only
  // written when a knob or the range wrap changes it.
  if (run_time() - s.pend_t < 1.5 && std::fabs(freq - s.pend_v) > 0.5) freq = s.pend_v;
  const double freq_in = freq;
  bool power = G(I.curs_np_on) == 1 && G(I.bus36) > 30 && G(I.bus115) > 100;
  d.power = power;
  P(I.nav_pow_cc, b2i(power));
  sim_set(I.kursmp_pow, b2i(power));
  double freq_100 = std::floor(freq / 100), freq_10 = freq - freq_100 * 100;
  {
    double f10 = freq_10 * 10; char a[24], b[24];
    lnum(a, sizeof a, freq_100);
    if (f10 == 0) std::snprintf(b, sizeof b, "000");
    else if (f10 < 100) { b[0] = '0'; lnum(b + 1, sizeof b - 1, f10); }
    else lnum(b, sizeof b, f10);
    std::snprintf(d.freq_show, sizeof d.freq_show, "%s.%s", a, b);
  }
  double lk = around(G(I.nav_left), -10, 26, 36), rk = around(G(I.nav_right), -10, 26, 36);
  P(I.nav_left, lk); P(I.nav_right, rk);
  if (MASTER) {
    if (power) {
      double dL = lk - s.knob_last_L, dR = rk - s.knob_last_R;
      if (std::fabs(dL) < 10) freq_100 += dL;
      if (std::fabs(dR) < 5) freq_10 += 5 * dR;
    }
    if (freq_100 > 117) freq_100 = 108; else if (freq_100 < 108) freq_100 = 117;
    if (freq_10 > 95) freq_10 = 0; else if (freq_10 < 0) freq_10 = 95;
    const double f_new = freq_100 * 100 + freq_10;
    if (std::fabs(f_new - freq_in) > 0.5) { sim_set(I.frequency, f_new); s.pend_v = f_new; s.pend_t = run_time(); }
  }
  s.knob_last_L = lk; s.knob_last_R = rk;
  double dist = sim(I.distance);
  if (MASTER) {
    double dd = dist - s.dist_now;
    if (dd > 1) s.dist_now += passed * 20; else if (dd < -1) s.dist_now -= passed * 20; else s.dist_now += dd * passed * 20;
    double show = G(I.nav_mile_km) == 1 ? s.dist_now * 1.852 : s.dist_now;
    bool dme_power = G(I.bus36) > 30 && G(I.bus115) > 100 && G(I.sd75_on) == 1 && G(I.dme_fail) == 0;
    if (!dme_power) show = 0;
    if (show > 999.9) show = 999.9; else if (show < 0) show = 0;
    P(I.vor_dme, show);
  }
  double bear = sim(I.nav_deg);
  if (bear > 90.01 || (bear < 89.99 && power && !FAIL)) s.bearing = bear + (rnd01() - 0.49999) * 30 * passed;
  else if (power && !FAIL) s.bearing = s.bearing + (rnd01() - 0.2) * 30 * passed * (s.dir_ran * 2 - 1);
  if (rnd01() > 0.99) s.dir_ran = 1 - s.dir_ran;
  if (MASTER) P(I.vor_bear, s.bearing);
  double nav_flag = sim(I.cr_flag) * b2i(power), glide_flag = sim(I.gs_flag) * b2i(power);
  {  // lamps()
    double sp = b2i(isIls(freq));
    double brt = std::fmax((std::fmax(G(D_elec_bus27_volt_left), G(D_elec_bus27_volt_right)) - 10) / 18.5, 0);
    P(I.to_lit, b2i(nav_flag == 1) * brt * (1 - sp));
    P(I.from_lit, b2i(nav_flag == 2) * brt * (1 - sp));
    P(I.sta_type, sp);
  }
  if (power && !FAIL) { s.course = sim(I.v_plank) / 2.5; s.glidesl = sim(I.h_plank) / 2.5; }
  else { s.course = 0; s.glidesl = 0; }
  if (nav_flag == 0 && power && !FAIL && rnd01() > 0.999) { s.course = (rnd01() - 0.49999) * 10; nav_flag = rnd_int(1, 2); }
  if (glide_flag == 0 && power && !FAIL && rnd01() > 0.999) { s.glidesl = (rnd01() - 0.49999) * 10; glide_flag = 1; }
  double but = G(I.but1) + G(I.but2) * 2 + G(I.but3) * 3;
  if (power && !FAIL) {
    if (but == 1) { s.course = -1; s.glidesl = -1; }
    else if (but == 2) { s.course = 0; s.glidesl = 0; }
    else if (but == 3) { s.course = 1; s.glidesl = 1; }
  }
  if (MASTER) {
    P(I.nav_cs, s.course); P(I.nav_gs, s.glidesl);
    PB(I.nav_cs_flag, nav_flag == 0 || !power || FAIL);
    PB(I.nav_gs_flag, glide_flag == 0 || !power || FAIL);
  }
  double ok = G(I.nav_course);
  while (ok > 360) ok -= 360;
  while (ok < 0) ok += 360;
  if (MASTER) P(I.nav_course, ok);
  double kd = ok - s.obs_knob_last; s.obs_knob_last = ok;
  double obs_now = sim(I.obs);
  double o1 = std::floor(lmod(obs_now, 10)), o10 = std::floor(lmod(obs_now, 100) * 0.1), o100 = std::floor(lmod(obs_now, 1000) * 0.01);
  if (MASTER) {
    if (std::fabs(kd) < 50) obs_now += kd;
    while (obs_now > 360) obs_now -= 360;
    while (obs_now < 1) obs_now += 360;
    obs_now = std::floor(obs_now);
    sim_set(I.obs, obs_now);
    P(I.c100, o100); P(I.c10, o10); P(I.c1, o1);
  }
}
void update_l() { upd(0); }
void update_r() { upd(1); }
}  // namespace course_mp
const CourseMpDisplay &course_mp_display(int num) { return course_mp::disp[num ? 1 : 0]; }
}}
