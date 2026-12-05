// Tu-154M native: port of xp154 Custom Module/engines_system/eng_panel_m.lua (M-donor engineer panel glue: EGT gauge /
// vibration power always on, the single UT test button drives the three EGT test buttons). Component 8 of
// engines_system (order 158). Its two createGlobalPropertyi caps (airbleed/*_cap_eng) are ids in the generated table.
#include "eng_util.h"

namespace t154 { namespace eng_panel_m {
using namespace eu;

static const D always_on[6] = {D_simc_gauges_eng_eng1_temp_ctrl, D_simc_gauges_eng_eng2_temp_ctrl,
                               D_simc_gauges_eng_eng3_temp_ctrl, D_simc_gauges_eng_vibro_pwr1,
                               D_simc_gauges_eng_vibro_pwr2,      D_simc_gauges_eng_vibro_pwr3};
static double control_ut_last;

static void init() { control_ut_last = -1; }

static void update() {
  for (D p : always_on)
    if (get(p) != 1) put(p, 1);
  const double ut = get(D_buttons_eng_control_ut);
  if (ut != control_ut_last) {
    put(D_simc_gauges_eng_egt_1_test, ut);
    put(D_simc_gauges_eng_egt_2_test, ut);
    put(D_simc_gauges_eng_egt_3_test, ut);
    control_ut_last = ut;
  }
}

}}  // namespace t154::eng_panel_m

T154_SYSTEM(eng_panel_m, 158, ::t154::eng_panel_m::init, ::t154::eng_panel_m::update)
