// Tu-154M native: port of xp154 Custom Module/fuel_system/fuel_pumps.lua (tank pumps: automatic tank sequence, manual
// mode, level balancing, spin-up/down, pump work flags and electrical load). Component 3 of fuel_system (order 163).
#include "../engines/eng_util.h"

namespace t154 { namespace fuel_pumps {
using namespace eu;

// Pump slots in xp154 order.
enum { P2L1, P2L2, P2R1, P2R2, P3L1, P3L2, P3L3, P3R1, P3R2, P3R3, P41, P42, P11, P12, P13, P14, NP };
static const D kWork[NP] = {D_fuel_pump_tank2_left_work1,  D_fuel_pump_tank2_left_work2,  D_fuel_pump_tank2_right_work1,
                            D_fuel_pump_tank2_right_work2, D_fuel_pump_tank3_left_work1,  D_fuel_pump_tank3_left_work2,
                            D_fuel_pump_tank3_left_work3,  D_fuel_pump_tank3_right_work1, D_fuel_pump_tank3_right_work2,
                            D_fuel_pump_tank3_right_work3, D_fuel_pump_tank4_work1,       D_fuel_pump_tank4_work2,
                            D_fuel_pump_tank1_1_work,      D_fuel_pump_tank1_2_work,      D_fuel_pump_tank1_3_work,
                            D_fuel_pump_tank1_4_work};
static double P_[NP], start_[NP], work_prev[NP];

static double pw(double sw, D fail, double thr, double power) { return fmax2(0, sw - b2i(get(fail) > thr)) * power; }

static void init() {
  for (int i = 0; i < NP; i++) { P_[i] = 1; start_[i] = 0; work_prev[i] = 0; }
}

static void update() {
  const double passed = get(D_time_frame_time);
  const bool power_27L = get(D_elec_bus27_volt_left) > 13, power_27R = get(D_elec_bus27_volt_right) > 13;
  const double power115L = b2i(get(D_elec_bus115_1_volt) > 100), power115R = b2i(get(D_elec_bus115_3_volt) > 100);
  const double power_avtL = b2i(get(D_elec_avto_L_volt) > 100), power_avtR = b2i(get(D_elec_avto_R_volt) > 100);
  const char *mf = "sim/flightmodel/weight/m_fuel";
  const double q2L = sim(mf, 3), q2R = sim(mf, 2), q3L = sim(mf, 5), q3R = sim(mf, 4), q4 = sim(mf, 1);
  const bool fuel_1 = sim(mf, 0) > 150, fuel_2L = q2L > 60, fuel_2R = q2R > 60, fuel_3L = q3L > 200, fuel_3R = q3R > 200,
             fuel_4 = q4 > 50;
  double w[NP] = {0};
  double tank_level_2 = 0, tank_level_3 = 0, tanks_turn = 0;
  const double sw2L = get(D_switchers_fuel_pump_tank2_left), sw2R = get(D_switchers_fuel_pump_tank2_right);
  const double sw3L = get(D_switchers_fuel_pump_tank3_left), sw3R = get(D_switchers_fuel_pump_tank3_right);
  const double sw4 = get(D_switchers_fuel_pump_tank4);
  const D f2l = D_failures_fuel_pump_2l_fail, f2r = D_failures_fuel_pump_2r_fail, f3l = D_failures_fuel_pump_3l_fail,
          f3r = D_failures_fuel_pump_3r_fail, f4 = D_failures_fuel_pump_4_fail;

  if ((power_27L || power_27R) && get(D_switchers_fuel_fuel_flow_on) == 1 && get(D_failures_fuel_auto_fail) == 0) {
    if (q2L + q2R > 7400) tanks_turn = 1;
    else if (q2L + q2R <= 7400 && (fuel_2L || fuel_2R) && (fuel_3L || fuel_3R)) tanks_turn = 2;
    else if (fuel_3L || fuel_3R) tanks_turn = 3;
    else if (fuel_2L || fuel_2R) tanks_turn = 1;
    else if (fuel_4) tanks_turn = 4;
  }
  // tank group helpers: s = switch value (1 when forced by the auto sequence)
  auto t2L = [&](double s) { w[P2L1] = pw(s, f2l, 0, power115L); w[P2L2] = pw(s, f2l, 1, power_avtR); };
  auto t2R = [&](double s) { w[P2R1] = pw(s, f2r, 0, power115L); w[P2R2] = pw(s, f2r, 1, power_avtR); };
  auto t3L = [&](double s) { w[P3L1] = pw(s, f3l, 0, power115R); w[P3L2] = pw(s, f3l, 1, power_avtL); w[P3L3] = pw(s, f3l, 2, power115R); };
  auto t3R = [&](double s) { w[P3R1] = pw(s, f3r, 0, power115R); w[P3R2] = pw(s, f3r, 1, power_avtL); w[P3R3] = pw(s, f3r, 2, power115R); };
  auto t4 = [&](double s) { w[P41] = pw(s, f4, 0, power_avtL); w[P42] = pw(s, f4, 1, power115R); };
  auto auto2 = [&]() {
    if (q2L > 500) t2L(1); else if (fuel_2L) t2L(sw2L);
    if (q2R > 500) t2R(1); else if (fuel_2R) t2R(sw2R);
  };
  auto auto3 = [&]() {
    if (q3L > 2200) t3L(1); else if (fuel_3L) t3L(sw3L);
    if (q3R > 2200) t3R(1); else if (fuel_3R) t3R(sw3R);
  };
  if (tanks_turn > 0 && get(D_switchers_fuel_fuel_flow_mode) == 1) {
    if (tanks_turn == 1) auto2();
    else if (tanks_turn == 2) { auto2(); auto3(); }
    else if (tanks_turn == 3) auto3();
    else if (tanks_turn == 4) { if (q4 > 600) t4(1); else if (fuel_4) t4(sw4); }
  } else {
    if (fuel_2L) t2L(sw2L);
    if (fuel_2R) t2R(sw2R);
    if (fuel_3L) t3L(sw3L);
    if (fuel_3R) t3R(sw3R);
    if (fuel_4) t4(sw4);
  }
  if (get(D_switchers_fuel_fuel_level) == 1 && get(D_failures_fuel_level_fail) == 0) {
    if (q2R - q2L > 350) { tank_level_2 = -1; w[P2L1] = w[P2L2] = 0; }
    else if (q2L - q2R > 350) { tank_level_2 = 1; w[P2R1] = w[P2R2] = 0; }
    else tank_level_2 = 0;
    if (q3R - q3L > 300) { tank_level_3 = -1; w[P3L1] = w[P3L2] = w[P3L3] = 0; }
    else if (q3L - q3R > 300) { tank_level_3 = 1; w[P3R1] = w[P3R2] = w[P3R3] = 0; }
    else tank_level_3 = 0;
  }
  if (fuel_1) {
    const double f1 = get(D_failures_fuel_pump_1_fail);
    w[P11] = get(D_switchers_fuel_pump_tank1_1) * b2i(f1 < 1) * power115L;
    w[P12] = get(D_switchers_fuel_pump_tank1_2) * b2i(f1 < 4) * power_avtR;
    w[P13] = get(D_switchers_fuel_pump_tank1_3) * b2i(f1 < 3) * power_avtL;
    w[P14] = get(D_switchers_fuel_pump_tank1_4) * b2i(f1 < 2) * power_avtR;
  }
  for (int i = 0; i < NP; i++) {
    const bool on = i >= P11 ? w[i] == 1 : w[i] > 0;
    if (on && P_[i] < 1) P_[i] = P_[i] + passed * 0.8;
    else if (P_[i] > 0) P_[i] = P_[i] - passed * 0.8;
    const double kick = i >= P11 ? 1.85 : 2.2, decay = i >= P11 ? 0.85 : 1.2;
    if (w[i] != work_prev[i]) start_[i] = kick;
    work_prev[i] = w[i];
    if (start_[i] > 1) start_[i] = start_[i] - passed * decay;
    else if (start_[i] < 1) start_[i] = 1;
  }
  auto L = [&](int i) { return w[i] * start_[i]; };
  const double bus_1_load = L(P11) * 4.5 + (L(P2L1) + L(P2R1)) * 0.9;
  const double bus_3_load = (L(P42) + L(P3L1) + L(P3R1) + L(P3L3) + L(P3R3)) * 0.9;
  const double avtL_load = L(P13) * 4.5 + (L(P3L2) + L(P3R2) + L(P41)) * 0.9;
  const double avtR_load = (L(P12) + L(P14)) * 4.5 + (L(P2L2) + L(P2R2)) * 0.9;
  for (int i = 0; i < NP; i++) put(kWork[i], b2i(P_[i] > 0.9));
  put(D_fuel_auto_tanks_turn, tanks_turn);
  put(D_fuel_auto_tank_level_2, tank_level_2);
  put(D_fuel_auto_tank_level_3, tank_level_3);
  put(D_elec_fuel_pumps_115_1_cc, bus_1_load);
  put(D_elec_fuel_pumps_115_3_cc, bus_3_load);
  put(D_elec_avto_L_amp, avtL_load);
  put(D_elec_avto_R_amp, avtR_load);
}

}}  // namespace t154::fuel_pumps

T154_SYSTEM(fuel_pumps, 163, ::t154::fuel_pumps::init, ::t154::fuel_pumps::update)
