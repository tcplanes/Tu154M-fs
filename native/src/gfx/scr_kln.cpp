#include "screens.h"
#include "../sys/avx/avx_screens.h"
#include <MSFS/Render/nanovg.h>
#include <cstdint>

namespace t154 {
namespace scr_kln {

#include "kln_font.inc"

static g::Ref show_gns;
static const float X0 = 1300, Y0 = 575, SX = 477.f / 210, SY = 250.f / 110;
static const float ROWY[7] = {69, 58, 47, 36, 25, 14, 0};

static void init() { show_gns.bind("tu154b2/custom/anim/show_gns"); }

static void glyph(NVGcontext *vg, unsigned char ch, float cx, float by, bool inverse) {
  const uint16_t *rows = KLN_FONT[ch];
  for (int r = 0; r < 11; r++) {
    unsigned bits = rows[r];
    if (inverse) bits = ~bits & 0x1FF;
    if (!bits) continue;
    float y = by + 10 - r;
    for (int c = 0; c < 9;) {
      if (!(bits & (0x100u >> c))) { c++; continue; }
      int c0 = c;
      while (c < 9 && (bits & (0x100u >> c))) c++;
      nvgRect(vg, cx + c0, y, (float)(c - c0), 1);
    }
  }
}

static void draw() {
  if (show_gns.v() != 0) return;
  g::rect(1292, 584, 484, 220, g::rgba(0.01f, 0.02f, 0.015f, 1));
  const avx::KlnScreen &K = avx::kln_screen();
  if (!K.visible || K.brt <= 0.01) return;
  NVGcontext *vg = g::vg();
  if (!vg) return;
  g::save();
  g::translate(X0, Y0);
  g::scale(SX, SY);
  nvgBeginPath(vg);
  for (int row = 0; row < 7; row++) {
    for (int col = 0; col < 23; col++) {
      float cx = 1 + 9.f * col, by = ROWY[row];
      unsigned char b = (unsigned char)K.b[row][col];
      if (b != ' ' && b != 0) glyph(vg, b == '#' ? ' ' : b, cx, by, true);
      else {
        unsigned char ch = (unsigned char)K.g[row][col];
        if (ch != ' ' && ch != 0) glyph(vg, ch, cx, by, false);
      }
    }
  }
  if (K.cage) nvgRect(vg, 1, 27, 208, 1);
  float a = (float)K.brt;
  nvgFillColor(vg, nvgRGBAf(0.f, 0.86f, 0.06f, a));
  nvgFill(vg);
  g::restore();
}

T154_SCREEN(kln90b, scr::PANEL, 146, init, draw)

}
}
