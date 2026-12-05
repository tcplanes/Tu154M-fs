// Tu-154M native, INST: port of xp154 main_panel/absu/absu_svk.lua, the ABSU built-in test / failure memory (SVK)
// and the PPN-13 test panel sequencer.
// In xp154 the 24 test stages are written out one by one. Here they are table-driven: stage k is active while
// s_reg is in (k, k+1). It lights PPN-13 lamp k and turns lamp k-1 off. Lamp order: ra_tet, ra_gam, ra_psi, bdg_tet,
// bdg_gam, bdg_psi, bshu_1, bshu_2, bns_tet, bap_tet, bap_gam, vkv, vu, ute, stu_tet, stu_gam, at, bsn, mgv_tet,
// mgv_gam, mgv_tet2, mgv_gam2, ks, bns_gam.
// Each stage, its order of writes and every xp154 quirk are kept:
//   - vu2_mem is missing from the work sum;
//   - the AT stage's else branch leaves lamp 17 alone;
//   - the unpowered branch writes ute=1 then 0 and mgv_gam2=1 then 0.
// Failure memories that xp154 keeps as datarefs (ute, bshu, bns *_fail_mem) stay datarefs; the rest are locals.
// math.random draws use rnd01.
#include "../inst/inst.h"
#include <algorithm>
namespace t154 { namespace absu { namespace svk {
using namespace ::t154::inst;

static const SimRef rel_trim_elv = XP("sim/operation/failures/rel_trim_elv"),
                    v_left = XP("sim/cockpit2/gauges/indicators/airspeed_kts_stby"),
                    v_right = XP("sim/cockpit2/gauges/indicators/airspeed_kts_copilot");

static const D kLamp[25] = {D_COUNT,  // index 0 unused: stage k lights kLamp[k]
  D_simc_t154_ppn13_lamp1, D_simc_t154_ppn13_lamp2, D_simc_t154_ppn13_lamp3, D_simc_t154_ppn13_lamp4,
  D_simc_t154_ppn13_lamp5, D_simc_t154_ppn13_lamp6, D_simc_t154_ppn13_lamp7, D_simc_t154_ppn13_lamp8,
  D_simc_t154_ppn13_lamp9, D_simc_t154_ppn13_lamp10, D_simc_t154_ppn13_lamp11, D_simc_t154_ppn13_lamp12,
  D_simc_t154_ppn13_lamp13, D_simc_t154_ppn13_lamp14, D_simc_t154_ppn13_lamp15, D_simc_t154_ppn13_lamp16,
  D_simc_t154_ppn13_lamp17, D_simc_t154_ppn13_lamp18, D_simc_t154_ppn13_lamp19, D_simc_t154_ppn13_lamp20,
  D_simc_t154_ppn13_lamp21, D_simc_t154_ppn13_lamp22, D_simc_t154_ppn13_lamp23, D_simc_t154_ppn13_lamp24};
static const D OTK1 = D_simc_t154_ppn13_lamp25, OTK2 = D_simc_t154_ppn13_lamp26, OTK3 = D_simc_t154_ppn13_lamp27,
               OTK4 = D_simc_t154_ppn13_lamp28;
enum { L_STU_TET = 15, L_STU_GAM = 16, L_AT = 17 };

// local failure memories
static double ra_tet[3], ra_gam[3], ra_psi[3], bdg_tet[3], bdg_gam[3], bdg_psi[3], bap_tet[3], bap_gam[3];
static double vkv_mem, vkv2_mem, vu[3], stu_tet[3], stu_gam[3], at[3], mgv_tet[3], mgv_gam[3], mgv_tet_sau[3], mgv_gam_sau[3];
// dataref failure memories
static const D ute_mem[2] = {D_failures_ute_1_fail_mem, D_failures_ute_2_fail_mem};
static const D bshu_tet_mem[3] = {D_failures_bshu_tet_1_fail_mem, D_failures_bshu_tet_2_fail_mem, D_failures_bshu_tet_3_fail_mem};
static const D bshu_gam_mem[3] = {D_failures_bshu_gam_1_fail_mem, D_failures_bshu_gam_2_fail_mem, D_failures_bshu_gam_3_fail_mem};
static const D bns_tet_mem[3] = {D_failures_bns_tet_1_fail_mem, D_failures_bns_tet_2_fail_mem, D_failures_bns_tet_3_fail_mem};
static const D bns_gam_mem[3] = {D_failures_bns_gam_1_fail_mem, D_failures_bns_gam_2_fail_mem, D_failures_bns_gam_3_fail_mem};
// failure inputs
static const D f_ra_tet[3] = {D_failures_absu_ra1_pitch_fail, D_failures_absu_ra2_pitch_fail, D_failures_absu_ra3_pitch_fail};
static const D f_ra_gam[3] = {D_failures_absu_ra1_roll_fail, D_failures_absu_ra2_roll_fail, D_failures_absu_ra3_roll_fail};
static const D f_ra_psi[3] = {D_failures_absu_ra1_yaw_fail, D_failures_absu_ra2_yaw_fail, D_failures_absu_ra3_yaw_fail};
static const D f_bdg_tet[3] = {D_failures_absu_bdg_tet_1_fail, D_failures_absu_bdg_tet_2_fail, D_failures_absu_bdg_tet_3_fail};
static const D f_bdg_gam[3] = {D_failures_absu_bdg_gam_1_fail, D_failures_absu_bdg_gam_2_fail, D_failures_absu_bdg_gam_3_fail};
static const D f_bdg_psi[3] = {D_failures_absu_bdg_psi_1_fail, D_failures_absu_bdg_psi_2_fail, D_failures_absu_bdg_psi_3_fail};
static const D f_bap_tet[3] = {D_failures_absu_bap_thet_1_fail, D_failures_absu_bap_thet_2_fail, D_failures_absu_bap_thet_3_fail};
static const D f_bap_gam[3] = {D_failures_absu_bap_gam_1_fail, D_failures_absu_bap_gam_2_fail, D_failures_absu_bap_gam_3_fail};
static const D f_vu[3] = {D_failures_absu_vu1_fail, D_failures_absu_vu2_fail, D_failures_absu_vu3_fail};
static const D f_stu_tet[3] = {D_failures_absu_stu_thet_1_fail, D_failures_absu_stu_thet_2_fail, D_failures_absu_stu_thet_3_fail};
static const D f_stu_gam[3] = {D_failures_absu_stu_gam_1_fail, D_failures_absu_stu_gam_2_fail, D_failures_absu_stu_gam_3_fail};
static const D f_mgv_tet[3] = {D_failures_mgv_thet_1_fail, D_failures_mgv_thet_2_fail, D_failures_mgv_thet_3_fail};
static const D f_mgv_gam[3] = {D_failures_mgv_gam_1_fail, D_failures_mgv_gam_2_fail, D_failures_mgv_gam_3_fail};
static const D f_ute[2] = {D_failures_ute_1_fail, D_failures_ute_2_fail};
static const D f_elev_pk[2] = {D_simc_b2_elev_trimm_1_pk, D_simc_b2_elev_trimm_2_pk};
static const D f_bshu_tet[3] = {D_failures_bshu_tet_1_fail, D_failures_bshu_tet_2_fail, D_failures_bshu_tet_3_fail};
static const D f_bshu_gam[3] = {D_failures_bshu_gam_1_fail, D_failures_bshu_gam_2_fail, D_failures_bshu_gam_3_fail};
static const D f_bns_tet[3] = {D_failures_bns_tet_1_fail, D_failures_bns_tet_2_fail, D_failures_bns_tet_3_fail};
static const D f_bns_gam[3] = {D_failures_bns_gam_1_fail, D_failures_bns_gam_2_fail, D_failures_bns_gam_3_fail};

static double s_reg, s_run, skipped, init_timer, test1, test2, test3, demp1_timer, demp2_timer, demp3_timer;

// A memory triple, local (l) or dataref (d).
struct M3 {
  double *l; const D *d;
  double g(int i) const { return l ? l[i] : G(d[i]); }
  void s(int i, double v) const { if (l) l[i] = v; else P(d[i], v); }
  double sum() const { return g(0) + g(1) + g(2); }
};
static inline M3 ML(double *l) { return M3{l, nullptr}; }
static inline M3 MD(const D *d) { return M3{nullptr, d}; }

void init() {
  for (int i = 0; i < 3; i++) {
    ra_tet[i] = ra_gam[i] = ra_psi[i] = bdg_tet[i] = bdg_gam[i] = bdg_psi[i] = bap_tet[i] = bap_gam[i] = 0;
    vu[i] = stu_tet[i] = stu_gam[i] = at[i] = mgv_tet[i] = mgv_gam[i] = mgv_tet_sau[i] = mgv_gam_sau[i] = 0;
  }
  vkv_mem = vkv2_mem = 0;
  s_reg = -2; s_run = 0; skipped = 0; init_timer = 10;
  test1 = -0.5; test2 = -0.55; test3 = -0.45;
  demp1_timer = demp2_timer = demp3_timer = 0;
}

static void zero_locals() {
  for (int i = 0; i < 3; i++) {
    ra_tet[i] = ra_gam[i] = ra_psi[i] = bdg_tet[i] = bdg_gam[i] = bdg_psi[i] = bap_tet[i] = bap_gam[i] = 0;
    vu[i] = stu_tet[i] = stu_gam[i] = at[i] = mgv_tet[i] = mgv_gam[i] = mgv_tet_sau[i] = mgv_gam_sau[i] = 0;
  }
  vkv_mem = vkv2_mem = 0;
}
static void lamps_off() {
  for (int k = 1; k <= 24; k++) P(kLamp[k], 0);
  P(OTK1, 0); P(OTK2, 0); P(OTK3, 0); P(OTK4, 0);
}
static inline void latch(double &m, D f) { if (m == 0 && G(f) == 1) m = G(f); }

// The standard stage: lamp on, s_run stop on any memory, OTK lamps = memories; with test: T1..T3 set, SNP erases.
static void stage_std(int k, const M3 &m, double mx, bool with_test, double tsvk, double eras) {
  P(kLamp[k], 1 * mx);
  if (m.sum() > 0) s_run = 0;
  P(OTK1, m.g(0) * mx); P(OTK2, m.g(1) * mx); P(OTK3, m.g(2) * mx);
  if (!with_test) return;
  if (test1 > 0 && tsvk > 0) m.s(0, 1);
  if (test2 > 0 && tsvk > 0) m.s(1, 1);
  if (test3 > 0 && tsvk > 0) m.s(2, 1);
  if (eras > 0 && tsvk > 0) { m.s(0, 0); m.s(1, 0); m.s(2, 0); }
}

// MGV 2-of-3 voting (tolerance tol); writes the mgv fail datarefs and returns the voted value.
static double vote(double a1, double a2, double a3, double tol, const D *f) {
  if (std::fabs(a1 - a2) > tol && std::fabs(a1 - a3) > tol) {
    P(f[0], 1);
    if (std::fabs(a3 - a2) > tol) P(f[1], 1);
    return (a2 + a3) / 2;
  } else if (std::fabs(a2 - a3) > tol && std::fabs(a2 - a1) > tol) {
    P(f[1], 1);
    if (std::fabs(a3 - a1) > tol) P(f[2], 1);
    return (a2 + a1) / 2;
  } else if (std::fabs(a3 - a2) > tol && std::fabs(a3 - a1) > tol) {
    P(f[2], 1);
    if (std::fabs(a1 - a2) > tol) P(f[1], 1);
    return (a1 + a2) / 2;
  }
  P(f[0], 0); P(f[1], 0); P(f[2], 0);
  return (a1 + a2 + a3) / 3;
}

static void demp(double &t, bool bad, double passed) {
  if (bad) { if (t < 0.25) t += passed; }
  else if (t > 0) { t -= passed * 2.5; if (t < 0) t = 0; }
}
static void demp_out(double t, D id) { if (t == 0) P(id, 0); else if (t >= 0.2) P(id, 1); }
static inline double rfail() { return b2i(rnd01() < 0.00001 * 0.3); }

void update() {
  if (G(D_tu154b2_crew_ismaster) == 1) return;
  const double passed = dt();
  const bool power27 = G(D_absu_power_27) > 0;
  const bool power = G(D_absu_power_cc) > 0;
  if (G(D_simc_t154_ppn13_t1) > 0) test1 += passed; else test1 = -0.5;
  if (G(D_simc_t154_ppn13_t2) > 0) test2 += passed; else test2 = -0.55;
  if (G(D_simc_t154_ppn13_t3) > 0) test3 += passed; else test3 = -0.45;
  const double eras = G(D_simc_t154_ppn13_snp);
  const double tsvk = G(D_simc_t154_ppn13_sbk_test);
  const double kolc = G(D_absu_kolc);
  if (init_timer > 0) {
    zero_locals();
    lamps_off();
    P(ute_mem[0], 0); P(ute_mem[1], 0);
    for (int i = 0; i < 3; i++) { P(bshu_tet_mem[i], 0); P(bshu_gam_mem[i], 0); }
    init_timer -= passed;
  }
  if (power27) {
    const bool at_on = G(D_switchers_console_absu_speed_prepare) > 0;
    const bool stu_pitch_on = G(D_switchers_console_absu_landing_on) > 0;
    const bool stu_roll_on = G(D_switchers_console_absu_landing_on) > 0 || G(D_switchers_console_absu_nav_on) > 0;
    const double vu_on = G(D_switchers_console_absu_landing_on);
    const double so = G(D_switchers_console_absu_speed_off);
    const double at1_test = std::max(0.0, so), at2_test = std::min(0.0, so) * -1;
    const double at3_test = G(D_failures_absu_bdlu_fail);
    const double stu_check = G(D_failures_absu_stu_test), vu_check = G(D_failures_absu_vu_test);
    for (int i = 0; i < 3; i++) latch(ra_tet[i], f_ra_tet[i]);
    for (int i = 0; i < 3; i++) latch(ra_gam[i], f_ra_gam[i]);
    for (int i = 0; i < 3; i++) latch(ra_psi[i], f_ra_psi[i]);
    for (int i = 0; i < 3; i++) latch(bdg_tet[i], f_bdg_tet[i]);
    for (int i = 0; i < 3; i++) latch(bdg_gam[i], f_bdg_gam[i]);
    for (int i = 0; i < 3; i++) latch(bdg_psi[i], f_bdg_psi[i]);
    for (int i = 0; i < 3; i++) latch(bap_tet[i], f_bap_tet[i]);
    for (int i = 0; i < 3; i++) latch(bap_gam[i], f_bap_gam[i]);
    latch(vkv_mem, D_failures_absu_vkv_fail);
    for (int i = 0; i < 3; i++) latch(vu[i], f_vu[i]);
    for (int i = 0; i < 3; i++) latch(stu_tet[i], f_stu_tet[i]);
    for (int i = 0; i < 3; i++) latch(stu_gam[i], f_stu_gam[i]);
    {
      double c1 = std::max(G(D_failures_absu_at_chan1_fail), at1_test);
      if (at[0] == 0 && c1 > 0 && at_on) at[0] = c1;
      double c2 = std::max(G(D_failures_absu_at_chan2_fail), at2_test);
      if (at[1] == 0 && c2 > 0 && at_on) at[1] = c2;
    }
    for (int i = 0; i < 3; i++) if (mgv_tet[i] == 0 && G(f_mgv_tet[i]) == 1 && stu_pitch_on) mgv_tet[i] = G(f_mgv_tet[i]);
    for (int i = 0; i < 3; i++) if (mgv_gam[i] == 0 && G(f_mgv_gam[i]) == 1 && stu_roll_on) mgv_gam[i] = G(f_mgv_gam[i]);
    for (int i = 0; i < 3; i++) latch(mgv_tet_sau[i], f_mgv_tet[i]);
    for (int i = 0; i < 3; i++) latch(mgv_gam_sau[i], f_mgv_gam[i]);
    for (int i = 0; i < 2; i++)
      if ((G(ute_mem[i]) == 0 && G(f_ute[i]) == 1) || G(f_elev_pk[i]) > 0) P(ute_mem[i], 1);
    for (int i = 0; i < 3; i++) if (G(bshu_tet_mem[i]) == 0 && G(f_bshu_tet[i]) == 1) P(bshu_tet_mem[i], 1);
    for (int i = 0; i < 3; i++) if (G(bshu_gam_mem[i]) == 0 && G(f_bshu_gam[i]) == 1) P(bshu_gam_mem[i], 1);
    for (int i = 0; i < 3; i++) if (G(bns_tet_mem[i]) == 0 && G(f_bns_tet[i]) == 1) P(bns_tet_mem[i], 1);
    for (int i = 0; i < 3; i++) if (G(bns_gam_mem[i]) == 0 && G(f_bns_gam[i]) == 1) P(bns_gam_mem[i], 1);

    const M3 m_ra_tet = ML(ra_tet), m_ra_gam = ML(ra_gam), m_ra_psi = ML(ra_psi), m_bdg_tet = ML(bdg_tet),
             m_bdg_gam = ML(bdg_gam), m_bdg_psi = ML(bdg_psi), m_bap_tet = ML(bap_tet), m_bap_gam = ML(bap_gam),
             m_mgv_tet = ML(mgv_tet), m_mgv_gam = ML(mgv_gam), m_mgv_tet_sau = ML(mgv_tet_sau), m_mgv_gam_sau = ML(mgv_gam_sau),
             m_bshu_tet = MD(bshu_tet_mem), m_bshu_gam = MD(bshu_gam_mem), m_bns_tet = MD(bns_tet_mem), m_bns_gam = MD(bns_gam_mem);

    // xp154 work sum (vu2_mem omitted there, kept)
    double work = m_ra_tet.sum() + m_ra_gam.sum() + m_ra_psi.sum() + m_bdg_tet.sum() + m_bdg_gam.sum() + m_bdg_psi.sum() +
                  m_bap_tet.sum() + m_bap_gam.sum() + vkv_mem + vkv2_mem + vu[0] + vu[2] + stu_tet[0] + stu_tet[1] + stu_tet[2] +
                  stu_gam[0] + stu_gam[1] + stu_gam[2] + at[0] + at[1] + at[2] + m_mgv_tet.sum() + m_mgv_gam.sum() +
                  m_mgv_tet_sau.sum() + m_mgv_gam_sau.sum() + (at1_test + at2_test + at3_test) * b2i(at_on) +
                  G(ute_mem[0]) + G(ute_mem[1]) + m_bshu_tet.sum() + m_bshu_gam.sum() + m_bns_tet.sum() + m_bns_gam.sum() +
                  stu_check + vu_check + G(D_failures_absu_damp_pitch_fail) + G(D_failures_absu_damp_roll_fail) +
                  G(D_failures_absu_damp_yaw_fail);
    P(D_failures_absu_work_state, work == 0 ? 1 : 0);
    if (kolc > 0) {
      for (int i = 0; i < 3; i++) ra_gam[i] = G(f_ra_gam[i]);
      for (int i = 0; i < 3; i++) ra_tet[i] = G(f_ra_tet[i]);
      for (int i = 0; i < 3; i++) ra_psi[i] = G(f_ra_psi[i]);
    }
    if (G(D_absu_ppn_search_delay) == 1) {
      if (G(OTK1) + G(OTK2) + G(OTK3) == 0) s_run = 1;
    } else s_run = 0;
    const double start = G(D_simc_t154_ppn13_pusk);
    if (start > 0 && skipped == 0) {
      if (s_reg == 0) s_reg = 1.01; else s_reg = s_reg + 1;
      skipped = 1;
    } else if (start == 0 && skipped > 0) skipped = 0;

    const double search = G(D_simc_t154_ppn13_search);
    const double mx = std::max(search, tsvk);
    int k = 0;
    for (int j = 1; j <= 24; j++) if (s_reg > j && s_reg < j + 1) { k = j; break; }
    if (k > 1) P(kLamp[k - 1], 0);
    switch (k) {
      case 0: break;
      case 1: stage_std(1, m_ra_tet, mx, false, tsvk, eras); break;
      case 2: stage_std(2, m_ra_gam, mx, false, tsvk, eras); break;
      case 3: stage_std(3, m_ra_psi, mx, false, tsvk, eras); break;
      case 4: stage_std(4, m_bdg_tet, mx, true, tsvk, eras); break;
      case 5: stage_std(5, m_bdg_gam, mx, true, tsvk, eras); break;
      case 6: stage_std(6, m_bdg_psi, mx, true, tsvk, eras); break;
      case 7: stage_std(7, m_bshu_tet, mx, true, tsvk, eras); break;
      case 8: stage_std(8, m_bshu_gam, mx, true, tsvk, eras); break;
      case 9: stage_std(9, m_bns_tet, mx, true, tsvk, eras); break;
      case 10: stage_std(10, m_bap_tet, mx, true, tsvk, eras); break;
      case 11: stage_std(11, m_bap_gam, mx, true, tsvk, eras); break;
      case 12:  // VKV: OTK1 = altitude channel, OTK4 = speed channel
        P(kLamp[12], 1 * mx);
        if (vkv_mem + vkv2_mem > 0) s_run = 0;
        P(OTK1, vkv_mem * mx); P(OTK4, vkv2_mem * mx);
        if (test1 > 0 && tsvk > 0) vkv_mem = 1;
        if (test2 > 0 && tsvk > 0) vkv2_mem = 1;
        if (eras > 0 && tsvk > 0) { vkv_mem = 0; vkv2_mem = 0; }
        break;
      case 13:  // VU
        P(kLamp[13], 1 * mx);
        if (vu[0] + vu[1] + vu[2] + vu_check > 0) s_run = 0;
        P(OTK1, std::max(vu[0], vu_check * vu_on) * mx);
        P(OTK2, std::max(vu[1], vu_check * vu_on) * mx);
        P(OTK3, std::max(vu[2], vu_check * vu_on) * mx);
        if (test1 > 0 && tsvk > 0) vu[0] = 1;
        if (test2 > 0 && tsvk > 0) vu[1] = 1;
        if (test3 > 0 && tsvk > 0) vu[2] = 1;
        if (eras > 0 && tsvk > 0) { vu[0] = vu[1] = vu[2] = 0; }
        P(OTK4, 0);
        break;
      case 14:  // UTE (two trim channels)
        P(kLamp[14], 1 * mx);
        if (G(ute_mem[0]) + G(ute_mem[1]) > 0) s_run = 0;
        P(OTK1, G(ute_mem[0]) * mx); P(OTK2, G(ute_mem[1]) * mx);
        if (test1 > 0 && tsvk > 0) P(ute_mem[0], 1);
        if (test2 > 0 && tsvk > 0) P(ute_mem[1], 1);
        if (eras > 0 && tsvk > 0) { P(ute_mem[0], 0); P(ute_mem[1], 0); }
        break;
      case 15: case 16: {  // STU pitch / roll
        const bool on = k == 15 ? stu_pitch_on : stu_roll_on;
        double *m = k == 15 ? stu_tet : stu_gam;
        if (on) {
          P(kLamp[k], 1 * mx);
          if (m[0] + m[1] + m[2] + stu_check > 0) s_run = 0;
          P(OTK1, std::max(m[0], stu_check) * mx); P(OTK2, std::max(m[1], stu_check) * mx); P(OTK3, std::max(m[2], stu_check) * mx);
          if (test1 > 0 && tsvk > 0) m[0] = 1;
          if (test2 > 0 && tsvk > 0) m[1] = 1;
          if (test3 > 0 && tsvk > 0) m[2] = 1;
          if (eras > 0 && tsvk > 0) { m[0] = m[1] = m[2] = 0; }
        } else {
          P(OTK1, 0); P(OTK2, 0); P(OTK3, 0); P(kLamp[k], 0);
        }
        break;
      }
      case 17:  // AT
        if (at_on) {
          P(kLamp[17], 1 * mx);
          if (at[0] + at[1] + at[2] + at3_test + vkv2_mem > 0) s_run = 0;
          P(OTK1, std::max(vkv2_mem, at[0]) * mx); P(OTK2, std::max(vkv2_mem, at[1]) * mx);
          P(OTK3, std::max(at[2], at3_test) * mx); P(OTK4, std::max(vkv2_mem, G(D_absu_at_fail_signal)) * mx);
          if (test1 > 0 && tsvk > 0) at[0] = 1;
          if (test2 > 0 && tsvk > 0) at[1] = 1;
          if (test3 > 0 && tsvk > 0) at[2] = 1;
          if (eras > 0 && tsvk > 0) { at[0] = at[1] = at[2] = 0; }
        } else {
          at[0] = at[1] = at[2] = 0;
          P(OTK1, 0); P(OTK2, 0); P(OTK3, 0); P(OTK4, 0);
        }
        break;
      case 18:  // BSN (xp154: otk_4 off, at lamp off, bsn on)
        P(OTK4, 0);
        P(kLamp[18], 1 * mx);
        P(OTK1, 0); P(OTK2, 0); P(OTK3, 0);
        break;
      case 19: stage_std(19, m_mgv_tet, mx, true, tsvk, eras); break;
      case 20: stage_std(20, m_mgv_gam, mx, true, tsvk, eras); break;
      case 21: stage_std(21, m_mgv_tet_sau, mx, true, tsvk, eras); break;
      case 22: stage_std(22, m_mgv_gam_sau, mx, true, tsvk, eras); break;
      case 23:  // KS
        P(kLamp[23], 1 * mx);
        P(OTK1, 0); P(OTK2, 0); P(OTK3, 0);
        break;
      case 24: stage_std(24, m_bns_gam, mx, true, tsvk, eras); break;
    }
    if (k == 0 && s_reg > 25) {
      P(kLamp[24], 0);
      P(OTK1, 0); P(OTK2, 0); P(OTK3, 0);
      s_run = 0; s_reg = 0;
    }
    if (start > 0 && search > 0) {
      lamps_off();
      s_run = 0; s_reg = -2;
    }
    if (s_run == 1) s_reg = s_reg + passed * 3;

    const double demf_tang = std::max(bdg_tet[0], ra_tet[0]) + std::max(bdg_tet[1], ra_tet[1]) + std::max(bdg_tet[2], ra_tet[2]);
    const double demf_kren = std::max(bdg_gam[0], ra_gam[0]) + std::max(bdg_gam[1], ra_gam[1]) + std::max(bdg_gam[2], ra_gam[2]);
    const double demf_kurs = std::max(bdg_psi[0], ra_psi[0]) + std::max(bdg_psi[1], ra_psi[1]) + std::max(bdg_psi[2], ra_psi[2]);
    const double tet_res = vote(G(D_gyro_mgv_contr_pitch), G(D_gyro_ahz_pitch_int_L), G(D_gyro_ahz_pitch_int_R), 8, f_mgv_tet);
    const double gam_res = vote(G(D_gyro_mgv_contr_roll), G(D_bkk_pkp_roll_left), G(D_bkk_pkp_roll_right), 10, f_mgv_gam);
    P(D_bkk_bkk_pitch, tet_res);
    P(D_bkk_bkk_roll, gam_res);
    demp(demp1_timer, demf_tang > 1 || !power, passed);
    demp(demp2_timer, demf_kren > 1 || !power, passed);
    demp(demp3_timer, demf_kurs > 1 || !power, passed);
    demp_out(demp1_timer, D_failures_absu_damp_pitch_fail);
    demp_out(demp2_timer, D_failures_absu_damp_roll_fail);
    demp_out(demp3_timer, D_failures_absu_damp_yaw_fail);
    P(D_failures_absu_contr_roll_fail, b2i(m_mgv_gam_sau.sum() > 1));
    P(D_failures_absu_bap_roll_fail, b2i(m_bap_gam.sum() > 1));
    P(D_failures_absu_contr_pitch_fail, b2i(m_mgv_tet_sau.sum() > 1 || G(ute_mem[0]) + G(ute_mem[1]) > 1));
    P(D_failures_absu_bap_pitch_fail, b2i(m_bap_tet.sum() > 1));
    if (G(D_absu_roll_sub_mode) == 6 && stu_gam[0] + stu_gam[1] + stu_gam[2] > 0) stu_gam[0] = stu_gam[1] = stu_gam[2] = 1;
    if (G(D_absu_pitch_sub_mode) == 5 && stu_tet[0] + stu_tet[1] + stu_tet[2] > 0) stu_tet[0] = stu_tet[1] = stu_tet[2] = 1;
    P(D_failures_absu_calc_roll_fail, b2i(stu_gam[0] + stu_gam[1] + stu_gam[2] > 1 || m_mgv_gam.sum() > 1 || stu_check > 0 ||
                                          m_bns_gam.sum() > 1));
    P(D_failures_absu_calc_pitch_fail, b2i(stu_tet[0] + stu_tet[1] + stu_tet[2] > 1 || m_mgv_tet.sum() > 1 || stu_check > 0 ||
                                           m_bns_tet.sum() > 1));
    P(D_failures_absu_calc_toga_fail, b2i(vu[0] + vu[1] + vu[2] > 1 || m_mgv_tet.sum() > 1 || vkv2_mem > 0 || vu_check > 0));
    const double vl = v_left(), vr = v_right();
    if (std::fabs(vl - vr) > 10 && vl + vr > 100) vkv2_mem = 1;
    P(D_failures_absu_alt_fail, b2i(vkv_mem > 0));
    P(D_failures_absu_speed_fail, b2i(vkv2_mem > 0));
    if (m_mgv_tet_sau.sum() > 1) at[2] = 1;
    if (G(D_absu_at_fail_signal) > 0) { at[0] = 1; at[1] = 1; }
    if (at[0] + at[1] > 1 || at[2] > 0) { P(D_failures_absu_at_fail, 1); at[0] = 1; at[1] = 1; }
    else P(D_failures_absu_at_fail, 0);
    P(D_failures_absu_at1_fail, at[0]);
    P(D_failures_absu_at2_fail, at[1]);
    rel_trim_elv.put(G(ute_mem[0]) + G(ute_mem[1]) > 1 ? 6 : 0);
    P(D_failures_bshu_tet_fail, b2i(m_bshu_tet.sum() > 1));
    P(D_failures_bshu_gam_fail, b2i(m_bshu_gam.sum() > 1));
    P(D_failures_bns_tet_fail, b2i(m_bns_tet.sum() > 1));
    P(D_failures_bns_gam_fail, b2i(m_bns_gam.sum() > 1));
    if (!at_on) at[0] = at[1] = at[2] = 0;
    if (!stu_roll_on) { stu_gam[0] = stu_gam[1] = stu_gam[2] = 0; stu_tet[0] = stu_tet[1] = stu_tet[2] = 0; }
  } else {
    for (int i = 0; i < 3; i++) { ra_tet[i] = ra_gam[i] = ra_psi[i] = 0; }
    for (int i = 0; i < 3; i++) bdg_tet[i] = rfail();
    for (int i = 0; i < 3; i++) bdg_gam[i] = rfail();
    for (int i = 0; i < 3; i++) bdg_psi[i] = rfail();
    for (int i = 0; i < 3; i++) bap_tet[i] = rfail();
    for (int i = 0; i < 3; i++) bap_gam[i] = rfail();
    vkv_mem = rfail();
    vkv2_mem = 0; vu[0] = 0; vu[1] = 0; vu[2] = rfail();
    for (int i = 0; i < 3; i++) { stu_tet[i] = 0; stu_gam[i] = 0; }
    at[0] = rfail(); at[1] = rfail(); at[2] = 0;
    for (int i = 0; i < 3; i++) { mgv_tet[i] = 0; P(f_mgv_tet[i], 0); }
    for (int i = 0; i < 3; i++) { mgv_gam[i] = 0; P(f_mgv_gam[i], 0); }
    for (int i = 0; i < 3; i++) { mgv_tet_sau[i] = 0; mgv_gam_sau[i] = 0; }
    P(ute_mem[0], 0); P(ute_mem[1], 0);
    for (int i = 0; i < 3; i++) P(bshu_tet_mem[i], rfail());
    for (int i = 0; i < 3; i++) P(bshu_gam_mem[i], rfail());
    lamps_off();  // xp154 also pulses ute and mgv_gam2 (1 then 0) in the same frame: net 0
    P(D_failures_bns_tet_fail, 1);
    P(D_failures_bns_gam_fail, 1);
    P(D_failures_absu_damp_pitch_fail, 0);
    P(D_failures_absu_damp_roll_fail, 0);
    P(D_failures_absu_damp_yaw_fail, 0);
    P(D_failures_absu_work_state, 0);
    s_run = 0; s_reg = -2;
  }
}
}}}
