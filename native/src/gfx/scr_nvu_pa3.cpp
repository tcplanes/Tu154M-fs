// Tu-154M native GFX: NVU PA-3 moving map (xp154 main_panel/nvu/moving_map.lua drawMap + draw) and the PA-3 flight
// plan editor window (nvu.lua fpln_editor_window, fpln_editor.lua + editor/*.lua draw()).
// Data: AVX nvu_screen() (plan legs, navaid cache per leg, airport charts, marks). Scroll = tu154b2/custom/nvu/pa3/scroll.
// Panel component {2050, 834, 2048, 2048}; drawn only with sim/custom/b2/kontur_70th == 0 and kontur_pa_off == 0.
// xp154 renders the whole 2048 x 60000+ px map roll into render-target tiles on every invalidateMap() and blits the tiles
// under the window; the gauge has no render targets, so this draws the map content of the visible window
// [scroll - 1024, scroll + 1024] every frame (legs / charts outside the window are skipped).
// Deviations: the hand-drawn shader (pa3_handdrawn_vert.glsl) has no NanoVG equivalent; the custom scroll PNGs are not
// shipped (xp154: "No custom scrolls"). drawMapTitle's LongDesc uses GLOBAL_SCALE (xp154 GLOBAL_SCALE2 is undefined = Lua
// error when a long description is set).
// Editor: xp154 shows a floating SASL window; MSFS has no such window, so when editor_visible (command
// tu154b2/custom/nvu/pa3/open_editor) the editor is drawn at 2x over the top of the PA-3 face. Clicks:
// scr::nvu_editor_click() (window px) for Add Leg / Remove Leg; Save / Load (json files) and the text fields (keyboard)
// have no MSFS input path here - see status/GFX.md.
#include "screens.h"
#include "../sys/avx/avx_screens.h"
#include "../sys/avx/nvu.h"
#include <cmath>
#include <cstdio>
#include <cstring>

namespace t154 {
namespace scr_nvu_pa3 {

using avx::NvuScreen;
using avx::NvuNavaid;
using avx::NvuLeg;
using avx::NvuAirportChart;

static const float MAP_W = 2048, SK = MAP_W / 160 / 2, GS = 2, CX = MAP_W / 2, GAP = 580 * SK;
static const float CHART_H = 3200, ALT_SCALE = MAP_W / 40 / 2, VOR_RING = 32 * GS;
static const float PX = 2050, PY = 834, SZ = 2048;
enum { NAV_APT = 1, NAV_NDB = 2, NAV_VOR = 4, NAV_FIX = 512, NAV_RSBN = 100 };

static int font, morse;
static g::Ref k70, pa_off, scroll;
static float wlo, whi;   // visible window (map px)

static inline g::Col C(float r, float g_, float b, float a = 1) { return g::rgba(r, g_, b, a); }
static const g::Col BLK = {0, 0, 0, 1};
static const g::Col COL_VOR = {0.1f, 0.1f, 0.6f, 1}, COL_NDB = {0.5f, 0.2f, 0.5f, 1}, COL_APT = {0.1f, 0.1f, 0.1f, 1},
                    COL_RSBN = {0.7f, 0.1f, 0.1f, 1}, COL_FIX = {0.1f, 0.5f, 0.1f, 1};
struct Sizes { float vor, ndb, apt, rsbn, fix; };
static const Sizes SYM = {20 * GS, 16 * GS, 24 * GS, 20 * GS, 12 * GS};
static const Sizes APT_SYM = {8 * GS, 6 * GS, 4 * GS, 8 * GS, 4 * GS};

static inline bool vis(float a, float b) { return b >= wlo - 200 && a <= whi + 200; }
static inline float rad(float d) { return d * (float)M_PI / 180; }
static void T(float x, float y, const char *s, float size, g::Col c, int al = g::LEFT) {
  if (y < wlo - 400 || y > whi + 400) return;
  g::text(font, x, y, s, size, c, al);
}
// Lua tostring(number) (LuaJIT: integral values print without the decimal point)
static const char *num(double v, char *b, int n) {
  if (v == std::floor(v) && std::fabs(v) < 1e15) snprintf(b, n, "%.0f", v); else snprintf(b, n, "%.14g", v);
  return b;
}
static g::Col nav_col(int t) {
  switch (t) { case NAV_VOR: return COL_VOR; case NAV_NDB: return COL_NDB; case NAV_RSBN: return COL_RSBN;
               case NAV_FIX: return COL_FIX; case NAV_APT: return COL_APT; default: return BLK; }
}

// ---------------------------------------------------------------- label collision (findNonOverlappingPosition)
struct Rc { float x1, y1, x2, y2; };
static Rc lrects[96]; static int nl;
static float find_pos(float x, float baseY, float w, float h, bool *moved) {
  float off = 0;
  for (int it = 0; it < 20; it++) {
    Rc t = {x, baseY + off, x + w, baseY + off + h};
    bool hit = false;
    for (int i = 0; i < nl && !hit; i++) hit = !(t.x2 < lrects[i].x1 || lrects[i].x2 < t.x1 || t.y2 < lrects[i].y1 || lrects[i].y2 < t.y1);
    if (!hit) { if (nl < 96) lrects[nl++] = t; *moved = off > 0; return baseY + off; }
    off += h + 5;
  }
  if (nl < 96) lrects[nl++] = {x, baseY + off, x + w, baseY + off + h};
  *moved = true;
  return baseY + off;
}

// ---------------------------------------------------------------- symbols
static void tri_sym(float x, float y, float r, g::Col c, float lw) {
  float a[3] = {rad(90), rad(210), rad(330)};
  for (int i = 0; i < 3; i++) g::line(x + r * cosf(a[i]), y + r * sinf(a[i]), x + r * cosf(a[(i + 1) % 3]), y + r * sinf(a[(i + 1) % 3]), c, lw);
}
static void vor_sym(float x, float y, bool dme, float dtk, const Sizes &S) {
  float r = S.vor;
  if (dme) { float s = r + 6; g::frame(x - s, y - s, 2 * s, 2 * s, COL_VOR, 1 * GS); }
  g::Col rc = C(0.2f, 0.2f, 0.5f, 1);
  g::circle(x, y, VOR_RING, false, rc, 2 * GS);
  float ro = 90 - dtk;
  for (int d = 0; d <= 350; d += 30) {
    float a = rad(d + ro), in = VOR_RING - 10 * GS;
    g::line(x + in * cosf(a), y + in * sinf(a), x + VOR_RING * cosf(a), y + VOR_RING * sinf(a), rc, 2 * GS);
  }
}
static void ndb_sym(float x, float y, const Sizes &S) {
  g::circle(x, y, 3 * GS, false, COL_NDB);
  float b = S.ndb * 0.4f;
  static const float RR[4] = {0.8f, 1.4f, 2.0f, 2.6f}; static const int ND[4] = {8, 12, 16, 20};
  for (int k = 0; k < 4; k++)
    for (int i = 0; i < ND[k]; i++) { float a = rad(i * 360.f / ND[k]); g::circle(x + b * RR[k] * cosf(a), y + b * RR[k] * sinf(a), 2 * GS, true, COL_NDB); }
}
static void apt_sym(float x, float y, const Sizes &S) {
  float r = S.apt - 10;
  g::circle(x, y, r, false, COL_APT, 3 * GS);
  float bs = r * 0.3f, bo = r + bs - 1 * GS;
  g::rect(x - bs, y + bo - bs, bs * 2, bs, COL_APT);
  g::rect(x + bo - bs, y - bs, bs, bs * 2, COL_APT);
  g::rect(x - bs, y - bo, bs * 2, bs, COL_APT);
  g::rect(x - bo, y - bs, bs, bs * 2, COL_APT);
}
static void rsbn_sym(float x, float y, const Sizes &S) { tri_sym(x, y, S.rsbn, COL_RSBN, 3 * GS); g::circle(x, y, 5, true, COL_RSBN); }
static void fix_sym(float x, float y, const Sizes &S) { tri_sym(x, y, S.fix, COL_FIX, 2 * GS); }

// ---------------------------------------------------------------- labels
static void leader(float x1, float y1, float x2, float y2, g::Col c) { g::line(x1, y1, x2, y2, c, 2); }
static void spaced(const char *id, char *o, int n) {   // id:gsub(".", "%1 "):sub(1, -2)
  int k = 0;
  for (int i = 0; id[i] && k < n - 3; i++) { if (i) o[k++] = ' '; o[k++] = id[i]; }
  o[k] = 0;
}
static void rsbn_label(float sx, float sy, const NvuNavaid &v) {
  char lab[48];
  if (v.freq > 0) snprintf(lab, sizeof lab, "%s кн: %d", v.id, (int)std::floor(v.freq)); else snprintf(lab, sizeof lab, "%s", v.id);
  float tw = fmaxf(g::text_w(font, v.name, 28), g::text_w(font, lab, 24));
  float bw = tw + 30, bh = 60, lx = sx + 30;
  bool moved;
  float ly = find_pos(lx, sy - 30, bw, bh, &moved);
  if (moved) leader(sx + 15, sy, lx, ly, COL_RSBN);
  g::frame(lx, ly, bw, bh, C(0.5f, 0, 0, 0.9f), 3);
  g::rect(lx, ly, bw, bh, C(1, 1, 1, 0.7f));
  T(lx + 20, ly + 30, v.name, 28, C(0, 0, 0, 0.9f));
  T(lx + 20, ly + 10, lab, 24, C(0.5f, 0, 0, 0.9f));
}
static void dms(double dd, int &d, int &m, int &s) {
  dd = std::fabs(dd); d = (int)std::floor(dd); m = (int)std::floor((dd - d) * 60); s = (int)std::floor((dd - d - m / 60.0) * 3600);
}
static void vor_box(float sx, float sy, const NvuNavaid &v, float sc) {
  char l2[32], l3[48];
  snprintf(l2, sizeof l2, "%.2f %s", v.freq / 100, v.id);
  int a, b, c, d, e, f;
  dms(v.lat, a, b, c); dms(v.lon, d, e, f);
  snprintf(l3, sizeof l3, "%s%02d %02d %02d %s%03d %02d %02d", v.lat >= 0 ? "N" : "S", a, b, c, v.lon >= 0 ? "E" : "W", d, e, f);
  const char *l1 = v.name[0] ? v.name : v.id;
  float f1 = 56 * sc, f2 = 48 * sc, f3 = 40 * sc;
  float bw = fmaxf(g::text_w(font, l1, f1), fmaxf(g::text_w(font, l2, f2), g::text_w(font, l3, f3))) + 40;
  float bh = f1 + f2 + f3 + 50, lx = sx + VOR_RING + 30;
  bool moved;
  float ly = find_pos(lx, sy - bh / 2, bw, bh, &moved);
  if (moved) leader(sx, sy, lx - 10, ly + bh / 2, COL_VOR);
  g::frame(lx, ly, bw, bh, BLK, 6 * GS);
  g::rect(lx, ly, bw, bh, C(1, 1, 1, 0.85f));
  float y = ly + 10;
  T(lx + 10, y, l3, f3, BLK); y += f3 + 8;
  T(lx + 10, y, l2, f2, BLK); y += f2 + 8;
  T(lx + 10, y, l1, f1, BLK);
}
static void nav_label(float sx, float sy, const NvuNavaid &v, int type, float sc, bool with_freq) {
  if (type == NAV_VOR && v.name[0]) { vor_box(sx, sy, v, sc); return; }
  char lab[48];
  double fr = with_freq ? v.freq : 0;
  if (fr > 0) {
    if (type == NAV_NDB) snprintf(lab, sizeof lab, "%s %d", v.id, (int)std::floor(fr));
    else if (type == NAV_RSBN) snprintf(lab, sizeof lab, "%s Канал:%d", v.id, (int)std::floor(fr));   // xp154 "\n": one line
    else snprintf(lab, sizeof lab, "%s %.2f", v.id, fr / 100);
  } else snprintf(lab, sizeof lab, "%s", v.id);
  bool mc = type == NAV_VOR;
  float fs = 62 * sc, mfs = 24;
  float lw = g::text_w(font, lab, fs), lh = fs;
  if (mc) { lw = fmaxf(lw, g::text_w(morse, v.id, mfs)); lh += mfs + 4; }
  float lx = sx + (type == NAV_VOR ? VOR_RING + 20 : 60);
  g::Col c = BLK;
  bool moved;
  float ly = find_pos(lx, sy - 10, lw + 10, lh + 10, &moved);
  if (moved) {
    if (type == NAV_VOR || type == NAV_NDB || type == NAV_FIX) c = nav_col(type);
    leader(sx, sy, lx - 10, ly - 10, c);
  }
  g::frame(lx - 10, ly - 10, lw + 20, lh + 10, c);
  g::rect(lx - 10, ly - 10, lw + 20, lh + 10, C(1, 1, 1, 0.7f));
  T(lx, ly + (mc ? mfs + 4 : 0), lab, fs, C(0, 0, 0, 0.9f));
  if (mc) { char sp[24]; spaced(v.id, sp, sizeof sp); g::text(morse, lx, ly, sp, mfs, C(0.3f, 0.3f, 0.5f, 0.8f)); }
}

// ---------------------------------------------------------------- clusters (callout minimaps)
static const float CL_TH_SQ = 18 * 18, CO_PAD = 20, CO_MIN = 60, CO_MAX = 480, CO_LEAD = 150, CO_SYM = 1.8f, CO_FONT = 20;
static Rc corects[16]; static int nco;
static int uf_p[40];
static int uf_find(int x) { while (uf_p[x] != x) { uf_p[x] = uf_p[uf_p[x]]; x = uf_p[x]; } return x; }

static void mini_sym(float x, float y, int t) {
  float s = CO_SYM;
  if (t == NAV_VOR) {
    float r = 10 * s;
    for (int i = 0; i < 6; i++) { float a1 = rad(i * 60 + 30), a2 = rad((i + 1) * 60 + 30); g::line(x + r * cosf(a1), y + r * sinf(a1), x + r * cosf(a2), y + r * sinf(a2), COL_VOR, 2 * GS); }
    g::circle(x, y, 3, true, COL_VOR);
  } else if (t == NAV_NDB) { g::circle(x, y, 8 * s, false, COL_NDB, 2 * GS); g::circle(x, y, 3, true, COL_NDB); }
  else if (t == NAV_APT) { float r = 12 * s; g::line(x - r, y, x + r, y, COL_APT, 3); g::line(x, y - r * 0.5f, x, y + r * 0.5f, COL_APT, 2); }
  else if (t == NAV_RSBN) { tri_sym(x, y, 10 * s, COL_RSBN, 2 * GS); g::circle(x, y, 3, true, COL_RSBN); }
  else if (t == NAV_FIX) tri_sym(x, y, 6 * s, COL_FIX, 2 * GS);
}
static void mini_label(float x, float y, const NvuNavaid &v) {
  char lab[48]; bool mc = false;
  if (v.type == NAV_NDB && v.freq > 0) snprintf(lab, sizeof lab, "%s %d", v.id, (int)std::floor(v.freq));
  else if (v.type == NAV_VOR && v.freq > 0) { snprintf(lab, sizeof lab, "%s %.2f", v.id, v.freq / 100); mc = true; }
  else if (v.type == NAV_RSBN && v.freq > 0) snprintf(lab, sizeof lab, "%s кн:%d", v.id, (int)std::floor(v.freq));
  else snprintf(lab, sizeof lab, "%s", v.id);
  float fs = CO_FONT, mfs = fs - 4, lx = x + 12 * GS, ly = y - fs / 2 * GS;
  float w = g::text_w(font, lab, fs), th = fs + 2;
  if (mc) { w = fmaxf(w, g::text_w(font, v.id, mfs)); th += mfs + 2; }
  g::rect(lx - 2, ly - 1, w + 4, th, C(1, 1, 1, 0.8f));
  T(lx, mc ? ly + mfs + 2 : ly, lab, fs, nav_col(v.type));
  if (mc) { char sp[24]; spaced(v.id, sp, sizeof sp); g::text(morse, lx, ly, sp, mfs, C(0.3f, 0.3f, 0.5f, 0.7f)); }
}
static void cluster(const NvuNavaid *const *nv, const int *idx, int n, float y0) {
  // calculateClusterCenter
  float sS = 0, sZ = 0, mnS = 1e9f, mxS = -1e9f, mnZ = 1e9f, mxZ = -1e9f;
  for (int i = 0; i < n; i++) {
    const NvuNavaid &v = *nv[idx[i]];
    sS += v.s; sZ += v.z; mnS = fminf(mnS, v.s); mxS = fmaxf(mxS, v.s); mnZ = fminf(mnZ, v.z); mxZ = fmaxf(mxZ, v.z);
  }
  float cS = sS / n, cZ = sZ / n;
  float sx = CX + cZ * SK, sy = y0 + cS * SK;
  // calculateCalloutSize
  float cw = fmaxf(mxZ - mnZ + 2, 10), ch = fmaxf(mxS - mnS + 2, 10), av = CO_MAX - CO_PAD * 2;
  float zoom = fminf(av / (cw * SK), av / (ch * SK));
  zoom = fmaxf(3.f, fminf(zoom, 12.f));
  float W = fminf(fmaxf(CO_MIN, cw * SK * zoom + CO_PAD * 2), CO_MAX), H = fminf(fmaxf(CO_MIN, ch * SK * zoom + CO_PAD * 2), CO_MAX);
  // placeCalloutBox
  bool pr = cZ < 0;
  float px[2] = {pr ? sx + CO_LEAD : sx - W - CO_LEAD, pr ? sx - W - CO_LEAD : sx + CO_LEAD};
  bool side_r[2] = {pr, !pr};
  float vo[5] = {0, H + 20, -H - 20, H * 2 + 40, -H * 2 - 40};
  float bx = 0, by = 0; bool right = pr, placed = false;
  for (int p = 0; p < 2 && !placed; p++)
    for (int k = 0; k < 5 && !placed; k++) {
      float tx = fmaxf(10, fminf(px[p], MAP_W - W - 10)), ty = fmaxf(10, sy - H / 2 + vo[k]);
      bool hit = tx < CX + 40 && tx + W > CX - 40;
      for (int i = 0; i < nco && !hit; i++) hit = !(tx + W < corects[i].x1 || corects[i].x2 < tx || ty + H < corects[i].y1 || corects[i].y2 < ty);
      if (!hit) { bx = tx; by = ty; right = side_r[p]; placed = true; }
    }
  if (!placed) { bx = fmaxf(10, fminf(px[0], MAP_W - W - 10)); by = sy - H / 2; right = pr; }
  if (nco < 16) corects[nco++] = {bx, by, bx + W, by + H};
  if (!vis(fminf(by, sy) - 100, fmaxf(by + H, sy) + 100)) return;
  // drawClusterDots / drawClusterIndicator / drawCalloutLeader
  for (int i = 0; i < n; i++) g::circle(CX + nv[idx[i]]->z * SK, y0 + nv[idx[i]]->s * SK, 5, true, C(0.4f, 0.1f, 0.1f, 1));
  g::circle(sx, sy, 20 * GS, false, C(0.2f, 0.2f, 0.5f, 1), 3 * GS);
  g::circle(sx, sy, 20 * GS - 4, true, C(0.95f, 0.95f, 1, 0.2f));
  float ccx = right ? bx : bx + W, ccy = by + H / 2, mx = (sx + ccx) / 2;
  g::Col lc = C(0.3f, 0.3f, 0.5f, 0.8f);
  g::line(sx, sy, mx, ccy, lc, 2 * GS);
  g::line(mx, ccy, ccx, ccy, lc, 2 * GS);
  // drawCalloutBox
  float sc = SK * zoom, cx0 = bx + CO_PAD, cy0 = by + CO_PAD, cwp = W - CO_PAD * 2, chp = H - CO_PAD * 2;
  float ctx = cx0 + cwp / 2, cty = cy0 + chp / 2;
  g::rect(bx, by, W, H, C(0.98f, 0.97f, 0.95f, 0.98f));
  g::frame(bx, by, W, H, C(0.3f, 0.3f, 0.4f, 1), 2 * GS);
  g::Col rc = C(0.4f, 0.4f, 0.4f, 1);
  g::line(cx0, cy0, cx0, cy0 + chp, rc, 3);
  int km = 0;
  for (float ty = cy0; ty <= cy0 + chp; ty += sc, km++) {
    g::line(cx0, ty, cx0 + 8 * GS, ty, rc, 3);
    if (km > 0 && km % 5 == 0 && ty + 10 < cy0 + chp) { char b[16]; snprintf(b, sizeof b, "%dкм", km); T(cx0 + 8 * GS + 2, ty - 6, b, 22, rc); }
  }
  char zt[32]; snprintf(zt, sizeof zt, "Степень x%.1f", zoom);
  T(bx + W - 8, by + 5, zt, 14 * GS, C(0.5f, 0.5f, 0.5f, 1), g::RIGHT);
  for (int i = 0; i < n; i++) {
    const NvuNavaid &v = *nv[idx[i]];
    float x = fmaxf(cx0 + 15, fminf(ctx + (v.z - cZ) * sc, cx0 + cwp - 15)), y = fmaxf(cy0 + 15, fminf(cty + (v.s - cS) * sc, cy0 + chp - 15));
    mini_sym(x, y, v.type);
    mini_label(x, y, v);
  }
  g::frame(bx + 2, by + 2, W - 4, H - 4, C(0.6f, 0.6f, 0.7f, 0.3f), 1 * GS);
}

static void single(const NvuNavaid &v, float y0, float dtk) {
  float x = CX + v.z * SK, y = y0 + v.s * SK;
  switch (v.type) {
    case NAV_VOR: vor_sym(x, y, v.hasDME, dtk, SYM); nav_label(x, y, v, v.type, 1, true); break;
    case NAV_NDB: ndb_sym(x, y, SYM); nav_label(x, y, v, v.type, 1, true); break;
    case NAV_APT: apt_sym(x, y, SYM); nav_label(x, y, v, v.type, 1, true); break;
    case NAV_RSBN: rsbn_sym(x, y, SYM); rsbn_label(x, y, v); break;
    case NAV_FIX: fix_sym(x, y, SYM); nav_label(x, y, v, v.type, 1, false); break;
  }
}

// drawLegNavaids
static void leg_navaids(const NvuScreen &M, int li, float y0, const NvuLeg &leg) {
  const avx::NvuLegCache &lc = M.leg_cache[li];
  if (!lc.valid) return;
  nl = 0; nco = 0;
  const NvuNavaid *vn[40]; int n = 0;
  for (int i = 0; i < lc.n && n < 40; i++) {
    const NvuNavaid &v = lc.nav[i];
    bool known = v.type == NAV_VOR || v.type == NAV_NDB || v.type == NAV_APT || v.type == NAV_RSBN || v.type == NAV_FIX;
    if (v.s >= -20 && v.s <= leg.S + 20 && known) vn[n++] = &v;
  }
  for (int i = 0; i < n; i++) uf_p[i] = i;
  if (n >= 2)
    for (int i = 0; i < n; i++)
      for (int j = i + 1; j < n; j++) {
        int a = uf_find(i), b = uf_find(j);
        if (a == b) continue;
        double ds = vn[i]->s - vn[j]->s, dz = vn[i]->z - vn[j]->z;
        if (ds * ds + dz * dz <= CL_TH_SQ) uf_p[b] = a;
      }
  int cnt[40] = {0};
  for (int i = 0; i < n; i++) cnt[uf_find(i)]++;
  for (int i = 0; i < n; i++)   // singles (groups < MIN_CLUSTER_SIZE 3)
    if (cnt[uf_find(i)] < 3) single(*vn[i], y0, (float)leg.DTK);   // all of them: the label slots stack as in xp154
  for (int r = 0; r < n; r++) {
    if (uf_find(r) != r || cnt[r] < 3) continue;
    int idx[40], k = 0;
    for (int i = 0; i < n; i++) if (uf_find(i) == r) idx[k++] = i;
    cluster(vn, idx, k, y0);
  }
}

// ---------------------------------------------------------------- map sections
static void title(const NvuScreen &M, float yo) {
  g::line(0, 0, MAP_W, 0, BLK, 15);
  g::line(0, yo - GAP / 3, MAP_W, yo - GAP / 3, BLK, 15);
  T(200 * GS, 200 * GS, "Н А Ч А Л О  К А Р Т Ы", 72 * GS, BLK);
  T(20 * GS, 600 * GS, "Маршрутная карта. Масштаб 1:2000000", 52 * GS, BLK);
  if (M.plan_name[0]) T(20 * GS, 530 * GS, M.plan_name, 60 * GS, BLK);
  if (M.plan_short[0]) T(50 * GS, 480 * GS, M.plan_short, 42 * GS, BLK);
  if (M.plan_long[0]) T(50 * GS, 430 * GS, M.plan_long, 32 * GS, BLK);
}

static void leg_labels(const NvuScreen &M, float x, float ys, float ye, int i, const NvuLeg &leg) {
  char b[64], c[32];
  if (leg.name[0]) {
    const char *d = strchr(leg.name, '-');
    if (d && d > leg.name && d[1] && d[1] != '-') {
      char a[32], e[32];
      int la = (int)(d - leg.name); if (la > 31) la = 31;
      memcpy(a, leg.name, la); a[la] = 0;
      const char *d2 = strchr(d + 1, '-');
      int le = d2 ? (int)(d2 - d - 1) : (int)strlen(d + 1); if (le > 31) le = 31;
      memcpy(e, d + 1, le); e[le] = 0;
      T(x + 60 * GS, ys + 20 * GS, a, 48 * GS, BLK);
      T(x + 60 * GS, ye - 60 * GS, e, 48 * GS, BLK);
    } else T(x - 300 * GS, ys + 370 * GS, leg.name, 54 * GS, BLK);
  }
  if (i + 1 < M.n_legs) {
    double dtk = M.legs[i + 1].DTK;
    int dg = (int)std::floor(dtk), mn = (int)std::floor((dtk - dg) * 60 + 0.5);
    snprintf(b, sizeof b, "ЗПУ %s", num(dtk, c, sizeof c)); T(x + 60 * GS, ye + 20 * GS, b, 54 * GS, BLK);
    snprintf(b, sizeof b, "%03d°%02d'", dg, mn); T(x + 160 * GS, ye + 60 * GS, b, 40 * GS, C(0.4f, 0.4f, 0.2f, 1));
  }
  snprintf(b, sizeof b, "%d", i + 1); T(x + 20 * GS, ys + 20 * GS, b, 54 * GS, BLK);
  snprintf(b, sizeof b, "%d", i + 2); T(x + 20 * GS, ye - 60 * GS, b, 54 * GS, BLK);
  double dtk = leg.DTK;
  int dg = (int)std::floor(dtk), mn = (int)std::floor((dtk - dg) * 60 + 0.5);
  g::frame(x - 320, ys + 40, 300, 280, BLK, 5);
  g::rect(x - 320, ys + 40, 300, 280, C(0, 0, 0, 0.3f));
  snprintf(b, sizeof b, "ЗПУ = %s", num(dtk, c, sizeof c)); T(x - 300, ys + 100, b, 54, BLK);
  snprintf(b, sizeof b, "%03d°%02d'", dg, mn); T(x - 160, ys + 50, b, 40, C(0.4f, 0.4f, 0.2f, 1));
  snprintf(b, sizeof b, "S = %s", num(leg.S > 0 ? -leg.S : leg.S, c, sizeof c)); T(x - 300, ys + 160, b, 54, BLK);
  snprintf(b, sizeof b, "Z = %s", num(leg.Z, c, sizeof c)); T(x - 300, ys + 220, b, 54, BLK);
}

static void leg_markers(const NvuScreen &M, float ye, const NvuLeg &leg) {
  for (int k = 0; k < M.n_marks; k++) { float v = (float)M.marks[k]; if (v > wlo - 10 && v < whi + 10) g::line(0, v, MAP_W, v, BLK, 2); }
  double lim = leg.S + 100;
  char b[24];
  for (int i = 0; i <= lim; i += 10) { float y = ye - i * SK; if (y > wlo - 10 && y < whi + 10) g::line(0, y, 20 * GS, y, BLK, 5 * GS); }
  for (int i = 0; i <= lim; i += 100) {
    float y = ye - i * SK;
    if (y < wlo - 150 || y > whi + 150) continue;
    g::line(0, y, 140 * GS, y, BLK, 5 * GS);
    snprintf(b, sizeof b, "%d", i); T(145 * GS, y - 20, b, 60 * GS, BLK);
  }
  g::Col nc = C(0.3f, 0, 0, 1);
  for (int i = 0; i <= lim; i += 5) { float y = ye - i * 1.852f * SK; if (y > wlo - 10 && y < whi + 10) g::line(MAP_W - 20 * GS, y, MAP_W, y, nc, 5 * GS); }
  for (int i = 0; i <= lim; i += 50) {
    float y = ye - i * 1.852f * SK;
    if (y < wlo - 150 || y > whi + 150) continue;
    g::line(MAP_W - 52 * GS, y, MAP_W, y, nc, 5 * GS);
    snprintf(b, sizeof b, "%d NM", i); T(MAP_W - 72 * GS, y - 20, b, 42 * GS, nc, g::RIGHT);
  }
}

static void compass_rose(float cx, float cy, float r, float trk) {
  g::Col rc = C(0.3f, 0.3f, 0.4f, 0.8f), tc = C(0.6f, 0.1f, 0.1f, 1);
  g::circle(cx, cy, r, false, rc, 2 * GS);
  static const char *CARD[4] = {"С", "В", "Ю", "З"};
  float lr = r + 30 * GS;
  for (int k = 0; k < 4; k++) {
    float a = rad(90 - k * 90.f);
    g::line(cx + (r - 25 * GS) * cosf(a), cy + (r - 25 * GS) * sinf(a), cx + r * cosf(a), cy + r * sinf(a), rc, 3 * GS);
    T(cx + lr * cosf(a) - 10, cy + lr * sinf(a) - 15, CARD[k], 36 * GS, rc, g::CENTER);
  }
  for (int d = 0; d <= 330; d += 30) if (d % 90) {
    float a = rad(90.f - d);
    g::line(cx + (r - 15 * GS) * cosf(a), cy + (r - 15 * GS) * sinf(a), cx + r * cosf(a), cy + r * sinf(a), rc, 2 * GS);
  }
  g::Col hc = C(rc.r, rc.g, rc.b, 0.5f);
  for (int d = 0; d <= 350; d += 10) if (d % 30) {
    float a = rad(90.f - d);
    g::line(cx + (r - 8 * GS) * cosf(a), cy + (r - 8 * GS) * sinf(a), cx + r * cosf(a), cy + r * sinf(a), hc, 1 * GS);
  }
  float ta = rad(90 - trk), al = r * 0.75f, tx = cx + al * cosf(ta), ty = cy + al * sinf(ta), hs = 25 * GS;
  g::line(cx, cy, tx, ty, tc, 2 * GS);
  g::line(tx, ty, tx + hs * cosf(ta + rad(150)), ty + hs * sinf(ta + rad(150)), tc, 2 * GS);
  g::line(tx, ty, tx + hs * cosf(ta - rad(150)), ty + hs * sinf(ta - rad(150)), tc, 2 * GS);
  char b[16]; snprintf(b, sizeof b, "%d°", (int)std::floor(trk));
  T(cx + (al + 40 * GS) * cosf(ta), cy + (al + 40 * GS) * sinf(ta) - 10, b, 28 * GS, tc, g::CENTER);
}

static void airport_chart(const NvuAirportChart &a, float yc, bool dep, float trk) {
  float yt = yc + CHART_H / 2, yb = yc - CHART_H / 2;
  if (!vis(yb, yt)) return;
  float tbh = 180 * GS;
  g::rect(0, yb, MAP_W, tbh, C(0.92f, 0.90f, 0.85f, 1));
  g::line(0, yb, MAP_W, yb, BLK, 4 * GS);
  g::line(0, yb + tbh, MAP_W, yb + tbh, BLK, 4 * GS);
  float ty = yb + tbh - 50 * GS;
  T(CX, ty, dep ? "А Э Р О П О Р Т   В Ы Л Е Т А" : "А Э Р О П О Р Т   П Р И Л Ё Т А", 48 * GS, BLK, g::CENTER);
  char b[96];
  snprintf(b, sizeof b, "%s (%s)", a.name, a.icao[0] ? a.icao : "????"); T(CX, ty - 55 * GS, b, 40 * GS, C(0.2f, 0.2f, 0.2f, 1), g::CENTER);
  char c[32]; snprintf(b, sizeof b, "Высота: %s м", num(a.elevation_m, c, sizeof c)); T(CX, ty - 100 * GS, b, 32 * GS, C(0.4f, 0.4f, 0.4f, 1), g::CENTER);
  float cy = yb + tbh + (yt - yb - tbh) / 2;
  compass_rose(CX, cy, 200 * GS, trk);
  float ar = 40 * GS;
  g::line(CX - ar, cy, CX + ar, cy, COL_APT, 6 * GS);
  g::line(CX, cy - ar * 0.7f, CX, cy + ar * 0.7f, COL_APT, 4 * GS);
  g::circle(CX, cy, ar + 10, false, COL_APT, 2 * GS);
  nl = 0;
  float mg = 150 * GS;
  for (int i = 0; i < a.n; i++) {
    const NvuNavaid &v = a.nav[i];
    float br = rad(90 - (float)v.z), d = (float)v.s * 1.852f * ALT_SCALE;
    float nx = fmaxf(mg, fminf(CX + d * cosf(br), MAP_W - mg)), ny = fmaxf(yb + tbh + mg, fminf(cy + d * sinf(br), yt - mg));
    if (v.type == NAV_VOR) { vor_sym(nx, ny, v.hasDME, 0, APT_SYM); nav_label(nx, ny, v, v.type, 0.3f, true); }
    else if (v.type == NAV_NDB) { ndb_sym(nx, ny, APT_SYM); nav_label(nx, ny, v, v.type, 0.3f, true); }
    else if (v.type == NAV_RSBN) { rsbn_sym(nx, ny, APT_SYM); rsbn_label(nx, ny, v); }
  }
  float sx = 120 * GS, sy = yb + tbh + 50 * GS, sl = 10 * ALT_SCALE;
  g::line(sx, sy, sx + sl, sy, BLK, 4 * GS);
  g::line(sx, sy - 15, sx, sy + 15, BLK, 4 * GS);
  g::line(sx + sl, sy - 15, sx + sl, sy + 15, BLK, 4 * GS);
  T(sx + sl / 2, sy + 25 * GS, "10 км", 28 * GS, BLK, g::CENTER);
  T(MAP_W - 80 * GS, sy, "М 1:500000", 28 * GS, C(0.4f, 0.4f, 0.4f, 1), g::RIGHT);
  g::line(0, yt, MAP_W, yt, BLK, 8 * GS);
}

static void transition(float y0, float y1, float x0, float x1) {   // dashed, x from x0 at y0 to x1 at y1
  if (!vis(y0, y1) || y1 <= y0) return;
  g::Col tc = C(0.5f, 0.1f, 0.1f, 0.8f);
  float dl = 30 * GS, gl = 15 * GS;
  for (float y = y0; y < y1; y += dl + gl) {
    float se = fminf(y + dl, y1);
    g::line(x0 + (x1 - x0) * ((y - y0) / (y1 - y0)), y, x0 + (x1 - x0) * ((se - y0) / (y1 - y0)), se, tc, 4 * GS);
  }
}

static void draw_map(const NvuScreen &M) {
  int n = M.n_legs;
  float map_h = 30000 * GS;
  float yo = 400 * SK;
  // background (drawMapBackground covers 0..PA3_MAP_HEIGHT; the height grows by 4096 with long plans)
  float ytot = yo + (M.dep.valid ? CHART_H + GAP / 2 : 0);
  for (int i = 0; i < n; i++) { ytot += (float)M.legs[i].S * SK + GAP; while (ytot > map_h) map_h += 4096; }
  float b0 = fmaxf(0, wlo), b1 = fminf(map_h, whi);
  if (b1 > b0) g::rect(0, b0, MAP_W, b1 - b0, C(0.92f, 0.90f, 0.85f, 0.96f));
  if (n <= 0) return;
  g::Col tc = C(0.5f, 0.1f, 0.1f, 0.8f);
  if (M.dep.valid) {
    nl = 0;
    airport_chart(M.dep, yo + CHART_H / 2 - 610, true, (float)M.legs[0].DTK);
    yo += CHART_H + GAP / 2;
    float lx = CX + (float)M.legs[0].Z * SK, y0 = yo - GAP / 4, y1 = yo + GAP / 2;
    transition(y0, y1, CX, lx);
    if (vis((y0 + y1) / 2 - 100, (y0 + y1) / 2 + 100)) {
      char b[24]; snprintf(b, sizeof b, "ЗПУ %d°", (int)std::floor(M.legs[0].DTK));
      T((CX + lx) / 2 + 60 * GS, (y0 + y1) / 2 - 15, b, 32 * GS, tc);
    }
  }
  if (vis(-100, yo + 1400 * GS)) title(M, yo);
  float last_end = 0, pdx = 0, pdy = 0;
  for (int li = 0; li < n; li++) {
    const NvuLeg &leg = M.legs[li];
    float x = CX + (float)leg.Z * SK, ys = yo, ye = ys + (float)leg.S * SK;
    // drawLegCourseArrows geometry (state carried leg to leg)
    float rel = 0;
    if (li + 1 < n) { rel = (float)((90 - leg.DTK) - (90 - M.legs[li + 1].DTK)); while (rel > 180) rel -= 360; while (rel < -180) rel += 360; }
    rel -= 90;
    float len = GAP / 2.8f, dx = cosf(rad(rel)) * len, dy = sinf(rad(rel)) * len;
    if (vis(ys - GAP, ye + GAP)) {
      g::line(0, ys - GAP / 1.5f, MAP_W, ys - GAP / 1.5f, BLK, 15);
      g::line(0, ye + GAP / 1.5f, MAP_W, ye + GAP / 1.5f, BLK, 15);
      bool clipped = li != n - 1;
      if (clipped) {
        float c0 = fmaxf(ys - GAP / 3, wlo), c1 = fminf(ys - GAP / 3 + (float)leg.S * SK + GAP / 1.5f, whi);
        g::clip(0, c0, MAP_W, fmaxf(0, c1 - c0));
      }
      g::line(x, ys, x, ye, C(0.6f, 0, 0, 1), 4 * GS);
      g::circle(x, ys, 6 * GS, true, BLK);
      g::circle(x, ye, 6 * GS, true, BLK);
      g::circle(x, ye, 12 * GS, false, BLK, 4 * GS);
      leg_labels(M, x, ys, ye, li, leg);
      leg_markers(M, ye, leg);
      leg_navaids(M, li, ys, leg);
      if (li + 1 < n) g::line(x, ye, x + dx, ye - dy, BLK, 4);
      if (li > 0) g::line(x, ys, x + pdx, ys + pdy, BLK, 4);
      if (clipped) g::clip(0, wlo, MAP_W, whi - wlo);
    }
    pdx = dx; pdy = dy;
    yo = ye + GAP;
    last_end = ye;
  }
  if (M.arr.valid) {
    const NvuLeg &ll = M.legs[n - 1];
    transition(last_end, yo + GAP / 4, CX + (float)ll.Z * SK, CX);
    nl = 0;
    airport_chart(M.arr, yo + CHART_H / 2, false, fmodf((float)ll.DTK + 180, 360));
    yo += CHART_H;
  }
  // drawMapEnding
  float e = yo + 400 * SK;
  if (vis(e, e + 800)) {
    g::line(0, e + 800, MAP_W, e + 800, BLK, 15);
    T(MAP_W / 2, e + 400, "К О Н Е Ц  К А Р Т Ы", 72 * GS, BLK, g::CENTER);
  }
}

// ---------------------------------------------------------------- flight plan editor window (1000 x 350, y up)
static const float EW = 1000, EH = 350;
static void ed_button(float x, float y, float w, float h, const char *t, g::Col c) {
  g::rect(x, y, w, h, c);
  g::frame(x, y, w, h, g::WHITE);
  g::text(font, x + w / 2, y + h / 2 - 4, t, 12, g::WHITE, g::CENTER);
}
static void ed_field(float x, float y, float w, float h, const char *lab, const char *val, g::Col c) {
  g::rect(x, y, w, h, c);
  float tx = 3;
  if (lab[0]) {
    g::text(font, x + 3, y + h / 2 - 4, lab, 16, g::WHITE);
    float sep = 3 + g::text_w(font, lab, 16) + 6;
    g::rect(x + sep, y, 1, h, g::WHITE);
    tx = sep + 3;
  }
  g::frame(x, y, w, h, g::WHITE);
  g::text(font, x + tx, y + h / 2 - 4, val, 16, g::WHITE);
}
static void editor(const NvuScreen &M) {
  g::rect(0, 0, EW, EH, C(0, 0, 0, 0.7f));
  g::frame(5, 35, EW - 10, EH - 30 - 35, g::WHITE);
  g::line(EW / 1.5f, 35, EW / 1.5f, EH - 30, g::WHITE);
  // window header (decoration): popout / close glyphs + title
  g::text(font, EW / 2, EH - 16, "PA-3 Flight Plan Editor", 16, g::WHITE, g::CENTER);
  g::frame(EW - 20, EH - 24, 20, 20, g::WHITE); g::frame(5, EH - 24, 20, 20, g::WHITE);
  g::line(9, EH - 20, 21, EH - 8, g::WHITE, 2); g::line(9, EH - 8, 21, EH - 20, g::WHITE, 2);
  ed_button(5, 5, 50, 25, "Add Leg", C(0, 0.6f, 0, 1));
  ed_button(60, 5, 70, 25, "Remove Leg", C(0.8f, 0, 0, 1));
  ed_button(135, 5, 70, 25, "Save", C(0.2f, 0.6f, 0.8f, 1));
  ed_button(210, 5, 70, 25, "Load", C(0.2f, 0.6f, 0.8f, 1));
  g::Col fc = C(0.4f, 0.4f, 0.2f, 1);
  ed_field(285, 5, 300, 25, "NAME", "", fc);
  float rx = EW / 1.5f + 10;
  ed_field(rx, EH - 65, 300, 25, "FPLN Name", M.plan_name, fc);
  ed_field(rx, EH - 95, 300, 25, "Short Desc", M.plan_short, fc);
  ed_field(rx, EH - 125, 300, 25, "Desc", M.plan_long, fc);
  static const char *NOTE[5] = {"Note: you can't enter cyrillic characters,", "it's a sim's limitation.",
                                "You can edit the flightplan file directly though.", "They are in pa3/gen_plans",
                                "The default flightplan name is fpln.json"};
  for (int i = 0; i < 5; i++) g::text(font, rx, EH - 155 - i * 18, NOTE[i], 16, g::WHITE);
  char b[32], c[32];
  for (int i = 0; i < M.n_legs && i < 10; i++) {
    const NvuLeg &l = M.legs[i];
    float y = 290 - 28 * i + 2, x0 = 5;
    ed_field(x0 + 6, y, 170, 17, "NAME", l.name, C(0.1f, 0.2f, 0.4f, 1));
    ed_field(x0 + 186, y, 75, 17, "S", num(l.S, c, sizeof c), C(0.1f, 0.5f, 0.2f, 1));
    ed_field(x0 + 271, y, 70, 17, "Z", num(l.Z, c, sizeof c), C(0.2f, 0.4f, 0.2f, 1));
    ed_field(x0 + 351, y, 80, 17, "DTK", num(l.DTK, c, sizeof c), fc);
    int dg = (int)std::floor(l.DTK);
    snprintf(b, sizeof b, "ЗПУ = %03d° %02d'", dg, (int)((l.DTK - dg) * 60));
    g::text(font, x0 + 441, y, b, 24, fc);
  }
}

static void init() {
  font = g::font("uns_fms/DejaVuSansMono-Bold.ttf");
  morse = g::font("t154_morse.ttf");
  k70.bind("sim/custom/b2/kontur_70th");
  pa_off.bind("sim/custom/b2/kontur_pa_off");
  scroll.bind("tu154b2/custom/nvu/pa3/scroll");
}

static void draw() {
  if (k70.v() != 0 || pa_off.v() != 0) return;
  const NvuScreen &M = avx::nvu_screen();
  float sp = (float)scroll.v();
  wlo = sp - SZ / 2; whi = sp + SZ / 2;
  g::save();
  g::translate(PX, PY + SZ / 2 - sp);
  g::clip(0, wlo, MAP_W, SZ);
  draw_map(M);
  g::unclip();
  g::restore();
  if (M.editor_visible) {
    g::save();
    g::translate(PX + 24, PY + SZ - 24 - EH * 2);
    g::scale(2, 2);
    editor(M);
    g::restore();
  }
}

T154_SCREEN(nvu_pa3, scr::PANEL, 142, init, draw)

}  // namespace scr_nvu_pa3

namespace scr {
// editor window px (1000 x 350, y up): Add Leg / Remove Leg (fpln_editor.lua); true = handled
bool nvu_editor_click(float x, float y) {
  if (!avx::nvu_screen().editor_visible || y < 5 || y > 30) return false;
  if (x >= 5 && x <= 55) { avx::nvu_plan_add_leg(); return true; }
  if (x >= 60 && x <= 130) { avx::nvu_plan_remove_leg(); return true; }
  return false;
}
}  // namespace scr
}  // namespace t154
