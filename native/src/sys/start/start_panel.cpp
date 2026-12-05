// Tu-154M native: port of xp154 Custom Module/start_system/start_panel.lua (APD lamps, starter air pressure gauge).
// Component 1 of start_system (order 191). Not here: the switch / button click sounds (sounds port, stream SND).
#include "../engines/eng_util.h"

namespace t154 { namespace start_panel {
using namespace eu;

static double passed, apd_1_timeout, apd_2_timeout, apd_3_timeout, start_press_act;

static void lamps() {
  const double lamps_brt =
      fmax2((fmax2(get(D_elec_bus27_volt_left), get(D_elec_bus27_volt_right)) - 10) / 18.5, 0);
  if ((get(D_start_apd_working_1) == 1 || get(D_engines_airstart) == 1) && apd_1_timeout < 1) apd_1_timeout = 1;
  else if (apd_1_timeout > 0 && get(D_start_apd_working_1) == 0) apd_1_timeout = apd_1_timeout - passed / 2;

  if (get(D_start_apd_working_2) == 1 && apd_2_timeout < 1) apd_2_timeout = 1;
  else if (apd_2_timeout > 0 && get(D_start_apd_working_2) == 0) apd_2_timeout = apd_2_timeout - passed / 2;

  if (get(D_start_apd_working_3) == 1 && apd_3_timeout < 1) apd_3_timeout = 1;
  else if (apd_3_timeout > 0 && get(D_start_apd_working_3) == 0) apd_3_timeout = apd_3_timeout - passed / 2;

  put(D_lights_small_apd_work_1, b2i(apd_1_timeout > 0) * lamps_brt);
  put(D_lights_small_apd_work_2, b2i(apd_2_timeout > 0) * lamps_brt);
  put(D_lights_small_apd_work_3, b2i(apd_3_timeout > 0) * lamps_brt);
}

static void init() { passed = 0; apd_1_timeout = apd_2_timeout = apd_3_timeout = 0; start_press_act = 0; }

static void update() {
  passed = get(D_time_frame_time);
  lamps();
  double start_press = 0;
  if (get(D_elec_bus36_volt_left) > 30 && get(D_elec_bus36_volt_right) > 30) start_press = get(D_start_starter_pressure);
  start_press_act = start_press_act + (start_press - start_press_act) * passed * 2;
  put(D_gauges_eng_starter_press, start_press_act);
}

}}  // namespace t154::start_panel

T154_SYSTEM(start_panel, 191, ::t154::start_panel::init, ::t154::start_panel::update)
