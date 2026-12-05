// Tu-154M native: port of xp154 Custom Module/animation/rain_mask.lua (component 2 of `animation`).
// Front glass friction by TAS for the rain objects, and the fake wipers of the sliding side windows.
#include "../../core/t154.h"
#include "anim_util.h"

namespace t154 { namespace rain_mask {

static const anim::Pt fr_tbl[] = {{-300, 1}, {0, 1}, {75, 0.87}, {100000, 0.87}};
static double wip_L, wip_Lim_L, wip_R, wip_Lim_R;
static int open_L, open_R;

static void init() { wip_L = wip_Lim_L = wip_R = wip_Lim_R = 0; open_L = open_R = 0; }

static void side(double win, int &open, double &wip, double &lim, double passed) {
  if (open == 0 && win > 0.7) open = 1;
  else if (open == 1 && win < 0.3) open = 0;
  if (open == 0) { wip = 0; lim = 0; return; }
  if (lim < 1) lim = lim + passed / 20;
  if (wip == 0) wip = lim; else wip = 0;
}

static void update() {
  const double skor = sim("sim/flightmodel/position/true_airspeed");
  const double friction = anim::interpolate(fr_tbl, skor);
  const double passed = get(D_time_frame_time);
  set(D_tu154b2_anim_frict_front, friction);
  side(get(D_anim_cockpit_window_left), open_L, wip_L, wip_Lim_L, passed);
  side(get(D_anim_cockpit_window_right), open_R, wip_R, wip_Lim_R, passed);
  set(D_anim_wiper_side_1, wip_L);
  set(D_anim_wiper_side_2, wip_R);
}

}}  // namespace t154::rain_mask

T154_SYSTEM(rain_mask, 111, ::t154::rain_mask::init, ::t154::rain_mask::update)
