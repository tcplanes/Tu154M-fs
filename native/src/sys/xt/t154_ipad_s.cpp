#include <cstring>
#include "xt.h"
#include "../avx/navdb.h"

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

// Convergence (fork) for the tablet: airports from the simulator's airport list, variation from mag_dec.dat (east +):
//   fork = var_dep - var_arr - (lon_dep - lon_arr) * sin(mean lat); the destination elevation also goes to the QFE page.
bool icao_of(int w, char *out) {
  for (int i = 0; i < 4; i++) {
    const int c = (int)std::floor(xg(F[4 * w + i]));
    if (c < 1 || c > 26) return false;
    out[i] = (char)('A' + c - 1);
  }
  out[4] = 0;
  return true;
}
const avx::navdb::Rec *airport(const char *icao) {
  const int ref = avx::navdb::find(nullptr, icao, nullptr, nullptr, nullptr, avx::navdb::T_AIRPORT);
  const avx::navdb::Rec *r = ref >= 0 ? avx::navdb::rec(ref) : nullptr;
  return r && (r->type & avx::navdb::T_AIRPORT) && std::strcmp(r->id, icao) == 0 ? r : nullptr;
}
void calc_fork(int phase, double) {
  if (phase != 0) return;
  char dep[5], arr[5];
  if (!icao_of(0, dep) || !icao_of(1, arr)) return;
  const avx::navdb::Rec *a = airport(dep), *b = airport(arr);
  double va = 0, vb = 0;
  if (!a || !b || !avx::navdb::magvar(a->lat, a->lon, &va) || !avx::navdb::magvar(b->lat, b->lon, &vb)) {
    log("efb fork: %s %s not available (airports %d/%d, nav data %d)", dep, arr, a != nullptr, b != nullptr, avx::navdb::xplm_ready());
    return;
  }
  double dlon = a->lon - b->lon;
  if (dlon > 180) dlon -= 360; else if (dlon < -180) dlon += 360;   // shorter way round the antimeridian
  const double fork = va - vb - dlon * std::sin((a->lat + b->lat) * 0.5 * M_PI / 180);
  xs(D_simc_t154_efb_fork_result, fork);
  xs(D_simc_t154_efb_qfe_elev, std::floor(b->elev_m / 0.3048 * 0.2) * 5);
  log("efb fork: %s var %.2f, %s var %.2f, dlon %.2f -> %.2f deg", dep, va, arr, vb, -dlon, fork);
}
void wxr_req(int phase, double) {
  if (phase == 2) { xs(D_simc_t154_efb_kbp_popup, 0); xs(D_simc_t154_efb_kbp_select, 0); }
}

void icao() {
  double v[12];
  for (int i = 0; i < 12; i++) { v[i] = std::floor(xg(F[i])); xs(F[i], v[i]); }
  const DS OUT[3] = {DS_simc_t154_efb_fork_dep, DS_simc_t154_efb_fork_arr, DS_simc_t154_efb_wx_icao};
  for (int w = 0; w < 3; w++) {
    const double lo = w < 2 ? -1 : 0;
    const double *c = v + 4 * w;
    bool ok = true;
    for (int i = 0; i < 4; i++) if (!(c[i] > lo && c[i] < 27)) ok = false;
    if (!ok) continue;
    char s[5];
    for (int i = 0; i < 4; i++) {
      if (c[i] < 1) return;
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

}
T154_XT_SCRIPT(ipad_s, "T154.ipad_s", P_W_IPAD_S, chunk, nullptr, nullptr, icao)
}
}
