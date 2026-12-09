#include "../../core/t154.h"
#include "../../core/core_int.h"
#include "covers.h"
#include <cstdio>

namespace t154 {
namespace covers {

struct Item { const char *key; int g; const char *ru, *en, *pl; int lv_st, lv_click; double st, wr; };
static Item I[] = {
  {"chock_l", G_CHOCKS, "Колодки, левая стойка", "Chocks, left gear", "Kliny, lewa goleń"},
  {"chock_r", G_CHOCKS, "Колодки, правая стойка", "Chocks, right gear", "Kliny, prawa goleń"},
  {"eng1", G_ENGINES, "Двигатель 1", "Engine 1", "Silnik 1"},
  {"eng2", G_ENGINES, "Двигатель 2", "Engine 2", "Silnik 2"},
  {"eng3", G_ENGINES, "Двигатель 3", "Engine 3", "Silnik 3"},
  {"s01", G_SENSORS, "Л1 нос, верх", "L1 nose, upper", "L1 nos, górna"},
  {"s02", G_SENSORS, "Л2 нос", "L2 nose", "L2 nos"},
  {"s03", G_SENSORS, "Л3 нос, низ", "L3 nose, lower", "L3 nos, dolna"},
  {"s07", G_SENSORS, "Л4 передняя часть", "L4 forward", "L4 przód"},
  {"s10", G_SENSORS, "Л5 центроплан", "L5 centre", "L5 środek"},
  {"s04", G_SENSORS, "П1 нос", "R1 nose", "P1 nos"},
  {"s05", G_SENSORS, "П2 нос, низ", "R2 nose, lower", "P2 nos, dolna"},
  {"s06", G_SENSORS, "П3 передняя часть", "R3 forward", "P3 przód"},
  {"s08", G_SENSORS, "П4 передняя часть", "R4 forward", "P4 przód"},
  {"s09", G_SENSORS, "П5 передняя часть", "R5 forward", "P5 przód"},
  {"s11", G_SENSORS, "П6 центроплан", "R6 centre", "P6 środek"},
  {"s12", G_SENSORS, "П7 за крылом", "R7 aft of wing", "P7 za skrzydłem"},
  {"s13", G_SENSORS, "П8 за крылом", "R8 aft of wing", "P8 za skrzydłem"},
};
static const int NI = (int)(sizeof I / sizeof I[0]);
static const D AGG[G_N] = {D_anim_gear_blocks, D_anim_engine_caps, D_anim_sensors_caps};
static int last_agg[G_N] = {-1, -1, -1};
static char g_poll[2048], g_clear[64];
static const char *GCLICK[G_N] = {"T154G_chocks", "T154G_engines", "T154G_sensors"};
static int g_lv_gclick[G_N];
static char g_gpoll[256];

int count() { return NI; }
int group(int i) { return (i >= 0 && i < NI) ? I[i].g : -1; }
const char *name(int i, int l) { if (i < 0 || i >= NI) return ""; return l == 0 ? I[i].ru : l == 2 ? I[i].pl : I[i].en; }
bool on(int i) { return i >= 0 && i < NI && I[i].st > 0.5; }
void set_on(int i, bool v) { if (i >= 0 && i < NI) I[i].st = v ? 1 : 0; }
void toggle(int i) { if (i >= 0 && i < NI) { I[i].st = I[i].st > 0.5 ? 0 : 1; log("covers: %s %s", I[i].key, I[i].st > 0.5 ? "on" : "off"); } }
void set_group(int g, bool v) { for (Item &it : I) if (it.g == g) it.st = v ? 1 : 0; }
static void set_group_log(int g, bool v) { set_group(g, v); log("covers: group %d %s", g, v ? "on" : "off"); }
void efb_group(int g, bool v) { set_group_log(g, v); }
int installed(int g) { int n = 0; for (Item &it : I) if ((g < 0 || it.g == g) && it.st > 0.5) n++; return n; }

static void init() {
  int n = 0, k = 0;
  for (Item &it : I) {
    char b[48];
    snprintf(b, sizeof b, "T154_cov_%s", it.key); it.lv_st = lvar_id(b); it.wr = -1;
    snprintf(b, sizeof b, "T154G_%s", it.key); it.lv_click = lvar_id(b); lvar_set(it.lv_click, 0);
    n += snprintf(g_poll + n, sizeof g_poll - n, "(L:1:T154G_%s, number) 0.5 > %d * %s", it.key, 1 << k, k ? "+ " : "");
    char c[64]; snprintf(c, sizeof c, "0 (>L:1:T154G_%s, number)", it.key); plat::calc(c);
    k++;
  }
  for (int &a : last_agg) a = -1;
  n = 0;
  for (int g = 0; g < G_N; g++) {
    g_lv_gclick[g] = lvar_id(GCLICK[g]); lvar_set(g_lv_gclick[g], 0);
    n += snprintf(g_gpoll + n, sizeof g_gpoll - n, "(L:1:%s, number) 0.5 > %d * %s", GCLICK[g], 1 << g, g ? "+ " : "");
    char c[64]; snprintf(c, sizeof c, "0 (>L:1:%s, number)", GCLICK[g]); plat::calc(c);
  }
}

static void update() {
  for (int g = 0; g < G_N; g++) { const int a = get(AGG[g]) > 0.5; if (a != last_agg[g]) set_group(g, a); }
  const int scoped = (int)plat::calc_num(g_poll);
  for (int k = 0; k < NI; k++) {
    Item &it = I[k];
    const bool l1 = (scoped >> k) & 1;
    if (!l1 && lvar_get(it.lv_click) < 0.5) continue;
    lvar_set(it.lv_click, 0);
    if (l1) { snprintf(g_clear, sizeof g_clear, "0 (>L:1:T154G_%s, number)", it.key); plat::calc(g_clear); }
    toggle(k);
  }
  const int gs = (int)plat::calc_num(g_gpoll);
  for (int g = 0; g < G_N; g++) {
    const bool l1 = (gs >> g) & 1;
    if (!l1 && lvar_get(g_lv_gclick[g]) < 0.5) continue;
    lvar_set(g_lv_gclick[g], 0);
    if (l1) { snprintf(g_clear, sizeof g_clear, "0 (>L:1:%s, number)", GCLICK[g]); plat::calc(g_clear); }
    set_group_log(g, installed(g) == 0);
  }
  static double burn_t0[3] = {-1, -1, -1};
  const double now = run_time();
  for (int e = 0; e < 3; e++) {
    Item &it = I[2 + e];
    if (sim("sim/flightmodel/engine/ENGN_running", e) > 0.5) { if (burn_t0[e] < 0) burn_t0[e] = now; } else burn_t0[e] = -1;
    if (it.st > 0.5 && burn_t0[e] >= 0 && now - burn_t0[e] > 3) { it.st = 0; log("covers: %s off (engine running)", it.key); }
  }
  for (int g = 0; g < G_N; g++) { const int a = installed(g) > 0; if ((get(AGG[g]) > 0.5) != (a != 0)) set(AGG[g], a); last_agg[g] = a; }
  for (Item &it : I) if (it.st != it.wr) { lvar_set(it.lv_st, it.st); it.wr = it.st; }
}

}
}

static void covers_init() { t154::covers::init(); }
static void covers_update() { t154::covers::update(); }
T154_SYSTEM(covers, 104, covers_init, covers_update)
