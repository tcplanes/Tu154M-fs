// Tu-154M native: port of xp154 Custom Module/engines_system/vibration_logic.lua (engine vibration from RPM, engine
// failure, fire, chips, low oil pressure, compressor stall; > 90 sets the X-Plane engine failure). Component 4 of
// engines_system (order 154).
#include "eng_util.h"

namespace t154 { namespace vibration_logic {
using namespace eu;

static const Pt vibr_RPM_tbl[] = {{-100000, 0.0}, {0, 0}, {30, 15}, {70, 18}, {100, 25}, {110, 45}, {1000000, 100}};
static double fire_counter[3], chip_counter[3], oil_counter[3], stall_counter[3], stall_next[3], stall_vibr[3];
static bool stall_set[3];

static const char *const kEngFai[3] = {"sim/operation/failures/rel_engfai0", "sim/operation/failures/rel_engfai1",
                                       "sim/operation/failures/rel_engfai2"};
static const char *const kEngFir[3] = {"sim/operation/failures/rel_engfir0", "sim/operation/failures/rel_engfir1",
                                       "sim/operation/failures/rel_engfir2"};
static const char *const kComsta[3] = {"sim/operation/failures/rel_comsta0", "sim/operation/failures/rel_comsta1",
                                       "sim/operation/failures/rel_comsta2"};

static void init() {
  for (int e = 0; e < 3; e++) {
    fire_counter[e] = chip_counter[e] = oil_counter[e] = stall_counter[e] = 0;
    stall_next[e] = 1;
    stall_set[e] = false;
    stall_vibr[e] = 0;
  }
}

static void update() {
  const double passed = get(D_time_frame_time);
  double vibro[3], rpm[3], rud[3];
  for (int e = 0; e < 3; e++) {
    rpm[e] = sim("sim/flightmodel/engine/ENGN_N2_", e);
    rud[e] = sim("sim/flightmodel/engine/ENGN_thro_use", e);
  }
  for (int e = 0; e < 3; e++) {
    const double fail = sim(kEngFai[e]) == 6 ? 1 : 0;
    vibro[e] = interpolate(vibr_RPM_tbl, rpm[e]);
    vibro[e] = vibro[e] + fail * rpm[e] / 5;
  }
  for (int e = 0; e < 3; e++) {
    const double fire = sim(kEngFir[e]);
    if (fire == 6 && fire_counter[e] <= 100)
      fire_counter[e] = fire_counter[e] + passed * 0.8 * rpm[e] * (rud[e] + 0.5) / 100;
    else if (fire < 6 && fire_counter[e] >= 0)
      fire_counter[e] = fire_counter[e] - passed * 2;
  }
  for (int e = 0; e < 3; e++)
    if (sim("sim/cockpit/warnings/annunciators/chip_detected", e) == 1 && chip_counter[e] <= 100)
      chip_counter[e] = chip_counter[e] + 1 * passed * rpm[e] * (rud[e] + 0.5) / 100;
  for (int e = 0; e < 3; e++) {
    const double op = sim("sim/flightmodel/engine/ENGN_oil_press_psi", e);
    if (op < 10 && oil_counter[e] <= 100 && rpm[e] > 30)
      oil_counter[e] = oil_counter[e] + passed * 1.5 * rpm[e] * rud[e] / 100;
    else if (op >= 10 && oil_counter[e] >= 0)
      oil_counter[e] = oil_counter[e] - passed * 4;
  }
  for (int e = 0; e < 3; e++) stall_counter[e] = stall_counter[e] + passed;
  for (int e = 0; e < 3; e++) {
    const double cs = sim(kComsta[e]);
    if (cs == 6 && stall_counter[e] > stall_next[e] && rpm[e] > 10) {
      if (!stall_set[e]) {
        stall_vibr[e] = lrandom() * 70;
        stall_set[e] = true;
      }
      if (stall_counter[e] > stall_next[e] + 0.3) {
        stall_counter[e] = 0;
        stall_next[e] = lrandom() * 1;
        stall_set[e] = false;
      }
    } else if (cs == 6 && stall_counter[e] <= stall_next[e]) {
      stall_vibr[e] = 0;
    } else if (cs < 6) {
      stall_vibr[e] = 0;
      stall_counter[e] = 0;
      stall_set[e] = false;
    }
  }
  for (int e = 0; e < 3; e++) {
    vibro[e] = vibro[e] + (fire_counter[e] + chip_counter[e] + oil_counter[e]) * rpm[e] / 100 + stall_vibr[e];
    if (vibro[e] > 100) vibro[e] = 100;
    if (vibro[e] > 90) sim_set(kEngFai[e], 6);
  }
  if (get(D_tu154b2_crew_ismaster) != 1) {
    put(D_eng_vibration_1, vibro[0]);
    put(D_eng_vibration_2, vibro[1]);
    put(D_eng_vibration_3, vibro[2]);
  }
}

}}  // namespace t154::vibration_logic

T154_SYSTEM(vibration_logic, 154, ::t154::vibration_logic::init, ::t154::vibration_logic::update)
