// Tu-154M native: port of xp154 Custom Module/lights_system/light_commands.lua.
// sim/lights/nav|strobe|spot_lights_toggle -> nav_lights_set / strobe_set / tail_light_set (toggle on BEGIN, consumed),
// sim/lights/landing_lights_toggle -> landing_ext_set_L/R. landing_lights_on / _off are in sys/clicks/cmd_sim.cpp.
#include "../electric/elec_util.h"

namespace t154 { namespace lights { namespace commands {

static void toggle(Phase ph, void *ud) {
  if (ph != BEGIN) return;
  const D id = (D)(intptr_t)ud;
  set(id, get(id) != 1 ? 1 : 0);
}

static void landing_toggle(Phase ph, void *) {
  if (ph != BEGIN) return;
  if (get(D_lights_landing_ext_set_L) != 1) {
    set(D_lights_landing_ext_set_L, 1);
    set(D_lights_landing_ext_set_R, 1);
  } else {
    set(D_lights_landing_ext_set_L, 0);
    set(D_lights_landing_ext_set_R, 0);
  }
}

static void init() {
  on_sim_command("sim/lights/nav_lights_toggle", toggle, (void *)(intptr_t)D_lights_nav_lights_set);
  on_sim_command("sim/lights/strobe_lights_toggle", toggle, (void *)(intptr_t)D_lights_strobe_set);
  on_sim_command("sim/lights/spot_lights_toggle", toggle, (void *)(intptr_t)D_lights_tail_light_set);
  on_sim_command("sim/lights/landing_lights_toggle", landing_toggle);
}

static void update() {}

}  // namespace commands
}  // namespace lights
}  // namespace t154

T154_SYSTEM(lights_commands, 130, ::t154::lights::commands::init, ::t154::lights::commands::update)
