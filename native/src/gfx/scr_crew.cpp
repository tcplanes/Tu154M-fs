// Tu-154M shared cockpit avatars: paints every occupied seat's clothing design and name tag into the free TU154_PANEL
// area (src/core/crew_av.h, layout there). The figures (tools/port_avatars.js) sample these cells: clothing UVs map the
// 64 x 64 design onto the figure (front / back projection of the standing pose), the tag quad samples the tag strip.
// Drawn last on the panel gauge; the desk renderer keeps unchanged bands, so a static crew costs no raster time.
#include "screens.h"
#include "../core/crew_av.h"
#include <cstdio>

namespace t154 {
namespace {
namespace g = t154::g;
namespace ca = t154::crewav;

int font = 0;
const float PH = 3096;   // panel height (y up here, y down in crew_av.h)

void init() { font = g::font("efb_win/fonts/Inter.ttf"); }

inline g::Col col(const uint8_t c[3], float a = 1) { return g::rgba(c[0] / 255.f, c[1] / 255.f, c[2] / 255.f, a); }
// rect in atlas px (y down) -> panel units (y up)
inline void arect(float x, float y, float w, float h, g::Col c) { g::rect(x, PH - y - h, w, h, c); }

void draw_cell(int s, const ca::Seat &st) {
  const float x0 = ca::AX + s * ca::CELL, y0 = ca::AY;
  const float px = ca::CELL / (float)ca::DW;   // 4 atlas px per design pixel
  for (int y = 0; y < ca::DH; y++) {
    int x = 0;
    while (x < ca::DW) {   // runs of one colour
      uint8_t c[3];
      int i = st.px[y * ca::DW + x];
      if (i >= 1 && i <= 15) memcpy(c, st.pal[i - 1], 3); else ca::base_rgb(st.look, x, y, c);
      int e = x + 1;
      while (e < ca::DW && e != 32) {
        uint8_t d[3];
        int j = st.px[y * ca::DW + e];
        if (j >= 1 && j <= 15) memcpy(d, st.pal[j - 1], 3); else ca::base_rgb(st.look, e, y, d);
        if (memcmp(c, d, 3)) break;
        e++;
      }
      arect(x0 + x * px, y0 + y * px, (e - x) * px, px, col(c));
      x = e;
    }
  }
  // name tag: rounded plate in the tag colour, white name
  const float tx = x0, ty = ca::TAG_Y, tw = ca::CELL, th = ca::TAG_H;
  if (st.tag && st.name[0]) {
    arect(tx + 4, ty + 6, tw - 8, th - 12, col(st.tag_rgb));
    arect(tx + 4, ty + 6, tw - 8, 4, g::rgba(1, 1, 1, 0.25f));
    float size = 34;
    while (size > 14 && g::text_w(font, st.name, size, true) > tw - 24) size -= 2;
    g::text(font, tx + tw / 2, PH - ty - th / 2 - size * 0.36f, st.name, size, g::WHITE, g::CENTER, true);
  }
}

void draw() {
  for (int s = 0; s < ca::SEATS; s++) {
    const ca::Seat &st = ca::g_seat[s];
    if (!st.on) continue;
    draw_cell(s, st);
  }
}

}  // namespace
T154_SCREEN(crew_avatars, scr::PANEL, 990, init, draw)
}  // namespace t154
