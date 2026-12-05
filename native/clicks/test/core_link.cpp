// CLICKS integration check against the REAL core (src/core state / lvars / sim + generated tables) with an in-memory
// platform: cockpit L:var writes -> core dispatch -> CLICKS handlers. Build + run: core_link.cmd. Not shipped.
// KNOWN = a gap of the current core that a CORE request covers (requests_CORE.md), not a CLICKS failure.
#include "../../src/core/core_int.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace t154 { namespace plat {
static std::vector<std::string> names;
static std::vector<double> vals;
static std::map<std::string, int> ids;
int lvar_id(const char *n) { auto it = ids.find(n); if (it != ids.end()) return it->second; names.push_back(n); vals.push_back(0); return ids[n] = (int)names.size() - 1; }
double lvar_get(int id) { return vals[id]; }
void lvar_set(int id, double v) { vals[id] = v; }
int avar_id(const char *) { return -1; }
int unit_id(const char *) { return 0; }
double avar_get(int, int, int) { return 0; }
void avar_set(int, int, int, double) {}
void calc(const char *) {}
const char *calc_str(const char *) { return ""; }
int evar_id(const char *) { return -1; }
double evar_get(int, int) { return 0; }
void logmsg(const char *m) { if (getenv("CLV")) printf("log: %s\n", m); }
double camera_state() { return 2; }
}}  // namespace t154::plat
using namespace t154;
static int fails = 0, known = 0;
static void lset(const char *n, double v) { plat::lvar_set(plat::lvar_id(n), v); }
static double lget(const char *n) { return plat::lvar_get(plat::lvar_id(n)); }
static void expect(bool ok, const char *what) { printf("%s %s\n", ok ? "PASS" : "FAIL", what); if (!ok) fails++; }
static void known_gap(bool ok, const char *what) { printf("%s %s\n", ok ? "PASS" : "KNOWN", what); if (!ok) known++; }
int main() {
  core_boot();
  for (int i = 0; i < 30; i++) core_frame(0.02);
  // loop-built command without a C id (kav485.lua cmd wrapper): registered by name
  set(D_anim_show_gns, 3);
  set(D_kav_sel_alt, 5000);
  lset("T154C_tu154b2_custom_kav_sel_outer_up", 1);   // once
  core_frame(0.02);
  expect(get(D_kav_sel_alt) == 6000, "kav/sel_outer_up (no C id, registered by name) via its T154C L:var");
  // command with a C id (XTLua create_command), hold protocol 1 / -1
  set(D_kontur_srpbz, 0);
  lset("T154C_srpbz_onoff", 1); core_frame(0.02); lset("T154C_srpbz_onoff", -1);
  for (int i = 0; i < 3; i++) core_frame(0.02);
  expect(get(D_kontur_srpbz) == 1, "srpbz/onoff (C id) hold press / release");
  // startup: tu154 overhead sw_reset sets the cap to 1 (0.3 s); the cockpit L:var of this write-only row should follow
  expect(lget("T154_switchers_ovhd_bkk_contr_cap") == get(D_switchers_ovhd_bkk_contr_cap),
            "write-only row: its L:var follows a code change of the dataref (CORE CLICKS-6)");
  lset("T154_switchers_ovhd_bkk_contr_cap", 1); core_frame(0.02);
  lset("T154_switchers_ovhd_bkk_contr_cap", 0); core_frame(0.02);
  expect(get(D_switchers_ovhd_bkk_contr_cap) == 0, "guard cap click adopted");
  lset("T154_switchers_ovhd_bkk_contr", 1); core_frame(0.02); core_frame(0.02);
  expect(get(D_switchers_ovhd_bkk_contr) == 0, "guard: bkk_contr forced 0 with the cap closed");
  expect(lget("T154_switchers_ovhd_bkk_contr") == 0, "guard: the forced value reaches the rw L:var");
  // XTLua sim/custom dataref (no compile-time id: dyn)
  int d = dyn("sim/custom/cabin/sw_1", 'f');
  expect(get((D)d) == 1, "XTLua sim/custom row: startup value 1 through its dyn id (CORE ANIM-1 / CLICKS-1)");
  lset("T154X_sim_custom_cabin_sw_1", 1); core_frame(0.02);
  lset("T154X_sim_custom_cabin_sw_1", 0); core_frame(0.02);
  expect(*slot_of("sim/custom/cabin/sw_1", -1) == 0, "XTLua sim/custom row: click adopted into its slot");
  printf("core_link: %d FAIL, %d KNOWN core gaps\n", fails, known);
  return fails ? 1 : 0;
}
