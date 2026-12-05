// Tu-154M native, stream ENV: port of xp154 Custom Module/fire_system/fire_panel.lua (component 1 of fire_system).
// What is left after the CLICKS stream: the lamps() function (every frame). The startup switch reset and the siren
// cap guard are in src/sys/clicks (sw_panels), the switch sounds belong to the sound port (SND).
#include "../../core/t154.h"
#include "../anim/env_util.h"

namespace t154 { namespace fire_panel {
using namespace env;

static bool check_smoke_lit;
static double check_smoke_counter;

static void init() { check_smoke_lit = false; check_smoke_counter = 0; }

static double mx(double a, double b) { return a > b ? a : b; }   // Lua math.max for 2 numbers
static double mx(double a, double b, double c) { return mx(mx(a, b), c); }

static void update() {
  const double passed = get(D_time_frame_time);
  const double power_sw = get(D_switchers_eng_fire_main_switch);
  const double b27L = get(D_elec_bus27_volt_left), b27R = get(D_elec_bus27_volt_right);
  const double test_btn = get(D_buttons_lamp_test_fire_panel) * mx((b27R - 10) / 18.5, 0) * power_sw;
  const double test_btn_frnt = test_btn;
  const double day_night = 1 - get(D_lights_day_night_set) * 0.25;
  const double lamps_brt = mx((mx(b27L, b27R) - 10) / 18.5, 0);
  const double bag1 = get(D_fire_fire_bag1), bag2 = get(D_fire_fire_bag2);
  const double k = power_sw * lamps_brt * day_night;

  put(D_lights_fire_smoke_1, mx(mx(bag1, get(D_simc_b2_smoke_1_button)) * k, test_btn));
  put(D_lights_fire_smoke_2, mx(mx(bag2, get(D_simc_b2_smoke_2_button)) * k, test_btn));
  const double z = mx(bag1 * k, test_btn);
  put(D_lights_fire_smoke_zone2_left, z);
  put(D_lights_fire_smoke_zone2_right, z);
  put(D_lights_fire_smoke_zone3, z);
  put(D_lights_fire_smoke_zone4, z);
  put(D_lights_fire_smoke_zone5_left, mx(bag1 * power_sw * power_sw * lamps_brt * day_night, test_btn));
  put(D_lights_fire_smoke_zone5_right, z);
  put(D_lights_fire_smoke_zone6, z);

  const double ef1 = get(D_fire_engine_fire_state_1), ef2 = get(D_fire_engine_fire_state_2),
               ef3 = get(D_fire_engine_fire_state_3);
  put(D_lights_fire_fire_eng_1, mx(bool2int(ef1 == 2 || get(D_lights_button_fire_eng_1) > 0) * k, test_btn));
  put(D_lights_fire_fire_eng_2, mx(bool2int(ef2 == 2 || get(D_lights_button_fire_eng_2) > 0) * k, test_btn));
  put(D_lights_fire_fire_eng_3, mx(bool2int(ef3 == 2 || get(D_lights_button_fire_eng_3) > 0) * k, test_btn));
  put(D_lights_small_throttle_1_fire,
      mx(bool2int(ef1 > 0 || get(D_lights_engines_eng1_dangerous_vibro) > 0) * lamps_brt, test_btn));
  put(D_lights_small_throttle_2_fire,
      mx(bool2int(ef2 > 0 || get(D_lights_engines_eng2_dangerous_vibro) > 0) * lamps_brt, test_btn));
  put(D_lights_small_throttle_3_fire,
      mx(bool2int(ef3 > 0 || get(D_lights_engines_eng3_dangerous_vibro) > 0) * lamps_brt, test_btn));

  const double fire_det = get(D_fire_fire_detected);
  if (fire_det == 1 && get(D_fire_fire_siren) == 0) {
    check_smoke_lit = true;
  } else if (fire_det == 1) {   // blinks while the siren sounds
    check_smoke_counter = check_smoke_counter + passed;
    if (check_smoke_counter > 0.4) { check_smoke_counter = 0; check_smoke_lit = !check_smoke_lit; }
  } else {
    check_smoke_lit = false;
  }
  put(D_lights_fire_check_overheat, mx(bool2int(check_smoke_lit) * lamps_brt * day_night, test_btn));
  put(D_lights_fire_fire_apu,
      mx(bool2int(get(D_fire_engine_fire_state_4) > 0 || get(D_lights_button_fire_apu) > 0) * k, test_btn));

  put(D_lights_button_fire_eng_1, mx(get(D_fire_valve_open_1) * k, test_btn));
  put(D_lights_button_fire_eng_2, mx(get(D_fire_valve_open_2) * k, test_btn));
  put(D_lights_button_fire_eng_3, mx(get(D_fire_valve_open_3) * k, test_btn));
  put(D_lights_button_fire_apu, mx(get(D_fire_valve_open_4) * k, test_btn));
  put(D_lights_button_fire_ng, mx(get(D_fire_ng_used) * k, test_btn));

  const double ext_test = get(D_buttons_eng_ext_test);
  const double azs1 = get(D_simc_b2_azs_fireext1), azs2 = get(D_simc_b2_azs_fireext2);
  put(D_lights_button_fire_turn_3, mx(mx(get(D_fire_ext_used_3), bool2int(azs2 == 0), ext_test * azs2) * k, test_btn));
  put(D_lights_button_fire_turn_2, mx(mx(get(D_fire_ext_used_2), bool2int(azs1 == 0), ext_test * azs1) * k, test_btn));
  put(D_lights_button_fire_turn_1, mx(mx(get(D_fire_ext_used_1), bool2int(azs1 == 0), ext_test * azs1) * k, test_btn));

  const double fire_lamp = mx(fire_det * lamps_brt * day_night, test_btn_frnt);
  put(D_simc_lights_fire_fire_switch, fire_lamp);
  put(D_lights_fire, fire_lamp);
}

}}  // namespace t154::fire_panel

T154_SYSTEM(fire_panel, 211, ::t154::fire_panel::init, ::t154::fire_panel::update)
