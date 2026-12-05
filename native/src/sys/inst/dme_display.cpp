// Tu-154M native, INST: logic half of xp154 main_panel/dme_display.lua (powered_1 / powered_2: DME mile / km lamps,
// written every frame from the display's draw callback in xp154). Digits / unlit ghosts -> GFX.
#include "inst.h"
namespace t154 { namespace inst { namespace dme_display {
void init() {}
static bool powered(D sd, D mk, D mile, D km) {
  bool pow = G(sd) == 1 && G(D_elec_bus36_volt_pts250_2) > 30 && G(D_elec_bus115_1_volt) > 100;
  double mode = G(mk);
  PB(mile, pow && mode == 0); PB(km, pow && mode == 1);
  return pow;
}
void update() {
  powered(D_switchers_ovhd_sd75_1_on, D_switchers_nav_1_mile_km, D_lights_small_dme_mile_left, D_lights_small_dme_km_left);
  powered(D_switchers_ovhd_sd75_2_on, D_switchers_nav_2_mile_km, D_lights_small_dme_mile_right, D_lights_small_dme_km_right);
}
}}}
