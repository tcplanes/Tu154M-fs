// Tu-154M native, INST: port of xp154 main_panel/misc_fails.lua. Random instrument failures, rolled every 15..30 s
// with failures enabled; everything is cleared when failures are disabled. The custom fails are 1, the X-Plane
// rel_* failures are 6. The rolls happen in xp154 order (math.random -> rnd01 / rnd_int).
#include "inst.h"
namespace t154 { namespace inst { namespace misc_fails {

static const D kCustom[20] = {
  D_failures_diss_fail, D_failures_nvu_fail, D_failures_radar_fail, D_failures_rsbn_fail, D_failures_taws_fail,
  D_failures_acs1_fail, D_failures_acs2_fail, D_failures_acs3_fail, D_failures_agr_fail, D_failures_bkk_fail,
  D_failures_bkk_fail_2, D_failures_pitot1, D_failures_pitot2, D_failures_static1, D_failures_static2,
  D_failures_mgv_fail, D_failures_rv1_fail, D_failures_rv2_fail, D_failures_AOA, D_failures_uvid15_fail};
static const SimRef kRel[9] = {
  XP("sim/operation/failures/rel_ss_alt"), XP("sim/operation/failures/rel_cop_alt"), XP("sim/operation/failures/rel_ss_tsi"),
  XP("sim/operation/failures/rel_adc_comp"), XP("sim/operation/failures/rel_ss_ahz"), XP("sim/operation/failures/rel_cop_ahz"),
  XP("sim/operation/failures/rel_stall_warn"), XP("sim/operation/failures/rel_ss_vvi"), XP("sim/operation/failures/rel_cop_vvi")};

static double fail_counter, check_time;

void init() { fail_counter = 0; check_time = rnd_int(15, 30); }

void update() {
  const double passed = dt();
  if (G(D_tu154b2_crew_ismaster) == 1) return;
  double FAIL = G(D_failures_failures_enabled);
  FAIL = FAIL * 0.05 * std::pow(4.0, FAIL * 0.5);
  if (FAIL > 0) {
    fail_counter += passed;
    if (fail_counter > check_time) {
      fail_counter = 0;
      check_time = rnd_int(15, 30);
      const double p = 0.00001 * FAIL * 0.3;
      for (D id : kCustom) if (G(id) != 1) P(id, b2i(rnd01() < p) * 1);
      for (const SimRef &r : kRel) if (r() != 6) r.put(b2i(rnd01() < p) * 6);
      if (G(D_failures_so72_fail) != 1) P(D_failures_so72_fail, b2i(rnd01() < p) * 1);
    }
  } else {
    fail_counter = 0;
    for (D id : kCustom) P(id, 0);
    for (const SimRef &r : kRel) r.put(0);
    P(D_failures_so72_fail, 0);
  }
}
}}}
