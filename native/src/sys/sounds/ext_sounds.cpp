// SND stream: sound parts of xp154 modules that other streams ported without their samples, plus the FMOD attachments.
//  - animation/ext_anim.lua cockpit window sounds (open / slide / slide2 / close by window position + slider direction);
//    the window positions come from the ANIM port (tu154b2/custom/anim/cockpit_window_*, custom_slider_on[0|1]).
//  - main_panel/vent.lua fan loops: speed = anim vent_speed(i) (the same integrator as xp154), gains / pitch 1:1, including
//    the xp154 slip that uses fan 1's right-channel balance for fans 2 and 3.
//  - AVX sample slots (avx_sound.h): plays / stops / loop / gain / pitch mirrored onto snd handles every frame.
//  - fmod/tu154.snd NVU PA-3 attachments (contract/sound_samples.csv fmod-event rows): button == 1 (press) -> nvu_push,
//    == 0 (release) -> nvu_release, DELTA power_sw / mode_sw -> clk_metal. Edge-triggered, like X-Plane's EVENT_START_COND.
#include "sndlua.h"
#include "snd_table.h"
#include "../avx/avx_sound.h"

namespace t154 {
double vent_speed(int i);   // src/sys/anim/vent.cpp
namespace snd {
namespace ext {
SREF(pilot_Z, "sim/aircraft/view/acf_peZ"); SREF(pilot_X, "sim/aircraft/view/acf_peX");
SREF(pilot_head, "sim/graphics/view/pilots_head_psi");
DREF(cockpit_window_left, "tu154b2/custom/anim/cockpit_window_left");
DREF(cockpit_window_right, "tu154b2/custom/anim/cockpit_window_right");
SREF(slider_1, "sim/cockpit2/switches/custom_slider_on[0]"); SREF(slider_2, "sim/cockpit2/switches/custom_slider_on[1]");
SREF(cam_in_cockpit, "sim/graphics/view/view_is_external");
SREF(fan_volume_ratio, "sim/operation/sound/fan_volume_ratio");
DREF(pa3_cursor_left, "tu154b2/custom/buttons/nvu/pa3/cursor_left_btn");
DREF(pa3_cursor_right, "tu154b2/custom/buttons/nvu/pa3/cursor_right_btn");
DREF(pa3_release, "tu154b2/custom/buttons/nvu/pa3/release_btn");
DREF(pa3_scroll_down, "tu154b2/custom/buttons/nvu/pa3/scroll_down_btn");
DREF(pa3_scroll_up, "tu154b2/custom/buttons/nvu/pa3/scroll_up_btn");
DREF(pa3_power_sw, "tu154b2/custom/switchers/nvu/pa3/power_sw");
DREF(pa3_mode_sw, "tu154b2/custom/switchers/nvu/pa3/mode_sw");

static double x_pos, z_pos, plt_hdg;
static void inn_balance(double src_x, double src_z, double &L, double &R) {
  double dist = std::sqrt(std::pow(src_x - x_pos, 2) + std::pow(src_z - z_pos, 2));
  if (dist < 1) dist = 1;
  double a = plt_hdg + std::atan2(x_pos - src_x, z_pos - src_z) * 180 / 3.14159265358979323846;
  while (a > 180) a -= 360;
  while (a < -180) a += 360;
  double r = a * 3.14159265358979323846 / 180;
  L = std::fmin(1, 0.2 / std::pow(dist, 2) + (1 + std::sin(r)));
  R = std::fmin(1, 0.2 / std::pow(dist, 2) + (1 + std::sin(-r)));
}
static double dist_att(double sx, double sz, double dg) {
  if (z_pos - sz == 0) return 1;
  return std::fmin(1, 1 / std::sqrt(std::pow(z_pos - sz, 2) + std::pow(x_pos - sx, 2)) / dg);
}

// ---- cockpit windows (ext_anim.lua) ----
struct Win { LR open, slide, slide2, close; double x, z; };
static Win win[2];
static void windows() {
  const double pos[2] = {G(cockpit_window_left), G(cockpit_window_right)};
  const double but[2] = {G(slider_1), G(slider_2)};
  for (int i = 0; i < 2; i++) {
    double w = pos[i], b = but[i];
    if (!(w > 0 && w < 1)) continue;
    Win &s = win[i];
    double gL, gR;
    inn_balance(s.x, s.z, gL, gR);
    double d = dist_att(s.x, s.z, 5);
    gL *= 800 * d; gR *= 800 * d;
    auto shot = [](const LR &h) { if (!playing(h.L)) { play(h.L); play(h.R); } };
    if (w > 0 && w < 0.05 && b == 1) shot(s.open);
    if (w > 0.265 && w < 0.3 && b == 1) shot(s.slide);
    if (w < 1 && w > 0.9 && b == 0) shot(s.slide2);
    if (w > 0.2 && w < 0.25 && b == 0) shot(s.close);
    for (const LR *h : {&s.open, &s.slide, &s.slide2, &s.close}) { gain(h->L, gL); gain(h->R, gR); }
  }
}

// ---- cockpit fans (vent.lua) ----
static const double fan_x[3] = {-0.36178827, 0.33701444, 0.51166266}, fan_z[3] = {-22.697947, -22.71383, -21.625364};
static LR fan[3];
static void fans() {
  bool inside = G(cam_in_cockpit) == 0;
  double vol = G(fan_volume_ratio);
  double gL[3], gR[3], d[3];
  for (int i = 0; i < 3; i++) { inn_balance(fan_x[i], fan_z[i], gL[i], gR[i]); d[i] = dist_att(fan_x[i], fan_z[i], 20); }
  for (int i = 0; i < 3; i++) {
    double spd = vent_speed(i);
    gain(fan[i].L, inside ? std::fmin(spd * 10 * gL[i] * d[i], 1000) * vol * 0.7 : 0);
    gain(fan[i].R, inside ? std::fmin(spd * 10 * gR[0] * d[i], 1000) * vol * 0.7 : 0);   // xp154: gain1_R for all three
    pitch(fan[i].L, spd * vol); pitch(fan[i].R, spd * vol);
  }
}

// ---- AVX sample slots ----
static int avx_h[avx::SND_COUNT];
static int avx_plays[avx::SND_COUNT], avx_stops[avx::SND_COUNT];
static bool avx_loop[avx::SND_COUNT];
static void avx_slots() {
  for (int id = 0; id < avx::SND_COUNT; id++) {
    if (!avx_h[id]) {
      const char *f = avx::sound_file(id);
      if (!f || !f[0]) continue;
      avx_h[id] = load(f);   // once per slot (registration may come after our init)
    }
    const avx::SndSlot &s = avx::sound(id);
    int h = avx_h[id];
    gain(h, s.gain); pitch(h, s.pitch);
    if (s.stops != avx_stops[id]) { avx_stops[id] = s.stops; stop(h); }
    if (s.plays != avx_plays[id]) { avx_plays[id] = s.plays; play(h); }
    if (s.looping != avx_loop[id]) { avx_loop[id] = s.looping; if (s.looping) play(h, true); else stop(h); }
  }
}

// ---- FMOD attachments ----
static const DRefB *const kPa3Btn[5] = {&pa3_cursor_left, &pa3_cursor_right, &pa3_release, &pa3_scroll_down, &pa3_scroll_up};
static double btn_last[5], sw_last[2];
static int lv_push, lv_release, lv_clk;
static void fmod_init() {
  lv_push = lvar_slot(kFmodEventLvar[0]); lv_release = lvar_slot(kFmodEventLvar[1]); lv_clk = lvar_slot(kFmodEventLvar[2]);
  for (int i = 0; i < 5; i++) btn_last[i] = G(*kPa3Btn[i]);
  sw_last[0] = G(pa3_power_sw); sw_last[1] = G(pa3_mode_sw);
}
static void fmod_update() {
  for (int i = 0; i < 5; i++) {
    double v = G(*kPa3Btn[i]);
    if (v == 1 && btn_last[i] != 1) bump_lvar(lv_push);
    if (v == 0 && btn_last[i] != 0) bump_lvar(lv_release);
    btn_last[i] = v;
  }
  const double sw[2] = {G(pa3_power_sw), G(pa3_mode_sw)};
  for (int i = 0; i < 2; i++) { if (sw[i] != sw_last[i]) bump_lvar(lv_clk); sw_last[i] = sw[i]; }
}

static void init() {
  win[0].x = -0.7180854; win[1].x = 0.7180854; win[0].z = win[1].z = -22.717438;
  for (auto &w : win) {
    w.open = loadLR("Custom Sounds/new_snds/window_open"); w.close = loadLR("Custom Sounds/new_snds/window_close");
    w.slide = loadLR("Custom Sounds/new_snds/window_slide"); w.slide2 = loadLR("Custom Sounds/new_snds/window_slide2");
  }
  for (auto &f : fan) {
    f = loadLR("Custom Sounds/cockpit_fan");
    play(f.L, true); play(f.R, true); gain(f.L, 0); gain(f.R, 0);
  }
  for (int id = 0; id < avx::SND_COUNT; id++) { avx_h[id] = 0; avx_plays[id] = avx_stops[id] = 0; avx_loop[id] = false; }
}
static void update() {
  z_pos = G(pilot_Z) - 0.6142; x_pos = G(pilot_X); plt_hdg = G(pilot_head);
  windows();
  fans();
  avx_slots();
}
}  // namespace ext

void ext_sounds_init() { ext::init(); }
void ext_sounds_update() { ext::update(); }
void fmod_events_init() { ext::fmod_init(); }
void fmod_events_update() { ext::fmod_update(); }
}  // namespace snd
}  // namespace t154
