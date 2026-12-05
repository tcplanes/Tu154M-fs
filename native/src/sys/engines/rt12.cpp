// Tu-154M native: port of xp154 Custom Module/engines_system/rt12.lua (RT-12 EGT limiter: fuel reduction / stop).
// Component 6 of engines_system (order 156). xp154 runs with RT12_REFERENCE = true (TU-154M-CE reference: limiter
// outputs always 0); the original limiter law is kept below behind the same flag.
#include "eng_util.h"

namespace t154 { namespace rt12 {
using namespace eu;

static const bool RT12_REFERENCE = true;
static double stop_eng[3], red_eng[3];

static const D kOff[3] = {D_simc_b2_rt12_1_dis, D_simc_b2_rt12_2_dis, D_simc_b2_rt12_3_dis};
static const D kEgt[3] = {D_lights_engines_egt_nk8_1, D_lights_engines_egt_nk8_2, D_lights_engines_egt_nk8_3};
static const D kStop[3] = {D_controlls_fuel_cutoff_1, D_controlls_fuel_cutoff_2, D_controlls_fuel_cutoff_3};
static const D kTest[3] = {D_simc_b2_stp_test_1, D_simc_b2_stp_test_2, D_simc_b2_stp_test_3};
static const D kKpp[3] = {D_engine_kpp1, D_engine_kpp2, D_engine_kpp3};
static const D kFlow[3] = {D_engines_FuelFlow_1, D_engines_FuelFlow_2, D_engines_FuelFlow_3};

static void limiter(int e, bool start, bool rev, double passed) {
  if (get(kOff[e]) == 0) {
    const double alt = sim("sim/flightmodel2/position/pressure_altitude");
    if (rev || start || alt > 16500) {   // engine 2 has no reverser (rev = false)
      const double temp = get(kEgt[e]), test = get(kTest[e]), s = b2i(start);
      const double rpm = sim("sim/flightmodel/engine/ENGN_N2_", e);
      if ((temp > (650 - s * 110) && temp < (710 - s * 110)) || test == 1) {
        const double ff = get(kFlow[e]);
        double k;
        if (e == 0) k = 1 - b2i(ff < 820);
        else if (e == 1) k = b2i(ff > 820);
        else k = 1 - b2i(ff < 820 || (rev && rpm < 63.5));
        red_eng[e] = red_eng[e] + passed * 0.015 * k;
      } else if (temp < (640 - s * 110) && test != 1 && red_eng[e] > 0) {
        red_eng[e] = red_eng[e] - passed * 0.015 * (5 - 4 * b2i(rpm > 55));
        if (red_eng[e] < 0) red_eng[e] = 0;
      } else if (temp > (710 - s * 110) || test == -1) {
        red_eng[e] = 0;
        stop_eng[e] = 1;
        if (start) starter_cmd(e, false);
      }
    }
    if (get(kStop[e]) < 0.1) {
      red_eng[e] = 0;
      stop_eng[e] = 0;
    }
  } else if (get(kOff[e]) == 1) {
    red_eng[e] = 0;
    stop_eng[e] = 0;
  }
}

static void init() {
  for (int e = 0; e < 3; e++) stop_eng[e] = red_eng[e] = 0;
}

static void update() {
  const bool power = get(D_elec_bus27_volt_left) > 20;
  const bool ground = sim("sim/flightmodel2/gear/tire_vertical_deflection_mtr", 1) > 0.05;
  const double passed = get(D_time_frame_time);
  if (RT12_REFERENCE)
    for (int e = 0; e < 3; e++) stop_eng[e] = red_eng[e] = 0;
  if (power && !RT12_REFERENCE) {
    const bool revL = sim("sim/flightmodel2/engines/thrust_reverser_deploy_ratio", 0) > 0.1;
    const bool revR = sim("sim/flightmodel2/engines/thrust_reverser_deploy_ratio", 2) > 0.1;
    for (int e = 0; e < 3; e++) limiter(e, get(kKpp[e]) > 0 && ground, e == 0 ? revL : (e == 2 ? revR : false), passed);
  }
  if (get(D_startup_rt12_hold) == 1)
    for (int e = 0; e < 3; e++) stop_eng[e] = red_eng[e] = 0;
  if (get(D_tu154b2_crew_ismaster) != 1) {
    put(D_SC_engine_rt_stop1, stop_eng[0]);
    put(D_SC_engine_rt_red1, red_eng[0]);
    put(D_SC_engine_rt_stop2, stop_eng[1]);
    put(D_SC_engine_rt_red2, red_eng[1]);
    put(D_SC_engine_rt_stop3, stop_eng[2]);
    put(D_SC_engine_rt_red3, red_eng[2]);
  }
}

}}  // namespace t154::rt12

T154_SYSTEM(rt12, 156, ::t154::rt12::init, ::t154::rt12::update)
