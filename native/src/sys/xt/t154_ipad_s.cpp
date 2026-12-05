// xp154 plugins/xtlua/scripts/T154.ipad_s (worker script, runs after init/scripts): the iPad EFB ICAO keyboard
// (t154_efb/efb_key_a..z: write the letter number into icao field kbd_select, then step to the next field), wxr_req
// (closes the keyboard) and after_physics icao(): fork_dep / fork_arr / wx_icao strings from the 12 letter fields.
// T154.ipad (EFB stream, src/sys/efb/ipad.cpp) creates these commands with nil handlers; this worker supplies them
// (replace_command in xp154).
// calc_fork reads X-Plane's CIFP files (Custom Data/CIFP/<icao>.dat) and the aircraft's mag_dec.dat: there is no such
// data in MSFS. In xp154 a missing CIFP file makes the handler fail (io.close(nil)) with fork_result unchanged, which is
// what happens here for every airport (status/XTLUA.md).
#include "xt.h"

namespace t154 {
namespace xt {
namespace {

const D F[12] = {D_simc_t154_efb_fork_dep1, D_simc_t154_efb_fork_dep2, D_simc_t154_efb_fork_dep3, D_simc_t154_efb_fork_dep4,
                 D_simc_t154_efb_fork_arr1, D_simc_t154_efb_fork_arr2, D_simc_t154_efb_fork_arr3, D_simc_t154_efb_fork_arr4,
                 D_simc_t154_efb_wx_icao1,  D_simc_t154_efb_wx_icao2,  D_simc_t154_efb_wx_icao3,  D_simc_t154_efb_wx_icao4};

void key(int letter, int phase) {
  const D POP = D_simc_t154_efb_kbp_popup, SEL = D_simc_t154_efb_kbp_select;
  if (phase == 0) {
    if (xg(POP) > 0) {
      const double s = xg(SEL);
      for (int i = 1; i <= 12; i++) if (s == i) xs(F[i - 1], letter);
    }
  } else if (phase == 2) {
    const double s = xg(SEL);
    if ((s > 0 && s < 4) || (s > 4 && s < 8) || (s > 8 && s < 12)) xs(SEL, s + 1);
    else xs(SEL, 0);
  }
}
#define KEY(L, N) void key_##L(int ph, double) { key(N, ph); }
KEY(a, 1) KEY(b, 2) KEY(c, 3) KEY(d, 4) KEY(e, 5) KEY(f, 6) KEY(g, 7) KEY(h, 8) KEY(i, 9) KEY(j, 10) KEY(k, 11) KEY(l, 12)
KEY(m, 13) KEY(n, 14) KEY(o, 15) KEY(p, 16) KEY(q, 17) KEY(r, 18) KEY(s, 19) KEY(t, 20) KEY(u, 21) KEY(v, 22) KEY(w, 23)
KEY(x, 24) KEY(y, 25) KEY(z, 26)
#undef KEY

void calc_fork(int, double) {}   // no CIFP / mag_dec data in MSFS (see top)
void wxr_req(int phase, double) {
  if (phase == 2) { xs(D_simc_t154_efb_kbp_popup, 0); xs(D_simc_t154_efb_kbp_select, 0); }
}

// letters[i] .. letters[j] ..: a field of 0 (allowed by the > -1 test of dep / arr) indexes nil and the concat raises a
// Lua error, which ends after_physics for this frame
void icao() {
  double v[12];
  for (int i = 0; i < 12; i++) { v[i] = std::floor(xg(F[i])); xs(F[i], v[i]); }
  const DS OUT[3] = {DS_simc_t154_efb_fork_dep, DS_simc_t154_efb_fork_arr, DS_simc_t154_efb_wx_icao};
  for (int w = 0; w < 3; w++) {
    const double lo = w < 2 ? -1 : 0;   // dep / arr: > -1, wx: > 0
    const double *c = v + 4 * w;
    bool ok = true;
    for (int i = 0; i < 4; i++) if (!(c[i] > lo && c[i] < 27)) ok = false;
    if (!ok) continue;
    char s[5];
    for (int i = 0; i < 4; i++) {
      if (c[i] < 1) return;   // letters[0] = nil: Lua error
      s[i] = (char)('A' + (int)c[i] - 1);
    }
    s[4] = 0;
    sets(OUT[w], s);
  }
}

void chunk() {
  for (int i = 0; i < 12; i++) xs(F[i], 1);
  sets(DS_simc_t154_efb_fork_dep, "");
  sets(DS_simc_t154_efb_fork_arr, "");
  sets(DS_simc_t154_efb_wx_icao, "");
  static const XCmd K[26] = {key_a, key_b, key_c, key_d, key_e, key_f, key_g, key_h, key_i, key_j, key_k, key_l, key_m,
                             key_n, key_o, key_p, key_q, key_r, key_s, key_t, key_u, key_v, key_w, key_x, key_y, key_z};
  char name[] = "t154_efb/efb_key_a";
  for (int i = 0; i < 26; i++) { name[sizeof(name) - 2] = (char)('a' + i); xcmd_name(name, K[i]); }
  xcmd_name("t154_efb/calc_fork", calc_fork);
  xcmd_name("t154_efb/wxr_req", wxr_req);
}

}  // namespace
T154_XT_SCRIPT(ipad_s, "T154.ipad_s", P_W_IPAD_S, chunk, nullptr, nullptr, icao)
}  // namespace xt
}  // namespace t154
