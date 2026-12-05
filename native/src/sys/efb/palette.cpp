// Tu-154M native EFB: logic of xp154 panels_2d/palette_2d.lua (the 2D speed card popup). The popup itself is N/A in MSFS
// (CORE GFX-6), but its update() publishes values other systems read every frame:
//   tu154b2/custom/misc/weight_actual, misc/cg_pos_actual   (EFB speeds app, T154.ipad perf calc, crew callouts)
//   tu154b2/custom/speeds/v1|vr|v2 _15|_28                  (ipad efb_to_calc, crew_talk, checklists)
// Speed tables: RLE fig. 7.3.1 / 7.3.2 (VR, V2) and the TU-154M-CE card (V1), as in palette_2d.lua (2026-11-17 RC7).
// The METAR part (t154_efb/wxr_req) is XTLUA's ipad_s, not here.
#include <cmath>
#include "efb.h"

namespace t154 {
namespace efb {

struct PT { double x, y; };
static double interp(const PT *t, int n, double v) {   // functions.lua interpolate(): linear, clamped at the ends
  if (v <= t[0].x) return t[0].y;
  for (int i = 1; i < n; i++)
    if (v <= t[i].x) return t[i - 1].y + (t[i].y - t[i - 1].y) * (v - t[i - 1].x) / (t[i].x - t[i - 1].x);
  return t[n - 1].y;
}
static const PT V1_28[] = {{70, 205}, {75, 210}, {80, 220}, {85, 230}, {90, 235}, {95, 240}, {100, 250}, {120, 250}};
static const PT VR_28[] = {{70, 213}, {75, 220}, {80, 227}, {85, 234}, {90, 242}, {95, 249}, {100, 256}, {105, 263}, {120, 263}};
static const PT V2_28[] = {{70, 234}, {75, 242}, {80, 250}, {85, 258}, {90, 265}, {95, 273}, {100, 281}, {105, 289}, {120, 289}};
static const PT V1_15[] = {{70, 220}, {75, 230}, {80, 235}, {85, 245}, {90, 250}, {95, 260}, {100, 270}, {120, 270}};
static const PT VR_15[] = {{70, 227}, {75, 235}, {80, 243}, {85, 251}, {90, 259}, {95, 266}, {100, 274}, {105, 282}, {120, 282}};
static const PT V2_15[] = {{70, 245}, {75, 253}, {80, 262}, {85, 270}, {90, 278}, {95, 286}, {100, 294}, {105, 302}, {120, 302}};
#define N_(t) (int)(sizeof t / sizeof t[0])

static D d_cg, d_w, d_v1_15, d_vr_15, d_v2_15, d_v1_28, d_vr_28, d_v2_28;
static SimH h_total, h_cgz;
static double sp[6];   // v1_15 vr_15 v2_15 v1_28 vr_28 v2_28 ("---" = 0 until the first weight in range, as xp154's set of a string)

static void init() {
  d_cg = dr("tu154b2/custom/misc/cg_pos_actual"); d_w = dr("tu154b2/custom/misc/weight_actual");
  d_v1_15 = dr("tu154b2/custom/speeds/v1_15"); d_vr_15 = dr("tu154b2/custom/speeds/vr_15"); d_v2_15 = dr("tu154b2/custom/speeds/v2_15");
  d_v1_28 = dr("tu154b2/custom/speeds/v1_28"); d_vr_28 = dr("tu154b2/custom/speeds/vr_28"); d_v2_28 = dr("tu154b2/custom/speeds/v2_28");
  h_total = sim_h("sim/flightmodel/weight/m_total", -1);
  h_cgz = sim_h("sim/flightmodel2/misc/cg_offset_z", -1);
  for (double &v : sp) v = 0;
}
static void update() {
  double w = sim(h_total);
  double cg = 45.0 + sim(h_cgz) / 0.052845;   // _cgZ 73.104 ft = 45 % MAC, MAC 5.2845 m
  double wt = std::floor(w / 100) / 10;
  if (wt >= 70 && wt <= 120) {
    sp[0] = std::floor(interp(V1_15, N_(V1_15), wt)); sp[1] = std::floor(interp(VR_15, N_(VR_15), wt));
    sp[2] = std::floor(interp(V2_15, N_(V2_15), wt)); sp[3] = std::floor(interp(V1_28, N_(V1_28), wt));
    sp[4] = std::floor(interp(VR_28, N_(VR_28), wt)); sp[5] = std::floor(interp(V2_28, N_(V2_28), wt));
  } else if (wt < 70) {   // below 70 t the RLE charts' 70 t values
    sp[0] = 220; sp[1] = 227; sp[2] = 245; sp[3] = 205; sp[4] = 213; sp[5] = 234;
  }
  set(d_cg, cg); set(d_w, w);
  set(d_v1_15, sp[0]); set(d_vr_15, sp[1]); set(d_v2_15, sp[2]);
  set(d_v1_28, sp[3]); set(d_vr_28, sp[4]); set(d_v2_28, sp[5]);
}
T154_SYSTEM(efb_palette, 279, init, update)

}  // namespace efb
}  // namespace t154
