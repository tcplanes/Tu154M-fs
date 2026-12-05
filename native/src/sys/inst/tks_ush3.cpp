// Tu-154M native, INST: port of xp154 main_panel/tks/ush3.lua (UShM-3 big course indicator + TKS mode lamps).
#include "inst.h"
namespace t154 { namespace inst { namespace ush3 {
static bool notLoaded; static double start_timer, cm, ca, cpu;
void init() { notLoaded = true; start_timer = 0; cm = G(D_tks_course_ga_1); ca = G(D_tks_course_ga_2); cpu = cm; }
static void chase(double &c, double tgt, double passed) {
  double d = c - tgt;
  while (d > 180) d -= 360;
  while (d < -180) d += 360;
  if (d > 1) c -= passed * 30; else if (d < -1) c += passed * 30; else c -= d * passed * 20;
}
void update() {
  double passed = dt();
  start_timer += passed;
  if (notLoaded && start_timer > 0.4) {
    cm = G(D_tks_course_ga_1); ca = G(D_tks_course_ga_2);
    P(D_gauges_compas_big_course_needle, cm); P(D_gauges_compas_big_tri_needle, ca); notLoaded = false;
  }
  bool power = G(D_elec_bus27_volt_right) > 13;
  double main_ga = G(D_tks_course_ga_1), aux_ga = G(D_tks_course_ga_2), slip = G(D_nvu_diss_slip_angle);
  if (power) {
    chase(cm, main_ga, passed);
    chase(ca, aux_ga, passed);
    if (G(D_switchers_ovhd_diss_on) == 1 && G(D_elec_bus27_volt_right) > 13 && G(D_elec_bus36_volt_left) > 30 && G(D_elec_bus115_1_volt) > 100) {
      double d = cpu - cm - slip;
      if (G(D_switchers_ovhd_tks_mode_left) == 0) d = cpu - ca - slip;
      while (d > 180) d -= 360;
      while (d < -180) d += 360;
      if (d > 1) cpu -= passed * 30; else if (d < -1) cpu += passed * 30; else cpu -= d * passed * 20;
      P(D_gauges_compas_big_true_course_needle, cpu);
    } else cpu = G(D_gauges_compas_big_true_course_needle);
    double mode = G(D_switchers_ovhd_tks_mode);
    P(D_lights_tks_mode_lit_mk, mode == 0); P(D_lights_tks_mode_lit_gpk, mode == 1); P(D_lights_tks_mode_lit_ak, mode != 0 && mode != 1);
    P(D_gauges_compas_big_course_needle, cm); P(D_gauges_compas_big_tri_needle, ca);
  } else { P(D_lights_tks_mode_lit_mk, 0); P(D_lights_tks_mode_lit_gpk, 0); P(D_lights_tks_mode_lit_ak, 0); }
  PB(D_tks_ush_cc, power);
}
}}}
