#include "inst.h"
namespace t154 { namespace inst {
namespace gyro { bool sync_held(); double sync_heading(int k); void sync_publish(int k, double heading); }
namespace bgmk {
static double c1, c2, cold_seen, start_timer; static bool notLoaded;
static const SimRef n1 = XPI("sim/flightmodel/engine/ENGN_N1_", 0), n2 = XPI("sim/flightmodel/engine/ENGN_N1_", 1),
  n3 = XPI("sim/flightmodel/engine/ENGN_N1_", 2);
void align() { c1 = c2 = 0; }
void init() { c1 = c2 = 0; notLoaded = true; cold_seen = G(D_startup_cold_seq); start_timer = 0; }
static double w180(double d) { while (d > 180) d -= 360; while (d < -180) d += 360; return d; }
static void chase(double &corr, double cur, double mag, double ga, double rate) {
  double delta = w180(cur - mag);
  if (delta > 1) corr -= rate; else if (delta < -1) corr += rate;
  else { double need = w180(mag - ga); corr += (need - corr) * rate; }
}
void update() {
  double passed = dt(), vk = G(D_tks_vk90);
  bool MASTER = G(D_tu154b2_crew_ismaster) != 1;
  start_timer += passed;
  if (G(D_startup_cold_seq) != cold_seen) { cold_seen = G(D_startup_cold_seq); c1 = rnd_int(-180, 180); c2 = rnd_int(-180, 180); }
  if (notLoaded && start_timer > 0.3) {
    if (n1() < 5 && n2() < 5 && n3() < 5) { c1 = rnd_int(-180, 180); c2 = rnd_int(-180, 180); }
    notLoaded = false;
  }
  bool p1 = G(D_elec_bus27_volt_left) > 13 && G(D_elec_bus36_volt_pts250_2) > 30 && G(D_failures_tks_bgmk1_fail) == 0;
  bool p2 = G(D_elec_bus27_volt_right) > 13 && G(D_elec_bus36_volt_right) > 30 && G(D_failures_tks_bgmk2_fail) == 0;
  double mode = G(D_switchers_ovhd_tks_mode), button = G(D_buttons_ovhd_tks_corrr_button);
  double ga1 = G(D_tks_course_ga_1), ga2 = G(D_tks_course_ga_2);
  double cur1 = ga1 + c1;
  if (G(D_switchers_ovhd_tks_corr_1) == 1 && mode > 0) chase(c1, cur1, G(D_tks_course_mk_1), ga1, (passed * 0.1 + button * passed * 3) * vk);
  if (c1 > 180) c1 -= 360; else if (c1 < -180) c1 += 360;
  if (cur1 > 180) cur1 -= 360; else if (cur1 < -180) cur1 += 360;
  double cur2 = ga2 + c2;
  if (G(D_switchers_ovhd_tks_corr_2) == 1) {
    double mag = G(D_tks_course_mk_2);
    if (mode == 0) chase(c2, cur2, mag, ga2, (passed * 0.1) * vk);
    else if (mode > 0) chase(c2, cur2, mag, G(D_tks_course_ga_2), (passed * 0.1 + button * passed * 3) * vk);
  }
  if (c2 > 180) c2 -= 360; else if (c2 < -180) c2 += 360;
  if (cur2 > 180) cur2 -= 360; else if (cur2 < -180) cur2 += 360;
  if (gyro::sync_held()) {
    cur1 = gyro::sync_heading(3); cur2 = gyro::sync_heading(4);
    c1 = w180(cur1 - ga1); c2 = w180(cur2 - ga2);
  } else if (!notLoaded) { gyro::sync_publish(3, cur1); gyro::sync_publish(4, cur2); }
  if (MASTER) {
    double k = cur1; if (k < 0) k += 360;
    P(D_tks_kln_psi, k); P(D_tks_course_bgmk_1, cur1); P(D_tks_course_bgmk_2, cur2);
    if (G(D_switchers_ovhd_tks_mode_left) == 1) { P(D_tks_course_gpk, ga1); P(D_tks_course_gmk, cur1); }
    else { P(D_tks_course_gpk, ga2); P(D_tks_course_gmk, cur2); }
  } else {
    double k = G(D_tks_course_bgmk_1); if (k < 0) k += 360;
    P(D_tks_kln_psi, k);
  }
  PB(D_tks_bgmk_1_cc, p1); PB(D_tks_bgmk_2_cc, p2);
}
}}}
