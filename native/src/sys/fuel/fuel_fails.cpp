// Tu-154M native: port of xp154 Custom Module/fuel_system/fuel_fails.lua (random fuel-system failures: transfer, auto,
// level, staged tank pump failures, fuel meters). Component 5 of fuel_system (order 165).
#include "../engines/eng_util.h"

namespace t154 { namespace fuel_fails {
using namespace eu;

static double fail_counter, check_time;

static void init() {
  fail_counter = 0;
  check_time = lrandom(15, 30);
}

// pumps fail one after another: the count field holds how many of n pumps are failed
static void staged(D d, int n, double p) {
  const double cur = get(d);
  double s[4];
  for (int k = 0; k < n; k++) s[k] = b2i(cur >= k + 1);
  for (int k = 0; k < n; k++)
    if (s[k] != 1) { s[k] = b2i(lrandom() < p); break; }
  double sum = 0;
  for (int k = 0; k < n; k++) sum += s[k];
  put(d, sum);
}

static const D kSimple1[3] = {D_failures_fuel_porc_fail, D_failures_fuel_auto_fail, D_failures_fuel_level_fail};
static const D kMeters[7] = {D_failures_fuel_meter_2l_fail, D_failures_fuel_meter_2r_fail, D_failures_fuel_meter_3l_fail,
                             D_failures_fuel_meter_3r_fail, D_failures_fuel_meter_1_fail,  D_failures_fuel_meter_4_fail,
                             D_failures_fuel_meter_summ};
static const D kPumps[6] = {D_failures_fuel_pump_2l_fail, D_failures_fuel_pump_2r_fail, D_failures_fuel_pump_3l_fail,
                            D_failures_fuel_pump_3r_fail, D_failures_fuel_pump_1_fail,  D_failures_fuel_pump_4_fail};

static void update() {
  const double passed = get(D_time_frame_time);
  if (get(D_tu154b2_crew_ismaster) == 1) return;
  double FAIL = get(D_failures_failures_enabled);
  FAIL = FAIL * 0.05 * std::pow(4, FAIL * 0.5);
  if (FAIL > 0) {
    fail_counter = fail_counter + passed;
    if (fail_counter > check_time) {
      fail_counter = 0;
      check_time = lrandom(15, 30);
      const double p = 0.00001 * FAIL * 0.3;
      for (D d : kSimple1)
        if (get(d) != 1) put(d, b2i(lrandom() < p));
      staged(D_failures_fuel_pump_2l_fail, 2, p);
      staged(D_failures_fuel_pump_2r_fail, 2, p);
      staged(D_failures_fuel_pump_3l_fail, 3, p);
      staged(D_failures_fuel_pump_3r_fail, 3, p);
      staged(D_failures_fuel_pump_1_fail, 4, p);
      staged(D_failures_fuel_pump_4_fail, 2, p);
      for (D d : kMeters)
        if (get(d) != 1) put(d, b2i(lrandom() < p));
    }
  } else {
    fail_counter = 0;
    for (D d : kSimple1) put(d, 0);
    for (D d : kPumps) put(d, 0);
    for (D d : kMeters) put(d, 0);
  }
}

}}  // namespace t154::fuel_fails

T154_SYSTEM(fuel_fails, 165, ::t154::fuel_fails::init, ::t154::fuel_fails::update)
