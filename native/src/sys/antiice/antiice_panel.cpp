// Tu-154M native, stream ENV: port of xp154 Custom Module/antiice/antiice_panel.lua (component 1 of antiice).
// What is left after the CLICKS stream (startup switch reset) and the sound port (switch sounds): the wing / stab
// tube temperature gauges (low-pass) and the panel lamps.
#include "../../core/t154.h"
#include "../anim/env_util.h"

namespace t154 { namespace antiice_panel {
using namespace env;

static double stab_temp_act, wing_tem_act;

static void init() { stab_temp_act = wing_tem_act = 0; }

static void update() {
  const double passed = get(D_time_frame_time);
  // gauges
  stab_temp_act = stab_temp_act + (get(D_antiice_stab_heat_t) - stab_temp_act) * passed * 5;
  wing_tem_act = wing_tem_act + (get(D_antiice_wing_heat_t) - wing_tem_act) * passed * 5;
  put(D_gauges_eng_stab_temp, stab_temp_act);
  put(D_gauges_eng_wing_temp, wing_tem_act);
  // lamps
  const double b = get(D_elec_bus27_volt_left) > get(D_elec_bus27_volt_right) ? get(D_elec_bus27_volt_left)
                                                                               : get(D_elec_bus27_volt_right);
  double lamps_brt = (b - 10) / 18.5;
  if (!(lamps_brt > 0)) lamps_brt = 0;
  put(D_lights_small_heat_ok_1,
      sim("sim/operation/failures/rel_ice_pitot_heat1") < 6 && get(D_switchers_ovhd_pitot_heat_1) == -1 ? lamps_brt : 0);
  put(D_lights_small_heat_ok_2,
      sim("sim/operation/failures/rel_ice_pitot_heat2") < 6 && get(D_switchers_ovhd_pitot_heat_2) == -1 ? lamps_brt : 0);
  put(D_lights_small_heat_ok_3, sim("sim/operation/failures/rel_ice_pitot_heat_stby") < 6 &&
                                        get(D_switchers_ovhd_pitot_heat_3) == -1 ? lamps_brt : 0);
  put(D_lights_small_soi_work, get(D_antiice_ice_detect_ok) * lamps_brt);
  put(D_lights_small_soi_ice_detected, get(D_antiice_ice_detected) * lamps_brt);
  put(D_lights_small_antiice_slats, get(D_antiice_slat_heating) * lamps_brt);
  put(D_lights_small_antiice_eng_1, get(D_antiice_eng_heat_open_1) == 1 ? lamps_brt : 0);
  put(D_lights_small_antiice_eng_2, get(D_antiice_eng_heat_open_2) == 1 ? lamps_brt : 0);
  put(D_lights_small_antiice_eng_3, get(D_antiice_eng_heat_open_3) == 1 ? lamps_brt : 0);
  put(D_lights_small_antiice_wings, get(D_antiice_stab_heat_open) == 1 ? lamps_brt : 0);
}

}}  // namespace t154::antiice_panel

T154_SYSTEM(antiice_panel, 221, ::t154::antiice_panel::init, ::t154::antiice_panel::update)
