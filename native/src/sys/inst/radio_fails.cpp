#include "inst.h"
namespace t154 { namespace inst { namespace radio_fails {
static const SimRef adf1 = XP("sim/operation/failures/rel_adf1"), adf2 = XP("sim/operation/failures/rel_adf2");
static double fail_counter, check_time;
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
      double p = 0.00001 * F * 0.3;
      if (adf1() != 6) adf1.put(b2i(rnd01() < p) * 6);
      if (adf2() != 6) adf2.put(b2i(rnd01() < p) * 6);
      const D ids[5] = {D_failures_nav1_fail, D_failures_nav2_fail, D_failures_dme1_fail, D_failures_dme2_fail, D_failures_mrp_fail};
      for (D id : ids) if (G(id) != 1) PB(id, rnd01() < p);
    }
  } else {
    fail_counter = 0;
    if (clr) { adf1.put(0); adf2.put(0); }
    if (clr) P(D_failures_nav1_fail, 0); if (clr) { P(D_failures_nav2_fail, 0); P(D_failures_dme1_fail, 0); P(D_failures_dme2_fail, 0); P(D_failures_mrp_fail, 0); }
  }
}
}}}
