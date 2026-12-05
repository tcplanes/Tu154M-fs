// Tu-154M native: port of xp154 Custom Module/engines_system/eng_fails.lua (random engine failures, compressor stall,
// oil consumption / leaks, engine runtime, fire extinguisher shuts the engine down). Component 5 of engines_system
// (order 155). Random draws use the Lua 5.1 math.random order of xp154 (eu::lrandom).
#include "eng_util.h"

namespace t154 { namespace eng_fails {
using namespace eu;

static const Pt engnRuntimeCoef[] = {{-1000, 0}, {0, 0.5}, {30, 1}, {90, 1}, {100, 2}, {1000, 10}};
static double oilLeak[3], minusTimer[3], fail_counter, stall_counter, check_time, stall_time, engToCounter[3], ext_prev[3];

#define F(n) "sim/operation/failures/" n
static const char *const kOilPmp[3] = {F("rel_oilpmp0"), F("rel_oilpmp1"), F("rel_oilpmp2")};
static const char *const kEngFai[3] = {F("rel_engfai0"), F("rel_engfai1"), F("rel_engfai2")};
static const char *const kEngFir[3] = {F("rel_engfir0"), F("rel_engfir1"), F("rel_engfir2")};
static const char *const kEngFla[3] = {F("rel_engfla0"), F("rel_engfla1"), F("rel_engfla2")};
static const char *const kComsta[3] = {F("rel_comsta0"), F("rel_comsta1"), F("rel_comsta2")};
static const char *const kEngLo[3] = {F("rel_eng_lo0"), F("rel_eng_lo1"), F("rel_eng_lo2")};
static const char *const kStartr[3] = {F("rel_startr0"), F("rel_startr1"), F("rel_startr2")};
static const char *const kIgnitr[3] = {F("rel_ignitr0"), F("rel_ignitr1"), F("rel_ignitr2")};
static const char *const kFuelfl[3] = {F("rel_fuelfl0"), F("rel_fuelfl1"), F("rel_fuelfl2")};
static const char *const kRevers0 = F("rel_revers0");
static const char *const kRevers2 = F("rel_revers2");
#undef F
static const D kOilQty[3] = {D_failures_engn_oil_qty_1, D_failures_engn_oil_qty_2, D_failures_engn_oil_qty_3};
static const D kOilLeak[3] = {D_failures_engn_oil_leak_1, D_failures_engn_oil_leak_2, D_failures_engn_oil_leak_3};
static const D kFlowm[3] = {D_failures_fuel_flowmeter_1_fail, D_failures_fuel_flowmeter_2_fail, D_failures_fuel_flowmeter_3_fail};
static const D kRuntime[3] = {D_failures_engine_runtime_1, D_failures_engine_runtime_2, D_failures_engine_runtime_3};
static const D kFuelPmp[3] = {D_failures_eng_fuel_pmp_fail_1, D_failures_eng_fuel_pmp_fail_2, D_failures_eng_fuel_pmp_fail_3};
static const D kKppFail[3] = {D_failures_kpp_1_fail, D_failures_kpp_2_fail, D_failures_kpp_3_fail};
static const D kStpFail[3] = {D_failures_stp_fail_1, D_failures_stp_fail_2, D_failures_stp_fail_3};
static const D kRpmHi[3] = {D_gauges_engine_rpm_high_1, D_gauges_engine_rpm_high_2, D_gauges_engine_rpm_high_3};
static const D kBrg[3] = {D_gauges_eng_brg_temp_1, D_gauges_eng_brg_temp_2, D_gauges_eng_brg_temp_3};
static const D kExt[3] = {D_fire_eng1_ext_used, D_fire_eng2_ext_used, D_fire_eng3_ext_used};

static double burning(int e) { return sim("sim/flightmodel2/engines/engine_is_burning_fuel", e); }
// xp154: if get(x) ~= v then set(x, bool2int(math.random() < p) * v) end
static void rnd_sim(const char *x, double v, double p) { if (sim(x) != v) sim_set(x, b2i(lrandom() < p) * v); }
static void rnd_d(D x, double v, double p) { if (get(x) != v) put(x, b2i(lrandom() < p) * v); }

static void stall_check() {
  stall_counter = stall_counter + get(D_time_frame_time);
  if (stall_counter > stall_time) {
    stall_counter = 0;
    stall_time = lrandom();
    double aoa = sim("sim/flightmodel2/misc/AoA_angle_degrees") - 2;
    double AOA_coef = 0;
    if (aoa > -80 && aoa < 80) {
      aoa = fmax2(0, (std::fabs(aoa) - 10));
      AOA_coef = std::tan(aoa * M_PI / 180) / 5.671;
    } else {
      AOA_coef = 1;
    }
    const double msl = sim("sim/flightmodel/position/elevation") * 3.28083;
    const double altitude_ft = msl + (get(D_gauges_alt_vbe_press_left) * 0.0295300586467 -
                                      sim("sim/weather/barometer_sealevel_inhg")) * 1000;
    const double alt_mtr = altitude_ft * 0.3048;
    const double ALT_coef = fmax2(0, alt_mtr - 8000) / 10000;
    double RPM_coef[3];
    for (int e = 0; e < 3; e++) RPM_coef[e] = fmax2(0, get(kRpmHi[e]) * 0.01 - 0.7) * 3;
    for (int e = 0; e < 3; e++) rnd_sim(kComsta[e], 6, 1 * AOA_coef * ALT_coef * RPM_coef[e]);
    for (int e = 0; e < 3; e++)
      if (burning(e) == 0) sim_set(kComsta[e], 0);
  }
}

static void init() {
  for (int e = 0; e < 3; e++) put(kOilQty[e], lrandom() + 29);
  for (int e = 0; e < 3; e++) put(kRuntime[e], lrandom(280, 320) * 3600);
  for (int e = 0; e < 3; e++) oilLeak[e] = lrandom(20, 100);
  for (int e = 0; e < 3; e++) { minusTimer[e] = 0; engToCounter[e] = 0; ext_prev[e] = 0; }
  fail_counter = 0;
  stall_counter = 0;
  check_time = lrandom(15, 30);
  stall_time = lrandom();
}

static void update() {
  const double passed = get(D_time_frame_time);
  if (get(D_tu154b2_crew_ismaster) == 1) return;
  double fire_used[3];
  bool new_ext[3];
  for (int e = 0; e < 3; e++) fire_used[e] = get(kExt[e]);
  for (int e = 0; e < 3; e++) new_ext[e] = fire_used[e] > 0 && ext_prev[e] == 0;
  for (int e = 0; e < 3; e++) ext_prev[e] = fire_used[e];
  double FAIL = get(D_failures_failures_enabled);
  FAIL = FAIL * 0.05 * std::pow(4, FAIL * 0.5);

  if (FAIL > 0) {
    stall_check();
    fail_counter = fail_counter + passed;
    if (fail_counter > check_time) {
      fail_counter = 0;
      check_time = lrandom(15, 30);
      const double p = 0.00001 * FAIL * 0.3;
      for (int e = 0; e < 3; e++) rnd_d(kOilLeak[e], 1, p);
      for (int e = 0; e < 3; e++) rnd_sim(kOilPmp[e], 6, p);
      for (int e = 0; e < 3; e++) rnd_d(kFlowm[e], 1, p);
      for (int e = 0; e < 3; e++) rnd_sim(kEngFai[e], 6, p + b2i(engToCounter[e] > 300) * 0.0001);
      for (int e = 0; e < 3; e++) {
        if (burning(e) == 1) {
          if (sim(kEngFir[e]) != 6) {
            const double a = b2i(lrandom() < p) * 6;
            const double b = b2i(lrandom(270, 350) < get(kBrg[e])) * 6;
            sim_set(kEngFir[e], fmax2(a, b));
          }
          if (sim(kEngFir[e]) != 6 && sim("sim/cockpit2/engine/indicators/EGT_deg_C", e) > 600)
            sim_set(kEngFir[e], b2i(lrandom() < 0.001 * FAIL * 0.3) * 6);
        }
      }
      for (int e = 0; e < 3; e++) rnd_d(kFuelPmp[e], 1, p);
      for (int e = 0; e < 3; e++) rnd_sim(kEngLo[e], 6, p);
      for (int e = 0; e < 3; e++) rnd_sim(kStartr[e], 6, p);
      for (int e = 0; e < 3; e++) rnd_sim(kIgnitr[e], 6, p);
      rnd_sim(kRevers0, 6, p);
      rnd_sim(kRevers2, 6, p);
      for (int e = 0; e < 3; e++) rnd_d(kKppFail[e], 1, p);
      for (int e = 0; e < 3; e++) rnd_d(kStpFail[e], 1, p);
    }
    for (int e = 0; e < 3; e++)
      if (new_ext[e]) sim_set(kEngFai[e], 6);
    for (int e = 0; e < 3; e++) put(kOilQty[e], fmax2(0, get(kOilQty[e]) - get(kRpmHi[e]) * 0.01 * passed / 3600));
    for (int e = 0; e < 3; e++) put(kOilQty[e], get(kOilQty[e]) - get(kOilLeak[e]) * passed / 3600 * oilLeak[e]);
    for (int e = 0; e < 3; e++)
      if (get(kOilQty[e]) < 4 && get(kRpmHi[e]) > 20) sim_set(kOilPmp[e], 6);
    for (int e = 0; e < 3; e++) sim_set("sim/flightmodel/engine/ENGN_oil_quan", fmax2(0, (get(kOilQty[e]) - 4) / 23), e);
    for (int e = 0; e < 3; e++) minusTimer[e] = minusTimer[e] + interpolate(engnRuntimeCoef, get(kRpmHi[e])) * passed;
    for (int e = 0; e < 3; e++)
      if (minusTimer[e] >= 1) {
        minusTimer[e] = 0;
        put(kRuntime[e], fmax2(0, get(kRuntime[e]) - 1));
      }
    for (int e = 0; e < 3; e++) {
      if (get(kRpmHi[e]) > 95 || get(kOilQty[e]) < 4) engToCounter[e] = engToCounter[e] + passed;
      else engToCounter[e] = engToCounter[e] - passed;
      if (engToCounter[e] < 0) engToCounter[e] = 0;
    }
    for (int e = 0; e < 3; e++) sim_set(kFuelfl[e], sim(kEngLo[e]));
    for (int e = 0; e < 3; e++)
      if (sim(kEngFir[e]) == 6) sim_set(kEngFla[e], 6);
  } else {
    fail_counter = 0;
    for (int e = 0; e < 3; e++) put(kOilLeak[e], 0);
    for (int e = 0; e < 3; e++) sim_set(kOilPmp[e], 0);
    for (int e = 0; e < 3; e++) put(kFlowm[e], 0);
    for (int e = 0; e < 3; e++) {
      if (fire_used[e] > 0) {
        if (new_ext[e]) sim_set(kEngFai[e], 6);
      } else {
        sim_set(kEngFai[e], 0);
      }
    }
    for (int e = 0; e < 3; e++) sim_set(kEngFir[e], 0);
    for (int e = 0; e < 3; e++) sim_set(kEngFla[e], 0);
    for (int e = 0; e < 3; e++) put(kKppFail[e], 0);
    for (int e = 0; e < 3; e++) put(kStpFail[e], 0);
    stall_check();
    for (int e = 0; e < 3; e++) put(kFuelPmp[e], 0);
    for (int e = 0; e < 3; e++) sim_set(kEngLo[e], 0);
    for (int e = 0; e < 3; e++) sim_set(kStartr[e], 0);
    for (int e = 0; e < 3; e++) sim_set(kIgnitr[e], 0);
    sim_set(kRevers0, 0);
    sim_set(kRevers2, 0);
    for (int e = 0; e < 3; e++) put(kOilQty[e], 29.5);
    for (int e = 0; e < 3; e++) sim_set("sim/flightmodel/engine/ENGN_oil_quan", 0.85, e);
    for (int e = 0; e < 3; e++) put(kRuntime[e], 300 * 3600);
  }
}

}}  // namespace t154::eng_fails

T154_SYSTEM(eng_fails, 155, ::t154::eng_fails::init, ::t154::eng_fails::update)
