#include "../../core/t154.h"
#include "af_util.h"

namespace t154 { namespace nosewheel {
using namespace af;

static void init() {
  on_sim_command("sim/flight_controls/nwheel_steer_toggle", [](Phase ph, void *) {
    if (ph == BEGIN) set(D_switchers_nosewheel_turn_enable, get(D_switchers_nosewheel_turn_enable) != 1 ? 1 : 0);
  });
}

static void update() {
  if (get(D_tu154b2_crew_ismaster) == 1) return;
  const bool pbConnect = false;
  const double pbStart = 0;
  sim_set("sim/operation/override/override_wheel_steer", 1);
  const double turn_mode = get(D_switchers_nosewheel_turn_sel);
  const double press = mind(get(D_hydro_gs_press_2) / 200, 1);
  const double nws_on = get(D_switchers_nosewheel_turn_enable);
  const bool nws_power = (get(D_elec_bus27_volt_left) > 13 || get(D_elec_bus27_volt_right) > 13) && nws_on == 1 && press > 0.2;
  double wa1;
  if (nws_power || pbStart > 0) {
    sim_set("sim/cockpit2/controls/nosewheel_steer_on", 1);
    wa1 = (turn_mode == 0 ? 10 : 63) * press;
  } else {
    sim_set("sim/cockpit2/controls/nosewheel_steer_on", b2i(pbConnect));
    wa1 = pbStart * 63;
  }
  sim_set("sim/aircraft/gear/acf_nw_steerdeg1", wa1);

  const bool pedals = get(D_have_pedals) == 1;
  double tiller;
  if (!pbConnect) {
    if (turn_mode == 1 && pedals) {
      sim_set("sim/flightmodel2/gear/tire_steer_command_deg", get(D_SC_gear_tire_steer_command_deg) * wa1 * nws_on, 0);
      tiller = get(D_SC_gear_tire_steer_command_deg);
    } else {
      double yaw = get(D_SC_yoke_heading_ratio);
      if (turn_mode == 1) yaw = yaw * std::fabs(yaw);
      sim_set("sim/flightmodel2/gear/tire_steer_command_deg", yaw * wa1 * nws_on, 0);
      tiller = turn_mode == 1 ? get(D_SC_yoke_heading_ratio) : 0;
    }
  } else {
    tiller = 0;
  }
  set(D_controlls_nosewheel_lever, tiller);
  set(D_hydro_nosewheel_turn_power, b2i(nws_power));
  set(D_anim_tiller_pos, get(D_controlls_nosewheel_lever));
}

}}

T154_SYSTEM(nosewheel, 205, ::t154::nosewheel::init, ::t154::nosewheel::update)
