// Tu-154M native GFX: UNS-1 CDU screens (xp154 main_panel/uns1: uns_draw.lua draw_cdu_screen / draw_cells / draw_view,
// uns1.lua cdu_screen + draw_lcd + draw_glass, the V_fn pictures of uns_draw / uns_sw / uns_pages HOLDING).
// The page content is AVX's uns::View (avx::uns_cdu_view(unit), status/AVX.md); GFX only draws it.
// Panel texture: CDU 1 X 16..656, Y 2640..3040; CDU 2 (FMS2) X 784..1424 (uns1.lua draw_inner), only with show_gns 4.
// xp154 cached each screen in a render target at 15 Hz; here it is drawn every frame (no render target in the gauge).
#include "screens.h"
#include "widgets.h"
#include "../sys/avx/avx_screens.h"
#include <cmath>
#include <cstring>

namespace t154 {
namespace scr_uns_cdu {

using namespace avx::uns;
static const float W = 640, H = 400, CW = 640.f / 24, CH = 34, TOP = 0.6f, FL = 31, FS = 22;
static int font;
static g::Ref show_gns, brt[2];

// uns_pages.lua COL + uns_sw.lua 1002 colours; DIMY = msg_dim_col (Y x 0.35), DIMW = W x 0.35
static const float COLS[][3] = {
  {0.25f, 1.0f, 0.35f},   // C_NONE -> G (V_put default)
  {0.25f, 1.0f, 0.35f},   // G
  {0.35f, 0.85f, 1.0f},   // C
  {0.95f, 0.95f, 0.95f},  // W
  {1.0f, 0.9f, 0.25f},    // Y
  {1.0f, 0.35f, 1.0f},    // M
  {1.0f, 0.62f, 0.1f},    // A
  {1.0f, 0.3f, 0.3f},     // R
  {0.45f, 0.5f, 0.5f},    // D
  {1.0f, 0.55f, 0.1f},    // O
  {0.48f, 0.5f, 0.5f},    // GR
  {0.35f, 0.315f, 0.0875f},   // DIMY
  {0.86f, 0.6f, 0.3f},    // LA
  {0.62f, 0.3f, 0.12f},   // BR
  {0.3325f, 0.3325f, 0.3325f},   // DIMW
};
static inline g::Col cm(int c, float b) {
  if (c < 0 || c >= (int)(sizeof COLS / sizeof COLS[0])) c = 1;
  return g::rgba(COLS[c][0] * b, COLS[c][1] * b, COLS[c][2] * b, 1);
}

static void init() {
  font = g::font("fonts/MS33558C.ttf", g::ASSETS);   // TTF conversion of MS33558C.otf (SDK stb_truetype 1.09 has no CFF)
  show_gns.bind("tu154b2/custom/anim/show_gns");
  brt[0].bind("tu154b2/custom/uns/brt");
  brt[1].bind("tu154b2/custom/uns2/brt");
}

// ---- glyphs (uns_draw.lua VEC / glyph) -----------------------------------------------------------------------------
static const float v_hash0[] = {0.35f, 0, 0.35f, 1}, v_hash1[] = {0.65f, 0, 0.65f, 1}, v_hash2[] = {0.1f, 0.33f, 0.9f, 0.33f}, v_hash3[] = {0.1f, 0.67f, 0.9f, 0.67f};
static const float v_lp[] = {0.65f, 1.05f, 0.45f, 0.8f, 0.38f, 0.5f, 0.45f, 0.2f, 0.65f, -0.05f};
static const float v_rp[] = {0.35f, 1.05f, 0.55f, 0.8f, 0.62f, 0.5f, 0.55f, 0.2f, 0.35f, -0.05f};
static const float v_q0[] = {0.2f, 0.8f, 0.35f, 1, 0.65f, 1, 0.8f, 0.82f, 0.8f, 0.65f, 0.5f, 0.45f, 0.5f, 0.25f}, v_q1[] = {0.5f, 0};
static const float v_ex0[] = {0.5f, 1, 0.5f, 0.25f}, v_ex1[] = {0.5f, 0};
static const float v_comma[] = {0.55f, 0.08f, 0.4f, -0.2f};
static const float v_sc0[] = {0.5f, 0.6f};
static const float v_co0[] = {0.5f, 0.62f}, v_co1[] = {0.5f, 0.12f};
static const float v_ap[] = {0.5f, 1.05f, 0.5f, 0.75f};
static const float v_qu0[] = {0.35f, 1.05f, 0.35f, 0.75f}, v_qu1[] = {0.65f, 1.05f, 0.65f, 0.75f};
static const float v_eq0[] = {0.15f, 0.35f, 0.85f, 0.35f}, v_eq1[] = {0.15f, 0.65f, 0.85f, 0.65f};
static const float v_us[] = {0.05f, -0.08f, 0.95f, -0.08f};
static const float v_amp[] = {0.85f, 0, 0.3f, 0.6f, 0.3f, 0.9f, 0.45f, 1, 0.6f, 0.9f, 0.6f, 0.7f, 0.2f, 0.35f, 0.2f, 0.1f, 0.35f, 0, 0.6f, 0.05f, 0.85f, 0.35f};
static const float v_car[] = {0.25f, 0.7f, 0.5f, 1, 0.75f, 0.7f};
static const float v_til[] = {0.1f, 0.45f, 0.3f, 0.6f, 0.7f, 0.4f, 0.9f, 0.55f};
#define A(x) x, (int)(sizeof(x) / sizeof(float))
struct VecG { char ch; int n; struct { const float *p; int len; } pl[4]; };
static const VecG VEC[] = {
  {'#', 4, {{A(v_hash0)}, {A(v_hash1)}, {A(v_hash2)}, {A(v_hash3)}}},
  {'(', 1, {{A(v_lp)}}},
  {')', 1, {{A(v_rp)}}},
  {'?', 2, {{A(v_q0)}, {A(v_q1)}}},
  {'!', 2, {{A(v_ex0)}, {A(v_ex1)}}},
  {',', 1, {{A(v_comma)}}},
  {';', 2, {{A(v_sc0)}, {A(v_comma)}}},
  {':', 2, {{A(v_co0)}, {A(v_co1)}}},
  {'\'', 1, {{A(v_ap)}}},
  {'"', 2, {{A(v_qu0)}, {A(v_qu1)}}},
  {'=', 2, {{A(v_eq0)}, {A(v_eq1)}}},
  {'_', 1, {{A(v_us)}}},
  {'&', 1, {{A(v_amp)}}},
  {'^', 1, {{A(v_car)}}},
  {'~', 1, {{A(v_til)}}},
};
#undef A
static const VecG *vec_find(char ch) {
  for (const VecG &v : VEC) if (v.ch == ch) return &v;
  return nullptr;
}
static void vec_glyph(const VecG &V, float x, float y, float cw, float chh, g::Col col, float s, bool small, float size) {
  float lw = (small ? 1.6f : 2.2f) * s, hgt = size * 0.68f, y0 = y + (chh - hgt) * 0.5f, w = cw * 0.62f, x0 = x + (cw - w) * 0.5f;
  float pts[32];
  for (int k = 0; k < V.n; k++) {
    const float *p = V.pl[k].p;
    int n = V.pl[k].len;
    if (n == 2) { g::circle(x0 + p[0] * w, y0 + p[1] * hgt, lw * 0.75f, true, col); continue; }
    for (int i = 0; i < n; i += 2) { pts[i] = x0 + p[i] * w; pts[i + 1] = y0 + p[i + 1] * hgt; }
    g::polyline(pts, n / 2, col, lw);
  }
}
static void glyph(char ch, float x, float y, float cw, float chh, g::Col col, float s, bool small) {
  float lw = (small ? 1.6f : 2.2f) * s, my = y + chh * 0.5f;
  if (ch == ARR_R || ch == ARR_L) {
    float d = ch == ARR_R ? 1.f : -1.f;
    float x0 = x + cw * (d > 0 ? 0.08f : 0.92f), x1 = x + cw * (d > 0 ? 0.92f : 0.08f);
    g::line(x0, my, x1, my, col, lw);
    g::line(x1, my, x1 - d * cw * 0.32f, my + chh * 0.2f, col, lw);
    g::line(x1, my, x1 - d * cw * 0.32f, my - chh * 0.2f, col, lw);
  } else if (ch == ARR_U || ch == ARR_D) {
    float d = ch == ARR_U ? 1.f : -1.f, cx = x + cw * 0.5f;
    float y0 = y + chh * (d > 0 ? 0.22f : 0.78f), y1 = y + chh * (d > 0 ? 0.78f : 0.22f);
    g::line(cx, y0, cx, y1, col, lw * 1.2f);
    g::tri(cx - cw * 0.22f, y1 - d * chh * 0.2f, cx, y1 + d * chh * 0.04f, cx + cw * 0.22f, y1 - d * chh * 0.2f, col);
  } else if (ch == DEG) {
    g::arc(x + cw * 0.3f, y + chh * 0.78f, cw * 0.1f, cw * 0.1f + lw * 0.7f, 0, 360, col);
  }
}

static void draw_cells(const Cell (&cells)[12][25], float ox, float oy, float s, float b) {
  float cw = CW * s, chh = CH * s;
  char t[2] = {0, 0};
  for (int r = 1; r <= 11; r++) {
    float yb = oy + (H - TOP - r * CH) * s;
    for (int c = 1; c <= 24; c++) {
      const Cell &e = cells[r][c];
      if (!e.ch) continue;
      float x = ox + (c - 1) * CW * s;
      g::Col col = cm(e.col, b);
      if (e.inv) { g::rect(x - 0.3f, yb + chh * 0.08f, cw + 0.6f, chh * 0.86f, cm(C_W, b)); col = g::BLACK; }
      char ch = e.ch;
      if (ch == ARR_R || ch == ARR_L || ch == ARR_U || ch == ARR_D || ch == DEG) { glyph(ch, x, yb, cw, chh, col, s, e.small); continue; }
      if (const VecG *V = vec_find(ch)) { vec_glyph(*V, x, yb, cw, chh, col, s, e.small, (e.small ? FS : FL) * s); continue; }
      if (ch == ' ') continue;
      float size = (e.small ? FS : FL) * s;
      t[0] = ch;
      g::text(font, x + cw * 0.5f, yb + (chh - size * 0.68f) * 0.5f, t, size, col, g::CENTER);
    }
  }
}

// ---- V_fn pictures -------------------------------------------------------------------------------------------------
static float gOx, gOy, gS;
static inline void P(double c, double r, float &x, float &y) { x = gOx + (float)c * CW * gS; y = gOy + (H - TOP - (float)r * CH) * gS; }

static void draw_xfill(const View &v, float b) {   // uns_draw.lua X FILL units
  float s = gS;
  g::Col w = cm(C_W, 0.85f * b), gr = cm(C_W, 0.6f * b);
  auto unit = [&](double c0, double r0, double c1, double r1, const char *label) {
    float x0, y0, x1, y1;
    P(c0, r0, x0, y0); P(c1, r1, x1, y1);
    float Wd = x1 - x0, Hd = y0 - y1;
    auto R = [&](float fx0, float fy0, float fx1, float fy1, float &rx, float &ry, float &rw, float &rh) {
      rx = x0 + fx0 * Wd; ry = y0 - fy1 * Hd; rw = (fx1 - fx0) * Wd; rh = (fy1 - fy0) * Hd;
    };
    float bx, by, bw, bh;
    R(0, 0, 1, 1, bx, by, bw, bh);
    g::frame(bx, by, bw, bh, w); g::frame(bx + 1, by + 1, bw - 2, bh - 2, w);
    R(0.17f, 0.07f, 0.83f, 0.46f, bx, by, bw, bh);
    g::frame(bx, by, bw, bh, gr);
    float lx, ly;
    P((c0 + c1) / 2, r1 + 0.85, lx, ly);
    g::text(font, lx, ly, label, 22 * s, w, g::CENTER);
  };
  unit(2.4, 1.45, 9.0, 6.85, v.lab[0].c());
  unit(15.0, 1.45, 21.6, 6.85, v.lab[1].c());
}
static void draw_bar(const View &v, float b) {   // uns_sw.lua bar()
  float s = gS, x0, y0, x1, y1;
  g::Col w = cm(C_W, b);
  P(1.3, 9.2, x0, y0); P(19.6, 9.85, x1, y1);
  g::frame(x0, y1, x1 - x0, y0 - y1, w); g::frame(x0 + 1, y1 + 1, x1 - x0 - 2, y0 - y1 - 2, w);
  double f = v.sp[0] < 0 ? 0 : v.sp[0] > 1 ? 1 : v.sp[0];
  float fx = x0 + 3 * s + (x1 - x0 - 6 * s) * (float)f;
  if (fx > x0 + 3 * s) g::rect(x0 + 3 * s, y1 + 3 * s, fx - x0 - 3 * s, y0 - y1 - 6 * s, cm((int)v.sp[1], b));
}
static void draw_fill(const View &v, float b) {   // uns_sw.lua static test 3 (colour bars) / 6 (white field)
  auto q = [&](double c0, double r0, double c1, double r1, int col) {
    float x0, y0, x1, y1;
    P(c0, r1, x0, y0); P(c1, r0, x1, y1);
    g::rect(x0, y0, x1 - x0, y1 - y0, cm(col, b));
  };
  if ((int)v.sp[0] == 3) {
    static const int cols[8] = {C_W, C_Y, C_C, C_G, C_M, C_R, C_A, C_LA};
    for (int i = 0; i < 8; i++) q(i * 3, 0, (i + 1) * 3, 11.8, cols[i]);
  } else if ((int)v.sp[0] == 6) {
    q(0, 0, 24, 11.8, C_W);
  }
}
static void draw_bus_fail(float b) {   // uns_sw.lua 358
  float s = gS;
  g::Col col = g::rgba(0.62f * b, 0.06f * b, 0.05f * b, 1);
  static const char txt[] = "CDU DATA BUS FAIL";
  int n = (int)sizeof txt - 1;
  float size = 37 * s, pitch = CW * s * 1.12f, x0 = gOx + 320 * s - pitch * (n - 1) / 2, y = gOy + (H - TOP - 3.1f * CH) * s;
  char t[2] = {0, 0};
  for (int i = 0; i < n; i++) if (txt[i] != ' ') { t[0] = txt[i]; g::text(font, x0 + i * pitch, y, t, size, col, g::CENTER); }
}
static void head(float x, float y, float dx, float dy, float sz, g::Col c) {
  float l = std::sqrt(dx * dx + dy * dy);
  dx /= l; dy /= l;
  float px = -dy, py = dx;
  g::line(x, y, x - dx * sz + px * sz * 0.55f, y - dy * sz + py * sz * 0.55f, c, 2.2f * gS);
  g::line(x, y, x - dx * sz - px * sz * 0.55f, y - dy * sz - py * sz * 0.55f, c, 2.2f * gS);
}
static void draw_hold(const View &v, float b) {   // uns_pages.lua HOLDING page pattern picture
  float s = gS, ch = CH;
  bool left = v.sp[0] == 1;
  g::Col col = cm(C_Y, b), gcol = cm(C_G, b);
  float rIn = left ? 6.9f : 3.9f, rOut = left ? 3.9f : 6.9f, rad = 1.5f * ch * s;
  float cL = 6.3f + rad / (CW * s), cR = 17.35f - rad / (CW * s);
  float xa, ya, xb, yb, xc, yc, xd, yd;
  P(cL, rIn, xa, ya); P(cR, rIn, xb, yb); P(cL, rOut, xc, yc); P(cR, rOut, xd, yd);
  g::line(xa, ya, xb, yb, col, 3 * s); g::line(xc, yc, xd, yd, col, 3 * s);
  float cx0, cy0, cx1, cy1;
  P(cL, 5.4, cx0, cy0); P(cR, 5.4, cx1, cy1);
  g::arc(cx0, cy0, rad - 1.5f * s, rad + 1.5f * s, 90, 180, col);
  g::arc(cx1, cy1, rad - 1.5f * s, rad + 1.5f * s, -90, 180, col);
  float side = left ? -1.f : 1.f;
  auto outY = [&](float rows) { return ya + side * rows * ch * s; };
  auto inY = [&](float rows) { return ya - side * rows * ch * s; };
  g::circle(xb, yb, 4.5f * s, true, gcol);
  g::text(font, xb, outY(0.75f) - 7 * s, "FIX", 16 * s, gcol, g::CENTER);
  float ia0, iy0, ib0, iyb;
  P(cL + 0.2f, rIn, ia0, iy0); P(cL + 3.2f, rIn, ib0, iyb);
  float iy = outY(0.45f);
  g::line(ia0, iy, ib0, iy, gcol, 2.4f * s); head(ib0, iy, 1, 0, 9 * s, gcol);
  g::text(font, (ia0 + ib0) / 2, outY(1.05f) - 7 * s, "INBD", 16 * s, gcol, g::CENTER);
  float ty = inY(0.55f), t0x = xa + rad * 0.15f, t1x = xb;
  g::line(t0x, ty - 7 * s, t0x, ty + 7 * s, gcol, 2 * s); g::line(t1x, ty - 7 * s, t1x, ty + 7 * s, gcol, 2 * s);
  float xm = (t0x + t1x) / 2;
  g::line(t0x, ty, xm - 30 * s, ty, gcol, 2 * s); g::line(xm + 30 * s, ty, t1x, ty, gcol, 2 * s);
  head(t0x + 1 * s, ty, -1, 0, 8 * s, gcol); head(t1x - 1 * s, ty, 1, 0, 8 * s, gcol);
  g::text(font, xm, ty - 6 * s, "TIME", 16 * s, gcol, g::CENTER);
  float dy2 = yc + (left ? -1 : 1) * 0.55f * ch * s;
  float dxa, dya, dxc, dyc;
  P(cL + 6.0f, rOut, dxa, dya); P(cL + 3.2f, rOut, dxc, dyc);
  g::line(dxa, dy2, dxc, dy2, gcol, 2.4f * s); head(dxc, dy2, -1, 0, 9 * s, gcol);
  g::text(font, (dxa + dxc) / 2, dy2 + (left ? -1 : 1) * 0.55f * ch * s - 6 * s, "DIR", 16 * s, gcol, g::CENTER);
  float ar = rad * 0.62f, a0 = left ? -90.f : 90.f, a1 = left ? -10.f : 10.f;
  float pts[22];
  for (int i = 0; i <= 10; i++) {
    float a = (a0 + (a1 - a0) * i / 10) * (float)M_PI / 180;
    pts[2 * i] = cx1 + std::cos(a) * ar; pts[2 * i + 1] = cy1 + std::sin(a) * ar;
  }
  g::polyline(pts, 11, gcol, 2.4f * s);
  float ae = a1 * (float)M_PI / 180, dd = left ? 1.f : -1.f;
  head(cx1 + std::cos(ae) * ar, cy1 + std::sin(ae) * ar, -std::sin(ae) * dd, std::cos(ae) * dd, 9 * s, gcol);
  float tlx, tly;
  P(cL + 0.4f, 5.4, tlx, tly);
  g::text(font, tlx, inY(1.15f) - 6 * s, "TURN", 16 * s, gcol, g::LEFT);
}

static void draw_view(const View &v, float ox, float oy, float s, float b) {
  gOx = ox; gOy = oy; gS = s;
  draw_cells(v.cells, ox, oy, s, b);
  for (int i = 0; i < v.ngfx && i < 48; i++) {
    const VLine &l = v.gfx[i];
    g::line(ox + l.c1 * CW * s, oy + (H - TOP - l.r1 * CH) * s, ox + l.c2 * CW * s, oy + (H - TOP - l.r2 * CH) * s, cm(l.col, b), std::fmax(1.3f, l.w * s));
  }
  switch (v.special) {   // V_fn entries (xp154 drew them in gfx order, after the lines added before them)
    case VS_XFILL_UNITS: draw_xfill(v, b); break;
    case VS_SW_BAR: draw_bar(v, b); break;
    case VS_SW_FILL: draw_fill(v, b); break;
    case VS_BUS_FAIL: draw_bus_fail(b); break;
    case VS_HOLD: draw_hold(v, b); break;
    default: break;
  }
  if (v.overlay) {   // inset panel (ON/OFF DIM): opaque window over the right part, yellow border left and top
    float x0 = ox + (float)v.ov_c0 * CW * s, yt = oy + (H - TOP - (float)v.ov_r0 * CH) * s, yb = oy + (H - TOP - (float)v.ov_r1 * CH) * s;
    g::rect(x0, yb, ox + W * s - x0, yt - yb, g::rgba(0.004f, 0.006f, 0.008f, 1));
    g::Col yc = cm(C_Y, b);
    g::line(x0, yb, x0, yt, yc, 2.5f * s); g::line(x0, yt, ox + W * s, yt, yc, 2.5f * s);
    draw_cells(v.ov_cells, ox, oy, s, b);
  }
}

static const g::Col CDU_BG = {0.004f, 0.006f, 0.008f, 1};
static void cdu_screen(int unit, float ox, float oy) {
  g::rect(ox, oy, W, H, g::BLACK);
  const View &v = avx::uns_cdu_view(unit);
  float b = (float)brt[unit - 1].v();
  g::rect(ox, oy, W, H, CDU_BG);
  if (!v.on) return;
  float oyv = oy + v.disp_off * CH;
  g::save();
  g::clip(ox, oy, W, H);
  draw_view(v, ox, oyv, 1, b);
  if (!v.err.empty()) g::text(font, ox + W / 2, oyv + 6, v.err.c(), FS, cm(C_Y, b), g::CENTER);
  g::restore();
  g::unclip();
  w::lcd(ox, oy, W, H);
  w::glass(ox, oy, W, H);
}

static void draw() {
  if (show_gns.v() != 4) return;
  // uns1.lua draw_inner: black surround of the CDU screens (panel Y 2632..3056), then the screens
  g::rect(0, 2056 + 576, 768, 424, g::BLACK);
  cdu_screen(1, 16, 2640);
  g::rect(768, 2056 + 576, 672, 424, g::BLACK);
  cdu_screen(2, 784, 2640);
}

T154_SCREEN(uns_cdu, scr::PANEL, 160, init, draw)

}  // namespace scr_uns_cdu
}  // namespace t154
