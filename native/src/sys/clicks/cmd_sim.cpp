// Tu-154M native, CLICKS: X-Plane sim/... commands the cockpit sends, with the xp154 overrides, 1:1.
//   main_panel/absu/absu_mode.lua:286  sim/engines/TOGA_power, :323 sim/autopilot/fdir_toggle (registered when
//                                      ismaster ~= 1 at load; handlers return 1 = X-Plane runs the command too)
//   lights_system/light_commands.lua:86 sim/lights/landing_lights_on / _off (return 0 = consumed)
// No xp154 handler (X-Plane's own command; core maps it to MSFS, sim_dref_map.json "cmds", TEST-3):
//   sim/FMS/CDU_popup, sim/radios/obs1_up|down, obs2_up|down, sim/view/flashlight_wht.
#include "clicks.h"
#include "clicks_state.h"

namespace t154 {
namespace clicks {

static AbsuCmdState A;
AbsuCmdState &absu_cmd_state() { return A; }
static D s_toga, s_roll_main, s_pitch_main, s_land_L, s_land_R;

// SASL phase 1 (continue) arms TOGA; begin and end clear toga_comm (xp154 as written)
static void toga_hnd(Phase phase, double, void *) {
  if (phase == 1) {
    A.TOGA_mode = true;
    A.TOGA_button = true;
    set(s_toga, 1);
  } else {
    set(s_toga, 0);
    A.TOGA_button = false;
  }
  sim_pass("sim/engines/TOGA_power", phase);
}
static void fdir_hnd(Phase phase, double, void *) {
  if (phase == 0) {
    if (get(s_roll_main) == 2) set(s_roll_main, 1);
    if (get(s_pitch_main) == 2) set(s_pitch_main, 1);
    A.AP_button = true;
  } else if (phase == 1) A.AP_button = true;
  else A.AP_button = false;
  sim_pass("sim/autopilot/fdir_toggle", phase);
}
static void land_up(Phase phase, double, void *) {
  if (phase == 0) {
    double a = get(s_land_L) + 1;
    if (a > 1) a = 1;
    set(s_land_L, a);
    set(s_land_R, a);
  }
}
static void land_dn(Phase phase, double, void *) {
  if (phase == 0) {
    double a = get(s_land_L) - 1;
    if (a < -1) a = -1;
    set(s_land_L, a);
    set(s_land_R, a);
  }
}

static void sim_init() {
  s_toga = dref("tu154b2/custom/absu/toga_comm");
  s_roll_main = dref("tu154b2/custom/absu/roll_main_mode");
  s_pitch_main = dref("tu154b2/custom/absu/pitch_main_mode");
  s_land_L = dref("tu154b2/custom/lights/landing_mode_set_L");
  s_land_R = dref("tu154b2/custom/lights/landing_mode_set_R");
  A = {false, false, false};
  if (!participant()) {
    simcmd("sim/engines/TOGA_power", toga_hnd);
    note("sim/engines/TOGA_power", "simcmd", "sasl/Custom Module/main_panel/absu/absu_mode.lua:305 (pass-through)");
    simcmd("sim/autopilot/fdir_toggle", fdir_hnd);
    note("sim/autopilot/fdir_toggle", "simcmd", "sasl/Custom Module/main_panel/absu/absu_mode.lua:325 (pass-through)");
  }
  simcmd("sim/lights/landing_lights_on", land_up);
  note("sim/lights/landing_lights_on", "simcmd", "sasl/Custom Module/lights_system/light_commands.lua:88 (consumed)");
  simcmd("sim/lights/landing_lights_off", land_dn);
  note("sim/lights/landing_lights_off", "simcmd", "sasl/Custom Module/lights_system/light_commands.lua:105 (consumed)");
  static const char *PASS[] = {"sim/FMS/CDU_popup", "sim/radios/obs1_up", "sim/radios/obs1_down", "sim/radios/obs2_up",
                               "sim/radios/obs2_down", "sim/view/flashlight_wht"};
  for (const char *p : PASS) note(p, "simpass", "no xp154 handler: X-Plane command (core sim map, TEST-3)");
}
CLICKS_PART(cmd_sim, 400, sim_init, nullptr)

}  // namespace clicks
}  // namespace t154
