// Tu-154M native EFB: drawing library of the system study pages (xp154 engine_study/study_lib.lua, global STUDY).
// The pages are drawn in their own xp154 coordinates (W x H px, origin bottom-left, y UP, text y = baseline) on the GFX
// helpers (gfx.h, SASL semantics); apps_study.cpp sets the transform that fits the page into the EFB window.
#pragma once
#include "../gfx.h"
#include "../../sys/efb/efb.h"

namespace t154 {
namespace efbg {
namespace sl {

using g::Col;
struct Pal {
  Col bg, bg2, panel, panel2, head, edge, grid, grid2, txt, dim, faint, green, amber, red, cyan, white, black, off, casing,
      fuel, fuel_d, hs1, hs2, hs3, hs4, ac, dc, v36, roll, pitch, yaw, sky, ground;
};
extern const Pal C;
inline Col A(Col c, float a) { return Col{c.r, c.g, c.b, a}; }
inline Col mix(Col a, Col b, float t) { return Col{a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, 1}; }

enum Font { REG = 0, BOLD = 1, MONO = 2 };
void fonts();   // load once
extern float phase;   // flow chevron phase 0..1 (advances at 5 Hz)

// text (baseline y); TR defaults to the mono font as xp154
void T(float x, float y, const char *s, float size = 13, Col c = Col{0.90f, 0.92f, 0.95f, 1}, int font = REG);
void TR(float x, float y, const char *s, float size = 13, Col c = Col{0.90f, 0.92f, 0.95f, 1}, int font = MONO);
void TC(float x, float y, const char *s, float size = 13, Col c = Col{0.90f, 0.92f, 0.95f, 1}, int font = REG);
float measure(const char *s, float size, int font = REG);
const char *fmt(const char *f, ...);   // ring buffer

void R(float x, float y, float w, float h, Col c);
void FR(float x, float y, float w, float h, Col c);
void L(float x1, float y1, float x2, float y2, Col c);
void WL(float x1, float y1, float x2, float y2, float w, Col c);
void circle(float x, float y, float r, Col c);
void ring(float x, float y, float r, float t, Col c);
void arc(float x, float y, float r1, float r2, float a0, float da, Col c);
void poly(const float *p, int npts, Col c);
void tri(float x1, float y1, float x2, float y2, float x3, float y3, Col c);
void wpoly(const float *p, int npts, float w, Col c);   // drawWidePolyLine
void rrect(float x, float y, float w, float h, float r, Col c);
void rframe(float x, float y, float w, float h, float r, float t, Col c);
void card(float x, float y, float w, float h, const char *title, Col accent, const char *right = nullptr);
void header(float W, float H, const char *title, const char *sub);
void arrow(float x, float y, float dx, float dy, float s, Col c);
void pipe(const float *pts, int npts, int state, Col col, float w = 5);
void pump(float x, float y, float r, int st, const char *label = nullptr, Col col = Col{0.30f, 0.84f, 0.47f, 1}, const char *sub = nullptr);
void valve(float x, float y, float r, bool open, bool horiz, Col col, const char *label = nullptr, bool fail = false);
void tank(float x, float y, float w, float h, float frac, Col col, const char *title, const char *l1, const char *l2, bool warn = false);
void hbar(float x, float y, float w, float h, float frac, Col c);
void cbar(float x, float y, float w, float h, float v, Col c);
void vbar(float x, float y, float w, float h, float frac, Col c);
struct Band { float v0, v1; Col c; };
void dial(float cx, float cy, float r, float v, float vmin, float vmax, const Band *b, int nb, const char *label, const char *val,
          const char *unit, Col col);
void lamp(float x, float y, float w, float h, const char *text, bool on, Col col, float size = 11);
void kv(float x, float y, float w, const char *k, const char *v, Col vc, float size = 11);
float para(float x, float y, float w, const char *text, float size, Col c, float lh);
int clip_poly(const float *p, int n, float x0, float y0, float x1, float y1, float *out, int cap);   // returns points
bool clip_seg(float &ax, float &ay, float &bx, float &by, float x0, float y0, float x1, float y1);
void adi(float cx, float cy, float r, float bank, float pitch, const float *tgt_bank);

// ring buffer (ST.ring): NaN = gap
struct Ring { int N, n, head; float v[360]; };
void rinit(Ring &r, int N);
void rpush(Ring &r, float x);
float rget(const Ring &r, int i);   // 1 oldest .. n newest
struct Series { const Ring *r; Col col; const char *label; float w; };
void graph(float x, float y, float w, float h, const Series *s, int ns, float ymin, float ymax, const char *ylab);

// failures (ST.FS / fstate / faillist)
struct FS { const char *name; int h; bool sim, rnd; int st; char txt[24]; };
void fs_bind(FS &f, const char *name, const char *dr, bool sim, bool rnd = false);
int fstate(FS &f);                                    // 0 ok, 1 armed, 2 failed (fills txt)
void fsample(FS *list, int n, int &nf, int &na);
float faillist(float x, float y, float w, FS *const *list, int n, int maxrows, float size);

}  // namespace sl
}  // namespace efbg
}  // namespace t154
