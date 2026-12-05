// Tu-154M native, INST: port of xp154 main_panel/uap14.lua (AUASP UAP-14: angle of attack, g-load, warnings).
#include "inst.h"
namespace t154 { namespace inst { namespace uap14 {
static const double rand_tbl[] = {-1000, 0, 100, 0, 250, 4, 350, 0, 100000, 0};
static double sector_ang, aoa_act, aoa_need, lamp_counter, mach_act, mach_ind, gf_act, gf_max, gf_min, p_stat, p_d;
static bool lamp_lit;
static const SimRef tas = XP("sim/flightmodel2/position/true_airspeed"), gforce = XP("sim/flightmodel2/misc/gforce_normal"),
  alpha = XP("sim/flightmodel2/misc/AoA_angle_degrees"), alpha_fail = XP("sim/operation/failures/rel_AOA"),
  flap_inn_L = XP("sim/flightmodel/controls/wing1l_fla1def"), slats = XP("sim/flightmodel2/controls/slat1_deploy_ratio"),
  warn_fail = XP("sim/operation/failures/rel_stall_warn"), ppd_ice = XP("sim/flightmodel/failures/pitot_ice_stby"),
  stat_ice = XP("sim/flightmodel/failures/stat_ice_stby"), rel_stat = XP("sim/operation/failures/rel_static_stby"),
  rel_pitot2 = XP("sim/operation/failures/rel_pitot_stby");
void init() {
  sector_ang = 12; aoa_act = aoa_need = 0; lamp_lit = false; lamp_counter = 0; mach_act = mach_ind = 0;
  gf_act = 1; gf_max = gf_min = 0; p_stat = G(D_svs_p_s_smoothed); p_d = G(D_svs_p_q_smoothed);
}
void update() {
  bool MASTER = G(D_tu154b2_crew_ismaster) != 1;
  double power = b2i(G(D_elec_bus27_volt_right) > 13 && G(D_elec_bus115_3_volt) > 110 && G(D_switchers_ovhd_auasp_on) == 1 && alpha_fail() < 6);
  double passed = dt();
  double mode_sw = G(D_switchers_ovhd_auasp_contr);
  P(D_elec_auasp_pow27_cc, power * (15 + 20 * b2i(mode_sw == 1)) / 27);
  P(D_elec_auasp_pow115_cc, power * 30 / 115);
  double need = 12, flaps = flap_inn_L(), slat = slats();
  mach_act = G(D_gauges_speed_mach_right);
  bool caps = G(D_anim_sensors_caps) > 0;
  if (rel_pitot2() < 6 && !caps) p_d = G(D_svs_p_q_smoothed) * (1 - ppd_ice());
  if (stat_ice() < 0.5 && rel_stat() != 6 && !caps) p_stat = G(D_svs_p_s_smoothed);
  if (p_stat > 1000 && p_d > p_stat) mach_ind = (-0.1367 * (p_d - p_stat) / p_stat + 1.179) * std::sqrt((p_d - p_stat) / p_stat);
  if (mode_sw == 1) need = 10;
  else if (slat > 0.9 && flaps < 25) need = 14;
  else if (flaps >= 25) need = 12;
  else {
    if (mach_ind <= 0.6) need = 12;
    else need = -1.46855719910012794571e+02 * std::pow(mach_ind, 3) + 3.81861007292695319393e+02 * std::pow(mach_ind, 2) -
                3.36622029397769836123e+02 * mach_ind + 1.08214588360798586564e+02;
    need = std::floor(need * 10) / 10;
  }
  sector_ang = sector_ang - (sector_ang - need) * passed * power * 5;
  if (mode_sw == 1 && alpha_fail() < 6) aoa_need = 10;
  else if (mode_sw == -1) aoa_need = 0;
  else if (tas() > 25 && alpha_fail() < 6) aoa_need = alpha() + 3;
  aoa_need = aoa_need + (rnd01() - 0.5) * INTERP(rand_tbl, tas() * 3.6);
  double mc = 1.82314698443728701704e+02 * std::pow(mach_act, 3) - 4.07919440177500860045e+02 * std::pow(mach_act, 2) +
              2.91787692594142015423e+02 * mach_act - 6.76015919564302976141e+01;
  if (mach_act < 0.6) mc = 0;
  aoa_act = aoa_act + (aoa_need + mc - aoa_act) * passed * power * 2;
  aoa_act = clampv(aoa_act, 0, 15);
  if (power > 0 && MASTER) { P(D_gauges_misc_aoa_sector, sector_ang); P(D_gauges_misc_aoa_ind, aoa_act); }
  double gf_need = mode_sw == 1 ? 2.0 : gforce();
  gf_act = gf_act + (gf_need - gf_act) * passed * 2 * power;
  gf_act = clampv(gf_act, -1, 3);
  double button = G(D_buttons_misc_gforce_reset);
  if (gf_max < gf_act) gf_max = gf_act; else if (gf_max > gf_act + 0.01) gf_max = gf_max - passed * button * 2;
  if (gf_min > gf_act) gf_min = gf_act; else if (gf_min < gf_act - 0.01) gf_min = gf_min + passed * button * 2;
  if (MASTER) {
    P(D_gauges_misc_gforce_ind, gf_act); P(D_gauges_misc_gforce_max, gf_max); P(D_gauges_misc_gforce_min, gf_min);
    double aoa_crit = b2i(aoa_act >= sector_ang - 0.5) * power;
    double gf_crit = b2i(gf_act >= 1.8 || gf_act <= -0.8) * power;
    if (aoa_crit + gf_crit > 0) { lamp_counter += passed; if (lamp_counter > 0.3) { lamp_counter = 0; lamp_lit = !lamp_lit; } }
    else lamp_lit = false;
    P(D_auasp_alpha_critical, aoa_crit); P(D_auasp_gforce_critical, gf_crit); PB(D_lights_auasp_lamp, lamp_lit);
    P(D_alarm_speaker_auasp, std::fmax(aoa_crit, gf_crit) * b2i(warn_fail() < 6));
    double test_btn = G(D_buttons_lamp_test_front) * std::fmax(G(D_elec_bus27_volt_right) - 10 / 18.5, 0);   // xp154 precedence
    double dn = 1 - G(D_lights_day_night_set) * 0.25;
    double brt = std::fmax((std::fmax(G(D_elec_bus27_volt_left), G(D_elec_bus27_volt_right)) - 10) / 18.5, 0) * dn;
    P(D_lights_alpha_high, std::fmax(aoa_crit * brt, test_btn));
    P(D_lights_g_force_high, std::fmax(gf_crit * brt, test_btn));
  }
}
}}}
