// Tu-154M native EFB: app dispatch and the helpers shared by the apps (efb_apps.lua body / tabs / cols / pulse / later).
#include <cmath>
#include "apps.h"

namespace t154 {
namespace efbg {
using namespace efb;

int SET_PAGE = 0;
static float BODY_H[64];

void app_draw(int i, float w, float h) {
  switch (i) {
    case A_EFTAB: app_eftab(w, h, i); break;
    case A_LOAD: app_load(w, h, i); break;
    case A_CALC: app_calc(w, h, i); break;
    case A_SPEEDS: app_speeds(w, h, i); break;
    case A_GROUND: app_ground(w, h, i); break;
    case A_CONFIG: win_close(A_CONFIG); SET_PAGE = -6; win_open(A_SETTINGS); break;
    case A_SIMBRIEF: app_simbrief(w, h, i); break;
    case A_SETTINGS: app_settings(w, h, i); break;
    case A_FAIL: app_fail(w, h, i); break;
    case A_KNEEBOARD: app_kneeboard(w, h, i); break;
    case A_STUDY: app_study(w, h, i); break;
    default: break;
  }
}

void body(int key, float w, float h, float top, BodyFn fn) {
  float ch = BODY_H[key] > 0 ? BODY_H[key] : h;
  float maxs;
  float s = scroll_area(key, 0, top, w, h - top, ch, &maxs);
  push_clip(0, top, w, h - top);
  push(0, top - s);
  float used = fn(w);
  pop(0, top - s);
  pop_clip();
  BODY_H[key] = used > 0 ? used : h;
  scrollbar(w - 9, top + 4, h - top - 8, s, maxs, h - top);
}
int tabs(int i, float w, const char *const *labels, int n) {
  int sel = efb::get_tab(i - 1);
  if (sel > n || sel < 1) sel = 1;
  rect(0, 0, w, 56, C.panel);
  tabs_strip(16, 4, w - 32, labels, n, sel, [](const Hit &h, float, float) { efb::set_tab(h.a - 1, h.b); }, i);
  return sel;
}
int cols(float w, float xs[2], float *cw) {
  if (w >= 980) { *cw = (w - 3 * 20) / 2; xs[0] = 20; xs[1] = 40 + *cw; return 2; }
  xs[0] = 20; xs[1] = 20; *cw = w - 40; return 1;
}

// momentary datarefs (iPad MOMENTARY buttons) and a small sequencer
struct Pulse { D id; double t; };
static Pulse PULSES[16];
static int NP = 0;
void pulse(D id) {
  set(id, 1);
  for (int k = 0; k < NP; k++) if (PULSES[k].id == id) { PULSES[k].t = UI_now + 0.35; return; }
  if (NP < 16) PULSES[NP++] = {id, UI_now + 0.35};
}
struct Later { double t; void (*fn)(); };
static Later SEQ[16];
static int NS = 0;
void later(double dt, void (*fn)()) { if (NS < 16) SEQ[NS++] = {UI_now + dt, fn}; }
void settings_update();
void apps_frame() {
  UI_now = efb::now();
  for (int k = NP - 1; k >= 0; k--) if (UI_now >= PULSES[k].t) { set(PULSES[k].id, 0); PULSES[k] = PULSES[--NP]; }
  for (int k = NS - 1; k >= 0; k--) if (UI_now >= SEQ[k].t) { void (*f)() = SEQ[k].fn; SEQ[k] = SEQ[--NS]; f(); }
  settings_update();
  study_frame();
}
void toast_tx(int t, int m, int gl) { efb::toast(efb::L((Tx)t), efb::L((Tx)m), gl); }
void cmd_once(const char *name) { run_command_name(name, BEGIN); run_command_name(name, END); }

static void step_by(const Step *s, float sign) { if (s) set(s->id, fmax(s->lo, fmin(s->hi, get(s->id) + sign * s->d))); }
void step_dec(const Hit &h, float, float) { step_by((const Step *)h.p, -1); }
void step_inc(const Hit &h, float, float) { step_by((const Step *)h.p, 1); }
void step_btns(float x, float y, float w, float bh, Step *s, uint32_t idm, uint32_t idp) {
  BtnOpt o; o.glyph = GL_minus; o.gs = 18; o.rep = true; o.id = idm;
  Hit *a = button(x, y, w, bh, "", step_dec, 0, 0, o); if (a) a->p = s;
  o.glyph = GL_plus; o.id = idp;
  Hit *b = button(x + w + 4, y, w, bh, "", step_inc, 0, 0, o); if (b) b->p = s;
}
void stepper_dr(float x, float y, float w, const char *val, const char *unit, Step *s, float h) {
  stepper(x, y, w, val, unit, step_dec, step_inc, 0, 0, h, s);
}

}  // namespace efbg
}  // namespace t154
