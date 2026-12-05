// Tu-154M native EFB: the avionics devices (efb_win.lua dev_land / dev_port, efb_kneeboard.lua paper) registered with the
// GFX device registry. gfx_main.cpp places them (EFB gauge: land 1536x1024 / port 1024x1536; panel: paper), hides the
// device of the other orientation, feeds the 3D touches + the pop-out mouse and darkens by brightness().
#include <cmath>
#include "../screens.h"
#include "apps.h"

namespace t154 {
namespace efbg {
void shell_draw();

static int cur_orient = -1;
static void draw_screen(float w, float h, int orient) {
  cur_orient = orient;
  begin(w, h);
  apply_theme(efb::dark(), efb::accent());
  apps_frame();
  shell_draw();
  finish();
}
static void mouse(int orient, float H, int kind, float x, float y, float v) {
  if (efb::orient() != orient) return;
  float cy = H - y;
  switch (kind) {
    case scr::DOWN: if (efb::power() != 1) return; mouse_down(x, cy); break;
    case scr::DRAG: mouse_hold(x, cy); break;
    case scr::UP: mouse_up(x, cy); break;
    case scr::WHEEL: mouse_wheel(x, cy, v); break;
    case scr::CURSOR: mouse_move(x, cy); break;
  }
}
static float bright() { return efb::power() == 1 ? (float)efb::screen_factor() : 1.f; }

static void land_draw() { draw_screen(1536, 1024, 0); }
static void port_draw() { draw_screen(1024, 1536, 1); }
static void land_mouse(int k, float x, float y, float v) { mouse(0, 1024, k, x, y, v); }
static void port_mouse(int k, float x, float y, float v) { mouse(1, 1536, k, x, y, v); }
static void paper_draw() { begin(2160, 1296); apply_theme(false, efb::accent()); kneeboard_paper_draw(); finish(); }
void kneeboard_paper_down(float x, float cy);
static void paper_mouse(int k, float x, float y, float) { if (k == scr::DOWN) kneeboard_paper_down(x, 1296 - y); }

T154_DEVICE(efb_land, "tu154b2/efb_land", 1536, 1024, nullptr, land_draw, land_mouse, bright)
T154_DEVICE(efb_port, "tu154b2/efb_port", 1024, 1536, nullptr, port_draw, port_mouse, bright)
T154_DEVICE(efb_paper, "tu154b2/efb_paper", 2160, 1296, nullptr, paper_draw, paper_mouse, nullptr)

}  // namespace efbg
}  // namespace t154
