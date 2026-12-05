// Tu-154M native, INST: port of xp154 main_panel/absu/absu_fails.lua (random ABSU failures when failures are enabled;
// all cleared when disabled). xp154 quirk kept: bdg_*_1 is rolled three times, bdg_*_2/_3 never.
#include "../inst/inst.h"
namespace t154 { namespace absu { namespace fails {
using namespace ::t154::inst;
static double fail_counter, check_time;
static const D kRoll[] = {   // the "if get(x) ~= 1 then set(x, random) end" list, xp154 order
  D_failures_absu_bdg_tet_1_fail, D_failures_absu_bdg_tet_1_fail, D_failures_absu_bdg_tet_1_fail,
  D_failures_absu_bdg_psi_1_fail, D_failures_absu_bdg_psi_1_fail, D_failures_absu_bdg_psi_1_fail,
  D_failures_absu_bdg_gam_1_fail, D_failures_absu_bdg_gam_1_fail, D_failures_absu_bdg_gam_1_fail,
  D_failures_absu_bap_thet_1_fail, D_failures_absu_bap_thet_2_fail, D_failures_absu_bap_thet_3_fail,
  D_failures_absu_bap_gam_1_fail, D_failures_absu_bap_gam_2_fail, D_failures_absu_bap_gam_3_fail,
  D_failures_absu_stu_thet_1_fail, D_failures_absu_stu_thet_2_fail, D_failures_absu_stu_thet_3_fail,
  D_failures_absu_stu_gam_1_fail, D_failures_absu_stu_gam_2_fail, D_failures_absu_stu_gam_3_fail,
  D_failures_absu_vu1_fail, D_failures_absu_vu2_fail, D_failures_absu_vu3_fail, D_failures_absu_vkv_fail,
  D_failures_bshu_tet_1_fail, D_failures_bshu_tet_2_fail, D_failures_bshu_tet_3_fail,
  D_failures_bshu_gam_1_fail, D_failures_bshu_gam_2_fail, D_failures_bshu_gam_3_fail,
  D_failures_bns_tet_1_fail, D_failures_bns_tet_2_fail, D_failures_bns_tet_3_fail,
  D_failures_bns_gam_1_fail, D_failures_bns_gam_2_fail, D_failures_bns_gam_3_fail,
  D_failures_ute_1_fail, D_failures_ute_2_fail,
};
static const D kClear[] = {
  D_failures_absu_ra56_roll_fail, D_failures_absu_ra56_pitch_fail, D_failures_absu_ra56_yaw_fail,
  D_failures_absu_at_chan1_fail, D_failures_absu_at_chan2_fail,
  D_failures_absu_bdg_tet_1_fail, D_failures_absu_bdg_tet_2_fail, D_failures_absu_bdg_tet_3_fail,
  D_failures_absu_bdg_gam_1_fail, D_failures_absu_bdg_gam_2_fail, D_failures_absu_bdg_gam_3_fail,
  D_failures_absu_bdg_psi_1_fail, D_failures_absu_bdg_psi_2_fail, D_failures_absu_bdg_psi_3_fail,
  D_failures_absu_bap_thet_1_fail, D_failures_absu_bap_thet_2_fail, D_failures_absu_bap_thet_3_fail,
  D_failures_absu_bap_gam_1_fail, D_failures_absu_bap_gam_2_fail, D_failures_absu_bap_gam_3_fail,
  D_failures_absu_stu_thet_1_fail, D_failures_absu_stu_thet_2_fail, D_failures_absu_stu_thet_3_fail,
  D_failures_absu_stu_gam_1_fail, D_failures_absu_stu_gam_2_fail, D_failures_absu_stu_gam_3_fail,
  D_failures_absu_vu1_fail, D_failures_absu_vu2_fail, D_failures_absu_vu3_fail, D_failures_absu_vkv_fail,
  D_failures_bshu_tet_1_fail, D_failures_bshu_tet_2_fail, D_failures_bshu_tet_3_fail,
  D_failures_bshu_gam_1_fail, D_failures_bshu_gam_2_fail, D_failures_bshu_gam_3_fail,
  D_failures_ute_1_fail, D_failures_ute_2_fail,
  D_failures_bns_tet_1_fail, D_failures_bns_tet_2_fail, D_failures_bns_tet_3_fail,
  D_failures_bns_gam_1_fail, D_failures_bns_gam_2_fail, D_failures_bns_gam_3_fail,
};
void init() { fail_counter = 0; check_time = rnd_int(15, 30); }
static void ra56(D id, double p) {
  double v = G(id);
  double a = b2i(v >= 1), b = b2i(v >= 2), c = b2i(v >= 3);
  if (a != 1) a = b2i(rnd01() < p); else if (b != 1) b = b2i(rnd01() < p); else if (c != 1) c = b2i(rnd01() < p);
  P(id, a + b + c);
}
void update() {
  double passed = dt();
  if (G(D_tu154b2_crew_ismaster) == 1) return;
  double F = G(D_failures_failures_enabled);
  F = F * 0.05 * std::pow(4.0, F * 0.5);
  if (F > 0) {
    fail_counter += passed;
    if (fail_counter > check_time) {
      fail_counter = 0; check_time = rnd_int(15, 30);
      double p = 0.00001 * F * 0.3;
      if (G(D_failures_absu_at_chan1_fail) != 1) PB(D_failures_absu_at_chan1_fail, rnd01() < p);
      if (G(D_failures_absu_at_chan2_fail) != 1) PB(D_failures_absu_at_chan2_fail, rnd01() < p);
      ra56(D_failures_absu_ra56_roll_fail, p); ra56(D_failures_absu_ra56_pitch_fail, p); ra56(D_failures_absu_ra56_yaw_fail, p);
      for (D id : kRoll) if (G(id) != 1) PB(id, rnd01() < p);
    }
  } else {
    fail_counter = 0;
    for (D id : kClear) P(id, 0);
  }
}
}}}
