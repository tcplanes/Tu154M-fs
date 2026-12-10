#pragma once
#include "ui.h"

namespace t154 {
namespace efbg {

struct App { const char *id; int icon; int title; float minw, minh; bool hidden; };
enum { NAPP = 12 };
extern const App APPS[NAPP + 1];
enum { A_EFTAB = 1, A_CHECKLIST = 1, A_LOAD, A_CALC, A_SPEEDS, A_GROUND, A_CONFIG, A_SIMBRIEF, A_SETTINGS, A_FAIL, A_KNEEBOARD, A_STUDY, A_CHARTS };

#if defined(_MSFS_WASM) && !defined(T154_MSFS2020)
#define T154_HAS_CHARTS 1
#else
#define T154_HAS_CHARTS 0
#endif

void win_open(int i);
void win_close(int i);
void win_front(int i);
int win_focused();
float desk_h();

void app_draw(int i, float w, float h);
extern int SET_PAGE;
void apps_frame();

typedef float (*BodyFn)(float w);
void body(int key, float w, float h, float top, BodyFn fn);
int tabs(int i, float w, const char *const *labels, int n);
int cols(float w, float xs[2], float *cw);
void pulse(D id);
void later(double dt, void (*fn)());
void draw_wallpaper(float dim = 0);
void toast_tx(int title_tx, int msg_tx, int glyph);
void cmd_once(const char *name);

struct Step { D id; float d, lo, hi; };
void step_dec(const Hit &h, float, float);
void step_inc(const Hit &h, float, float);
void step_btns(float x, float y, float w, float bh, Step *s, uint32_t idm, uint32_t idp);
void stepper_dr(float x, float y, float w, const char *val, const char *unit, Step *s, float h = 44);
inline Step *stp(Step &s, D id, float d, float lo, float hi) { s = Step{id, d, lo, hi}; return &s; }

void app_eftab(float w, float h, int i);
void app_checklist(float w, float h, int i);
void app_load(float w, float h, int i);
void app_calc(float w, float h, int i);
void app_speeds(float w, float h, int i);
void app_ground(float w, float h, int i);
void app_simbrief(float w, float h, int i);
void app_settings(float w, float h, int i);
void app_fail(float w, float h, int i);
void app_kneeboard(float w, float h, int i);
void app_charts(float w, float h, int i);
void app_study(float w, float h, int i);
void app_callouts(float w, float h, int i);
void study_frame();
void kneeboard_paper_draw();

}
}
