// Tu-154M native: port of xp154 Custom Module/hydro_system/hydro_panel.lua (component 1 of `hydro_system`).
// Low-pressure lamps (engineer + front panel), pressure gauges with needle jitter, brake pressure needles, tank
// quantity gauges with their test buttons.
// Switch / cap / button sounds through the SND API (sys/sounds/snd.h). Not here: the connect2to1 cap guard (CLICKS,
// sw_panels.cpp). crew_control (CrewSC shared cockpit) does not exist in MSFS: active() = false, so the brake
// needles are always computed locally (xp154 path `not crew_control.active()`).
#include "../../core/t154.h"
#include "../controls/af_util.h"
#include "../sounds/snd.h"

namespace t154 { namespace hydro_panel {
using namespace af;

static double passed = 0;
static double press_1, press_2, press_3, press_4;
static double tme_1, tme_1_lk, tme_2, tme_2_lk;
static double tme_p_1, tme_p_1_lk, tme_p_2, tme_p_2_lk, tme_p_3, tme_p_3_lk, tme_p_4, tme_p_4_lk;
static double power36_prev;
static double press_1_ang, press_2_ang, press_3_ang, press_4_ang;
static double qty_test_12_last, qty_test_3_last;
static double oil_qty_12_act, oil_qty_3_act;
static double left_br_act, right_br_act;
static int s_sw_L, s_sw_R, s_cap_L, s_cap_R, s_btn_L, s_btn_R;
static double connect2to1_last, pump_2_last, pump_3_last, connect2to1_cap_last;
static double lamp_test_hydro_last, accum_fill_last;

static const Pt oil_qty_12_t[] = {{-1000, -180}, {0, -180}, {24, -120}, {28, -60}, {32, 0},
                                  {36, 60},      {40, 120}, {42, 145},  {1000, 150}};
static const Pt oil_qty_3_t[] = {{-1000, -180}, {0, -180}, {16, -100}, {20, -40}, {24, 20}, {28, 80}, {32, 125}, {1000, 130}};

static void init() {
  passed = 0;
  press_1 = get(D_hydro_gs_press_1);
  press_2 = get(D_hydro_gs_press_2);
  press_3 = get(D_hydro_gs_press_3);
  press_4 = get(D_hydro_gs_press_4);
  tme_1 = tme_1_lk = tme_2 = tme_2_lk = 0;
  tme_p_1 = tme_p_1_lk = tme_p_2 = tme_p_2_lk = tme_p_3 = tme_p_3_lk = tme_p_4 = tme_p_4_lk = 0;
  power36_prev = 0;
  press_1_ang = press_2_ang = press_3_ang = press_4_ang = 0;
  s_sw_L = snd::load("Custom Sounds/metal_switch_L.wav");
  s_cap_L = snd::load("Custom Sounds/cap_L.wav");
  s_btn_L = snd::load("Custom Sounds/plastic_btn_L.wav");
  s_sw_R = snd::load("Custom Sounds/metal_switch_R.wav");
  s_cap_R = snd::load("Custom Sounds/cap_R.wav");
  s_btn_R = snd::load("Custom Sounds/plastic_btn_R.wav");
  connect2to1_last = get(D_switchers_hydro_connect2to1);
  pump_2_last = get(D_switchers_hydro_pump_2);
  pump_3_last = get(D_switchers_hydro_pump_3);
  connect2to1_cap_last = get(D_switchers_hydro_connect2to1_cap);
  lamp_test_hydro_last = get(D_buttons_lamp_test_hydro);
  accum_fill_last = get(D_buttons_hydro_accum_fill);
  qty_test_12_last = get(D_buttons_hydro_qty_test_12);
  qty_test_3_last = get(D_buttons_hydro_qty_test_3);
  oil_qty_12_act = oil_qty_3_act = -180;
  left_br_act = right_br_act = 0;
}

static double lamp(double cond, double lamps_brt, double test_btn) { return maxd(cond * lamps_brt, test_btn); }

static void lamps_eng() {
  const double test_btn = get(D_buttons_lamp_test_hydro) * maxd((get(D_elec_bus27_volt_right) - 10) / 18.5, 0);
  const double lamps_brt = maxd((maxd(get(D_elec_bus27_volt_left), get(D_elec_bus27_volt_right)) - 10) / 18.5, 0);
  press_1 = get(D_hydro_gs_press_1);
  press_2 = get(D_hydro_gs_press_2);
  press_3 = get(D_hydro_gs_press_3);
  press_4 = get(D_hydro_gs_press_4);
  set(D_lights_small_eng_hydr_fail_1, lamp(b2i(press_1 < 100), lamps_brt, test_btn));
  set(D_lights_small_eng_hydr_fail_2, lamp(b2i(press_2 < 100), lamps_brt, test_btn));
  set(D_lights_small_eng_hydr_fail_3, lamp(b2i(press_3 < 100), lamps_brt, test_btn));
  set(D_lights_small_eng_hydr_fail_4, lamp(b2i(press_4 < 190), lamps_brt, test_btn));
}

static void lamps_front() {
  const double test_btn = get(D_buttons_lamp_test_front) * maxd((get(D_elec_bus27_volt_right) - 10) / 18.5, 0);
  const double lamps_brt = maxd((maxd(get(D_elec_bus27_volt_left), get(D_elec_bus27_volt_right)) - 10) / 18.5, 0);
  set(D_lights_small_front_hydr_fail_1, lamp(b2i(press_1 < 100), lamps_brt, test_btn));
  set(D_lights_small_front_hydr_fail_2, lamp(b2i(press_2 < 100), lamps_brt, test_btn));
  set(D_lights_small_front_hydr_fail_3, lamp(b2i(press_3 < 100), lamps_brt, test_btn));
  set(D_lights_small_front_hydr_fail_4, lamp(b2i(press_4 < 190), lamps_brt, test_btn));
}

static const double panel_x = 0.727, panel_z = -21.171;

// check_switchers(): sounds only (the cap guard is CLICKS, sw_panels.cpp)
static void check_switchers() {
  const double c = get(D_switchers_hydro_connect2to1), p2 = get(D_switchers_hydro_pump_2), p3 = get(D_switchers_hydro_pump_3);
  const double cap = get(D_switchers_hydro_connect2to1_cap);
  if (c + p2 + p3 - connect2to1_last - pump_2_last - pump_3_last != 0) pan_play(s_sw_L, s_sw_R, panel_x, panel_z);
  if (cap - connect2to1_cap_last != 0) pan_play(s_cap_L, s_cap_R, panel_x, panel_z);
  connect2to1_last = c; pump_2_last = p2; pump_3_last = p3; connect2to1_cap_last = cap;
}

static void buttons_check() {
  const double lamp_test_hydro_sw = get(D_buttons_lamp_test_hydro);
  const double accum_fill_sw = get(D_buttons_hydro_accum_fill);
  const double qty_test_12_sw = get(D_buttons_hydro_qty_test_12);
  const double qty_test_3_sw = get(D_buttons_hydro_qty_test_3);
  if (lamp_test_hydro_sw + qty_test_12_sw + qty_test_3_sw + accum_fill_sw - lamp_test_hydro_last - qty_test_12_last -
          qty_test_3_last - accum_fill_last != 0)
    pan_play(s_btn_L, s_btn_R, panel_x, panel_z);
  lamp_test_hydro_last = lamp_test_hydro_sw;
  accum_fill_last = accum_fill_sw;
  if (qty_test_12_sw > qty_test_12_last && get(D_elec_bus27_volt_left) > 12) { tme_1 = 0; tme_1_lk = 0; }
  if (qty_test_3_sw > qty_test_3_last && get(D_elec_bus27_volt_left) > 12) { tme_2 = 0; tme_2_lk = 0; }
  qty_test_12_last = qty_test_12_sw;
  qty_test_3_last = qty_test_3_sw;
}

static void gauges() {
  const double power36 = b2i(get(D_elec_bus36_volt_pts250_1) > 30 || get(D_elec_bus36_volt_right) > 30);
  const double power27L = b2i(get(D_elec_bus27_volt_left) > 13);
  const double power27R = b2i(get(D_elec_bus27_volt_right) > 13);

  set(D_lights_hydro_gauges_lit, power36);

  if (power36 > power36_prev) {
    tme_p_1 = tme_p_1_lk = tme_p_2 = tme_p_2_lk = tme_p_3 = tme_p_3_lk = tme_p_4 = tme_p_4_lk = 0;
  }
  power36_prev = power36;

  if (tme_p_1 < 4) tme_p_1 = tme_p_1 + passed * tme_p_1_lk;
  if (std::fabs(press_1 * power36 - press_1_ang) < 15) tme_p_1_lk = 1;
  press_1 = press_1 + std::cos(30 * tme_p_1) * std::exp(-3 * tme_p_1) * 10;
  press_1_ang = press_1_ang + (press_1 * power36 - press_1_ang) * passed * 10;

  if (tme_p_2 < 4) tme_p_2 = tme_p_2 + passed * tme_p_2_lk;
  if (std::fabs(press_1 * power36 - press_1_ang) < 15) tme_p_2_lk = 1;   // xp154 checks system 1 here (kept)
  press_2 = press_2 + std::cos(27 * tme_p_2) * std::exp(-3 * tme_p_2) * 11;
  press_2_ang = press_2_ang + (press_2 * power36 - press_2_ang) * passed * 10;

  if (tme_p_3 < 4) tme_p_3 = tme_p_3 + passed * tme_p_3_lk;
  if (std::fabs(press_3 * power36 - press_3_ang) < 15) tme_p_3_lk = 1;
  press_3 = press_3 + std::cos(38 * tme_p_3) * std::exp(-3.1 * tme_p_3) * 12;
  press_3_ang = press_3_ang + (press_3 * power36 - press_3_ang) * passed * 10;

  if (tme_p_4 < 4) tme_p_4 = tme_p_4 + passed * tme_p_4_lk;
  if (std::fabs(press_4 * power36 - press_4_ang) < 15) tme_p_4_lk = 1;
  press_4 = press_4 + std::cos(32 * tme_p_4) * std::exp(-2.9 * tme_p_4) * 14;
  press_4_ang = press_4_ang + (press_4 * power36 - press_4_ang) * passed * 10;

  set(D_gauges_hydro_pressure_ind_1, press_1_ang);
  set(D_gauges_hydro_pressure_ind_2, press_2_ang);
  set(D_gauges_hydro_pressure_ind_3, press_3_ang);
  set(D_gauges_hydro_pressure_ind_emerg, press_4_ang);

  // brake pressure needles (crew_control inactive in MSFS)
  left_br_act = left_br_act + (mind(get(D_brakes_int_brakes_L), 1) * 120 * power36 *
                               b2i(sim("sim/operation/failures/rel_lbrakes") < 6) *
                               b2i(sim("sim/flightmodel2/gear/tire_vertical_deflection_mtr", 1) > 0.06) - left_br_act) * passed * 10;
  right_br_act = right_br_act + (mind(get(D_brakes_int_brakes_R), 1) * 120 * power36 *
                                 b2i(sim("sim/operation/failures/rel_rbrakes") < 6) *
                                 b2i(sim("sim/flightmodel2/gear/tire_vertical_deflection_mtr", 2) > 0.06) - right_br_act) * passed * 10;
  set(D_gauges_console_gear_brake_press_L, left_br_act);
  set(D_gauges_console_gear_brake_press_R, right_br_act);

  // tank quantity
  const double test_btn_12 = get(D_buttons_hydro_qty_test_12);
  const double test_btn_3 = get(D_buttons_hydro_qty_test_3);
  double qty_12_need = interpolate(oil_qty_12_t, get(D_hydro_gs_qty_12_show) * test_btn_12 * power27L);
  double qty_3_need = interpolate(oil_qty_3_t, get(D_hydro_gs_qty_3_show) * test_btn_3 * power27R);
  qty_12_need = qty_12_need + std::cos(60 * tme_1) * std::exp(-4 * tme_1) * 40 * test_btn_12;
  qty_3_need = qty_3_need + std::cos(60 * tme_2) * std::exp(-4 * tme_2) * 40 * test_btn_3;

  if (tme_1 < 4) tme_1 = tme_1 + passed * tme_1_lk;
  if (std::fabs(qty_12_need - oil_qty_12_act) < 40 || test_btn_12 == 0) tme_1_lk = 1;
  if (tme_2 < 4) tme_2 = tme_2 + passed * tme_2_lk;
  if (std::fabs(qty_3_need - oil_qty_3_act) < 40 || test_btn_3 == 0) tme_2_lk = 1;

  oil_qty_12_act = oil_qty_12_act + (qty_12_need - oil_qty_12_act) * passed * 15;
  oil_qty_3_act = oil_qty_3_act + (qty_3_need - oil_qty_3_act) * passed * 15;
  set(D_gauges_hydro_qty_12, oil_qty_12_act);
  set(D_gauges_hydro_qty_3, oil_qty_3_act);
}

static void update() {
  passed = get(D_time_frame_time);
  check_switchers();
  buttons_check();
  lamps_eng();
  lamps_front();
  gauges();
}

}}  // namespace t154::hydro_panel

T154_SYSTEM(hydro_panel, 171, ::t154::hydro_panel::init, ::t154::hydro_panel::update)
