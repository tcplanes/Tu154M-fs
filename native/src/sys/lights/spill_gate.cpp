#include "../electric/elec_util.h"

namespace t154 { namespace lights { namespace spill {

static const double UP = 7.0, DOWN = 5.0;
static double next_t = -1;

static void init() {
  next_t = -1;
  if (sim("sim/graphics/scenery/sun_pitch_degrees") > UP) set(D_lights_spill_day, 1);
}

static void update() {
  const double t = sim("sim/time/total_running_time_sec");
  if (t < next_t && next_t - t < 1) return;
  next_t = t + 0.5;
  const double s = sim("sim/graphics/scenery/sun_pitch_degrees");
  const double v = get(D_lights_spill_day);
  if (v == 0 && s > UP) set(D_lights_spill_day, 1);
  else if (v == 1 && s < DOWN) set(D_lights_spill_day, 0);
}

}
}
}

T154_SYSTEM(spill_gate, 330, ::t154::lights::spill::init, ::t154::lights::spill::update)
