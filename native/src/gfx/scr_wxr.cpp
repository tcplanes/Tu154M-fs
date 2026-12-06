// Tu-154M native GFX: main_panel/wxr_kav.lua draw() (colour WX radar CRT of the GTN750+KAV layout, kav_mode == 1):
// vector stroke text with phosphor bloom, range rings / sector, faceplate tint, raster, vignette, glare, tube mask.
// Display state as wxr_kav.lua update() (mode / range / power / 3 s warm-up timer, display only). The X-Plane
// EFIS weather-radar picture under it = the MSFS MapView weather radar in WX / WX+T (mapview.cpp, 06/12); the xp_*
// radar dataref writes of update() are not GFX (logic = AVX).
#include "screens.h"
#include "../sys/avx/avx_screens.h"
#include "mapview.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace t154 {
namespace scr_wxr {

static const float OX = 314, OY = 1597, R = 250, MX = 24, IN = 18, CR = 40;
static const float WX0 = 64, WX1 = 549, WY0 = 1533, WY1 = 1878;
static const float TX0 = WX0 + IN, TX1 = WX1 - IN, TY0 = WY0 + IN, TY1 = WY1 - IN;
static const float M0X = WX0 - MX, M0Y = WY0 - MX, M1X = WX1 + MX, M1Y = WY1 + MX, BW = M1X - M0X, BH = M1Y - M0Y;
static const int RANGES[6] = {10, 20, 40, 80, 160, 320};
static const char *MODE_TXT[6] = {"", "STBY", "TEST", "WX", "WX+T", "MAP"};
static const g::Col P_GREEN = {0.30f, 1.00f, 0.42f, 1}, P_CYAN = {0.35f, 0.80f, 1.00f, 1}, P_AMBER = {1.00f, 0.72f, 0.20f, 1};
static const g::Col FACE = {0.030f, 0.040f, 0.036f, 1}, DEAD = {0.055f, 0.065f, 0.060f, 1};

static g::Ref frame_time, kav_mode, bus27, wxr_sw, kontur_on, mode_sel, range_sel, tilt_sel, gain_sel, stab, brt;

// ---- stroke glyphs (built once) ------------------------------------------------------------------------------------
typedef std::vector<float> Stroke;
static std::vector<Stroke> GLYPH[128];
static Stroke &arc(Stroke &t, float cx, float cy, float rx, float ry, float a0, float a1, int n = 10) {
  for (int k = 0; k <= n; k++) {
    double a = (a0 + (a1 - a0) * (double)k / n) * M_PI / 180;
    t.push_back((float)(cx + rx * std::cos(a))); t.push_back((float)(cy + ry * std::sin(a)));
  }
  return t;
}
static Stroke pl(std::initializer_list<float> v) { return Stroke(v); }
static Stroke &cat(Stroke &t, std::initializer_list<float> v) { t.insert(t.end(), v); return t; }
static Stroke A() { return Stroke(); }

static void build_glyphs() {
  { Stroke s; arc(arc(s, 2, 4.2f, 2, 1.8f, 0, 180), 2, 1.8f, 2, 1.8f, 180, 360); cat(s, {4, 4.2f}); GLYPH['0'] = {s}; GLYPH['O'] = {s}; }
  GLYPH['1'] = {pl({0.9f, 4.9f, 2.2f, 6, 2.2f, 0})};
  { Stroke s; arc(s, 2, 4.4f, 2, 1.6f, 165, -20, 9); cat(s, {0, 0, 4, 0}); GLYPH['2'] = {s}; }
  { Stroke s; arc(arc(s, 2, 4.5f, 1.9f, 1.5f, 155, -90, 9), 2, 1.55f, 2, 1.55f, 90, -155, 9); GLYPH['3'] = {s}; }
  GLYPH['4'] = {pl({3, 0, 3, 6, 0, 1.8f, 4, 1.8f})};
  { Stroke s = pl({3.8f, 6, 0.4f, 6, 0.1f, 3.3f}); arc(s, 2, 1.8f, 2, 1.8f, 130, -155, 10); GLYPH['5'] = {s}; }
  { Stroke s; arc(arc(s, 3.6f, 2.6f, 3.6f, 3.4f, 95, 180, 6), 2, 1.8f, 2, 1.8f, 180, 540, 14); GLYPH['6'] = {s}; }
  GLYPH['7'] = {pl({0, 6, 4, 6, 1.4f, 0})};
  { Stroke a, b; arc(a, 2, 4.6f, 1.7f, 1.4f, -90, 270, 14); arc(b, 2, 1.6f, 2, 1.6f, 90, 450, 14); GLYPH['8'] = {a, b}; }
  { Stroke s; arc(arc(s, 2, 4.2f, 2, 1.8f, 0, 360, 14), 0.4f, 3.4f, 3.6f, 3.4f, 0, -85, 6); GLYPH['9'] = {s}; }
  GLYPH['A'] = {pl({0, 0, 2, 6, 4, 0}), pl({0.7f, 2.1f, 3.3f, 2.1f})};
  { Stroke a = pl({0, 3, 0, 6, 2.4f, 6}); arc(a, 2.4f, 4.5f, 1.5f, 1.5f, 90, -90, 7);
    Stroke b = pl({0, 3, 2.4f, 3}); arc(b, 2.4f, 1.5f, 1.6f, 1.5f, 90, -90, 7);
    GLYPH['B'] = {a, b, pl({2.4f, 0, 0, 0, 0, 3})}; }
  { Stroke s; arc(arc(s, 2, 4.2f, 2, 1.8f, 25, 180, 7), 2, 1.8f, 2, 1.8f, 180, 335, 7); GLYPH['C'] = {s}; }
  { Stroke s = pl({0, 0, 0, 6}); arc(s, 1.6f, 3, 2.4f, 3, 90, -90, 12); cat(s, {0, 0}); GLYPH['D'] = {s}; }
  GLYPH['E'] = {pl({4, 0, 0, 0, 0, 6, 4, 6}), pl({0, 3, 2.8f, 3})};
  GLYPH['F'] = {pl({0, 0, 0, 6, 4, 6}), pl({0, 3, 2.8f, 3})};
  { Stroke s; arc(arc(s, 2, 4.2f, 2, 1.8f, 25, 180, 7), 2, 1.8f, 2, 1.8f, 180, 360, 8); cat(s, {4, 2.6f, 2.3f, 2.6f}); GLYPH['G'] = {s}; }
  GLYPH['H'] = {pl({0, 0, 0, 6}), pl({4, 0, 4, 6}), pl({0, 3, 4, 3})};
  GLYPH['I'] = {pl({1, 0, 3, 0}), pl({2, 0, 2, 6}), pl({1, 6, 3, 6})};
  GLYPH['K'] = {pl({0, 0, 0, 6}), pl({4, 6, 0, 2}), pl({1.3f, 3.1f, 4, 0})};
  GLYPH['L'] = {pl({0, 6, 0, 0, 4, 0})};
  GLYPH['M'] = {pl({0, 0, 0, 6, 2, 2.2f, 4, 6, 4, 0})};
  GLYPH['N'] = {pl({0, 0, 0, 6, 4, 0, 4, 6})};
  { Stroke s = pl({0, 0, 0, 6, 2.4f, 6}); arc(s, 2.4f, 4.4f, 1.6f, 1.6f, 90, -90, 8); cat(s, {0, 2.8f}); GLYPH['P'] = {s};
    GLYPH['R'] = {s, pl({2.2f, 2.8f, 4, 0})}; }
  { Stroke s; arc(arc(s, 2, 4.5f, 1.9f, 1.5f, 20, 270, 10), 2, 1.5f, 2, 1.5f, 90, -160, 10); GLYPH['S'] = {s}; }
  GLYPH['T'] = {pl({0, 6, 4, 6}), pl({2, 6, 2, 0})};
  { Stroke s = pl({0, 6}); arc(s, 2, 2, 2, 2, 180, 360, 10); cat(s, {4, 6}); GLYPH['U'] = {s}; }
  GLYPH['V'] = {pl({0, 6, 2, 0, 4, 6})};
  GLYPH['W'] = {pl({0, 6, 1, 0, 2, 3.6f, 3, 0, 4, 6})};
  GLYPH['X'] = {pl({0, 0, 4, 6}), pl({0, 6, 4, 0})};
  GLYPH['Y'] = {pl({0, 6, 2, 3, 4, 6}), pl({2, 3, 2, 0})};
  GLYPH['Z'] = {pl({0, 6, 4, 6, 0, 0, 4, 0})};
  GLYPH['+'] = {pl({2, 1, 2, 5}), pl({0, 3, 4, 3})};
  GLYPH['-'] = {pl({0.6f, 3, 3.4f, 3})};
  { Stroke s; arc(s, 2, 0.35f, 0.35f, 0.35f, 0, 360, 6); GLYPH['.'] = {s}; }
  GLYPH['/'] = {pl({0.3f, 0, 3.7f, 6})};
  (void)A;
}

static inline g::Col al(g::Col c, float a) { c.a = a; return c; }

static void beam(const float *pts, int n, float w, g::Col col, float bright = 1) {
  g::polyline(pts, n, al(col, 0.13f * bright), w * 5.5f);
  g::polyline(pts, n, al(col, 0.30f * bright), w * 2.6f);
  g::polyline(pts, n, al(col, 0.95f * bright), w);
}

// vtext(s, x, y, h, align -1 / 0 / 1, col): halo / bloom / core passes as xp154
static void vtext(const char *s, float x, float y, float h, int align, g::Col col) {
  float u = h / 6, adv = u * 6.2f, w = std::fmax(1.1f, h / 6 * 0.5f);
  int n = (int)strlen(s);
  float wtot = n * adv - u * 2.2f, x0 = x;
  if (align == 0) x0 = x - wtot / 2; else if (align == 1) x0 = x - wtot;
  static float buf[128];
  const float wd[3] = {w * 5.5f, w * 2.6f, w}, al3[3] = {0.13f, 0.34f, 1.0f};
  for (int pass = 0; pass < 3; pass++)
    for (int i = 0; i < n; i++) {
      unsigned ch = (unsigned char)s[i];
      if (ch >= 'a' && ch <= 'z') ch -= 32;
      if (ch >= 128) continue;
      float ox = x0 + i * adv;
      for (const Stroke &st : GLYPH[ch]) {
        int m = (int)st.size() / 2;
        if (m > 64) m = 64;
        for (int k = 0; k < m; k++) { buf[2 * k] = ox + st[2 * k] * u; buf[2 * k + 1] = y + st[2 * k + 1] * u; }
        g::polyline(buf, m, al(col, al3[pass]), wd[pass]);
      }
    }
}

static void beam_arc(float r, float a0, float sw, g::Col col) {
  g::arc(OX, OY, r - 4.5f, r + 4.5f, a0, sw, al(col, 0.08f));
  g::arc(OX, OY, r - 2.2f, r + 2.2f, a0, sw, al(col, 0.28f));
  g::arc(OX, OY, r - 0.8f, r + 0.8f, a0, sw, al(col, 0.90f));
}

static void crt_glass(bool lit) {
  if (lit) {
    g::rect(TX0, TY0, TX1 - TX0, TY1 - TY0, g::rgba(0.07f, 0.18f, 0.11f, 0.22f));
    g::Col scan = g::rgba(0, 0, 0, 0.38f + (float)(rand() % 1000) / 1000 * 0.05f);
    for (float y = TY0; y <= TY1; y += 3) g::line(TX0, y, TX1, y, scan);
    for (float x = TX0 + 1; x <= TX1; x += 3) g::line(x, TY0, x, TY1, g::rgba(0, 0, 0, 0.09f));
  }
  for (int i = 0; i < 20; i++) {
    float d = i * 3.f;
    g::Col c = g::rgba(0, 0, 0, (float)(0.70 * std::pow(1 - i / 20.0, 1.5)));
    g::rect(TX0 + d, TY0 + d, TX1 - TX0 - 2 * d, 3, c);
    g::rect(TX0 + d, TY1 - d - 3, TX1 - TX0 - 2 * d, 3, c);
    g::rect(TX0 + d, TY0 + d + 3, 3, TY1 - TY0 - 2 * d - 6, c);
    g::rect(TX1 - d - 3, TY0 + d + 3, 3, TY1 - TY0 - 2 * d - 6, c);
  }
  for (int k = 0; k < 8; k++) {
    float r = 180 + k * 4.f;
    g::arc(TX0 + 175, TY0 + 130, r, r + 4, 112, 46, g::rgba(1, 1, 1, 0.018f + 0.012f * (7 - std::fabs(k - 3.5f) * 2)));
  }
  for (int k = 0; k < 4; k++) {
    float r = 210 + k * 4.f;
    g::arc(TX1 - 185, TY1 - 140, r, r + 4, 292, 36, g::rgba(1, 1, 1, 0.034f));
  }
  g::clip(M0X, M0Y, BW, BH);
  const float C[4][3] = {{TX0 + CR, TY0 + CR, 180}, {TX1 - CR, TY0 + CR, 270}, {TX1 - CR, TY1 - CR, 0}, {TX0 + CR, TY1 - CR, 90}};
  for (int k = 0; k < 4; k++) g::arc(C[k][0], C[k][1], CR, CR * 1.5f + IN + MX, C[k][2], 90, g::BLACK);
  g::rect(M0X, M0Y, BW, TY0 - M0Y, g::BLACK);
  g::rect(M0X, TY1, BW, M1Y - TY1, g::BLACK);
  g::rect(M0X, TY0, TX0 - M0X, TY1 - TY0, g::BLACK);
  g::rect(TX1, TY0, M1X - TX1, TY1 - TY0, g::BLACK);
  g::unclip();
  float dim = (float)((1 - brt.v()) * 0.85);
  if (dim > 0.01f) g::rect(TX0, TY0, TX1 - TX0, TY1 - TY0, g::rgba(0, 0, 0, dim));
}

static void init() {
  build_glyphs();
  frame_time.bind("tu154b2/custom/time/frame_time");
  kav_mode.bind("tu154b2/custom/anim/kav_mode");
  bus27.bind("tu154b2/custom/elec/bus27_volt_right");
  wxr_sw.bind("sim/custom/switchers/ovhd/groza_2");
  kontur_on.bind("tu154b2/custom/b2/kontur_on");
  mode_sel.bind("tu154b2/custom/wxr/mode");
  range_sel.bind("tu154b2/custom/wxr/range");
  tilt_sel.bind("tu154b2/custom/wxr/tilt");
  gain_sel.bind("tu154b2/custom/wxr/gain");
  stab.bind("tu154b2/custom/wxr/stab");
  brt.bind("tu154b2/custom/wxr/brt");
}

static double blink = 0;

static void draw() {
  if (kav_mode.v() != 1) return;
  const avx::RadarScreen &RS = avx::radar_screen();   // wxr_kav.lua S table + warm (AVX radar.cpp)
  int mode = RS.kav_mode;
  if (mode < 0) mode = 0; if (mode > 5) mode = 5;
  int rng = (int)RS.kav_rng;
  bool on = RS.kav_on;
  double warm = RS.kav_warm, ft = frame_time.v();
  float cx = (WX0 + WX1) / 2;
  if (!on) { g::rect(M0X, M0Y, BW, BH, DEAD); crt_glass(false); return; }
  if (mode == 1 || warm <= 3) {
    g::rect(M0X, M0Y, BW, BH, FACE);
    vtext(mode == 1 ? MODE_TXT[1] : "WAIT", cx, OY + 110, 22, 0, P_GREEN);
    crt_glass(true);
    return;
  }
  blink = std::fmod(blink + ft, 1.0);
  float Re = (float)(RS.kav_reff > 0 ? RS.kav_reff : R);
  g::clip(M0X, M0Y, BW, BH);
  g::arc(OX, OY, 0, 1000, 150, 240, FACE);
  g::arc(OX, OY, Re, 1000, 30, 120, FACE);
  g::unclip();
  if (mode == 3 || mode == 4) {   // MSFS weather returns (MapView HORIZONTAL: apex bottom centre, radius = height)
    mapview::WxCfg wc;
    wc.range_nm = rng; wc.tilt_deg = tilt_sel.v(); wc.gain = gain_sel.v(); wc.stab = stab.v() != 0; wc.cone_deg = 120;
    int img = mapview::wxr(wc);
    if (img > 0) {
      g::clip(TX0, TY0, TX1 - TX0, TY1 - TY0);
      mapview::draw(img, OX, OY + Re / 2, 2 * Re, Re, 0);
      g::unclip();
    }
  }
  for (int k = 1; k <= 4; k++) beam_arc(Re * k / 4, 30, 120, P_CYAN);
  const float edges[2] = {30, 150};
  for (float a : edges) {
    double ra = a * M_PI / 180;
    float p[4] = {OX, OY, (float)(OX + Re * std::cos(ra)), (float)(OY + Re * std::sin(ra))};
    beam(p, 2, 1.4f, P_CYAN, 0.8f);
  }
  for (float y = OY + 12; y <= OY + Re - 6; y += 14) { float p[4] = {OX, y, OX, y + 7}; beam(p, 2, 1.2f, P_CYAN, 0.6f); }
  char b[24];
  for (int f = 0; f < 2; f++) {
    float frac = f ? 1.0f : 0.5f, r = Re * frac;
    double v = rng * frac, a = 45 * M_PI / 180;
    if (v == std::floor(v)) snprintf(b, sizeof b, "%d", (int)v); else snprintf(b, sizeof b, "%.1f", v);
    vtext(b, (float)(OX + r * std::cos(a) - 5), (float)(OY + r * std::sin(a) + 4), 11, 1, P_CYAN);
  }
  float ac[10] = {OX, OY + 8, OX - 9, OY - 12, OX, OY - 6, OX + 9, OY - 12, OX, OY + 8};
  beam(ac, 5, 1.6f, P_GREEN);
  vtext(MODE_TXT[mode], TX0 + 14, TY1 - 26, 14, -1, mode == 2 ? P_AMBER : P_GREEN);
  snprintf(b, sizeof b, "T%+.1f", tilt_sel.v());
  vtext(b, TX1 - 14, TY1 - 26, 12, 1, P_GREEN);
  double gn = gain_sel.v();
  if (std::fabs(gn - 1) < 0.05) strcpy(b, "CAL"); else snprintf(b, sizeof b, "G%.1f", gn);
  vtext(b, TX1 - 14, TY0 + 12, 12, 1, P_GREEN);
  snprintf(b, sizeof b, "%d NM", rng);
  vtext(b, TX0 + 14, TY0 + 12, 12, -1, P_GREEN);
  if (stab.v() == 0) vtext("STAB OFF", TX0 + 14, TY1 - 46, 11, -1, P_AMBER);
  crt_glass(true);
}

T154_SCREEN(wxr_kav, scr::PANEL, 150, init, draw)

}  // namespace scr_wxr
}  // namespace t154
