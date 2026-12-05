// Tu-154M native GFX: main_panel/vbe_altimeter/vbe_altimeter.lua components (VBE-SVS electronic altimeter, left
// {733,839,424,424} and right {1166,839,424,424}). State: inst::vbe_display(num) (INST).
#include "screens.h"
#include "widgets.h"
#include "../sys/inst/inst_display.h"
#include <cmath>

namespace t154 {
namespace scr_vbe {

static int scale_img, green_img, yellow_img, hpa_rus_img, hpa_eng_img, borderg_img, ft_img, mtr_img, ALT_img, PR_img, E_img,
    minus_img, needle_img, digits, bold_digits;

static void init() {
  int s = g::image("main_panel/vbe_altimeter/vbe_scale.png");
  scale_img = g::image_part(s, 0, 82, 424, 424);
  green_img = g::image_part(s, 445, 450, 60, 60);
  yellow_img = g::image_part(s, 445, 387, 60, 60);
  hpa_rus_img = g::image_part(s, 441, 346, 68, 35);
  hpa_eng_img = g::image_part(s, 441, 304, 68, 35);
  borderg_img = g::image_part(s, 5, 3, 153, 50);
  ft_img = g::image_part(s, 448, 259, 46, 35);
  mtr_img = g::image_part(s, 448, 224, 46, 35);
  ALT_img = g::image_part(s, 437, 182, 68, 33);
  PR_img = g::image_part(s, 266, 14, 107, 36);
  E_img = g::image_part(s, 442, 122, 27, 46);
  minus_img = g::image_part(s, 442, 128, 27, 35);
  needle_img = g::image_part(s, 178, 8, 320, 6);
  digits = g::image_part(g::image("black_digit_strip.png"), 12, 195, 40, 784);
  bold_digits = g::image_part(g::image("bold_digit_strip.png"), 12, 195, 40, 784);
}

static void draw_one(const inst::VbeDisplay &d) {
  bool p = d.power;
  if (p && d.mode == 0) g::tex(green_img, 0, 0, 424, 424);
  if (p && d.mode == 1) g::tex(yellow_img, 0, 0, 424, 424);
  if (p && !d.negative && d.altitude_100 >= 0) w::needle(needle_img, (float)d.needle_angle, 47.5f, 47, 320, 320);
  if (p && d.mode == 1 && !d.show_pr2) { g::tex(ALT_img, 185, 213, 60, 25); g::tex(ft_img, 270, 168, 30, 25); }
  if (p && d.mode == 0 && !d.show_pr2) g::tex(mtr_img, 270, 168, 30, 25);
  if (p && d.show_E) g::tex(E_img, 137, 171, 22, 41);
  if (p && (d.altitude_1000 >= 1 || d.altitude_1000 <= -1)) w::digitstape(bold_digits, 135, 168, 60, 50, d.altitude_1000, 2);
  if (p && d.minus_10) g::tex(minus_img, 137, 175, 22, 33);
  if (p && d.minus_1) g::tex(minus_img, 167, 175, 22, 33);
  if (p && !d.show_pr2) w::digitstape(bold_digits, 175, 168, 100, 40, d.altitude_100, 4, 0, std::fabs(d.altitude_1000) >= 1, true);
  if (p && d.mode == 0) g::tex(green_img, 132, 245, 153, 51);
  if (p && d.mode == 1) g::tex(yellow_img, 132, 245, 153, 51);
  if (p && (d.border_mode > 0 || d.flight_level_show == 0) && !d.show_pr2) w::digitstape(digits, 145, 250, 130, 40, d.flight_level_show, 5);
  if (p && d.flight_level_show == 0 && !d.show_pr2) w::digitstape(digits, 223, 250, 26, 40, 0, 1);
  if (p && d.show_border) g::tex(borderg_img, 132, 245, 153, 51);
  if (p && d.show_pr2) g::tex(PR_img, 137, 171, 107, 36);
  if (p && d.mode == 0) g::tex(green_img, 164, 92, 96, 48);
  if (p && d.mode == 1) g::tex(yellow_img, 164, 92, 96, 48);
  if (p && !d.show_pr2) w::digitstape(digits, 160, 100, 90, 35, d.self_test_timer <= 12 ? 1888 : d.press, 4);
  if (p && d.mode == 0) g::tex(hpa_rus_img, 186, 140, 50, 25);
  if (p && d.mode == 1 && !d.show_pr2) g::tex(hpa_eng_img, 185, 140, 50, 25);
  if (p) g::rect(0, 0, 424, 424, g::rgba(0, 0, 0, (float)(1 - d.brightness)));
  g::tex(scale_img, 0, 0, 424, 424);
}

static void draw() {
  static const float X[2] = {733, 1166};
  for (int i = 0; i < 2; i++) {
    g::save();
    g::translate(X[i], 839);
    draw_one(inst::vbe_display(i));
    g::restore();
  }
}

T154_SCREEN(vbe_altimeter, scr::PANEL, 100, init, draw)

}  // namespace scr_vbe
}  // namespace t154
