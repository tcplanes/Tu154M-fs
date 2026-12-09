#include "../../core/t154.h"
#include <cmath>

namespace t154 {
namespace misc {
namespace knob_hold {

struct Knob { const char *flag, *var, *up, *dn; int lf, lv, lu, ld; double t0, next; bool held, rep; };
static Knob K[] = {
  {"T154R_gauges_compas_pkp_obs_knob_L", "T154_gauges_compas_pkp_obs_knob_L"},
  {"T154R_gauges_compas_pkp_obs_knob_R", "T154_gauges_compas_pkp_obs_knob_R"},
  {"T154R_gauges_compas_pkp_helper_course_L", "T154_gauges_compas_pkp_helper_course_L"},
  {"T154R_gauges_compas_pkp_helper_course_R", "T154_gauges_compas_pkp_helper_course_R"},
  {"T154R_sim_custom_b2_ushdb_crs", "T154X_sim_custom_b2_ushdb_crs"},
  {"T154R_sim_radios_obs1", nullptr, "T154C_sim_radios_obs1_up", "T154C_sim_radios_obs1_down"},
  {"T154R_sim_radios_obs2", nullptr, "T154C_sim_radios_obs2_up", "T154C_sim_radios_obs2_down"},
};
static int s_arm = -1, s_mv = -1;

static void init() {
  for (Knob &k : K) {
    k.lf = lvar_id(k.flag); k.lv = k.var ? lvar_id(k.var) : -1;
    k.lu = k.up ? lvar_id(k.up) : -1; k.ld = k.dn ? lvar_id(k.dn) : -1;
    k.held = k.rep = false; k.t0 = k.next = 0;
  }
  s_arm = lvar_id("T154_cw_arm"); s_mv = lvar_id("T154_cw_mv");
}

static void update() {
  const double t = run_time();
  for (Knob &k : K) {
    const double f = lvar_get(k.lf);
    const bool h = f > 0.5 || f < -0.5;
    if (h && !k.held) { k.t0 = t; k.next = t + 0.45; k.rep = false; }
    k.held = h;
    if (!h || t < k.next) continue;
    const double age = t - k.t0;
    if (age > 30) { lvar_set(k.lf, 0); k.held = false; continue; }
    const double dir = f > 0 ? 1 : -1;
    if (k.lv >= 0) {
      if (lvar_get(s_mv) > 0.01) continue;
      if (!k.rep) { lvar_set(s_arm, 0); k.rep = true; }
      double v = std::floor(lvar_get(k.lv) + 0.5) + dir * (age > 3 ? 5 : 1);
      v = std::fmod(v, 360.0); if (v < 0) v += 360;
      lvar_set(k.lv, v);
      k.next = t + (age > 3 ? 0.05 : age > 1.5 ? 0.04 : 0.12);
    } else {
      const int c = dir > 0 ? k.lu : k.ld;
      lvar_set(c, lvar_get(c) + 1);
      k.next = t + (age > 1.5 ? 0.04 : 0.12);
    }
  }
}

}
}
}

static void knob_hold_init() { t154::misc::knob_hold::init(); }
static void knob_hold_update() { t154::misc::knob_hold::update(); }
T154_SYSTEM(knob_hold, 986, knob_hold_init, knob_hold_update)
