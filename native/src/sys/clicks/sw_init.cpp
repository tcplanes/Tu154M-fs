// Tu-154M native, CLICKS: startup switch positions (xp154 reset_switchers / sw_reset / coldDarkReset + load-time values),
// table init_values.gen.cpp from native/tools/click_gen_init.js. Each SASL reset runs once from its module's update()
// after the start timer passes 'delay' (notLoaded latch); the engines-off condition is checked that one time only.
#include "clicks.h"
#include "clicks_init.h"
#include <cstdlib>
#include <cstring>

namespace t154 {
namespace clicks {

static const int MAXG = 64;
static bool g_done[MAXG];
static double g_timer = 0;
static D g_ids[1024];

static double cond_value(const char *name) {
  if (!strncmp(name, "sim/", 4) && strncmp(name, "sim/custom/", 11) != 0) {
    const char *b = strchr(name, '[');
    if (b) {
      static char base[128];
      size_t n = (size_t)(b - name);
      if (n >= sizeof base) n = sizeof base - 1;
      memcpy(base, name, n); base[n] = 0;
      return sim(base, atoi(b + 1));
    }
    return sim(name);
  }
  return get(dref(name));
}
static void apply_group(int g) {
  for (int i = 0; i < kInitValN && i < 1024; i++) if (kInitVals[i].group == g) set(g_ids[i], kInitVals[i].v);
}
static void init_vals() {
  for (int i = 0; i < kInitValN && i < 1024; i++) {
    g_ids[i] = dref(kInitVals[i].name);
    note(kInitVals[i].name, kInitVals[i].group == 0 ? "init" : "reset", kInitVals[i].xp154);
  }
  for (int g = 0; g < MAXG; g++) g_done[g] = false;
  g_timer = 0;
  apply_group(0);
  g_done[0] = true;
}
static void update_vals(double dt) {
  g_timer += dt;
  for (int g = 1; g < kInitGroupN && g < MAXG; g++) {
    if (g_done[g] || !(g_timer > kInitGroups[g].delay)) continue;
    g_done[g] = true;   // notLoaded = false whether or not the condition held
    bool ok = true;
    for (int c = 0; c < kInitGroups[g].ncond; c++)
      if (!(cond_value(kInitGroups[g].cond[c]) < kInitGroups[g].lim)) ok = false;
    if (ok) apply_group(g);
  }
}
// order 10: after the core adopt (clicks system order 5 runs parts in order), before the panel guard logic (20)
CLICKS_PART(sw_init, 10, init_vals, update_vals)

}  // namespace clicks
}  // namespace t154
