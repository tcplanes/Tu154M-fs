// Tu-154M native: port of xp154 Custom Module/fuel_system/fuel_panel.lua (fuel quantity meters with needle dynamics and
// test buttons, mechanical fuel totaliser, fuel panel lamps). Component 1 of fuel_system (order 161).
// Not here: reset_switchers / fuel_porc cap guard (CLICKS), switch / cap / totaliser click sounds (SND).
#include "../engines/eng_util.h"

namespace t154 { namespace fuel_panel {
using namespace eu;

struct Needle { double k_spr, k_dmp, k_v, c_v; };
static const Needle n3l = {2500, 0.15 * 0.9, 0.01, 1}, n3r = {2500, 0.15, 0.01 * 0.9, 1}, n2l = {2500, 0.15 * 0.96, 0.01 * 1.05, 2},
                    n2r = {2500, 0.15, 0.01 * 0.95, 2}, n4 = {2500, 0.12, 0.01 * 1.1, 1}, n1 = {2500, 0.085, 0.01, 1},
                    ns = {2500, 0.155, 0.01, 2};

static double mech_counter, summ_act, tank1_act, tank2L_act, tank2R_act, tank3L_act, tank3R_act, tank4_act;
static double v_tank1, v_tank2L, v_tank2R, v_tank3L, v_tank3R, v_tank4, v_sum;

static void needle_pos(double &ang, double need, double dt, double &v, const Needle &n) {
  const double v_needle_max = 5000 * n.c_v;
  const double e_c = (need - ang) * n.k_spr;
  double vv = v + e_c * n.k_v * dt - v * n.k_dmp;
  if (vv > v_needle_max) vv = v_needle_max;
  else if (vv < -v_needle_max) vv = -v_needle_max;
  double a = ang + vv * dt;
  if (a < -100) { a = -100; vv = 0; }
  v = vv;
  ang = a;
}

static void lamps() {
  const double test_btn = get(D_buttons_lamp_test_hydro) * fmax2((get(D_elec_bus27_volt_right) - 10) / 18.5, 0);
  const double lamps_brt = fmax2((fmax2(get(D_elec_bus27_volt_left), get(D_elec_bus27_volt_right)) - 10) / 18.5, 0);
  auto L = [&](D out, double on) { put(out, fmax2(on * lamps_brt, test_btn)); };
  const double tl2 = get(D_fuel_auto_tank_level_2), tl3 = get(D_fuel_auto_tank_level_3);
  L(D_lights_small_fuel_tank3_left_fail, b2i(tl3 == -1));
  L(D_lights_small_fuel_tank2_left_fail, b2i(tl2 == -1));
  L(D_lights_small_fuel_tank3_right_fail, b2i(tl3 == 1));
  L(D_lights_small_fuel_tank2_right_fail, b2i(tl2 == 1));
  L(D_lights_small_fuel_pump_left_5, b2i(get(D_fuel_pump_tank2_left_work1) > 0));
  L(D_lights_small_fuel_pump_left_6, b2i(get(D_fuel_pump_tank2_left_work2) > 0));
  L(D_lights_small_fuel_pump_left_7, b2i(get(D_fuel_pump_tank3_left_work1) > 0));
  L(D_lights_small_fuel_pump_left_8, b2i(get(D_fuel_pump_tank3_left_work2) > 0));
  L(D_lights_small_fuel_pump_left_9, b2i(get(D_fuel_pump_tank3_left_work3) > 0));
  L(D_lights_small_fuel_pump_right_5, b2i(get(D_fuel_pump_tank2_right_work1) > 0));
  L(D_lights_small_fuel_pump_right_6, b2i(get(D_fuel_pump_tank2_right_work2) > 0));
  L(D_lights_small_fuel_pump_right_7, b2i(get(D_fuel_pump_tank3_right_work1) > 0));
  L(D_lights_small_fuel_pump_right_8, b2i(get(D_fuel_pump_tank3_right_work2) > 0));
  L(D_lights_small_fuel_pump_right_9, b2i(get(D_fuel_pump_tank3_right_work3) > 0));
  L(D_lights_small_fuel_pump_10, b2i(get(D_fuel_pump_tank4_work1) > 0));
  L(D_lights_small_fuel_pump_11, b2i(get(D_fuel_pump_tank4_work2) > 0));
  L(D_lights_small_fuel_pump_1, get(D_fuel_pump_tank1_1_work));
  L(D_lights_small_fuel_pump_2, get(D_fuel_pump_tank1_2_work));
  L(D_lights_small_fuel_pump_3, get(D_fuel_pump_tank1_3_work));
  L(D_lights_small_fuel_pump_4, get(D_fuel_pump_tank1_4_work));
  L(D_lights_small_fuel_cut_off_1, b2i(get(D_fuel_fire_vlv_open_1) > 0.7));
  L(D_lights_small_fuel_cut_off_2, b2i(get(D_fuel_fire_vlv_open_2) > 0.7));
  L(D_lights_small_fuel_cut_off_3, b2i(get(D_fuel_fire_vlv_open_3) > 0.7));
  const double tt = get(D_fuel_auto_tanks_turn);
  L(D_lights_small_fuel_flow_from_2, b2i(tt == 1 || tt == 2));
  L(D_lights_small_fuel_flow_from_3, b2i(tt == 2 || tt == 3));
  L(D_lights_small_fuel_flow_from_4, b2i(tt == 4));
  L(D_lights_small_fuel_flow_auto_fail, b2i(tt == 0));
  L(D_lights_small_fuel_reserv_trans_left, get(D_fuel_reserv_trans));
  L(D_lights_small_fuel_reserv_trans_right, get(D_fuel_reserv_trans));
  L(D_lights_small_fuel_porc_reserv, get(D_buttons_eng_reserv_pump_test));
  L(D_lights_small_fuel_level_automat, get(D_switchers_fuel_fuel_level) * (1 - get(D_failures_fuel_level_fail)));
}

static void mech_fuel_meter(double passed) {
  // xp154: "get(bus27_volt_right)" is a bare number (always truthy) -> only the switch and 115 V bus 1 matter
  const bool power = get(D_switchers_fuel_fuel_meter_mech_on) == 1 && get(D_elec_bus115_1_volt) > 110;
  double fuel_summ_calc = get(D_gauges_fuel_fuel_meter_mech);
  mech_counter = mech_counter + passed;
  double FF1 = get(D_gauges_eng_fuel_flow_1), FF2 = get(D_gauges_eng_fuel_flow_2), FF3 = get(D_gauges_eng_fuel_flow_3);
  FF1 = FF1 * b2i(FF1 > 200) / 3600;
  FF2 = FF2 * b2i(FF2 > 200) / 3600;
  FF3 = FF3 * b2i(FF3 > 200) / 3600;
  if (fuel_summ_calc > 0 && power && mech_counter > 10) {
    fuel_summ_calc = fuel_summ_calc - (FF1 * (1 - get(D_failures_fuel_flowmeter_1_fail)) + FF2 * (1 - get(D_failures_fuel_flowmeter_2_fail)) +
                                       FF3 * (1 - get(D_failures_fuel_flowmeter_3_fail))) * mech_counter;
    mech_counter = 0;
  }
  put(D_gauges_fuel_fuel_meter_mech, fuel_summ_calc);
}

static void electric_meters(double passed) {
  const bool power = sim("sim/time/total_flight_time_sec") < 10 ||
                     (get(D_switchers_fuel_fuel_meter_on) == 1 && (get(D_elec_bus27_volt_left) > 13 || get(D_elec_bus27_volt_right) > 13) &&
                      (get(D_elec_bus115_1_volt) > 110 || get(D_elec_bus115_3_volt) > 110));
  double tank1_need = get(D_gauges_fuel_fuel_meter_tank1), tank2L_need = get(D_gauges_fuel_fuel_meter_tank2_left),
         tank2R_need = get(D_gauges_fuel_fuel_meter_tank2_right), tank3L_need = get(D_gauges_fuel_fuel_meter_tank3_left),
         tank3R_need = get(D_gauges_fuel_fuel_meter_tank3_right), tank4_need = get(D_gauges_fuel_fuel_meter_tank4),
         summ_need = get(D_gauges_fuel_fuel_meter_summ);
  if (power) {
    const char *mf = "sim/flightmodel/weight/m_fuel";
    const double w1 = sim(mf, 0), w4 = sim(mf, 1), w2R = sim(mf, 2), w2L = sim(mf, 3), w3R = sim(mf, 4), w3L = sim(mf, 5);
    tank1_need = w1; tank2L_need = w2L; tank2R_need = w2R; tank3L_need = w3L; tank3R_need = w3R; tank4_need = w4;
    if (get(D_buttons_fuel_fuel_meter_tank2_zero) == 1) { tank2L_need = tank2R_need = -100; }
    else if (get(D_buttons_fuel_fuel_meter_tank2_max) == 1) { tank2L_need = w2L + (11400 - w2L) / 4; tank2R_need = w2R + (11400 - w2R) / 4; }
    if (get(D_buttons_fuel_fuel_meter_tank3_zero) == 1) { tank3L_need = tank3R_need = -100; }
    else if (get(D_buttons_fuel_fuel_meter_tank3_max) == 1) { tank3L_need = w3L + (6400 - w3L) / 2; tank3R_need = w3R + (6400 - w3R) / 2; }
    if (get(D_buttons_fuel_fuel_meter_tank4_zero) == 1) tank4_need = -100;
    else if (get(D_buttons_fuel_fuel_meter_tank4_max) == 1) tank4_need = w4 + (8000 - w4) / 4;
    summ_need = tank2L_act + tank2R_act + tank3L_act + tank3R_act + tank4_act + tank1_act;
    if (get(D_buttons_fuel_fuel_meter_summ_zero) == 1 || get(D_buttons_misc_fuel_front_zero) == 1) {
      tank3L_need = tank3R_need = tank2L_need = tank2R_need = tank4_need = -100;
      tank1_need = w1 / 2;
    } else if (get(D_buttons_fuel_fuel_meter_summ_max) == 1 || get(D_buttons_misc_fuel_front_max) == 1) {
      tank3L_need = w3L + (6400 - w3L) / 2;
      tank3R_need = w3R + (6400 - w3R) / 2;
      tank2L_need = w2L + (11400 - w2L) / 4;
      tank2R_need = w2R + (11400 - w2R) / 4;
      tank4_need = w4 + (8000 - w4) / 4;
      tank1_need = w1 + (5000 - w1) / 2;
    }
  }
  const bool summ_ok = get(D_failures_fuel_meter_summ) == 0;
  if (summ_ok) {
    if (summ_act < summ_need - 1000) summ_act = summ_act + passed * 10000 * 1.5;
    else if (summ_act > summ_need + 1000) summ_act = summ_act - passed * 10000 * 1.5;
    else summ_act = summ_act + (summ_need - summ_act) * passed * 10;
  }
  if (get(D_failures_fuel_meter_1_fail) == 0) needle_pos(tank1_act, tank1_need, passed, v_tank1, n1);
  if (get(D_failures_fuel_meter_2l_fail) == 0) needle_pos(tank2L_act, tank2L_need, passed, v_tank2L, n2l);
  if (get(D_failures_fuel_meter_2r_fail) == 0) needle_pos(tank2R_act, tank2R_need, passed, v_tank2R, n2r);
  if (get(D_failures_fuel_meter_3l_fail) == 0) needle_pos(tank3L_act, tank3L_need, passed, v_tank3L, n3l);
  if (get(D_failures_fuel_meter_3r_fail) == 0) needle_pos(tank3R_act, tank3R_need, passed, v_tank3R, n3r);
  if (get(D_failures_fuel_meter_4_fail) == 0) needle_pos(tank4_act, tank4_need, passed, v_tank4, n4);
  if (summ_ok) needle_pos(summ_act, summ_need, passed, v_sum, ns);
  put(D_gauges_fuel_fuel_meter_summ, summ_act);
  put(D_gauges_fuel_fuel_meter_tank1, tank1_act);
  put(D_gauges_fuel_fuel_meter_tank2_left, tank2L_act);
  put(D_gauges_fuel_fuel_meter_tank2_right, tank2R_act);
  put(D_gauges_fuel_fuel_meter_tank3_left, tank3L_act);
  put(D_gauges_fuel_fuel_meter_tank3_right, tank3R_act);
  put(D_gauges_fuel_fuel_meter_tank4, tank4_act);
  put(D_gauges_misc_fuel_front_ind, summ_act);
}

static void init() {
  mech_counter = summ_act = tank1_act = tank2L_act = tank2R_act = tank3L_act = tank3R_act = tank4_act = 0;
  v_tank1 = v_tank2L = v_tank2R = v_tank3L = v_tank3R = v_tank4 = v_sum = 0;
}

static void update() {
  const double passed = get(D_time_frame_time);
  if (get(D_tu154b2_crew_ismaster) != 1) mech_fuel_meter(passed);
  electric_meters(passed);
  lamps();
}

}}  // namespace t154::fuel_panel

T154_SYSTEM(fuel_panel, 161, ::t154::fuel_panel::init, ::t154::fuel_panel::update)
