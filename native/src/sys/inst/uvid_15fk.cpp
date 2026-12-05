// Tu-154M native, INST: port of xp154 main_panel/uvid_15fk.lua (UVID-15FK feet altimeter + VEM-72 needle).
#include "inst.h"
namespace t154 { namespace inst { namespace uvid_15fk {
static const double err_tbl[] = {-1000, -1000, 5000, 5000, 9000, 9060, 13000, 13050, 17000, 17090, 20000, 20080, 23000, 23100,
  26000, 26120, 29000, 29140, 33000, 33120, 36000, 36160, 39000, 39185, 40000, 40270, 40000, 40270, 80000, 80870};
static double left_MSL, right_MSL, uvid_alt, uvid_alt_act, vem_alt, vem_alt_act, msl;
static const SimRef sfL = XP("sim/operation/failures/rel_static"), sfR = XP("sim/operation/failures/rel_static2");
void init() { left_MSL = right_MSL = uvid_alt = uvid_alt_act = vem_alt = vem_alt_act = msl = 0; }
void update() {
  double passed = dt();
  bool fl = sfL() == 6, fr = sfR() == 6;
  double p_s = G(D_svs_p_s_smoothed);
  msl = 288 / 0.0065 * (1 - std::pow(p_s / 101325, 0.0065 * 28.96));
  if (p_s < 22250) msl = 11000 + 28.96 * 216.6500 * std::log(22250 / p_s);
  if (!fl) left_MSL = msl * 3.28084;
  if (!fr) right_MSL = msl;
  bool p27 = G(D_elec_bus27_volt_left) > 13, p115 = G(D_elec_bus115_1_volt) > 110;
  bool p27r = G(D_elec_bus27_volt_right) > 13, p115r = G(D_elec_bus115_3_volt) > 110;
  bool sw_on = G(D_switchers_ovhd_uvid_on) == 1, vem_on = G(D_switchers_ovhd_vbe_1_on) == 1;
  double press_set = G(D_gauges_alt_uvid_pressure_knob);
  if (p27 && p115 && sw_on && G(D_failures_uvid15_fail) == 0) uvid_alt = INTERP(err_tbl, left_MSL) + (press_set - 1013.25) * 27;
  double tst = G(D_simc_vem72_btn);
  if (p27r && p115r && vem_on) {
    vem_alt = right_MSL + (G(D_simc_vem72_press_knob) * 0.0393701 - 29.92) * 1000 * 0.3048 + (tst * 150);
    P(D_simc_vem72_lit, tst);
  } else P(D_simc_vem72_lit, 0);
  uvid_alt_act = uvid_alt_act + (uvid_alt - uvid_alt_act) * passed * 5;
  uvid_alt_act = std::fmax(0, uvid_alt_act);
  vem_alt_act = vem_alt_act + (vem_alt - vem_alt_act) * passed * 5;
  double a1 = lmod(uvid_alt_act, 100);
  double a100 = std::floor(lmod(uvid_alt_act, 1000) * 0.01) + std::fmax(std::fmax(a1 - 50, 0) / 50, 0);
  double a1000 = std::floor(lmod(uvid_alt_act, 10000) * 0.001) + std::fmax(std::fmax(a100 - 9, 0), 0);
  double a10th = std::floor(lmod(uvid_alt_act, 100000) * 0.0001) + std::fmax(std::fmax(a1000 - 9, 0), 0);
  double p1 = lmod(press_set, 10);
  double p10 = std::floor(lmod(press_set, 100) * 0.1) + std::fmax(std::fmax(p1 - 9, 0), 0);
  double p100 = std::floor(lmod(press_set, 1000) * 0.01) + std::fmax(std::fmax(p10 - 9, 0), 0);
  double p1000 = std::floor(lmod(press_set, 10000) * 0.001) + std::fmax(std::fmax(p100 - 9, 0), 0);
  bool lamp = p27 && sw_on && (!p115 || uvid_alt > 50000 || uvid_alt < 0 || press_set < 787 || press_set > 1075);
  PB(D_lights_small_vd15_lamp, lamp);
  if (G(D_tu154b2_crew_ismaster) != 1) {
    P(D_gauges_alt_uvid_needle_left, uvid_alt_act * 360 / 1000);
    P(D_gauges_alt_uvid_feet_counter, uvid_alt_act);
    P(D_gauges_alt_uvid_hundreads_counter, a100);
    P(D_gauges_alt_uvid_thousands_counter, a1000);
    P(D_gauges_alt_uvid_tens_thousands_counter, a10th);
    P(D_simc_vem72_needle, vem_alt_act);
  }
  P(D_gauges_alt_uvid_pressure_one, p1); P(D_gauges_alt_uvid_pressure_ten, p10);
  P(D_gauges_alt_uvid_pressure_hund, p100); P(D_gauges_alt_uvid_pressure_thous, p1000);
}
}}}
