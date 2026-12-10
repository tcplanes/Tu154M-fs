#include "inst.h"
namespace t154 { namespace inst { namespace tks_fails {
static double fail_counter, check_time;
static const SimRef g1 = XP("sim/operation/failures/rel_ss_dgy"), g2 = XP("sim/operation/failures/rel_cop_dgy");
void init() { fail_counter = 0; check_time = rnd_int(15, 30); }
void update() {
  double passed = dt();
  if (G(D_tu154b2_crew_ismaster) == 1) return;
  static double off_last = -1;
  const bool clr = fail_off_edge(off_last, G(D_failures_failures_enabled));
  double F = G(D_failures_failures_enabled);
  F = F * 0.05 * std::pow(4.0, F * 0.5);
  if (F > 0) {
    fail_counter += passed;
    if (fail_counter > check_time) {
      fail_counter = 0; check_time = rnd_int(15, 30);
      double p = 0.0001 * F * 0.3;
      if (g1() != 6) g1.put(b2i(rnd01() < p) * 6);
      if (g2() != 6) g2.put(b2i(rnd01() < p) * 6);
      if (G(D_failures_tks_km1_fail) != 1) P(D_failures_tks_km1_fail, b2i(rnd01() < p));
      if (G(D_failures_tks_km2_fail) != 1) P(D_failures_tks_km2_fail, b2i(rnd01() < p));
      if (G(D_failures_tks_bgmk1_fail) != 1) P(D_failures_tks_bgmk1_fail, b2i(rnd01() < p));
      if (G(D_failures_tks_bgmk2_fail) != 1) P(D_failures_tks_bgmk2_fail, b2i(rnd01() < p));
    }
  } else {
    fail_counter = 0;
    if (clr) { g1.put(0); g2.put(0); }
    if (clr) P(D_failures_tks_km1_fail, 0); if (clr) { P(D_failures_tks_km2_fail, 0); P(D_failures_tks_bgmk1_fail, 0); P(D_failures_tks_bgmk2_fail, 0); }
  }
}
}}}
