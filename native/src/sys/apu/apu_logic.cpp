// Tu-154M native: port of xp154 Custom Module/apu_system/apu_logic.lua (TA-6A APU: doors, bleed flap, fuel pressure,
// starter sequence, RPM / EGT / oil model, start failures, runtime). Component 1 of apu_system (order 141).
// The xp154 print() diagnostics become log() lines. apu_fails.lua is commented out in xp154 apu_system.lua: not ported.
#include "../engines/eng_util.h"

namespace t154 { namespace apu_logic {
using namespace eu;

static const Pt off_tbl[] = {{-500, 30}, {-10, 30}, {0, 0}, {3, -4}, {4, -0.18}, {5, -0.18}, {10, -0.25}, {20, -2},
                             {30, -3}, {100, -20}, {120, -50}, {1000, -100}};
static const Pt starter_tbl[] = {{-500, 6}, {3, 6.25}, {7, 5}, {20, 3.1}, {30, 0}, {1000, 0}};
static const Pt fuel_tbl[] = {{-500, 0}, {0, 0}, {15, 0}, {19, 0}, {30, 4.6}, {40, 8.5}, {50, 9.15}, {55, 13},
                              {90, 30}, {94, 23.5}, {98, 20}, {102, 0}, {1000, 0}};
static const Pt oil_temp_tbl[] = {{-500, 10}, {-90, 1.1}, {-30, 1.07}, {0, 1.05}, {30, 1}, {150, 0.9}, {1000, 0.7}};
static const Pt starter_power_tbl[] = {{-500, 0.9}, {20, 0.9}, {26, 1}, {28.5, 1.15}, {1000, 1.15}};

static double RPM, oil_q, apd_work_time, apu_doors_pos, bleed_doors_pos, apu_burning_fuel, apu_starter, starter_work;
static bool starter_worked, starter_RPM_check;
static double apu_emerg_off, apu_fail_last_fuel, apu_fail_EGT, apu_fail_OIL_T;
static double egt_current, oil_temp, comp_temp, comp_heat_on;
static double starter_load_prev, bleed_load_prev, gen4_load_prev, bleed_doors_pos_prev, starter_run;
static double fuel_last, oil_temp_counter, rpm_offset, minusTimer, start_current, start_res;
static double false_bleed, apu_fire, start_timer, cold_seq_seen;

static double oat() { return sim("sim/cockpit2/temperature/outside_air_temp_degc"); }

static void init() {
  put(D_failures_apu_runtime, lrandom(280, 320) * 3600);
  RPM = 0;
  oil_q = 1;
  put(D_eng_apu_oil_q, 1);
  apd_work_time = 100;
  apu_doors_pos = get(D_anim_apu_doors);
  bleed_doors_pos = get(D_eng_apu_air_doors);
  apu_burning_fuel = 0; apu_starter = 0; starter_work = 1; starter_worked = false;
  apu_emerg_off = 0; apu_fail_last_fuel = 1; apu_fail_EGT = 1; apu_fail_OIL_T = 1; starter_RPM_check = false;
  egt_current = oat();
  oil_temp = fmax2(-30, oat());
  comp_temp = oat();
  comp_heat_on = 0; starter_load_prev = 0; bleed_load_prev = 0; gen4_load_prev = 0; bleed_doors_pos_prev = 0;
  starter_run = 0;
  fuel_last = get(D_eng_apu_fuel_last);
  oil_temp_counter = 0; rpm_offset = 0; minusTimer = 0; start_current = 0; start_res = 1;
  false_bleed = 0; apu_fire = 0; start_timer = 0;
  cold_seq_seen = get(D_startup_cold_seq);
}

static void update() {
  const double passed = get(D_time_frame_time);
  // laptop EFB "Cold and dark": APU bleed-air flap closed (its position, not only the switch)
  if (get(D_startup_cold_seq) != cold_seq_seen) {
    cold_seq_seen = get(D_startup_cold_seq);
    bleed_doors_pos = 0;
    put(D_eng_apu_air_doors, 0);
  }
  if (start_timer < 10) {
    start_timer = start_timer + passed;
    oil_temp = fmax2(-30, oat());
  }

  const bool MASTER = get(D_tu154b2_crew_ismaster) != 1;
  if (!MASTER) {
    RPM = get(D_eng_apu_n1);
    oil_q = get(D_eng_apu_oil_q);
    oil_temp = get(D_eng_apu_oil_t);
    apu_doors_pos = get(D_anim_apu_doors);
    bleed_doors_pos = get(D_eng_apu_air_doors);
    apu_burning_fuel = get(D_elec_apu_burning_fuel);
    egt_current = get(D_eng_apu_egt);
    return;
  }

  apu_fail_last_fuel = 1 - get(D_failures_apu_fail_fuel_left);
  apu_fail_EGT = 1 - get(D_failures_apu_fail_egt);
  apu_fail_OIL_T = 1 - get(D_failures_apu_fail_oilt);

  const double mode_sw = get(D_switchers_eng_apu_start_mode);
  const double main_sw = get(D_switchers_eng_apu_main_switch);
  const double power_apu = get(D_elec_apu_start_bus);
  const double bus_L = get(D_elec_bus27_volt_left);
  const double bus_R = get(D_elec_bus27_volt_right);

  double system_on = 0;
  if (bus_R > 13 && main_sw == 1) system_on = 1;
  else apu_fire = 0;
  if (sim("sim/operation/failures/rel_engfir3") == 6 && get(D_fire_fire_sys_cc) > 0) apu_fire = 1;

  // external doors
  apu_doors_pos = apu_doors_pos + bus_L * (system_on * (1 - apu_fire) * 2 - 1) * passed / (27 * 3);
  if (apu_doors_pos > 1) apu_doors_pos = 1;
  else if (apu_doors_pos < 0) apu_doors_pos = 0;

  // air bleed doors
  if (bus_R > 13 && RPM > 92 && get(D_failures_apu_press_fail) == 0 && get(D_eng_apu_ready) > 0)
    bleed_doors_pos = bleed_doors_pos + get(D_switchers_eng_apu_air_bleed) * passed * 0.2;
  else if (bus_R > 13)
    bleed_doors_pos = bleed_doors_pos - passed * 0.2;
  if (bleed_doors_pos > 1) bleed_doors_pos = 1;
  else if (bleed_doors_pos < 0) bleed_doors_pos = 0;

  // fuel pressure
  double fuel_current = 0;
  double fuel_press = get(D_eng_apu_fuel_p);
  if (mode_sw * system_on == 1 && power_apu > 13 && sim("sim/flightmodel/weight/m_fuel", 0) > 150) {
    fuel_press = fuel_press + passed * 1;
    fuel_current = 15;
  } else {
    fuel_press = fuel_press - passed * 1;
    fuel_current = 0;
  }
  if (fuel_press > 1) fuel_press = 1;
  else if (fuel_press < 0) fuel_press = 0;

  // starter work flag
  apd_work_time = apd_work_time + passed;
  if ((apd_work_time > 32 || RPM > 45) && !starter_worked) {
    apu_starter = 0;
    starter_worked = true;
  } else if (apd_work_time < 32 && apd_work_time > 0.2 && !starter_worked) {
    apu_starter = 1;
  }
  if (RPM > 92) {
    apu_starter = 0;
    apd_work_time = 100;
  }
  if (RPM > 92 || apd_work_time > 32) starter_worked = false;

  // fuel intro
  if (RPM > 16 && apd_work_time < 32 && fuel_press > 0.8 && apu_starter == 1) {
    if (fuel_last > 0.1 && apu_burning_fuel == 0) {
      double rand = lrandom(100 - fuel_last * 80);
      log("APU: previous start was faulty, fuel left inside; possibility %g, number %g", 100 - fuel_last * 80, rand);
      if (rand < 20) {
        apu_fail_last_fuel = 0;
        put(D_failures_apu_fail_fuel_left, 1);
        log("APU failed because of too much fuel in it before start");
      }
    }
    if (egt_current > 150 && apu_burning_fuel == 0) {
      double rand = lrandom(350 - egt_current);
      log("APU: starting a very hot APU; possibility %g, number %g", 350 - egt_current, rand);
      if (rand < 50) {
        apu_fail_EGT = 0;
        put(D_failures_apu_fail_egt, 1);
        log("APU failed because it was started being too hot");
      }
    }
    apu_burning_fuel = 1;
  } else if (fuel_press < 0.5) {
    apu_burning_fuel = 0;
  }

  if (egt_current < 150) put(D_failures_apu_fail_egt, 0);

  // fuel cut and starter stop
  const bool eng_starting = get(D_start_apd_working_1) + get(D_start_apd_working_2) + get(D_start_apd_working_3) > 0;
  if ((get(D_buttons_eng_apu_stop) == 1 && !eng_starting) || power_apu < 5 || get(D_fire_apu_ext_used) == 1 ||
      apu_fire > 0) {
    apu_burning_fuel = 0;
    apd_work_time = 100;
    apu_starter = 0;
  }

  // start button
  if (power_apu > 13 && system_on == 1 && get(D_buttons_eng_apu_start) == 1 && apd_work_time > 35 &&
      apu_doors_pos > 0.9) {
    apd_work_time = 0;
    starter_RPM_check = false;
  }

  if (apd_work_time < 35 && starter_work * apu_starter == 1) put(D_elec_apu_start_seq, 1);
  else put(D_elec_apu_start_seq, 0);

  // starter failure
  if (apd_work_time < 2 && apu_starter == 1 && RPM > 20 && starter_work == 1 && !starter_RPM_check) {
    double rand = lrandom(50 - RPM);
    log("APU: start with RPM above 20 %%; possibility %g, number %g", 50 - RPM, rand);
    if (rand < 5) {
      starter_work = 0;
      log("APU starter fail");
    }
    starter_RPM_check = true;
  }

  const double t_stop_coef = interpolate(oil_temp_tbl, oil_temp);

  // fuel left from the previous start
  if (apu_burning_fuel == 1 && apu_fail_last_fuel == 1) fuel_last = 1.2;
  fuel_last = fuel_last - std::pow(std::fabs(RPM * 0.01), 0.7) * 0.12 * passed;
  fuel_last = fuel_last - apu_burning_fuel * 0.1 * passed;
  if (fuel_last < 0) {
    fuel_last = 0;
    if (apu_fail_last_fuel == 0) apu_burning_fuel = 0;
  }

  // altitude
  const double real_alt = sim("sim/flightmodel/position/elevation") +
                          (29.92 - sim("sim/weather/barometer_sealevel_inhg")) * 304.800919279572547;
  if (real_alt > 4500 && apu_burning_fuel == 1) {
    apu_burning_fuel = 0;
    fuel_last = fuel_last + 0.5;
  }
  put(D_eng_apu_fuel_last, fuel_last);

  // high oil temperature
  if (oil_temp > 135) {
    oil_q = oil_q - passed * 0.0002;
    oil_temp_counter = oil_temp_counter + passed;
    if (oil_temp_counter > 10 && apu_fail_OIL_T == 1) {
      double rand = lrandom(255 - oil_temp);
      log("APU: oil temperature %g too high, oil %g, number %g", oil_temp, oil_q, rand);
      if (rand < 5) {
        apu_fail_OIL_T = 0;
        put(D_failures_apu_fail_oilt, 1);
        log("APU failed because of too high oil temperature");
      }
      oil_temp_counter = 0;
    }
  }

  // APU RPM noise when both the APU and the engine #2 bleed are open
  const double bleed_eng = get(D_bleed_eng_airvalve_2) * get(D_gauges_engine_rpm_high_2) * bleed_doors_pos *
                           (lrandom(0, 100) - 51) * 0.00004;
  false_bleed = false_bleed + (bleed_eng - false_bleed) * passed * 0.5;

  const double c_dens = std::pow(sim("sim/weather/rho") / 1.225, 1);
  const double fail_apu = get(D_failures_apu_fail);
  RPM = RPM + interpolate(off_tbl, RPM) * t_stop_coef * (2 - apu_fail_last_fuel) * (2 - apu_fail_EGT) *
                  (3 - apu_fail_OIL_T * 2) * c_dens * passed * 0.85;
  RPM = RPM + interpolate(starter_tbl, RPM) * start_res * interpolate(starter_power_tbl, power_apu) * apu_starter *
                  starter_work * apu_fail_EGT * apu_fail_OIL_T * (1 - get(D_failures_apu_start_fail)) * (1 - fail_apu) *
                  passed * 0.85;
  RPM = RPM + interpolate(fuel_tbl, RPM - 0.5 - fmin2(fmax2(rpm_offset, -2), 1.5)) * apu_burning_fuel *
                  (1 - apu_emerg_off) * apu_fail_last_fuel * apu_fail_EGT * apu_fail_OIL_T * (1 - fail_apu) * c_dens *
                  passed * 0.85;
  RPM = RPM * (false_bleed + 1);

  // starter current
  if (apd_work_time > 0 && apd_work_time < 2) {
    start_current = 50 * 4 * apu_starter;
    start_res = 1.0 / 5;
  } else if (apd_work_time < 8) {
    start_current = apu_starter * 3378 / (RPM + 8.152) * 4;
    start_res = 1;
  } else {
    start_current = apu_starter * start_current;
    start_res = 1;
  }
  if (starter_work == 0) start_current = apu_starter * 200;

  // EGT
  const double out_temp = sim("sim/cockpit2/temperature/outside_air_LE_temp_degc");
  const double stat_temp = oat();
  const double egt_coeff = 0.002556 * out_temp + 0.915;
  const double starter_load =
      1.1 * fmin2(get(D_start_apd_working_1) + get(D_start_apd_working_2) + get(D_start_apd_working_3), 1);
  const double bleed_load = (0.001111 * (get(D_bleed_air_usage_L) + get(D_bleed_air_usage_R)) / 2) * bleed_doors_pos;
  const double gen4_load = get(D_elec_gen4_amp);
  const double egt_heat_spd = apu_burning_fuel *
                              (1 + (bleed_doors_pos * (bleed_load * 2 + starter_load * 1.3) + gen4_load / 600) * 0.155) *
                              67 * egt_coeff * (3 - apu_fail_last_fuel * 2);
  double egt_cool_spd = egt_current * (0.5 + (std::pow(RPM * 0.01, 0.6)) * 1.5) * 0.08;
  if (apu_burning_fuel == 0) egt_cool_spd = (egt_current - stat_temp) * (std::pow(RPM, 2) * 0.000007 + 0.0125);
  egt_current = egt_current + (egt_heat_spd - egt_cool_spd) * passed;

  // APU compartment temperature: heat off above 12, on below 0
  const double rpm2 = get(D_gauges_engine_rpm_high_2);
  const double defl = sim("sim/flightmodel2/gear/tire_vertical_deflection_mtr", 1);
  if (comp_temp < 0 && comp_heat_on == 0)
    comp_heat_on = 1 * get(D_bleed_eng_airvalve_2) * b2i(rpm2 > 40 && defl == 0 && RPM < 10);
  else if (comp_temp > 12 && comp_heat_on == 1)
    comp_heat_on = 0 * get(D_bleed_eng_airvalve_2) * b2i(rpm2 > 40 && defl == 0 && RPM < 10);
  const double comp_heat = 90;
  comp_temp = comp_temp + (-(comp_temp - stat_temp) + (comp_heat - comp_temp) * 0.7 * comp_heat_on) * 0.00015;

  // oil temperature
  const double oil_heat_spd = std::pow(RPM, 2) * 0.0035 + egt_current * 0.025 + (comp_heat - oil_temp) * 0.7 * comp_heat_on;
  const double oil_cool_spd = (oil_temp - stat_temp) * (0.3 + b2i(RPM > 5) * 0.7) * (1 - 0.7 * get(D_failures_apu_fail_oil_cooler));
  oil_temp = oil_temp + (oil_heat_spd - oil_cool_spd) * passed * 0.005;

  // RPM fluctuations from load
  const double tgt = starter_load + bleed_load + gen4_load / 200;
  if (rpm_offset < tgt + 0.1 || rpm_offset > tgt - 0.1) rpm_offset = rpm_offset - (rpm_offset - starter_load - bleed_load - gen4_load / 200) * 0.5 * passed;
  if (starter_load > starter_load_prev + 0.5) starter_run = 1;
  else if (starter_load < starter_load_prev - 0.5) rpm_offset = -(starter_load - starter_load_prev) * 2;
  if (starter_run > 0) {
    rpm_offset = rpm_offset - 1 * passed;
    starter_run = starter_run - passed / 4;
    if (starter_run < 0) starter_run = 0;
  }
  if (bleed_doors_pos > bleed_doors_pos_prev) rpm_offset = rpm_offset - 0.5 * passed;
  else if (bleed_doors_pos < bleed_doors_pos_prev) rpm_offset = rpm_offset + 0.5 * passed;
  if (gen4_load < gen4_load_prev) rpm_offset = rpm_offset - (gen4_load - gen4_load_prev) / 200;
  else if (gen4_load > gen4_load_prev) rpm_offset = rpm_offset - (gen4_load - gen4_load_prev) / 200;
  if (std::fabs(bleed_load - bleed_load_prev) > 0.000001)
    rpm_offset = rpm_offset - 0.75 * (bleed_load - bleed_load_prev) * passed / 0.000036 * passed * 0.35;
  starter_load_prev = starter_load;
  bleed_doors_pos_prev = bleed_doors_pos;
  bleed_load_prev = bleed_load;
  gen4_load_prev = gen4_load;

  // red signs, reset only by the APU switch
  if ((RPM < 90 && egt_current > 700) || (RPM >= 92 && egt_current > 570)) apu_emerg_off = 1;
  if (RPM > 105) apu_emerg_off = 1;
  if (system_on == 0) apu_emerg_off = 0;

  if (get(D_failures_failures_enabled) > 0) {
    minusTimer = minusTimer + passed * RPM * 0.01;
    if (minusTimer >= 1) {
      minusTimer = 0;
      put(D_failures_apu_runtime, fmax2(0, get(D_failures_apu_runtime) - 1));
    }
  } else {
    put(D_failures_apu_runtime, 300 * 3600);
    put(D_failures_apu_fail_fuel_left, 0);
    put(D_failures_apu_fail_egt, 0);
    put(D_failures_apu_fail_oilt, 0);
    put(D_failures_apu_start_fail, 0);
  }

  put(D_eng_apu_system_on, system_on);
  put(D_eng_apu_n1, RPM);
  put(D_eng_apu_air_doors, bleed_doors_pos);
  put(D_anim_apu_doors, apu_doors_pos);
  put(D_eng_apu_oil_t, oil_temp);
  put(D_eng_apu_oil_q, oil_q);
  put(D_eng_apu_oil_p, oil_q * 3);
  put(D_eng_apu_egt, egt_current);
  put(D_eng_apu_fuel_p, fuel_press);
  put(D_elec_apu_start_cc, start_current);
  put(D_elec_fuel_pumps_27_cc, fuel_current);
  put(D_elec_apu_burning_fuel, apu_burning_fuel);
  put(D_elec_apu_apd_working, (apd_work_time > 0 && apd_work_time < 10) ? 1 : 0);
}

}}  // namespace t154::apu_logic

T154_SYSTEM(apu_logic, 141, ::t154::apu_logic::init, ::t154::apu_logic::update)
