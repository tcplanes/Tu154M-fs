// Tu-154M native, INST: port of xp154 main_panel/mach_meters.lua (left: SVS Mach; right: own pitot-static Mach).
#include "inst.h"
namespace t154 { namespace inst { namespace mach_meters {
static double L, R, L_act, R_act, p_stat, p_d;
static const SimRef ppd_ice = XP("sim/flightmodel/failures/pitot_ice2"), stat_ice = XP("sim/flightmodel/failures/stat_ice2"),
  rel_stat = XP("sim/operation/failures/rel_static2"), rel_pitot2 = XP("sim/operation/failures/rel_pitot2");
void init() { L = R = L_act = R_act = 0; p_stat = G(D_svs_p_s_smoothed); p_d = G(D_svs_p_q_smoothed); }
void update() {
  double passed = dt();
  L = clampv(G(D_svs_machno), 0, 0.89);
  L_act = L_act + (L - L_act) * passed * 10;
  bool caps = G(D_anim_sensors_caps) > 0;
  if (rel_pitot2() < 6 && !caps) p_d = G(D_svs_p_q_smoothed) * (1 - ppd_ice());
  if (stat_ice() < 0.5 && rel_stat() != 6 && !caps) p_stat = G(D_svs_p_s_smoothed);
  if (p_stat > 1000 && p_d > p_stat) R = (-0.1367 * (p_d - p_stat) / p_stat + 1.179) * std::sqrt((p_d - p_stat) / p_stat);
  R = clampv(R, 0, 1.03);
  R_act = R_act + (R - R_act) * passed * 10;
  if (G(D_tu154b2_crew_ismaster) != 1) { P(D_gauges_speed_mach_left, L_act); P(D_gauges_speed_mach_right, R_act); }
}
}}}
