// Tu-154M native - avionics debug log (03/12, LOG). Exe only (T154_BRIDGE): watches avionics mode / flag / alignment
// datarefs and logs every change as a DEBUG line in its avionics category of the log window (absu, tks, instruments,
// nvu, uns1, radios, tcas, taws, radar). Rate limit: at most one line per variable per 0.5 s; changes in between are
// folded into the next line ("+N changes"). Reads only; runs after every other system (order 1005).
#if defined(T154_BRIDGE)
#include "../../core/logx.h"
#include "../../gen/drefs.gen.h"
#include "../../core/t154.h"
#include <cmath>

namespace t154 {
namespace avx {
namespace dbglog {
namespace {

struct W { D id; const char *cat, *name; };
#define V(cat, id) {D_##id, cat, #id}
const W WATCH[] = {
  V("absu", absu_roll_main_mode), V("absu", absu_roll_sub_mode), V("absu", absu_pitch_main_mode),
  V("absu", absu_pitch_sub_mode), V("absu", absu_stu_mode), V("absu", absu_absu_pnp_mode_1),
  V("absu", absu_absu_pnp_mode_2), V("absu", absu_absu_roll_flag), V("absu", absu_absu_pitch_flag),
  V("absu", absu_absu_fail_signal), V("absu", absu_at_fail_signal), V("absu", absu_toga_comm),
  V("absu", absu_power_27), V("absu", absu_use_second_nav),
  V("tks", switchers_ovhd_tks_mode), V("tks", lights_tks_mode_lit_gpk), V("tks", lights_tks_mode_lit_mk),
  V("tks", lights_tks_mode_lit_ak), V("tks", lights_small_tks_main_fail), V("tks", lights_small_tks_contr_fail),
  V("tks", gyro_mgv_contr_flag), V("tks", switchers_ovhd_tks_on_1), V("tks", switchers_ovhd_tks_on_2),
  V("instruments", gauges_alt_radioalt_flag_left), V("instruments", gauges_alt_radioalt_flag_right),
  V("instruments", gauges_alt_vbe_mode_left), V("instruments", gauges_alt_vbe_mode_right),
  V("instruments", gauges_speed_speed_mid_flag),
  V("nvu", nvu_nvu_mode), V("nvu", nvu_pa3_mode), V("nvu", nvu_diss_mode), V("nvu", lights_nvu_fail),
  V("nvu", lights_nvu_1_active), V("nvu", lights_nvu_2_active), V("nvu", lights_nvu_vor_automat),
  V("uns1", uns_power), V("uns1", uns_lnav_valid), V("uns1", uns_nav_src), V("uns1", uns_dl_status),
  V("radios", radio_nav1_cs_flag), V("radios", radio_nav2_cs_flag), V("radios", radio_nav1_gs_flag),
  V("radios", radio_nav2_gs_flag), V("radios", switchers_ovhd_rsbn_on), V("radios", switchers_ovhd_kln_on),
  V("radios", gtn750_power), V("radios", anim_show_gns),
  V("tcas", simc_tcas2000_mode), V("tcas", tcas_xpdr_int_mode),
  V("taws", taws_mode_set), V("taws", taws_disp_rdy), V("taws", failures_taws_fail),
  V("radar", radar_mode_set), V("radar", anim_kav_mode), V("radar", failures_radar_fail),
};
#undef V
constexpr int N = sizeof WATCH / sizeof WATCH[0];
constexpr double GAP = 0.5;   // s between two lines of one variable

struct S { double logged, last_t; int pend; double from; };
S st[N];
bool base = false;

// steps below 0.05 are ignored so slow analog ramps of a lamp / flag do not spam
bool differs(double a, double b) { return std::fabs(a - b) >= 0.05; }

void init() { base = false; }
void update() {
  double t = run_time();
  if (!base) {
    for (int i = 0; i < N; i++) st[i] = {get(WATCH[i].id), -1e9, 0, 0};
    base = true;
    logx(LOGL_DEBUG, "absu", "avionics watch: %d mode / flag datarefs (changes logged as debug, 0.5 s per variable)", N);
    return;
  }
  for (int i = 0; i < N; i++) {
    S &s = st[i];
    double v = get(WATCH[i].id);
    bool ch = differs(v, s.logged);
    if (ch && !s.pend) { s.from = s.logged; }
    if (ch) s.logged = v, s.pend++;
    if (s.pend && t - s.last_t >= GAP) {
      if (s.pend > 1) logx(LOGL_DEBUG, WATCH[i].cat, "%s %g -> %g (+%d changes)", WATCH[i].name, s.from, s.logged, s.pend - 1);
      else logx(LOGL_DEBUG, WATCH[i].cat, "%s %g -> %g", WATCH[i].name, s.from, s.logged);
      s.pend = 0;
      s.last_t = t;
    }
  }
}

}  // namespace
}  // namespace dbglog
}  // namespace avx
}  // namespace t154

T154_SYSTEM(avx_dbglog, 1005, ::t154::avx::dbglog::init, ::t154::avx::dbglog::update)
#endif
