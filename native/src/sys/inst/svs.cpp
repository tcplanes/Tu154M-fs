// Tu-154M native, INST: port of xp154 main_panel/svs.lua (SVS air data computer: Mach, altitude, TAS).
#include "inst.h"
namespace t154 { namespace inst { namespace svs {
static const double p_err_tbl[] = {-1000, -41, 13047, -41, 14101, 0, 15276, -47, 16510, 0, 17885, -56, 19330, 0, 20939, -65,
  22632, 0, 24490, -60, 26436, 0, 28541, -66, 30742, 0, 33118, -72, 35600, 0, 38273, -79, 41061, 0, 44059, -86, 47181, 0,
  50527, -94, 54020, 0, 57751, -102, 61640, 0, 65789, -110, 70109, 0, 73768, -76, 77541, 0, 81509, -81, 85599, 0, 89896, -86,
  94322, 0, 97784, -51, 101325, -10, 200000, 0};
static double mach_act, tas_act, alt_act, alt_rel_act, mach, tas, altitude, altitude_rel, p_q, p_d, p_static, T_le,
  pwr_timer, start_timer, t_sens, heat, static_pressure_LP;
static const double T_term = 3, pwr_th = 0.3;
static const SimRef press_alt = XP("sim/flightmodel2/position/pressure_altitude"), true_airspeed = XP("sim/flightmodel/position/true_airspeed"),
  rel_pitot = XP("sim/operation/failures/rel_pitot_stby"), static_fail_L = XP("sim/operation/failures/rel_static_stby"),
  svs_fail = XP("sim/operation/failures/rel_adc_comp"), ppd_ice = XP("sim/flightmodel/failures/pitot_ice_stby"),
  stat_ice = XP("sim/flightmodel/failures/stat_ice_stby"), temp = XP("sim/weather/aircraft/temperature_ambient_deg_c"),
  temp_t = XP("sim/weather/aircraft/temperature_leadingedge_deg_c"), p_amb = XP("sim/weather/aircraft/barometer_current_pas"),
  qnh_set = XP("sim/cockpit2/gauges/actuators/barometer_setting_in_hg_pilot");
void init() {
  mach_act = tas_act = alt_act = alt_rel_act = mach = tas = altitude = altitude_rel = 0;
  p_q = p_d = 0; p_static = 101300; T_le = 288; pwr_timer = start_timer = 0; t_sens = temp(); heat = 0;
  static_pressure_LP = 101300;
}
void update() {
  double passed = dt();
  double T_amb = temp();
  T_le = passed / (T_term + passed) * temp_t() + T_le * T_term / (T_term + passed);
  bool power = G(D_switchers_ovhd_svs_on) == 1 && G(D_elec_bus27_volt_left) > 13 && G(D_elec_bus36_volt_left) > 30 &&
               G(D_elec_bus115_1_volt) > 100;
  t_sens = t_sens + (-(t_sens - T_amb) * 0.005 + 2.8 * heat) * 0.035 * passed;
  if (power && G(D_switchers_ovhd_svs_heat) == 1 && t_sens < 45) heat = 1;
  else if (!power || G(D_switchers_ovhd_svs_heat) == 0 || t_sens > 50) heat = 0;
  if (power) { if (pwr_timer < pwr_th * 2) pwr_timer += passed; }
  else { if (pwr_timer > 0) pwr_timer += passed; }
  bool pwr = pwr_timer > pwr_th && power;
  bool test = pwr && G(D_buttons_ovhd_svs_contr) == 1;
  P(D_svs_power_27cc, b2i(power) * 150 / 27);
  P(D_svs_power_36cc, b2i(power) * 180 / 36);
  P(D_svs_power_115cc, b2i(power) * 150 / 115 + heat * 200 / 115);
  bool pitot_fail = rel_pitot() == 6;
  bool static_fail = static_fail_L() == 6 || stat_ice() > 0.6;
  if (!static_fail && G(D_anim_sensors_caps) < 1)
    p_static = G(D_svs_p_s_smoothed) - INTERP(p_err_tbl, static_pressure_LP) * (-0.02727 * std::fmin(t_sens, 30) + 1.682);
  if (G(D_anim_sensors_caps) < 1 && !pitot_fail) {
    p_q = G(D_svs_p_q_smoothed);
    p_d = std::fmax(0, p_q - p_static) * (1 - ppd_ice());
  }
  if (test) { p_static = 21000; p_d = 11100; }
  if (power) {
    if (pwr && svs_fail() == 0) {
      double p_set = G(D_simc_uvo15_press_knob);
      mach = std::sqrt(2 / (1.4 - 1) * (std::pow(p_d / p_static + 1, (1.4 - 1) / 1.4) - 1));
      double T_stat = (273 + T_le * (1 - b2i(test))) / (1 + std::pow(mach, 2) * (1.4 - 1) / 2);
      double t_avg = (288.15 - T_stat) / 2 * 11000 / std::fmax(11000, altitude) + T_stat;
      if (G(D_simc_t154cfg_ppd_icing) == 1) {
        altitude = 28.96 * t_avg * std::log(101325 / p_static);
        altitude_rel = 28.96 * t_avg * std::log(p_set * 133.322 / p_static);
      } else {
        if (G(D_simc_b2_kontur_90th) == 0) qnh_set.put(p_set * 0.0393701);
        altitude = press_alt() * 0.3048;
        altitude_rel = ind_alt_ft(p_amb(), p_set * 133.322) * 0.3048;   // xp154: altitude_ft_pilot (inst.h ind_alt_ft)
      }
      tas = std::sqrt(9.81 * 1.4 * 28.96) * mach / std::sqrt(1 + std::pow(mach, 2) / 5) * std::sqrt(273.15 + T_le * (1 - b2i(test))) * 3.6;
    }
    altitude = std::fmax(altitude, -1000);
    altitude_rel = std::fmax(altitude_rel, -1000);
    if (tas < 120) tas = 10;
    if (mach < 0.1) mach = 0.00;
    double md = clampv((mach - mach_act) * passed, -1.0 / 20 * passed * 0.8, 1.0 / 20 * passed * 0.8);
    mach_act += md;
    double td = clampv((tas - tas_act) * passed * 10, -1.0 / 10 * passed * 900, 1.0 / 10 * passed * 900);
    tas_act += td;
    double ad = clampv((altitude - alt_act) * passed * 10, -1.0 / 40 * passed * 12000, 1.0 / 40 * passed * 12000);
    alt_act += ad;
    double rd = clampv((altitude_rel - alt_rel_act) * passed * 10, -1.0 / 40 * passed * 12000, 1.0 / 40 * passed * 12000);
    alt_rel_act += rd;
  }
  double true_AS = true_airspeed();
  if (start_timer < 10) { if (G(D_gauges_engine_rpm_high_1) > 10) t_sens = 45; start_timer += passed; }
  if (G(D_tu154b2_crew_ismaster) != 1) {
    P(D_svs_machno, mach_act); P(D_svs_altitude, alt_act); P(D_svs_svs_alt_rel, alt_rel_act);
    P(D_svs_true_airspeed, tas_act); P(D_SC_true_airspeed, true_AS); PB(D_svs_svs_ready, pwr);
  }
}
}}}
