// xp154 xtlua/init/scripts/T154.arm406/T154.arm406.lua (ARM-406 emergency locator panel lamps / self test).
#include "xt.h"

namespace t154 {
namespace xt {
namespace {

double bus27 = 0, test = 0, pressed = 0;

void arm() {
  if (xg(D_simc_arm406_dejur_contr) > 0) {
    xs(D_buttons_srpbz_but_down, 1);
    pressed = 1;
  }
  if (xg(D_simc_arm406_dejur_contr) < 1 && pressed > 0) {
    xs(D_buttons_srpbz_but_down, 0);
    pressed = 0;
  }
  bus27 = (xg(D_elec_bus27_volt_left) + xg(D_elec_bus27_volt_right) > 13) ? 1 : 0;
  xs(D_simc_arm406_test, (test > 2 && test < 3.4) ? 1 : 0);
  // xp154: `if bus27 and arm406 > 0` - bus27 is a number, always true in Lua
  if (xg(D_switchers_ovhd_arm406) > 0) {
    if (xg(D_simc_arm406_dejur_contr) > 0 && test < 0.5) test = 5;
    if (test > 0) {
      test = test - 0.5 * sp();
      xs(D_simc_arm406_arm_lit, 0);
      xs(D_lights_button_dejur_contr, 0);
      xs(D_lights_button_sound_off, 0);
    } else {
      xs(D_simc_arm406_avariya_lit, 0);
      xs(D_simc_arm406_arm_lit, 1);
      xs(D_lights_button_dejur_contr, 1);
      xs(D_lights_button_sound_off, 1);
    }
  } else {
    test = 5;
    xs(D_simc_arm406_avariya_lit, 0);
    xs(D_simc_arm406_arm_lit, 0);
    xs(D_lights_button_dejur_contr, 0);
    xs(D_lights_button_sound_off, 0);
  }
  xs(D_simc_arm406_otkaz_lit, (test > 3 && test < 4) ? 1 : 0);
  if (test > 1.4) {
    if (test < 4.8 && test > 4) xs(D_simc_arm406_avariya_lit, 1);
    else if (test < 3.5 && test > 2.7) xs(D_simc_arm406_avariya_lit, 1);
    else if (test < 2.2 && test > 1.7) xs(D_simc_arm406_avariya_lit, 1);
    else xs(D_simc_arm406_avariya_lit, 0);
  } else if (test > 0) {
    xs(D_simc_arm406_avariya_lit, 1);
  }
}
void chunk() { bus27 = 0; test = 0; pressed = 0; }

}  // namespace
T154_XT_SCRIPT(arm406, "T154.arm406", P_ARM406, chunk, nullptr, nullptr, arm)
}  // namespace xt
}  // namespace t154
