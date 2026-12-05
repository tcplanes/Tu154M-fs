// Tu-154M native, INST: port of xp154 main_panel/absu/absu_ppn.lua (PPN-13 pre-flight test panel: polarity / search
// hold timers, search delay, cap interlocks). Button / cap / switch sounds -> SND.
#include "../inst/inst.h"
namespace t154 { namespace absu { namespace ppn {
using namespace ::t154::inst;
static const SimRef vr = XP("sim/graphics/VR/enabled");
static double pol_timer, search_timer, search_run;
void init() { pol_timer = search_timer = search_run = 0; }
void update() {
  double isvr = vr(), passed = dt();
  double t = G(D_simc_t154_ppn13_t1) + G(D_simc_t154_ppn13_t2) + G(D_simc_t154_ppn13_t3);
  if (t > 0 && isvr == 0) pol_timer += passed;
  else if (t == 0 && pol_timer > 0) { pol_timer = 0; P(D_simc_t154_ppn13_pol, 0); }
  double start = G(D_simc_t154_ppn13_pusk);
  if (start > 0 && isvr == 0) search_timer += passed;
  else if (start == 0 && search_timer > 0) { search_timer = 0; P(D_simc_t154_ppn13_search, 0); }
  if (pol_timer > 1) P(D_simc_t154_ppn13_pol, 1);
  if (search_timer > 1) P(D_simc_t154_ppn13_search, 1);
  if (G(D_simc_t154_ppn13_search) > 0) {
    if (search_run < 0.05) search_run += passed;
    else { search_run = 1; P(D_absu_ppn_search_delay, 1); }
  } else {
    if (G(D_absu_ppn_search_delay) > 0) P(D_absu_ppn_search_delay, 0);
    search_run = 0;
  }
  if (G(D_simc_t154_ppn13_cap) == 0 && G(D_simc_t154_ppn13_sbk_test) > 0) P(D_simc_t154_ppn13_sbk_test, 0);
  if (G(D_simc_t154_ppn13_cap) == 0 && G(D_simc_t154_ppn13_absu_test) > 0) P(D_simc_t154_ppn13_absu_test, 0);
}
}}}
