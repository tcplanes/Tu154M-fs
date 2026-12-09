#include "../../core/t154.h"
#include "../../core/core_int.h"
#include <cstdio>

namespace t154 {
namespace misc {
namespace walkaround {

enum Kind { TOGGLE_D, DOOR };
struct Item { const char *lvar; Kind kind; D d; int slider; int lv; };
static Item I[] = {
  {"T154G_refuel", TOGGLE_D, D_simc_t154gnd_refuel_panel_cap, -1},
  {"T154G_oil", TOGGLE_D, D_simc_gauges_eng_oil_qty_cap, -1},
  {"T154G_cargo1", DOOR, D(0), 2}, {"T154G_cargo2", DOOR, D(0), 3},
  {"T154G_door1", DOOR, D(0), 4}, {"T154G_door2", DOOR, D(0), 5}, {"T154G_door3", DOOR, D(0), 6},
};

static void slider_set(int i, double v) {
  char c[112]; snprintf(c, sizeof c, "%d (>L:T154W_sim_cockpit2_switches_custom_slider_on_%d, number)", v != 0 ? 1 : 0, i);
  plat::calc(c);
  sim_set("sim/cockpit2/switches/custom_slider_on", v != 0 ? 1 : 0, i);
}

static char g_poll[1024], g_clear[64];
static void init() {
  for (Item &it : I) { it.lv = lvar_id(it.lvar); lvar_set(it.lv, 0); }
  int n = 0, k = 0;
  for (Item &it : I) {
    n += snprintf(g_poll + n, sizeof g_poll - n, "(L:1:%s, number) 0.5 > %d * %s", it.lvar, 1 << k, k ? "+ " : "");
    char c[96]; snprintf(c, sizeof c, "0 (>L:1:%s, number)", it.lvar); plat::calc(c);
    k++;
  }
}

static void update() {
  const int scoped = (int)plat::calc_num(g_poll);
  int k = -1;
  for (Item &it : I) {
    k++;
    const bool hit_l1 = (scoped >> k) & 1;
    if (!hit_l1 && lvar_get(it.lv) < 0.5) continue;
    lvar_set(it.lv, 0);
    if (hit_l1) { snprintf(g_clear, sizeof g_clear, "0 (>L:1:%s, number)", it.lvar); plat::calc(g_clear); }
    if (it.kind == TOGGLE_D) set(it.d, get(it.d) > 0.5 ? 0 : 1);
    else slider_set(it.slider, sim("sim/cockpit2/switches/custom_slider_on", it.slider) > 0.5 ? 0 : 1);
    log("walkaround: %s", it.lvar);
  }
}

}
}
}

static void walkaround_init() { t154::misc::walkaround::init(); }
static void walkaround_update() { t154::misc::walkaround::update(); }
T154_SYSTEM(walkaround, 105, walkaround_init, walkaround_update)
