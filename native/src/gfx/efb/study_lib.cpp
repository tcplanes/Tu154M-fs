// Tu-154M native EFB: study page drawing library (xp154 engine_study/study_lib.lua on gfx.h). See study_lib.h.
#include "study_lib.h"
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>

namespace t154 {
namespace efbg {
namespace sl {

static Col K(float r, float g, float b, float a = 1) { return Col{r, g, b, a}; }
const Pal C = {
  K(0.055f, 0.063f, 0.078f), K(0.075f, 0.085f, 0.105f), K(0.098f, 0.110f, 0.135f), K(0.135f, 0.148f, 0.178f),
  K(0.115f, 0.128f, 0.160f), K(0.22f, 0.245f, 0.29f), K(0.20f, 0.22f, 0.26f), K(0.15f, 0.165f, 0.195f),
  K(0.90f, 0.92f, 0.95f), K(0.55f, 0.59f, 0.66f), K(0.36f, 0.39f, 0.45f),
  K(0.30f, 0.84f, 0.47f), K(1.0f, 0.71f, 0.20f), K(0.97f, 0.30f, 0.26f), K(0.38f, 0.78f, 0.98f), K(1, 1, 1), K(0, 0, 0),
  K(0.27f, 0.29f, 0.33f), K(0.035f, 0.04f, 0.05f),
  K(0.98f, 0.78f, 0.30f), K(0.42f, 0.32f, 0.10f),
  K(0.36f, 0.62f, 1.0f), K(0.33f, 0.86f, 0.52f), K(0.86f, 0.56f, 1.0f), K(0.98f, 0.62f, 0.30f),
  K(0.30f, 0.88f, 0.80f), K(1.0f, 0.74f, 0.28f), K(0.72f, 0.60f, 1.0f),
  K(0.40f, 0.74f, 1.0f), K(0.36f, 0.88f, 0.52f), K(1.0f, 0.62f, 0.34f),
  K(0.18f, 0.42f, 0.70f), K(0.42f, 0.29f, 0.16f),
};
float phase = 0;

static int F[3];
void fonts() {
  if (F[0]) return;
  F[0] = g::font("efb_win/fonts/Inter.ttf");
  F[1] = g::font("efb_win/fonts/Inter-SemiBold.ttf");
  F[2] = g::font("efb_win/fonts/JetBrainsMono-Regular.ttf");
}
static int fid(int f) { return F[f >= 0 && f <= 2 ? f : 0]; }
void T(float x, float y, const char *s, float size, Col c, int font) { g::text(fid(font), x, y, s, size, c, g::LEFT); }
void TR(float x, float y, const char *s, float size, Col c, int font) { g::text(fid(font), x, y, s, size, c, g::RIGHT); }
void TC(float x, float y, const char *s, float size, Col c, int font) { g::text(fid(font), x, y, s, size, c, g::CENTER); }
float measure(const char *s, float size, int font) {
  float w = g::text_w(fid(font), s, size);
  return w > 0 ? w : (float)strlen(s) * size * 0.53f;
}
static char RB[32][192];
static int RBN = 0;
const char *fmt(const char *f, ...) {
  RBN = (RBN + 1) % 32;
  va_list ap; va_start(ap, f); vsnprintf(RB[RBN], sizeof RB[0], f, ap); va_end(ap);
  return RB[RBN];
}

void R(float x, float y, float w, float h, Col c) { g::rect(x, y, w, h, c); }
void FR(float x, float y, float w, float h, Col c) { g::frame(x, y, w, h, c, 1); }
void L(float x1, float y1, float x2, float y2, Col c) { g::line(x1, y1, x2, y2, c, 1); }
void WL(float x1, float y1, float x2, float y2, float w, Col c) { g::line(x1, y1, x2, y2, c, w); }
void circle(float x, float y, float r, Col c) { g::circle(x, y, r, true, c); }
void ring(float x, float y, float r, float t, Col c) { g::arc(x, y, r - t, r, 0, 360, c); }
void arc(float x, float y, float r1, float r2, float a0, float da, Col c) { g::arc(x, y, r1, r2, a0, da, c); }
void poly(const float *p, int n, Col c) { g::poly(p, n, c); }
void tri(float x1, float y1, float x2, float y2, float x3, float y3, Col c) { g::tri(x1, y1, x2, y2, x3, y3, c); }
void wpoly(const float *p, int n, float w, Col c) { g::polyline(p, n, c, w); }

void rrect(float x, float y, float w, float h, float r, Col c) {
  r = fminf(r, fminf(w / 2, h / 2));
  if (r < 1) { R(x, y, w, h, c); return; }
  R(x + r, y, w - 2 * r, h, c); R(x, y + r, r, h - 2 * r, c); R(x + w - r, y + r, r, h - 2 * r, c);
  sl::arc(x + r, y + r, 0, r, 180, 90, c); sl::arc(x + w - r, y + r, 0, r, 270, 90, c);
  sl::arc(x + r, y + h - r, 0, r, 90, 90, c); sl::arc(x + w - r, y + h - r, 0, r, 0, 90, c);
}
void rframe(float x, float y, float w, float h, float r, float t, Col c) {
  r = fminf(r, fminf(w / 2, h / 2));
  R(x + r, y, w - 2 * r, t, c); R(x + r, y + h - t, w - 2 * r, t, c);
  R(x, y + r, t, h - 2 * r, c); R(x + w - t, y + r, t, h - 2 * r, c);
  if (r >= 1) {
    sl::arc(x + r, y + r, r - t, r, 180, 90, c); sl::arc(x + w - r, y + r, r - t, r, 270, 90, c);
    sl::arc(x + r, y + h - r, r - t, r, 90, 90, c); sl::arc(x + w - r, y + h - r, r - t, r, 0, 90, c);
  }
}
void card(float x, float y, float w, float h, const char *title, Col accent, const char *right) {
  rrect(x, y, w, h, 7, C.panel);
  rframe(x, y, w, h, 7, 1, C.edge);
  if (title) {
    R(x + 10, y + h - 22, 3, 13, accent);
    T(x + 19, y + h - 20, title, 13, C.txt, BOLD);
    if (right) TR(x + w - 10, y + h - 20, right, 11, C.dim, REG);
    R(x + 8, y + h - 29, w - 16, 1, C.grid2);
  }
}
void header(float W, float H, const char *title, const char *sub) {
  R(0, H - 38, W, 38, C.head);
  R(0, H - 39, W, 1, C.edge);
  R(14, H - 28, 4, 18, C.cyan);
  T(26, H - 25, title, 16, C.txt, BOLD);
  if (sub) T(26 + measure(title, 16, BOLD) + 18, H - 25, sub, 12, C.dim, MONO);
  TR(W - 14, H - 25, "study  -  display only", 11, C.faint, REG);
}
void arrow(float x, float y, float dx, float dy, float s, Col c) {
  float l = sqrtf(dx * dx + dy * dy);
  if (l < 1e-6f) return;
  dx /= l; dy /= l;
  float px = -dy, py = dx;
  sl::tri(x + dx * s, y + dy * s, x - dx * s * 0.6f + px * s * 0.75f, y - dy * s * 0.6f + py * s * 0.75f,
      x - dx * s * 0.6f - px * s * 0.75f, y - dy * s * 0.6f - py * s * 0.75f, c);
}
void pipe(const float *p, int n, int state, Col col, float w) {
  if (n < 2) return;
  bool live = state == 1 || state == 2;
  Col c = live ? col : state == 3 ? C.amber : state == 4 ? C.red : C.off;
  for (int i = 0; i + 1 < n; i++) WL(p[2 * i], p[2 * i + 1], p[2 * i + 2], p[2 * i + 3], w + 4, C.casing);
  for (int i = 0; i < n; i++) circle(p[2 * i], p[2 * i + 1], (w + 4) / 2, C.casing);
  Col core = live ? c : mix(c, C.panel, 0.25f);
  for (int i = 0; i + 1 < n; i++) WL(p[2 * i], p[2 * i + 1], p[2 * i + 2], p[2 * i + 3], w, core);
  for (int i = 1; i + 1 < n; i++) circle(p[2 * i], p[2 * i + 1], w / 2, core);
  if (state == 2) {
    Col dark = mix(c, C.casing, 0.55f);
    const float sp = 26, off = phase * 26;
    for (int i = 0; i + 1 < n; i++) {
      float x1 = p[2 * i], y1 = p[2 * i + 1], x2 = p[2 * i + 2], y2 = p[2 * i + 3], dx = x2 - x1, dy = y2 - y1;
      float len = sqrtf(dx * dx + dy * dy);
      if (len > 14) for (float s = fmodf(off, sp) + 7; s < len - 6; s += sp) arrow(x1 + dx * s / len, y1 + dy * s / len, dx, dy, w * 0.62f, dark);
    }
  }
}
void pump(float x, float y, float r, int st, const char *label, Col col, const char *sub) {
  Col fill = st == 1 ? col : st == 2 ? C.amber : st == 3 ? C.red : C.off;
  circle(x, y, r + 2, C.casing);
  circle(x, y, r, st == 1 ? mix(fill, C.panel, 0.35f) : mix(fill, C.panel, 0.55f));
  ring(x, y, r, 2, fill);
  if (st == 3) {
    WL(x - r * 0.55f, y - r * 0.55f, x + r * 0.55f, y + r * 0.55f, 2.5f, C.txt);
    WL(x - r * 0.55f, y + r * 0.55f, x + r * 0.55f, y - r * 0.55f, 2.5f, C.txt);
  } else sl::tri(x - r * 0.5f, y - r * 0.45f, x + r * 0.5f, y - r * 0.45f, x, y + r * 0.6f, st == 1 ? C.txt : mix(fill, C.txt, 0.3f));
  if (label) TC(x, y - r - 13, label, 10, st == 1 ? C.txt : C.dim, REG);
  if (sub) TC(x, y - r - 24, sub, 9, C.faint, MONO);
}
void valve(float x, float y, float r, bool open, bool horiz, Col col, const char *label, bool fail) {
  Col c = fail ? C.red : open ? col : C.amber;
  circle(x, y, r + 2, C.casing);
  circle(x, y, r, C.panel2);
  ring(x, y, r, 2, c);
  bool along = (open && horiz) || (!open && !horiz);
  if (along) WL(x - r * 0.75f, y, x + r * 0.75f, y, 3, c); else WL(x, y - r * 0.75f, x, y + r * 0.75f, 3, c);
  if (label) TC(x, y + r + 5, label, 9, C.dim, REG);
}
void tank(float x, float y, float w, float h, float frac, Col col, const char *title, const char *l1, const char *l2, bool warn) {
  frac = fmaxf(0, fminf(1, frac));
  rrect(x, y, w, h, 6, C.bg2);
  float fh = (h - 4) * frac;
  if (fh > 0.5f) {
    rrect(x + 2, y + 2, w - 4, fh, 4, mix(col, C.bg2, 0.62f));
    if (fh > 3) R(x + 4, y + 2 + fh - 2.5f, w - 8, 2.5f, mix(col, C.bg2, 0.15f));
  }
  for (int k = 1; k <= 3; k++) R(x + w - 9, y + h * k / 4, 6, 1, C.grid);
  rframe(x, y, w, h, 6, 1.5f, warn ? C.amber : mix(col, C.edge, 0.55f));
  if (title) TC(x + w / 2, y + h - 17, title, 12, C.txt, BOLD);
  if (l1) TC(x + w / 2, y + h / 2 - 6, l1, 13, C.txt, MONO);
  if (l2) TC(x + w / 2, y + h / 2 - 21, l2, 10, C.dim, REG);
}
void hbar(float x, float y, float w, float h, float f, Col c) {
  f = fmaxf(0, fminf(1, f));
  rrect(x, y, w, h, h / 2, C.bg2);
  if (f > 0) rrect(x, y, fmaxf(h, w * f), h, h / 2, c);
}
void cbar(float x, float y, float w, float h, float v, Col c) {
  if (!std::isfinite(v)) v = 0;
  v = fmaxf(-1, fminf(1, v));
  rrect(x, y, w, h, 3, C.bg2);
  float cx = x + w / 2;
  if (v >= 0) R(cx, y + 1, (w / 2 - 1) * v, h - 2, c); else R(cx + (w / 2 - 1) * v, y + 1, -(w / 2 - 1) * v, h - 2, c);
  R(cx - 0.5f, y - 2, 1, h + 4, C.dim);
}
void vbar(float x, float y, float w, float h, float f, Col c) {
  f = fmaxf(0, fminf(1, f));
  rrect(x, y, w, h, 3, C.bg2);
  if (f > 0) rrect(x, y, w, fmaxf(3, h * f), 3, c);
  rframe(x, y, w, h, 3, 1, C.grid);
}
void dial(float cx, float cy, float r, float v, float vmin, float vmax, const Band *b, int nb, const char *label, const char *val,
          const char *unit, Col col) {
  auto ang = [&](float x) { float f = fmaxf(0, fminf(1, (x - vmin) / (vmax - vmin))); return 225 - 270 * f; };
  circle(cx, cy, r + 3, C.casing);
  circle(cx, cy, r, C.bg2);
  sl::arc(cx, cy, r - 5, r - 1, -45, 270, C.grid);
  for (int k = 0; k < nb; k++) { float a1 = ang(b[k].v0), a0 = ang(b[k].v1); sl::arc(cx, cy, r - 7, r - 1, a0, a1 - a0, b[k].c); }
  for (int k = 0; k <= 10; k++) {
    float a = (225 - 27 * k) * (float)M_PI / 180, r1 = (k % 5 == 0) ? r - 13 : r - 9;
    L(cx + cosf(a) * r1, cy + sinf(a) * r1, cx + cosf(a) * (r - 7), cy + sinf(a) * (r - 7), C.dim);
  }
  float a = ang(v) * (float)M_PI / 180;
  WL(cx - cosf(a) * 6, cy - sinf(a) * 6, cx + cosf(a) * (r - 10), cy + sinf(a) * (r - 10), 3, col);
  circle(cx, cy, 5, col);
  circle(cx, cy, 2.5f, C.casing);
  if (val) TC(cx, cy - r * 0.52f, val, fmaxf(11, r * 0.30f), col, MONO);
  if (unit) TC(cx, cy - r * 0.52f - 12, unit, 9, C.dim, REG);
  if (label) TC(cx, cy - r - 17, label, 11, C.txt, BOLD);
}
void lamp(float x, float y, float w, float h, const char *text, bool on, Col col, float size) {
  if (on) {
    rrect(x - 1, y - 1, w + 2, h + 2, 5, A(col, 0.25f));
    rrect(x, y, w, h, 4, mix(col, C.casing, 0.62f));
    rframe(x, y, w, h, 4, 1.5f, col);
    TC(x + w / 2, y + h / 2 - size * 0.36f, text, size, mix(col, C.white, 0.45f), BOLD);
  } else {
    rrect(x, y, w, h, 4, C.bg2);
    rframe(x, y, w, h, 4, 1, C.grid);
    TC(x + w / 2, y + h / 2 - size * 0.36f, text, size, C.faint, BOLD);
  }
}
void kv(float x, float y, float w, const char *k, const char *v, Col vc, float size) {
  T(x, y, k, size, C.dim, REG);
  TR(x + w, y, v, size, vc, MONO);
}

// wrapped paragraph: line breaks cached per (text, width, size)
struct Wrap { const char *text; float w, size; int n; short a[24], b[24]; };
static Wrap WC[24];
static int WCN = 0;
float para(float x, float y, float w, const char *text, float size, Col c, float lh) {
  Wrap *wr = nullptr;
  for (int i = 0; i < WCN; i++) if (WC[i].text == text && WC[i].w == w && WC[i].size == size) { wr = &WC[i]; break; }
  if (!wr) {
    wr = &WC[WCN < 24 ? WCN++ : 23];
    wr->text = text; wr->w = w; wr->size = size; wr->n = 0;
    int len = (int)strlen(text), ls = 0, le = 0, i = 0;
    char buf[512];
    while (i <= len && wr->n < 24) {
      while (i < len && text[i] == ' ') i++;
      int ws = i;
      while (i < len && text[i] != ' ') i++;
      if (ws >= len) break;
      int ce = i;   // candidate end
      int n = ce - ls < (int)sizeof buf - 1 ? ce - ls : (int)sizeof buf - 1;
      memcpy(buf, text + ls, n); buf[n] = 0;
      if (le > ls && measure(buf, size, REG) > w) {
        wr->a[wr->n] = (short)ls; wr->b[wr->n] = (short)le; wr->n++;
        ls = ws;
      }
      le = ce;
    }
    if (le > ls && wr->n < 24) { wr->a[wr->n] = (short)ls; wr->b[wr->n] = (short)le; wr->n++; }
  }
  char buf[512];
  for (int k = 0; k < wr->n; k++) {
    int n = wr->b[k] - wr->a[k];
    if (n > (int)sizeof buf - 1) n = sizeof buf - 1;
    memcpy(buf, text + wr->a[k], n); buf[n] = 0;
    T(x, y, buf, size, c, REG);
    y -= lh;
  }
  return y;
}

// Sutherland-Hodgman against one box edge; returns points
static int clip1(const float *p, int n, float *o, int cap, int edge, float v) {
  int m = 0;
  if (n < 3) return 0;
  auto in = [&](float x, float y) { return edge == 0 ? x >= v : edge == 1 ? x <= v : edge == 2 ? y >= v : y <= v; };
  auto cut = [&](float ax, float ay, float bx, float by, float &ix, float &iy) {
    if (edge < 2) { float t = (v - ax) / (bx - ax); ix = v; iy = ay + (by - ay) * t; }
    else { float t = (v - ay) / (by - ay); ix = ax + (bx - ax) * t; iy = v; }
  };
  float px = p[2 * n - 2], py = p[2 * n - 1];
  for (int i = 0; i < n; i++) {
    float qx = p[2 * i], qy = p[2 * i + 1];
    bool pin = in(px, py), qin = in(qx, qy);
    float ix, iy;
    if (qin) {
      if (!pin && m < cap) { cut(px, py, qx, qy, ix, iy); o[2 * m] = ix; o[2 * m + 1] = iy; m++; }
      if (m < cap) { o[2 * m] = qx; o[2 * m + 1] = qy; m++; }
    } else if (pin && m < cap) { cut(px, py, qx, qy, ix, iy); o[2 * m] = ix; o[2 * m + 1] = iy; m++; }
    px = qx; py = qy;
  }
  return m;
}
int clip_poly(const float *p, int n, float x0, float y0, float x1, float y1, float *out, int cap) {
  float a[64], b[64];
  if (n > 16) n = 16;
  memcpy(a, p, sizeof(float) * 2 * n);
  n = clip1(a, n, b, 32, 0, x0); n = clip1(b, n, a, 32, 1, x1);
  n = clip1(a, n, b, 32, 2, y0); n = clip1(b, n, a, 32, 3, y1);
  if (n > cap) n = cap;
  memcpy(out, a, sizeof(float) * 2 * n);
  return n;
}
bool clip_seg(float &ax, float &ay, float &bx, float &by, float x0, float y0, float x1, float y1) {
  float t0 = 0, t1 = 1, dx = bx - ax, dy = by - ay;
  float P[4] = {-dx, dx, -dy, dy}, Q[4] = {ax - x0, x1 - ax, ay - y0, y1 - ay};
  for (int i = 0; i < 4; i++) {
    if (P[i] == 0) { if (Q[i] < 0) return false; }
    else {
      float t = Q[i] / P[i];
      if (P[i] < 0) { if (t > t1) return false; if (t > t0) t0 = t; }
      else { if (t < t0) return false; if (t < t1) t1 = t; }
    }
  }
  float nax = ax + dx * t0, nay = ay + dy * t0;
  bx = ax + dx * t1; by = ay + dy * t1; ax = nax; ay = nay;
  return true;
}
void adi(float cx, float cy, float r, float bank, float pitch, const float *tgt_bank) {
  float x0 = cx - r, y0 = cy - r, x1 = cx + r, y1 = cy + r;
  float a = bank * (float)M_PI / 180, ca = cosf(a), sa = sinf(a);
  float ppd = r / 25, off = -pitch * ppd;
  auto P = [&](float px, float py, float &X, float &Y) { X = cx + px * ca - py * sa; Y = cy + px * sa + py * ca; };
  float big = r * 4, q[8];
  P(-big, off, q[0], q[1]); P(big, off, q[2], q[3]); P(big, off + big, q[4], q[5]); P(-big, off + big, q[6], q[7]);
  rrect(x0, y0, 2 * r, 2 * r, 6, C.ground);
  float sky[32];
  int ns = clip_poly(q, 4, x0, y0, x1, y1, sky, 16);
  if (ns >= 3) sl::poly(sky, ns, C.sky);
  float hx1 = q[0], hy1 = q[1], hx2 = q[2], hy2 = q[3];
  if (clip_seg(hx1, hy1, hx2, hy2, x0, y0, x1, y1)) WL(hx1, hy1, hx2, hy2, 2, C.white);
  for (int k = -2; k <= 2; k++) {
    float py = off + k * 10 * ppd;
    if (k != 0 && fabsf(py) < r * 0.8f) {
      float hw = (k % 2 == 0) ? r * 0.30f : r * 0.17f, ax, ay, bx, by;
      P(-hw, py, ax, ay); P(hw, py, bx, by);
      if (clip_seg(ax, ay, bx, by, x0, y0, x1, y1)) WL(ax, ay, bx, by, 1.5f, A(C.white, 0.85f));
    }
  }
  rframe(x0, y0, 2 * r, 2 * r, 6, 2, C.edge);
  float rs = r * 0.92f;
  static const int DS[11] = {-60, -45, -30, -20, -10, 0, 10, 20, 30, 45, 60};
  for (int d : DS) {
    float t = (90 + d) * (float)M_PI / 180, r1 = (d % 30 == 0) ? rs - 12 : rs - 7;
    WL(cx + cosf(t) * r1, cy + sinf(t) * r1, cx + cosf(t) * rs, cy + sinf(t) * rs, 1.5f, C.white);
  }
  if (tgt_bank) {
    float tb = (90 + fmaxf(-60, fminf(60, *tgt_bank))) * (float)M_PI / 180;
    sl::tri(cx + cosf(tb) * (rs + 1), cy + sinf(tb) * (rs + 1), cx + cosf(tb + 0.07f) * (rs - 10), cy + sinf(tb + 0.07f) * (rs - 10),
        cx + cosf(tb - 0.07f) * (rs - 10), cy + sinf(tb - 0.07f) * (rs - 10), C.hs3);
  }
  float bt = (90 + bank) * (float)M_PI / 180, rp = rs - 14;
  sl::tri(cx + cosf(bt) * rp, cy + sinf(bt) * rp, cx + cosf(bt + 0.06f) * (rp - 11), cy + sinf(bt + 0.06f) * (rp - 11),
      cx + cosf(bt - 0.06f) * (rp - 11), cy + sinf(bt - 0.06f) * (rp - 11), C.amber);
  WL(cx - r * 0.55f, cy, cx - r * 0.18f, cy, 4, C.amber);
  WL(cx + r * 0.18f, cy, cx + r * 0.55f, cy, 4, C.amber);
  circle(cx, cy, 3.5f, C.amber);
}

void rinit(Ring &r, int N) { r.N = N > 360 ? 360 : N; r.n = 0; r.head = 0; }
void rpush(Ring &r, float x) { r.head = r.head % r.N + 1; if (r.n < r.N) r.n++; r.v[r.head - 1] = x; }
float rget(const Ring &r, int i) { int k = ((r.head - r.n + i - 1) % r.N + r.N) % r.N; return r.v[k]; }
void graph(float x, float y, float w, float h, const Series *s, int ns, float ymin, float ymax, const char *ylab) {
  rrect(x, y, w, h, 4, C.bg2);
  for (int k = 0; k <= 4; k++) {
    float gy = y + h * k / 4;
    R(x + 1, gy, w - 2, 1, (k == 0 || k == 4) ? C.grid : C.grid2);
    if (ylab) TR(x - 4, gy - 4, fmt(ylab, ymin + (ymax - ymin) * k / 4), 9, C.dim);
  }
  if (ymin < 0 && ymax > 0) R(x + 1, y + h * (-ymin) / (ymax - ymin), w - 2, 1, C.faint);
  static float pts[720];
  for (int k = 0; k < ns; k++) {
    const Ring *r = s[k].r;
    if (!r || r->n < 2) continue;
    int np = 0;
    for (int i = 1; i <= r->n; i++) {
      float v = rget(*r, i);
      if (!std::isfinite(v)) continue;
      float f = fmaxf(0, fminf(1, (v - ymin) / (ymax - ymin)));
      pts[2 * np] = x + w - (r->n - i) * w / (r->N - 1); pts[2 * np + 1] = y + f * h; np++;
    }
    if (np >= 2) wpoly(pts, np, s[k].w > 0 ? s[k].w : 2, s[k].col);
  }
  float lx = x + 8;
  for (int k = 0; k < ns; k++) if (s[k].label) {
    R(lx, y + h - 12, 10, 3, s[k].col);
    T(lx + 14, y + h - 15, s[k].label, 10, C.dim, REG);
    lx += 22 + measure(s[k].label, 10, REG);
  }
}

static const char *const XP_MODE[5] = {"MTBF", "time", "speed", "alt", "key"};
void fs_bind(FS &f, const char *name, const char *dr, bool sim, bool rnd) {
  f.name = name; f.h = efb::sref("%s", dr); f.sim = sim; f.rnd = rnd; f.st = 0; snprintf(f.txt, sizeof f.txt, "ok");
}
int fstate(FS &f) {
  double v = efb::sv(f.h, 0);
  if (f.sim) {
    if (v >= 6) { snprintf(f.txt, sizeof f.txt, "FAILED"); return f.st = 2; }
    if (v >= 1) { int m = (int)floor(v); snprintf(f.txt, sizeof f.txt, "ARMED %s", m >= 1 && m <= 5 ? XP_MODE[m - 1] : ""); return f.st = 1; }
    snprintf(f.txt, sizeof f.txt, "ok"); return f.st = 0;
  }
  if (v >= 1) { if (v > 1) snprintf(f.txt, sizeof f.txt, "FAILED (%d)", (int)floor(v)); else snprintf(f.txt, sizeof f.txt, "FAILED"); return f.st = 2; }
  snprintf(f.txt, sizeof f.txt, "ok"); return f.st = 0;
}
void fsample(FS *l, int n, int &nf, int &na) {
  nf = na = 0;
  for (int i = 0; i < n; i++) { int s = fstate(l[i]); if (s == 2) nf++; else if (s == 1) na++; }
}
float faillist(float x, float y, float w, FS *const *l, int n, int maxrows, float size) {
  float dy = size + 5;
  for (int i = 0; i < n && i < maxrows; i++) {
    const FS &s = *l[i];
    Col col = s.st == 2 ? C.red : s.st == 1 ? C.amber : C.faint;
    circle(x + 4, y + size * 0.35f, 3.5f, s.st > 0 ? col : C.off);
    T(x + 14, y, s.name, size, s.st > 0 ? C.txt : C.dim, REG);
    TR(x + w, y, s.txt, size - 1, col, MONO);
    y -= dy;
  }
  return y;
}

}  // namespace sl
}  // namespace efbg
}  // namespace t154
