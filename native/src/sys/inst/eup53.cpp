// Tu-154M native, INST: port of xp154 main_panel/eup53.lua (EUP-53 turn and slip indicator).
#include "inst.h"
namespace t154 { namespace inst { namespace eup53 {
static double slip_act, turn_act;
static const SimRef turn = XP("sim/cockpit2/gauges/indicators/turn_rate_heading_deg_pilot"), slip = XP("sim/flightmodel/misc/slip"),
  fail = XP("sim/operation/failures/rel_ss_tsi"), ias = XP("sim/flightmodel/position/indicated_airspeed");
void init() { slip_act = turn_act = 0; }
void update() {
  bool MASTER = G(D_tu154b2_crew_ismaster) != 1;
  double passed = dt();
  // 03/12 user: the ball (EUP-53 + both KPP horizons) wandered left/right on the ground. The source is MSFS INCIDENCE BETA
  // (sideslip angle = direction of the airflow), which is meaningless at taxi speeds and swings to the stops in light
  // wind. Fade it in from 30 to 60 kt IAS; below that the ball stays centred.
  double w = clampv((ias() - 30) / 30, 0, 1);
  slip_act = slip_act + (slip() * w - slip_act) * passed * 0.8;
  slip_act = clampv(slip_act, -7, 7);
  if (MASTER) P(D_gauges_misc_slip_rate_ind, slip_act);
  bool power = G(D_elec_bus27_volt_left) > 13 && G(D_switchers_ovhd_eup_on) == 1 && fail() < 6;
  double need = power ? turn() * 1.5 : 0;
  turn_act = turn_act + (need - turn_act) * passed * 2;
  turn_act = clampv(turn_act, -50, 50);
  if (MASTER) P(D_gauges_misc_turn_rate_ind, turn_act);
}
}}}
