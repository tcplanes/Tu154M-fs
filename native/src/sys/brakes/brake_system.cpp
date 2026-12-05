// Tu-154M native: port of xp154 Custom Module/brake_system/brake_system.lua.
// Wheel brakes: pedal axes / brake commands / parking lever / emergency brake -> pressure-limited brake ratios with
// cold-friction boost, anti-skid, low-speed softening; brake temperatures, wear, SARD overheat lamps, pedal animation.
// Brake commands (regular, max, parking toggles, left / right) are handled here and consumed (xp154 returns 0).
// MSFS: crew_control (CrewSC) is inactive -> input always allowed, outputs_allowed = hascontrol_1 ~= 1.
// Parking lever on / off sounds through the SND API. register_adapter() is CrewSC only.
#include "../../core/t154.h"
#include "../sounds/snd.h"
#include "../controls/af_util.h"

namespace t154 { namespace brake_system {
using namespace af;

static const Pt termo_coef[] = {{0, 1}, {100, 1.5}, {200, 2}, {300, 5}, {1000, 50}, {1000000, 500}};
static const char *DEFL = "sim/flightmodel2/gear/tire_vertical_deflection_mtr";
static const char *LBA = "sim/flightmodel/controls/l_brake_add";
static const char *RBA = "sim/flightmodel/controls/r_brake_add";

static double sim_brake, passed, left_brk, right_brk;
static double termo_left, termo_right;
static double park_lever_last, e_brake_last, fail_counter, check_time;
static double antiskid_L, antiskid_R;
static int s_park_on, s_park_off;

static bool outputs_allowed() { return get(D_tu154b2_crew_hascontrol_1) != 1; }

static void release_brakes() {
  sim_brake = 0;
  if (outputs_allowed()) { sim_set(LBA, 0); sim_set(RBA, 0); }
}

static void init() {
  sim_brake = 0; passed = 0; left_brk = 0; right_brk = 0;
  termo_left = termo_right = sim("sim/cockpit2/temperature/outside_air_temp_degc");
  on_sim_command("sim/flight_controls/brakes_regular", [](Phase ph, void *) {
    if (ph == CONTINUE) { set(D_controll_parking_brake, 0); sim_brake = mind(sim_brake + passed, 1); }
    else release_brakes();
  });
  on_sim_command("sim/flight_controls/brakes_max", [](Phase ph, void *) {
    if (ph == CONTINUE) { set(D_controll_parking_brake, 0); sim_brake = mind(sim_brake + passed * 4, 1); }
    else release_brakes();
  });
  auto park_toggle = [](Phase ph, void *) {
    if (ph != BEGIN) return;
    const double brk = 1 - get(D_controll_parking_brake);
    if (brk == 0 && outputs_allowed()) { sim_set(LBA, 0); sim_set(RBA, 0); }
    set(D_controll_parking_brake, brk);
  };
  on_sim_command("sim/flight_controls/brakes_toggle_max", park_toggle);
  on_sim_command("sim/flight_controls/brakes_toggle_regular", park_toggle);
  on_sim_command("sim/flight_controls/left_brake", [](Phase ph, void *) {
    if (ph == CONTINUE) { left_brk = mind(left_brk + passed * 2, 1); set(D_controll_parking_brake, 0); }
    else left_brk = 0;
  });
  on_sim_command("sim/flight_controls/right_brake", [](Phase ph, void *) {
    if (ph == CONTINUE) { right_brk = mind(right_brk + passed * 2, 1); set(D_controll_parking_brake, 0); }
    else right_brk = 0;
  });
  set(D_failures_brake_runtime_left, 1);
  set(D_failures_brake_runtime_right, 1);
  set(D_controll_parking_brake, 1);
  sim_set("sim/operation/override/override_gearbrake", 1);
  park_lever_last = get(D_controll_parking_brake);
  s_park_on = snd::load("Custom Sounds/parking_on_L.wav");
  s_park_off = snd::load("Custom Sounds/parking_off_L.wav");
  e_brake_last = get(D_controlls_brake_emerg);
  fail_counter = 0;
  check_time = rng().range(15, 30);
  antiskid_L = antiskid_R = 1.0;
}

static void update() {
  const double spd = sim("sim/flightmodel/position/groundspeed");
  passed = get(D_time_frame_time);
  const double air_temp = sim("sim/cockpit2/temperature/outside_air_temp_degc");

  double friction_boost = 1.0;
  if (air_temp < 5) {
    friction_boost = 1.0 + maxd(0, 5 - air_temp) * 0.03;
    if (friction_boost > 1.6) friction_boost = 1.6;
  }
  antiskid_L = 1.0;
  antiskid_R = 1.0;
  // 05/12 pilot report (poor braking): MSFS wheels slip briefly under heavy braking and the anti-skid let go COMPLETELY
  // (0) every time - now it eases to 60 % below 70 % wheel speed, like a modulating anti-skid
  if (spd > 5) {
    // AF-4: the map row is WHEEL RPM in rad/s; xp154 compares m/s, so x main tyre radius
    // (xp154 tu154.acf _gear/1,2/_tire_radius 1.54 ft = 0.469392 m).
    constexpr double kMainTireRadiusM = 1.539999962 * 0.3048;
    if (sim("sim/flightmodel/parts/tire_speed_now", 1) * kMainTireRadiusM < spd * 0.7) antiskid_L = 0.6;
    if (sim("sim/flightmodel/parts/tire_speed_now", 2) * kMainTireRadiusM < spd * 0.7) antiskid_R = 0.6;
  }
  set(D_brakes_antiskid_L, antiskid_L);
  set(D_brakes_antiskid_R, antiskid_R);

  double brake_1 = sim("sim/joystick/joy_mapped_axis_value", 6);
  double brake_2 = sim("sim/joystick/joy_mapped_axis_value", 7);
  const double park_lvr = get(D_controll_parking_brake);
  const double e_brake = get(D_controlls_brake_emerg);
  if (park_lever_last != park_lvr && park_lvr == 0) { brake_1 = 0; brake_2 = 0; }
  if (park_lever_last != park_lvr) snd::play(park_lvr == 1 ? s_park_on : s_park_off);
  park_lever_last = park_lvr;
  e_brake_last = e_brake;

  const double main_press = mind(get(D_hydro_gs_press_1) / 120, 1);
  const double emer_press = mind(get(D_hydro_gs_press_4) / 120, 1);
  const double left_blake_emer = e_brake * emer_press;
  const double right_blake_emer = e_brake * emer_press;
  double left_blake = maxd(maxd(brake_1 * main_press, sim_brake * main_press), maxd(left_brk * main_press, park_lvr * main_press));
  double right_blake = maxd(maxd(brake_2 * main_press, sim_brake * main_press), maxd(right_brk * main_press, park_lvr * main_press));
  const double park = maxd(e_brake * emer_press, park_lvr * main_press);
  if (left_blake < 0.05) left_blake = 0;
  if (right_blake < 0.05) right_blake = 0;
  left_blake = left_blake * b2i(sim("sim/operation/failures/rel_lbrakes") != 6);
  right_blake = right_blake * b2i(sim("sim/operation/failures/rel_rbrakes") != 6);

  if (get(D_tu154b2_crew_ismaster) != 1) {
    const double FAIL = fail_k(get(D_failures_failures_enabled));
    if (FAIL > 0) {
      fail_counter = fail_counter + passed;
      if (fail_counter > check_time) {
        fail_counter = 0;
        check_time = rng().range(15, 30);
        if (sim("sim/operation/failures/rel_lbrakes") != 1)
          sim_set("sim/operation/failures/rel_lbrakes", b2i(rng().next() < 0.00001 * FAIL * 0.3) * 6);
        if (sim("sim/operation/failures/rel_rbrakes") != 1)
          sim_set("sim/operation/failures/rel_rbrakes", b2i(rng().next() < 0.00001 * FAIL * 0.3) * 6);
      }
      if (sim(DEFL, 1) > 0.05)
        set(D_failures_brake_runtime_left, maxd(0, get(D_failures_brake_runtime_left) - passed * left_blake * spd * 0.0000014 *
                                                       interpolate(termo_coef, maxd(0, termo_left))));
      if (sim(DEFL, 2) > 0.05)
        set(D_failures_brake_runtime_right, maxd(0, get(D_failures_brake_runtime_right) - passed * right_blake * spd * 0.0000014 *
                                                        interpolate(termo_coef, maxd(0, termo_right))));
    }
  }

  const double gear_vent = get(D_switchers_eng_gear_fan);
  termo_left = termo_left + left_blake * spd * 0.9 * b2i(sim(DEFL, 1) > 0.05) * passed;
  termo_left = termo_left + (air_temp - termo_left) * passed * (1 + gear_vent * 4) * 0.01;
  termo_right = termo_right + right_blake * spd * 0.9 * b2i(sim(DEFL, 2) > 0.05) * passed;
  termo_right = termo_right + (air_temp - termo_right) * passed * (1 + gear_vent * 4) * 0.01;
  set(D_failures_brake_heat_left, termo_left);
  set(D_failures_brake_heat_right, termo_right);
  set(D_failures_sard_brake_L_overheat_1, b2i(termo_left > 190));
  set(D_failures_sard_brake_L_overheat_2, b2i(termo_left > 250));
  set(D_failures_sard_brake_L_overheat_3, b2i(termo_left > 300));
  set(D_failures_sard_brake_R_overheat_1, b2i(termo_right > 190));
  set(D_failures_sard_brake_R_overheat_2, b2i(termo_right > 250));
  set(D_failures_sard_brake_R_overheat_3, b2i(termo_right > 300));

  if (outputs_allowed()) {
    const double final_L = maxd(left_blake * friction_boost * antiskid_L, left_blake_emer);
    const double final_R = maxd(right_blake * friction_boost * antiskid_R, right_blake_emer);
    const double low_spd_factor = spd < 1.5 ? 0.4 : 1.0;
    sim_set(LBA, mind(final_L * low_spd_factor, 1.0));
    sim_set(RBA, mind(final_R * low_spd_factor, 1.0));
    set(D_brakes_int_brakes_L, maxd(left_blake, park));
    set(D_brakes_int_brakes_R, maxd(right_blake, park));
    sim_set("sim/flightmodel/controls/parkbrake", maxd(park, get(D_anim_gear_blocks)));
    if (brake_1 > 0.8 && brake_2 > 0.8) set(D_controll_parking_brake, 0);
  }
  set(D_controlls_brake_L, maxd(maxd(left_blake, brake_1), park_lvr));
  set(D_controlls_brake_R, maxd(maxd(right_blake, brake_2), park_lvr));
}

}}  // namespace t154::brake_system

T154_SYSTEM(brake_system, 240, ::t154::brake_system::init, ::t154::brake_system::update)
