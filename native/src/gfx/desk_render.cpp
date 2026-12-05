// GFX stream: software implementation of the MSFS fsRender* imports (T154_DESK: the offline renderer gfx_shot and the
// bridge exe Tu154M_Systems.exe, where it draws both gauges for the view stream). The wasm build compiles it to nothing.
// v2 (02/12 BR-VIEW): 8-bit premultiplied RGBA framebuffer (one per gauge size), bbox-limited coverage, rect / image
// fast paths, scanline triangles, integer blending. Semantics as NanoVG GL: premultiplied source-over (dst factor
// ZERO = copy, used by the gauge clear), paint = solid / box gradient / image x innerColor, scissor with 0.5 px AA,
// fills = nonzero polygon coverage (4 sub-scanlines, exact horizontal area) + AA fringe strips, strokes = strips.
#if defined(T154_DESK)
#include <MSFS/MSFS_Render.h>
#include <math.h>
#include <string.h>
#include <stdint.h>
#include <vector>
#include <algorithm>
#include <stdio.h>
#include <stdlib.h>
#include "desk_render.h"
#include <atomic>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>

namespace {
struct STex { int type = 0, w = 0, h = 0, flags = 0; std::vector<uint8_t> d; bool live = false, opaque = false; };   // RGBA premultiplied / A8
std::vector<STex> g_tex(1);
int W = 2048, H = 2048;
// PERF 03/12: one framebuffer per (owner, size): owner -1 = immediate mode (gfx_shot, desk render), >= 0 = a recorded
// job's gauge (bridge exe). bh = per-band content hashes of the last job (band skipping), valid while bh_ok.
struct Fb { int owner, w, h; std::vector<uint32_t> px; std::vector<uint64_t> bh; bool bh_ok = false; };
std::vector<Fb> g_fbs;          // one per gauge size (the bridge exe draws panel and EFB in turn)
Fb *g_cur = nullptr;
int g_owner = -1;
uint32_t *g_fb = nullptr;
int g_fbw = 0, g_fbh = 0;
// raster scratch is per thread: a recorded job is rasterised by several threads, each on its own horizontal band
thread_local std::vector<float> g_cov, g_scx, g_ox;
thread_local bool tl_band = false;      // inside a band replay: rows [BY0, BY1) only
thread_local int BY0 = 0, BY1 = 0;
inline int by0() { return tl_band ? BY0 : 0; }
inline int by1() { return tl_band ? BY1 : g_fbh; }

// pending clear: a full-viewport clear (stub_clear / the gauge's NVG_COPY clear rect) is only recorded; the next draw
// fills it, except under an opaque 1:1 image rect drawn first (the panel background), which is written directly.
// Per band in a job replay (the band's rows only).
thread_local bool g_pend = false;
thread_local uint32_t g_pcol = 0;
void materialize(int ex0 = 0, int ey0 = 0, int ex1 = 0, int ey1 = 0) {
  if (!g_pend) return;
  g_pend = false;
  for (int y = by0(), ye = std::min(by1(), g_fbh); y < ye; y++) {
    uint32_t *r = g_fb + (size_t)y * g_fbw;
    if (y >= ey0 && y < ey1) { std::fill(r, r + ex0, g_pcol); std::fill(r + ex1, r + g_fbw, g_pcol); }
    else std::fill(r, r + g_fbw, g_pcol);
  }
}
void ensureFb() {
  if (g_fb && g_fbw == W && g_fbh == H && g_cur && g_cur->owner == g_owner) return;
  if (g_fb && !tl_band) materialize();
  for (auto &f : g_fbs) if (f.owner == g_owner && f.w == W && f.h == H) { g_cur = &f; g_fb = f.px.data(); g_fbw = W; g_fbh = H; return; }
  if (g_fbs.size() == g_fbs.capacity()) { g_fbs.reserve(g_fbs.size() + 8); }   // keep g_cur valid: reserve before taking it
  g_fbs.push_back({g_owner, W, H, std::vector<uint32_t>((size_t)W * H, 0u)});
  g_cur = &g_fbs.back(); g_fb = g_cur->px.data(); g_fbw = W; g_fbh = H;
}

inline float c01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
inline uint32_t pack(uint32_t r, uint32_t g, uint32_t b, uint32_t a) { return r | (g << 8) | (b << 16) | (a << 24); }
// c * f / 256 per channel, f = 0..256
inline uint32_t scale(uint32_t c, uint32_t f) {
  uint32_t rb = ((c & 0x00FF00FFu) * f >> 8) & 0x00FF00FFu;
  uint32_t ag = (((c >> 8) & 0x00FF00FFu) * f) & 0xFF00FF00u;
  return rb | ag;
}
inline uint32_t over(uint32_t s, uint32_t d) { return s + scale(d, 256 - (s >> 24)); }
inline uint32_t premulf(float r, float g, float b, float a) {   // straight float -> premultiplied u8
  a = c01(a);
  return pack((uint32_t)(c01(r) * a * 255.f + 0.5f), (uint32_t)(c01(g) * a * 255.f + 0.5f), (uint32_t)(c01(b) * a * 255.f + 0.5f), (uint32_t)(a * 255.f + 0.5f));
}
inline uint32_t mul4(uint32_t c, uint32_t t) {   // per channel c * t / 255
  uint32_t o = 0;
  for (int k = 0; k < 32; k += 8) { uint32_t v = ((c >> k) & 255) * ((t >> k) & 255) + 128; o |= ((v + (v >> 8)) >> 8) << k; }
  return o;
}

struct M6 { float a, b, c, d, e, f; };
void inv6(const float *t, M6 &o) {
  double det = (double)t[0] * t[3] - (double)t[2] * t[1];
  if (fabs(det) < 1e-12) { o = {1, 0, 0, 1, 0, 0}; return; }
  double id = 1.0 / det;
  o.a = (float)(t[3] * id); o.b = (float)(-t[1] * id); o.c = (float)(-t[2] * id); o.d = (float)(t[0] * id);
  o.e = (float)((t[2] * (double)t[5] - (double)t[3] * t[4]) * id); o.f = (float)((t[1] * (double)t[4] - (double)t[0] * t[5]) * id);
}

// ---- paint ---------------------------------------------------------------------------------------------------------
enum PKind { SOLID, GRAD, IMG };
struct Paint {
  PKind kind = SOLID;
  uint32_t col = 0;                       // SOLID colour / IMG tint (premultiplied)
  bool tint = false, tint_a = false;      // IMG: tint != white; tint is grey (a,a,a,a) -> scale
  M6 inv; float ext[2], rad, feather; float ic[4], oc[4];   // GRAD (NanoVG box gradient)
  // IMG: texel coordinates tx = ax*X + cx*Y + ex, ty = bx*X + dy*Y + fy (X, Y = pixel centre)
  const STex *t = nullptr; float ax, cx, ex, bx, dy, fy; bool rx, ry, nearest, a8;
  bool copy = false;                      // composite: dst factor ZERO
};
void setup_paint(Paint &p, const FsPaint *fp, const FsCompositeOperationState *op) {
  p.copy = op && (op->dstRGB & FS_ZERO) && (op->srcRGB & FS_ONE);
  const FsColor &I = fp->innerColor, &O = fp->outerColor;
  bool img = fp->image > 0 && fp->image < (int)g_tex.size() && g_tex[fp->image].live;
  if (img) {
    p.kind = IMG; p.t = &g_tex[fp->image];
    M6 m; inv6(fp->xform, m);
    float sx = p.t->w / (fp->extent[0] != 0 ? fp->extent[0] : 1), sy = p.t->h / (fp->extent[1] != 0 ? fp->extent[1] : 1);
    p.ax = m.a * sx; p.cx = m.c * sx; p.ex = m.e * sx - 0.5f;
    p.bx = m.b * sy; p.dy = m.d * sy; p.fy = m.f * sy - 0.5f;
    p.rx = (p.t->flags & FS_RENDER_IMAGE_REPEATX) != 0; p.ry = (p.t->flags & FS_RENDER_IMAGE_REPEATY) != 0;
    p.a8 = p.t->type == 1;
    p.nearest = (p.t->flags & FS_RENDER_IMAGE_NEAREST) != 0;
    if (!p.nearest && fabsf(p.cx) < 1e-6f && fabsf(p.bx) < 1e-6f && fabsf(p.ax - 1) < 1e-5f && fabsf(p.dy - 1) < 1e-5f) {
      // texel centres on pixel centres: bilinear == nearest
      float tx = 0.5f + p.ex, ty = 0.5f + p.fy;
      float fx = tx - floorf(tx), fy = ty - floorf(ty);
      if ((fx < 1e-3f || fx > 1 - 1e-3f) && (fy < 1e-3f || fy > 1 - 1e-3f)) p.nearest = true;
    }
    p.col = premulf(I.r, I.g, I.b, I.a);
    p.tint = p.col != 0xFFFFFFFFu;
    uint32_t a = p.col >> 24;
    p.tint_a = p.col == pack(a, a, a, a);
    return;
  }
  bool grad = fabsf(I.r - O.r) + fabsf(I.g - O.g) + fabsf(I.b - O.b) + fabsf(I.a - O.a) > 1e-4f;
  if (!grad) { p.kind = SOLID; p.col = premulf(I.r, I.g, I.b, I.a); return; }
  p.kind = GRAD; inv6(fp->xform, p.inv);
  p.ext[0] = fp->extent[0]; p.ext[1] = fp->extent[1]; p.rad = fp->radius; p.feather = fp->feather > 0.5f ? fp->feather : 0.5f;
  float ia = c01(I.a), oa = c01(O.a);
  p.ic[0] = c01(I.r) * ia; p.ic[1] = c01(I.g) * ia; p.ic[2] = c01(I.b) * ia; p.ic[3] = ia;
  p.oc[0] = c01(O.r) * oa; p.oc[1] = c01(O.g) * oa; p.oc[2] = c01(O.b) * oa; p.oc[3] = oa;
}
inline uint32_t fetch(const Paint &p, int ix, int iy) {
  const STex &t = *p.t;
  if (ix < 0 || ix >= t.w) ix = p.rx ? ((ix % t.w) + t.w) % t.w : (ix < 0 ? 0 : t.w - 1);
  if (iy < 0 || iy >= t.h) iy = p.ry ? ((iy % t.h) + t.h) % t.h : (iy < 0 ? 0 : t.h - 1);
  if (p.a8) return (uint32_t)t.d[(size_t)iy * t.w + ix] * 0x01010101u;
  return ((const uint32_t *)t.d.data())[(size_t)iy * t.w + ix];
}
inline uint32_t sample(const Paint &p, float tx, float ty) {
  if (p.nearest) return fetch(p, (int)floorf(tx + 0.5f), (int)floorf(ty + 0.5f));
  float fx0 = floorf(tx), fy0 = floorf(ty);
  int x0 = (int)fx0, y0 = (int)fy0;
  uint32_t fx = (uint32_t)((tx - fx0) * 256.f), fy = (uint32_t)((ty - fy0) * 256.f);
  uint32_t a, b, c, d;
  const STex &t = *p.t;
  if (!p.a8 && x0 >= 0 && y0 >= 0 && x0 + 1 < t.w && y0 + 1 < t.h) {   // interior: no wrap / clamp
    const uint32_t *q = (const uint32_t *)t.d.data() + (size_t)y0 * t.w + x0;
    a = q[0]; b = q[1]; c = q[t.w]; d = q[t.w + 1];
    if ((a | b | c | d) == 0) return 0;
  } else { a = fetch(p, x0, y0); b = fetch(p, x0 + 1, y0); c = fetch(p, x0, y0 + 1); d = fetch(p, x0 + 1, y0 + 1); }
  uint32_t top = scale(a, 256 - fx) + scale(b, fx), bot = scale(c, 256 - fx) + scale(d, fx);
  return scale(top, 256 - fy) + scale(bot, fy);
}
inline uint32_t tinted(const Paint &p, uint32_t c) {
  if (!p.tint) return c;
  if (p.tint_a) { uint32_t a = p.col >> 24; return scale(c, a + (a >> 7)); }
  return mul4(c, p.col);
}
inline uint32_t shade(const Paint &p, float X, float Y) {
  if (p.kind == SOLID) return p.col;
  if (p.kind == IMG) return tinted(p, sample(p, p.ax * X + p.cx * Y + p.ex, p.bx * X + p.dy * Y + p.fy));
  const M6 &m = p.inv;   // box gradient (nanovg sdroundrect)
  float lx = m.a * X + m.c * Y + m.e, ly = m.b * X + m.d * Y + m.f;
  float e0 = p.ext[0] - p.rad, e1 = p.ext[1] - p.rad;
  float dx = fabsf(lx) - e0, dyy = fabsf(ly) - e1;
  float mx = dx > 0 ? dx : 0, my = dyy > 0 ? dyy : 0;
  float sd = std::min(std::max(dx, dyy), 0.f) + sqrtf(mx * mx + my * my) - p.rad;
  float t = c01((sd + p.feather * 0.5f) / p.feather);
  float o[4];
  for (int k = 0; k < 4; k++) o[k] = p.ic[k] + (p.oc[k] - p.ic[k]) * t;
  return pack((uint32_t)(o[0] * 255 + 0.5f), (uint32_t)(o[1] * 255 + 0.5f), (uint32_t)(o[2] * 255 + 0.5f), (uint32_t)(o[3] * 255 + 0.5f));
}
inline void put(uint32_t *d, uint32_t s, int kk, bool copy) {   // kk = coverage 0..256
  if (copy) { *d = scale(s, kk) + scale(*d, 256 - kk); return; }
  if (kk < 256) s = scale(s, kk);
  uint32_t a = s >> 24;
  if (a == 255) *d = s; else if (s) *d = over(s, *d);
}

// ---- scissor ---------------------------------------------------------------------------------------------------------
struct Sc { bool on = false, axis = false; M6 inv; float ex = 0, ey = 0; int x0, y0, x1, y1; };
void setup_sc(Sc &s, const FsScissor *f) {
  s.on = f && f->extent[0] >= -0.5f;
  s.x0 = 0; s.y0 = by0(); s.x1 = W; s.y1 = std::min(H, by1());
  if (!s.on) return;
  inv6(f->xform, s.inv); s.ex = f->extent[0]; s.ey = f->extent[1];
  s.axis = fabsf(f->xform[1]) < 1e-6f && fabsf(f->xform[2]) < 1e-6f;
  float hx = s.ex + 0.5f, hy = s.ey + 0.5f, bx0 = 1e30f, by0 = 1e30f, bx1 = -1e30f, by1 = -1e30f;
  for (int i = 0; i < 4; i++) {
    float lx = (i & 1) ? hx : -hx, ly = (i & 2) ? hy : -hy;
    float x = f->xform[0] * lx + f->xform[2] * ly + f->xform[4], y = f->xform[1] * lx + f->xform[3] * ly + f->xform[5];
    bx0 = std::min(bx0, x); by0 = std::min(by0, y); bx1 = std::max(bx1, x); by1 = std::max(by1, y);
  }
  s.x0 = std::max(0, (int)floorf(bx0)); s.y0 = std::max(s.y0, (int)floorf(by0));
  s.x1 = std::min(W, (int)ceilf(bx1) + 1); s.y1 = std::min(s.y1, (int)ceilf(by1) + 1);
}
inline float sc_at(const Sc &s, float X, float Y) {
  float lx = s.inv.a * X + s.inv.c * Y + s.inv.e, ly = s.inv.b * X + s.inv.d * Y + s.inv.f;
  return c01(0.5f - (fabsf(lx) - s.ex)) * c01(0.5f - (fabsf(ly) - s.ey));
}
inline float sc_x(const Sc &s, float X) { return c01(0.5f - (fabsf(s.inv.a * X + s.inv.e) - s.ex)); }
inline float sc_y(const Sc &s, float Y) { return c01(0.5f - (fabsf(s.inv.d * Y + s.inv.f) - s.ey)); }

// ---- composite [x0,x1) x [y0,y1). cov != nullptr: coverage buffer (stride cw, origin x0,y0); else rect coverage
// g_ox[x - x0] * overlap(y, ry0..ry1)
int g_dbg = -1;
void composite(const Paint &p, const Sc &s, int x0, int y0, int x1, int y1, const float *cov, int cw, float ry0 = 0, float ry1 = 0) {
  if (x1 <= x0 || y1 <= y0) return;
  if (g_dbg < 0) g_dbg = getenv("T154_RDEBUG") ? 1 : 0;
  if (g_dbg && (size_t)(x1 - x0) * (y1 - y0) > 40000) fprintf(stderr, "rd: %s k%d copy%d near%d tint%d sc%d %d,%d %dx%d\n", cov ? "cov" : "rect", p.kind, p.copy, p.nearest, p.tint, s.on, x0, y0, x1 - x0, y1 - y0);
  bool sa = s.on && s.axis;
  if (sa) { g_scx.resize(x1 - x0); for (int x = x0; x < x1; x++) g_scx[x - x0] = sc_x(s, x + 0.5f); }
  // rect fast span: columns with full coverage
  int fa = x1, fb = x1;
  bool fast = !cov && !(s.on && !s.axis) &&
              (p.kind == SOLID ||
               (p.kind == IMG && p.nearest && !p.tint && !p.rx && !p.a8 && fabsf(p.ax - 1) < 1e-5f && fabsf(p.cx) < 1e-6f && fabsf(p.bx) < 1e-6f));
  if (fast) {
    fa = x0; fb = x1;
    while (fa < fb && (g_ox[fa - x0] < 1 || (sa && g_scx[fa - x0] < 1))) fa++;
    while (fb > fa && (g_ox[fb - 1 - x0] < 1 || (sa && g_scx[fb - 1 - x0] < 1))) fb--;
    if (fb - fa < 8) fast = false;
  }
  for (int y = y0; y < y1; y++) {
    float Y = y + 0.5f;
    float fy = cov ? 1.f : c01(std::min((float)y + 1, ry1) - std::max((float)y, ry0));
    if (sa) fy *= sc_y(s, Y);
    if (fy <= 0) continue;
    uint32_t *row = g_fb + (size_t)y * W;
    const float *cr = cov ? cov + (size_t)(y - y0) * cw - x0 : nullptr;
    if (fast && fy >= 1) {
      for (int x = x0; x < fa; x++) { float k = g_ox[x - x0] * (sa ? g_scx[x - x0] : 1); int kk = (int)(k * 256 + 0.5f); if (kk > 0) put(row + x, shade(p, x + 0.5f, Y), kk, p.copy); }
      if (p.kind == SOLID) {
        if ((p.col >> 24) == 255 || p.copy) std::fill(row + fa, row + fb, p.col);
        else if (p.col) { uint32_t c = p.col, f = 256 - (c >> 24); for (int x = fa; x < fb; x++) row[x] = c + scale(row[x], f); }
      }
      else {
        int iy = (int)floorf(p.dy * Y + p.fy + 0.5f); iy = iy < 0 ? 0 : iy >= p.t->h ? p.t->h - 1 : iy;
        const uint32_t *tr = (const uint32_t *)p.t->d.data() + (size_t)iy * p.t->w;
        int ix = (int)floorf(p.ax * (fa + 0.5f) + p.ex + 0.5f), tw = p.t->w;
        for (int x = fa; x < fb; x++, ix++) {
          uint32_t c = tr[ix < 0 ? 0 : ix >= tw ? tw - 1 : ix];
          if ((c >> 24) == 255 || p.copy) row[x] = c; else if (c) row[x] = over(c, row[x]);
        }
      }
      for (int x = fb; x < x1; x++) { float k = g_ox[x - x0] * (sa ? g_scx[x - x0] : 1); int kk = (int)(k * 256 + 0.5f); if (kk > 0) put(row + x, shade(p, x + 0.5f, Y), kk, p.copy); }
      continue;
    }
    for (int x = x0; x < x1; x++) {
      float k = cr ? cr[x] : g_ox[x - x0];
      if (k <= 0) continue;
      if (k > 1) k = 1;
      k *= fy;
      if (s.on) k *= sa ? g_scx[x - x0] : sc_at(s, x + 0.5f, Y);
      int kk = (int)(k * 256 + 0.5f);
      if (kk <= 0) continue;
      put(row + x, shade(p, x + 0.5f, Y), kk, p.copy);
    }
  }
}

// ---- coverage rasterisation into g_cov over the bbox ----------------------------------------------------------------
struct Edge { float x0, y0, x1, y1, dxdy; int dir; };
thread_local std::vector<Edge> g_E;
struct XS { float x; int d; };
thread_local std::vector<XS> g_xs;
thread_local int CX0, CY0, CW, CH;   // current coverage bbox
void covPolys(const FsPath *paths, int npaths) {
  g_E.clear();
  for (int p = 0; p < npaths; p++) {
    const FsVertex *v = paths[p].fill; int n = paths[p].nfill;
    for (int i = 0, j = n - 1; i < n; j = i++) {
      float xa = v[j].x, ya = v[j].y, xb = v[i].x, yb = v[i].y;
      if (ya == yb) continue;
      if (ya < yb) g_E.push_back({xa, ya, xb, yb, (xb - xa) / (yb - ya), 1}); else g_E.push_back({xb, yb, xa, ya, (xa - xb) / (ya - yb), -1});
    }
  }
  if (g_E.empty()) return;
  float xl = (float)CX0, xr = (float)(CX0 + CW);
  for (int y = CY0; y < CY0 + CH; y++) {
    float *row = &g_cov[(size_t)(y - CY0) * CW] - CX0;
    for (int s = 0; s < 4; s++) {
      float yc = y + (s + 0.5f) / 4;
      g_xs.clear();
      for (auto &e : g_E) if (yc >= e.y0 && yc < e.y1) g_xs.push_back({e.x0 + (yc - e.y0) * e.dxdy, e.dir});
      if (g_xs.size() < 2) continue;
      std::sort(g_xs.begin(), g_xs.end(), [](const XS &a, const XS &b) { return a.x < b.x; });
      int wn = 0;
      for (size_t i = 0; i + 1 < g_xs.size(); i++) {
        wn += g_xs[i].d;
        if (!wn) continue;
        float a = std::max(xl, g_xs[i].x), b = std::min(xr, g_xs[i + 1].x);
        if (b <= a) continue;
        int ia = (int)floorf(a), ib = (int)floorf(b);
        if (ia == ib) { row[ia] += (b - a) * 0.25f; continue; }
        row[ia] += (ia + 1 - a) * 0.25f;
        for (int x = ia + 1; x < ib; x++) row[x] += 0.25f;
        if (ib < CX0 + CW) row[ib] += (b - ib) * 0.25f;
      }
    }
  }
}
// scanline triangle clipped to [bx0,bx1) x [by0,by1): cb(x, y, w0, w1, w2) for pixel centres inside
template <class F> void tri(const FsVertex &A, const FsVertex &B, const FsVertex &C, int bx0, int by0, int bx1, int by1, F cb) {
  float area = (B.x - A.x) * (C.y - A.y) - (B.y - A.y) * (C.x - A.x);
  if (fabsf(area) < 1e-8f) return;
  float ia = 1.f / area;
  int y0 = std::max(by0, (int)floorf(std::min({A.y, B.y, C.y}))), y1 = std::min(by1 - 1, (int)ceilf(std::max({A.y, B.y, C.y})));
  int xa0 = std::max(bx0, (int)floorf(std::min({A.x, B.x, C.x}))), xa1 = std::min(bx1 - 1, (int)ceilf(std::max({A.x, B.x, C.x})));
  // w0 = ((B.x-px)(C.y-py) - (B.y-py)(C.x-px)) * ia = k0x*px + k0y*py + k0c; w1 likewise; w2 = 1 - w0 - w1
  float k0x = (B.y - C.y) * ia, k0y = (C.x - B.x) * ia, k0c = (B.x * C.y - B.y * C.x) * ia;
  float k1x = (C.y - A.y) * ia, k1y = (A.x - C.x) * ia, k1c = (C.x * A.y - C.y * A.x) * ia;
  for (int y = y0; y <= y1; y++) {
    float py = y + 0.5f;
    float c0 = k0y * py + k0c, c1 = k1y * py + k1c;
    float lo = xa0 + 0.5f, hi = xa1 + 0.5f;
    auto lim = [&](float k, float c) {   // k*px + c >= 0
      if (k > 1e-12f) lo = std::max(lo, -c / k); else if (k < -1e-12f) hi = std::min(hi, -c / k); else if (c < 0) hi = lo - 2;
    };
    lim(k0x, c0); lim(k1x, c1); lim(-k0x - k1x, 1 - c0 - c1);
    int xs = std::max(xa0, (int)ceilf(lo - 0.5f - 1e-3f)), xe = std::min(xa1, (int)floorf(hi - 0.5f + 1e-3f));
    for (int x = xs; x <= xe; x++) {
      float px = x + 0.5f;
      float w0 = k0x * px + c0, w1 = k1x * px + c1, w2 = 1 - w0 - w1;
      if (w0 < -1e-5f || w1 < -1e-5f || w2 < -1e-5f) continue;
      cb(x, y, w0, w1, w2);
    }
  }
}
void covStrip(const FsVertex *v, int n, float mult) {
  for (int i = 0; i + 2 < n; i++) {
    const FsVertex &A = v[i], &B = v[i + 1], &C = v[i + 2];
    tri(A, B, C, CX0, CY0, CX0 + CW, CY0 + CH, [&](int x, int y, float w0, float w1, float w2) {
      float u = w0 * A.u + w1 * B.u + w2 * C.u, vv = w0 * A.v + w1 * B.v + w2 * C.v;
      float m = std::min(1.f, (1 - fabsf(u * 2 - 1)) * mult) * std::min(1.f, vv);
      float &c = g_cov[(size_t)(y - CY0) * CW + (x - CX0)];
      if (m > c) c = m;
    });
  }
}
// bbox of the paths (fill + stroke verts) clipped to the scissor bbox, coverage buffer cleared; false = empty
bool bbox(const FsPath *paths, int npaths, bool fill, const Sc &s) {
  float x0 = 1e30f, y0 = 1e30f, x1 = -1e30f, y1 = -1e30f;
  for (int p = 0; p < npaths; p++) {
    if (fill) for (int i = 0; i < paths[p].nfill; i++) { const FsVertex &v = paths[p].fill[i]; x0 = std::min(x0, v.x); y0 = std::min(y0, v.y); x1 = std::max(x1, v.x); y1 = std::max(y1, v.y); }
    for (int i = 0; i < paths[p].nstroke; i++) { const FsVertex &v = paths[p].stroke[i]; x0 = std::min(x0, v.x); y0 = std::min(y0, v.y); x1 = std::max(x1, v.x); y1 = std::max(y1, v.y); }
  }
  if (x1 < x0) return false;
  CX0 = std::max(s.x0, (int)floorf(x0)); CY0 = std::max(s.y0, (int)floorf(y0));
  int ex = std::min(s.x1, (int)ceilf(x1) + 1), ey = std::min(s.y1, (int)ceilf(y1) + 1);
  CW = ex - CX0; CH = ey - CY0;
  if (CW <= 0 || CH <= 0) return false;
  size_t n = (size_t)CW * CH;
  if (g_cov.size() < n) g_cov.resize(n);
  memset(g_cov.data(), 0, n * sizeof(float));
  return true;
}
// a fill that is one axis-aligned rectangle (nvgRect): exact area coverage, no coverage buffer
bool rect_fill(const Paint &p, const Sc &s, const FsPath *paths, int npaths, float fringe) {
  if (npaths != 1 || paths[0].nfill != 4) return false;
  const FsVertex *v = paths[0].fill;
  float x0 = std::min({v[0].x, v[1].x, v[2].x, v[3].x}), x1 = std::max({v[0].x, v[1].x, v[2].x, v[3].x});
  float y0 = std::min({v[0].y, v[1].y, v[2].y, v[3].y}), y1 = std::max({v[0].y, v[1].y, v[2].y, v[3].y});
  for (int i = 0; i < 4; i++) {
    bool ex = fabsf(v[i].x - x0) < 1e-3f || fabsf(v[i].x - x1) < 1e-3f, ey = fabsf(v[i].y - y0) < 1e-3f || fabsf(v[i].y - y1) < 1e-3f;
    if (!ex || !ey) return false;
  }
  if (paths[0].nstroke > 0 && fringe > 0) {   // fill inset by fringe/2, AA strip outset by fringe/2: edge = midpoint
    float sx0 = 1e30f, sy0 = 1e30f, sx1 = -1e30f, sy1 = -1e30f;
    for (int i = 0; i < paths[0].nstroke; i++) { const FsVertex &q = paths[0].stroke[i]; sx0 = std::min(sx0, q.x); sy0 = std::min(sy0, q.y); sx1 = std::max(sx1, q.x); sy1 = std::max(sy1, q.y); }
    x0 = (x0 + sx0) * 0.5f; y0 = (y0 + sy0) * 0.5f; x1 = (x1 + sx1) * 0.5f; y1 = (y1 + sy1) * 0.5f;
  }
  int ix0 = std::max(s.x0, (int)floorf(x0)), iy0 = std::max(s.y0, (int)floorf(y0));
  int ix1 = std::min(s.x1, (int)ceilf(x1)), iy1 = std::min(s.y1, (int)ceilf(y1));
  if (ix1 <= ix0 || iy1 <= iy0) return true;
  auto integral = [](float v) { return fabsf(v - roundf(v)) < 1e-3f; };
  bool exact = integral(x0) && integral(x1) && integral(y0) && integral(y1) && !s.on;
  if (exact && p.kind == SOLID && p.copy && ix0 == 0 && iy0 == by0() && ix1 == W && iy1 == std::min(H, by1())) { g_pend = true; g_pcol = p.col; return true; }
  if (exact && g_pend && !p.copy && p.kind == IMG && p.nearest && !p.tint && !p.a8 &&
      fabsf(p.ax - 1) < 1e-5f && fabsf(p.dy - 1) < 1e-5f && fabsf(p.cx) < 1e-6f && fabsf(p.bx) < 1e-6f) {
    int tx = (int)floorf(p.ax * (ix0 + 0.5f) + p.ex + 0.5f), ty = (int)floorf(p.dy * (iy0 + 0.5f) + p.fy + 0.5f);
    if (tx >= 0 && ty >= 0 && tx + (ix1 - ix0) <= p.t->w && ty + (iy1 - iy0) <= p.t->h) {
      materialize(ix0, iy0, ix1, iy1);
      const uint32_t *src = (const uint32_t *)p.t->d.data();
      for (int y = iy0; y < iy1; y++) {   // texel over the clear colour (clear 0: a plain copy)
        uint32_t *d = g_fb + (size_t)y * W + ix0;
        const uint32_t *t = src + (size_t)(ty + y - iy0) * p.t->w + tx;
        if (!g_pcol || p.t->opaque) memcpy(d, t, (size_t)(ix1 - ix0) * 4);
        else for (int x = 0; x < ix1 - ix0; x++) d[x] = over(t[x], g_pcol);
      }
      return true;
    }
  }
  materialize();
  g_ox.resize(ix1 - ix0);
  for (int x = ix0; x < ix1; x++) g_ox[x - ix0] = c01(std::min((float)x + 1, x1) - std::max((float)x, x0));
  composite(p, s, ix0, iy0, ix1, iy1, nullptr, 0, y0, y1);
  return true;
}
// ---- PERF 03/12: recorded jobs (bridge exe). The gauge draw on the systems thread only RECORDS the fsRender* calls
// (paint, scissor, path vertices, texture ops); desk_raster() replays a job on another thread, split into horizontal
// bands of BAND rows run in parallel on the raster pool. Bands whose recorded commands (and the textures) are the same as
// in the last job of that framebuffer are not drawn again (needles moving in one corner redraw only those bands).
// Texture ops are applied in recording order between "segments": a segment ends when a texture already sampled by one of
// its commands is updated or deleted, so every command sees the texels it saw in immediate mode.
constexpr int BAND = 64;   // = the view tile size: a band is one row of view tiles
struct RPath { int fill0, nfill, stroke0, nstroke, first, count, nbevel, winding, convex; unsigned char closed; };
enum { C_FILL = 0, C_STROKE = 1, C_TRI = 2 };
struct RCmd { int kind; FsPaint paint; FsCompositeOperationState op; FsScissor sc; int hsc; float fringe, sw; int p0, np, v0, nv, y0, y1; };
struct RTex { int kind = 0, id = 0, type = 0, w = 0, h = 0, flags = 0, x = 0, y = 0; bool hasd = false; std::vector<uint8_t> d; };   // 0 create, 1 update, 2 delete
struct Seg { int t0, nt, c0, nc; };
}  // namespace

struct DeskJob {
  int owner = 0, w = 0, h = 0;
  uint32_t clear = 0;
  std::vector<RCmd> cmds;
  std::vector<RPath> paths;
  std::vector<FsVertex> verts;
  std::vector<RTex> tex;
  std::vector<Seg> segs;
};

namespace {
bool g_deferred = false, g_async = false;   // async: a job may be rasterising on another thread right now
DeskJob *g_rec = nullptr;               // the job being recorded (systems thread)
std::vector<RTex> g_ptex;               // deferred texture ops made outside a record window -> the next job
struct ShTex { int w = 0, h = 0, type = 0, used = -1; bool live = false; };
std::vector<ShTex> g_sh(1);             // texture table as the recording side sees it (ids, sizes): never g_tex there
int g_seg_id = 0;                       // global segment counter (ShTex::used = last segment that sampled it)
std::mutex g_free_m;
std::vector<DeskJob *> g_free;          // recycled jobs (vector capacity kept)

// recording side owns the call: inside a record window, or async (then nothing may touch g_tex / the framebuffers here)
inline bool rec_side() { return g_deferred && (g_rec || g_async); }
void apply_tex_imm(const RTex &t);
void flush_ptex() { for (const RTex &t : g_ptex) apply_tex_imm(t); g_ptex.clear(); }
void new_seg() {
  DeskJob &J = *g_rec;
  g_seg_id++;
  J.segs.push_back({(int)J.tex.size(), 0, (int)J.cmds.size(), 0});
}
void add_tex(RTex &&t) {
  if (!g_rec) { g_ptex.push_back(std::move(t)); return; }
  DeskJob &J = *g_rec;
  if (t.kind != 0 && t.id > 0 && t.id < (int)g_sh.size() && g_sh[t.id].used == g_seg_id && J.segs.back().nc > 0) new_seg();
  J.tex.push_back(std::move(t));
  J.segs.back().nt++;
}
void rec_cmd(int kind, const FsPaint *paint, const FsCompositeOperationState *op, const FsScissor *sc, float fringe, float sw,
             const FsPath *paths, int np, const FsVertex *tv, int ntv) {
  DeskJob &J = *g_rec;
  RCmd c;
  memset(&c, 0, sizeof c);
  c.kind = kind; c.paint = *paint;
  if (op) c.op = *op;
  if (sc) { c.sc = *sc; c.hsc = 1; }
  c.fringe = fringe; c.sw = sw;
  c.p0 = (int)J.paths.size(); c.v0 = (int)J.verts.size();
  float ymin = 1e30f, ymax = -1e30f;
  auto addv = [&](const FsVertex *v, int n) {
    if (n <= 0 || !v) return;
    J.verts.insert(J.verts.end(), v, v + n);
    for (int i = 0; i < n; i++) { ymin = std::min(ymin, v[i].y); ymax = std::max(ymax, v[i].y); }
  };
  if (kind == C_TRI) addv(tv, ntv);
  else {
    for (int k = 0; k < np; k++) {
      const FsPath &p = paths[k];
      RPath r;
      r.first = p.first; r.count = p.count; r.closed = p.closed; r.nbevel = p.nbevel; r.winding = p.winding; r.convex = p.convex;
      r.fill0 = (int)J.verts.size() - c.v0; r.nfill = kind == C_FILL ? p.nfill : 0;
      if (kind == C_FILL) addv(p.fill, p.nfill);
      r.stroke0 = (int)J.verts.size() - c.v0; r.nstroke = p.nstroke;
      addv(p.stroke, p.nstroke);
      J.paths.push_back(r);
    }
    c.np = np;
  }
  c.nv = (int)J.verts.size() - c.v0;
  if (c.nv == 0 || ymax < ymin) { J.verts.resize(c.v0); J.paths.resize(c.p0); return; }   // nothing to draw (as bbox() false)
  c.y0 = (int)floorf(ymin) - 2; c.y1 = (int)ceilf(ymax) + 3;
  if (paint->image > 0 && paint->image < (int)g_sh.size()) g_sh[paint->image].used = g_seg_id;
  J.cmds.push_back(c);
  J.segs.back().nc++;
}

// ---- raster pool: run(n, f) calls f(0..n-1) on the workers + the caller, dynamic (atomic counter), returns when done
struct RPool {
  std::vector<std::thread> th;
  std::mutex m;
  std::condition_variable go, done;
  const std::function<void(int)> *f = nullptr;
  std::atomic<int> next{0};
  int items = 0, gen = 0, active = 0;
  bool quit = false;
  int want = 0;   // 0 = auto
  void work() { for (;;) { int i = next.fetch_add(1); if (i >= items) break; (*f)(i); } }
  void start() {
    if (!th.empty()) return;
    int n = want;
    if (n <= 0) {
      const char *e = getenv("T154_RASTER_THREADS");
      n = e ? atoi(e) : 0;
      if (n <= 0) { unsigned hw = std::thread::hardware_concurrency(); n = (int)std::max(2u, std::min(8u, hw / 2)); }   // half the cores, sim keeps the rest
    }
    for (int i = 0; i + 1 < n; i++) th.emplace_back([this] {
      int seen = 0;
      for (;;) {
        { std::unique_lock<std::mutex> l(m); go.wait(l, [&] { return quit || gen != seen; }); if (quit) return; seen = gen; }
        work();
        std::lock_guard<std::mutex> l(m);
        if (--active == 0) done.notify_one();
      }
    });
  }
  void run(int n, const std::function<void(int)> &fn) {
    start();
    if (th.empty() || n <= 1) { for (int i = 0; i < n; i++) fn(i); return; }
    { std::lock_guard<std::mutex> l(m); f = &fn; items = n; next = 0; active = (int)th.size(); gen++; }
    go.notify_all();
    work();
    std::unique_lock<std::mutex> l(m);
    done.wait(l, [&] { return active == 0; });
  }
  ~RPool() { { std::lock_guard<std::mutex> l(m); quit = true; } go.notify_all(); for (auto &t : th) t.detach(); }
} g_rpool;

inline uint64_t hmix(uint64_t h, uint64_t v) { h ^= v; h *= 0x9E3779B97F4A7C15ull; return h ^ (h >> 31); }
uint64_t hbytes(uint64_t h, const void *p, size_t n) {
  const uint8_t *b = (const uint8_t *)p;
  size_t i = 0;
  for (; i + 8 <= n; i += 8) { uint64_t v; memcpy(&v, b + i, 8); h = hmix(h, v); }
  if (i < n) { uint64_t v = 0; memcpy(&v, b + i, n - i); h = hmix(h, v ^ (uint64_t)(n - i) << 56); }
  return h;
}
}  // namespace

// ---------------------------------------------------------------- harness API
void stub_clear(float r, float g, float b, float a) { if (rec_side()) return; flush_ptex(); tl_band = false; g_owner = -1; ensureFb(); g_pend = true; g_pcol = premulf(r, g, b, a); }
void stub_set_size(int w, int h) { if (rec_side()) return; flush_ptex(); tl_band = false; g_owner = -1; W = w; H = h; ensureFb(); }
int stub_width() { return W; }
int stub_height() { return H; }
const uint8_t *stub_fb_premul() {
  if (g_deferred && g_async) return (const uint8_t *)g_fb;   // the last rasterised job's framebuffer (render thread)
  ensureFb(); materialize(); return (const uint8_t *)g_fb;
}
void stub_read_rgba8(std::vector<uint8_t> &out) {
  if (!(g_deferred && g_async)) { ensureFb(); materialize(); }
  out.resize((size_t)W * H * 4);
  uint32_t *o = (uint32_t *)out.data();
  for (size_t i = 0, n = (size_t)W * H; i < n; i++) {
    uint32_t c = g_fb[i], a = c >> 24;
    if (a == 255) { o[i] = c; continue; }
    if (a == 0) { o[i] = 0; continue; }
    uint32_t r = ((c & 255) * 255 + a / 2) / a, g = (((c >> 8) & 255) * 255 + a / 2) / a, b = (((c >> 16) & 255) * 255 + a / 2) / a;
    o[i] = pack(std::min(r, 255u), std::min(g, 255u), std::min(b, 255u), a);
  }
}
int stub_tex_count() { int n = 0; for (auto &t : g_tex) n += t.live; return n; }
StubCounters g_stub;
bool g_stub_null = false;

// ---------------------------------------------------------------- texture store (applied side)
// rows = the pixels of row y (full texture width per row, the NanoVG GL "full-image buffer + dirty rect" convention)
static void upload(STex &t, int x, int y, int w, int h, const unsigned char *rows) {
  int bpp = t.type == 1 ? 1 : 4;
  bool pm = (t.flags & FS_RENDER_IMAGE_PREMULTIPLIED) != 0;
  for (int j = y; j < y + h && j < t.h; j++) {
    int n = std::min(w, t.w - x);
    const unsigned char *s = &rows[((size_t)(j - y) * t.w + x) * bpp];
    if (bpp == 1 || pm) { memcpy(&t.d[((size_t)j * t.w + x) * bpp], s, (size_t)n * bpp); continue; }
    uint32_t *d = (uint32_t *)t.d.data() + (size_t)j * t.w + x;
    for (int i = 0; i < n; i++) {
      uint32_t a = s[i * 4 + 3];
      auto m = [a](uint32_t c) { uint32_t v = c * a + 128; return (v + (v >> 8)) >> 8; };
      d[i] = a == 255 ? pack(s[i * 4], s[i * 4 + 1], s[i * 4 + 2], 255) : pack(m(s[i * 4]), m(s[i * 4 + 1]), m(s[i * 4 + 2]), a);
    }
  }
}
static void tex_create(int id, int type, int w, int h, int flags, const unsigned char *data) {
  STex t; t.type = type; t.w = w; t.h = h; t.flags = flags; t.live = true;
  t.d.assign((size_t)w * h * (type == 1 ? 1 : 4), 0);
  if (data) upload(t, 0, 0, w, h, data);
  t.opaque = type != 1 && data;
  if (t.opaque) { const uint32_t *q = (const uint32_t *)t.d.data(); for (size_t i = 0, n = (size_t)w * h; i < n; i++) if ((q[i] >> 24) != 255) { t.opaque = false; break; } }
  if ((int)g_tex.size() <= id) g_tex.resize(id + 1);
  g_tex[id] = std::move(t);
}
static void tex_update(int id, int x, int y, int w, int h, const unsigned char *rows) {
  if (id <= 0 || id >= (int)g_tex.size() || !g_tex[id].live) return;
  upload(g_tex[id], x, y, w, h, rows);
  g_tex[id].opaque = false;
}
static void tex_delete(int id) {
  if (id > 0 && id < (int)g_tex.size()) { g_tex[id].live = false; std::vector<uint8_t>().swap(g_tex[id].d); }
}
namespace { void apply_tex_imm(const RTex &t); }
static void apply_tex(const RTex &t) {
  if (t.kind == 0) tex_create(t.id, t.type, t.w, t.h, t.flags, t.hasd ? t.d.data() : nullptr);
  else if (t.kind == 1) tex_update(t.id, t.x, t.y, t.w, t.h, t.d.data());
  else tex_delete(t.id);
}

// ---------------------------------------------------------------- the draws (immediate, or one band of a job)
static void do_fill(const FsPaint *paint, const FsCompositeOperationState *op, const FsScissor *scissor, float fringe, const FsPath *paths, int npaths) {
  Paint p; setup_paint(p, paint, op);
  Sc s; setup_sc(s, scissor);
  if (s.x1 <= s.x0 || s.y1 <= s.y0) return;
  if (rect_fill(p, s, paths, npaths, fringe)) return;
  materialize();
  if (!bbox(paths, npaths, true, s)) return;
  covPolys(paths, npaths);
  for (int i = 0; i < npaths; i++) if (paths[i].nstroke > 0 && fringe > 0) covStrip(paths[i].stroke, paths[i].nstroke, 1.0f);
  composite(p, s, CX0, CY0, CX0 + CW, CY0 + CH, g_cov.data(), CW);
}
static void do_stroke(const FsPaint *paint, const FsCompositeOperationState *op, const FsScissor *scissor, float fringe, float strokeWidth, const FsPath *paths, int npaths) {
  Paint p; setup_paint(p, paint, op);
  Sc s; setup_sc(s, scissor);
  if (s.x1 <= s.x0 || s.y1 <= s.y0) return;
  materialize();
  if (!bbox(paths, npaths, false, s)) return;
  float mult = (strokeWidth * 0.5f + fringe * 0.5f) / (fringe > 0 ? fringe : 1);
  for (int i = 0; i < npaths; i++) covStrip(paths[i].stroke, paths[i].nstroke, mult);
  composite(p, s, CX0, CY0, CX0 + CW, CY0 + CH, g_cov.data(), CW);
}
static void do_tri(const FsPaint *paint, const FsCompositeOperationState *op, const FsScissor *scissor, const FsVertex *verts, int nverts) {
  Paint p; setup_paint(p, paint, op);
  Sc s; setup_sc(s, scissor);
  if (s.x1 <= s.x0 || s.y1 <= s.y0) return;
  materialize();
  // NanoVG text: atlas alpha (A8) x innerColor; RGBA images: texel x innerColor; untextured: innerColor
  uint32_t tint = p.kind == IMG ? p.col : shade(p, 0, 0);
  for (int i = 0; i + 2 < nverts; i += 3) {
    const FsVertex &A = verts[i], &B = verts[i + 1], &C = verts[i + 2];
    tri(A, B, C, s.x0, s.y0, s.x1, s.y1, [&](int x, int y, float w0, float w1, float w2) {
      uint32_t c;
      if (p.kind == IMG) {
        float u = w0 * A.u + w1 * B.u + w2 * C.u, v = w0 * A.v + w1 * B.v + w2 * C.v;
        uint32_t t = sample(p, u * p.t->w - 0.5f, v * p.t->h - 0.5f);
        uint32_t ta = t >> 24;
        c = p.a8 ? scale(tint, ta + (ta >> 7)) : tinted(p, t);
      } else c = tint;
      float k = s.on ? sc_at(s, x + 0.5f, y + 0.5f) : 1.f;
      int kk = (int)(k * 256 + 0.5f);
      if (kk > 0) put(g_fb + (size_t)y * W + x, c, kk, p.copy);
    });
  }
}
static void imm_begin() { tl_band = false; g_owner = -1; ensureFb(); g_cur->bh_ok = false; }

// ---------------------------------------------------------------- job API (desk_render.h)
namespace { void apply_tex_imm(const RTex &t) { apply_tex(t); } }
void desk_set_deferred(bool on, bool async) { g_deferred = on; g_async = on && async; }
void desk_raster_threads(int n) { if (g_rpool.th.empty()) g_rpool.want = n; }
void desk_record_begin(int owner, int w, int h, float r, float g, float b, float a) {
  DeskJob *J = nullptr;
  { std::lock_guard<std::mutex> l(g_free_m); if (!g_free.empty()) { J = g_free.back(); g_free.pop_back(); } }
  if (!J) J = new DeskJob;
  J->cmds.clear(); J->paths.clear(); J->verts.clear(); J->tex.clear(); J->segs.clear();
  J->owner = owner; J->w = w; J->h = h; J->clear = premulf(r, g, b, a);
  g_rec = J;
  g_seg_id++;
  J->segs.push_back({0, 0, 0, 0});
  for (RTex &t : g_ptex) { J->tex.push_back(std::move(t)); J->segs.back().nt++; }
  g_ptex.clear();
}
DeskJob *desk_record_end() { DeskJob *J = g_rec; g_rec = nullptr; return J; }
void desk_job_free(DeskJob *J) {
  if (!J) return;
  for (RTex &t : J->tex) std::vector<uint8_t>().swap(t.d);   // texture payloads can be large: never kept
  std::lock_guard<std::mutex> l(g_free_m);
  if (g_free.size() < 6) g_free.push_back(J); else delete J;
}
void desk_raster(DeskJob *J, DeskJobStats *st) {
  tl_band = false;
  W = J->w; H = J->h; g_owner = J->owner;
  ensureFb();
  Fb &F = *g_cur;
  const int nb = (H + BAND - 1) / BAND;
  if ((int)F.bh.size() != nb) { F.bh.assign(nb, 0); F.bh_ok = false; }
  struct BS { bool pend, skip; uint32_t pcol; uint64_t h; };
  static std::vector<BS> bs;
  bs.assign(nb, BS{true, false, J->clear, 0});
  static const bool noskip = getenv("T154_DESK_NOSKIP") && atoi(getenv("T154_DESK_NOSKIP"));   // diagnostics: redraw every band
  const bool has_tex = !J->tex.empty() || noskip;
  auto overlaps = [&](const RCmd &c, int b) { return c.y1 > b * BAND && c.y0 < std::min(H, (b + 1) * BAND); };
  if (!has_tex) {   // band content hashes: commands touching the band (+ the clear colour); same as last job = keep the pixels
    std::function<void(int)> fh = [&](int b) {
      uint64_t h = hmix(0x6A09E667F3BCC908ull ^ ((uint64_t)W << 32 | (uint32_t)H), J->clear);
      for (const RCmd &c : J->cmds) {
        if (!overlaps(c, b)) continue;
        h = hmix(h, (uint64_t)c.kind << 32 | (uint32_t)c.hsc);
        h = hbytes(h, &c.paint, sizeof c.paint);
        h = hbytes(h, &c.op, sizeof c.op);
        if (c.hsc) h = hbytes(h, &c.sc, sizeof c.sc);
        float fs[2] = {c.fringe, c.sw};
        h = hbytes(h, fs, sizeof fs);
        for (int k = 0; k < c.np; k++) { const RPath &r = J->paths[c.p0 + k]; h = hmix(h, (uint64_t)r.nfill << 32 | (uint32_t)r.nstroke); }
        h = hbytes(h, J->verts.data() + c.v0, (size_t)c.nv * sizeof(FsVertex));
      }
      bs[b].h = h;
      bs[b].skip = F.bh_ok && F.bh[b] == h;
    };
    g_rpool.run(nb, fh);
  }
  int drawn = 0;
  for (const BS &x : bs) drawn += !x.skip;
  if (drawn) {
    for (const Seg &sg : J->segs) {
      for (int i = 0; i < sg.nt; i++) apply_tex(J->tex[sg.t0 + i]);   // serial, between band passes
      if (!sg.nc) continue;
      std::function<void(int)> fb = [&](int b) {
        BS &x = bs[b];
        if (x.skip) return;
        tl_band = true; BY0 = b * BAND; BY1 = std::min(H, (b + 1) * BAND);
        g_pend = x.pend; g_pcol = x.pcol;
        thread_local std::vector<FsPath> P;
        for (int i = sg.c0; i < sg.c0 + sg.nc; i++) {
          const RCmd &c = J->cmds[i];
          if (!overlaps(c, b)) continue;
          const FsScissor *sc = c.hsc ? &c.sc : nullptr;
          FsVertex *v = J->verts.data() + c.v0;
          if (c.kind == C_TRI) { do_tri(&c.paint, &c.op, sc, v, c.nv); continue; }
          P.resize(c.np);
          for (int k = 0; k < c.np; k++) {
            const RPath &r = J->paths[c.p0 + k];
            FsPath &p = P[k];
            p.first = r.first; p.count = r.count; p.closed = r.closed; p.nbevel = r.nbevel; p.winding = r.winding; p.convex = r.convex;
            p.fill = v + r.fill0; p.nfill = r.nfill; p.stroke = v + r.stroke0; p.nstroke = r.nstroke;
          }
          if (c.kind == C_FILL) do_fill(&c.paint, &c.op, sc, c.fringe, P.data(), c.np);
          else do_stroke(&c.paint, &c.op, sc, c.fringe, c.sw, P.data(), c.np);
        }
        x.pend = g_pend; x.pcol = g_pcol;
        tl_band = false; g_pend = false;
      };
      g_rpool.run(nb, fb);
    }
    std::function<void(int)> fm = [&](int b) {   // bands still holding only the clear colour
      BS &x = bs[b];
      if (x.skip || !x.pend) return;
      tl_band = true; BY0 = b * BAND; BY1 = std::min(H, (b + 1) * BAND);
      g_pend = true; g_pcol = x.pcol;
      materialize();
      tl_band = false;
    };
    g_rpool.run(nb, fm);
  } else for (const Seg &sg : J->segs) for (int i = 0; i < sg.nt; i++) apply_tex(J->tex[sg.t0 + i]);   // (none: has_tex false)
  for (int b = 0; b < nb; b++) F.bh[b] = bs[b].h;
  F.bh_ok = !has_tex;
  if (st) {
    st->cmds = (int)J->cmds.size(); st->segs = (int)J->segs.size(); st->tex_ops = (int)J->tex.size();
    st->dirty.resize(nb);
    for (int b = 0; b < nb; b++) st->dirty[b] = !bs[b].skip;
    st->bands = nb; st->bands_drawn = drawn; st->vert_bytes = (long long)J->verts.size() * sizeof(FsVertex);
  }
}

// ---------------------------------------------------------------- fsRender* imports
extern "C" {
FsTextureId fsRenderCreate(FsContext) { if (!rec_side()) { tl_band = false; ensureFb(); } return 1; }
FsTextureId fsRenderCreateTexture(FsContext, int type, int w, int h, FsRenderImageFlags flags, const unsigned char *data, const char *) {
  ShTex sh; sh.w = w; sh.h = h; sh.type = type; sh.live = true;
  g_sh.push_back(sh);
  int id = (int)g_sh.size() - 1;
  g_stub.creates++;
  if (rec_side()) {
    RTex t; t.kind = 0; t.id = id; t.type = type; t.w = w; t.h = h; t.flags = flags;
    if (data) { t.hasd = true; t.d.assign(data, data + (size_t)w * h * (type == 1 ? 1 : 4)); }
    add_tex(std::move(t));
  } else { flush_ptex(); tex_create(id, type, w, h, flags, data); }
  return id;
}
FsTextureId fsRenderDeleteTexture(FsContext, int image) {
  if (image > 0 && image < (int)g_sh.size()) {
    g_sh[image].live = false;
    if (rec_side()) { RTex t; t.kind = 2; t.id = image; add_tex(std::move(t)); } else { flush_ptex(); tex_delete(image); }
  }
  return 1;
}
FsTextureId fsRenderUpdateTexture(FsContext, int image, int x, int y, int w, int h, const unsigned char *data) {
  if (image <= 0 || image >= (int)g_sh.size() || !data || !g_sh[image].live) return 0;
  const ShTex &sh = g_sh[image];
  int bpp = sh.type == 1 ? 1 : 4;
  int y1 = std::min(y + h, sh.h);
  if (y < 0 || y1 <= y) return 1;
  const unsigned char *rows = data + (size_t)y * sh.w * bpp;
  g_stub.updates++; g_stub.updateBytes += w * h * bpp;
  if (rec_side()) {
    RTex t; t.kind = 1; t.id = image; t.x = x; t.y = y; t.w = w; t.h = y1 - y; t.hasd = true;
    t.d.assign(rows, rows + (size_t)(y1 - y) * sh.w * bpp);
    add_tex(std::move(t));
  } else { flush_ptex(); tex_update(image, x, y, w, y1 - y, rows); }
  return 1;
}
int fsRenderGetTextureSize(FsContext, int image, int *w, int *h) {
  if (image <= 0 || image >= (int)g_sh.size()) { *w = *h = 0; return 0; }
  *w = g_sh[image].w; *h = g_sh[image].h;
  return 1;
}
void fsRenderViewport(FsContext, float width, float height, float) { if (rec_side()) return; tl_band = false; W = (int)width; H = (int)height; ensureFb(); }
void fsRenderCancel(FsContext) {}
void fsRenderFlush(FsContext) {}
void fsRenderFill(FsContext, FsPaint *paint, FsCompositeOperationState op, FsScissor *scissor, float fringe, const float *, const FsPath *paths, int npaths) {
  if (g_stub_null) return;
  g_stub.fills++;
  if (rec_side()) { if (g_rec) rec_cmd(C_FILL, paint, &op, scissor, fringe, 0, paths, npaths, nullptr, 0); return; }
  flush_ptex();
  imm_begin();
  do_fill(paint, &op, scissor, fringe, paths, npaths);
}
void fsRenderStroke(FsContext, FsPaint *paint, FsCompositeOperationState op, FsScissor *scissor, float fringe, float strokeWidth, const FsPath *paths, int npaths) {
  if (g_stub_null) return;
  g_stub.strokes++;
  if (rec_side()) { if (g_rec) rec_cmd(C_STROKE, paint, &op, scissor, fringe, strokeWidth, paths, npaths, nullptr, 0); return; }
  flush_ptex();
  imm_begin();
  do_stroke(paint, &op, scissor, fringe, strokeWidth, paths, npaths);
}
void fsRenderTriangles(FsContext, FsPaint *paint, FsCompositeOperationState op, FsScissor *scissor, const FsVertex *verts, int nverts) {
  if (g_stub_null) return;
  g_stub.triangles++;
  if (rec_side()) { if (g_rec) rec_cmd(C_TRI, paint, &op, scissor, 0, 0, nullptr, 0, verts, nverts); return; }
  flush_ptex();
  imm_begin();
  do_tri(paint, &op, scissor, verts, nverts);
}
void fsRenderClearStencil(FsContext) {}
void fsRenderDelete(FsContext) {}
}

#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <vector>

namespace {
struct Bits {
    std::vector<uint8_t> out; uint32_t acc = 0; int n = 0;
    void put(uint32_t v, int len) { acc |= v << n; n += len; while (n >= 8) { out.push_back((uint8_t)acc); acc >>= 8; n -= 8; } }
    void code(uint32_t c, int len) { uint32_t r = 0; for (int i = 0; i < len; i++) r |= ((c >> i) & 1) << (len - 1 - i); put(r, len); }
    void flush() { if (n > 0) { out.push_back((uint8_t)acc); acc = 0; n = 0; } }
};
void lit(Bits& b, int v) {
    if (v <= 143) b.code(0x30 + v, 8);
    else if (v <= 255) b.code(0x190 + v - 144, 9);
    else if (v <= 279) b.code(v - 256, 7);
    else b.code(0xC0 + v - 280, 8);
}
const int LBASE[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
const int LEXT[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
void match(Bits& b, int len) {
    int c = 28;
    while (LBASE[c] > len) c--;
    lit(b, 257 + c);
    if (LEXT[c]) b.put(len - LBASE[c], LEXT[c]);
    b.code(0, 5);   // distance code 0 = distance 1
}
uint32_t crcT[256];
void crcInit() { for (uint32_t i = 0; i < 256; i++) { uint32_t c = i; for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1; crcT[i] = c; } }
uint32_t crc(const uint8_t* p, size_t n, uint32_t c = 0xffffffffu) { for (size_t i = 0; i < n; i++) c = crcT[(c ^ p[i]) & 0xff] ^ (c >> 8); return c; }
void be32(std::vector<uint8_t>& v, uint32_t x) { v.push_back(x >> 24); v.push_back(x >> 16); v.push_back(x >> 8); v.push_back(x); }
void chunk(FILE* f, const char* type, const std::vector<uint8_t>& data) {
    std::vector<uint8_t> h; be32(h, (uint32_t)data.size());
    fwrite(h.data(), 1, 4, f);
    std::vector<uint8_t> td(type, type + 4); td.insert(td.end(), data.begin(), data.end());
    fwrite(td.data(), 1, td.size(), f);
    std::vector<uint8_t> c; be32(c, crc(td.data(), td.size()) ^ 0xffffffffu);
    fwrite(c.data(), 1, 4, f);
}
} // namespace

bool png_write(const char* path, int w, int h, const uint8_t* rgba) {
    crcInit();
    std::vector<uint8_t> raw; raw.reserve((size_t)(w * 4 + 1) * h);
    for (int y = 0; y < h; y++) {
        const uint8_t* r = rgba + (size_t)y * w * 4;
        raw.push_back(1);   // Sub
        for (int i = 0; i < w * 4; i++) raw.push_back((uint8_t)(r[i] - (i >= 4 ? r[i - 4] : 0)));
    }
    Bits b;
    b.out.push_back(0x78); b.out.push_back(0x01);
    b.put(1, 1); b.put(1, 2);   // final block, fixed Huffman
    size_t n = raw.size();
    for (size_t i = 0; i < n;) {
        if (i > 0) {
            uint8_t p = raw[i - 1]; size_t j = i;
            while (j < n && j - i < 258 && raw[j] == p) j++;
            if (j - i >= 3) { match(b, (int)(j - i)); i = j; continue; }
        }
        lit(b, raw[i]); i++;
    }
    lit(b, 256);
    b.flush();
    uint32_t s1 = 1, s2 = 0;
    for (size_t i = 0; i < n; i++) { s1 = (s1 + raw[i]) % 65521; s2 = (s2 + s1) % 65521; }
    be32(b.out, (s2 << 16) | s1);
    FILE* f = fopen(path, "wb");
    if (!f) return false;
    const uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    fwrite(sig, 1, 8, f);
    std::vector<uint8_t> ih; be32(ih, w); be32(ih, h); ih.push_back(8); ih.push_back(6); ih.push_back(0); ih.push_back(0); ih.push_back(0);
    chunk(f, "IHDR", ih);
    chunk(f, "IDAT", b.out);
    chunk(f, "IEND", std::vector<uint8_t>());
    fclose(f);
    return true;
}
#endif  // T154_DESK
