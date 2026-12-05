// Tu-154M native EFB: app registry shared by the shell and the apps (efb_shell.lua APPS / APP_IMPL).
#pragma once
#include "ui.h"

namespace t154 {
namespace efbg {

struct App { const char *id; int icon; int title; float minw, minh; bool hidden; };
enum { NAPP = 12 };
extern const App APPS[NAPP + 1];   // 1-based (slot = window dataref index + 1)
// app slots
enum { A_EFTAB = 1, A_LOAD, A_CALC, A_SPEEDS, A_GROUND, A_CONFIG, A_SIMBRIEF, A_SETTINGS, A_FAIL, A_KNEEBOARD, A_STUDY, A_BROWSER };   // 11: xp154 Charts (removed) -> System study

// window manager (efb_shell.lua win_*)
void win_open(int i);
void win_close(int i);
void win_front(int i);
int win_focused();
float desk_h();

// app drawing (apps_*.cpp): canvas origin = the window content's top-left
void app_draw(int i, float w, float h);
extern int SET_PAGE;          // Settings page requested from elsewhere (0 = keep)
void apps_frame();            // once per drawn frame before the shell (settings polling, pulses)

// helpers shared by the apps (apps_common.cpp, efb_apps.lua body / tabs / cols)
typedef float (*BodyFn)(float w);
void body(int key, float w, float h, float top, BodyFn fn);
int tabs(int i, float w, const char *const *labels, int n);
int cols(float w, float xs[2], float *cw);   // returns the number of columns
void pulse(D id);
void later(double dt, void (*fn)());
void draw_wallpaper(float dim = 0);
void toast_tx(int title_tx, int msg_tx, int glyph);
void cmd_once(const char *name);   // commandOnce by name (taps only)

// step buttons on datarefs: the spec lives in a static Step at the call site
struct Step { D id; float d, lo, hi; };
void step_dec(const Hit &h, float, float);
void step_inc(const Hit &h, float, float);
void step_btns(float x, float y, float w, float bh, Step *s, uint32_t idm, uint32_t idp);
void stepper_dr(float x, float y, float w, const char *val, const char *unit, Step *s, float h = 44);
inline Step *stp(Step &s, D id, float d, float lo, float hi) { s = Step{id, d, lo, hi}; return &s; }

// apps
void app_eftab(float w, float h, int i);
void app_load(float w, float h, int i);
void app_calc(float w, float h, int i);
void app_speeds(float w, float h, int i);
void app_ground(float w, float h, int i);
void app_simbrief(float w, float h, int i);
void app_settings(float w, float h, int i);
void app_fail(float w, float h, int i);
void app_kneeboard(float w, float h, int i);
void app_browser(float w, float h, int i);
void app_study(float w, float h, int i);   // xp154 engine_study pages (apps_study.cpp)
void study_frame();                         // study toggle commands -> open / close the app
void kneeboard_paper_draw();   // efb_paper device (2160 x 1296)

}  // namespace efbg
}  // namespace t154
