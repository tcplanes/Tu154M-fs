// Tu-154M native, stream SND (misc): logic of xp154 Custom Module/loading_screen.lua (the picture is GFX's business).
// State machine 1:1: tu154b2/custom/loading_screen/state 1 showing, 2 fading (0.7 s), 0 done / off; /elapsed = seconds
// since the first frame. Ends at MIN_T 12 s once the EFB startup state is applied and the frame time has been steady
// for STABLE_T 2 s; always at CAP_T 25 s. Off when the EFB setting "Loading screen" is off (efb_win.txt loadscreen=0).
// xp154's clock is a real-time timer; here run_time(). Click / ESC skip: misc::loading_screen_skip() for the drawing side.
// Exports progress (0..1, the xp154 bar) and the fact slot (every 6 s) through misc.h.
#include "../../core/t154.h"
#include "../efb/efb.h"
#include "misc.h"
#include <cmath>

namespace t154 {
namespace misc {
namespace {
static const double MIN_T = 12, STABLE_T = 2, CAP_T = 25, FACT_T = 6, FADE_T = 0.7;
static bool done = false;
static double t0 = -1, stable_since = 0, ema = -1, fade_t = -1, prog = 0;
static int fact_slot = 0;
static void start_fade() { if (fade_t < 0 && !done) { fade_t = run_time(); set(D_loading_screen_state, 2); } }
static void init() {
  done = !efb::loadscreen();
  t0 = -1; ema = -1; fade_t = -1; prog = 0; fact_slot = 0;
  set(D_loading_screen_state, done ? 0 : 1);
  set(D_loading_screen_elapsed, 0);
}
static void update() {
  if (done) return;
  double now = run_time();
  if (t0 < 0) { t0 = now; stable_since = now; }
  double el = now - t0;
  set(D_loading_screen_elapsed, el);
  double p = sim("sim/operation/misc/frame_rate_period");
  if (p > 0) {
    if (ema < 0) ema = p;
    if (p > 0.25 || (p > ema * 1.7 && p - ema > 0.010)) stable_since = now;
    ema += (p - ema) * 0.08;
  }
  bool startup_ok = !efb::startup_busy();
  double target = std::fmin(1, el / MIN_T) * 0.8;
  if (el >= MIN_T) target = 0.8 + 0.2 * std::fmin(1, (now - stable_since) / STABLE_T) * (startup_ok ? 1 : 0.5);
  if (fade_t >= 0) target = 1;
  prog = std::fmax(prog, prog + (target - prog) * 0.15);
  if (fade_t < 0) fact_slot = (int)std::floor(el / FACT_T);
  if (fade_t < 0) {
    if (el >= CAP_T) start_fade();
    else if (el >= MIN_T && startup_ok && now - stable_since >= STABLE_T) start_fade();
  } else if (now - fade_t >= FADE_T) {
    done = true;
    set(D_loading_screen_state, 0);
    log("loading screen: ended after %.1f s", el);
  }
}
}  // namespace
double loading_screen_progress() { return prog; }
int loading_screen_fact_slot() { return fact_slot; }
void loading_screen_skip() { start_fade(); }
}  // namespace misc
}  // namespace t154

static void loading_screen_init() { t154::misc::init(); }
static void loading_screen_update() { t154::misc::update(); }
T154_SYSTEM(loading_screen, 330, loading_screen_init, loading_screen_update)
