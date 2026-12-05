// Tu-154M native, AVX: Kontur ND flight plan provider (requests_CORE_GFX.md GFX-2). xp154's nav_draw.lua projected the
// X-Plane FMS entries; in the MSFS build the flight plan is the UNS-1 route of the NAV SOURCE FMS (uns_fms2 fms_nav_id):
// its waypoint items in order, entry i 0-based. Own file so that the GFX hook (scr_nav.cpp) is the only extra link need.
#include "uns_pg.h"
#include "../../gfx/screens.h"
#include "avx_screens.h"

namespace t154 {
namespace avx {
namespace uns {

static int nd_k[MAXI], nd_n = 0, nd_id = 1;
static int nd_count() {
  nd_id = fms_nav_id();
  FmsWith w(nd_id);
  nd_n = 0;
  if (!PWR.on) return 0;
  for (int k = 1; k <= FPL.n; k++) if (IT(k).t == IT_WPT) nd_k[nd_n++] = k;
  return nd_n;
}
static bool nd_entry(int i, double *lat, double *lon, const char **name) {
  if (i < 0 || i >= nd_n) return false;
  FmsWith w(nd_id);
  if (nd_k[i] > FPL.n) return false;
  const Wpt &p = IT(nd_k[i]).w;
  *lat = p.lat; *lon = p.lon; *name = p.id.c();   // the item outlives the draw call (static FMS instances)
  return true;
}
static const ::t154::scr::NdFms kNd = {nd_count, nd_entry};
// pointer store only (no sim / file call): allowed in a static constructor
static struct NdReg { NdReg() { ::t154::scr::set_nd_fms(&kNd); } } nd_reg;

}  // namespace uns
}  // namespace avx
}  // namespace t154

namespace t154 {
namespace avx {
static UnsScreen gUS;
const UnsScreen &uns_screen() {
  for (int u = 0; u < 2; u++) { gUS.cdu[u] = &uns_cdu_view(u + 1); gUS.cdu_serial[u] = uns_cdu_serial(u + 1); }
  gUS.mfd = &mfd_screen();
  gUS.mfd_src = uns::mfd_src_id();
  gUS.nav_src = uns::fms_nav_id();
  return gUS;
}
}  // namespace avx
}  // namespace t154
