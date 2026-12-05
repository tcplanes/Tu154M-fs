// Tu-154M native GFX: main_panel/radar/radar.lua components (GROZA screen overlays on the panel texture, radar
// {0,0,2048,2048} size 2048): drift masks, black sector arcs, green range-sign arcs (far / med / near), sweep line,
// brightness, outer round edge, per-degree alpha decay mask (arc_alpha_decay, 203 x 1.2 deg) and the full blanking arc.
// Not drawn in the GTN750+KAV layout (kav_mode == 1, wxr_kav draws there). State: avx::radar_screen() (AVX).
// The radar picture under the masks is X-Plane's EFIS weather radar in xp154 (no counterpart drawn here).
#include "screens.h"
#include "widgets.h"
#include "../sys/avx/avx_screens.h"
#include <cmath>

namespace t154 {
namespace scr_groza {

static int mask_drift, mask_drift2, line_img;
static g::Ref kav_mode;
static const float PX = 307, PY = 1600;

static void init() {
  mask_drift = g::image_part(g::image("main_panel/radar/radar_mask_drift.png"), 0, 0, 256, 256);
  mask_drift2 = g::image_part(g::image("main_panel/radar/radar_mask_drift2.png"), 0, 0, 256, 256);
  line_img = g::image_part(g::image("main_panel/radar/radar_line.png"), 0, 0, 512, 512);
  kav_mode.bind("tu154b2/custom/anim/kav_mode");
}

// arc_LIT: drawArc(x, y, rad_1, rad_2, a_1, a_2, colour)
static inline void arcl(float r1, float r2, double a1, double a2, g::Col c) { g::arc(PX, PY, r1, r2, (float)a1, (float)a2, c); }

static void draw() {
  if (kav_mode.v() == 1) return;
  const avx::RadarScreen &R = avx::radar_screen();
  bool blank = R.blanking_timer < 10;
  // drift masks (needleLit {27,1320,560,560})
  if (R.mode == 4) {
    w::needle(mask_drift, (float)R.brg, 27, 1320, 560, 560, g::rgba(1, 1, 1, (float)std::fmin(1, R.drift_fade_tmr)));
    w::needle(mask_drift2, (float)R.brg, 27, 1320, 560, 560, g::rgba(1, 1, 1, (float)(1 - R.flicker)));
  }
  if (blank) {
    for (int k = 0; k < 4; k++) arcl(0, 140, 192 - R.arc_ang[k], R.arc_ang[k] - R.arc_ang2[k], g::BLACK);
    // (the mode == 5 range blend arc of xp154 is never visible: rls mode is 0..4)
    g::Col s = g::rgba(0.39f, 1, 0.41f, (float)std::fmax(0, R.sign_brt - R.drift_fade_tmr));
    static const float FAR[4] = {251, 215, 179, 142}, MED[5] = {270, 215, 161, 106, 52}, NEAR[3] = {270, 179, 88};
    for (float r : FAR) for (int k = 0; k < 4; k++) arcl(r, r - 1, 192 - R.ang_far[k], R.ang_far[k] - R.ang_far2[k], s);
    for (float r : MED) for (int k = 0; k < 4; k++) arcl(r, r - 1, 192 - R.ang_med[k], R.ang_med[k] - R.ang_med2[k], s);
    for (float r : NEAR) for (int k = 0; k < 4; k++) arcl(r, r - 1, 192 - R.ang_near[k], R.ang_near[k] - R.ang_near2[k], s);
  }
  // sweep line: radar.lua sweep - 2*(sweep_dir == -1) + 2*(sweep_dir == 1) (AVX RadarScreen.sweep_dir, GFX-3)
  if (R.power && R.mode > 0 && R.mode < 4 && R.mode_timer > 0.05) {
    double sw = R.sweep - 2 * (R.sweep_dir == -1) + 2 * (R.sweep_dir == 1);
    w::needle(line_img, (float)std::fmax(-101, std::fmin(101, sw)), 27, 1320, 560, 560);
  }
  g::rect(65, 1541, 476, 340, g::rgba(0, 0, 0, (float)(1 - R.brightness)));   // rectangle_ctr brightness
  arcl(274, 400, -10, 200, g::BLACK);                                           // round edge at the top
  if (blank) {
    for (int i = 0; i < 203; i++) {
      float a = (float)R.mask_arr[i];
      if (a > 0) arcl(0, 400, -11.5 + i, 1.2, g::rgba(0, 0, 0, a));
    }
  } else {
    arcl(0, 400, -15, 205, g::BLACK);
  }
}

T154_SCREEN(groza, scr::PANEL, 145, init, draw)

}  // namespace scr_groza
}  // namespace t154
