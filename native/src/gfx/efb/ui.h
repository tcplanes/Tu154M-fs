// Tu-154M native EFB drawing layer (src/gfx/efb): efb_core.lua + the shell widgets of efb_shell.lua on NanoVG.
// The UI works in canvas px with the origin at the TOP-LEFT (y down), as the Lua UI; begin() sets that frame on top of the
// device's y-up transform. Hit regions are registered while drawing (fixed pool, function pointers + int / pointer
// parameters: nothing is allocated per frame) and tested on input.
#pragma once
#include <cstdint>
#include <cstdio>
#include "../gfx.h"
#include "../../sys/efb/efb.h"

namespace t154 {
namespace efbg {
using namespace efb;

struct Col {
  float r, g, b, a;
  operator g::Col() const { return g::Col{r, g, b, a}; }
};
static const Col WHITE_ = {1, 1, 1, 1};
inline Col rgba(float r, float g, float b, float a = 1) { return Col{r, g, b, a}; }
inline Col alpha(Col c, float a) { return Col{c.r, c.g, c.b, a}; }
inline Col mul(Col c, float k) { return Col{c.r * k, c.g * k, c.b * k, c.a}; }

// dataref id by name, looked up once per call site (draw code only)
#define EDR(name) ([]() -> ::t154::D { static ::t154::D id_ = (::t154::D)::t154::dyn(name, 'f'); return id_; }())
inline double DV(D id) { return get(id); }

// ---- theme (efb_shell.lua C / THEMES / ACCENTS) ---------------------------------------------------------------------------
struct Theme {
  Col accent, accent_dk, white, black, text, text2, text3, win_bg, panel, line, line2, title, title_in, bar, bar_hi, bar_sel,
      start_bg, start_hi, red, green, amber, ok_bg, warn_bg, bad_bg, bad_row, field, field_line, btn, btn_dn, btn2, btn_off, nav,
      chip, track;
  bool dark;
};
extern Theme C;
void apply_theme(bool dark, int accent);

enum Align { TL = 0, TC = 1, TR = 2 };
enum { TASKBAR_H = 60, TITLE_H = 46 };

// ---- canvas ----------------------------------------------------------------------------------------------------------------
struct Canvas { float W, H, ox, oy; };
extern Canvas G;
void begin(float w, float h);
void finish();
void push(float dx, float dy);
void pop(float dx, float dy);
void push_clip(float x, float y, float w, float h);
void pop_clip();

void rect(float x, float y, float w, float h, Col c);
void frame(float x, float y, float w, float h, Col c, float t = 1);
void rrect(float x, float y, float w, float h, float r, Col c);
void rframe(float x, float y, float w, float h, float r, Col c, float t = 1);
void circle(float cx, float cy, float r, Col c);
void ring(float cx, float cy, float r, float t, Col c);
void arc(float cx, float cy, float r1, float r2, float a0, float da, Col c);   // SASL degrees (CCW from +x on screen)
void line(float x1, float y1, float x2, float y2, float t, Col c);
void poly(const float *pts, int n, Col c);   // n points, convex
void shadow(float x, float y, float w, float h, float r, float strength = 1);
void tex(int img, float x, float y, float w, float h, Col c = WHITE_);
void texpart(int img, float x, float y, float w, float h, float tx, float ty, float tw, float th, Col c = WHITE_);
void glyph(int gl, float x, float y, float s, Col c = WHITE_);
void icon(int ic, float x, float y, float s);

// text: y = vertical centre of the line
void text(float x, float y, const char *s, float size, bool bold, int align, Col c);
void textf(float x, float y, float size, bool bold, int align, Col c, const char *fmt, ...);
void mtext(float x, float y, const char *s, float size, Col c);   // monospace, left
float measure(const char *s, float size, bool bold = false);
float mmeasure(const char *s, float size);
const char *fit(const char *s, float size, bool bold, float w);   // ring buffer (16 results)
struct Lines { int n; char s[40][256]; };
int wrap(const char *s, float size, bool bold, float w, Lines &out, int max_lines = 40);
const char *fnum(double v, int dec = 0);   // thousands separated (space RU / PL, comma EN), ring buffer
const char *fmt(const char *f, ...);       // ring buffer printf

// ---- immediate-mode input --------------------------------------------------------------------------------------------------
struct Hit;
typedef void (*HitFn)(const Hit &h, float lx, float ly);
typedef void (*DragFn)(const Hit &h, float dx, float dy, float ax, float ay);
typedef void (*WheelFn)(const Hit &h, float v);
typedef void (*UpFn)(const Hit &h);
struct Hit {
  float x, y, w, h;
  HitFn fn = nullptr, down = nullptr;
  DragFn drag = nullptr;
  WheelFn wheel = nullptr;
  UpFn up = nullptr;
  int a = 0, b = 0;
  void *p = nullptr;
  const char *tip = nullptr;
  uint32_t id = 0;
  bool rep = false, nosound = false;
  float ox = 0, oy = 0;   // canvas offset at registration (for absolute -> local)
};
// register a region (local coords) clipped to the current clip; returns the stored record (or a dummy) to fill in
Hit &hit(float x, float y, float w, float h);
inline Hit &hit(float x, float y, float w, float h, HitFn fn, int a = 0, int b = 0, void *p = nullptr) {
  Hit &r = hit(x, y, w, h); r.fn = fn; r.a = a; r.b = b; r.p = p; return r;
}
inline Hit &block(float x, float y, float w, float h) { Hit &r = hit(x, y, w, h); r.nosound = true; return r; }   // swallow input
void reset_hits();
bool pressed_id(uint32_t id);               // the press started on a region with this id
uint32_t hid(const char *s, int k = 0);     // id from a name + index

void mouse_down(float x, float y);
void mouse_hold(float x, float y);
void mouse_up(float x, float y);
void mouse_wheel(float x, float y, float v);
void mouse_move(float x, float y);
void draw_tooltip();
extern double UI_now, UI_last_input;

// scroll areas (key = small int); returns the offset
float scroll_area(int key, float x, float y, float w, float h, float content_h, float *maxs);
void scrollbar(float x, float y, float h, float s, float maxs, float view_h);
float scroll_get(int key);
void scroll_set(int key, float v);

// ---- text fields + touch keyboard ---------------------------------------------------------------------------------------------
struct Field {
  const char *key;
  int max;
  bool upper, mask, nokb;
  const char *(*get)();
  void (*set)(const char *s);
  void (*enter)(const char *s);
  const char *label;
  Field *next;
};
extern Field *FOCUS;
void focus(Field *f);
bool osk_visible();
float osk_height();
void osk_key(int k);
extern bool OSK_FORCED, KB_SHIFT;

// ---- widgets (efb_shell.lua W_*) -----------------------------------------------------------------------------------------------
struct BtnOpt {
  const Col *bg = nullptr, *fg = nullptr, *outline = nullptr;
  bool primary = false, disabled = false, bold = false, rep = false, glyph_right = false;
  int glyph = -1;
  float gs = 0, size = 21, r = 4;
  uint32_t id = 0;
  const char *tip = nullptr;
};
Hit *button(float x, float y, float w, float h, const char *label, HitFn fn, int a, int b, const BtnOpt &o);
inline Hit *button(float x, float y, float w, float h, const char *label, HitFn fn, int a = 0, int b = 0) { return button(x, y, w, h, label, fn, a, b, BtnOpt()); }
void toggle(float x, float y, bool on, HitFn fn, int a = 0, int b = 0);
void tabs_strip(float x, float y, float w, const char *const *labels, int n, int sel, HitFn fn, int a);
void row(float x, float y, float w, const char *label, const char *value, const char *unit, const Col *color = nullptr, bool noline = false);
void stepper(float x, float y, float w, const char *value, const char *unit, HitFn dec, HitFn inc, int a, int b, float h = 44, void *p = nullptr);
void card(float x, float y, float w, float h, const char *title, const Col *tint = nullptr);
void field(float x, float y, float w, Field *f, const char *placeholder);
void led(float x, float y, bool on);
void spinner(float cx, float cy, float r, Col c);
void win_logo(float x, float y, float s, Col c);

// ---- assets ----------------------------------------------------------------------------------------------------------------------
int img(const char *rel);   // "Custom Module/efb_win/<rel>"
void assets_init();

}  // namespace efbg
}  // namespace t154
