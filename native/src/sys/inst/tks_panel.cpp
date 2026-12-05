// Tu-154M native, INST: port of xp154 main_panel/tks/tks_panel.lua (TKS panel lamps; switch sounds -> SND stream).
#include "inst.h"
namespace t154 { namespace inst { namespace tks_panel {
void init() {}
void update() {
  double brt = std::fmax((std::fmax(G(D_elec_bus27_volt_left), G(D_elec_bus27_volt_right)) - 10) / 18.5, 0);
  P(D_lights_small_tks_main_fail, std::fmax(G(D_tks_ga1_tilt) * brt, 0));
  P(D_lights_small_tks_contr_fail, std::fmax(G(D_tks_ga2_tilt) * brt, 0));
  double tb = G(D_buttons_lamp_test_front) * std::fmax(G(D_elec_bus27_volt_right) - 10 / 18.5, 0);   // xp154 precedence
  double dn = 1 - G(D_lights_day_night_set) * 0.25;
  double b2 = brt * dn;
  P(D_lights_ga_main_fail, std::fmax(b2i(G(D_tks_fail_left) == 1) * b2, tb));
  P(D_lights_ga_reserve_fail, std::fmax(b2i(G(D_tks_fail_right) == 1) * b2, tb));
}
}}}
