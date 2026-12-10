#include "../engines/eng_util.h"

namespace t154 { namespace fuel_engines {
using namespace eu;

static const char *const kMix = "sim/cockpit2/engine/actuators/mixture_ratio";
static const D kCut[3] = {D_controlls_fuel_cutoff_1, D_controlls_fuel_cutoff_2, D_controlls_fuel_cutoff_3};
static const D kFireSw[3] = {D_switchers_fuel_fire_valve_1, D_switchers_fuel_fire_valve_2, D_switchers_fuel_fire_valve_3};
static const D kPress[3] = {D_fuel_eng_fuel_press_1, D_fuel_eng_fuel_press_2, D_fuel_eng_fuel_press_3};
static const D kVlv[3] = {D_fuel_fire_vlv_open_1, D_fuel_fire_vlv_open_2, D_fuel_fire_vlv_open_3};
static const D kFill[3] = {D_fuel_line_1_filled, D_fuel_line_2_filled, D_fuel_line_3_filled};
static const D kRtStop[3] = {D_SC_engine_rt_stop1, D_SC_engine_rt_stop2, D_SC_engine_rt_stop3};
static const D kPmpFail[3] = {D_failures_eng_fuel_pmp_fail_1, D_failures_eng_fuel_pmp_fail_2, D_failures_eng_fuel_pmp_fail_3};
static const D kFuelIn[3] = {D_start_fuel_in_1, D_start_fuel_in_2, D_start_fuel_in_3};
static const char *const kFuePmp[3] = {"sim/operation/failures/rel_fuepmp0", "sim/operation/failures/rel_fuepmp1",
                                       "sim/operation/failures/rel_fuepmp2"};
static const char *const kEleFuePmp[3] = {"sim/operation/failures/rel_ele_fuepmp0", "sim/operation/failures/rel_ele_fuepmp1",
                                          "sim/operation/failures/rel_ele_fuepmp2"};
static const char *const kFuelfl[3] = {"sim/operation/failures/rel_fuelfl0", "sim/operation/failures/rel_fuelfl1",
                                       "sim/operation/failures/rel_fuelfl2"};
static double valve[3], press_count[3];

void snap() {
  for (int e = 0; e < 3; e++) {
    valve[e] = get(kFireSw[e]) != 0 ? 1 : 0; press_count[e] = valve[e];
    put(kVlv[e], valve[e]); put(kFill[e], 1);
  }
}
static void init() {
  for (int e = 0; e < 3; e++) { valve[e] = 0.7; press_count[e] = 1; }
}

static void update() {
  const double passed = get(D_time_frame_time);
  double mix[3], press[3], filled[3];
  for (int e = 0; e < 3; e++) mix[e] = sim(kMix, e);
  for (int e = 0; e < 3; e++) put(kCut[e], mix[e]);
  for (int e = 0; e < 3; e++) valve[e] = fmax2(0, fmin2(1, valve[e] + (get(kFireSw[e]) * 2 - 1) * passed * 0.5));
  for (int e = 0; e < 3; e++) { press[e] = get(kPress[e]); filled[e] = get(kFill[e]); }
  if (get(D_fuel_pump_tank1_1_work) + get(D_fuel_pump_tank1_2_work) + get(D_fuel_pump_tank1_3_work) + get(D_fuel_pump_tank1_4_work) > 0) {
    for (int e = 0; e < 3; e++) {
      if (filled[e] < 1) filled[e] = filled[e] + passed / 2;
      if (valve[e] > 0.7) {
        press_count[e] = press_count[e] + passed * 0.2;
        if (press_count[e] > 1) { press_count[e] = 1; press[e] = 1; }
      } else {
        press_count[e] = 0;
        press[e] = 0;
      }
    }
  } else {
    for (int e = 0; e < 3; e++) { press[e] = 0; press_count[e] = 0; }
  }
  const double MSL = sim("sim/flightmodel2/position/pressure_altitude") * 0.3048;
  if (get(D_tu154b2_crew_ismaster) != 1) {
    static const D kApdW[3] = {D_start_apd_working_1, D_start_apd_working_2, D_start_apd_working_3};
    const bool fuel_mode = get(D_switchers_eng_starter_mode) != 0;
    for (int e = 0; e < 3; e++) {
      const bool starting = get(kApdW[e]) == 1 && fuel_mode;
      const bool fuel_in = get(kFuelIn[e]) != 0 || (starting && mix[e] > 0.05);
      const bool starve = mix[e] < (starting ? 0.05 : 0.6) || valve[e] < 0.5 || !fuel_in ||
                          (press[e] == 0 && (get(kPmpFail[e]) == 1 || MSL > 9500)) || get(kRtStop[e]) == 1;
      sim_set(kFuePmp[e], starve ? 6 : 0);
      sim_set(kEleFuePmp[e], starve ? 6 : 0);
    }
    for (int e = 0; e < 3; e++) sim_set(kFuelfl[e], 6 * b2i(press[e] == 0 && MSL > 7000));
    for (int e = 0; e < 3; e++) put(kPress[e], press[e]);
    for (int e = 0; e < 3; e++) put(kVlv[e], valve[e]);
    for (int e = 0; e < 3; e++) put(kFill[e], filled[e]);
  }
}

}}

T154_SYSTEM(fuel_engines, 164, ::t154::fuel_engines::init, ::t154::fuel_engines::update)
