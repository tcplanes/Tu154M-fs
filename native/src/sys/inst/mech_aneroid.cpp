// Tu-154M native, INST: port of xp154 main_panel/mech_aneroid.lua (KUS-730 / US speed, VAR-30/75 variometers,
// VD-15 altimeters (spring-damper needle), cabin altitude / differential, smoothed static / total pressure for SVS).
#include "inst.h"
namespace t154 { namespace inst { namespace mech_aneroid {

static const double alt_kus_tbl[] = {-50000000, 0.5, 0, 1, 2000, 1.0288, 4000, 1.0571, 6000, 1.0879, 8000, 1.1205};
static const double var30_tbl[] = {-10000000, -180, -30, -180, -20, -150, -10, -85, 10, 85, 20, 150, 30, 180, 10000000, 180};
static const double var75_tbl[] = {-10000000, -180, -75, -180, -45, -135, -15, -45, 15, 45, 45, 135, 75, 180, 10000000, 180};
static const double err_tbl[] = {-1000, -1000, 2700, 2700, 3600, 3620, 4500, 4520, 5400, 5420, 6300, 6310, 7200, 7210,
  8100, 8110, 9200, 9200, 10100, 10120, 11200, 11150, 11600, 11670, 12100, 12160, 20100, 20160};
static const double err_tbl_kus[] = {-200, -200, 200, 200, 230, 225, 260, 260, 280, 275, 300, 300, 320, 320, 350, 350,
  360, 365, 400, 405, 420, 420, 450, 455, 500, 505, 550, 555, 600, 605, 2000, 2000};
static const double err_tbl_us[] = {-200, -200, 200, 200, 230, 225, 260, 255, 280, 280, 300, 300, 320, 315, 350, 350,
  360, 355, 400, 410, 420, 420, 450, 460, 500, 510, 550, 560, 600, 610, 2000, 2000};

static double kus_ias_L, kus_tas_L, ias_cpt, ias_copil, kus_ias_R, kus_tas_R, kus_ias_E, kus_tas_E;
static double var75_act, var30_L_act, var30_R_act, var30_cab_act, left_MSL, right_MSL, p_s_L, p_s_R;
static double cptA, cptV, copA, copV, engA, engV, static_pressure, dynamic_pressure;
static D kMachEff;
static const double k_spr1 = 2500 * 5, k_dmp1 = 0.085 * 3, k_v1 = 0.01 * 10, T_m = 3, T_stat = 2;

static const SimRef vvi_L = XP("sim/cockpit2/gauges/indicators/vvi_fpm_pilot"), vvi_R = XP("sim/cockpit2/gauges/indicators/vvi_fpm_copilot"),
  vvi_cab = XP("sim/cockpit2/pressurization/indicators/cabin_vvi_fpm"), ias_L = XP("sim/cockpit2/gauges/indicators/airspeed_kts_pilot"),
  ias_R = XP("sim/cockpit2/gauges/indicators/airspeed_kts_copilot"), cab_alt_ft = XP("sim/cockpit2/pressurization/indicators/cabin_altitude_ft"),
  cab_dp = XP("sim/cockpit2/pressurization/indicators/pressure_diffential_psi"), sf_L = XP("sim/operation/failures/rel_static"),
  sf_R = XP("sim/operation/failures/rel_static2"), p_stat = XP("sim/weather/aircraft/barometer_current_pas");

void init() {
  kus_ias_L = kus_tas_L = ias_cpt = ias_copil = kus_ias_R = kus_tas_R = kus_ias_E = kus_tas_E = 0;
  var75_act = var30_L_act = var30_R_act = var30_cab_act = left_MSL = right_MSL = 0;
  p_s_L = p_s_R = p_stat();
  cptA = cptV = copA = copV = engA = engV = 0;
  static_pressure = p_stat(); dynamic_pressure = static_pressure;
  (void)alt_kus_tbl;
  kMachEff = (D)dyn("tu154b2/custom/sc/mach_eff", 'f');
}

static void needle_pos(double &ang, double need, double dt, double &v, double k_spr, double k_dmp, double k_v, double c_v) {
  double vmax = 5000 * c_v;
  if (dt <= 0) return;
  if (dt > 0.25) dt = 0.25;
  int steps = (int)std::ceil(dt * 60);
  double h = dt / steps;
  double damp = 1 - std::pow(1 - k_dmp, h * 60);
  for (int i = 1; i <= steps; i++) {
    double e = (need - ang) * k_spr;
    v = v + e * k_v * h - v * damp;
    v = clampv(v, -vmax, vmax);
    ang = ang + v * h;
  }
}

static double kus_ang(double a) { if (a > 50 && a < 750) return (a - 50) * 142.5 / 300 + 6; if (a >= 750) return 339; return 0; }
static double tas_ang(double t) { if (t >= 400 && t < 1100) return (t - 400) * 330 / 700 + 15; if (t > 1100) return 345; return 0; }
static double us_ang(double a) { if (a > 150 && a < 1000) return (a - 150) * 260 / 650 + 10; if (a > 1000) return 350; return 0; }

void update() {
  bool MASTER = G(D_tu154b2_crew_ismaster) != 1;
  double passed = dt();
  double ps = p_stat();
  static_pressure = passed / (T_stat + passed) * ps + static_pressure * T_stat / (T_stat + passed);
  double tm = G(kMachEff);
  double p_dyn = ps * std::pow(1 + (1.4 - 1) / 2 * std::pow(tm, 2), 1.4 / (1.4 - 1));
  dynamic_pressure = passed / (T_m + passed) * p_dyn + dynamic_pressure * T_m / (T_m + passed);
  if (MASTER) { P(D_svs_p_s_smoothed, static_pressure); P(D_svs_p_q_smoothed, dynamic_pressure); }
  bool sfl = sf_L() == 6, sfr = sf_R() == 6;
  if (!sfl) p_s_L = static_pressure;
  if (!sfr) p_s_R = static_pressure;
  left_MSL = 288 / 0.0065 * (1 - std::pow(p_s_L / 101325, 0.0065 * 28.96));
  right_MSL = 288 / 0.0065 * (1 - std::pow(p_s_R / 101325, 0.0065 * 28.96));
  double temp_L = 288 - left_MSL * 6.5 / 1000, temp_R = 288 - right_MSL * 6.5 / 1000;
  if (p_s_L < 22250) { left_MSL = 11000 + 28.96 * 216.6500 * std::log(22250 / p_s_L); temp_L = 216.65; }
  if (p_s_R < 22250) { right_MSL = 11000 + 28.96 * 216.6500 * std::log(22250 / p_s_R); temp_R = 216.65; }
  double aL = INTERP(err_tbl_kus, ias_L() * 1.852), aR = INTERP(err_tbl_us, ias_R() * 1.852);
  double qL = std::pow(aL / 3.6, 2) * 1.225 / 2, qR = std::pow(aR / 3.6, 2) * 1.225 / 2;
  double tas_L = std::sqrt(9.81 * 29.27 * temp_L * 2 * 1.4 / (1.4 - 1) * (std::pow(std::fmax(0, qL) / p_s_L + 1, (1.4 - 1) / 1.4) - 1)) * 3.6;
  double tas_R = std::sqrt(9.81 * 29.27 * temp_R * 2 * 1.4 / (1.4 - 1) * (std::pow(std::fmax(0, qR) / p_s_R + 1, (1.4 - 1) / 1.4) - 1)) * 3.6;
  kus_ias_L = kus_ias_L + (kus_ang(aL) - kus_ias_L) * passed * 10;
  kus_tas_L = kus_tas_L + (tas_ang(tas_L) - kus_tas_L) * passed * 10;
  aL = INTERP(err_tbl_us, ias_L() * 1.852);
  ias_cpt = ias_cpt + (us_ang(aL) - ias_cpt) * passed * 10;
  ias_copil = ias_copil + (us_ang(aR) - ias_copil) * passed * 10;
  aR = INTERP(err_tbl_kus, ias_R() * 1.852);
  kus_ias_R = kus_ias_R + (kus_ang(aR) - kus_ias_R) * passed * 10;
  kus_tas_R = kus_tas_R + (tas_ang(tas_R) - kus_tas_R) * passed * 10;
  kus_ias_E = kus_ias_E + (kus_ang(aR) - kus_ias_E) * passed * 10;
  kus_tas_E = kus_tas_E + (tas_ang(tas_R) - kus_tas_E) * passed * 10;
  double var = INTERP(var75_tbl, vvi_L() * 0.00508) * b2i(!sfl);
  double var_L = INTERP(var30_tbl, vvi_L() * 0.00508) * b2i(!sfl);
  double var_R = INTERP(var30_tbl, vvi_R() * 0.00508) * b2i(!sfr);
  double T = G(D_simc_t154cfg_slow_vario) > 0 ? 7 : 0;
  if (passed != 0) {
    var75_act = passed / (T + passed) * var + var75_act * T / (T + passed);
    var30_L_act = passed / (T + passed) * var_L + var30_L_act * T / (T + passed);
    var30_R_act = passed / (T + passed) * var_R + var30_R_act * T / (T + passed);
    var30_cab_act = var30_cab_act + (INTERP(var30_tbl, vvi_cab() * 0.00508) - var30_cab_act) * passed * 0.08;
  }
  double cpt = INTERP(err_tbl, left_MSL) + (G(D_gauges_alt_vd15_pressure_left) * 0.0393701 - 29.92) * 1000 * 0.3048;
  needle_pos(cptA, cpt, passed, cptV, k_spr1, k_dmp1, k_v1, 1);
  double cop = INTERP(err_tbl, right_MSL) + (G(D_gauges_alt_vd15_pressure_right) * 0.0393701 - 29.92) * 1000 * 0.3048;
  needle_pos(copA, cop, passed, copV, k_spr1, k_dmp1, k_v1, 1);
  double eng = INTERP(err_tbl, right_MSL) + (G(D_gauges_alt_vd15_pressure_eng) * 0.0393701 - 29.92) * 1000 * 0.3048;
  needle_pos(engA, eng, passed, engV, k_spr1, k_dmp1, k_v1, 1);
  double cab = clampv(cab_alt_ft() * 0.3048 * 0.001, -0.45, 5.05);
  double pd = clampv(cab_dp() * 0.0778, -0.03, 0.95);
  if (MASTER) {
    P(D_gauges_speed_kus_ias_left, kus_ias_L); P(D_gauges_speed_kus_tas_left, kus_tas_L);
    P(D_gauges_speed_ias_left, ias_cpt); P(D_gauges_speed_ias_right, ias_copil);
    P(D_gauges_speed_kus_ias_right, kus_ias_R); P(D_gauges_speed_kus_tas_right, kus_tas_R);
    P(D_gauges_speed_kus_ias_eng, kus_ias_E); P(D_gauges_speed_kus_tas_eng, kus_tas_E);
    P(D_gauges_alt_var75, var75_act); P(D_gauges_alt_var30_L, var30_L_act); P(D_gauges_alt_var30_R, var30_R_act);
    P(D_gauges_alt_vd15_alt_left, cptA); P(D_gauges_alt_vd15_alt_right, copA); P(D_gauges_alt_vd15_alt_eng, engA);
    P(D_gauges_airbleed_cabin_alt, cab); P(D_gauges_airbleed_cabin_diff, pd);
  }
}
}}}
