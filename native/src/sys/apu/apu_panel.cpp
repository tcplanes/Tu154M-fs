// Tu-154M native: port of xp154 Custom Module/apu_system/apu_panel.lua (APU panel gauges + lamps, X-Plane default APU
// kept running for its bleed/generator). Component 2 of apu_system (order 142).
// Not here: the switch / button click sounds of check_controls() (sounds port, stream SND).
#include "../engines/eng_util.h"

namespace t154 { namespace apu_panel {
using namespace eu;

static double passed;
static double n1_actual, EGT_actual, oil_t_actual, n1_prev, tme, tme_lk, vychod_timer, power27_L_prev;
static double low_oil_press_sign, high_temp_sign, high_rpm_sign, start_ready_brt;

static void default_APU() {
  sim_set("sim/operation/failures/rel_APU_press", 0);
  sim_set("sim/cockpit2/electrical/APU_generator_on", 1);
  const bool pwr = get(D_elec_bus27_volt_left) > 10 || get(D_elec_bus27_volt_right) > 10;
  if ((sim("sim/cockpit2/electrical/APU_running") != 1 || sim("sim/cockpit2/electrical/APU_N1_percent") < 50) && pwr)
    sim_set("sim/cockpit2/electrical/APU_starter_switch", 2);
  else if (pwr)
    sim_set("sim/cockpit2/electrical/APU_starter_switch", 1);
  else
    sim_set("sim/cockpit2/electrical/APU_starter_switch", 0);
}

static void gauges() {
  double oil_t_angle;
  const double n1_angle = get(D_eng_apu_n1);
  double EGT_angle = get(D_eng_apu_egt);
  if (EGT_angle < -10) EGT_angle = -10;
  if (get(D_elec_bus27_volt_right) > 13) oil_t_angle = get(D_eng_apu_oil_t);
  else oil_t_angle = -75;

  if (get(D_elec_bus27_volt_left) - power27_L_prev > 12) {  // needle jitter from the power switch
    tme = 0;
    tme_lk = 0;
  }
  power27_L_prev = get(D_elec_bus27_volt_left);
  if (tme < 4) tme = tme + passed * tme_lk;
  if (std::fabs(oil_t_angle - oil_t_actual) < 15) tme_lk = 1;
  const double needle_jit = std::cos(14.5 * tme) * std::exp(-4.9 * tme);
  oil_t_angle = oil_t_angle + needle_jit * 20;
  EGT_actual = EGT_actual + (EGT_angle - EGT_actual) * passed * 3;
  oil_t_actual = oil_t_actual + (oil_t_angle - oil_t_actual) * passed * 15;

  if ((n1_angle - n1_prev) > 0 && n1_angle < 7)
    n1_actual = 0;
  else if ((n1_angle - n1_prev) > 0 && n1_angle >= 7 && n1_angle < 18)
    n1_actual = n1_actual +
                ((4 * std::exp(-(n1_angle - 7) * 0.45) * std::sin(4 * (n1_angle - 7)) + n1_angle) - n1_actual) * passed * 20;
  else
    n1_actual = n1_actual + (n1_angle - n1_actual) * passed * 10;
  n1_prev = n1_angle;
  put(D_gauges_eng_apu_rpm, n1_actual);
  put(D_gauges_eng_apu_egt, EGT_actual);
  put(D_gauges_eng_apu_oil_temp, oil_t_actual);
}

static void lamps() {
  const double bus_L = get(D_elec_bus27_volt_left), bus_R = get(D_elec_bus27_volt_right);
  const double test_btn = get(D_buttons_lamp_test_apu) * fmax2((bus_R - 10) / 18.5, 0);
  const double day_night = 1 - get(D_lights_day_night_set) * 0.25;
  const double lamps_brt = fmax2((fmax2(bus_L, bus_R) - 10) / 18.5, 0) * day_night;

  const double rpm = get(D_eng_apu_n1);
  const double thermo = get(D_eng_apu_egt);
  const bool main_sw = get(D_switchers_eng_apu_main_switch) == 1;

  if (get(D_eng_apu_oil_p) < 1) low_oil_press_sign = 1;
  if ((rpm < 90 && thermo > 700) || (rpm >= 92 && thermo > 570)) high_temp_sign = 1;
  if (rpm > 105) high_rpm_sign = 1;
  if (!main_sw) {
    low_oil_press_sign = 0;
    high_temp_sign = 0;
    high_rpm_sign = 0;
  }

  double low_oil_brt = get(D_eng_apu_oil_q) < 0.4 ? 1 : 0;
  put(D_lights_apu_low_oil, fmax2(low_oil_brt * lamps_brt, test_btn));
  put(D_lights_apu_low_oil_press, fmax2(low_oil_press_sign * lamps_brt, test_btn));
  put(D_lights_apu_high_temp, fmax2(high_temp_sign * lamps_brt, test_btn));
  put(D_lights_apu_high_rpm, fmax2(high_rpm_sign * lamps_brt, test_btn));
  put(D_lights_apu_pta6_fail, fmax2(0, test_btn));

  double doors_open_brt = get(D_anim_apu_doors) > 0.9 ? 1 : 0;
  put(D_lights_apu_doors_open, fmax2(doors_open_brt * lamps_brt, test_btn));
  double fuel_press_brt = get(D_eng_apu_fuel_p) > 0.8 ? 1 : 0;
  put(D_lights_apu_fuel_press, fmax2(fuel_press_brt * lamps_brt, test_btn));

  if (get(D_eng_apu_air_doors) < 0.8 && get(D_anim_apu_doors) == 1) start_ready_brt = 1;
  if (get(D_eng_apu_air_doors) >= 0.9 || get(D_anim_apu_doors) < 0.9) start_ready_brt = 0;
  put(D_lights_apu_start_ready, fmax2(start_ready_brt * lamps_brt, test_btn));

  if (rpm > 92 && main_sw && thermo < 580) {
    if (vychod_timer < 3) vychod_timer = vychod_timer + passed;
  } else {
    vychod_timer = 0;
  }
  double work_mode_brt = vychod_timer >= 3 ? 1 : 0;
  put(D_eng_apu_ready, work_mode_brt);
  put(D_lights_apu_work_mode, fmax2(work_mode_brt * lamps_brt, test_btn));

  double start_apu_brt = 0;
  if (rpm < 92 && get(D_switchers_eng_gear_fan) == 1 && sim("sim/flightmodel2/gear/tire_vertical_deflection_mtr", 1) > 0.05)
    start_apu_brt = 1;
  put(D_lights_apu_start_apu, fmax2(start_apu_brt * lamps_brt, test_btn));
}

static void init() {
  passed = get(D_time_frame_time);
  n1_actual = 0; EGT_actual = 0; oil_t_actual = -60; n1_prev = 0; tme = 0; tme_lk = 0; vychod_timer = 0;
  power27_L_prev = 0;
  low_oil_press_sign = 0; high_temp_sign = 0; high_rpm_sign = 0; start_ready_brt = 0;
}

static void update() {
  passed = get(D_time_frame_time);
  default_APU();
  if (get(D_tu154b2_crew_ismaster) != 1) {
    lamps();
    gauges();
  }
}

}}  // namespace t154::apu_panel

T154_SYSTEM(apu_panel, 142, ::t154::apu_panel::init, ::t154::apu_panel::update)
