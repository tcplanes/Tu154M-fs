// Tu-154M native, INST: port of xp154 main_panel/absu/absu_indicator.lua (control surface position indicator needles).
#include "../inst/inst.h"
namespace t154 { namespace absu { namespace indicator {
using namespace ::t154::inst;
void init() {}
void update() {
  double power = G(D_absu_power_27);
  if (G(D_tu154b2_crew_ismaster) != 1) {
    P(D_gauges_misc_rudder_pos_ind, G(D_absu_contr_yaw) / 0.4 * power);
    P(D_gauges_misc_aileron_pos_ind, G(D_absu_contr_roll) / 0.45 * power);
    P(D_gauges_misc_elevator_pos_ind, G(D_absu_contr_pitch) / 0.45 * power);
  }
}
}}}
