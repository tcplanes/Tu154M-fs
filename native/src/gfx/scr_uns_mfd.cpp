// Tu-154M native GFX: Universal MFD-640 (xp154 main_panel/uns1/uns_mfd.lua draw part: draw_mfd, page_map / page_plan /
// page_fpl / page_test / page_boot, MENU + DATA FIELDS menus, compass, route, holds, TOD, navaids, traffic, terrain cells,
// data inset, annunciations; uns1.lua draw_inner MFD part + LCD / glass).
// State: keys / power / boot / menu = clicks::mfd_state(); map data = avx::mfd_screen(); the FMS model (FPL / LN / VN /
// POS / PERF) of the MFD source FMS through avx::uns (read only, FmsWith). Panel texture X 0..768, Y 2056..2632, show_gns 4.
// Not drawn (no source in the native build): Terrain Radar plugin prediction / band / banner (TRP), the overfly direct-to
// turn simulation (overfly_path: the direct-to path is drawn from the DTO arc as stored by LNAV), TERR FAIL (probe hit
// counts are not exposed: TERR is shown).
#include "screens.h"
#include "widgets.h"
#include "../sys/avx/avx_screens.h"
#include "../sys/avx/uns_pg.h"
#include "../sys/clicks/clicks_state.h"
#include "mapview.h"
#include <cmath>
#include <cstdio>
#include <cstring>

namespace t154 {
namespace scr_uns_mfd {

using namespace avx::uns;
using avx::MfdScreen;
static const float MW = 768, MH = 576;
static const float OX = 0, OY = 2056;   // panel position of the MFD picture
static int MF, PAT[8], PRUN[8];
static g::Ref show_gns, m_brt, m_rng, m_arc, m_wx, m_terr, m_traf, m_wxi, m_xpwx, m_tcas_mode, m_tcas_pwr, m_elev, d_phi;

static void init() {
  MF = g::font("fonts/MS33558C.ttf", g::ASSETS);   // MS33558C.otf as TTF (SDK stb_truetype has no CFF)
  static const int ks[6] = {1, 2, 3, 4, 5, 7};
  char p[64];
  for (int k : ks) {
    std::snprintf(p, sizeof p, "main_panel/uns1/taws_b%d.png", k); PAT[k] = g::image(p);
    std::snprintf(p, sizeof p, "main_panel/uns1/taws_b%d_run.png", k); PRUN[k] = g::image(p);
  }
  show_gns.bind("tu154b2/custom/anim/show_gns");
  m_brt.bind("tu154b2/custom/mfd/brt");
  m_rng.bind("tu154b2/custom/mfd/range");
  m_arc.bind("tu154b2/custom/mfd/arc");
  m_wx.bind("tu154b2/custom/mfd/wx");
  m_terr.bind("tu154b2/custom/mfd/terr");
  m_traf.bind("tu154b2/custom/mfd/traf");
  m_wxi.bind("tu154b2/custom/mfd/wx_inst");
  m_xpwx.bind("sim/cockpit2/EFIS/EFIS_weather_mode");
  m_tcas_mode.bind("tu154b2/custom/tcas/mode_set");
  m_tcas_pwr.bind("tu154b2/custom/switchers/ovhd/tra_67_on");
  m_elev.bind("sim/flightmodel/position/elevation");
}

// ---- colours -------------------------------------------------------------------------------------------------------
struct C3 { float r, g, b; };
static const C3 CW_ = {0.94f, 0.94f, 0.94f}, CC_ = {0.30f, 0.85f, 1.0f}, CM_ = {1.0f, 0.30f, 1.0f}, CG_ = {0.25f, 1.0f, 0.35f},
                CY_ = {1.0f, 0.85f, 0.15f}, CA_ = {1.0f, 0.62f, 0.10f}, CR_ = {1.0f, 0.18f, 0.15f}, CD_ = {0.55f, 0.58f, 0.60f},
                UC_ = {0.35f, 0.85f, 1.0f}, XD_ = {0.55f, 0.07f, 0.07f}, BLK_ = {0, 0, 0};   // UC_ = uns COL.C (radar wpts)
static float B = 1;
static inline g::Col c(const C3 &k, float a = 1) { return g::rgba(k.r * B, k.g * B, k.b * B, a); }
static const g::Col BLACK = {0, 0, 0, 1};

// ---- map clip (MCLIP) and drawing helpers ----------------------------------------------------------------------------
static const float TERR_RING = 48, TERR_X0 = 106, TERR_Y0 = 67, TERR_RX = 768 - 106, MAP_YMIN = 58;
static struct { bool on; float x, y, r, ymin; } MC;
static bool map_floor(float y, float m = 0) { return MC.on && MC.ymin > 0 && y - m < MC.ymin; }
static bool in_map(float x, float y, float m = 0) {
  if (!MC.on) return true;
  float r = MC.r - m;
  return r > 0 && (x - MC.x) * (x - MC.x) + (y - MC.y) * (y - MC.y) <= r * r && !map_floor(y, m);
}
static float tw(const char *s, float size) { return (float)std::strlen(s) * size * 0.6f; }
static void txt(float x, float y, const char *s, float size, const C3 &col, int align = g::LEFT) {
  if (MC.on && (x - MC.x) * (x - MC.x) + (y + size * 0.3f - MC.y) * (y + size * 0.3f - MC.y) > MC.r * MC.r) return;
  if (map_floor(y)) return;
  g::text(MF, x, y, s, size, c(col), align);
}
static bool clip_circle(float &x1, float &y1, float &x2, float &y2) {
  float dx = x2 - x1, dy = y2 - y1, fx = x1 - MC.x, fy = y1 - MC.y, a = dx * dx + dy * dy, r2 = MC.r * MC.r;
  bool in1 = fx * fx + fy * fy <= r2, in2 = (x2 - MC.x) * (x2 - MC.x) + (y2 - MC.y) * (y2 - MC.y) <= r2;
  if (in1 && in2) return true;
  if (a < 1e-9f) return false;
  float b = 2 * (fx * dx + fy * dy), cc = fx * fx + fy * fy - r2, disc = b * b - 4 * a * cc;
  if (disc <= 0) return false;
  float sq = std::sqrt(disc), t1 = (-b - sq) / (2 * a), t2 = (-b + sq) / (2 * a);
  float s = std::fmax(0.f, t1), e = std::fmin(1.f, t2);
  if (s >= e) return false;
  float ox = x1, oy = y1;
  x1 = ox + dx * s; y1 = oy + dy * s; x2 = ox + dx * e; y2 = oy + dy * e;
  return true;
}
static bool clip_seg(float &x1, float &y1, float &x2, float &y2) {
  if (!clip_circle(x1, y1, x2, y2)) return false;
  float f = MC.ymin;
  if (f <= 0) return true;
  if (y1 < f && y2 < f) return false;
  if (y1 < f) { x1 = x1 + (x2 - x1) * (f - y1) / (y2 - y1); y1 = f; }
  else if (y2 < f) { x2 = x2 + (x1 - x2) * (f - y2) / (y1 - y2); y2 = f; }
  return true;
}
static void line(float x1, float y1, float x2, float y2, float w, const C3 &col) {
  if (MC.on && !clip_seg(x1, y1, x2, y2)) return;
  g::line(x1, y1, x2, y2, c(col), w);
}
static float RUNB[2 * 2400];
static void run_flush(int n, float w, g::Col cl) { if (n >= 4) g::polyline(RUNB, n / 2, cl, w); }
// polyline of n points (xy pairs) clipped to MCLIP, one polyline per contiguous visible run
static void wpoly(const float *pts, int n, float w, g::Col cl) {
  if (n < 2) return;
  if (!MC.on) { g::polyline(pts, n, cl, w); return; }
  int k = 0;
  for (int i = 0; i + 1 < n; i++) {
    float x1 = pts[2 * i], y1 = pts[2 * i + 1], x2 = pts[2 * i + 2], y2 = pts[2 * i + 3];
    if (clip_seg(x1, y1, x2, y2)) {
      if (k > 0 && RUNB[k - 2] == x1 && RUNB[k - 1] == y1 && k + 2 <= (int)(sizeof RUNB / sizeof RUNB[0])) { RUNB[k] = x2; RUNB[k + 1] = y2; k += 2; }
      else { run_flush(k, w, cl); RUNB[0] = x1; RUNB[1] = y1; RUNB[2] = x2; RUNB[3] = y2; k = 4; }
    } else if (k > 0) { run_flush(k, w, cl); k = 0; }
  }
  run_flush(k, w, cl);
}
static void box(float x, float y, float w, float h, const C3 &col, float lw = 1.5f) {
  line(x, y, x + w, y, lw, col); line(x + w, y, x + w, y + h, lw, col); line(x + w, y + h, x, y + h, lw, col); line(x, y + h, x, y, lw, col);
}

// label declutter
static float LBL[256][4]; static int nlbl;
static bool lbl_free(float x0, float y0, float x1, float y1) {
  if (x0 < 2 || x1 > MW - 2 || y0 < 2 || y1 > MH - 2) return false;
  for (int i = 0; i < nlbl; i++) if (x0 < LBL[i][2] && LBL[i][0] < x1 && y0 < LBL[i][3] && LBL[i][1] < y1) return false;
  if (nlbl < 256) { LBL[nlbl][0] = x0; LBL[nlbl][1] = y0; LBL[nlbl][2] = x1; LBL[nlbl][3] = y1; nlbl++; }
  return true;
}
static void rfmt(char *o, int n, double v) {
  if (v >= 10 || v == std::floor(v)) std::snprintf(o, n, "%d", (int)v); else std::snprintf(o, n, "%.1f", v);
}

// ---- projection (azimuthal equidistant around the map centre) --------------------------------------------------------
struct Proj { double lat0, lon0, s0, c0; float gx, gy, ppn; double ch, sh; bool rot; };
static Proj PJ;
static void proj_set(double lat0, double lon0, float gx, float gy, float ppn, double rot_rad, bool rot) {
  PJ.lat0 = lat0; PJ.lon0 = lon0; PJ.s0 = std::sin(lat0 * D2R); PJ.c0 = std::cos(lat0 * D2R);
  PJ.gx = gx; PJ.gy = gy; PJ.ppn = ppn; PJ.ch = std::cos(rot_rad); PJ.sh = std::sin(rot_rad); PJ.rot = rot;
}
static void aeqd_xy(double lat, double lon, double *ox, double *oy) {
  double p = lat * D2R, dl = norm180(lon - PJ.lon0) * D2R;
  double sp = std::sin(p), cp = std::cos(p), cdl = std::cos(dl);
  double cc = PJ.s0 * sp + PJ.c0 * cp * cdl;
  if (cc > 1) cc = 1; else if (cc < -1) cc = -1;
  double cang = std::acos(cc);
  double k = cang < 1e-9 ? R_NM : R_NM * cang / std::sin(cang);
  *ox = k * cp * std::sin(dl); *oy = k * (PJ.c0 * sp - PJ.s0 * cp * cdl);
}
static void proj(double lat, double lon, float &x, float &y) {
  double ax, ay;
  aeqd_xy(lat, lon, &ax, &ay);
  if (PJ.rot) { x = PJ.gx + (float)((ax * PJ.ch - ay * PJ.sh) * PJ.ppn); y = PJ.gy + (float)((ax * PJ.sh + ay * PJ.ch) * PJ.ppn); }
  else { x = PJ.gx + (float)(ax * PJ.ppn); y = PJ.gy + (float)(ay * PJ.ppn); }
}
// lat / lon list (n points) -> screen polyline along the great circles (GC_STEP 30 NM)
static float SP[2 * 2400]; static int nsp;
static void sp_add(double la, double lo) { if (nsp < 2400) { proj(la, lo, SP[2 * nsp], SP[2 * nsp + 1]); nsp++; } }
static void gc_poly(const double *ll, int n) {
  nsp = 0;
  for (int i = 0; i < n; i++) {
    double la = ll[2 * i], lo = ll[2 * i + 1];
    if (i > 0) {
      double pla = ll[2 * i - 2], plo = ll[2 * i - 1], d = gc_dist(pla, plo, la, lo);
      if (d > 30) {
        int m = (int)std::fmin(80, std::ceil(d / 30));
        double b = gc_brg(pla, plo, la, lo);
        for (int j = 1; j < m; j++) { double a, o; gc_dest(pla, plo, b, d * j / m, &a, &o); sp_add(a, o); }
      }
    }
    sp_add(la, lo);
  }
}

// ---- symbols -------------------------------------------------------------------------------------------------------
static void star(float x, float y, float r, const C3 &col, float w = 2) {
  float a = r, q = r * 0.28f;
  float p[18] = {x, y + a, x + q, y + q, x + a, y, x + q, y - q, x, y - a, x - q, y - q, x - a, y, x - q, y + q, x, y + a};
  wpoly(p, 9, w, c(col));
}
enum { K_APT, K_VOR, K_NDB, K_WPT };
static void symbol(int kind, float x, float y, const C3 &col) {
  if (!in_map(x, y, 9)) return;
  float t[40];
  if (kind == K_APT) {
    for (int i = 0; i <= 16; i++) { float a = i / 16.f * 2 * (float)M_PI; t[2 * i] = x + std::cos(a) * 7; t[2 * i + 1] = y + std::sin(a) * 7; }
    wpoly(t, 17, 1.8f, c(col));
  } else if (kind == K_VOR) {
    for (int i = 0; i <= 6; i++) { float a = i / 6.f * 2 * (float)M_PI; t[2 * i] = x + std::cos(a) * 8; t[2 * i + 1] = y + std::sin(a) * 8; }
    wpoly(t, 7, 1.8f, c(col)); g::circle(x, y, 1.6f, true, c(col));
  } else if (kind == K_NDB) {
    for (int i = 0; i <= 11; i++) { float a = i / 12.f * 2 * (float)M_PI; g::circle(x + std::cos(a) * 7, y + std::sin(a) * 7, 1.1f, true, c(col)); }
    g::circle(x, y, 2.2f, true, c(col));
  } else star(x, y, 9, col);
}
static void arrow_head(float x, float y, float ang, float sz, const C3 &col) {
  float s = std::sin(ang), k = std::cos(ang);
  g::tri(x + s * sz, y + k * sz, x - k * sz * 0.5f, y + s * sz * 0.5f, x + k * sz * 0.5f, y - s * sz * 0.5f, c(col));
}
static void dashed_circle(float x, float y, float r, const C3 &col, int n = 48) {
  for (int i = 0; i < n; i += 2) {
    float a0 = i / (float)n * 2 * (float)M_PI, a1 = (i + 1) / (float)n * 2 * (float)M_PI;
    line(x + std::cos(a0) * r, y + std::sin(a0) * r, x + std::cos(a1) * r, y + std::sin(a1) * r, 1.6f, col);
  }
}

// ---- geometry --------------------------------------------------------------------------------------------------------
struct Geo { float x, y, r; };
static const Geo GEO_ARC = {384, 162.3f, 369.6f}, GEO_ROSE = {384, 274, 230}, GEOI_ARC = {384, 88, 354}, GEOI_ROSE = {384, 238, 196};
static const float INSET_Y0 = 470;
static const struct { float x0, x1, y1, c1, c2; } INSET = {96, 728, 572, 450, 590};
static bool inset_shown(const clicks::MfdState &M) { return M.inset && M.page == clicks::MFD_MAP && m_wx.v() != 1; }
static Geo geo(const clicks::MfdState &M, bool arc) { if (inset_shown(M)) return arc ? GEOI_ARC : GEOI_ROSE; return arc ? GEO_ARC : GEO_ROSE; }
static const int RANGES[7] = {5, 10, 20, 40, 80, 160, 320};
static int range_nm() { int i = (int)m_rng.v(); return RANGES[i < 0 ? 0 : i > 6 ? 6 : i]; }

// ---- terrain cells (terr_cells / terr_masks) -------------------------------------------------------------------------
static void terr_cells(const MfdScreen &S, const clicks::MfdState &M) {
  float tb = B * (float)(M.terr_brt > 0 ? M.terr_brt : 1);
  g::Col col = g::rgba(tb, tb, tb, 1);
  const float TC = avx::MFD_TC;
  for (int row = 0; row < avx::MFD_TNY; row++) {
    float y = row * TC;
    int run_bk = 0, run_n = 0; float run_x = 0;
    auto flush = [&]() {
      if (run_n > 0) {
        int tw_, th_;
        if (PRUN[run_bk] && g::tex_size(PRUN[run_bk], tw_, th_)) g::tex_part(PRUN[run_bk], run_x, y, TC * run_n, TC, 0, 0, TC * run_n, TC, col);
        else for (int j = 0; j < run_n; j++) g::tex(PAT[run_bk], run_x + j * TC, y, TC, TC, col);
      }
      run_n = 0;
    };
    for (int cx = 0; cx < avx::MFD_TNX; cx++) {
      int bk = S.terr[row * avx::MFD_TNX + cx];
      if (bk > 0 && (bk > 7 || !PAT[bk])) bk = 0;
      if (bk > 0 && run_n > 0 && bk == run_bk && run_n < 32) run_n++;
      else { flush(); if (bk > 0) { run_bk = bk; run_x = cx * TC; run_n = 1; } }
    }
    flush();
  }
}
static void terr_masks(const Geo &gg) {
  g::arc(gg.x, gg.y, gg.r - TERR_RING, 2200, 0, 360, BLACK);
  g::rect(0, 0, TERR_X0, MH, BLACK);
  g::rect(0, 0, MW, TERR_Y0, BLACK);
  g::rect(TERR_RX, 0, MW - TERR_RX, MH, BLACK);
}

// ---- route (draw_route) ----------------------------------------------------------------------------------------------
struct WP { float x, y; int k; };
static WP WPL[MAXI]; static int nwp;
static double LL[2 * 1400]; static int nll;
static void ll_add(double la, double lo) { if (nll < 1400) { LL[2 * nll] = la; LL[2 * nll + 1] = lo; nll++; } }
static void hold_poly(double flat, double flon, double inbd_true, char turn, double R, double L, float w, const C3 &col) {
  double I = inbd_true * D2R, ux = std::sin(I), uy = std::cos(I), sg = turn == 'R' ? 1 : -1, sx = sg * uy, sy = -sg * ux;
  float p[2 * 30]; int n = 0;
  auto add = [&](double x, double y) { double la, lo; from_xy(flat, flon, x, y, &la, &lo); proj(la, lo, p[2 * n], p[2 * n + 1]); n++; };
  add(-ux * L, -uy * L); add(0, 0);
  for (int i = 1; i <= 12; i++) { double a = M_PI * i / 12; add(sx * R + (-sx * std::cos(a) + ux * std::sin(a)) * R, sy * R + (-sy * std::cos(a) + uy * std::sin(a)) * R); }
  add(sx * 2 * R - ux * L, sy * 2 * R - uy * L);
  for (int i = 1; i <= 12; i++) { double a = M_PI * i / 12, bx = sx * R - ux * L, by = sy * R - uy * L; add(bx + (sx * std::cos(a) - ux * std::sin(a)) * R, by + (sy * std::cos(a) - uy * std::sin(a)) * R); }
  wpoly(p, n, w, c(col));
}
// tod_walk: VN.tod NM along the drawn route from the point of the active leg abeam the aircraft
static bool tod_walk(const MfdScreen &S, int ti, const double *dto, int ndto, double d, double *ola, double *olo) {
  const double *act = dto; int na = ndto;
  if (!act) for (int i = 0; i < S.n_legs; i++) if (S.legs[i].k == ti) { act = &S.pts[2 * S.legs[i].p0]; na = S.legs[i].n; break; }
  if (!act || na < 2) return false;
  // densify into LL (gc_dense)
  nll = 0;
  for (int i = 0; i < na; i++) {
    double la = act[2 * i], lo = act[2 * i + 1];
    if (i > 0) {
      double pla = act[2 * i - 2], plo = act[2 * i - 1], L = gc_dist(pla, plo, la, lo);
      if (L > 30) { int m = (int)std::fmin(80, std::ceil(L / 30)); double b = gc_brg(pla, plo, la, lo); for (int j = 1; j < m; j++) { double a, o; gc_dest(pla, plo, b, L * j / m, &a, &o); ll_add(a, o); } }
    }
    ll_add(la, lo);
  }
  double best = 1e18, bt = 0; int bi = -1;
  for (int i = 1; i < nll; i++) {
    double ax, ay, bx, by;
    to_xy(POS.lat, POS.lon, LL[2 * i - 2], LL[2 * i - 1], &ax, &ay);
    to_xy(POS.lat, POS.lon, LL[2 * i], LL[2 * i + 1], &bx, &by);
    double dx = bx - ax, dy = by - ay, l2 = dx * dx + dy * dy;
    double t = l2 > 1e-12 ? clamp(-(ax * dx + ay * dy) / l2, 0, 1) : 0;
    double px = ax + dx * t, py = ay + dy * t;
    if (px * px + py * py < best) { best = px * px + py * py; bi = i; bt = t; }
  }
  if (bi < 0) return false;
  double la0 = LL[2 * bi - 2], lo0 = LL[2 * bi - 1], la1 = LL[2 * bi], lo1 = LL[2 * bi + 1];
  double L0 = gc_dist(la0, lo0, la1, lo1), pla = la0, plo = lo0, acc = 0;
  if (L0 > 1e-6) gc_dest(la0, lo0, gc_brg(la0, lo0, la1, lo1), L0 * bt, &pla, &plo);
  auto seg = [&](double la, double lo) -> bool {
    double L = gc_dist(pla, plo, la, lo);
    if (acc + L >= d) {
      if (L < 1e-6) { *ola = la; *olo = lo; } else gc_dest(pla, plo, gc_brg(pla, plo, la, lo), d - acc, ola, olo);
      return true;
    }
    acc += L; pla = la; plo = lo;
    return false;
  };
  for (int i = bi; i < nll; i++) if (seg(LL[2 * i], LL[2 * i + 1])) return true;
  for (int i = 0; i < S.n_legs; i++) {
    if (S.legs[i].k <= ti) continue;
    const double *p = &S.pts[2 * S.legs[i].p0];
    for (int j = 0; j < S.legs[i].n; j++) if (seg(p[2 * j], p[2 * j + 1])) return true;
  }
  return false;
}

static void draw_route(const MfdScreen &S, const clicks::MfdState &M) {
  if (!POS.valid) return;
  int ti = to_index();
  nwp = 0;
  for (int k = 1; k <= FPL.n; k++) {
    const Item &it = IT(k);
    if (it.t == IT_WPT && !(ti && k < ti && !(it.uid == LN.fr_it && !LN.has_fr_pt))) {
      WP &e = WPL[nwp++];
      proj(it.w.lat, it.w.lon, e.x, e.y); e.k = k;
    }
  }
  // legs (white), the active one magenta
  int act_leg = -1;
  for (int i = 0; i < S.n_legs; i++) {
    const avx::MfdLeg &lg = S.legs[i];
    bool active = lg.k == ti;
    if ((active && LN.has_fr_pt) || (ti && lg.k < ti)) continue;
    if (lg.n < 2) continue;
    if (active) { act_leg = i; continue; }
    gc_poly(&S.pts[2 * lg.p0], lg.n);
    wpoly(SP, nsp, 2, c(CW_));
  }
  bool holding = LN.has_hold && LN.hold.active && !LN.hold.done;
  if (holding) act_leg = -1;
  if (act_leg >= 0) { gc_poly(&S.pts[2 * S.legs[act_leg].p0], S.legs[act_leg].n); wpoly(SP, nsp, 3, c(CM_)); }
  else if (!holding && ti && !LN.has_fr_pt && IT(ti).t == IT_WPT) {
    double ll[4] = {POS.lat, POS.lon, IT(ti).w.lat, IT(ti).w.lon};
    gc_poly(ll, 2); wpoly(SP, nsp, 3, c(CM_));
  }
  // direct-to: the turn from the track at the DTO (LNAV's arc), then the leg from the tangent point
  static double dto[2 * 210]; int ndto = 0; bool has_dto = false;
  if (LN.has_fr_pt && LN.to_it && !holding) {
    const Pt &fp = LN.fr_pt;
    if (fp.arc_n >= 2 && M.curves) for (int i = 0; i + 1 < fp.arc_n && ndto < 200; i += 2) { dto[2 * ndto] = fp.arc[i]; dto[2 * ndto + 1] = fp.arc[i + 1]; ndto++; }
    if (!ndto) { dto[0] = fp.lat; dto[1] = fp.lon; ndto = 1; }
    const Item *to = itp(LN.to_it);
    dto[2 * ndto] = S.has_to_entry ? S.to_entry[0] : to->w.lat; dto[2 * ndto + 1] = S.has_to_entry ? S.to_entry[1] : to->w.lon; ndto++;
    has_dto = true;
    gc_poly(dto, ndto); wpoly(SP, nsp, 3, c(CM_));
  }
  // holds: flight plan holding items (white), armed / active hold (white / magenta)
  const Hold *hd = LN.has_hold ? &LN.hold : nullptr;
  if (M.holds) {
    double gs = std::fmax(POS.gs, 150);
    for (int i = 0; i < nwp; i++) {
      const Item &it = IT(WPL[i].k);
      if (it.hold.has && has(it.hold.inbd_mag) && !(hd && hd->fix.id == it.w.id)) {
        double ib = norm360(it.hold.inbd_mag + magvar_at(it.w.lat, it.w.lon)), R, L;
        hold_dims(ib, it.hold.leg_nm, it.hold.leg_min, gs, &R, &L);
        hold_poly(it.w.lat, it.w.lon, ib, it.hold.turn, R, L, 2, CW_);
      }
    }
  }
  if (hd && has(hd->inbd_true)) {
    double gs = std::fmax(POS.gs, 150);
    double R = has(hd->R) ? hd->R : turn_radius(gs, 24);
    double L = has(hd->L) ? hd->L : has(hd->leg_nm) ? hd->leg_nm : nz(hd->leg_min, 1) * gs / 60;
    hold_poly(hd->fix.lat, hd->fix.lon, hd->inbd_true, hd->turn, R, L, hd->active ? 3.f : 2.f, hd->active ? CM_ : CW_);
  }
  for (int i = 0; i < nwp; i++) {
    const Item &it = IT(WPL[i].k);
    const C3 &col = WPL[i].k == ti ? CM_ : CW_;
    symbol(it.w.kind == "APT" ? K_APT : K_WPT, WPL[i].x, WPL[i].y, col);
    if (it.ovfly && !map_floor(WPL[i].y, 14)) g::arc(WPL[i].x, WPL[i].y, 12, 13.8f, 0, 360, c(col));
  }
  // labels: the active waypoint first, then along the route (insertion sort: few items)
  auto rank = [&](const WP &a) { return (a.k == ti ? 0 : 2) + ((ti && a.k < ti) ? 1 : 0); };
  for (int i = 1; i < nwp; i++) {
    WP e = WPL[i]; int j = i - 1;
    while (j >= 0 && (rank(WPL[j]) > rank(e) || (rank(WPL[j]) == rank(e) && WPL[j].k > e.k))) { WPL[j + 1] = WPL[j]; j--; }
    WPL[j + 1] = e;
  }
  for (int i = 0; i < nwp; i++) {
    const WP &p = WPL[i];
    const Item &it = IT(p.k);
    bool act = p.k == ti;
    const char *id = it.w.id.c();
    if (!lbl_free(p.x + 10, p.y + 2, p.x + 12 + tw(id, 20), p.y + 20)) continue;
    txt(p.x + 11, p.y + 4, id, 20, act ? CM_ : CW_);
    float ly = p.y;
    if (M.cons && it.alt.has()) {
      const char *s = fmt_cons(it.alt, FPL.ta);
      if (lbl_free(p.x + 10, p.y - 17, p.x + 12 + tw(s, 16), p.y)) { txt(p.x + 11, p.y - 15, s, 16, CC_); ly = p.y - 17; }
    }
    if (it.leg == "CF" && has(it.crs) && !(ti && p.k < ti)) {
      char s[16]; std::snprintf(s, sizeof s, "CRS%s", fmt_crs(it.crs));
      if (lbl_free(p.x + 10, ly - 17, p.x + 12 + tw(s, 16), ly)) txt(p.x + 11, ly - 15, s, 16, act ? CM_ : CW_);
    }
  }
  // top of descent
  if (VN.tod > 0 && ti) {
    double la = NIL, lo = NIL;
    if (!holding && !tod_walk(S, ti, has_dto ? dto : nullptr, ndto, VN.tod, &la, &lo)) la = NIL;
    if (isnil(la)) {
      double d = VN.tod, acc = 0, fla = POS.lat, flo = POS.lon;
      for (int k = ti; k <= FPL.n; k++) {
        const Item &it = IT(k);
        if (it.t != IT_WPT) continue;
        double L = gc_dist(fla, flo, it.w.lat, it.w.lon);
        if (acc + L >= d) { gc_dest(fla, flo, gc_brg(fla, flo, it.w.lat, it.w.lon), d - acc, &la, &lo); break; }
        acc += L; fla = it.w.lat; flo = it.w.lon;
      }
    }
    if (has(la)) {
      float x, y;
      proj(la, lo, x, y);
      if (in_map(x, y, 8)) { g::arc(x, y, 6, 8, 0, 360, c(CG_)); txt(x + 10, y - 7, "TOD", 17, CG_); }
    }
  }
}

// ---- navaids ---------------------------------------------------------------------------------------------------------
struct NavL { float x, y; const char *id; };
static NavL NAVL[130]; static int nnavl;
static void draw_navaids(const MfdScreen &S, const clicks::MfdState &M, int rng) {
  nnavl = 0;
  auto each = [&](int kind, bool on, const avx::MfdNavaid *l, int n) {
    if (!on) return;
    for (int i = 0; i < n; i++) {
      float x, y;
      proj(l[i].lat, l[i].lon, x, y);
      if (x > -20 && x < MW + 20 && y > -20 && y < MH + 20 && in_map(x, y, 9)) {
        symbol(kind, x, y, CC_);
        if (rng <= 80 && nnavl < 130) NAVL[nnavl++] = {x, y, l[i].id};
      }
    }
  };
  each(K_VOR, M.vor, S.vor, S.n_vor); each(K_NDB, M.ndb, S.ndb, S.n_ndb); each(K_APT, M.apt, S.apt, S.n_apt);
}
static void draw_navaid_labels() {
  for (int i = 0; i < nnavl; i++) {
    const NavL &l = NAVL[i];
    if (lbl_free(l.x + 9, l.y + 3, l.x + 11 + tw(l.id, 16), l.y + 18)) txt(l.x + 10, l.y + 5, l.id, 16, CC_);
  }
}
static void draw_traffic(const clicks::MfdState &M, float ox, float oy, float ppn) {
  const avx::TcasScreen &T = avx::tcas_screen();
  double lim_up = 2700, lim_dn = -2700;
  if (M.tfc == 1) lim_up = 9900; else if (M.tfc == 2) lim_dn = -9900;
  for (int i = 1; i < 20; i++) {
    const avx::TcasTarget &t = T.targets[i];
    double mark = t.mark;
    if (mark == 0 || mark == -1) continue;   // (xp154: t[4] nil / -1 = no target)
    double rel = t.z;
    if (!(mark >= 2 || (rel <= lim_up && rel >= lim_dn))) continue;
    float x = ox + (float)(t.x / 1852 * ppn), y = oy + (float)(t.y / 1852 * ppn);
    if (!(x > 0 && x < MW && y > 0 && y < MH) || map_floor(y, 10)) continue;
    const C3 *col;
    if (mark >= 3) { col = &CR_; g::rect(x - 7, y - 7, 14, 14, c(*col)); }
    else if (mark == 2) { col = &CA_; g::circle(x, y, 7.5f, true, c(*col)); }
    else if (mark == 1) { col = &CC_; g::tri(x - 8, y, x, y + 9, x + 8, y, c(*col)); g::tri(x - 8, y, x + 8, y, x, y - 9, c(*col)); }
    else { col = &CC_; float p[10] = {x - 8, y, x, y + 9, x + 8, y, x, y - 9, x - 8, y}; wpoly(p, 5, 1.6f, c(*col)); }
    if (t.text[0]) txt(x, rel >= 0 ? y + 11 : y - 25, t.text, 17, *col, g::CENTER);
    if (t.rate == 1 || t.rate == -1) {
      float d = (float)t.rate;
      line(x + 13, y - 7 * d, x + 13, y + 6 * d, 2, *col);
      arrow_head(x + 13, y + 6 * d, d > 0 ? 0 : (float)M_PI, 6, *col);
    }
  }
}

// ---- compass / aircraft ------------------------------------------------------------------------------------------------
static void draw_compass(const Geo &gg, bool arc, bool fms_ok) {
  double hdg = POS.hdg_mag;
  float R = gg.r, a0 = arc ? -55.f : -180.f, a1 = arc ? 55.f : 180.f;
  float pts[2 * 150]; int n = 0;
  for (float a = a0; a <= a1 + 1e-3f; a += 2.5f) { float r = a * (float)D2R; pts[2 * n] = gg.x + std::sin(r) * R; pts[2 * n + 1] = gg.y + std::cos(r) * R; n++; }
  wpoly(pts, n, 2, c(CW_));
  double first = std::ceil((hdg + a0) / 5) * 5;
  char lab[8];
  for (double b = first; b <= hdg + a1; b += 5) {
    float r = (float)((b - hdg) * D2R), s = std::sin(r), k = std::cos(r);
    bool lng = std::fmod(std::fabs(b), 10) < 0.5;
    float l = lng ? 16.f : 9.f;
    line(gg.x + s * R, gg.y + k * R, gg.x + s * (R - l), gg.y + k * (R - l), 2, CW_);
    if (std::fmod(std::fabs(b), 30) < 0.5) {
      int v = (int)std::floor(norm360(b) / 10 + 0.5) % 36;
      if (v == 0) std::snprintf(lab, sizeof lab, "N"); else if (v == 9) std::snprintf(lab, sizeof lab, "E");
      else if (v == 18) std::snprintf(lab, sizeof lab, "S"); else if (v == 27) std::snprintf(lab, sizeof lab, "W");
      else std::snprintf(lab, sizeof lab, "%d", v);
      float rr = R - 34;
      if (std::fabs(b - hdg) > 4) txt(gg.x + s * rr, gg.y + k * rr - 9, lab, 22, CW_, g::CENTER);
    }
  }
  float hy = gg.y + R;
  g::tri(gg.x - 11, hy + 14, gg.x + 11, hy + 14, gg.x, hy + 1, c(CC_));
  g::tri(gg.x - 6, hy + 14, gg.x + 6, hy + 14, gg.x, hy + 20, c(CC_));
  float tr = (float)(norm180(POS.trk_mag - hdg) * D2R);
  if (POS.gs > 30 && std::fabs(tr) <= std::fabs(a1 * (float)D2R)) {
    float x = gg.x + std::sin(tr) * R, y = gg.y + std::cos(tr) * R;
    float d[10] = {x, y + 8, x + 6, y, x, y - 8, x - 6, y, x, y + 8};
    wpoly(d, 5, 2, c(CG_));
    for (float p = 0.12f; p <= 0.9f + 1e-4f; p += 0.12f) {
      float q = p + 0.06f;
      line(gg.x + std::sin(tr) * R * p, gg.y + std::cos(tr) * R * p, gg.x + std::sin(tr) * R * q, gg.y + std::cos(tr) * R * q, 1.5f, CG_);
    }
  }
  if (fms_ok && LN.valid) {
    float dr = (float)(norm180(LN.dtk - hdg) * D2R);
    if (std::fabs(dr) <= std::fabs(a1 * (float)D2R)) {
      float x = gg.x + std::sin(dr) * (R + 2), y = gg.y + std::cos(dr) * (R + 2), s = std::sin(dr), k = std::cos(dr);
      float q[8] = {x - k * 7, y + s * 7, x + s * 14 - k * 7, y + k * 14 + s * 7, x + s * 14 + k * 7, y + k * 14 - s * 7, x + k * 7, y - s * 7};
      wpoly(q, 4, 2.5f, c(CM_));
    }
  }
  if (!arc) {
    static const float A45[4] = {45, 135, 225, 315};
    for (float a : A45) { float r = a * (float)D2R; line(gg.x + std::sin(r) * (R + 4), gg.y + std::cos(r) * (R + 4), gg.x + std::sin(r) * (R + 14), gg.y + std::cos(r) * (R + 14), 2, CW_); }
  }
}
static void aircraft(float x, float y, float ang) {
  float s = std::sin(ang), k = std::cos(ang);
  auto L = [&](float a, float b, float c2, float d) { line(x + a * k + b * s, y - a * s + b * k, x + c2 * k + d * s, y - c2 * s + d * k, 3, CW_); };
  L(0, 16, 0, -16); L(-15, 3, 15, 3); L(-7, -14, 7, -14);
}

// ---- reserved label areas, data blocks, annunciations ----------------------------------------------------------------
static void reserved(const clicks::MfdState &M, const Geo *gg) {
  nlbl = 0;
  auto r = [&](float a, float b, float cc, float d) { if (nlbl < 256) { LBL[nlbl][0] = a; LBL[nlbl][1] = b; LBL[nlbl][2] = cc; LBL[nlbl][3] = d; nlbl++; } };
  r(0, MH - 70, 190, MH); r(MW - 120, MH - 40, MW, MH); r(MW - 120, 110, MW, 190); r(0, 84, 90, 150);
  r(MW - 150, 0, MW, 40); r(60, 0, 520, 40); r(MW - 60, 488, MW, 516);
  static const float ys[4] = {502, 357, 215, 72};
  for (float y : ys) r(0, y - 16, 90, y + 16);
  if (gg) r(gg->x - 30, gg->y + gg->r - 2, gg->x + 30, gg->y + gg->r + 24);
  if (inset_shown(M)) { r(INSET.x0 - 4, INSET_Y0 - 4, INSET.x1 + 4, MH); r(INSET.x0, INSET_Y0 - 56, INSET.x0 + 100, INSET_Y0); }
}
struct SoftLab { const char *s; int st; };   // st: -1 nil (white), 1 true (green + box), 0 false (dim)
static void data_blocks(const clicks::MfdState &M, int rng, const SoftLab *label, bool nodata, const char *r2 = nullptr) {
  g::rect(MW - 120, 40, 120, 184, BLACK);
  bool ins = inset_shown(M);
  char b[48];
  if (nodata || ins) {
  } else if (POS.valid && LN.to_it) {
    char eta[8] = "--:--";
    if (POS.gs > 50) { double z = std::fmod(POS.zulu + LN.dist_to / POS.gs * 3600, 86400.0); if (z < 0) z += 86400; std::snprintf(eta, sizeof eta, "%02d:%02d", (int)(z / 3600), (int)(z / 60) % 60); }
    txt(12, MH - 30, itp(LN.to_it)->w.id.c(), 22, CM_);
    std::snprintf(b, sizeof b, "%s NM  %s", fmt_dist(LN.dist_to), eta);
    txt(12, MH - 56, b, 22, CM_);
  } else if (!POS.valid) {
    std::snprintf(b, sizeof b, "FMS%d FAIL", mfd_src_id());
    txt(12, MH - 30, b, 22, CA_);
  }
  if (!nodata && !ins) { std::snprintf(b, sizeof b, "%d KTS", (int)std::floor(POS.gs + 0.5)); txt(MW - 12, 14, b, 22, CG_, g::RIGHT); }
  if (!nodata && M.wind && POS.wind_spd >= 2 && POS.tas > 60) {
    float wa = (float)((POS.wind_dir + 180 - (POS.hdg_mag + POS.magvar)) * D2R), wx = 34, wy = 446;
    line(wx - std::sin(wa) * 16, wy - std::cos(wa) * 16, wx + std::sin(wa) * 12, wy + std::cos(wa) * 12, 2.5f, CW_);
    arrow_head(wx + std::sin(wa) * 12, wy + std::cos(wa) * 12, wa, 10, CW_);
    double wm = norm360(POS.wind_dir - POS.magvar);
    std::snprintf(b, sizeof b, "%03d/%d", (int)std::floor(wm + 0.5) % 360, (int)std::floor(POS.wind_spd + 0.5));
    txt(12, 408, b, 18, CW_);
  }
  line(MW - 10, 215, MW, 215, 2, CW_); line(MW - 10, 215, MW - 10, 172, 2, CW_);
  line(MW - 10, 72, MW, 72, 2, CW_); line(MW - 10, 72, MW - 10, 114, 2, CW_);
  txt(MW - 16, 150, "RANGE", 20, CW_, g::RIGHT);
  std::snprintf(b, sizeof b, "%d", rng);
  txt(MW - 16, 122, b, 24, CW_, g::RIGHT);
  static const float ky[4] = {502, 357, 215, 72};
  if (r2) { line(MW - 10, ky[1], MW, ky[1], 2, CW_); txt(MW - 16, ky[1] - 8, r2, 19, CW_, g::RIGHT); }
  for (int i = 0; i < 4; i++) {
    const SoftLab &l = label[i];
    if (!l.s) continue;
    line(0, ky[i], 10, ky[i], 2, CW_);
    txt(16, ky[i] - 8, l.s, 19, l.st < 0 ? CW_ : (l.st ? CG_ : CD_));
    if (l.st == 1) box(12, ky[i] - 14, 9 + std::strlen(l.s) * 11.5f, 28, CG_, 1.2f);
  }
}
static void annunciations(const MfdScreen &S, const clicks::MfdState &M) {
  float y = (M.vsd && M.page == clicks::MFD_MAP && POS.valid) ? 122.f : 10.f;
  auto stat = [&](float x, const char *s, const C3 &col) {
    g::rect(x - tw(s, 20) / 2 - 4, y - 3, tw(s, 20) + 8, 24, g::rgba(0, 0, 0, 0.85f));
    txt(x, y, s, 20, col, g::CENTER);
  };
  const char *s; const C3 *col;
  if (m_wx.v() == 1) {
    int m = (int)m_xpwx.v();
    static const char *WXS[5] = {"WX STBY", "WX TEST", "WX", "WX+T", "GMAP"};
    s = (m >= 0 && m <= 4) ? WXS[m] : "WX"; col = m == 0 ? &CA_ : &CG_;
  } else if (m_terr.v() == 1) { s = "TERR"; col = &CG_; }
  else { s = "OFF"; col = &CG_; }
  if (y < 20) { line(59, 4, 59, 12, 1.5f, CG_); line(59, 12, 92, 12, 1.5f, CG_); line(158, 12, 190, 12, 1.5f, CG_); line(190, 12, 190, 4, 1.5f, CG_); }
  stat(125, s, *col);
  if (m_traf.v() == 1) {
    int mode = (int)m_tcas_mode.v();
    if (m_tcas_pwr.v() != 1 || mode == 0) stat(320, "TCAS OFF", CA_);
    else if (mode == -1) stat(320, "TCAS TEST", CC_);
    else if (mode < 3) stat(320, "TA/RA OFF", CA_);
    else if (mode == 3) stat(320, "TA ONLY", CA_);
    else stat(320, M.tfc == 0 ? "TCAS" : M.tfc == 1 ? "TCAS ABOVE" : "TCAS BELOW", CG_);
  }
  if (M.apt || M.vor || M.ndb) stat(447, "NAV", CG_);
  if (m_terr.v() == 1 && S.terr_valid && has(S.terr_hi_ft)) {
    double acf = m_elev.v() * 3.28084;
    char b[8];
    std::snprintf(b, sizeof b, "%03d", (int)std::floor(std::fmax(0, S.terr_hi_ft) / 100 + 0.5));
    txt(MW - 22, 260, b, 20, S.terr_hi_ft >= acf - 500 ? CY_ : CG_, g::RIGHT);
    std::snprintf(b, sizeof b, "%03d", (int)std::floor(std::fmax(0, S.terr_lo_ft) / 100 + 0.5));
    txt(MW - 22, 236, b, 20, S.terr_lo_ft >= acf - 500 ? CY_ : CG_, g::RIGHT);
  }
}
static void red_cross(float x0, float y0, float x1, float y1) {
  line(x0, y0, x1, y1, 2, XD_); line(x0, y1, x1, y0, 2, XD_);
  box(x0, y0, x1 - x0, y1 - y0, CR_, 1.5f);
}
static void no_fms_banner() {
  const char *s = "NO FMC BUS DATA";
  float w = tw(s, 26) + 24;
  g::rect(MW / 2 - w / 2, MH / 2 - 26, w, 36, g::rgba(0, 0, 0, 0.92f));
  txt(MW / 2, MH / 2 - 18, s, 26, CY_, g::CENTER);
}
static void hmm(char *o, int n, double min) {
  if (isnil(min) || min < 0) { std::snprintf(o, n, "-+--"); return; }
  int m = (int)std::floor(min + 0.5);
  std::snprintf(o, n, "%d+%02d", m / 60, m % 60);
}
static void draw_df(const MfdScreen::Df &f, float x0, float x1, float y) {
  if (!f.lab[0] && !f.val[0]) return;   // OFF
  txt(x0 + 6, y + 2, f.lab, 15, CG_);
  float right = x1 - 6, avail = (x1 - 6) - (x0 + 8 + tw(f.lab, 15)) - 6;
  float wv = tw(f.val, 18), wu = f.unit[0] ? tw(f.unit, 13) + 2 : 0, we = f.extra[0] ? tw(f.extra, 18) + 6 : 0;
  bool ex = f.extra[0] && wv + wu + we <= avail;
  if (ex) { txt(right, y, f.extra, 18, CG_, g::RIGHT); right -= we; }
  if (f.unit[0]) { txt(right, y + 1, f.unit, 13, CG_, g::RIGHT); right -= wu; }
  txt(right, y, f.val, 18, CG_, g::RIGHT);
}
static void draw_inset(const MfdScreen &S, bool fms_ok) {
  float y0 = INSET_Y0;
  g::rect(INSET.x0, y0, INSET.x1 - INSET.x0, INSET.y1 - y0, BLACK);
  box(INSET.x0, y0, INSET.x1 - INSET.x0, INSET.y1 - y0, CW_, 1.5f);
  line(INSET.c1, y0, INSET.c1, INSET.y1, 1.5f, CW_); line(INSET.c2, y0, INSET.c2, INSET.y1, 1.5f, CW_);
  if (!fms_ok) {
    red_cross(INSET.x0 + 4, y0 + 4, INSET.c1 - 4, INSET.y1 - 4); red_cross(INSET.c1 + 4, y0 + 4, INSET.c2 - 4, INSET.y1 - 4);
    red_cross(INSET.c2 + 4, y0 + 4, INSET.x1 - 4, INSET.y1 - 4);
    return;
  }
  float rows[4] = {INSET.y1 - 25, INSET.y1 - 49, INSET.y1 - 73, INSET.y1 - 97};
  double gs = std::fmax(POS.gs, 60);
  const char *fr = LN.has_fr_pt ? LN.fr_pt.id.c() : LN.fr_it ? itp(LN.fr_it)->w.id.c() : nullptr;
  const Wpt *to = LN.to_it ? &itp(LN.to_it)->w : nullptr;
  int ti = to_index(), j = ti ? next_wpt(ti) : 0;
  const Wpt *nx = j ? &IT(j).w : nullptr;
  double nxd = (to && nx) ? gc_dist(to->lat, to->lon, nx->lat, nx->lon) : NIL;
  struct Ln_ { const char *lab, *id; double d, t; const C3 *col; } L[4] = {
    {"FR", fr, NIL, NIL, &CG_},
    {"TO", to ? to->id.c() : nullptr, to ? LN.dist_to : NIL, to ? LN.ete : NIL, &CM_},
    {"NX", nx ? nx->id.c() : nullptr, nxd, has(nxd) ? LN.ete + nxd / gs * 60 : NIL, &CG_},
    {"DEST", FPL.has_dest ? FPL.dest.id.c() : nullptr, PERF.dist_dest, PERF.ete_dest, &CG_},
  };
  char b[16];
  for (int i = 0; i < 4; i++) {
    float y = rows[i];
    txt(INSET.x0 + 6, y + 2, L[i].lab, 15, i == 1 ? CM_ : i == 3 ? CW_ : CG_);
    std::snprintf(b, 8, "%s", L[i].id && L[i].id[0] ? L[i].id : "-----");
    txt(INSET.x0 + 56, y, b, 20, *L[i].col);
    if (has(L[i].d)) {
      if (L[i].d >= 100) std::snprintf(b, sizeof b, "%d", (int)std::floor(L[i].d + 0.5)); else std::snprintf(b, sizeof b, "%.1f", L[i].d);
      txt(INSET.x0 + 262, y, b, 20, *L[i].col, g::RIGHT); txt(INSET.x0 + 265, y + 1, "NM", 14, *L[i].col);
      hmm(b, sizeof b, L[i].t);
      txt(INSET.c1 - 8, y, b, 20, *L[i].col, g::RIGHT);
    }
  }
  for (int i = 0; i < 4; i++) { draw_df(S.df[i], INSET.c1, INSET.c2, rows[i]); draw_df(S.df[i + 4], INSET.c2, INSET.x1, rows[i]); }
  if (POS.valid) {
    txt(INSET.x0 + 6, y0 - 26, "TAS", 15, CW_); std::snprintf(b, sizeof b, "%d", (int)std::floor(POS.tas + 0.5)); txt(INSET.x0 + 90, y0 - 28, b, 20, CW_, g::RIGHT);
    txt(INSET.x0 + 6, y0 - 50, "GS", 15, CW_); std::snprintf(b, sizeof b, "%d", (int)std::floor(POS.gs + 0.5)); txt(INSET.x0 + 90, y0 - 52, b, 20, CW_, g::RIGHT);
  }
}

// ---- pages -----------------------------------------------------------------------------------------------------------
static void draw_radar_wpts() {
  const Extra &X = XT;
  for (int i = 0; i < X.nrdr; i++) {
    float x, y;
    proj(X.rdr[i].w.lat, X.rdr[i].w.lon, x, y);
    if (map_floor(y, 7)) continue;
    line(x - 7, y, x + 7, y, 1.8f, UC_); line(x, y - 7, x, y + 7, 1.8f, UC_);
    txt(x + 9, y + 3, X.rdr[i].w.id.c(), 18, UC_);
  }
}
static void page_map(const MfdScreen &S, const clicks::MfdState &M) {
  bool arc = m_arc.v() == 1;
  Geo gg = geo(M, arc);
  int rng = range_nm();
  float ppn = gg.r / rng;
  proj_set(POS.lat, POS.lon, gg.x, gg.y, ppn, (POS.hdg_mag + POS.magvar) * D2R, true);
  if (m_wxi.v() > 0) { g::arc(gg.x, gg.y, 0, 1200, 150, 240, BLACK); g::arc(gg.x, gg.y, gg.r, 1200, 30, 120, BLACK); }
  else g::rect(0, 0, MW, MH, BLACK);
  if (m_terr.v() == 1) {
    // MSFS terrain (MapView ALTITUDE relative to the aircraft, north up, radius = half width): heading up about the
    // aircraft symbol; the AVX cell picture stays the fallback (desk, no MapView)
    mapview::TerrCfg tc; tc.range_nm = rng;
    int img = POS.valid ? mapview::terr(tc) : 0;
    if (img > 0) {
      float tb = B * (float)(M.terr_brt > 0 ? M.terr_brt : 1);
      mapview::draw(img, gg.x, gg.y, 2 * gg.r, 2 * gg.r, -(float)(POS.hdg_mag + POS.magvar), g::rgba(tb, tb, tb, 1));
    } else terr_cells(S, M);
    terr_masks(gg);
  }
  if (M.rings) {
    if (arc) {
      float pts[2 * 24]; int n = 0;
      for (int a = -55; a <= 55; a += 5) { float r = a * (float)D2R; pts[2 * n] = gg.x + std::sin(r) * gg.r * 0.5f; pts[2 * n + 1] = gg.y + std::cos(r) * gg.r * 0.5f; n++; }
      for (int i = 0; i + 1 < n; i += 2) line(pts[2 * i], pts[2 * i + 1], pts[2 * i + 2], pts[2 * i + 3], 1.5f, CW_);
    } else dashed_circle(gg.x, gg.y, gg.r * 0.5f, CW_, 40);
  }
  reserved(M, &gg);
  if (M.rings) {
    char s[8]; rfmt(s, sizeof s, rng / 2.0);
    float x = gg.x - gg.r * 0.5f * 0.80f - 4, y = gg.y + gg.r * 0.5f * 0.58f;
    lbl_free(x - tw(s, 17), y - 2, x, y + 16);
    txt(x, y, s, 17, CW_, g::RIGHT);
  }
  bool fms = PWR.on && POS.valid && !PWR.swl;   // mfd_fms_ok()
  MC.on = true; MC.x = gg.x; MC.y = gg.y; MC.r = gg.r - TERR_RING; MC.ymin = MAP_YMIN;
  if (fms) { draw_navaids(S, M, rng); draw_route(S, M); draw_radar_wpts(); draw_navaid_labels(); }
  if (m_traf.v() == 1) draw_traffic(M, gg.x, gg.y, ppn);
  MC.on = false;
  draw_compass(gg, arc, fms);
  aircraft(gg.x, gg.y, 0);
  if (!fms) {
    float x0 = arc ? 120 : gg.x - gg.r * 0.72f, x1 = arc ? MW - 120 : gg.x + gg.r * 0.72f;
    float y0 = arc ? gg.y + 20 : gg.y - gg.r * 0.72f, y1 = arc ? gg.y + gg.r - 40 : gg.y + gg.r * 0.72f;
    red_cross(x0, y0, x1, y1);
  }
  if (inset_shown(M)) draw_inset(S, fms);
  char f[8]; std::snprintf(f, sizeof f, "FMS%d", mfd_src_id());
  SoftLab lab[4] = {{"INSET", (M.inset && m_wx.v() != 1) ? 1 : 0}, {f, -1}, {"NAVAID", (M.apt || M.vor || M.ndb) ? 1 : 0}, {">PLAN", -1}};
  data_blocks(M, rng, lab, false);
  annunciations(S, M);
  if (!fms) no_fms_banner();
}
static void page_plan(const MfdScreen &S, const clicks::MfdState &M) {
  g::rect(0, 0, MW, MH, BLACK);
  int rng = range_nm();
  float cx = MW / 2, cy = MH / 2 - 14, R = 236, ppn = R / rng;
  int pk = S.plan_k;
  double clat = POS.lat, clon = POS.lon; const char *cid = "PPOS";
  if (pk >= 1 && pk <= FPL.n) { clat = IT(pk).w.lat; clon = IT(pk).w.lon; cid = IT(pk).w.id.c(); }
  proj_set(clat, clon, cx, cy, ppn, 0, false);
  dashed_circle(cx, cy, R, CW_, 64);
  dashed_circle(cx, cy, R / 2, CD_, 40);
  char rl[8]; rfmt(rl, sizeof rl, rng / 2.0);
  float rlx = cx + R * 0.36f + 6, rly = cy + R * 0.36f;
  static const struct { float a; const char *s; } NS[4] = {{0, "N"}, {90, "E"}, {180, "S"}, {270, "W"}};
  for (auto &n : NS) { float r = n.a * (float)D2R; txt(cx + std::sin(r) * (R + 16), cy + std::cos(r) * (R + 16) - 9, n.s, 22, CW_, g::CENTER); }
  reserved(M, nullptr);
  if (nlbl < 256) { LBL[nlbl][0] = MW / 2 - 120; LBL[nlbl][1] = MH - 40; LBL[nlbl][2] = MW / 2 + 120; LBL[nlbl][3] = MH; nlbl++; }
  lbl_free(rlx, rly - 2, rlx + tw(rl, 17), rly + 16);
  txt(rlx, rly, rl, 17, CW_);
  draw_navaids(S, M, rng);
  draw_route(S, M);
  draw_navaid_labels();
  if (POS.valid) {
    float x, y;
    proj(POS.lat, POS.lon, x, y);
    if (x > 0 && x < MW && y > 0 && y < MH) aircraft(x, y, (float)((POS.hdg_mag + POS.magvar) * D2R));
  }
  char t[32]; std::snprintf(t, sizeof t, "PLAN  %s", cid);
  txt(MW / 2, MH - 30, t, 24, CW_, g::CENTER);
  SoftLab lab[4] = {{"MAP", -1}, {"FPL", -1}, {"PREV WPT", -1}, {"NEXT WPT", -1}};
  data_blocks(M, rng, lab, true, "TO WPT");
}
// fpl_gs (uns_mfd.lua): ground speed of the leg ending at item k
static double plan_tas() {
  if (!POS.on_ground && POS.tas > 100) return POS.tas;
  double h = has(FPL.crz) ? FPL.crz : 33000;
  if (h < 1000) h *= 100;
  double t = std::fmax(216.65, 288.15 - 0.0019812 * h);
  return 0.80 * 661.47 * std::sqrt(t / 288.15);
}
static double fpl_gs(int k, const Item &it, bool first) {
  bool air = !POS.on_ground && POS.gs > 50;
  if (first && air) return std::fmax(POS.gs, 60);
  double tas = plan_tas(), gs = air ? POS.gs : tas, wd, ws;
  int pk = prev_wpt_index(k);
  if (fpl_wind_at(k, &wd, &ws) && pk) { const Wpt &a = IT(pk).w; gs = tas - ws * std::cos((wd - gc_brg(a.lat, a.lon, it.w.lat, it.w.lon)) * D2R); }
  double cap = NIL;
  if (it.proc == "APP" || it.proc == "MAP" || it.proc == "RWYARR") cap = 190;
  else if (it.proc == "STAR" || it.proc == "SID" || it.proc == "RWYDEP") cap = 250;
  double alt = has(it.alt.a2) ? it.alt.a2 : it.alt.a1;
  if (it.alt.has() && has(alt) && alt <= 10000) cap = std::fmin(nz(cap, 250), 250);
  if (has(cap)) gs = std::fmin(gs, cap);
  return std::fmax(gs, 60);
}
static void page_fpl(const clicks::MfdState &M) {
  g::rect(0, 0, MW, MH, BLACK);
  txt(MW / 2, MH - 30, "FLIGHT PLAN", 24, CW_, g::CENTER);
  static const float X[5] = {112, 270, 360, 480, 590};
  static const char *HD[5] = {"WPT", "DTK", "DIST", "ETE", "ALT"};
  float hy = MH - 66;
  for (int i = 0; i < 5; i++) txt(X[i], hy, HD[i], 18, CC_);
  line(104, hy - 8, MW - 76, hy - 8, 1.2f, CD_);
  SoftLab lab[4] = {{"MAP", -1}, {"PLAN", -1}, {nullptr, -1}, {nullptr, -1}};
  if (!POS.valid) { txt(MW / 2, MH / 2, "NO FMS DATA", 24, CA_, g::CENTER); data_blocks(M, range_nm(), lab, true); return; }
  struct Row { int k; bool disc; double dtk, dist, ete; };
  static Row rows[MAXI]; int nr = 0;
  int ti = to_index(), auto_row = 0;
  const Wpt *prev = nullptr; bool gap = false;
  double tmin = 0; const Wpt *tfrom = nullptr;
  for (int k = 1; k <= FPL.n; k++) {
    const Item &it = IT(k);
    if (it.t == IT_WPT) {
      double dist = NIL, dtk = NIL, ete = NIL;
      if (prev && !gap && !(it.proc == "ORIG" && it.w.kind != "RWY") && it.proc != "RWYDEP") {
        if (!it.proc.empty() && leg_label(&it, "")) dtk = it.crs;
        else dtk = norm360(gc_brg(prev->lat, prev->lon, it.w.lat, it.w.lon) - magvar_at(prev->lat, prev->lon));
        if (!is_floating(&it)) dist = gc_dist(prev->lat, prev->lon, it.w.lat, it.w.lon);
      }
      if (ti && k == ti) {
        if (LN.valid) dtk = LN.dtk;
        dist = LN.dist_to;
        tmin = dist / fpl_gs(k, it, true) * 60; ete = tmin; tfrom = &it.w;
      } else if (ti && k > ti && tfrom) {
        tmin += gc_dist(tfrom->lat, tfrom->lon, it.w.lat, it.w.lon) / fpl_gs(k, it, false) * 60; ete = tmin; tfrom = &it.w;
      }
      rows[nr++] = {k, false, dtk, dist, ete};
      if (ti && k < ti) auto_row = nr;
      prev = &it.w; gap = false;
    } else if (it.t == IT_DISC) { rows[nr++] = {0, true, NIL, NIL, NIL}; gap = true; }
  }
  int top = M.fpl_auto ? (auto_row ? auto_row : 1) : M.fpl_top;
  top = (int)clamp(top, 1, std::fmax(1, nr - 9));
  float y = hy - 40;
  for (int i = top; i <= nr && i <= top + 10; i++) {
    const Row &r = rows[i - 1];
    if (r.disc) txt(X[0], y, "*NO LINK*", 20, CA_);
    else {
      const Item &it = IT(r.k);
      bool act = r.k == ti;
      const C3 &col = act ? CM_ : (ti && r.k < ti) ? CD_ : CW_;
      txt(X[0], y, it.w.id.c(), 22, col);
      if (has(r.dtk)) txt(X[1], y, fmt_crs(r.dtk), 22, col);
      if (has(r.dist)) txt(X[2], y, fmt_dist(r.dist), 22, col);
      if (has(r.ete)) txt(X[3], y, fmt_time(r.ete), 22, col);
      if (it.alt.has()) txt(X[4], y, fmt_cons(it.alt, FPL.ta), 20, CC_);
    }
    y -= 40;
  }
  data_blocks(M, range_nm(), lab, true);
}

// MENU / DATA FIELDS (uns_mfd.lua MENU_ITEMS, DF_ORDER names)
static const char *DF_NAME[24] = {"UTC", "ETA", "ETE", "SAT", "OAT", "TAT", "ISA", "TGT", "VSR", "TOD/VDEV", "TOD", "VDEV",
                                  "V/S", "GS", "TAS", "MACH", "WIND", "DTK", "TRK", "XTK", "BRG", "DIS", "FOB", "(BLANK)"};
static const char *DF_SLOT[8] = {"CENTER 1", "CENTER 2", "CENTER 3", "CENTER 4", "RIGHT 1", "RIGHT 2", "RIGHT 3", "RIGHT 4"};
static void draw_df_menu(const clicks::MfdState &M) {
  const float rh = 30; const int n = 10;
  float x0 = 130, w = 508, h = 70 + n * rh, y0 = std::floor((MH - h) / 2);
  g::rect(x0, y0, w, h, g::rgba(0.02f * B, 0.03f * B, 0.05f * B, 0.96f));
  box(x0, y0, w, h, CW_, 2);
  txt(x0 + w / 2, y0 + h - 28, "INSET DATA FIELDS", 20, CW_, g::CENTER);
  char v[40];
  for (int i = 1; i <= n; i++) {
    float y = y0 + h - 40 - i * rh;
    bool sel = i == M.dfcur;
    if (sel) box(x0 + 12, y - 6, w - 24, 26, M.dfedit ? CM_ : CC_, 2);
    if (i <= 8) {
      txt(x0 + 26, y, DF_SLOT[i - 1], 17, sel ? CC_ : CW_);
      int id = M.df[i - 1];
      const char *nm = (id >= 0 && id < 24) ? DF_NAME[id] : "?";
      if (sel && M.dfedit) std::snprintf(v, sizeof v, "< %s >", nm); else std::snprintf(v, sizeof v, "%s", nm);
      txt(x0 + w - 26, y, v, 17, (sel && M.dfedit) ? CM_ : (id == 23 ? CD_ : CG_), g::RIGHT);
    } else txt(x0 + 26, y, i == 9 ? "RESET DEFAULTS" : "BACK", 17, sel ? CC_ : CW_);
  }
  txt(x0 + w / 2, y0 + 10, M.dfedit ? "UP/DOWN: ITEM   SEL: SET" : "UP/DOWN: SLOT   SEL: EDIT", 14, CD_, g::CENTER);
}
static void draw_menu(const clicks::MfdState &M) {
  if (M.dfmenu) { draw_df_menu(M); return; }
  static const char *IT_[16] = {"SCREEN BRIGHT", "TERRAIN BRIGHT", "TURN CURVES", "HOLD PATTERNS", "RANGE RINGS", "WIND VECTOR",
                                "AIRPORTS", "VOR", "NDB", "ALT CONSTRAINTS", "TRAFFIC ALT", "DATA INSET", "DATA FIELDS",
                                "TR TERRAIN PREDICT", "TR AURAL ALERTS", "EXIT"};
  const float rh = 28;
  float x0 = 130, w = 508, h = 46 + 16 * rh, y0 = std::floor((MH - h) / 2);
  g::rect(x0, y0, w, h, g::rgba(0.02f * B, 0.03f * B, 0.05f * B, 0.96f));
  box(x0, y0, w, h, CW_, 2);
  txt(x0 + w / 2, y0 + h - 28, "MAP SETUP", 20, CW_, g::CENTER);
  char v[16];
  auto onoff = [](bool b) { return b ? "ON" : "OFF"; };
  for (int i = 1; i <= 16; i++) {
    float y = y0 + h - 34 - i * rh;
    bool sel = i == M.cur;
    if (sel) box(x0 + 12, y - 6, w - 24, 25, CC_, 2);
    txt(x0 + 26, y, IT_[i - 1], 17, sel ? CC_ : CW_);
    const char *s = "";
    switch (i) {
      case 1: std::snprintf(v, sizeof v, "%d%%", (int)std::floor(m_brt.v() * 100 + 0.5)); s = v; break;
      case 2: std::snprintf(v, sizeof v, "%d%%", (int)std::floor((M.terr_brt > 0 ? M.terr_brt : 1) * 100 + 0.5)); s = v; break;
      case 3: s = onoff(M.curves); break;
      case 4: s = onoff(M.holds); break;
      case 5: s = onoff(M.rings); break;
      case 6: s = onoff(M.wind); break;
      case 7: s = onoff(M.apt); break;
      case 8: s = onoff(M.vor); break;
      case 9: s = onoff(M.ndb); break;
      case 10: s = onoff(M.cons); break;
      case 11: s = M.tfc == 0 ? "NORM" : M.tfc == 1 ? "ABOVE" : "BELOW"; break;
      case 12: s = onoff(M.inset); break;
      case 13: s = ">"; break;
      case 14: case 15: s = !M.trp_found ? "N/A" : onoff(i == 14 ? M.tr_pred : M.tr_aural); break;
      default: break;
    }
    bool dim = !std::strcmp(s, "OFF") || !std::strcmp(s, "N/A");
    txt(x0 + w - 26, y, s, 17, dim ? CD_ : CG_, g::RIGHT);
  }
}
static const C3 BLUE_ = {0.15f, 0.3f, 1};
static void page_test() {
  g::rect(0, 0, MW, MH, BLACK);
  const C3 *cols[8] = {&CW_, &CY_, &CC_, &CG_, &CM_, &CR_, &CA_, &BLUE_};
  float bw = MW / 8;
  for (int i = 0; i < 8; i++) g::rect(i * bw, MH - 200, bw, 120, c(*cols[i]));
  for (int i = 0; i <= 15; i++) { float v = i / 15.f; g::rect(i * MW / 16, 120, MW / 16, 80, g::rgba(v * B, v * B, v * B, 1)); }
  txt(MW / 2, 300, "MFD-640  SELF TEST", 26, CW_, g::CENTER);
  txt(MW / 2, 262, "SW 1043-0410  DISPLAY OK", 20, CG_, g::CENTER);
  char b[80];
  std::snprintf(b, sizeof b, "FMS%d %s   TCAS OK   WXR %s", mfd_src_id(), POS.valid ? "OK" : "FAIL", m_xpwx.v() >= 1 ? "OK" : "STBY");
  txt(MW / 2, 236, b, 20, CG_, g::CENTER);
  box(4, 4, MW - 8, MH - 8, CW_, 2);
}
static void boot_grid(const C3 &col, int step) {
  g::rect(0, 0, MW, MH, BLACK);
  g::Col cl = c(col, 0.9f);
  for (int x = 0; x <= MW; x += step) g::line((float)x, 0, (float)x, MH, cl);
  for (int y = 0; y <= MH; y += step) g::line(0, (float)y, MW, (float)y, cl);
  g::line(MW / 2 - 40, MH / 2, MW / 2 + 40, MH / 2, cl, 3); g::line(MW / 2, MH / 2 - 40, MW / 2, MH / 2 + 40, cl, 3);
  g::circle(MW / 2, MH / 2, MH / 2 - 8, false, cl);
  box(2, 2, MW - 4, MH - 4, col, 3);
}
static void boot_checker(bool inv) {
  const int n = 48;
  g::rect(0, 0, MW, MH, inv ? c(CW_) : BLACK);
  g::Col wc = inv ? BLACK : c(CW_);
  for (int j = 0; j < MH / n; j++) for (int i = 0; i < MW / n; i++) if ((i + j) % 2 == 0) g::rect((float)i * n, (float)j * n, n, n, wc);
}
static void boot_bars() {
  g::rect(0, 0, MW, MH, BLACK);
  const C3 *cols[8] = {&CW_, &CY_, &CC_, &CG_, &CM_, &CR_, &CA_, &BLUE_};
  float bw = MW / 8;
  for (int i = 0; i < 8; i++) g::rect(i * bw, 200, bw, MH - 200, c(*cols[i]));
  for (int i = 0; i <= 15; i++) { float v = i / 15.f; g::rect(i * MW / 16, 60, MW / 16, 120, g::rgba(v * B, v * B, v * B, 1)); }
}
static void bput(float col, float r, const char *s, const C3 &cc, float size = 24) {
  float cw = MW / 32, y = MH - 34 - r * 30 - (r >= 5 ? 18 : 0);
  char t[2] = {0, 0};
  for (int i = 0; s[i]; i++) if (s[i] != ' ') { t[0] = s[i]; g::text(MF, (col + i - 0.5f) * cw, y, t, size, c(cc), g::CENTER); }
}
static void bctr(float r, const char *s, const C3 &cc, float size = 24) { bput((float)((32 - (int)std::strlen(s)) / 2 + 1), r, s, cc, size); }
static void page_boot(const clicks::MfdState &M) {
  static const float BOOT_SLOW = 1.8f;
  float t = (float)M.boot / BOOT_SLOW;
  if (t < 0.7f) { g::rect(0, 0, MW, MH, BLACK); return; }
  if (t < 3.0f) {
    static const C3 F[5] = {{1, 0.08f, 0.06f}, {0.10f, 1, 0.16f}, {0.12f, 0.22f, 1}, {1, 1, 1}, {0, 0, 0}};
    int i = (int)std::floor((t - 0.7f) / 0.45f); if (i > 4) i = 4;
    g::rect(0, 0, MW, MH, c(F[i])); return;
  }
  if (t < 4.2f) { boot_grid(CW_, 48); return; }
  if (t < 5.4f) { boot_checker(t >= 4.8f); return; }
  if (t < 6.6f) { boot_bars(); return; }
  g::rect(0, 0, MW, MH, BLACK);
  float cw = MW / 32;
  bctr(1, "MFD", CW_, 28);
  bctr(2, "MFD MULTIFUNCTION DISPLAY", CC_, 22);
  bctr(3, "P/N 1043-0410   S/W 04.10", CG_, 22);
  box(cw * 2, MH - 34 - 4 * 30 - 8, MW - cw * 4, 2, CD_, 1);
  bput(3, 5, "POWER-UP BUILT-IN TEST", CA_);
  static const char *ITEMS[7] = {"DISPLAY HEAD", "SYMBOL GENERATOR", "VIDEO MEMORY", "PROGRAM CRC", "ARINC 429 FMS BUS", "WX VIDEO INPUT", "TCAS BUS"};
  char b[40];
  for (int i = 1; i <= 7; i++) {
    float ti = 6.8f + i * 0.32f;
    if (t < ti - 0.25f) continue;
    int n = (int)std::strlen(ITEMS[i - 1]);
    std::snprintf(b, sizeof b, "%s ", ITEMS[i - 1]);
    for (int k = 0; k < 22 - n && n + 1 + k < 39; k++) { b[n + 1 + k] = '.'; b[n + 2 + k] = 0; }
    bput(3, (float)(5 + i), b, CW_);
    bput(27, (float)(5 + i), t >= ti ? "PASS" : "----", t >= ti ? CG_ : CD_);
  }
  if (t < 9.4f) bctr(14, "SELF TEST IN PROGRESS", CA_);
  else {
    bctr(14, "SELF TEST PASSED", CG_);
    if (M.boot >= clicks::MFD_BOOT_END && std::fmod(os_clock(), 1.0) < 0.65) bctr(15.2f, "PRESS ANY KEY TO CONTINUE", CW_);
  }
}

static void draw_mfd(const clicks::MfdState &M) {
  if (!M.on) { g::rect(0, 0, MW, MH, g::rgba(0.012f, 0.014f, 0.016f, 1)); return; }
  B = (float)m_brt.v();
  const MfdScreen &S = avx::mfd_screen();
  bool booted = M.boot >= clicks::MFD_BOOT_END && M.boot_ack;
  g::clip(0, 0, MW, MH);
  MC.on = false;
  if (!booted) page_boot(M);
  else if (M.test_t > 0) page_test();
  else if (M.page == clicks::MFD_PLAN) page_plan(S, M);
  else if (M.page == clicks::MFD_FPL) page_fpl(M);
  else page_map(S, M);
  if (M.menu && booted && M.test_t <= 0) draw_menu(M);
  g::unclip();
}

static void draw() {
  if (show_gns.v() != 4) return;
  const clicks::MfdState &M = clicks::mfd_state();
  g::save();
  g::translate(OX, OY);
  {
    FmsWith w(mfd_src_id());
    draw_mfd(M);
  }
  if (M.on) { w::lcd(0, 0, MW, MH); w::glass(0, 0, MW, MH); }
  // edge guard (uns1.lua draw_inner): opaque black strips right of and below the MFD area
  g::rect(768, -16, 16, 592, BLACK);
  g::rect(0, -16, 784, 16, BLACK);
  g::restore();
}

T154_SCREEN(uns_mfd, scr::PANEL, 159, init, draw)

}  // namespace scr_uns_mfd
}  // namespace t154
