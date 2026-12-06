// Tu-154M native: port of xp154 Custom Module/start_system/start_logic.lua (APD start sequence per engine, air start,
// starter air pressure, ignition / igniters, start fuel, the custom N2 spool model below idle, hot / failed start,
// EFB "remove all" ground covers hook). Component 2 of start_system (order 192).
// X-Plane datarefs / commands go through sim() / sim_set() / run_sim_command() (contract/sim_dref_map.json).
#include "../engines/eng_util.h"

namespace t154 { namespace start_logic {
using namespace eu;

static const double START_SEQ_TIME = 56, RPM_FOR_FUEL_IN = 16, RPM_APD_OFF = 34;
static const Pt eng_start_press_t[] = {{-100000, 0.0}, {0, 0}, {70, 0.35}, {83, 1.05}, {100, 1.3}, {1000000000, 110}};
static const Pt fuel_table[] = {{-100, 0}, {16, 0.35}, {30, 0.35}, {40, 1}, {100, 1}};
static const Pt strt_tbl[] = {{-100, 1.2}, {0, 1.2}, {15, 1.7}, {20, 1.2}, {35, 0.25}, {55, 0}, {500, 0}};
static const double c_aero = 0.0003, c_f = 0.035, c_q = 0.000008, M_rot = 0.15;

static double eng_start_time[3];
static bool eng_starting[3], eng_starting_air[3];
static double starter_press, select_last, overtemp[3], failstart[3], start_rpm[3], start_pressed;

static const char *const IGNITION = "sim/cockpit2/engine/actuators/ignition_on";
static const char *const IGNITER = "sim/cockpit2/engine/actuators/igniter_on";
static void ign(int e, double v) { sim_set(IGNITION, v, e); sim_set(IGNITER, v, e); }
static double rpm_of(int e) { return sim("sim/flightmodel/engine/ENGN_N2_", e); }

static const D kFuelIn[3] = {D_start_fuel_in_1, D_start_fuel_in_2, D_start_fuel_in_3};
static const D kFlightStart[3] = {D_buttons_eng_flight_start_1, D_buttons_eng_flight_start_2, D_buttons_eng_flight_start_3};
static const D kCutoff[3] = {D_controlls_fuel_cutoff_1, D_controlls_fuel_cutoff_2, D_controlls_fuel_cutoff_3};
static const D kRtRed[3] = {D_SC_engine_rt_red1, D_SC_engine_rt_red2, D_SC_engine_rt_red3};
static const D kHot[3] = {D_engine_hotstart_1, D_engine_hotstart_2, D_engine_hotstart_3};
static const D kFail[3] = {D_engine_startfail_1, D_engine_startfail_2, D_engine_startfail_3};
static const D kApd[3] = {D_start_apd_working_1, D_start_apd_working_2, D_start_apd_working_3};

// t154_efb/btn1 on the ground-services page (4) clears engine covers, sensor covers and chocks; xp154 registers it as
// a "before" handler and returns 1, so the tablet's own handler runs as well.
static void efb_remove_all(Phase ph, void *) {
  if (ph == BEGIN && std::floor(get(D_simc_t154_efb_page) + 0.5) == 4) {
    put(D_anim_engine_caps, 0);
    put(D_anim_sensors_caps, 0);
    put(D_anim_gear_blocks, 0);
    log("EFB remove-all: engine covers, sensor covers and chocks cleared");
  }
}

static bool covers_cut_logged;

static void init() {
  const double time_last = sim("sim/time/total_running_time_sec");
  for (int e = 0; e < 3; e++) {
    eng_start_time[e] = time_last - 100;
    eng_starting[e] = eng_starting_air[e] = false;
    overtemp[e] = failstart[e] = start_rpm[e] = 0;
    starter_held(e) = false;   // xp154 commandEnd() at load: nothing is held yet, so no event
    ign(e, 0);
  }
  starter_press = 0;
  select_last = get(D_switchers_eng_starter_eng_select);
  start_pressed = 0;
  covers_cut_logged = false;
  on_command(C_t154_efb_btn1, efb_remove_all);
}

static void update() {
  const double rt[3] = {fmin2(0.99, get(kRtRed[0]) * 0.6), fmin2(0.99, get(kRtRed[1]) * 0.6),
                        fmin2(0.99, get(kRtRed[2]) * 0.6)};
  double stop[3];
  for (int e = 0; e < 3; e++) stop[e] = b2i(get(kCutoff[e]) > 0.95);
  sim_set("sim/cockpit2/pressurization/actuators/bleed_air_mode", 5);
  double burn[3];
  for (int e = 0; e < 3; e++) burn[e] = sim("sim/flightmodel2/engines/engine_is_burning_fuel", e);

  const double xp_ver = sim("sim/version/xplane_internal_version");
  const bool IS_XP12 = xp_ver >= 120000;
  const bool IS_XP11 = xp_ver >= 111000 && xp_ver < 120000;
  if (IS_XP11) sim_set("sim/cockpit/engine/APU_N1", 100);
  if (IS_XP12) {
    if (get(D_eng_apu_n1) > 50) sim_set("sim/cockpit2/bleedair/actuators/apu_bleed", 1);
    sim_set("sim/cockpit2/bleedair/actuators/isol_valve_left", 1);
    sim_set("sim/cockpit2/bleedair/actuators/isol_valve_right", 1);
    for (int e = 0; e < 3; e++) sim_set("sim/cockpit2/bleedair/actuators/engine_bleed_sov", 1, e);
  }

  starter_press = get(D_start_starter_pressure);
  const double passed = get(D_time_frame_time);
  if (get(D_buttons_eng_starter_start) == 1) start_pressed = start_pressed + passed;
  else start_pressed = 0;

  const double rpm[3] = {rpm_of(0), rpm_of(1), rpm_of(2)};
  const double time_now = sim("sim/time/total_running_time_sec");
  const bool blocked = get(D_anim_engine_caps) == 1;
  if (blocked && (rpm[0] >= 5 || rpm[1] >= 5 || rpm[2] >= 5) && !covers_cut_logged) {
    covers_cut_logged = true;
    log("start cut: engine covers on (engine_caps = %g)", get(D_anim_engine_caps));
  }
  sim_set("sim/aircraft/engine/fuel_intro_time_jet", 999999);

  for (int e = 0; e < 3; e++)
    if ((time_now - eng_start_time[e] > START_SEQ_TIME && rpm[e] < RPM_APD_OFF) || (blocked && rpm[e] >= 5)) {
      ign(e, 0);
      starter_cmd(e, false);
    }

  const double out_temp = sim("sim/weather/temperature_ambient_c");
  const double dens = sim("sim/weather/rho");
  const double corr_temp = out_temp + (760 - dens * 287 * (out_temp + 273) / 133.3) / 40 * 6.2;
  const double temp_coef = -0.0001068 * std::pow(corr_temp, 2) - 0.008125 * corr_temp + 1.346;
  const double press_1 = burn[0] * get(D_bleed_eng_airvalve_1) * interpolate(eng_start_press_t, rpm[0]);
  const double press_2 = burn[1] * get(D_bleed_eng_airvalve_2) * interpolate(eng_start_press_t, rpm[1]);
  const double press_3 = burn[2] * get(D_bleed_eng_airvalve_3) * interpolate(eng_start_press_t, rpm[2]);

  const bool power27L = get(D_elec_bus27_volt_left) > 13;
  const bool power27R = get(D_elec_bus27_volt_right) > 13;
  const double start_mode = get(D_switchers_eng_starter_mode);
  const bool power_sys = get(D_switchers_eng_starter_switch) == 1 && power27L && power27R;
  const bool start_button = start_pressed > 0.3;
  const double eng_select = get(D_switchers_eng_starter_eng_select);
  const bool stop_button = get(D_buttons_eng_starter_stop) > 0.5 || eng_select != select_last;
  select_last = eng_select;
  const double heat = get(D_simc_b2_heating_starter);

  if (power_sys) {
    put(D_start_start_sys_work, 1);
    starter_press = starter_press + (get(D_eng_apu_air_doors) * get(D_eng_apu_n1) * temp_coef * 0.01 +
                                     (press_1 + press_2 + press_3) * temp_coef) * passed;
    const bool fuel_system = (get(D_switchers_fuel_pump_tank1_1) + get(D_switchers_fuel_pump_tank1_2) +
                              get(D_switchers_fuel_pump_tank1_3) + get(D_switchers_fuel_pump_tank1_4) == 4) ||
                             start_mode == 0;
    const bool doors = get(D_anim_cargo_2) == 0 || eng_select != 3;  // engine 3 start blocked with the rear cargo door open
    if (!eng_starting[0] && !eng_starting[1] && !eng_starting[2] && start_button && doors && starter_press > 1.5 &&
        fuel_system) {
      int sel = -1;
      if (eng_select == 1 && power27L && rpm[0] < RPM_APD_OFF) sel = 0;
      else if (eng_select == 2 && power27R && rpm[1] < RPM_APD_OFF) sel = 1;
      else if (eng_select == 3 && power27R && rpm[2] < RPM_APD_OFF) sel = 2;
      if (sel >= 0) {
        failstart[sel] = lrandom(0, 0.999);
        failstart[sel] = failstart[sel] > 1 + fmax2(-20, out_temp) / 20 ? 1 : 0;
        ign(sel, start_mode);
        eng_start_time[sel] = time_now;
        log("start: engine %d sequence begins (mode %g, N2 %.1f, stop lever %.2f)", sel + 1, start_mode, rpm[sel], stop[sel]);
        for (int e = 0; e < 3; e++) {
          eng_starting[e] = e == sel;
          eng_starting_air[e] = false;
        }
      }
    }
  } else {
    put(D_start_start_sys_work, 0);
  }

  const bool pwr[3] = {power27L, power27R, power27R};
  for (int e = 0; e < 3; e++) {
    if (eng_starting[e] && !eng_starting_air[e] && pwr[e]) {
      const double t = time_now - eng_start_time[e];
      if (t > 2 && t <= START_SEQ_TIME) starter_cmd(e, true);
      // 06/12 user (MSFS 2020: motoring, then fuel -> the engine ran down instead of lighting): the sequence ends on N2
      // only for a burning engine; a cranking one is never past ~26 % on the starter (a sim that spins the starter
      // higher must not end the start before the fuel goes in). The 56 s limit stays.
      // and only after it has burned 3 s: ending the sequence in the light-off frame dropped the start fuel feed while a
      // dragged stop lever was still short of fully open -> starved light-off put out again (N2 to 0)
      static double lit_t[3] = {-1, -1, -1};
      if (burn[e] > 0) { if (lit_t[e] < 0) lit_t[e] = time_now; } else lit_t[e] = -1;
      if ((rpm[e] > RPM_APD_OFF && lit_t[e] >= 0 && time_now - lit_t[e] >= 3) || t > START_SEQ_TIME) {
        log("start: engine %d sequence ends after %.0f s (%s), N2 %.1f, burning %g, stop lever %.2f", e + 1, t,
            t > START_SEQ_TIME ? "56 s limit" : "N2 above 34 %", rpm[e], burn[e], stop[e]);
        starter_cmd(e, false);
        if (e < 2) ign(e, 0);   // xp154: engine 3 leaves ignition to the 35 s cut below
        eng_starting[e] = false;
      }
      if (t > 35) ign(e, 0);
      if (rpm[e] >= RPM_FOR_FUEL_IN) put(kFuelIn[e], start_mode * stop[e]);
      if (stop_button && eng_starting[e]) log("start: engine %d sequence stopped (stop button / selector) after %.0f s", e + 1, t);
      if (stop_button) {
        starter_cmd(e, false);
        eng_starting[e] = false;
        ign(e, 0);
        eng_start_time[e] = eng_start_time[e] - 70;
      }
    }
    if (!eng_starting[e] && !eng_starting_air[e] && get(kFlightStart[e]) == 1 && pwr[e]) {
      eng_start_time[e] = time_now;
      eng_starting_air[e] = true;
    }
    if (eng_starting_air[e]) {
      if (time_now - eng_start_time[e] < START_SEQ_TIME && rpm[e] < RPM_APD_OFF + 20) {
        ign(e, 1);
        put(kFuelIn[e], stop[e]);
      } else {
        ign(e, 0);
        eng_starting_air[e] = false;
      }
    }
  }
  for (int e = 0; e < 3; e++)
    if (stop[e] == 0) put(kFuelIn[e], 0);
  // 06/12: the light-off itself (sim/fns.cpp start_light_request): fuel in = fuel start running, N2 >= 16 %, not starved
  // (fuel_engines decided the X-Plane fuel pump failures earlier this frame: stop lever, fire valve, pressure, RT-12)
  for (int e = 0; e < 3; e++) {
    static const char *const kPmp[3] = {"sim/operation/failures/rel_fuepmp0", "sim/operation/failures/rel_fuepmp1", "sim/operation/failures/rel_fuepmp2"};
    const bool starved = sim(kPmp[e]) == 6;
    start_light_request(e, eng_starting[e] && start_mode != 0 && !starved && rpm[e] >= RPM_FOR_FUEL_IN, starved);
  }
  for (int e = 0; e < 3; e++)
    if (!eng_starting[e] && !eng_starting_air[e]) { starter_cmd(e, false); starter_watchdog(e, time_now); }

  starter_press = starter_press - (0.2 * passed) * (starter_press + 1);
  starter_press = starter_press - b2i(eng_starting[0] || eng_starting[1] || eng_starting[2]) * passed * 0.4;
  if (starter_press > 4.8) starter_press = 4.8;
  else if (starter_press < 0) starter_press = 0;
  put(D_start_starter_pressure, starter_press);
  for (int e = 0; e < 3; e++) put(kApd[e], b2i(eng_starting[e]));
  put(D_engines_airstart, b2i(eng_starting_air[0] || eng_starting_air[1] || eng_starting_air[2]));

  // N2 spool model below idle (custom start physics)
  const double tas = sim("sim/flightmodel2/position/true_airspeed");
  const double q = dens * std::pow(tas, 2) / 2;
  const double c_burn = 0.3 * dens / 1.227;
  const double c_starter = 0.15 * dens / 1.227;
  const double min_idle = get(D_engines_flight_idle);
  const double burn_lim = (c_aero * dens * std::pow(min_idle + 4, 2) + c_f) / c_burn;
  const Pt burn_tbl[] = {{0, 0}, {16, 0.01}, {20, 0.5}, {min_idle, burn_lim}, {100, burn_lim}};

  if (get(D_tu154b2_crew_ismaster) == 1)
    for (int e = 0; e < 3; e++) { overtemp[e] = get(kHot[e]); failstart[e] = get(kFail[e]); }

  int act = -1;
  for (int e = 0; e < 3; e++)
    if (eng_starting[e] || (burn[e] > 0 && rpm[e] <= 54.2)) { act = e; break; }
  if (act >= 0) {
    const int e = act;
    put(D_engines_heater_current, 50 * heat * b2i(eng_starting[e]) * sim(IGNITION, e));
    sim_set("sim/cockpit2/engine/actuators/starter_fuel_flow_ratio", interpolate(fuel_table, rpm[e]) - rt[e], e);
    if (failstart[e] == 1 && burn[e] > 0) {
      overtemp[e] = overtemp[e] + passed;
      if (overtemp[e] > 3) overtemp[e] = 3;
    }
    double burnv = interp(burn_tbl, 5, rpm[e]);
    if (e > 0) burnv = fmin2(burnv, burn_lim);   // xp154: engines 2 and 3 clamp to burn_lim, engine 1 does not
    const double a = -c_aero * dens * std::pow(rpm[e], 2) + c_q * q - c_f +
                     c_burn * (1 - fmin2(1, overtemp[e]) * 0.5) * burnv * burn[e] * (1 - rt[e]) * (1 - failstart[e]) +
                     c_starter * interpolate(strt_tbl, rpm[e]) * sim("sim/flightmodel2/engines/starter_is_running", e);
    if (e > 0) {   // xp154: only engines 2 and 3 cool down here
      overtemp[e] = overtemp[e] - passed / 20;
      if (overtemp[e] < 0) overtemp[e] = 0;
    }
    // 06/12 user (MSFS: N1/N2 "back to 0" at fuel-in, later "jumped up to operational power"): in X-Plane this write
    // moves the real engine, so the model stays on it. In MSFS the write only lasts the frame and MSFS keeps its own
    // N2: the model integrated on its own (stale from an earlier start) and the gauges showed it until the start ended.
    // Each frame now steps from the N2 MSFS holds.
    start_rpm[e] = rpm[e] + a / M_rot * passed;
    sim_set("sim/flightmodel/engine/ENGN_N2_", start_rpm[e], e);
    for (int o = 0; o < 3; o++)
      if (o != e) start_rpm[o] = rpm[o];
    if (heat > 0) failstart[e] = 0;
  } else {
    put(D_engines_heater_current, 0);
    for (int e = 0; e < 3; e++) {
      sim_set("sim/cockpit2/engine/actuators/starter_fuel_flow_ratio", 1 - rt[e], e);
      start_rpm[e] = rpm[e];
    }
  }

  if (get(D_tu154b2_crew_ismaster) != 1) {
    for (int e = 0; e < 3; e++) {
      overtemp[e] = overtemp[e] - passed * rpm[e] / 200;
      if (overtemp[e] < 0) overtemp[e] = 0;
      put(kHot[e], overtemp[e]);
    }
    for (int e = 0; e < 3; e++) put(kFail[e], failstart[e]);
  }
}

}}  // namespace t154::start_logic

T154_SYSTEM(start_logic, 192, ::t154::start_logic::init, ::t154::start_logic::update)
