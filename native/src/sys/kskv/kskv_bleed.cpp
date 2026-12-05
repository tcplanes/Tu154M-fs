// Tu-154M native, stream ENV: port of xp154 Custom Module/kskv/kskv_bleed.lua (component 2 of kskv).
// Engine / APU bleed air: engine bleed valves (0.2 /s), main left / right valves (closed while the start system works),
// flow per engine from N2, altitude, temperature, density, ram air; PSVP flow limiters in two models (xp154 choke model,
// or the regulator used when sim/custom/t154cfg/apu_heat_start = 1); outputs the bleed flows for kskv_cond / sard.
#include <cmath>
#include "../../core/t154.h"
#include "../anim/env_util.h"

namespace t154 { namespace kskv_bleed {
using namespace env;

static const double c_psvp = 0.01 * 0.6, d_max = 0.1;
static double main_valve_L, main_valve_R, psvp_L, psvp_R, flow_left, flow_right, flow_left_psvp, flow_right_psvp,
    flow_left_prev, flow_right_prev, psvp_L_choke, psvp_R_choke, air_L, air_R, counter, start_timer, cold_seq_seen,
    vlv_psvp_L, vlv_psvp_R, MF_psvp_L, MF_psvp_R;
static bool notLoaded;

static void init() {
  main_valve_L = main_valve_R = psvp_L = psvp_R = 1;
  flow_left = flow_right = flow_left_psvp = flow_right_psvp = flow_left_prev = flow_right_prev = 0;
  psvp_L_choke = psvp_R_choke = air_L = air_R = counter = start_timer = 0;
  notLoaded = true;
  cold_seq_seen = get(D_startup_cold_seq);
  vlv_psvp_L = vlv_psvp_R = 1;
  MF_psvp_L = MF_psvp_R = 0;
}

static void reset_vars() {
  if (get(D_gauges_engine_rpm_high_1) < 10 && get(D_gauges_engine_rpm_high_2) < 10 &&
      get(D_gauges_engine_rpm_high_3) < 10) {
    main_valve_L = main_valve_R = 0;
    psvp_L = psvp_R = 0;
    vlv_psvp_L = vlv_psvp_R = 0;
    flow_left = flow_right = 0;
  }
  notLoaded = false;
}

static double lmin(double a, double b) { return b < a ? b : a; }   // Lua math.min(a, b)

double engine_airflow(double altitude, double cab_altitude, double kvd, double temperature, double density,
                      double tas) {
  const double scale = -2.727 * altitude / 1000 + 330;
  const double flow_low = 3.8 * std::pow(kvd, 1.388);
  const double flow_high = 0.01289 * std::pow(kvd, 2.656);
  double flow = flow_low * (1 - lmin(altitude, 11000) / 11000) + flow_high * (lmin(altitude, 11000) / 11000);
  const double temp_correction = -0.02 * temperature + 1.3;
  const double q_add = density / 2 * std::pow(tas, 2) * 0.0003;
  flow = flow / scale * density / 1.225 * (1 + cab_altitude * 0.00015) * temp_correction + q_add / 3;
  if (flow < 0) flow = 0;
  if (flow != flow) flow = 0;
  return flow;
}

static double apu_airflow(double altitude, double cab_altitude, double kvd, double temperature, double density,
                          double tas) {
  const double scale = -2.727 * altitude / 1000 + 330;
  double flow = 4400 * kvd / 100;
  const double temp_correction = -0.02 * temperature + 1.3;
  const double q_add = density / 2 * std::pow(tas, 2) * 0.0003;
  flow = flow / scale * density / 1.225 * (1 + cab_altitude * 0.00015) * temp_correction + q_add / 3;
  if (flow < 0) flow = 0;
  if (flow != flow) flow = 0;
  return flow;
}

static double valve_step(double v, bool fail, double sw, double passed) {
  if (!fail) v = v + (sw * 2 - 1) * passed * 0.2;
  else v = v - passed * 0.2;
  if (v > 1) v = 1; else if (v < 0) v = 0;
  return v;
}

static void update() {
  const double passed = get(D_time_frame_time);
  counter = counter + passed;
  if (counter > 0.3 && notLoaded) reset_vars();
  if (get(D_tu154b2_crew_ismaster) == 1) return;

  if (get(D_startup_cold_seq) != cold_seq_seen) {   // EFB cold & dark sequence
    cold_seq_seen = get(D_startup_cold_seq);
    main_valve_L = main_valve_R = psvp_L = psvp_R = vlv_psvp_L = vlv_psvp_R = 0;
    flow_left = flow_right = 0;
    put(D_bleed_eng_airvalve_1, 0); put(D_bleed_eng_airvalve_2, 0); put(D_bleed_eng_airvalve_3, 0);
  }
  if (start_timer < 30) start_timer = start_timer + passed;
  const bool power_L = get(D_elec_bus27_volt_left) > 13;
  const bool power_R = get(D_elec_bus27_volt_right) > 13;
  double valve_1 = get(D_bleed_eng_airvalve_1), valve_2 = get(D_bleed_eng_airvalve_2),
         valve_3 = get(D_bleed_eng_airvalve_3);
  if (power_L) valve_1 = valve_step(valve_1, get(D_failures_airbleed_1) == 1, get(D_switchers_airbleed_eng_valve_1), passed);
  if (power_R) {
    valve_2 = valve_step(valve_2, get(D_failures_airbleed_2) == 1, get(D_switchers_airbleed_eng_valve_2), passed);
    valve_3 = valve_step(valve_3, get(D_failures_airbleed_3) == 1, get(D_switchers_airbleed_eng_valve_3), passed);
  }
  const double acf_alt = sim("sim/flightmodel2/position/pressure_altitude") * 0.3048;
  const double cab_alt = sim("sim/cockpit/pressure/cabin_altitude_actual_ft") * 0.3048;
  const double temp_le = sim("sim/weather/aircraft/temperature_leadingedge_deg_c");
  const double dens = sim("sim/weather/rho");
  const double tas = sim("sim/flightmodel2/position/true_airspeed");
  const double eng_airflow_1 =
      valve_1 * engine_airflow(acf_alt, cab_alt, get(D_gauges_engine_rpm_high_1), temp_le, dens, tas) * 100;
  const double eng_airflow_2 =
      valve_2 * engine_airflow(acf_alt, cab_alt, get(D_gauges_engine_rpm_high_2), temp_le, dens, tas) * 100;
  const double eng_airflow_3 =
      valve_3 * engine_airflow(acf_alt, cab_alt, get(D_gauges_engine_rpm_high_3), temp_le, dens, tas) * 100;
  const double eng_airflow_4 =
      get(D_eng_apu_air_doors) * apu_airflow(acf_alt, cab_alt, get(D_eng_apu_n1), temp_le, dens, tas) * 100;
  const double bleed_air_available = bool2int(eng_airflow_1 + eng_airflow_2 + eng_airflow_3 + eng_airflow_4 > 50);
  const double main_vlv_power_L = bool2int(power_L), main_vlv_power_R = bool2int(power_R);
  if (!(get(D_start_start_sys_work) == 1)) {
    main_valve_L = main_valve_L + get(D_switchers_airbleed_air_valve_left) * passed * 0.1 * main_vlv_power_L;
    main_valve_R = main_valve_R + get(D_switchers_airbleed_air_valve_right) * passed * 0.1 * main_vlv_power_R;
  } else {
    main_valve_L = main_valve_L - passed * 0.1 * main_vlv_power_L;
    main_valve_R = main_valve_R - passed * 0.1 * main_vlv_power_R;
  }
  if (main_valve_L > 1) main_valve_L = 1; else if (main_valve_L < 0) main_valve_L = 0;
  if (main_valve_R > 1) main_valve_R = 1; else if (main_valve_R < 0) main_valve_R = 0;
  flow_left = (eng_airflow_1 + eng_airflow_2 * 0.5 + eng_airflow_4 * 0.5) * main_valve_L;
  flow_right = (eng_airflow_3 + eng_airflow_2 * 0.5 + eng_airflow_4 * 0.5) * main_valve_R;
  const bool psvp_power_L = get(D_switchers_airbleed_psvp_left_on) == 1 && power_L &&
                            get(D_failures_psvp_fail_left) == 0 && start_timer > 20;
  const bool psvp_power_R = get(D_switchers_airbleed_psvp_right_on) == 1 && power_R &&
                            get(D_failures_psvp_fail_right) == 0 && start_timer > 20;

  if (get(D_simc_t154cfg_apu_heat_start) == 0) {   // xp154 PSVP choke model
    if (!psvp_power_L) psvp_L = psvp_L + passed;
    else if (flow_left < 590) psvp_L = psvp_L + passed * 0.05;
    else if (flow_left > 620) psvp_L = psvp_L - passed * (flow_left - 620) * 0.1;
    if (!psvp_power_R) psvp_R = psvp_R + passed;
    else if (flow_right < 590) psvp_R = psvp_R + passed * 0.05;
    else if (flow_right > 620) psvp_R = psvp_R - passed * (flow_right - 620) * 0.1;
    if (psvp_L > 1) psvp_L = 1; else if (psvp_L < 0) psvp_L = 0;
    if (psvp_R > 1) psvp_R = 1; else if (psvp_R < 0) psvp_R = 0;
    flow_left = (eng_airflow_1 + eng_airflow_2 * 0.5 + eng_airflow_4 * 0.5) * main_valve_L;
    flow_right = (eng_airflow_3 + eng_airflow_2 * 0.5 + eng_airflow_4 * 0.5) * main_valve_R;
    if (psvp_power_L && flow_left > flow_left_psvp)
      flow_left_psvp = 20 / (20 + passed) * flow_left_psvp + passed / (20 + passed) * flow_left;
    else flow_left_psvp = flow_left;
    if (flow_left_prev > flow_left_psvp) psvp_L_choke = psvp_L_choke + (flow_left_psvp - psvp_L_choke - 625) * passed * 0.9;
    else psvp_L_choke = psvp_L_choke + (flow_left_psvp - psvp_L_choke - 625) * passed * 0.5;
    psvp_L_choke = (0 > psvp_L_choke ? 0 : psvp_L_choke) * bool2int(psvp_power_L);
    if (psvp_power_R && flow_right > flow_right_psvp)
      flow_right_psvp = 20 / (20 + passed) * flow_right_psvp + passed / (20 + passed) * flow_right;
    else flow_right_psvp = flow_right;
    if (flow_right_prev > flow_right_psvp) psvp_R_choke = psvp_R_choke + (flow_right_psvp - psvp_R_choke - 625) * passed * 0.9;
    else psvp_R_choke = psvp_R_choke + (flow_right_psvp - psvp_R_choke - 625) * passed * 0.5;
    psvp_R_choke = (0 > psvp_R_choke ? 0 : psvp_R_choke) * bool2int(psvp_power_R);
    flow_left_prev = flow_left_psvp;
    flow_right_prev = flow_right_psvp;
    air_L = flow_left_psvp - psvp_L_choke;
    air_R = flow_right_psvp - psvp_R_choke;
    if (air_L - get(D_bleed_air_usage_L) > 25 * passed && psvp_power_L) air_L = get(D_bleed_air_usage_L) + 25 * passed;
    if (air_R - get(D_bleed_air_usage_R) > 25 * passed && psvp_power_R) air_R = get(D_bleed_air_usage_R) + 25 * passed;
  } else {                                          // PSVP regulator
    double psvp_tgt_L = 0;
    if (psvp_power_L && flow_left > 25) psvp_tgt_L = 650;
    else if (psvp_power_L && flow_left <= 25) vlv_psvp_L = vlv_psvp_L - d_max * passed;
    else if (!psvp_power_L) vlv_psvp_L = vlv_psvp_L + d_max * passed;
    const double d_tgt_L = (MF_psvp_L - psvp_tgt_L) / 100;
    vlv_psvp_L = vlv_psvp_L - c_psvp * d_tgt_L * passed;
    if (vlv_psvp_L > 1) vlv_psvp_L = 1; else if (vlv_psvp_L < 0) vlv_psvp_L = 0;
    MF_psvp_L = psvp_power_L ? flow_left * vlv_psvp_L : flow_left;
    double psvp_tgt_R = 0;
    if (psvp_power_R && flow_right > 25) psvp_tgt_R = 650;
    else if (psvp_power_R && flow_right <= 25) vlv_psvp_R = vlv_psvp_R - d_max * passed;
    else if (!psvp_power_R) vlv_psvp_R = vlv_psvp_R + d_max * passed;
    const double d_tgt_R = (MF_psvp_R - psvp_tgt_R) / 100;
    vlv_psvp_R = vlv_psvp_R - c_psvp * d_tgt_R * passed;
    if (vlv_psvp_R > 1) vlv_psvp_R = 1; else if (vlv_psvp_R < 0) vlv_psvp_R = 0;
    MF_psvp_R = psvp_power_R ? flow_right * vlv_psvp_R : flow_right;
    air_L = MF_psvp_L;
    air_R = MF_psvp_R;
  }
  put(D_bleed_eng_airvalve_1, valve_1);
  put(D_bleed_eng_airvalve_2, valve_2);
  put(D_bleed_eng_airvalve_3, valve_3);
  sim_puti("sim/cockpit2/bleedair/actuators/engine_bleed_sov", bool2int(valve_1 > 0.5), 0);
  sim_puti("sim/cockpit2/bleedair/actuators/engine_bleed_sov", bool2int(valve_2 > 0.5), 1);
  sim_puti("sim/cockpit2/bleedair/actuators/engine_bleed_sov", bool2int(valve_3 > 0.5), 2);
  if (eng_airflow_1 == eng_airflow_1 && eng_airflow_2 == eng_airflow_2 && eng_airflow_3 == eng_airflow_3 &&
      eng_airflow_4 == eng_airflow_4) {
    put(D_bleed_air_usage_L, air_L);
    put(D_bleed_air_usage_R, air_R);
    put(D_kskv_bleed_avail, bleed_air_available);
    put(D_bleedair_valve_left, main_valve_L);
    put(D_bleedair_valve_right, main_valve_R);
    put(D_bleedair_eng_1_bleed, eng_airflow_1 * main_valve_L);
    put(D_bleedair_eng_2_bleed, eng_airflow_2 * (main_valve_L + main_valve_R) / 2);
    put(D_bleedair_eng_3_bleed, eng_airflow_3 * main_valve_R);
  }
}

}}  // namespace t154::kskv_bleed

T154_SYSTEM(kskv_bleed, 182, ::t154::kskv_bleed::init, ::t154::kskv_bleed::update)
