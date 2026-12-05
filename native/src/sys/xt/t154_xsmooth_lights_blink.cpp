// xp154 xtlua/init/scripts/T154.xsmooth_lights_blink: blinking + smooth lamps for slats / stabilizer / TO rudder /
// TO elevator (sim/custom/lights/*_new).
#include "xt.h"

namespace t154 {
namespace xt {
namespace {

double lit_slats_blinks, lit_stab_blinks, lit_toelev_blinks, slats_loc, slats_delta, stab_loc, stab_delta, bus27;
double pp_stab, pp_stab_r, pp_slat, pp_slat_r, pp_torud, pp_torud_r, pp_toelev, pp_toelev_r;

// xp154 ping-pong block: count 0 -> 10 -> 0 at 60/s while active; blinks 2 above 5 else 1
double ping(double &pp, double &round, double passed) {
  if (pp < 10 && round < 1) pp = pp + 60 * passed;
  else round = 1;
  if (pp > 0 && round > 0) pp = pp - 60 * passed;
  else round = 0;
  return pp > 5 ? 2 : 1;
}

void blinks_lights() {
  const double passed = xg(D_time_frame_time);
  if (xg(D_elec_bus27_volt_left) > 5) bus27 = 1;
  else if (xg(D_elec_bus27_volt_right) > 5) bus27 = 1;
  else bus27 = 0;
  slats_delta = sim("sim/flightmodel2/controls/slat1_deploy_ratio") - slats_loc;
  stab_delta = sim("sim/flightmodel2/controls/stabilizer_deflection_degrees") - stab_loc;
  if (slats_delta > 0) slats_loc = slats_loc + std::fabs(slats_delta) * 0.015;
  else slats_loc = slats_loc - std::fabs(slats_delta) * 0.015;
  if (stab_delta > 0) stab_loc = stab_loc + std::fabs(stab_delta) * 0.035;
  else stab_loc = stab_loc - std::fabs(stab_delta) * 0.035;

  if ((stab_delta > 0.04 || stab_delta < -0.04) && bus27 > 0) lit_stab_blinks = ping(pp_stab, pp_stab_r, passed);
  else { pp_stab = 0; pp_stab_r = 0; lit_stab_blinks = 0; }
  if ((slats_delta > 0.04 || slats_delta < -0.04) && bus27 > 0) lit_slats_blinks = ping(pp_slat, pp_slat_r, passed);
  else { pp_slat = 0; pp_slat_r = 0; lit_slats_blinks = 0; }
  const double torud = xg(D_controls_control_force_pos_rud);
  if (torud > 0.01 && torud < 0.99 && bus27 > 0) xs(D_simc_test, ping(pp_torud, pp_torud_r, passed));
  else { pp_torud = 0; pp_torud_r = 0; xs(D_simc_test, 0); }
  const double toelev = xg(D_controls_control_force_pos);
  if (toelev > 0.01 && toelev < 0.99 && bus27 > 0) lit_toelev_blinks = ping(pp_toelev, pp_toelev_r, passed);
  else { pp_toelev = 0; pp_toelev_r = 0; lit_toelev_blinks = 0; }
}

double smooth_light_blink(double orig_lit, double new_lit, double blink_mod) {
  const double passed = xg(D_time_frame_time);
  if (orig_lit == 0 && new_lit == 0 && blink_mod == 0) return 0;
  if (blink_mod > 0 && xg(D_buttons_lamp_test_front) < 1) {
    double l = new_lit * 10;
    if (blink_mod > 1) {
      if (l < 10) l = std::floor(l + 120 * passed);
      else l = 10;
    } else if (l > 2) l = std::floor(l - 120 * passed);
    return l * 0.1;
  }
  double l = new_lit * 10, o = orig_lit * 10;
  if (o > l && l < 10) l = std::floor(l + 120 * passed);
  else if (o == 0 && l > 0) l = std::floor(l - 120 * passed);
  return l * 0.1;
}

void after() {
  xs(D_simc_lights_slats_extended_new, smooth_light_blink(xg(D_lights_slats_extended), xg(D_simc_lights_slats_extended_new), lit_slats_blinks));
  xs(D_simc_lights_stab_work_new, smooth_light_blink(xg(D_lights_stab_work), xg(D_simc_lights_stab_work_new), lit_stab_blinks));
  xs(D_simc_lights_to_rudder_new, smooth_light_blink(xg(D_lights_to_rudder), xg(D_simc_lights_to_rudder_new), xg(D_simc_test)));
  xs(D_simc_lights_to_elevator_new, smooth_light_blink(xg(D_lights_to_elevator), xg(D_simc_lights_to_elevator_new), lit_toelev_blinks));
  blinks_lights();
}
void chunk() {
  lit_slats_blinks = lit_stab_blinks = lit_toelev_blinks = slats_loc = slats_delta = stab_loc = stab_delta = bus27 = 0;
  pp_stab = pp_stab_r = pp_slat = pp_slat_r = pp_torud = pp_torud_r = pp_toelev = pp_toelev_r = 0;
}

}  // namespace
T154_XT_SCRIPT(xsmooth_blink, "T154.xsmooth_lights_blink", P_XSMOOTH_BLINK, chunk, nullptr, nullptr, after)
}  // namespace xt
}  // namespace t154
