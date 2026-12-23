#include "../engines/eng_util.h"
#include "../../core/core_int.h"
#include <cstdio>

namespace t154 { namespace fuel_tanks {
using namespace eu;

static const char *const kMFuel = "sim/flightmodel/weight/m_fuel";
static const char *const kPumpOn = "sim/cockpit2/fuel/fuel_tank_pump_on";
static bool porc_open, transfer;
static double trans_pos, tank2L_rnd, tank2R_rnd, tank3L_rnd, tank3R_rnd, fuel_temp_act_1, fuel_temp_act_2, start_timer, sel_timer;
static double zulu_last, zulu_credit;

static void init() {
  for (int i = 0; i < 6; i++) sim_set(kPumpOn, 1, i);
  porc_open = transfer = false;
  trans_pos = 0;
  tank2L_rnd = lrandom(95, 105) * 0.01;
  tank2R_rnd = lrandom(95, 105) * 0.01;
  tank3L_rnd = lrandom(95, 105) * 0.01;
  tank3R_rnd = lrandom(95, 105) * 0.01;
  fuel_temp_act_1 = fuel_temp_act_2 = sim("sim/weather/aircraft/temperature_leadingedge_deg_c");
  start_timer = 0;
  sel_timer = 1;
  zulu_last = -1;
  zulu_credit = 0;
}

static void hold_selectors(double passed) {
  sel_timer += passed;
  if (sel_timer < 1) return;
  sel_timer = 0;
  static const char *const kRd[3] = {"(A:FUEL TANK SELECTOR:1, enum)", "(A:FUEL TANK SELECTOR:2, enum)", "(A:FUEL TANK SELECTOR:3, enum)"};
  static const char *const kSet[3] = {"6 (>K:FUEL_SELECTOR_SET)", "6 (>K:FUEL_SELECTOR_2_SET)", "6 (>K:FUEL_SELECTOR_3_SET)"};
  for (int e = 0; e < 3; e++) {
    const double v = plat::calc_num(kRd[e]);
    if (v == 6) continue;
    plat::calc(kSet[e]);
    char m[112];
    snprintf(m, sizeof m, "fuel: engine %d tank selector %.0f -> 6 (only tank 1 / CENTER feeds the engines)", e + 1, v);
    plat::logmsg(m);
  }
}

static double flow_time(double passed) {
  static int zulu = -1, rate_v = -1, sec = -1, num = -1;
  if (zulu < 0) { zulu = plat::evar_id("ZULU TIME"); sec = plat::unit_id("seconds"); rate_v = plat::evar_id("SIMULATION RATE"); num = plat::unit_id("number"); }
  const double now = plat::evar_get(zulu, sec), rate = plat::evar_get(rate_v, num);
  const double d = zulu_last < 0 ? 0 : now - zulu_last;
  zulu_last = now;
  if (passed <= 0 || !(rate > 1)) { zulu_credit = 0; return passed; }
  if (d > 0 && d <= rate) zulu_credit += d;
  const double t = fmax2(passed, zulu_credit);
  zulu_credit = fmax2(-2, zulu_credit - t);
  return t;
}

static void update() {
  const double passed = get(D_time_frame_time);
  const double flow = flow_time(passed);
  hold_selectors(passed);
  if (sim("sim/cockpit2/fuel/transfer_pump_left") != 0) sim_set("sim/cockpit2/fuel/transfer_pump_left", 0);
  if (sim("sim/cockpit2/fuel/transfer_pump_right") != 0) sim_set("sim/cockpit2/fuel/transfer_pump_right", 0);
  if (start_timer < 60) start_timer = start_timer + passed;
  double tank1_qty = sim(kMFuel, 0), tank4_qty = sim(kMFuel, 1), tank2R_qty = sim(kMFuel, 2), tank2L_qty = sim(kMFuel, 3),
         tank3R_qty = sim(kMFuel, 4), tank3L_qty = sim(kMFuel, 5);
  const bool power27 = get(D_elec_bus27_volt_right) > 13;
  const bool tank1_full = tank1_qty >= 3300;
  if ((tank1_qty < 3150 && get(D_failures_fuel_porc_fail) == 0) || (get(D_switchers_fuel_fuel_porc) == 1 && power27 && !tank1_full))
    porc_open = true;
  else if (tank1_full)
    porc_open = false;
  if (get(D_switchers_fuel_fuel_trans) == 1 && trans_pos < 1 && power27) trans_pos = trans_pos + passed;
  else if (trans_pos > 0 && power27) trans_pos = trans_pos - passed;
  transfer = trans_pos > 0.9;
  put(D_fuel_reserv_trans, b2i(trans_pos > 0.9));
  const double spd = 1.55 - sim("sim/flightmodel/position/elevation") * 1.11 / 14000;
  const double pump2L = (get(D_fuel_pump_tank2_left_work1) + get(D_fuel_pump_tank2_left_work2)) * spd * tank2L_rnd;
  const double pump2R = (get(D_fuel_pump_tank2_right_work1) + get(D_fuel_pump_tank2_right_work2)) * spd * tank2R_rnd;
  const double pump3L = (get(D_fuel_pump_tank3_left_work1) + get(D_fuel_pump_tank3_left_work2) + get(D_fuel_pump_tank3_left_work3)) * spd * tank3L_rnd;
  const double pump3R = (get(D_fuel_pump_tank3_right_work1) + get(D_fuel_pump_tank3_right_work2) + get(D_fuel_pump_tank3_right_work3)) * spd * tank3R_rnd;
  const double pump4 = (get(D_fuel_pump_tank4_work1) + get(D_fuel_pump_tank4_work2)) * spd;
  if (porc_open || (transfer && !tank1_full)) {
    const double sum = pump2L + pump2R + pump3L + pump3R + pump4;
    const double dt = sum > 0 && flow > passed ? fmin2(flow, fmax2(0, 3300.5 - tank1_qty) / sum) : flow;
    if (dt < flow) porc_open = false;
    tank2L_qty = tank2L_qty - dt * pump2L;
    tank2R_qty = tank2R_qty - dt * pump2R;
    tank3L_qty = tank3L_qty - dt * pump3L;
    tank3R_qty = tank3R_qty - dt * pump3R;
    tank4_qty = tank4_qty - dt * pump4;
    tank1_qty = tank1_qty + sum * dt;
  } else if (transfer && tank1_full && (tank2L_qty < 9500 || tank2R_qty < 9500) &&
             sim("sim/flightmodel2/gear/tire_vertical_deflection_mtr", 1) + sim("sim/flightmodel2/gear/tire_vertical_deflection_mtr", 2) > 0.05) {
    const double tank2L_take = b2i(tank2L_qty < 9500), tank2R_take = b2i(tank2R_qty < 9500);
    tank2L_qty = tank2L_qty - flow * pump2L;
    tank2R_qty = tank2R_qty - flow * pump2R;
    tank3L_qty = tank3L_qty - flow * pump3L;
    tank3R_qty = tank3R_qty - flow * pump3R;
    tank4_qty = tank4_qty - flow * pump4;
    const double total_pump = (pump2L + pump2R + pump3L + pump3R + pump4) * flow;
    const double divide = tank2L_take + tank2R_take;
    if (divide > 0) {
      tank2L_qty = tank2L_qty + total_pump * tank2L_take / divide;
      tank2R_qty = tank2R_qty + total_pump * tank2R_take / divide;
    }
  }
  if (get(D_elec_apu_burning_fuel) == 1) tank1_qty = tank1_qty - flow * 0.0556;
  tank1_qty = fmax2(0, fmin2(tank1_qty, 3350));
  tank2L_qty = fmax2(0, fmin2(tank2L_qty, 9550));
  tank2R_qty = fmax2(0, fmin2(tank2R_qty, 9550));
  tank3L_qty = fmax2(0, fmin2(tank3L_qty, 5425));
  tank3R_qty = fmax2(0, fmin2(tank3R_qty, 5425));
  tank4_qty = fmax2(0, fmin2(tank4_qty, 6600));
  const double air_temp = sim("sim/weather/aircraft/temperature_leadingedge_deg_c");
  fuel_temp_act_1 = fuel_temp_act_1 + (air_temp - fuel_temp_act_1) * passed * 0.000022 * (2 - (tank2L_qty + tank3L_qty) / (9550 + 5425));
  fuel_temp_act_2 = fuel_temp_act_2 + (air_temp - fuel_temp_act_2) * passed * 0.00002201 * (2 - (tank2R_qty + tank3R_qty) / (9550 + 5425));
  if (start_timer < 60) fuel_temp_act_1 = fuel_temp_act_2 = air_temp;
  sim_set(kMFuel, tank1_qty, 0);
  sim_set(kMFuel, tank4_qty, 1);
  sim_set(kMFuel, tank2L_qty, 3);
  sim_set(kMFuel, tank2R_qty, 2);
  sim_set(kMFuel, tank3L_qty, 5);
  sim_set(kMFuel, tank3R_qty, 4);
  put(D_gauges_eng_fuel_temp_1, fuel_temp_act_1);
  put(D_gauges_eng_fuel_temp_2, fuel_temp_act_2);
  put(D_fuel_porc_open, b2i(porc_open));
  put(D_fuel_trans_pos, trans_pos);
  sim_set("sim/operation/failures/rel_fuelcap", 0);
}

}}

T154_SYSTEM(fuel_tanks, 162, ::t154::fuel_tanks::init, ::t154::fuel_tanks::update)
