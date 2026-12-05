// Tu-154M native: port of xp154 Custom Module/lights_system/light_fails.lua.
// Landing lamp wear (switch position time vs a random life) and random lamp / nav / beacon failures.
#include "../electric/elec_util.h"

namespace t154 { namespace lights { namespace fails {

using namespace ::t154::elec;

static const double time_table[][2] = {{-5000, -2}, {0, -2}, {0.6, -0.5}, {1.5, 1}, {1000, 1}};
static const D kFail[4] = {D_failures_lan_lamp_fail_FL, D_failures_lan_lamp_fail_FR, D_failures_lan_lamp_fail_WL,
                           D_failures_lan_lamp_fail_WR};
static const int kSimIdx[4] = {7, 6, 5, 4};
static double timeToFail[4], timer[4];
static double fail_counter = 0, check_time = 15;

static void init() {
  for (int i = 0; i < 4; i++) { timeToFail[i] = (5 + rnd_int(1, 5)) * 60; timer[i] = 0; }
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
    for (int i = 0; i < 4; i++)
      timer[i] = timer[i] + interp(time_table, sim("sim/cockpit2/switches/landing_lights_switch", kSimIdx[i])) * passed;
    for (int i = 0; i < 4; i++) if (timer[i] > timeToFail[i]) setf(kFail[i], 1);
    for (int i = 0; i < 4; i++) if (timer[i] < 0) timer[i] = 0;
    if (fail_counter > check_time) {
      fail_counter = 0;
      check_time = rnd_int(15, 30);
      const double p = 0.00001 * FAIL * 0.3;
      for (int i = 0; i < 4; i++) if (get(kFail[i]) != 1) setf(kFail[i], b2i(rnd() < p) * 1);
      if (sim("sim/operation/failures/rel_lites_nav") != 6)
        simsetf("sim/operation/failures/rel_lites_nav", b2i(rnd() < p) * 6);
      if (sim("sim/operation/failures/rel_lites_beac") != 6)
        simsetf("sim/operation/failures/rel_lites_beac", b2i(rnd() < p) * 6);
    }
  } else {
    fail_counter = 0;
    for (int i = 0; i < 4; i++) setf(kFail[i], 0);
    simsetf("sim/operation/failures/rel_lites_nav", 0);
    simsetf("sim/operation/failures/rel_lites_beac", 0);
  }
}

}  // namespace fails
}  // namespace lights
}  // namespace t154

T154_SYSTEM(lights_fails, 134, ::t154::lights::fails::init, ::t154::lights::fails::update)
