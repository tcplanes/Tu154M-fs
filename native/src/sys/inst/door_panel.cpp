// Tu-154M native, INST: port of xp154 main_panel/door_panel.lua (door / hatch / nosewheel / booster lamps).
#include "inst.h"
namespace t154 { namespace inst { namespace door_panel {
static double d1, d2, d3, d4, d5;
void init() { d1 = d2 = d3 = d4 = d5 = 0; }
void update() {
  double dn = 1 - G(D_lights_day_night_set) * 0.25;
  double tb = G(D_buttons_lamp_test_doors) * std::fmax((G(D_elec_bus27_volt_right) - 10) / 18.5, 0);
  double brt = std::fmax((std::fmax(G(D_elec_bus27_volt_left), G(D_elec_bus27_volt_right)) - 10) / 18.5, 0);
  P(D_lights_other_hatches, std::fmax(0 * brt * dn, tb));
  if (G(D_switchers_nosewheel_turn_sel) > 0) {
    d1 = b2i(G(D_anim_pax_door_1) > 0); d2 = b2i(G(D_anim_pax_door_2) > 0); d3 = b2i(G(D_anim_pax_door_3) > 0);
    d4 = b2i(G(D_anim_cargo_1) > 0); d5 = b2i(G(D_anim_cargo_2) > 0);
  } else {
    d1 = std::fmin(d1, 1 - b2i(G(D_anim_pax_door_1) == 0)); d2 = std::fmin(d2, 1 - b2i(G(D_anim_pax_door_2) == 0));
    d3 = std::fmin(d3, 1 - b2i(G(D_anim_pax_door_3) == 0)); d4 = std::fmin(d4, 1 - b2i(G(D_anim_cargo_1) == 0));
    d5 = std::fmin(d5, 1 - b2i(G(D_anim_cargo_2) == 0));
  }
  P(D_lights_left_front_pax_door, std::fmax(d1 * brt * dn, tb));
  P(D_lights_left_mid_pax_door, std::fmax(d2 * brt * dn, tb));
  P(D_lights_right_mid_pax_door, std::fmax(d3 * brt * dn, tb));
  P(D_lights_cargo_front_door, std::fmax(d4 * brt * dn, tb));
  P(D_lights_cargo_back_door, std::fmax(d5 * brt * dn, tb));
  P(D_lights_turn63_lamp, std::fmax(G(D_switchers_nosewheel_turn_sel) * G(D_switchers_nosewheel_turn_enable) * brt * dn, tb));
  P(D_lights_nosewheel_turn_off, std::fmax((1 - G(D_switchers_nosewheel_turn_enable)) * brt * dn, tb));
  P(D_lights_busters_off, std::fmax(G(D_switchers_console_busters_cap) * brt * dn, tb));
}
}}}
