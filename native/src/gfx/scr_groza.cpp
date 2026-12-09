#include "screens.h"
#include "widgets.h"
#include "../sys/avx/avx_screens.h"
#include "mapview.h"
#include <cmath>
#include <cstdint>

namespace t154 {
namespace scr_groza {

static int mask_drift, mask_drift2, line_img;
static g::Ref kav_mode, rls_dist, rls_tilt, rls_contr;
static const float PX = 307, PY = 1600;

static void init() {
  mask_drift = g::image_part(g::image("main_panel/radar/radar_mask_drift.png"), 0, 0, 256, 256);
  mask_drift2 = g::image_part(g::image("main_panel/radar/radar_mask_drift2.png"), 0, 0, 256, 256);
  line_img = g::image_part(g::image("main_panel/radar/radar_line.png"), 0, 0, 512, 512);
  kav_mode.bind("tu154b2/custom/anim/kav_mode");
  rls_dist.bind("tu154b2/custom/switchers/console/rls_distance");
  rls_tilt.bind("tu154b2/custom/switchers/console/rls_tilt");
  rls_contr.bind("tu154b2/custom/switchers/console/rls_contr");
}

static inline void arcl(float r1, float r2, double a1, double a2, g::Col c) { g::arc(PX, PY, r1, r2, (float)a1, (float)a2, c); }

static void picture(const avx::RadarScreen &R) {
  if (!R.power || R.mode < 1 || R.mode > 3 || R.mode_timer < 0.5) return;
  static const double KM[7] = {30, 30, 30, 50, 125, 250, 375};
  int ri = (int)rls_dist.v(); if (ri < 0) ri = 0; if (ri > 6) ri = 6;
  mapview::WxCfg c;
  c.range_nm = KM[ri] / 1.852;
  c.tilt_deg = rls_tilt.v() - 40 * (R.mode == 1);
  c.gain = R.mode == 1 ? 1 + 2 * rls_contr.v() : R.mode == 3 ? 1.5 : 1;
  c.cone_deg = 208;
  c.palette = R.mode == 3 ? 2 : 1;
  c.v2 = R.mode == 1;
  int img = mapview::wxr(c);
  if (!img) return;
  const float Rr = 270;
  float a = (float)std::fmin(1, R.mode_timer / 2) * (float)(0.3 + 0.7 * R.contrast);
  for (int i = 0; i < 203; i++) {
    float glow = 1 - 0.86f * (float)std::fmin(1.0, R.mask_arr[i] / 0.2);
    mapview::draw_wedge(img, PX, PY + Rr / 2, 2 * Rr, Rr, PX, PY, Rr + 2, (float)(-11.5 + i), 1.25f, g::rgba(0.66f, 1, 0.8f, a * glow));
  }
}

static void speckle(const avx::RadarScreen &R) {
  if (!R.power || R.mode < 1 || R.mode > 3 || R.mode_timer < 0.5) return;
  static uint32_t frame = 0; frame++;
  const float k = (float)(0.35 + 0.65 * R.contrast);
  for (int i = 0; i < 203; i++) {
    double age = R.mask_arr[i] / 0.125;
    if (age > 0.7) continue;
    float f = (float)(1 - age / 0.7);
    int n = (int)(9 * f);
    double a0 = (-11.5 + i) * M_PI / 180;
    for (int j = 0; j < n; j++) {
      uint32_t h = (uint32_t)(i * 7919 + j * 104729) ^ (frame * 2654435761u); h ^= h >> 13; h *= 0x5bd1e995; h ^= h >> 15;
      float r = 22 + (h & 1023) / 1023.f * 248, da = (float)(((h >> 10) & 255) / 255.0 * 1.2 * M_PI / 180);
      float x = PX + r * (float)std::cos(a0 + da), y = PY + r * (float)std::sin(a0 + da);
      g::rect(x - 0.75f, y - 0.75f, 1.5f, 1.5f, g::rgba(0.6f, 1, 0.75f, f * k * (0.35f + 0.5f * ((h >> 18) & 7) / 7.f)));
    }
  }
}

static void draw() {
  if (kav_mode.v() == 1) return;
  const avx::RadarScreen &R = avx::radar_screen();
  picture(R);
  speckle(R);
  bool blank = R.blanking_timer < 10;
  if (R.mode == 4) {
    w::needle(mask_drift, (float)R.brg, 27, 1320, 560, 560, g::rgba(1, 1, 1, (float)std::fmin(1, R.drift_fade_tmr)));
    w::needle(mask_drift2, (float)R.brg, 27, 1320, 560, 560, g::rgba(1, 1, 1, (float)(1 - R.flicker)));
  }
  if (blank) {
    for (int k = 0; k < 4; k++) arcl(0, 140, 192 - R.arc_ang[k], R.arc_ang[k] - R.arc_ang2[k], g::BLACK);
    g::Col s = g::rgba(0.62f, 1, 0.75f, (float)std::fmax(0, R.sign_brt - R.drift_fade_tmr));
    static const float FAR[4] = {251, 215, 179, 142}, MED[5] = {270, 215, 161, 106, 52}, NEAR[3] = {270, 179, 88};
    for (float r : FAR) for (int k = 0; k < 4; k++) arcl(r, r - 1, 192 - R.ang_far[k], R.ang_far[k] - R.ang_far2[k], s);
    for (float r : MED) for (int k = 0; k < 4; k++) arcl(r, r - 1, 192 - R.ang_med[k], R.ang_med[k] - R.ang_med2[k], s);
    for (float r : NEAR) for (int k = 0; k < 4; k++) arcl(r, r - 1, 192 - R.ang_near[k], R.ang_near[k] - R.ang_near2[k], s);
  }
  if (R.power && R.mode > 0 && R.mode < 4 && R.mode_timer > 0.05) {
    double sw = R.sweep - 2 * (R.sweep_dir == -1) + 2 * (R.sweep_dir == 1);
    w::needle(line_img, (float)std::fmax(-101, std::fmin(101, sw)), 27, 1320, 560, 560);
  }
  g::rect(65, 1541, 476, 340, g::rgba(0, 0, 0, (float)(1 - R.brightness)));
  arcl(274, 400, -10, 200, g::BLACK);
  arcl(0, 400, 188, 164, g::BLACK);
  if (blank) {
    for (int i = 0; i < 203; i++) {
      float a = 0.86f * (float)std::fmin(1.0, R.mask_arr[i] / 0.2);
      if (a > 0) arcl(0, 400, -11.5 + i, 1.2, g::rgba(0, 0, 0, a));
    }
  } else {
    arcl(0, 400, -15, 205, g::BLACK);
  }
}

T154_SCREEN(groza, scr::PANEL, 145, init, draw)

}
}
