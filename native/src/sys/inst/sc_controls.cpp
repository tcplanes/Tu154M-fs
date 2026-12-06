// Tu-154M native, INST: port of xp154 main_panel/sc_controls.lua (CockpitSync control copies).
// crew_throttle.lua bridge: crewsc/throttle/* datarefs do not exist in MSFS -> active() false (standalone path).
#include "inst.h"
namespace t154 { double steer_input(); namespace inst { namespace sc_controls {
static bool conr_last;
static const SimRef yp = XP("sim/cockpit2/controls/yoke_pitch_ratio"), yr = XP("sim/cockpit2/controls/yoke_roll_ratio"),
  yh = XP("sim/cockpit2/controls/yoke_heading_ratio"), t0 = XPI("sim/flightmodel/engine/ENGN_thro", 0),
  t1 = XPI("sim/flightmodel/engine/ENGN_thro", 1), t2 = XPI("sim/flightmodel/engine/ENGN_thro", 2),
  ovr = XP("sim/operation/override/override_wheel_steer");
void init() { conr_last = true; ovr.put(0); }
void update() {
  bool has = G(D_tu154b2_crew_hascontrol_1) != 1;
  bool other = G(D_SC_control_thro_other) == 1;
  if (conr_last != has) P(D_SC_control_thro_other, 0);
  if (has) {
    P(D_SC_yoke_pitch_ratio, yp()); P(D_SC_yoke_roll_ratio, yr()); P(D_SC_yoke_heading_ratio, yh());
    P(D_SC_gear_tire_steer_command_deg, steer_input());   // GitHub #9: joy axis 37 is not mapped in MSFS (was 0)
  }
  conr_last = has;
  bool allowed = (!has && other) || (has && !other) || G(D_tu154b2_crew_ismaster) == 0;
  if (allowed) { P(D_SC_engine_ENGN_thro_0, t0()); P(D_SC_engine_ENGN_thro_1, t1()); P(D_SC_engine_ENGN_thro_2, t2()); }
}
}}}
