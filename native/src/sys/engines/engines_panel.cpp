// Tu-154M native: port of xp154 Custom Module/engines_system/engines_panel.lua (engineer engine panel lamps, front
// panel ENGINE FAIL / REVERSE lamps incl. the acceleration flash, small fuel / oil lamps). Component 1 of
// engines_system (order 151).
// Not here: reset_switchers() startup positions and the gauges_on cap guards (CLICKS: sw_init / sw_panels) and the
// switch click sounds of check_controls() (sounds port, stream SND).
#include "eng_util.h"

namespace t154 { namespace engines_panel {
using namespace eu;

static double passed, sim_start_timer;
static double eng_fail_src[3], rev_L, rev_R, eng_block_brt, revers_flap_L_last, revers_flap_R_last;

// ---- acceleration flash of ENGINE FAIL (xp154 accf_*) ----------------------------------------------------------------
static const double ACCF_N2 = 72, ACCF_REARM = 68, ACCF_MIN_RATE = 2.0, ACCF_SEC_PER_RATE = 0.25, ACCF_EGT_SCALE = 45;
static const double ACCF_FACTOR_MIN = 0.3, ACCF_FACTOR_MAX = 2.0, ACCF_MAX_TIME = 2.5, ACCF_EVAL_DELAY = 0.4;
static double accf_last[3], accf_rate[3], accf_timer[3], accf_fevt[3];
static bool accf_armed[3], accf_farm[3];

static double accf_egt(double rpm, double temp, double alt_km) {
  return 1.03755728906152009522e-02 + 1.00010420877229377901e+00 * temp + 1.94800724821419137811e+01 * rpm -
         8.51458629305168331568e-06 * temp * temp + 3.99068120435730894213e-02 * temp * rpm -
         4.04566507886464810095e-01 * rpm * rpm + 1.28411028313892965633e-04 * temp * temp * rpm -
         5.39729923454061776347e-04 * temp * rpm * rpm + 2.80693214389386713759e-03 * rpm * rpm * rpm - 4 * alt_km;
}
static double accf_duration(double rate, double rpm) {
  if (rate <= ACCF_MIN_RATE) return 0;
  const double alt_km = sim("sim/flightmodel2/position/pressure_altitude") / 3.28084 / 1000;
  const double d_egt = accf_egt(rpm, sim("sim/weather/temperature_le_c"), alt_km) - accf_egt(rpm, 15, 0);
  double f = std::exp(d_egt / ACCF_EGT_SCALE);
  f = fmax2(ACCF_FACTOR_MIN, fmin2(ACCF_FACTOR_MAX, f));
  return fmin2(ACCF_MAX_TIME, (rate - ACCF_MIN_RATE) * ACCF_SEC_PER_RATE * f);
}
static double eng_accel_flash(int e, double rpm, double dt) {
  const double last = accf_last[e];
  if (last >= 0 && dt > 0) {
    const double r = (rpm - last) / dt;
    accf_rate[e] = accf_rate[e] + (r - accf_rate[e]) * fmin2(1, dt * 5);
  }
  const double rate = accf_rate[e];
  if (rpm < ACCF_REARM) accf_armed[e] = true;
  if (accf_armed[e] && last >= 0 && last < ACCF_N2 && rpm >= ACCF_N2) {
    accf_armed[e] = false;
    accf_farm[e] = false;
    accf_timer[e] = fmax2(accf_timer[e], accf_duration(rate, rpm));
  }
  if (std::fabs(rate) < 0.5) accf_farm[e] = true;
  if (accf_farm[e] && rpm > ACCF_N2 && rate > ACCF_MIN_RATE && accf_fevt[e] < 0) {
    accf_farm[e] = false;
    accf_fevt[e] = 0;
  }
  if (accf_fevt[e] >= 0) {
    accf_fevt[e] = accf_fevt[e] + dt;
    if (accf_fevt[e] >= ACCF_EVAL_DELAY) {
      accf_timer[e] = fmax2(accf_timer[e], accf_duration(rate, rpm));
      accf_fevt[e] = -1;
    }
  }
  accf_timer[e] = fmax2(0, accf_timer[e] - dt);
  accf_last[e] = rpm;
  return accf_timer[e] > 0 ? 1 : 0;
}

static double lim_brt(double volt) { return fmax2((volt - 10) / 18.5, 0); }

static void small_lamps() {
  const double test_btn = get(D_buttons_lamp_test_engines) * lim_brt(get(D_elec_bus27_volt_right));
  const double lamps_brt = lim_brt(fmax2(get(D_elec_bus27_volt_left), get(D_elec_bus27_volt_right)));
  put(D_lights_small_starter_high_rpm_1, fmax2(0, test_btn));
  put(D_lights_small_starter_high_rpm_2, fmax2(0, test_btn));
  put(D_lights_small_starter_high_rpm_3, fmax2(0, test_btn));
  double fuel_2500_brt = sim("sim/flightmodel/weight/m_fuel", 0) < 2500 ? 1 : 0;
  put(D_alarm_speaker_fuel, fuel_2500_brt);
  put(D_lights_small_fuel_2500, fmax2(fuel_2500_brt * lamps_brt, test_btn));
  double used = 0;
  if (get(D_fuel_pump_tank2_left_work1) + get(D_fuel_pump_tank2_left_work2) + get(D_fuel_pump_tank2_right_work1) +
              get(D_fuel_pump_tank2_right_work2) + get(D_fuel_pump_tank3_left_work1) + get(D_fuel_pump_tank3_left_work2) +
              get(D_fuel_pump_tank3_left_work3) + get(D_fuel_pump_tank3_right_work1) + get(D_fuel_pump_tank3_right_work2) +
              get(D_fuel_pump_tank3_right_work3) + get(D_fuel_pump_tank4_work1) + get(D_fuel_pump_tank4_work2) == 0 &&
      get(D_fuel_pump_tank1_1_work) + get(D_fuel_pump_tank1_2_work) + get(D_fuel_pump_tank1_3_work) +
              get(D_fuel_pump_tank1_4_work) > 0)
    used = 1;
  put(D_lights_small_fuel_tank1_used, fmax2(used * lamps_brt, test_btn));
  put(D_lights_small_oil_meter_1, fmax2(get(D_switchers_eng_gauges_on_1) * lamps_brt, test_btn));
  put(D_lights_small_oil_meter_2, fmax2(get(D_switchers_eng_gauges_on_2) * lamps_brt, test_btn));
  put(D_lights_small_oil_meter_3, fmax2(get(D_switchers_eng_gauges_on_3) * lamps_brt, test_btn));
}

// common lamps of one engine (each engine's xp154 function writes them in the same order)
struct EngIds {
  D vibra, danger, oil_qty, gauges_on, oil_level, oil_press, oil_p, bypass, vna33, high_vibro, chips, egt, high_temp,
      rt_stop, stop, fuel_press, fuel_p, filter, vna0, brg, stp, stp_test, stp_fail;
  double byp_lo, byp_hi, stp_lim;
};
static const EngIds kE[3] = {
    {D_gauges_eng_vibra_1, D_lights_engines_eng1_dangerous_vibro, D_gauges_eng_oil_qty_1, D_switchers_eng_gauges_on_1,
     D_lights_engines_eng1_oil_level, D_gauges_eng_oil_press_1, D_lights_engines_eng1_oil_p, D_lights_engines_eng1_bypass_valve,
     D_lights_engines_eng1_vna33, D_lights_engines_eng1_high_vibro, D_lights_engines_eng1_chips, D_simc_gauges_eng_egt_1_new,
     D_lights_engines_eng1_t_high, D_SC_engine_rt_stop1, D_simc_lights_engines_eng1_stop_gas, D_fuel_eng_fuel_press_1,
     D_lights_engines_eng1_fuel_p, D_lights_engines_eng1_filter_fail, D_lights_engines_eng1_vna0, D_gauges_eng_brg_temp_1,
     D_lights_engines_eng1_stp, D_simc_b2_stp_test_4, D_failures_stp_fail_1, 12, 73, 190},
    {D_gauges_eng_vibra_2, D_lights_engines_eng2_dangerous_vibro, D_gauges_eng_oil_qty_2, D_switchers_eng_gauges_on_2,
     D_lights_engines_eng2_oil_level, D_gauges_eng_oil_press_2, D_lights_engines_eng2_oil_p, D_lights_engines_eng2_bypass_valve,
     D_lights_engines_eng2_vna33, D_lights_engines_eng2_high_vibro, D_lights_engines_eng2_chips, D_simc_gauges_eng_egt_2_new,
     D_lights_engines_eng2_t_high, D_SC_engine_rt_stop2, D_simc_lights_engines_eng2_stop_gas, D_fuel_eng_fuel_press_2,
     D_lights_engines_eng2_fuel_p, D_lights_engines_eng2_filter_fail, D_lights_engines_eng2_vna0, D_gauges_eng_brg_temp_2,
     D_lights_engines_eng2_stp, D_simc_b2_stp_test_5, D_failures_stp_fail_2, 13, 78, 190},
    {D_gauges_eng_vibra_3, D_lights_engines_eng3_dangerous_vibro, D_gauges_eng_oil_qty_3, D_switchers_eng_gauges_on_3,
     D_lights_engines_eng3_oil_level, D_gauges_eng_oil_press_3, D_lights_engines_eng3_oil_p, D_lights_engines_eng3_bypass_valve,
     D_lights_engines_eng3_vna33, D_lights_engines_eng3_high_vibro, D_lights_engines_eng3_chips, D_simc_gauges_eng_egt_3_new,
     D_lights_engines_eng3_t_high, D_SC_engine_rt_stop3, D_simc_lights_engines_eng3_stop_gas, D_fuel_eng_fuel_press_3,
     D_lights_engines_eng3_fuel_p, D_lights_engines_eng3_filter_fail, D_lights_engines_eng3_vna0, D_gauges_eng_brg_temp_3,
     D_lights_engines_eng3_stp, D_simc_b2_stp_test_6, D_failures_stp_fail_3, 12.5, 75, 185}};
static const D kN2[3] = {D_SC_engine_nk8_kvd1, D_SC_engine_nk8_kvd2, D_SC_engine_nk8_kvd3};
static const char *const kFilter[3] = {"sim/operation/failures/rel_eng_lo0", "sim/operation/failures/rel_eng_lo1",
                                       "sim/operation/failures/rel_eng_lo2"};
static const char *const kFire[3] = {"sim/operation/failures/rel_engfir0", "sim/operation/failures/rel_engfir1",
                                     "sim/operation/failures/rel_engfir2"};

static void lamps_eng(int e) {
  const EngIds &k = kE[e];
  const double day_night = 1 - get(D_lights_day_night_set) * 0.25;
  const double test_btn = get(D_buttons_lamp_test_engines) * lim_brt(get(D_elec_bus27_volt_right));
  const double lamps_brt = lim_brt(get(e == 0 ? D_elec_bus27_volt_left : D_elec_bus27_volt_right)) * day_night;
  const double RPM = get(kN2[e]);
  const double vibr = get(k.vibra);
  put(k.danger, fmax2((vibr > 65 ? 1 : 0) * lamps_brt, test_btn));
  put(k.oil_level, fmax2(b2i(get(k.oil_qty) < 10) * get(k.gauges_on) * lamps_brt, test_btn));
  const double oil_p = get(k.oil_press);
  put(k.oil_p, fmax2((oil_p < 2.3 ? 1 : 0) * lamps_brt, test_btn));
  put(k.bypass, fmax2((RPM > k.byp_lo && RPM < k.byp_hi ? 1 : 0) * lamps_brt, test_btn));
  put(k.vna33, fmax2((RPM < 74 ? 1 : 0) * lamps_brt, test_btn));

  bool rev_flicker = false;
  if (e == 0) {
    if (RPM > 30) rev_L = sim("sim/flightmodel2/engines/thrust_reverser_deploy_ratio", 0);
    rev_flicker = rev_L != revers_flap_L_last && rev_L > 0.05 && rev_L < 0.95;
    put(D_lights_engines_eng1_reverse_lock, fmax2(rev_flicker ? 1 : 0, test_btn));   // xp154: no lamp brightness here
  } else if (e == 1) {
    put(D_lights_engines_eng_at_on, fmax2(b2i(get(D_absu_stu_mode) > 2), test_btn) * lamps_brt);
  } else {
    if (RPM > 30) rev_R = sim("sim/flightmodel2/engines/thrust_reverser_deploy_ratio", 2);
    const bool lock = rev_R != revers_flap_R_last && rev_R > 0.05 && rev_R < 0.9;
    put(D_lights_engines_eng3_reverse_lock, fmax2((lock ? 1 : 0) * lamps_brt, test_btn));
    rev_flicker = rev_R != revers_flap_R_last && rev_R > 0.05 && rev_R < 0.95;
  }

  put(k.high_vibro, fmax2((vibr > 55 ? 1 : 0) * lamps_brt, test_btn));
  const double chip_det = sim("sim/cockpit/warnings/annunciators/chip_detected", e);
  put(k.chips, fmax2(chip_det * lamps_brt, test_btn));
  put(k.high_temp, fmax2(b2i(get(k.egt) > 710) * lamps_brt, test_btn));
  put(k.stop, fmax2(get(k.rt_stop) * lamps_brt, test_btn));
  const double fuel_p = get(k.fuel_press);
  put(k.fuel_p, fmax2((1 - fuel_p) * lamps_brt, test_btn));
  put(k.filter, fmax2(b2i(sim(kFilter[e]) == 6), test_btn));
  put(k.vna0, fmax2((RPM < 91 ? 1 : 0) * lamps_brt, test_btn));
  if (e == 0) put(D_lights_engines_eng1_reverse_doors, fmax2((rev_L > 0.7 ? 1 : 0) * lamps_brt, test_btn));
  if (e == 1) {
    const double man_at = get(D_failures_absu_at_blocked);
    if (man_at > 0) eng_block_brt = 1;
    else if (man_at == 0 && get(D_controlls_throttle_lock) == 0 && eng_block_brt == 1) eng_block_brt = 0;
    eng_block_brt = fmax2(eng_block_brt * lamps_brt, test_btn);
    put(D_lights_engines_eng_block, eng_block_brt);
  }
  if (e == 2) put(D_lights_engines_eng3_reverse_doors, fmax2((rev_R > 0.7 ? 1 : 0) * lamps_brt, test_btn));
  double stp = 0;
  if ((get(k.brg) > k.stp_lim || get(k.stp_test) != 0) && get(k.stp_fail) == 0) stp = 1;
  put(k.stp, fmax2(stp * lamps_brt, test_btn));

  eng_fail_src[e] = b2i(eng_accel_flash(e, RPM, passed) > 0 || oil_p < 2.3 || rev_flicker || vibr > 55 || chip_det == 1 ||
                        fuel_p == 0 || (get(D_switchers_eng_fire_main_switch) * sim(kFire[e]) == 6) || get(k.egt) > 710);
  if (e == 0) revers_flap_L_last = rev_L;
  if (e == 2) revers_flap_R_last = rev_R;
}

static void lamps_fwd() {
  const double day_night = 1 - get(D_lights_day_night_set) * 0.25;
  const double test_btn = get(D_buttons_lamp_test_front) * lim_brt(get(D_elec_bus27_volt_right));
  const double lamps_brt_L = lim_brt(get(D_elec_bus27_volt_left)) * day_night;
  const double lamps_brt_R = lim_brt(get(D_elec_bus27_volt_right)) * day_night;
  if (get(D_SC_engine_nk8_kvd1) > 30) rev_L = sim("sim/flightmodel2/engines/thrust_reverser_deploy_ratio", 0);
  if (get(D_SC_engine_nk8_kvd3) > 30) rev_R = sim("sim/flightmodel2/engines/thrust_reverser_deploy_ratio", 2);
  put(D_lights_fp_reverse_1, fmax2((rev_L > 0.7 ? 1 : 0) * lamps_brt_L, test_btn));
  put(D_lights_fp_reverse_3, fmax2((rev_R > 0.7 ? 1 : 0) * lamps_brt_R, test_btn));
  put(D_lights_fp_eng_fail_1, fmax2(eng_fail_src[0] * lamps_brt_L, test_btn));
  put(D_lights_fp_eng_fail_2, fmax2(eng_fail_src[1] * lamps_brt_R, test_btn));
  put(D_lights_fp_eng_fail_3, fmax2(eng_fail_src[2] * lamps_brt_R, test_btn));
}

static void init() {
  passed = get(D_time_frame_time);
  sim_start_timer = 0;
  for (int e = 0; e < 3; e++) {
    eng_fail_src[e] = 0;
    accf_last[e] = -1; accf_rate[e] = 0; accf_timer[e] = 0; accf_fevt[e] = -1;
    accf_armed[e] = accf_farm[e] = true;
  }
  rev_L = rev_R = 0;
  eng_block_brt = 0;
  revers_flap_L_last = sim("sim/flightmodel2/engines/thrust_reverser_deploy_ratio", 0);
  revers_flap_R_last = sim("sim/flightmodel2/engines/thrust_reverser_deploy_ratio", 2);
}

static void update() {
  passed = get(D_time_frame_time);
  sim_start_timer = sim_start_timer + passed;
  if (sim_start_timer > 0.3) {
    lamps_eng(0);
    lamps_eng(1);
    lamps_eng(2);
    lamps_fwd();
    small_lamps();
  }
}

}}  // namespace t154::engines_panel

T154_SYSTEM(engines_panel, 151, ::t154::engines_panel::init, ::t154::engines_panel::update)
