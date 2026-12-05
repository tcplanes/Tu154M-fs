// Tu-154M native GFX: main_panel/taws (taws {1034,1270,666,513}): scr_map_side x2 (capt 0 at {0,770} = FO screen,
// capt 1 at {0,0}) = side_draw terrain columns + envelope_draw + taws_scale overlay; scr_welcome / scr_test draw nothing
// in xp154 (their components are commented out). State: avx::taws_screen() (AVX).
#include "screens.h"
#include "../sys/avx/avx_screens.h"
#include <algorithm>

namespace t154 {
namespace scr_taws {

static int scale_side_img, verdana;

static void init() {
  scale_side_img = g::image_part(g::image("main_panel/taws/taws_scale.png"), 0, 255, 1000, 770);
  verdana = g::font("efb_win/fonts/Inter.ttf");
}

// side_draw.lua (800 x 600)
static void side_draw(const avx::TawsSide &S) {
  const int cols = 60;
  float xc = 800.f / cols, b = (float)S.brightness;
  g::Col red = g::rgba(1, 0.3f, 0.3f, b), orange = g::rgba(0.87f, 0.91f, 0.35f, b), dyel = g::rgba(0.58f, 0.65f, 0.30f, b),
         yel = g::rgba(0.25f, 0.36f, 0.19f, b), green = g::rgba(0.20f, 0.60f, 0.34f, b);
  for (int x = 0; x < cols; x++) {
    double h = std::min(S.height[x], 900.0);
    float X = x * xc;
    if (h > 300) {
      g::rect(X, 480, xc, (float)std::min((h - 300) * 120 / 200, 120.0), red);
      g::rect(X, 390, xc, 90, orange); g::rect(X, 300, xc, 90, dyel); g::rect(X, 210, xc, 90, yel); g::rect(X, 0, xc, 210, green);
    } else if (h > 150) {
      g::rect(X, 390, xc, (float)std::min((h - 150) * 90 / 150, 90.0), orange);
      g::rect(X, 300, xc, 90, dyel); g::rect(X, 210, xc, 90, yel); g::rect(X, 0, xc, 210, green);
    } else if (h > 0) {
      g::rect(X, 300, xc, (float)(h * 90 / 150), dyel); g::rect(X, 210, xc, 90, yel); g::rect(X, 0, xc, 210, green);
    } else if (h > -150) {
      g::rect(X, 210, xc, (float)(-(-150 - h) * 90 / 150), yel); g::rect(X, 0, xc, 210, green);
    } else if (h > -500) {
      g::rect(X, 0, xc, (float)(-(-500 - h) * 210 / 350), green);
    }
  }
  g::text(verdana, 400, -40, S.range_text, 30, g::rgba(0.1607f, 0.647f, 0.647f, b), g::CENTER);
}

static void env_draw(const avx::TawsSide &S) {
  float b = (float)S.brightness, p[40];
  for (int i = 0; i < 40; i++) p[i] = (float)S.zone[i];
  g::polyline(p, 20, g::rgba(1, 0, 0, b), 4);
  for (int i = 0; i < 40; i++) p[i] = (float)S.zone2[i];
  g::polyline(p, 20, g::rgba(1, 1, 0.3f, b), 4);
}

static void side(const avx::TawsSide &S) {
  if (S.screen_work) { g::save(); g::translate(197, 167); side_draw(S); g::restore(); }
  if (S.env_work) { g::save(); g::translate(197, 167); env_draw(S); g::restore(); }
  if (S.screen_work) g::tex(scale_side_img, 0, 0, 1000, 770, g::rgba(1, 1, 1, (float)S.brightness));
}

static void draw() {
  const avx::TawsScreen &T = avx::taws_screen();
  g::translate(1034, 1270);   // taws component, own size 666 x 513
  // scr_map_side capt 0 at {0, 770, 666, 513}, capt 1 at {0, 0, 666, 513}; own size 1000 x 770
  g::save(); g::component(0, 770, 666, 513, 1000, 770); side(T.side[0]); g::restore();
  g::save(); g::component(0, 0, 666, 513, 1000, 770); side(T.side[1]); g::restore();
}

T154_SCREEN(taws, scr::PANEL, 130, init, draw)

}  // namespace scr_taws
}  // namespace t154
