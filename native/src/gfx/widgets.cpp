// Tu-154M native GFX: generic SASL components (see widgets.h), ported line by line.
#include "widgets.h"
#include <cmath>

namespace t154 {
namespace w {

void digitstape(int img, float x, float y, float w, float h, double value, int digits, int frac, bool leading, bool sign,
                bool allowNonRound) {
  int iw, ih;
  if (!g::tex_size(img, iw, ih)) return;
  float tileW = (float)iw, tileH = ih / 14.f;
  double v = std::fabs(value) * std::pow(10.0, frac);
  if (allowNonRound) v = std::floor(v + 0.5);
  float posX = x + w - tileW + 15;
  float digitW = (tileW + h) * 0.35f - 4, digitH = (tileH + h) * 0.35f;
  if (frac > 0) {
    float ty = 13 * tileH;
    g::tex_part(img, posX - tileW * frac, y, tileW, 100, 0, ty, 1, tileH);   // xp154 "TODO: fix frac drawing" kept
  }
  double prev = 0;
  int n = digits;
  if (sign) n--;
  for (int i = 1; i <= n; i++) {
    double d = std::fmod(v, 10.0);
    if (prev > 9.5) d += 1;
    prev = d;
    v = std::floor(v / 10);
    float ty = (float)((10 - d + 1) * tileH);
    ty = ih - ty - 14;
    g::tex_part(img, posX, y, digitW, digitH, 0, ty, tileW, tileH);
    posX -= digitW;
    if (frac == i) posX -= digitW;
    if (i > frac && !leading && v == 0) break;
  }
  if (sign && value < 0) {
    float ty = ih - 14 * tileH - 14;
    g::tex_part(img, posX, y, digitW, digitH, 0, ty, tileW, tileH);
  }
}

void needle(int img, float deg, float x, float y, float w, float h, g::Col c) {
  int iw, ih;
  if (!g::tex_size(img, iw, ih)) return;
  float mx = (float)(iw > ih ? iw : ih);
  float rw = iw / mx * w, rh = ih / mx * h;
  g::tex_rot(img, deg, x + (w - rw) / 2, y + (h - rh) / 2, rw, rh, c);
}

// uns1.lua draw_lcd: a powered LCD never shows pure black (backlight lift, edge bleed), <= 6 %
void lcd(float x, float y, float w, float h) {
  g::rect(x, y, w, h, g::rgba(0.11f, 0.13f, 0.19f, 0.045f));
  for (int i = 0; i < 7; i++) {
    float f = 1 - i / 7.f, a = 0.032f * f * f, t = h * 0.010f, d = i * t;
    g::Col c = g::rgba(0.16f, 0.19f, 0.27f, a);
    g::rect(x + d, y + d, t, h - 2 * d, c); g::rect(x + w - d - t, y + d, t, h - 2 * d, c);
    g::rect(x + d, y + d, w - 2 * d, t, c); g::rect(x + d, y + h - d - t, w - 2 * d, t, c);
  }
}
// uns1.lua draw_glass: top sheen, diagonal reflection band, glare, bezel shadow, edge vignette (<= 7 %)
void glass(float x, float y, float w, float h) {
  const int n = 24;
  for (int i = 0; i < n; i++) {
    float f = (float)i / n;
    g::rect(x, y + h * (1 - (i + 1) / (float)n * 0.45f), w, h * 0.45f / n + 0.5f, g::rgba(0.85f, 0.9f, 1, 0.07f * (1 - f) * (1 - f)));
  }
  for (int j = 0; j <= 5; j++) {
    float bw = w * (0.05f + j * 0.028f), x0 = x + w * 0.08f - j * w * 0.014f;
    float q[8] = {x0, y + h, x0 + bw, y + h, x0 + bw + h * 0.55f, y, x0 + h * 0.55f, y};
    g::poly(q, 4, g::rgba(1, 1, 1, 0.02f * (1 - j / 6.f)));
  }
  for (int i = 0; i <= 9; i++) g::circle(x + w * 0.80f, y + h * 0.84f, h * (0.05f + i * 0.022f), true, g::rgba(1, 1, 1, 0.012f * (1 - i / 10.f)));
  for (int i = 0; i <= 5; i++) g::rect(x, y + h - (i + 1) * h * 0.012f, w, h * 0.012f, g::rgba(0, 0, 0, 0.11f * (1 - i / 6.f)));
  for (int i = 0; i <= 7; i++) {
    float a = 0.05f * (1 - i / 8.f), d = i * h * 0.007f, t = h * 0.007f;
    g::Col c = g::rgba(0, 0, 0, a);
    g::rect(x + d, y + d, t, h - 2 * d, c); g::rect(x + w - d - t, y + d, t, h - 2 * d, c);
    g::rect(x + d, y + d, w - 2 * d, t, c);
  }
}

}  // namespace w
}  // namespace t154
