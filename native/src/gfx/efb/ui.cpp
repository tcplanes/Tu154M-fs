#include "ui.h"
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <MSFS/Render/nanovg.h>

namespace t154 {
namespace efbg {

Canvas G = {1536, 1024, 0, 0};
Theme C;
double UI_now = 0, UI_last_input = -100;
static NVGcontext *V = nullptr;

static const float ACCENTS[6][3] = {{0.000f, 0.471f, 0.843f}, {0.063f, 0.486f, 0.063f}, {0.792f, 0.314f, 0.063f},
                                    {0.533f, 0.090f, 0.596f}, {0.000f, 0.533f, 0.565f}, {0.761f, 0.224f, 0.702f}};
void apply_theme(bool dark, int accent) {
  int a = (accent >= 1 && accent <= 6) ? accent - 1 : 0;
  C.accent = rgba(ACCENTS[a][0], ACCENTS[a][1], ACCENTS[a][2]);
  C.accent_dk = rgba(0.000f, 0.353f, 0.620f);
  C.white = rgba(1, 1, 1); C.black = rgba(0, 0, 0);
  C.bar = rgba(0.10f, 0.10f, 0.11f, 0.90f); C.bar_hi = rgba(1, 1, 1, 0.10f); C.bar_sel = rgba(1, 1, 1, 0.16f);
  C.start_bg = rgba(0.13f, 0.13f, 0.14f, 0.94f); C.start_hi = rgba(1, 1, 1, 0.08f);
  C.red = rgba(0.91f, 0.07f, 0.14f); C.green = rgba(0.06f, 0.55f, 0.20f); C.amber = rgba(0.85f, 0.55f, 0.0f);
  C.dark = dark;
  if (!dark) {
    C.text = rgba(0.11f, 0.11f, 0.11f); C.text2 = rgba(0.38f, 0.38f, 0.40f); C.text3 = rgba(0.58f, 0.58f, 0.60f);
    C.win_bg = rgba(0.976f, 0.976f, 0.976f); C.panel = rgba(1, 1, 1); C.line = rgba(0.86f, 0.86f, 0.87f); C.line2 = rgba(0.92f, 0.92f, 0.93f);
    C.title = rgba(1, 1, 1); C.title_in = rgba(0.97f, 0.97f, 0.97f); C.field = rgba(1, 1, 1); C.field_line = rgba(0.55f, 0.55f, 0.57f);
    C.btn = rgba(0.90f, 0.90f, 0.91f); C.btn_dn = rgba(0.80f, 0.80f, 0.82f); C.btn2 = rgba(0.95f, 0.95f, 0.96f); C.btn_off = rgba(0.93f, 0.93f, 0.94f);
    C.nav = rgba(0.93f, 0.93f, 0.94f); C.ok_bg = rgba(0.87f, 0.95f, 0.88f); C.warn_bg = rgba(1.0f, 0.95f, 0.82f); C.bad_bg = rgba(0.99f, 0.88f, 0.88f);
    C.bad_row = rgba(0.99f, 0.93f, 0.93f); C.chip = rgba(0.88f, 0.88f, 0.90f); C.track = rgba(0.90f, 0.90f, 0.92f);
  } else {
    C.text = rgba(0.95f, 0.95f, 0.95f); C.text2 = rgba(0.76f, 0.76f, 0.78f); C.text3 = rgba(0.56f, 0.56f, 0.59f);
    C.win_bg = rgba(0.125f, 0.125f, 0.13f); C.panel = rgba(0.17f, 0.17f, 0.18f); C.line = rgba(0.30f, 0.30f, 0.32f); C.line2 = rgba(0.24f, 0.24f, 0.26f);
    C.title = rgba(0.10f, 0.10f, 0.11f); C.title_in = rgba(0.15f, 0.15f, 0.16f); C.field = rgba(0.12f, 0.12f, 0.13f); C.field_line = rgba(0.55f, 0.55f, 0.58f);
    C.btn = rgba(0.26f, 0.26f, 0.28f); C.btn_dn = rgba(0.34f, 0.34f, 0.36f); C.btn2 = rgba(0.22f, 0.22f, 0.24f); C.btn_off = rgba(0.20f, 0.20f, 0.21f);
    C.nav = rgba(0.15f, 0.15f, 0.16f); C.ok_bg = rgba(0.10f, 0.24f, 0.13f); C.warn_bg = rgba(0.30f, 0.24f, 0.08f); C.bad_bg = rgba(0.32f, 0.12f, 0.12f);
    C.bad_row = rgba(0.26f, 0.13f, 0.13f); C.chip = rgba(0.30f, 0.30f, 0.32f); C.track = rgba(0.30f, 0.30f, 0.32f);
  }
}

static int F_REG = 0, F_BOLD = 0, F_MONO = 0, T_GLYPHS = 0, T_ICONS = 0;
int img(const char *rel) {
  char b[200];
  snprintf(b, sizeof b, "efb_win/%s", rel);
  return g::image(b);
}
void assets_init() {
  if (F_REG) return;
  F_REG = g::font("efb_win/fonts/Inter.ttf");
  F_BOLD = g::font("efb_win/fonts/Inter-SemiBold.ttf");
  F_MONO = g::font("efb_win/fonts/JetBrainsMono-Regular.ttf");
  T_GLYPHS = g::image("efb_win/glyphs.png");
  T_ICONS = g::image("efb_win/icons.png");
}

struct Clip { float x, y, w, h; };
static Clip CS[32];
static int CN = 0;
static void apply_clip() {
  if (!V) return;
  if (CN > 0) { const Clip &c = CS[CN - 1]; nvgScissor(V, c.x, c.y, c.w > 0 ? c.w : 0, c.h > 0 ? c.h : 0); }
  else nvgScissor(V, 0, 0, G.W, G.H);
}
void begin(float w, float h) {
  V = g::vg();
  G.W = w; G.H = h; G.ox = 0; G.oy = 0; CN = 0;
  assets_init();
  if (!V) return;
  nvgSave(V);
  nvgTranslate(V, 0, h);
  nvgScale(V, 1, -1);
  apply_clip();
}
void finish() { if (V) { nvgResetScissor(V); nvgRestore(V); } CN = 0; }
void push(float dx, float dy) { G.ox += dx; G.oy += dy; }
void pop(float dx, float dy) { G.ox -= dx; G.oy -= dy; }
void push_clip(float x, float y, float w, float h) {
  x += G.ox; y += G.oy;
  if (CN > 0) {
    const Clip &c = CS[CN - 1];
    float x2 = fminf(x + w, c.x + c.w), y2 = fminf(y + h, c.y + c.h);
    x = fmaxf(x, c.x); y = fmaxf(y, c.y); w = x2 - x; h = y2 - y;
  }
  if (CN < 32) CS[CN++] = Clip{x, y, fmaxf(0, w), fmaxf(0, h)};
  apply_clip();
}
void pop_clip() { if (CN > 0) CN--; apply_clip(); }
static inline bool clipped_out() { return CN > 0 && (CS[CN - 1].w <= 0 || CS[CN - 1].h <= 0); }

static inline NVGcolor NC(Col c) { return nvgRGBAf(c.r, c.g, c.b, c.a); }
void rect(float x, float y, float w, float h, Col c) {
  if (!V || w <= 0 || h <= 0 || c.a <= 0 || clipped_out()) return;
  nvgBeginPath(V); nvgRect(V, x + G.ox, y + G.oy, w, h); nvgFillColor(V, NC(c)); nvgFill(V);
}
void frame(float x, float y, float w, float h, Col c, float t) {
  rect(x, y, w, t, c); rect(x, y + h - t, w, t, c); rect(x, y + t, t, h - 2 * t, c); rect(x + w - t, y + t, t, h - 2 * t, c);
}
void rrect(float x, float y, float w, float h, float r, Col c) {
  if (!V || w <= 0 || h <= 0 || c.a <= 0 || clipped_out()) return;
  r = fminf(r, fminf(w / 2, h / 2));
  nvgBeginPath(V);
  if (r < 1.5f) nvgRect(V, x + G.ox, y + G.oy, w, h); else nvgRoundedRect(V, x + G.ox, y + G.oy, w, h, r);
  nvgFillColor(V, NC(c)); nvgFill(V);
}
void rframe(float x, float y, float w, float h, float r, Col c, float t) {
  if (!V || w <= 0 || h <= 0 || c.a <= 0 || clipped_out()) return;
  r = fminf(r, fminf(w / 2, h / 2));
  nvgBeginPath(V);
  nvgRoundedRect(V, x + G.ox + t / 2, y + G.oy + t / 2, w - t, h - t, fmaxf(0, r - t / 2));
  nvgStrokeWidth(V, t); nvgStrokeColor(V, NC(c)); nvgStroke(V);
}
void circle(float cx, float cy, float r, Col c) {
  if (!V || c.a <= 0 || r <= 0 || clipped_out()) return;
  nvgBeginPath(V); nvgCircle(V, cx + G.ox, cy + G.oy, r); nvgFillColor(V, NC(c)); nvgFill(V);
}
void ring(float cx, float cy, float r, float t, Col c) {
  if (!V || c.a <= 0 || clipped_out()) return;
  nvgBeginPath(V); nvgCircle(V, cx + G.ox, cy + G.oy, r - t / 2); nvgStrokeWidth(V, t); nvgStrokeColor(V, NC(c)); nvgStroke(V);
}
void arc(float cx, float cy, float r1, float r2, float a0, float da, Col c) {
  if (!V || c.a <= 0 || da == 0 || clipped_out()) return;
  float s = -a0 * (float)M_PI / 180.f, e = -(a0 + da) * (float)M_PI / 180.f;
  int dir = da > 0 ? NVG_CCW : NVG_CW;
  float X = cx + G.ox, Y = cy + G.oy;
  nvgBeginPath(V);
  nvgArc(V, X, Y, r2, s, e, dir);
  if (r1 > 0) nvgArc(V, X, Y, r1, e, s, dir == NVG_CW ? NVG_CCW : NVG_CW); else nvgLineTo(V, X, Y);
  nvgClosePath(V); nvgFillColor(V, NC(c)); nvgFill(V);
}
void line(float x1, float y1, float x2, float y2, float t, Col c) {
  if (!V || c.a <= 0 || clipped_out()) return;
  nvgBeginPath(V); nvgMoveTo(V, x1 + G.ox, y1 + G.oy); nvgLineTo(V, x2 + G.ox, y2 + G.oy);
  nvgStrokeWidth(V, fmaxf(1, t)); nvgStrokeColor(V, NC(c)); nvgStroke(V);
}
void poly(const float *p, int n, Col c) {
  if (!V || c.a <= 0 || n < 3 || clipped_out()) return;
  nvgBeginPath(V); nvgMoveTo(V, p[0] + G.ox, p[1] + G.oy);
  for (int i = 1; i < n; i++) nvgLineTo(V, p[2 * i] + G.ox, p[2 * i + 1] + G.oy);
  nvgClosePath(V); nvgFillColor(V, NC(c)); nvgFill(V);
}
void shadow(float x, float y, float w, float h, float r, float strength) {
  for (int i = 6; i >= 1; i--) { float d = i * 3.f; rrect(x - d + 2, y - d + 6, w + 2 * d - 4, h + 2 * d - 4, r + d, rgba(0, 0, 0, 0.022f * strength)); }
}
void texpart(int im, float x, float y, float w, float h, float tx, float ty, float tw, float th, Col c) {
  if (!V || !im || clipped_out()) return;
  nvgSave(V);
  nvgTranslate(V, x + G.ox, y + G.oy + h);
  nvgScale(V, 1, -1);
  g::tex_part(im, 0, 0, w, h, tx, ty, tw, th, c);
  nvgRestore(V);
}
void tex(int im, float x, float y, float w, float h, Col c) {
  if (!V || !im || clipped_out()) return;
  nvgSave(V);
  nvgTranslate(V, x + G.ox, y + G.oy + h);
  nvgScale(V, 1, -1);
  g::tex(im, 0, 0, w, h, c);
  nvgRestore(V);
}
void glyph(int gl, float x, float y, float s, Col c) { if (gl >= 0) texpart(T_GLYPHS, x, y, s, s, gl * 64.f, 0, 64, 64, c); }
void icon(int ic, float x, float y, float s) {
  if (ic == IC_X_CHECKLIST) {
    static int t = g::image("panels_2d/checklist_tex.png");
    rrect(x + s * 0.2f, y + s * 0.02f, s * 0.6f, s * 0.96f, s * 0.08f, rgba(0.13f, 0.14f, 0.15f));
    texpart(t, x + s * 0.22f, y + s * 0.04f, s * 0.56f, s * 0.92f, 0, 1024 - 4 - 395, 240, 395, WHITE_);
    return;
  }
  if (ic >= 0) texpart(T_ICONS, x, y, s, s, ic * 256.f, 0, 256, 256, WHITE_);
}

static void draw_text(int f, float x, float y, const char *s, float size, int align, Col c) {
  if (!V || !s || !*s || c.a <= 0 || clipped_out()) return;
  nvgSave(V);
  nvgTranslate(V, x + G.ox, y + G.oy + size * 0.36f);
  nvgScale(V, 1, -1);
  g::text(f, 0, 0, s, size, c, align == TC ? g::CENTER : align == TR ? g::RIGHT : g::LEFT);
  nvgRestore(V);
}
void text(float x, float y, const char *s, float size, bool bold, int align, Col c) { draw_text(bold ? F_BOLD : F_REG, x, y, s, size, align, c); }
void textf(float x, float y, float size, bool bold, int align, Col c, const char *f, ...) {
  char b[512];
  va_list ap; va_start(ap, f); vsnprintf(b, sizeof b, f, ap); va_end(ap);
  text(x, y, b, size, bold, align, c);
}
void mtext(float x, float y, const char *s, float size, Col c) { draw_text(F_MONO, x, y, s, size, TL, c); }
float measure(const char *s, float size, bool bold) { return (V && s && *s) ? g::text_w(bold ? F_BOLD : F_REG, s, size) : 0; }
float mmeasure(const char *s, float size) { return (V && s && *s) ? g::text_w(F_MONO, s, size) : 0; }

static char RING[24][512];
static int RN = 0;
static char *ring_buf() { RN = (RN + 1) % 24; return RING[RN]; }
const char *fmt(const char *f, ...) {
  char *b = ring_buf();
  va_list ap; va_start(ap, f); vsnprintf(b, 512, f, ap); va_end(ap);
  return b;
}
const char *fit(const char *s, float size, bool bold, float w) {
  if (!s) return "";
  if (measure(s, size, bold) <= w) return s;
  char *b = ring_buf();
  size_t n = strlen(s); if (n > 500) n = 500;
  int lo = 0, hi = (int)n;
  while (lo < hi) {
    int mid = (lo + hi + 1) / 2;
    while (mid > 0 && ((unsigned char)s[mid] & 0xC0) == 0x80) mid--;
    if (mid <= lo) { break; }
    memcpy(b, s, mid); memcpy(b + mid, "\xE2\x80\xA6", 4);
    if (measure(b, size, bold) <= w) lo = mid; else hi = mid - 1;
  }
  while (lo > 0 && ((unsigned char)s[lo] & 0xC0) == 0x80) lo--;
  if (lo <= 0) { b[0] = 0; return b; }
  memcpy(b, s, lo); memcpy(b + lo, "\xE2\x80\xA6", 4);
  return b;
}
int wrap(const char *s, float size, bool bold, float w, Lines &o, int max_lines) {
  o.n = 0;
  if (max_lines > 40) max_lines = 40;
  if (!s) return 0;
  char line[256]; line[0] = 0;
  const char *p = s;
  auto flush = [&]() { if (o.n < max_lines) { snprintf(o.s[o.n], sizeof o.s[0], "%s", line); o.n++; } line[0] = 0; };
  while (*p && o.n < max_lines) {
    if (*p == '\n') { flush(); p++; continue; }
    if (*p == ' ' || *p == '\t') { p++; continue; }
    const char *e = p;
    while (*e && *e != ' ' && *e != '\t' && *e != '\n') e++;
    char word[160]; int wl = (int)(e - p); if (wl > 150) wl = 150;
    memcpy(word, p, wl); word[wl] = 0;
    char t[320];
    if (line[0]) snprintf(t, sizeof t, "%s %s", line, word); else snprintf(t, sizeof t, "%s", word);
    if (!line[0] || (strlen(t) < sizeof line - 1 && measure(t, size, bold) <= w)) snprintf(line, sizeof line, "%s", t);
    else { flush(); snprintf(line, sizeof line, "%s", word); }
    p = e;
  }
  if (o.n < max_lines) flush();
  return o.n;
}
const char *fnum(double v, int dec) {
  if (std::isnan(v)) return "\xE2\x80\x94";
  char s[64]; snprintf(s, sizeof s, "%.*f", dec, v);
  char *b = ring_buf();
  int l = lang();
  const char *sep = l == 1 ? "," : " ";
  const char *p = s; int k = 0;
  if (*p == '-') { b[k++] = '-'; p++; }
  const char *dot = strchr(p, '.');
  int nint = dot ? (int)(dot - p) : (int)strlen(p);
  for (int i = 0; i < nint; i++) {
    b[k++] = p[i];
    int left = nint - 1 - i;
    if (left > 0 && left % 3 == 0) { for (const char *q = sep; *q; q++) b[k++] = *q; }
  }
  if (dot) { b[k++] = l == 1 ? '.' : ','; for (const char *q = dot + 1; *q; q++) b[k++] = *q; }
  b[k] = 0;
  return b;
}

static Hit HITS[600];
static int NH = 0;
static Hit DUMMY;
void reset_hits() { NH = 0; }
Hit &hit(float x, float y, float w, float h) {
  x += G.ox; y += G.oy;
  if (CN > 0) {
    const Clip &c = CS[CN - 1];
    float x2 = fminf(x + w, c.x + c.w), y2 = fminf(y + h, c.y + c.h);
    x = fmaxf(x, c.x); y = fmaxf(y, c.y); w = x2 - x; h = y2 - y;
  }
  if (w <= 0 || h <= 0 || NH >= 600) { DUMMY = Hit(); return DUMMY; }
  Hit &r = HITS[NH++];
  r = Hit();
  r.x = x; r.y = y; r.w = w; r.h = h; r.ox = G.ox; r.oy = G.oy;
  return r;
}
uint32_t hid(const char *s, int k) { uint32_t h = 2166136261u; for (; *s; s++) h = (h ^ (uint8_t)*s) * 16777619u; return (h ^ (uint32_t)k) * 16777619u | 1; }
static inline bool in(const Hit &r, float x, float y) { return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h; }
static int find_hit(float x, float y) { for (int i = NH - 1; i >= 0; i--) if (in(HITS[i], x, y)) return i; return -1; }

struct Press { bool on; Hit r; bool has_r; Hit under; bool has_under; float x, y, x0, y0; double t0; bool moved; };
static Press PR = {};
static double rep_t = 0;
static float hover_x = -1, hover_y = -1;
static const char *hover_tip = nullptr;
bool pressed_id(uint32_t id) { return id && PR.on && PR.has_r && PR.r.id == id; }

void mouse_down(float x, float y) {
  UI_last_input = UI_now;
  int i = find_hit(x, y);
  PR = Press();
  PR.on = true; PR.x = PR.x0 = x; PR.y = PR.y0 = y; PR.t0 = UI_now;
  if (i >= 0) { PR.r = HITS[i]; PR.has_r = true; }
  if (i >= 0 && !HITS[i].drag) {
    for (int k = NH - 1; k >= 0; k--) { const Hit &q = HITS[k]; if (q.drag && q.nosound && in(q, x, y)) { PR.under = q; PR.has_under = true; break; } }
  }
  if (PR.has_r) {
    const Hit &r = PR.r;
    if (r.down) r.down(r, x - r.x, y - r.y);
    if (r.rep && r.fn) { r.fn(r, x - r.x, y - r.y); rep_t = UI_now + 0.45; }
    if (!r.nosound) efb::sound("tap");
  }
  efb::dirty();
}
void mouse_hold(float x, float y) {
  if (!PR.on) return;
  UI_last_input = UI_now;
  float dx = x - PR.x, dy = y - PR.y;
  if (fabsf(x - PR.x0) + fabsf(y - PR.y0) > 12) PR.moved = true;
  const Hit *o = PR.has_r ? &PR.r : nullptr;
  if (o && o->drag && (dx != 0 || dy != 0)) { o->drag(*o, dx, dy, x, y); efb::dirty(); }
  else if (PR.moved && PR.has_under && (dx != 0 || dy != 0)) { PR.under.drag(PR.under, dx, dy, x, y); efb::dirty(); }
  PR.x = x; PR.y = y;
  if (o && o->rep && o->fn && !PR.moved && UI_now >= rep_t) { o->fn(*o, x - o->x, y - o->y); rep_t = UI_now + 0.09; efb::dirty(); }
}
void mouse_up(float x, float y) {
  if (!PR.on) return;
  PR.on = false;
  UI_last_input = UI_now;
  if (PR.has_r) {
    const Hit &o = PR.r;
    if (o.up) o.up(o);
    if (o.fn && !o.rep && !PR.moved && in(o, x, y)) o.fn(o, x - o.x, y - o.y);
    static int nlog = 0;
    if (++nlog <= 80) log("efb tap: down %.0f,%.0f up %.0f,%.0f hit %.0f,%.0f %.0fx%.0f a=%d tip=%s fn=%d moved=%d inside=%d nh=%d", PR.x0, PR.y0, x, y,
                          o.x, o.y, o.w, o.h, o.a, o.tip ? o.tip : "-", o.fn ? 1 : 0, PR.moved ? 1 : 0, in(o, x, y) ? 1 : 0, NH);
  } else { static int nmiss = 0; if (++nmiss <= 40) log("efb tap: %.0f,%.0f no control (nh=%d)", x, y, NH); }
  efb::dirty();
}
void mouse_wheel(float x, float y, float v) {
  UI_last_input = UI_now;
  for (int i = NH - 1; i >= 0; i--) if (HITS[i].wheel && in(HITS[i], x, y)) { HITS[i].wheel(HITS[i], v); break; }
  efb::dirty();
}
void mouse_move(float x, float y) {
  hover_x = x; hover_y = y;
  const char *tip = nullptr;
  int i = find_hit(x, y);
  if (i >= 0) tip = HITS[i].tip;
  if (tip != hover_tip) { hover_tip = tip; efb::dirty(); }
}
void draw_tooltip() {
  const char *tip = nullptr; float px = 0, py = 0;
  if (PR.on && PR.has_r && PR.r.tip) { tip = PR.r.tip; px = PR.x; py = PR.y; }
  else if (hover_tip && hover_x >= 0) { tip = hover_tip; px = hover_x; py = hover_y; }
  if (!tip) return;
  static Lines TL_;
  const float maxw = fminf(520, G.W - 24);
  float w = measure(tip, 18) + 24;
  TL_.n = 0;
  if (w > maxw) { wrap(tip, 18, false, maxw - 24, TL_, 8); w = 0; for (int n = 0; n < TL_.n; n++) w = fmaxf(w, measure(TL_.s[n], 18) + 24); }
  const int nl = TL_.n > 0 ? TL_.n : 1;
  const float th = 10 + nl * 24.f;
  float x = fminf(px + 16, G.W - w - 6), y = py + 26;
  if (y + th > G.H - 64) y = py - th - 12;
  if (y < 4) y = 4;
  rect(x + 2, y + 3, w, th, rgba(0, 0, 0, 0.18f));
  rect(x, y, w, th, C.dark ? rgba(0.17f, 0.17f, 0.18f) : rgba(0.98f, 0.98f, 0.98f));
  frame(x, y, w, th, C.dark ? rgba(0.40f, 0.40f, 0.43f) : rgba(0.55f, 0.55f, 0.58f));
  const Col tc = C.dark ? rgba(0.95f, 0.95f, 0.95f) : rgba(0.11f, 0.11f, 0.11f);
  if (TL_.n > 0) for (int n = 0; n < TL_.n; n++) text(x + 12, y + 17 + n * 24, TL_.s[n], 18, false, TL, tc);
  else text(x + 12, y + 17, tip, 18, false, TL, tc);
}

static float SCR[64], SCRMAX[64];
float scroll_get(int k) { return (k >= 0 && k < 64) ? SCR[k] : 0; }
void scroll_set(int k, float v) { if (k >= 0 && k < 64) SCR[k] = v; }
float scroll_area(int key, float x, float y, float w, float h, float content_h, float *maxs_out) {
  if (key < 0 || key >= 64) key = 63;
  float maxs = fmaxf(0, content_h - h);
  float s = fminf(maxs, fmaxf(0, SCR[key]));
  SCR[key] = s; SCRMAX[key] = maxs;
  Hit &r = hit(x, y, w, h);
  r.nosound = true; r.a = key;
  r.drag = [](const Hit &h, float, float dy, float, float) { SCR[h.a] = fmaxf(0, fminf(SCRMAX[h.a], SCR[h.a] - dy)); };
  r.wheel = [](const Hit &h, float v) { SCR[h.a] = fmaxf(0, fminf(SCRMAX[h.a], SCR[h.a] - v * 60)); };
  if (maxs_out) *maxs_out = maxs;
  return s;
}
static const float SB_W = 16;
static float SB_TRACK[64], SB_TY[64], SB_TH[64];
void scrollbar(float x, float y, float h, float s, float maxs, float view_h, int key) {
  if (maxs <= 0) return;
  const float bx = x + 6 - SB_W;
  float th = fmaxf(56, h * view_h / (view_h + maxs));
  float ty = y + (h - th) * (s / maxs);
  rrect(bx, y, SB_W, h, SB_W / 2, rgba(0.5f, 0.5f, 0.5f, 0.14f));
  rrect(bx + 2, ty, SB_W - 4, th, (SB_W - 4) / 2, rgba(0.5f, 0.5f, 0.5f, 0.70f));
  if (key < 0 || key >= 64) return;
  SB_TRACK[key] = fmaxf(1, h - th);
  Hit &r = hit(bx - 6, y, SB_W + 10, h);
  r.nosound = true; r.a = key; SB_TY[key] = ty; SB_TH[key] = th;
  r.down = [](const Hit &h, float, float py) {
    const float ay = h.y - h.oy + py;
    const float page = SB_TRACK[h.a] + SB_TH[h.a];
    if (ay < SB_TY[h.a]) SCR[h.a] = fmaxf(0, SCR[h.a] - page);
    else if (ay > SB_TY[h.a] + SB_TH[h.a]) SCR[h.a] = fminf(SCRMAX[h.a], SCR[h.a] + page);
  };
  r.drag = [](const Hit &h, float, float dy, float, float) {
    SCR[h.a] = fmaxf(0, fminf(SCRMAX[h.a], SCR[h.a] + dy * SCRMAX[h.a] / SB_TRACK[h.a]));
  };
  r.wheel = [](const Hit &h, float v) { SCR[h.a] = fmaxf(0, fminf(SCRMAX[h.a], SCR[h.a] - v * 60)); };
}

Field *FOCUS = nullptr;
bool OSK_FORCED = false, KB_SHIFT = false;
void focus(Field *f) { FOCUS = f; efb::dirty(); }
bool osk_visible() { return (FOCUS && !FOCUS->nokb) || OSK_FORCED; }
float osk_height() { return osk_visible() ? floorf(fminf(G.H * 0.40f, 380)) : 0; }

Hit *button(float x, float y, float w, float h, const char *label, HitFn fn, int a, int b, const BtnOpt &o) {
  bool down = pressed_id(o.id);
  Col bg = o.bg ? *o.bg : (o.primary ? C.accent : C.btn);
  if (o.disabled) bg = C.btn_off;
  if (down) bg = Col{bg.r * 0.85f, bg.g * 0.85f, bg.b * 0.85f, bg.a};
  rrect(x, y, w, h, o.r, bg);
  if (o.outline) rframe(x, y, w, h, o.r, *o.outline, 1);
  Col fg = o.fg ? *o.fg : (o.primary ? C.white : C.text);
  if (o.disabled) fg = C.text3;
  float size = o.size;
  if (o.glyph >= 0 && o.glyph_right) {
    float gs = o.gs > 0 ? o.gs : 18;
    text(x + 16, y + h / 2, fit(label, size, o.bold, w - gs - 40), size, o.bold, TL, fg);
    glyph(o.glyph, x + w - gs - 12, y + (h - gs) / 2, gs, fg);
  } else if (o.glyph >= 0) {
    float gs = o.gs > 0 ? o.gs : 26;
    if (label && *label) {
      float tw = measure(label, size, o.bold);
      float x0 = x + (w - gs - 10 - tw) / 2;
      if (x0 < x + 6) x0 = x + 6;
      glyph(o.glyph, x0, y + (h - gs) / 2, gs, fg);
      text(x0 + gs + 10, y + h / 2, fit(label, size, o.bold, w - gs - 24), size, o.bold, TL, fg);
    } else glyph(o.glyph, x + (w - gs) / 2, y + (h - gs) / 2, gs, fg);
  } else text(x + w / 2, y + h / 2, fit(label, size, o.bold, w - 12), size, o.bold, TC, fg);
  if (!o.disabled && fn) {
    Hit &r = hit(x, y, w, h, fn, a, b);
    r.rep = o.rep; r.id = o.id; r.tip = o.tip;
    return &r;
  }
  return nullptr;
}
void toggle(float x, float y, bool on, HitFn fn, int a, int b) {
  float w = 50, h = 24;
  if (on) { rrect(x, y, w, h, 12, C.accent); circle(x + w - 12, y + 12, 6, C.white); }
  else { rframe(x, y, w, h, 12, C.text, 2); circle(x + 12, y + 12, 6, C.text); }
  if (fn) hit(x - 6, y - 8, w + 12, h + 16, fn, a, b);
}
void tabs_strip(float x, float y, float w, const char *const *labels, int n, int sel, HitFn fn, int a) {
  float cx = x;
  for (int k = 1; k <= n; k++) {
    const char *lab = labels[k - 1];
    float tw = measure(lab, 23, k == sel) + 30;
    text(cx + 15, y + 22, lab, 23, k == sel, TL, k == sel ? C.text : C.text2);
    if (k == sel) rect(cx + 15, y + 42, tw - 30, 3, C.accent);
    hit(cx, y, tw, 48, fn, a, k);
    cx += tw;
  }
  rect(x, y + 47, w, 1, C.line);
}
void row(float x, float y, float w, const char *label, const char *value, const char *unit, const Col *color, bool noline) {
  text(x, y + 20, fit(label, 20, false, w * 0.62f), 20, false, TL, C.text2);
  const char *v = value ? value : "";
  if (unit && *unit) {
    float uw = measure(unit, 18);
    text(x + w, y + 20, unit, 18, false, TR, C.text3);
    text(x + w - uw - 8, y + 20, v, 22, true, TR, color ? *color : C.text);
  } else text(x + w, y + 20, v, 22, true, TR, color ? *color : C.text);
  if (!noline) rect(x, y + 40, w, 1, C.line2);
}
void stepper(float x, float y, float w, const char *value, const char *unit, HitFn dec, HitFn inc, int a, int b, float h, void *p) {
  rrect(x, y, w, h, 4, C.field); rframe(x, y, w, h, 4, C.field_line, 1);
  BtnOpt o; o.glyph = GL_minus; o.gs = 22; o.rep = true; o.bg = &C.btn2;
  o.id = hid("stm", (int)(x * 7 + y * 131));
  Hit *r1 = button(x + 2, y + 2, h - 4, h - 4, "", dec, a, b, o);
  if (r1) r1->p = p;
  o.glyph = GL_plus; o.id = hid("stp", (int)(x * 7 + y * 131));
  Hit *r2 = button(x + w - h + 2, y + 2, h - 4, h - 4, "", inc, a, b, o);
  if (r2) r2->p = p;
  const char *s = (unit && *unit) ? fmt("%s %s", value, unit) : value;
  text(x + w / 2, y + h / 2, fit(s, 22, true, w - 2 * h), 22, true, TC, C.text);
}
void card(float x, float y, float w, float h, const char *title, const Col *tint) {
  rrect(x, y + 1, w, h, 8, rgba(0, 0, 0, 0.06f));
  rrect(x, y, w, h, 8, tint ? *tint : C.panel);
  if (title) text(x + 18, y + 26, fit(title, 21, true, w - 36), 21, true, TL, C.text);
}
void field(float x, float y, float w, Field *f, const char *placeholder) {
  bool foc = FOCUS == f;
  rrect(x, y, w, 44, 4, C.field);
  rframe(x, y, w, 44, 4, foc ? C.accent : C.field_line, foc ? 2 : 1);
  const char *s = f->get ? f->get() : "";
  if (!*s && !foc) text(x + 12, y + 22, fit(placeholder ? placeholder : "", 20, false, w - 24), 20, false, TL, C.text3);
  else {
    const char *shown = fit(s, 22, false, w - 30);
    text(x + 12, y + 22, shown, 22, false, TL, C.text);
    if (foc && ((int)floor(UI_now * 2)) % 2 == 0) rect(x + 13 + measure(shown, 22), y + 10, 2, 24, C.text);
  }
  hit(x, y, w, 44, [](const Hit &h, float, float) { focus((Field *)h.p); }, 0, 0, f);
}
void led(float x, float y, bool on) { circle(x, y, 8, on ? rgba(0.13f, 0.70f, 0.30f) : rgba(0.85f, 0.22f, 0.20f)); }
void spinner(float cx, float cy, float r, Col c) {
  for (int k = 0; k <= 5; k++) {
    double ph = fmod(UI_now * 1.3 - k * 0.09, 1.6); if (ph < 0) ph += 1.6;
    if (ph < 1.0) {
      double e = ph < 0.5 ? 2 * ph * ph : 1 - 2 * (1 - ph) * (1 - ph);
      double a = (90 - e * 360 - 10) * M_PI / 180;
      circle(cx + r * (float)cos(a), cy - r * (float)sin(a), 3.4f, c);
    }
  }
}
void win_logo(float x, float y, float s, Col c) {
  rect(x, y, s, s * 0.22f, c);
  rect(x + s * 0.37f, y + s * 0.22f, s * 0.26f, s * 0.78f, c);
}

}
}
