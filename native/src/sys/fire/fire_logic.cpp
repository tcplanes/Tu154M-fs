// Tu-154M native, stream ENV: port of xp154 Custom Module/fire_system/fire_logic.lua (component 2 of fire_system).
// Fire detection (sensor test groups, 0.4 s detector delay), extinguisher valves (manual halon buttons / automatic on
// detected fire), three extinguisher bottles (1 automatic, 2/3 by button), random extinguishing success and delay,
// neutral gas, smoke detector test, siren, engine fire state, current draw; reset of the extinguishing state after a
// repaired engine (EFB maintenance / X-Plane failures cleared / sim/operation/fix_all_systems).
#include "../../core/t154.h"
#include "../anim/env_util.h"

namespace t154 { namespace fire_logic {
using namespace env;

static const char *const FIRE[4] = {"sim/operation/failures/rel_engfir0", "sim/operation/failures/rel_engfir1",
                                    "sim/operation/failures/rel_engfir2", "sim/operation/failures/rel_engfir3"};
static const char *const FAIL[4] = {"sim/operation/failures/rel_engfai0", "sim/operation/failures/rel_engfai1",
                                    "sim/operation/failures/rel_engfai2", "sim/operation/failures/rel_engfai3"};
static const char *const EXT = "sim/cockpit2/engine/actuators/fire_extinguisher_on";
static const D EFLAG[4] = {D_fire_eng1_ext_used, D_fire_eng2_ext_used, D_fire_eng3_ext_used, D_fire_apu_ext_used};
static const D VLV_OPEN[4] = {D_fuel_fire_vlv_open_1, D_fuel_fire_vlv_open_2, D_fuel_fire_vlv_open_3,
                              D_simc_b2_apu_fire_crane};
static const D COLD[4] = {D_simc_b2_fire_eng1_button, D_simc_b2_fire_eng2_button, D_simc_b2_fire_eng3_button,
                          D_simc_b2_fire_apu_button};
static const D VALVE_OUT[4] = {D_fire_valve_open_1, D_fire_valve_open_2, D_fire_valve_open_3, D_fire_valve_open_4};
static const D STATE_OUT[4] = {D_fire_engine_fire_state_1, D_fire_engine_fire_state_2, D_fire_engine_fire_state_3,
                               D_fire_engine_fire_state_4};

static Rng rng;
static double valve[4], fire_out[4];
static double test_group_prev, test_sens_prev, smoke_test_act, fire_detector, valves_open;
static bool ext_seen_failed[4];
static double ext_flag_prev[4];
static bool fix_all_req;

static void on_fix_all(Phase ph, void *) {
  if (ph == BEGIN) fix_all_req = true;
  run_sim_default("sim/operation/fix_all_systems", ph);   // xp154 handler returns 1: X-Plane's repair runs too
}

static void ext_reset(int i) {
  valve[i] = 0; fire_out[i] = 0;
  sim_set(EXT, 0, i); put(EFLAG[i], 0);
  ext_seen_failed[i] = false;
}

static void ext_reset_check() {
  if (fix_all_req) {
    fix_all_req = false;
    for (int i = 0; i < 4; i++)
      if ((get(EFLAG[i]) == 1 || sim(EXT, i) == 1) && sim(FIRE[i]) != 6) ext_reset(i);
  }
  for (int i = 0; i < 4; i++) {
    const double flag = get(EFLAG[i]), f = sim(FAIL[i]);
    if (flag == 1 && f == 6) ext_seen_failed[i] = true;
    if (ext_flag_prev[i] == 1 && flag == 0) ext_reset(i);                                     // EFB maintenance reset
    else if (flag == 1 && ext_seen_failed[i] && f == 0 && sim(FIRE[i]) != 6) ext_reset(i);   // failure cleared
    ext_flag_prev[i] = get(EFLAG[i]);
  }
}

static void init() {
  rng.seed("fire_logic");
  for (int i = 0; i < 4; i++) {
    valve[i] = get(VALVE_OUT[i]); fire_out[i] = 0;
    ext_seen_failed[i] = false; ext_flag_prev[i] = 0;
    sim_set(EXT, 0, i);
  }
  test_group_prev = test_sens_prev = smoke_test_act = fire_detector = valves_open = 0;
  fix_all_req = false;
  static bool reg = false;
  if (!reg) { reg = true; on_sim_command("sim/operation/fix_all_systems", on_fix_all); }
}

static void update() {
  if (get(D_tu154b2_crew_ismaster) == 1) return;   // cockpitsync slave
  ext_reset_check();
  const double passed = get(D_time_frame_time);
  const bool power27L = get(D_elec_bus27_volt_left) > 13;

  if (power27L && get(D_switchers_eng_fire_main_switch) == 1) {
    for (int i = 0; i < 4; i++) if (get(COLD[i]) == 1) valve[i] = 1;   // halon by hand

    const double test_sens = get(D_switchers_eng_fire_sensor_sel);
    const double test_group = get(D_switchers_eng_fire_place_sel) * (1 - get(D_simc_b2_azs_fireext1));
    if ((test_group > 0 && test_sens > 0) || sim(FIRE[0]) == 6 || sim(FIRE[1]) == 6 || sim(FIRE[2]) == 6 ||
        sim(FIRE[3]) == 6) {
      fire_detector = fire_detector + passed;
      if (fire_detector > 0.5) fire_detector = 0.5;
      if (test_sens != test_sens_prev || test_group != test_group_prev) fire_detector = 0;
    } else {
      fire_detector = 0;
    }
    test_sens_prev = test_sens;
    test_group_prev = test_group;

    bool fire[4];
    fire[0] = (sim(FIRE[0]) == 6 || test_group == 2) && fire_detector > 0.4;
    fire[1] = (sim(FIRE[1]) == 6 || test_group == 3) && fire_detector > 0.4;
    fire[2] = (sim(FIRE[2]) == 6 || test_group == 4) && fire_detector > 0.4;
    fire[3] = (sim(FIRE[3]) == 6 || (test_group == 1 && test_sens < 4)) && fire_detector > 0.4;
    for (int i = 0; i < 4; i++) if (fire[i]) valve[i] = 1;

    if (get(D_buttons_eng_neutral_gas) == 1) put(D_fire_ng_used, 1);

    valves_open = valve[0] + valve[1] + valve[2] + valve[3];
    const bool ext_1_ready = get(D_fire_ext_used_1) == 0 && get(D_simc_b2_azs_fireext1) > 0;
    const bool ext_2_ready = get(D_fire_ext_used_2) == 0 && get(D_simc_b2_azs_fireext1) > 0;
    const bool ext_3_ready = get(D_fire_ext_used_3) == 0 && get(D_simc_b2_azs_fireext2) > 0;
    const bool fire_2_but = get(D_buttons_eng_fire_ext_2) == 1;
    const bool fire_3_but = get(D_buttons_eng_fire_ext_3) == 1;

    for (int i = 0; i < 4; i++) {   // engines 1..3, APU
      if (valve[i] == 1) {
        if (ext_1_ready) {            // bottle 1 goes automatically
          put(D_fire_ext_used_1, 1);
          put(EFLAG[i], 1);
          const double lim = (i == 0 ? 0.18 : 0.98) / valves_open;   // xp154: engine 1 gets 0.18 here
          const double r = rng.rnd();
          if (r + get(VLV_OPEN[i]) / 2 < lim) fire_out[i] = 1;
        }
        if (ext_2_ready && fire_2_but) {
          put(D_fire_ext_used_2, 1);
          put(EFLAG[i], 1);
          const double r = rng.rnd();
          if (r + get(VLV_OPEN[i]) / 2 < 0.98 / valves_open) fire_out[i] = 1;
        }
        if (ext_3_ready && fire_3_but) {
          put(D_fire_ext_used_3, 1);
          put(EFLAG[i], 1);
          const double r = rng.rnd();
          if (r + get(VLV_OPEN[i]) / 2 < 0.98 / valves_open) fire_out[i] = 1;
        }
      }
      if (sim(FIRE[i]) > 0 && fire_out[i] > 0) {   // put out after 3..6 s
        fire_out[i] = fire_out[i] + passed;
        const double r = rng.rnd();
        if (fire_out[i] > (3 + r * 3)) {
          sim_set(EXT, 1, i);
          sim_set(FIRE[i], 0);
          fire_out[i] = 0;
        }
      }
    }

    const double smoke_test_m = get(D_buttons_eng_smoke_test);
    const double st14 = get(D_simc_buttons_eng_smoke_test_1) + get(D_simc_buttons_eng_smoke_test_2) +
                        get(D_simc_buttons_eng_smoke_test_3) + get(D_simc_buttons_eng_smoke_test_4);
    const double st57 = get(D_simc_buttons_eng_smoke_test_5) + get(D_simc_buttons_eng_smoke_test_6) +
                        get(D_simc_buttons_eng_smoke_test_7);
    const double smoke_test = st14 + st57 + smoke_test_m;
    if (smoke_test > 0) {
      smoke_test_act = smoke_test_act + passed;
      if (smoke_test_act > 1) smoke_test_act = 1;
    } else {
      smoke_test_act = 0;
      put(D_fire_fire_bag1, 0);
      put(D_fire_fire_bag2, 0);
    }
    bool alarm = fire[0] || fire[1] || fire[2] || fire[3];
    if (!alarm) alarm = smoke_test_act > 0.6 + rng.rnd() / 10;   // Lua short-circuit: random only if no fire
    if (alarm) {
      put(D_fire_fire_detected, 1);
      put(D_fire_fire_siren, get(D_switchers_eng_fire_buzzer) - bool2int(test_group > 0));
      if (smoke_test_m > 0) { put(D_fire_fire_bag1, 1); put(D_fire_fire_bag2, 1); }
      else if (get(D_simc_buttons_eng_smoke_test_1) + get(D_simc_buttons_eng_smoke_test_2) +
                   get(D_simc_buttons_eng_smoke_test_3) + get(D_simc_buttons_eng_smoke_test_4) > 0)
        put(D_fire_fire_bag1, 1);
      else if (get(D_simc_buttons_eng_smoke_test_5) + get(D_simc_buttons_eng_smoke_test_6) +
                   get(D_simc_buttons_eng_smoke_test_7) > 0)
        put(D_fire_fire_bag2, 1);
    } else {
      put(D_fire_fire_detected, 0);
      put(D_fire_fire_siren, 0);
    }
    for (int i = 0; i < 4; i++) put(STATE_OUT[i], fire[i] && test_group == 0 ? 2 : 0);
    put(D_fire_fire_sys_cc, 0.8);
  } else {
    for (int i = 0; i < 4; i++) valve[i] = 0;
    valves_open = 0;
    put(D_fire_fire_detected, 0);
    put(D_fire_fire_siren, 0);
    put(D_fire_fire_sys_cc, 0);
  }
  for (int i = 0; i < 4; i++) put(VALVE_OUT[i], valve[i]);
}

}}  // namespace t154::fire_logic

T154_SYSTEM(fire_logic, 212, ::t154::fire_logic::init, ::t154::fire_logic::update)
