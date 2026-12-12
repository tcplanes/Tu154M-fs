#include "eng_util.h"

namespace t154 { namespace engine_gauges {
using namespace eu;

static const Pt n2_native_tbl[] = {{0, 0}, {20, 18}, {62.23, 60.5}, {86.76, 82.25}, {90.38, 86.75}, {92.41, 88.75},
                                   {96.06, 92.5}, {96.91, 94.0}, {98.31, 95.25}, {101, 98.5}, {200, 98.5}};
static double n2_native_to_real(double x) { return interpolate(n2_native_tbl, x); }
static const bool N2_CORR = false;
static int mach_eff_id;
static double n2_corr_k() {
  if (!N2_CORR) return 1;
  const double h = fmax2(0, fmin2(11000, sim("sim/flightmodel2/position/pressure_altitude") * 0.3048));
  const double m = get((D)mach_eff_id);
  const double th = (288.15 - 0.0065 * h) / 288.15 * (1 + 0.2 * m * m);
  return fmin2(1, std::sqrt(th));
}

static bool MASTER;
static double passed, start_timer;
static bool power_27_L, power_27_R, power_36_L, power_36_R, power_115, power_115_prev;
static double rna[3], c_turb[3], delta_rpm[3], tme, rpm_last[3];
static double vibr_actual, vibr_1_actual, vibr_2_actual, vibr_3_actual, c_vibr[3];
// 12/12 later (user: "N1 is still going down with altitude"): MSFS TURB ENG N2 itself sinks at a fixed lever while the #7
// lapse lever holds the real N1 (thrust): 2020 testbed climb 0.85 lever, N1 94.6 -> 96.3 % but N2 96.2 -> 92.5 % at
// FL300 (MSFS ties N2 to N1 through CORRECTED speeds). The real D-30KU-154 governor holds N2 at a fixed lever and its N1
// rises with height (n1_from_n2 altitude terms). So the tachometers no longer read MSFS N2 when the engine runs: they
// take the sea-level N2 that belongs to the engine's real N1 (testbed engine_map_static, MSFS sea level, N1 -> N2) with
// the Mach share of the MSFS N1 command (mach_influence_on_n1 10) taken out, blended in above 50-60 % N2 (start /
// run-down keep the MSFS N2).
static const Pt sl_n1_to_n2[] = {{0, 40}, {23.64, 59.14}, {31.36, 65.43}, {38.67, 70.51}, {46.02, 75.02}, {53.34, 79.05},
                                 {60.67, 82.72}, {68.86, 86.49}, {84.71, 93.03}, {92.27, 95.85}, {97.37, 97.67},
                                 {99.85, 98.54}, {110, 102.1}, {200, 102.1}};
static double n2_for_gauge(double n2_msfs, double n1_msfs, double mach) {
  const double eq = interpolate(sl_n1_to_n2, std::fmax(0.0, n1_msfs - 10 * std::fmin(std::fmax(mach, 0.0), 1.0)));
  const double w = std::fmin(std::fmax((n2_msfs - 50) / 10, 0.0), 1.0);
  return n2_msfs + w * (eq - n2_msfs);
}
static double t_turb[3], tas_LP;
static const double T_tas = 10;
static const Pt c_q_corr_table[] = {{-10000, 0.3}, {80, 0.3}, {360, 1}, {20000, 1}};

static double sim_thermo() { return sim("sim/weather/temperature_le_c"); }

static void oil_temp(double flow, double nk8_temp, double rpm, double rpm_knd, double pump_press, double &oil_tmp,
                     double &case_temp, double &brg_temp, double therm, double fuel_temp, double dt) {
  if (flow > 100) flow = -4.131e+05 * std::pow(flow, -0.8401) + 2497;
  const double oil_flow_coef = fmin2(1, pump_press / 2);
  const double case_heat_spd_1 = nk8_temp * 2.1;
  const double case_cool_spd_1 = (case_temp - therm) * 40 * 1.003 * std::exp(-2.922e-05 * fmax2(0, rpm_knd)) -
                                 0.9027 * std::exp(-0.1749 * fmax2(0, rpm_knd));
  const double oil_heat_spd_1 = nk8_temp * 0.5 + std::pow(fmax2(0, rpm), 1.9) * 0.36;
  const double oil_cool_spd_1 = (oil_tmp - fuel_temp) * flow * b2i(oil_tmp > 90);
  const double new_case = case_temp + (case_heat_spd_1 - case_cool_spd_1) * dt * 0.000125;
  const double new_oil = oil_tmp + (oil_heat_spd_1 - oil_cool_spd_1 * 0.02) * dt * 0.00015 * oil_flow_coef -
                         (oil_tmp - new_case) * dt * 0.003;
  const double brg_heat = fmax2(0, rpm);
  const double brg_cool = brg_temp - new_oil;
  const double new_brg = brg_temp + (brg_heat - brg_cool * 2 * fmax2(0.1, oil_flow_coef)) * dt * 0.05;
  oil_tmp = new_oil;
  case_temp = new_case;
  brg_temp = new_brg;
}

static double m_vibro(double f, double b, D sel, D test, D pwr, bool on27) {
  if (!on27) return 0;
  double v = f;
  if (get(sel) == 1) v = b;
  return fmin2(100, v + 95 * get(test) * get(pwr));
}

static void vibra_gau() {
  double vibr = 0;
  const double back_tst = get(D_simc_gauges_eng_back_opora_push_vibro);
  const double frnt_tst = get(D_simc_gauges_eng_front_opora_push_vibro);
  const double vsel = get(D_simc_gauges_eng_opora_sel_vibro);
  const double v1 = get(D_eng_vibration_1), v2 = get(D_eng_vibration_2), v3 = get(D_eng_vibration_3);
  const double p1 = get(D_simc_gauges_eng_vibro_pwr1), p2 = get(D_simc_gauges_eng_vibro_pwr2),
               p3 = get(D_simc_gauges_eng_vibro_pwr3);
  const double f1 = (v1 + 95 * frnt_tst) * p1, f2 = (v2 + 95 * frnt_tst) * p2, f3 = (v3 + 95 * frnt_tst) * p3;
  const double b1 = (v1 * (1 + c_vibr[0]) + 95 * back_tst) * p1;
  const double b2 = (v2 * (1 + c_vibr[1]) + 95 * back_tst) * p2;
  const double b3 = (v3 * (1 + c_vibr[2]) + 95 * back_tst) * p3;
  const double esel = get(D_simc_gauges_eng_eng_sel_vibro);
  auto pick = [&](double f, double b) { return vsel == -1 ? b : (vsel == 1 ? f : fmax2(f, b)); };
  if (power_27_L && esel == 1) vibr = pick(f1, b1);
  if (power_27_R) {
    if (esel == 2) vibr = pick(f2, b2);
    if (esel == 3) vibr = pick(f3, b3);
  }
  vibr_actual = vibr_actual + (vibr - vibr_actual) * passed;

  const double m_v1 = m_vibro(f1, b1, D_switchers_eng_vibro_sel_1, D_buttons_eng_control_vibro_1, D_simc_gauges_eng_vibro_pwr1, power_27_L);
  const double m_v2 = m_vibro(f2, b2, D_switchers_eng_vibro_sel_2, D_buttons_eng_control_vibro_2, D_simc_gauges_eng_vibro_pwr2, power_27_R);
  const double m_v3 = m_vibro(f3, b3, D_switchers_eng_vibro_sel_3, D_buttons_eng_control_vibro_3, D_simc_gauges_eng_vibro_pwr3, power_27_R);
  vibr_1_actual = vibr_1_actual + (m_v1 - vibr_1_actual) * passed * 10;
  vibr_2_actual = vibr_2_actual + (m_v2 - vibr_2_actual) * passed * 8;
  vibr_3_actual = vibr_3_actual + (m_v3 - vibr_3_actual) * passed * 9;
  put(D_gauges_eng_vibra_1, vibr_1_actual);
  put(D_gauges_eng_vibra_2, vibr_2_actual);
  put(D_gauges_eng_vibra_3, vibr_3_actual);
  put(D_simc_gauges_eng_needle_eng_vibro, fmin2(95, vibr_actual));
}

static double fuelP_act[3], oilP_act[3], oilT_act[3];
static double oil_tmp[3], case_temp[3], brg_temp[3], case_temp_22;
static const Pt fuel_P_table[] = {{-100000, 0.0}, {0, 0}, {40, 30}, {50, 40}, {60, 60}, {100, 100}, {1000000000, 110}};
static const Pt oil_P_table[] = {{-100000, 0.0}, {15, 1}, {20, 6}, {70, 38}, {100, 43}, {1000000000, 40}};

static void emi3() {
  if (start_timer < 60) start_timer = start_timer + passed;
  double fuelP[3] = {0, 0, 0}, oilP[3] = {0, 0, 0}, oilT[3] = {-50, -50, -50};
  const double rep_mode = sim("sim/operation/prefs/replay_mode");
  auto oilp = [&](int e) {
    return interpolate(oil_P_table, n2_native_to_real(sim("sim/flightmodel/engine/ENGN_N2_", e))) * 0.1 * 1 /
           (sim("sim/flightmodel/engine/ENGN_oil_temp_c", e) * 0.27 / 80 + 0.85) *
           (1 - sim(e == 0 ? "sim/operation/failures/rel_oilpmp0" : e == 1 ? "sim/operation/failures/rel_oilpmp1"
                                                                           : "sim/operation/failures/rel_oilpmp2") / 6);
  };
  if (power_36_L) {
    fuelP[0] = interpolate(fuel_P_table, sim("sim/cockpit2/engine/indicators/fuel_pressure_psi", 0));
    oilP[0] = oilp(0);
  }
  if (power_36_R) {
    fuelP[1] = interpolate(fuel_P_table, sim("sim/cockpit2/engine/indicators/fuel_pressure_psi", 1));
    fuelP[2] = interpolate(fuel_P_table, sim("sim/cockpit2/engine/indicators/fuel_pressure_psi", 2));
    oilP[1] = oilp(1);
    oilP[2] = oilp(2);
  }
  const double fuel_temp = (get(D_gauges_eng_fuel_temp_1) + get(D_gauges_eng_fuel_temp_2)) / 2;
  if (rep_mode == 0) {
    static const D kFF[3] = {D_engines_FuelFlow_1, D_engines_FuelFlow_2, D_engines_FuelFlow_3};
    static const D kNk8[3] = {D_lights_engines_egt_nk8_1, D_lights_engines_egt_nk8_2, D_lights_engines_egt_nk8_3};
    static const D kHi[3] = {D_gauges_engine_rpm_high_1, D_gauges_engine_rpm_high_2, D_gauges_engine_rpm_high_3};
    static const D kLo[3] = {D_gauges_engine_rpm_low_1, D_gauges_engine_rpm_low_2, D_gauges_engine_rpm_low_3};
    for (int e = 0; e < 3; e++)
      oil_temp(get(kFF[e]), get(kNk8[e]), get(kHi[e]), get(kLo[e]), oilP[e], oil_tmp[e], case_temp[e], brg_temp[e],
               sim_thermo(), fuel_temp, passed);
    const double case_heat_spd_22 = get(D_lights_engines_egt_nk8_2) * 7.5;
    const double lo2 = get(D_gauges_engine_rpm_low_2);
    const double case_cool_spd_22 = (case_temp_22 - sim_thermo()) * 40 * 1.003 * std::exp(-2.922e-05 * lo2) -
                                    0.9027 * std::exp(-0.1749 * lo2);
    case_temp_22 = case_temp_22 + (case_heat_spd_22 - case_cool_spd_22) * passed * 0.000125;
  }
  if (power_27_L) oilT[0] = oil_tmp[0];
  if (power_27_R) oilT[1] = oil_tmp[1];
  if (power_27_R) oilT[2] = oil_tmp[2];
  put(D_engines_engine2_case_temp, case_temp_22);
  put(D_gauges_eng_brg_temp_1, brg_temp[0]);
  put(D_gauges_eng_brg_temp_2, brg_temp[1]);
  put(D_gauges_eng_brg_temp_3, brg_temp[2]);
  for (int e = 0; e < 3; e++) {
    fuelP_act[e] = fuelP_act[e] + (fuelP[e] - fuelP_act[e]) * passed * 3;
    oilP_act[e] = oilP_act[e] + (oilP[e] - oilP_act[e]) * passed * 3;
  }
  for (int e = 0; e < 3; e++) oilT_act[e] = oilT_act[e] + (oilT[e] - oilT_act[e]) * passed * 3;
  if (start_timer < 60) oilT_act[0] = oilT_act[1] = oilT_act[2] = sim_thermo();
  put(D_gauges_eng_fuel_press_1, fuelP_act[0]);
  put(D_gauges_eng_fuel_press_2, fuelP_act[1]);
  put(D_gauges_eng_fuel_press_3, fuelP_act[2]);
  put(D_gauges_eng_oil_press_1, oilP_act[0]);
  put(D_gauges_eng_oil_press_2, oilP_act[1]);
  put(D_gauges_eng_oil_press_3, oilP_act[2]);
  put(D_gauges_eng_oil_temp_1, oilT_act[0]);
  put(D_gauges_eng_oil_temp_2, oilT_act[1]);
  put(D_gauges_eng_oil_temp_3, oilT_act[2]);
  for (int e = 0; e < 3; e++) sim_set("sim/flightmodel/engine/ENGN_oil_temp_c", oil_tmp[e], e);
}

static const Pt egt_rle_corr_tbl[] = {{-10, 97}, {60.5, 97}, {78, 34}, {82.25, 3}, {86, 0}, {94, 0}, {95.25, -17},
                                      {96.5, -21}, {120, -21}};
static double egt_from_n2(double rpm, double temp, double burn, double kpp, double d_rpm) {
  const double acc = fmax2(d_rpm, 0);
  return (1.03755728906152009522e-02 + 1.00010420877229377901e+00 * temp + 1.94800724821419137811e+01 * rpm -
          8.51458629305168331568e-06 * std::pow(temp, 2) + 3.99068120435730894213e-02 * temp * rpm -
          4.04566507886464810095e-01 * std::pow(rpm, 2) + 1.28411028313892965633e-04 * std::pow(temp, 2) * rpm -
          5.39729923454061776347e-04 * temp * std::pow(rpm, 2) + 2.80693214389386713759e-03 * std::pow(rpm, 3) +
          kpp * 25 + acc * 10 + interpolate(egt_rle_corr_tbl, rpm)) *
         burn;
}
static double egt_actual[3], egt_new[3], egt_sens[3], ite[3];
static const Pt rev_rpm_table[] = {{-50, 0}, {50, 2e-6}, {90, 3e-5}, {1000, 3e-5}};

static void egt_gauges() {
  sim_set("sim/operation/override/override_itt_egt", 1);
  const double air_temp = sim_thermo();
  const double tas = sim("sim/flightmodel2/position/true_airspeed") * 3.6;
  const bool emerg_sw = get(D_switchers_eng_emerg_inv115) == 1 && get(D_failures_inv115_fail) == 0;
  const double vys = sim("sim/flightmodel2/position/pressure_altitude") / 3.28084 / 1000;
  const bool tvg_on[3] = {get(D_simc_gauges_eng_eng1_temp_ctrl) == 1, get(D_simc_gauges_eng_eng2_temp_ctrl) == 1,
                          get(D_simc_gauges_eng_eng3_temp_ctrl) == 1};
  const bool pw[3] = {power_27_L && (power_115 || emerg_sw) && tvg_on[0], power_27_R && (power_115 || emerg_sw) && tvg_on[1],
                      power_27_R && (power_115 || emerg_sw) && tvg_on[2]};
  double rpm[3], stall[3], need[3];
  for (int e = 0; e < 3; e++) rpm[e] = n2_native_to_real(sim("sim/flightmodel/engine/ENGN_N2_", e));
  stall[0] = sim("sim/operation/failures/rel_comsta0") == 6 ? 1 : 0;
  stall[1] = sim("sim/operation/failures/rel_comsta1") == 6 ? 1 : 0;
  stall[2] = sim("sim/operation/failures/rel_comsta2") == 6 ? 1 : 0;
  const bool test[3] = {get(D_simc_gauges_eng_egt_1_test) == 1, get(D_simc_gauges_eng_egt_2_test) == 1,
                        get(D_simc_gauges_eng_egt_3_test) == 1};
  static const D kFail[3] = {D_engine_startfail_1, D_engine_startfail_2, D_engine_startfail_3};
  static const D kKpp[3] = {D_engine_kpp1, D_engine_kpp2, D_engine_kpp3};
  static const D kHot[3] = {D_engine_hotstart_1, D_engine_hotstart_2, D_engine_hotstart_3};
  for (int e = 0; e < 3; e++) {
    const double burn = sim("sim/flightmodel2/engines/engine_is_burning_fuel", e);
    if (burn > 0 && get(kFail[e]) == 0) {
      const double hot = e == 0 ? (1 + fmin2(1, get(kHot[0]))) : (1 + 0.5 * get(kHot[e]));
      egt_new[e] = egt_from_n2(rpm[e], air_temp, burn, get(kKpp[e]), delta_rpm[e]) * hot - 4 * vys;
      t_turb[e] = egt_new[e] / 2;
    } else {
      t_turb[e] = t_turb[e] + (air_temp - t_turb[e]) * 0.004 * passed;
      egt_new[e] = t_turb[e] * (1 - 0.7 * fmin2(rpm[e], 6) / 6);
    }
  }
  if (tas < 100)
    egt_new[0] = egt_new[0] * (1 + interpolate(rev_rpm_table, rpm[0]) * std::pow(100 - tas, 2) *
                                       sim("sim/flightmodel2/engines/thrust_reverser_deploy_ratio", 0));
  if (tas < 100)
    egt_new[2] = egt_new[2] * (1 + interpolate(rev_rpm_table, rpm[2]) * std::pow(100 - tas, 2) *
                                       sim("sim/flightmodel2/engines/thrust_reverser_deploy_ratio", 2));
  for (int e = 0; e < 3; e++)
    need[e] = egt_new[e] * (1 + stall[e] * 1) + sim("sim/cockpit/switches/anti_ice_inlet_heat_per_enigne", e) * 15;
  const double ice[3] = {1 + sim("sim/flightmodel/failures/inlet_ice_per_engine", 0) * 0.3,
                         1 + sim("sim/flightmodel/failures/inlet_ice_per_engine", 1) * 0.25,
                         1 + sim("sim/flightmodel/failures/inlet_ice_per_engine", 2) * 0.3};
  for (int e = 0; e < 3; e++) sim_set("sim/flightmodel2/engines/EGT_deg_cel", need[e] * ice[e], e);
  for (int e = 0; e < 3; e++) {
    if (pw[e] && ite[e] < 1) ite[e] = ite[e] + passed;
    else if (!pw[e] && ite[e] > 0) {
      ite[e] = ite[e] - passed;
      if (ite[e] < 0) ite[e] = 0;
    }
  }
  static const double kTest[3] = {148, 152, 140};
  for (int e = 0; e < 3; e++) egt_sens[e] = egt_sens[e] + (need[e] * ice[e] - egt_sens[e]) * passed / 5;
  for (int e = 0; e < 3; e++)
    egt_actual[e] = egt_actual[e] + (egt_sens[e] + (kTest[e] - egt_sens[e]) * b2i(test[e]) - egt_actual[e]) * passed * ite[e];
  put(D_simc_gauges_eng_egt_1_new, egt_actual[0]);
  put(D_simc_gauges_eng_egt_2_new, egt_actual[1]);
  put(D_simc_gauges_eng_egt_3_new, egt_actual[2]);
  put(D_lights_engines_egt_nk8_1, egt_sens[0]);
  put(D_lights_engines_egt_nk8_2, egt_sens[1]);
  put(D_lights_engines_egt_nk8_3, egt_sens[2]);
}

static double FF_act[3];
static void fuel_flow() {
  const bool power = power_27_R && power_115 && get(D_switchers_fuel_fuel_meter_mech_on) == 1;
  const double ff[3] = {get(D_engines_FuelFlow_1) * (1 - get(D_failures_fuel_flowmeter_1_fail)),
                        get(D_engines_FuelFlow_2) * (1 - get(D_failures_fuel_flowmeter_2_fail)),
                        get(D_engines_FuelFlow_3) * (1 - get(D_failures_fuel_flowmeter_3_fail))};
  for (int e = 0; e < 3; e++) {
    const double f = ff[e] < 200 ? 200 : ff[e];
    FF_act[e] = FF_act[e] + (f - FF_act[e]) * passed * 3 * b2i(power);
  }
  put(D_gauges_eng_fuel_flow_1, FF_act[0]);
  put(D_gauges_eng_fuel_flow_2, FF_act[1]);
  put(D_gauges_eng_fuel_flow_3, FF_act[2]);
}

static double ang1_act[3], ang2_act[3], N2_need_prev[3], N2_need[3], N2_need_old[3], N1_need[3], n2_runout[3];
static double rpm_g[3];
static double a_N1, q, fan_1, fan_3, needle_move[3];
static const double M_rot = 0.55, c_aero = 0.0032, c_q_base = 0.00012, c_f = 0.00018;
static const double n2_c_aero = 0.00025, n2_c_q = 0.000018, n2_M_rot = 1.0;
static const double n2_c_f_gnd = 0, n1_c_f_gnd = 0, gnd_q_ref = 300;
static const double rpm_knd = 6200 / 0.97;
static const Pt n1_start_corr_tbl_1[] = {{-100000, 0.0}, {0, 0}, {45, 0}, {55, 1}, {1000000000, 1}};
static const Pt eng2_n1_corr_tbl[] = {{-100000, 0.0}, {55, 0.6}, {80, 0.6}, {88, 1.1}, {94, 0.8}, {1000, 0.6}};
static const Pt kpp_fail_table[] = {{-100000, 0.0}, {0, 0}, {17, 17}, {62, 55}, {69.5, 74.4}, {75, 80}, {85, 85},
                                    {100, 100}, {1000000000, 100}};
static const Pt n1_idle_corr_tbl[] = {{-1000, 11.9}, {55, 11.9}, {60.5, 7.7}, {82.25, 14.1}, {86.75, 12.4},
                                      {91.9, 10.9}, {94, 10.7}, {95.25, 10.4}, {200, 10.2}};

static double n2_runout_fr(double n2) {
  if (n2 >= 45) return 0.005;
  return 0.005 * (1 + (45 - n2) / 45 * 3);
}

static double n1_from_n2(double rpm, double d_isa, double altitude, double tas) {
  double knd = 1.35432317320705628561e+01 + 1.05818030992323813821e-01 * d_isa - 2.41159426273638954896e-01 * rpm -
               2.88293089248683933462e-03 * d_isa * rpm + 1.17362636037093952257e-02 * std::pow(rpm, 2);
  knd = knd + fmax2(-2.69166791400897068343e+02 + 2.22049699099214983278e+01 * altitude + 1.46945301863934254527e+01 * rpm -
                        9.85089687252083234803e-01 * altitude * rpm - 2.96261417738032106772e-01 * std::pow(rpm, 2) +
                        1.41929325403952685813e-02 * altitude * std::pow(rpm, 2) + 2.61617340318329736140e-03 * std::pow(rpm, 3) -
                        6.56641350639726608220e-05 * altitude * std::pow(rpm, 3) - 8.54680990421439715666e-06 * std::pow(rpm, 4),
                    0) * tas / 850;
  knd = knd - interpolate(n1_idle_corr_tbl, rpm);
  return knd;
}

static void hp_needle(int e, double need, double low_cut, double down_k, double amp, double phase_w, double phase) {
  const double rise = rpm_g[e] - rpm_last[e];
  if ((rise > 0 && need < 3.5) || need < low_cut)
    ang1_act[e] = ang1_act[e] - ang1_act[e] * passed * down_k;
  else if (rise > 0 && need >= 3.5 && need < 5)
    ang1_act[e] = ang1_act[e] + ((10 * std::exp(-(need - 3.5) * 5) * std::sin(10 * (need - 3.5)) + need) - ang1_act[e]) * passed * 20;
  else
    ang1_act[e] = ang1_act[e] + (need + (-0.145 * std::pow(need, 2) + 2.425 * need - 8.313) * amp *
                                            std::sin(phase_w * tme + phase) * b2i(need > 5 && need < 12) - ang1_act[e]) *
                                    passed * 10;
}

static void lp_needle(int e, double low_cut, double down_k, double amp, double phase) {
  const double need = N2_need[e];
  if (((need - N2_need_prev[e]) > 0 && need < 2) || need < low_cut)
    ang2_act[e] = ang2_act[e] - ang2_act[e] * passed * down_k;
  else if ((need - N2_need_prev[e]) > 0 && need >= 2 && need < 3) {
    ang2_act[e] = ang2_act[e] + ((2 * std::exp(-(need - 2) * 5) * std::sin(10 * (need - 2)) + need) - ang2_act[e]) * passed * 20;
    needle_move[e] = 1;
  } else
    ang2_act[e] = ang2_act[e] + (need + (-0.04167 * std::pow(need, 2) + 0.5417 * need - 1.5) * amp *
                                            std::sin(20 * tme + phase) * b2i(need > 3 && need < 9) - ang2_act[e]) *
                                    passed * 20 * needle_move[e];
  if (need > 20) needle_move[e] = 1;
  else if (ang2_act[e] < 0.4) needle_move[e] = 0;
}

static void rna_step(int e, double up_thr, double dn_thr) {
  if (N2_need[e] > up_thr && rna[e] > 0) {
    rna[e] = rna[e] - rna[e] * passed * (1 - 0.8 * fmax2(fmax2(rna[e], 4) - 4, 0) / 2) / 2;
    if (rna[e] < 0) rna[e] = 0;
  } else if (N2_need[e] < dn_thr && rna[e] < 6) {
    rna[e] = rna[e] + (6 - rna[e]) * passed * (1 - 0.8 * (1 - fmin2(fmin2(rna[e], 2), 2) / 2)) / 2;
    if (rna[e] > 6) rna[e] = 6;
  }
}

static void tachometers() {
  double alt_baro = sim("sim/flightmodel2/position/pressure_altitude") / 3.28084;
  if (alt_baro > 12000) alt_baro = 12000;
  if (!MASTER) return;
  double flame[3];
  for (int e = 0; e < 3; e++) flame[e] = sim("sim/flightmodel2/engines/engine_is_burning_fuel", e);
  {
    const double mach = get((D)mach_eff_id);
    for (int e = 0; e < 3; e++) {
      rpm_g[e] = sim("sim/flightmodel/engine/ENGN_N2_", e);
      if (flame[e] > 0) rpm_g[e] = n2_for_gauge(rpm_g[e], sim("sim/flightmodel/engine/ENGN_N1_", e), mach);
    }
  }
  const double idle_rpm = get(D_engines_flight_idle);
  const double dens = sim("sim/weather/rho");
  double temp = sim("sim/weather/temperature_sealevel_c");
  const double press = sim("sim/weather/barometer_sealevel_inhg") * 25.4;
  const double rna_thres = temp * (44 - 36.5) / 100 + 43;
  temp = temp + (760 - press) / 40 * 14.7;
  tme = tme + passed;
  tas_LP = passed / (T_tas + passed) * sim("sim/flightmodel2/position/true_airspeed") * 3.6 + tas_LP * T_tas / (T_tas + passed);
  const double high_idle = idle_rpm;
  const double d_isa = get(D_engines_d_isa_temp);
  q = dens * std::pow((tas_LP / 3.6), 2) / 2;
  const double gnd_fade = fmax2(0, 1 - q / gnd_q_ref);
  static const D kApd[3] = {D_start_apd_working_1, D_start_apd_working_2, D_start_apd_working_3};
  for (int e = 0; e < 3; e++) {
    if (flame[e] > 0 || get(kApd[e]) > 0) n2_runout[e] = rpm_g[e];
    else {
      n2_runout[e] = fmax2(n2_runout[e] + (-n2_c_aero * dens * std::pow(n2_runout[e], 2) + n2_c_q * q -
                                           n2_runout_fr(n2_runout[e]) - n2_c_f_gnd * gnd_fade) / n2_M_rot * passed, 0);
      rpm_g[e] = n2_runout[e];
      sim_set("sim/flightmodel/engine/ENGN_N2_", n2_runout[e], e);
    }
  }
  const double n2c_k = n2_corr_k();
  for (int e = 0; e < 3; e++) rpm_g[e] = n2_native_to_real(rpm_g[e] * n2c_k);

  N1_need[0] = rpm_g[0];
  hp_needle(0, N1_need[0], 0.3, 1, 0.2, 20, 0);
  put(D_gauges_engine_rpm_high_1, fmin2(98.5, ang1_act[0]));
  N1_need[1] = rpm_g[1];
  hp_needle(1, N1_need[1], 0.9, 2, 0.17, 20, 1.5);
  put(D_gauges_engine_rpm_high_2, fmin2(98.5, ang1_act[1]));
  N1_need[2] = rpm_g[2];
  if (get(D_failures_kpp_3_fail) > 0) N1_need[2] = interpolate(kpp_fail_table, rpm_g[2]);
  hp_needle(2, N1_need[2], 0.3, 1, 0.21, 19, 0);
  put(D_gauges_engine_rpm_high_3, fmin2(98.5, ang1_act[2]));

  for (int e = 0; e < 3; e++)
    if (passed != 0) delta_rpm[e] = (rpm_g[e] - rpm_last[e]) / passed;
  for (int e = 0; e < 3; e++) rpm_last[e] = rpm_g[e];

  const double n1i = n1_from_n2(idle_rpm, d_isa, alt_baro / 1000, tas_LP);
  const double low_idle1 = fmax2(30, n1i - rna[0]);
  const double low_idle2 = fmax2(30, n1i - rna[1] - interpolate(eng2_n1_corr_tbl, idle_rpm));
  const double low_idle3 = fmax2(30, n1i - rna[2]);
  const double c_q = c_q_base * interpolate(c_q_corr_table, tas_LP);
  const double hi2 = std::pow(high_idle, 2);
  c_turb[0] = c_aero * dens * std::pow(low_idle1, 2) / hi2 - c_q * q / hi2;
  c_turb[1] = c_aero * dens * std::pow(low_idle2, 2) / hi2 - c_q * q / hi2;
  c_turb[2] = c_aero * dens * std::pow(low_idle3, 2) / hi2 - c_q * q / hi2;

  const double wdir = sim("sim/weather/aircraft/wind_now_direction_degt"), adir = sim("sim/flightmodel/position/mag_psi");
  double wind_angle = fmin2(wdir - adir, 360 - wdir + adir);
  if (tas_LP > 80) wind_angle = 0;
  const double covers = get(D_anim_engine_caps);
  const double revL = sim("sim/flightmodel2/engines/thrust_reverser_deploy_ratio", 0);
  const double revR = sim("sim/flightmodel2/engines/thrust_reverser_deploy_ratio", 2);
  const double cw = std::cos(wind_angle / 180 * 3.14);
  double q1 = q * cw * (1 - covers) * (1 - 0.5 * revL);
  const double q2 = q * cw * (1 - covers);
  double q3 = q * cw * (1 - covers) * (1 - 0.5 * revR);
  if (std::fabs(wind_angle) > 90) {
    q1 = q1 / 2 * (1 - revL);
    q3 = q3 / 2 * (1 - revR);
  }
  const double alt_km = alt_baro / 1000;

  N2_need_old[0] = n1_from_n2(ang1_act[0], d_isa, alt_km, tas_LP) - rna[0];
  N2_need_old[0] = N2_need_old[0] * interpolate(n1_start_corr_tbl_1, ang1_act[0]);
  rna_step(0, rna_thres, rna_thres);
  if (N2_need[0] >= 0)
    a_N1 = c_turb[0] * std::pow(ang1_act[0], 2) * (0.2 + 0.8 * flame[0]) - c_aero * dens * std::pow(N2_need[0], 2) + c_q * q1 -
           c_f * fmin2(N2_need[0] / 0.001, 1) - n1_c_f_gnd * (1 - fmin2(flame[0], 1)) * gnd_fade;
  else
    a_N1 = c_turb[0] * std::pow(ang1_act[0], 2) * (0.2 + 0.8 * flame[0]) + c_aero * dens * std::pow(N2_need[0], 2) + c_q * q1 -
           c_f * fmax2(N2_need[0] / 0.001, -1);
  if (start_timer > 3) N2_need[0] = N2_need[0] + a_N1 / M_rot * passed;
  if (std::fabs(N2_need[0]) < N2_need_old[0] * flame[0]) N2_need[0] = N2_need_old[0] * flame[0];
  lp_needle(0, 1, 2, 0.57, 2);
  put(D_gauges_engine_rpm_low_1, ang2_act[0]);

  N2_need_old[1] = n1_from_n2(ang1_act[1], d_isa, alt_km, tas_LP) - rna[1] - interpolate(eng2_n1_corr_tbl, ang1_act[1]);
  N2_need_old[1] = N2_need_old[1] * interpolate(n1_start_corr_tbl_1, ang1_act[1]);
  rna_step(1, rna_thres + 0.5, rna_thres + 0.25);
  a_N1 = c_turb[1] * std::pow(ang1_act[1], 2) * (0.2 + 0.8 * flame[1]) - c_aero * sim("sim/weather/rho") * std::pow(N2_need[1], 2) +
         c_q * q2 - c_f - n1_c_f_gnd * (1 - fmin2(flame[1], 1)) * gnd_fade;
  N2_need[1] = N2_need[1] + a_N1 / M_rot * passed;
  N2_need[1] = fmax2(N2_need_old[1] * flame[1], N2_need[1]);
  lp_needle(1, 1, 2, 0.66, 3);
  put(D_gauges_engine_rpm_low_2, ang2_act[1]);

  N2_need_old[2] = n1_from_n2(ang1_act[2], d_isa, alt_km, tas_LP) - rna[2];
  N2_need_old[2] = N2_need_old[2] * interpolate(n1_start_corr_tbl_1, ang1_act[2]);
  rna_step(2, rna_thres - 0.5, rna_thres + 0.5);
  if (N2_need[2] >= 0)
    a_N1 = c_turb[2] * std::pow(ang1_act[2], 2) * (0.2 + 0.8 * flame[2]) - c_aero * dens * std::pow(N2_need[2], 2) + c_q * q3 -
           c_f * fmin2(N2_need[2] / 0.001, 1) - n1_c_f_gnd * (1 - fmin2(flame[2], 1)) * gnd_fade;
  else
    a_N1 = c_turb[2] * std::pow(ang1_act[2], 2) * (0.2 + 0.8 * flame[2]) + c_aero * dens * std::pow(N2_need[2], 2) + c_q * q3 -
           c_f * fmax2(N2_need[2] / 0.001, -1);
  if (start_timer > 3) N2_need[2] = N2_need[2] + a_N1 / M_rot * passed;
  if (std::fabs(N2_need[2]) < N2_need_old[2] * flame[2]) N2_need[2] = N2_need_old[2] * flame[2];
  lp_needle(2, 1.1, 1, 0.45, 1);

  if (N2_need[0] < 2) fan_1 = fan_1 + N2_need[0] / 100 * rpm_knd / 60 * 360 * passed;
  if (fan_1 >= 360) fan_1 = fan_1 - 360;
  if (N2_need[2] < 2) fan_3 = fan_3 + N2_need[2] / 100 * rpm_knd / 60 * 360 * passed;
  if (fan_3 >= 360) fan_3 = fan_3 - 360;
  for (int e = 0; e < 3; e++) N2_need_prev[e] = N2_need[e];
  put(D_gauges_engine_rpm_low_3, ang2_act[2]);
  put(D_engines_rna_1, b2i(rna[0] > 5));
  put(D_engines_rna_2, b2i(rna[1] > 5));
  put(D_engines_rna_3, b2i(rna[2] > 5));
  put(D_engines_nk_rotation_1, fan_1);
  put(D_engines_nk_rotation_3, fan_3);
  {
    static double fan_vis[2] = {37, 211}, lp_vis[2], lp_prev[2];
    static int lv_ang[2] = {-2, -2}, lv_lp[2] = {-2, -2};
    if (lv_ang[0] == -2) {
      lv_ang[0] = lvar_id("T154_fan_angle_1"); lv_ang[1] = lvar_id("T154_fan_angle_3");
      lv_lp[0] = lvar_id("T154_fan_lp_1"); lv_lp[1] = lvar_id("T154_fan_lp_3");
    }
    for (int k = 0; k < 2; k++) {
      const int e = k ? 2 : 0;
      const double lp_model = fmax2(0, N2_need[e]);
      if (flame[e] >= 0.5 || gnd_fade <= 0) lp_vis[k] = lp_model;
      else {
        const double d = lp_model - lp_prev[k];
        lp_vis[k] = fmax2(0, fmin2(lp_model, lp_vis[k] + d - (d <= 0 ? 0.15 * gnd_fade * passed : 0)));
      }
      lp_prev[k] = lp_model;
      const double lp = lp_vis[k];
      const double real_dps = lp / 100 * rpm_knd / 60 * 360;
      const double one_pct = rpm_knd / 6000 * 360;
      const double vis_dps = lp <= 1 ? real_dps : fmin2(one_pct + (lp - 1) * (600 - one_pct) / 24, 600);
      fan_vis[k] = std::fmod(fan_vis[k] + vis_dps * passed, 360);
      if (lv_ang[k] >= 0) lvar_set(lv_ang[k], fan_vis[k]);
      if (lv_lp[k] >= 0) lvar_set(lv_lp[k], lp);
    }
  }
  put(D_engines_knd_1, N2_need[0]);
  put(D_engines_knd_3, N2_need[2]);
}

static void oil_qty_gau() {
  static const D kNow[3] = {D_failures_engn_oil_qty_1, D_failures_engn_oil_qty_2, D_failures_engn_oil_qty_3};
  static const D kQty[3] = {D_gauges_eng_oil_qty_1, D_gauges_eng_oil_qty_2, D_gauges_eng_oil_qty_3};
  static const D kP[3] = {D_gauges_eng_oil_qty_1_p, D_gauges_eng_oil_qty_2_p, D_gauges_eng_oil_qty_3_p};
  static const D kH[3] = {D_gauges_eng_oil_qty_1_h, D_gauges_eng_oil_qty_2_h, D_gauges_eng_oil_qty_3_h};
  double act[3];
  for (int e = 0; e < 3; e++) {
    act[e] = get(kQty[e]);
    double qty = get(kNow[e]) - fmin2(15, rpm_last[e]) * 0.05;
    if (get(kP[e]) > 0) qty = 35;
    else if (get(kH[e]) > 0) qty = 5;
    act[e] = act[e] + (qty - act[e]) * passed * b2i(power_115);
  }
  if (power_115 && !power_115_prev) {
    put(kQty[0], 5);
    put(kQty[1], 7);
    put(kQty[2], 6);
  } else {
    for (int e = 0; e < 3; e++) put(kQty[e], fmax2(5, act[e]));
  }
  power_115_prev = power_115;
}

void snap_stopped(bool cold) {
  for (int e = 0; e < 3; e++) {
    n2_runout[e] = 0;
    if (cold) { t_turb[e] = sim_thermo(); oil_tmp[e] = case_temp[e] = brg_temp[e] = sim_thermo(); }
  }
}
void snap_n2(double v) { for (int e = 0; e < 3; e++) if (n2_runout[e] < v) n2_runout[e] = v; }
static void init() {
  mach_eff_id = dyn("tu154b2/custom/sc/mach_eff", 'f');
  MASTER = get(D_tu154b2_crew_ismaster) != 1;
  passed = fmin2(get(D_time_frame_time), 1);
  start_timer = 0;
  power_27_L = get(D_elec_bus27_volt_left) > 13;
  power_27_R = get(D_elec_bus27_volt_right) > 13;
  power_36_L = get(D_elec_bus36_volt_left) > 30;
  power_36_R = get(D_elec_bus36_volt_right) > 30;
  power_115 = get(D_elec_bus115_1_volt) > 110;
  power_115_prev = get(D_elec_bus115_1_volt) > 110;
  for (int e = 0; e < 3; e++) {
    rna[e] = 0; c_turb[e] = 1; delta_rpm[e] = 0; rpm_last[e] = 0;
    ang1_act[e] = ang2_act[e] = N2_need_prev[e] = N2_need[e] = N2_need_old[e] = N1_need[e] = n2_runout[e] = 0;
    needle_move[e] = 0; rpm_g[e] = 0;
    fuelP_act[e] = oilP_act[e] = oilT_act[e] = 0;
    egt_actual[e] = egt_new[e] = egt_sens[e] = ite[e] = 0;
    FF_act[e] = 200;
  }
  tme = 0;
  vibr_actual = vibr_1_actual = vibr_2_actual = vibr_3_actual = 0;
  for (int e = 0; e < 3; e++) c_vibr[e] = (lrandom() - 0.5) / 3.5;
  for (int e = 0; e < 3; e++) t_turb[e] = sim_thermo();
  tas_LP = 0;
  for (int e = 0; e < 3; e++) {
    oil_tmp[e] = sim_thermo();
    case_temp[e] = oil_tmp[e];
    brg_temp[e] = oil_tmp[e];
  }
  case_temp_22 = oil_tmp[1];
  a_N1 = 0; q = 0;
  fan_1 = lrandom() * 360;
  fan_3 = lrandom() * 360;
}

static void update() {
  passed = get(D_time_frame_time);
  MASTER = get(D_tu154b2_crew_ismaster) != 1;
  power_27_L = get(D_elec_bus27_volt_left) > 13;
  power_27_R = get(D_elec_bus27_volt_right) > 13;
  power_115 = get(D_elec_bus115_1_volt) > 105;
  power_36_L = get(D_elec_bus36_volt_left) > 30;
  power_36_R = get(D_elec_bus36_volt_right) > 30;
  if (MASTER) {
    tachometers();
    egt_gauges();
    emi3();
    fuel_flow();
    vibra_gau();
  }
  oil_qty_gau();
}

}}

T154_SYSTEM(engine_gauges, 152, ::t154::engine_gauges::init, ::t154::engine_gauges::update)
