// Tu-154M native: port of xp154 Custom Module/electric_system/electric_fails.lua.
// Random electric failures (failures_enabled), VU burn-out from long overload, reset of all failures when disabled.
#include "elec_util.h"

namespace t154 { namespace elec { namespace fails {

static double vu_timer[3];
static double fail_counter = 0;
static double check_time = 15;

static const D kFails[] = {
  D_failures_bat_1_fail, D_failures_bat_2_fail, D_failures_bat_3_fail, D_failures_bat_4_fail,
  D_failures_bat_1_kz, D_failures_bat_2_kz, D_failures_bat_3_kz, D_failures_bat_4_kz,
  D_failures_vu1_fail, D_failures_vu2_fail, D_failures_vu3_fail,
  D_failures_tr1_fail, D_failures_tr2_fail, D_failures_pts250_1_fail, D_failures_pts250_2_fail, D_failures_inv115_fail,
};
static const char *const kSimFails[3] = {"sim/operation/failures/rel_genera0", "sim/operation/failures/rel_genera1",
                                         "sim/operation/failures/rel_genera2"};
static const D kFails2[] = {
  D_failures_gen_dist_fail, D_failures_gen_1_regulator_fail, D_failures_gen_2_regulator_fail,
  D_failures_gen_3_regulator_fail, D_failures_gen_4_regulator_fail, D_failures_gpu_regulator_fail,
  D_failures_tr1_switch_fail, D_failures_tr2_switch_fail,
};
static const D kVuAmp[3] = {D_elec_vu1_amp, D_elec_vu2_amp, D_elec_vu_res_amp};
static const D kVuFail[3] = {D_failures_vu1_fail, D_failures_vu2_fail, D_failures_vu3_fail};

static void init() {
  vu_timer[0] = vu_timer[1] = vu_timer[2] = 0;
  fail_counter = 0;
  check_time = rnd_int(15, 30);
}

static void update() {
  const double passed = dt();
  if (!master()) return;
  double FAIL = get(D_failures_failures_enabled);
  FAIL = FAIL * 0.05 * std::pow(4.0, FAIL * 0.5);
  if (FAIL > 0) {
    fail_counter = fail_counter + passed;
    if (fail_counter > check_time) {
      fail_counter = 0;
      check_time = rnd_int(15, 30);
      const double p = 0.00001 * FAIL * 0.3;
      // same order as xp154 (one random draw per failure not yet active)
      for (D id : kFails) if (get(id) != 1) setf(id, b2i(rnd() < p) * 1);
      for (int i = 0; i < 3; i++) if (sim(kSimFails[i]) != 1) simsetf(kSimFails[i], b2i(rnd() < p) * 1);
      for (D id : kFails2) if (get(id) != 1) setf(id, b2i(rnd() < p) * 1);
    }
    // VU burn-out: 300 A for 3 min, > 400 A in about 5 s
    for (int i = 0; i < 3; i++) {
      const double a = get(kVuAmp[i]);
      if (a > 300) vu_timer[i] = vu_timer[i] + passed * (a - 297.5) * 0.4;
      else if (vu_timer[i] > 0) vu_timer[i] = vu_timer[i] - passed * 3;
      if (vu_timer[i] > 180) setf(kVuFail[i], 1);
    }
  } else {
    fail_counter = 0;
    for (D id : kFails) setf(id, 0);
    for (int i = 0; i < 3; i++) simsetf(kSimFails[i], 0);
    for (D id : kFails2) setf(id, 0);
  }
}

}  // namespace fails
}  // namespace elec
}  // namespace t154

T154_SYSTEM(elec_fails, 127, ::t154::elec::fails::init, ::t154::elec::fails::update)
