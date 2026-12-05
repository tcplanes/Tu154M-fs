// Tu-154M native, INST: port of xp154 main_panel/absu/absu_commands.lua (X-Plane autopilot commands mapped onto the
// ABSU panel buttons / handles; xp154 handlers return 0 = consumed). SASL phase: 0 begin, 1 continue, 2 end.
#include "../inst/inst.h"
namespace t154 { namespace absu { namespace commands {
using namespace ::t154::inst;
struct Btn { const char *cmd; D id; double on; };
static const Btn kBtn[] = {
  {"sim/autopilot/fdir_on", D_buttons_console_absu_stab, 1},
  {"sim/autopilot/autothrottle_toggle", D_buttons_console_absu_stab_speed, 1},
  {"sim/autopilot/heading", D_buttons_console_absu_zk, 1},
  {"sim/autopilot/NAV", D_buttons_console_absu_nvu, 1},
  {"sim/autopilot/airspeed_sync", D_buttons_console_absu_stab_v, 1},
  {"sim/autopilot/level_change", D_buttons_console_absu_stab_m, 1},
  {"sim/autopilot/altitude_hold", D_buttons_console_absu_stab_h, 1},
  {"sim/autopilot/glide_slope", D_buttons_console_absu_gs, 1},
  {"sim/autopilot/approach", D_buttons_console_absu_app, 1},
  {"sim/autopilot/nose_down", D_switchers_console_absu_pitch_wheel_dir, -1},
  {"sim/autopilot/nose_up", D_switchers_console_absu_pitch_wheel_dir, 1},
  {"sim/autopilot/airspeed_up", D_switchers_console_absu_speed_change, 1},
  {"sim/autopilot/airspeed_down", D_switchers_console_absu_speed_change, -1},
};
static void btn(Phase ph, void *ud) { const Btn *b = (const Btn *)ud; P(b->id, ph == 1 ? b->on : 0); }
static void wing_level(Phase ph, void *) { if (ph == 1) P(D_switchers_console_absu_turn_handle, 0); }
static void turn(Phase ph, void *ud) {
  if (ph != 0) return;
  double a = G(D_switchers_console_absu_turn_handle) + (ud ? 5 : -5);
  P(D_switchers_console_absu_turn_handle, clampv(a, -50, 50));
}
struct Pkp { D id; double d; };
static const Pkp kPkp[4] = {{D_gauges_compas_pkp_helper_course_L, -1}, {D_gauges_compas_pkp_helper_course_L, 1},
                            {D_gauges_compas_pkp_helper_course_R, -1}, {D_gauges_compas_pkp_helper_course_R, 1}};
static void pkp(Phase ph, void *ud) { if (ph == 1) { const Pkp *p = (const Pkp *)ud; P(p->id, G(p->id) + p->d); } }
void init() {
  for (const Btn &b : kBtn) on_sim_command(b.cmd, btn, (void *)&b);
  on_sim_command("sim/autopilot/wing_leveler", wing_level);
  on_sim_command("sim/autopilot/override_left", turn, nullptr);
  on_sim_command("sim/autopilot/override_right", turn, (void *)1);
  on_sim_command("sim/autopilot/heading_down", pkp, (void *)&kPkp[0]);
  on_sim_command("sim/autopilot/heading_up", pkp, (void *)&kPkp[1]);
  on_sim_command("sim/autopilot/heading_copilot_down", pkp, (void *)&kPkp[2]);
  on_sim_command("sim/autopilot/heading_copilot_up", pkp, (void *)&kPkp[3]);
}
}}}
