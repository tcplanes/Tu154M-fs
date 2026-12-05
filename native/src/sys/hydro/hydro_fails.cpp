// Tu-154M native: port of xp154 Custom Module/hydro_system/hydro_fails.lua (component 3 of `hydro_system`).
// Random hydraulic failures while failures are enabled; with failures off every failure is cleared and the system
// fluid quantities are refilled (58 / 58 / 45 l) every frame.
#include "../../core/t154.h"
#include "../controls/af_util.h"

namespace t154 { namespace hydro_fails {
using namespace af;

static double fail_counter, check_time;

static const D kFails[] = {D_failures_hydro_leak_1,       D_failures_hydro_leak_2,       D_failures_hydro_leak_3,
                           D_failures_hydro_leak_4,       D_failures_hydro_pump_fail_11, D_failures_hydro_pump_fail_12,
                           D_failures_hydro_pump_fail_2,  D_failures_hydro_pump_fail_3,  D_failures_hydro_elec_fail_2,
                           D_failures_hydro_elec_fail_3};

static void init() {
  fail_counter = 0;
  check_time = rng().range(15, 30);
}

static void update() {
  const double passed = get(D_time_frame_time);
  if (get(D_tu154b2_crew_ismaster) == 1) return;
  const double FAIL = fail_k(get(D_failures_failures_enabled));
  if (FAIL > 0) {
    fail_counter = fail_counter + passed;
    if (fail_counter > check_time) {
      fail_counter = 0;
      check_time = rng().range(15, 30);
      for (D f : kFails)
        if (get(f) != 1) set(f, b2i(rng().next() < 0.00001 * FAIL * 0.3) * 1);
    }
  } else {
    fail_counter = 0;
    for (D f : kFails) set(f, 0);
    set(D_hydro_gs_qty_1, 58);
    set(D_hydro_gs_qty_2, 58);
    set(D_hydro_gs_qty_3, 45);
  }
}

}}  // namespace t154::hydro_fails

T154_SYSTEM(hydro_fails, 173, ::t154::hydro_fails::init, ::t154::hydro_fails::update)
