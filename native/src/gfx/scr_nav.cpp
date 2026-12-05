// Tu-154M native GFX: Kontur ND overlays and the radar test arcs.
//  nav_draw {2067,1660,500,400} (size 500 x 400): nav_draw.lua update() projection (FMS entries + approach points
//  tu154b2/custom/radio/app_*) -> nd_route_draw x2 ({0,0} capt, {500,0} FO: route line, stars, names) and
//  tcas_nd_draw x2 (TCAS targets). radar_test {1034,1270,666,513} (size 666 x 513): radar_test_draw x2 (capt {0,0},
//  FO {0,770}) = SASL drawArc rings + sweep.
// FMS entries: X-Plane sasl.getFMSEntryInfo has no core API yet; a provider can be set with scr::set_nd_fms()
// (requests_CORE_GFX.md GFX-2). Without one only the approach points are drawn. The xp154 "dirty trick" write of
// sim/cockpit2/autopilot/altitude_dial_ft (hides X-Plane's own map line) is X-Plane only and is not ported.
#include "screens.h"
#include "../sys/avx/avx_screens.h"
#include <cmath>
#include <cstdio>
#include <cstring>

namespace t154 {
namespace scr {
static const NdFms *gFms;
void set_nd_fms(const NdFms *f) { gFms = f; }
}  // namespace scr

namespace scr_nav {

static const int MAXP = 200;
struct P { float x, y; bool real; char name[24]; };
static P pts[MAXP];
static int n_fms, n_appr;

static int wp_img, wp_mag_img, verdana;
static int non_intr, prox_trf, ta_trf, ra_trf, blu_dn, yel_dn, red_dn, blu_up, yel_up, red_up;
static g::Ref plane_lat, plane_lon, true_hdg, n_app, range_c, range_f, brt_l, brt_r, nav_l, nav_r, mode_l, mode_r, taws_l,
    taws_r, tcas_l, tcas_al, tcas_r, tcas_ar, dist_l, dist_r, menu_l, menu_r, info_l, info_r, gps_dest, gps_dest_app,
    xpdr_mode;
static g::Ref sweep, wx_test, wx_mode, wx_l, wx_la, wx_r, wx_ra, radar_pow;

static void init() {
  wp_img = g::image_part(g::image("main_panel/nd_marks.png"), 36, 0, 36, 43);
  wp_mag_img = g::image_part(g::image("main_panel/nd_marks.png"), 0, 0, 36, 43);
  verdana = g::font("efb_win/fonts/Inter.ttf");
  int M = g::image("main_panel/tcas/tcas_marks.png");
  auto mk = [&](float x, float y, float w, float h) { return g::image_part(M, x, y, w, h); };
  non_intr = mk(333, 493, 18, 18); prox_trf = mk(358, 493, 18, 18); ta_trf = mk(384, 493, 18, 18); ra_trf = mk(407, 493, 18, 18);
  blu_dn = mk(433, 493, 9, 18); yel_dn = mk(445, 493, 9, 18); red_dn = mk(457, 493, 9, 18);
  blu_up = mk(470, 493, 9, 18); yel_up = mk(482, 493, 9, 18); red_up = mk(494, 493, 9, 18);
  plane_lat.bind("sim/flightmodel/position/latitude");
  plane_lon.bind("sim/flightmodel/position/longitude");
  true_hdg.bind("sim/flightmodel2/position/true_psi");
  n_app.bind("tu154b2/custom/radio/appr_n_waypoints");
  range_c.bind("sim/cockpit2/EFIS/map_range"); range_f.bind("sim/cockpit2/EFIS/map_range_copilot");
  brt_l.bind("sim/custom/kontur/kntr_1_brt_sw"); brt_r.bind("sim/custom/kontur/kntr_2_brt_sw");
  nav_l.bind("sim/custom/kontur/left_nav"); nav_r.bind("sim/custom/kontur/right_nav");
  mode_l.bind("sim/cockpit2/EFIS/map_mode"); mode_r.bind("sim/cockpit2/EFIS/map_mode_copilot");
  taws_l.bind("sim/custom/kontur/left_taws"); taws_r.bind("sim/custom/kontur/right_taws");
  tcas_l.bind("sim/custom/kontur/left_tcas"); tcas_al.bind("sim/custom/kontur/left_tcas_aux");
  tcas_r.bind("sim/custom/kontur/right_tcas"); tcas_ar.bind("sim/custom/kontur/right_tcas_aux");
  dist_l.bind("sim/custom/kontur/dist_mode_l"); dist_r.bind("sim/custom/kontur/dist_mode_r");
  menu_l.bind("sim/custom/kontur/left_nav_menu"); menu_r.bind("sim/custom/kontur/right_nav_menu");
  info_l.bind("sim/custom/kontur/left_info_page"); info_r.bind("sim/custom/kontur/right_info_page");
  gps_dest.bind("tu154b2/custom/radio/curr_wp"); gps_dest_app.bind("tu154b2/custom/radio/curr_wp_app");
  xpdr_mode.bind("tu154b2/custom/tcas/xpdr_int_mode");
  sweep.bind("sim/cockpit2/EFIS/EFIS_weather_sweep");
  wx_test.bind("sim/custom/kontur/left_wx_test");
  wx_mode.bind("sim/cockpit2/EFIS/EFIS_weather_mode");
  wx_l.bind("sim/custom/kontur/left_wx"); wx_la.bind("sim/custom/kontur/left_wx_aux");
  wx_r.bind("sim/custom/kontur/right_wx"); wx_ra.bind("sim/custom/kontur/right_wx_aux");
  radar_pow.bind("sim/custom/kontur/weather_lit");
}

// ---- nav_draw.lua update() -----------------------------------------------------------------------------------------
static const double D2R = M_PI / 180;
static double heading(double la1, double lo1, double la2, double lo2) {
  double a = la1 * D2R, b = lo1 * D2R, c = la2 * D2R, d = lo2 * D2R;
  return std::atan2(std::sin(d - b) * std::cos(c), std::cos(a) * std::sin(c) - std::sin(a) * std::cos(c) * std::cos(d - b)) / D2R;
}
static double hdg_diff(double want, double cur) {
  double e = cur - want;
  if (e > 180) e -= 360;
  if (e < -180) e += 360;
  return e;
}
static double distance(double la1, double lo1, double la2, double lo2) {
  double a = la1 * D2R, b = lo1 * D2R, c = la2 * D2R, d = lo2 * D2R;
  double av = std::sin(a) * std::sin(c) + std::cos(a) * std::cos(c) * std::cos(d - b);
  if (av > 1) av = 1;
  return std::acos(av) * 3440;
}
static void project(P &p, double ac_lat, double ac_lon, double th, double la, double lo) {
  double brg = hdg_diff(th, heading(ac_lat, ac_lon, la, lo));
  double dist = distance(ac_lat, ac_lon, la, lo);
  p.x = (float)(dist * std::sin(brg * D2R));
  p.y = (float)(dist * std::cos(brg * D2R));
}

static void update_points() {
  double th = true_hdg.v(), ac_lat = plane_lat.v(), ac_lon = plane_lon.v();
  n_fms = 0;
  if (scr::gFms && scr::gFms->count) {
    int n = scr::gFms->count();
    if (n > MAXP) n = MAXP;
    for (int i = 0; i < n; i++) {
      double la = 0, lo = 0; const char *nm = "";
      if (!scr::gFms->entry(i, &la, &lo, &nm)) { la = lo = 0; nm = ""; }
      P &p = pts[i];
      project(p, ac_lat, ac_lon, th, la, lo);
      p.real = std::fabs(la) > 0.0001 || std::fabs(lo) > 0.0001;
      snprintf(p.name, sizeof p.name, "%s", nm ? nm : "");
    }
    n_fms = n;
  }
  n_appr = (int)n_app.v();
  if (n_appr > 30) n_appr = 30;
  if (n_fms + n_appr > MAXP) n_appr = MAXP - n_fms;
  if (n_appr < 0) n_appr = 0;
  for (int i = 0; i < n_appr; i++) {   // Lua i = 1..n_appr reads wp_lat[i] (0-based slot i of the array)
    P &p = pts[n_fms + i];
    project(p, ac_lat, ac_lon, th, geta(DA_radio_app_lat, i + 1), geta(DA_radio_app_lon, i + 1));
    p.real = true;
    double ni = geta(DA_radio_app_names, i + 1), prev = geta(DA_radio_app_names, i), alt = geta(DA_radio_app_alt, i + 1);
    if (ni == prev) p.name[0] = 0;
    else if (ni != -1) p.name[0] = 0;   // sasl.getNavAidInfo(nav_ind[i]) name: no navaid DB API (GFX-2)
    else if (alt != 0) snprintf(p.name, sizeof p.name, "(%d)", (int)alt);
    else strcpy(p.name, "(INTC)");
  }
}

static double range_coef(int rs, double dm, bool wide) {
  double rc = rs == 1 ? 10 : rs == 2 ? 20 : rs == 3 ? 40 : rs == 4 ? 100 : rs == 5 ? 200 : 1;
  if (wide) rc = rs == 6 ? 320 : rs == 7 ? 640 : rc;
  return rc * (1 - 0.073 * dm) * 1.1;
}

// ---- nd_route_draw.lua -----------------------------------------------------------------------------------------------
static bool blocked(float x, float y, bool menu) {
  return y > 320 || (x > 360 && y > 250) || (x < 120 && y > 290) || y > 370 || x > 475 || x < 0 || y < 0 || (x < 130 && y < 66) ||
         (x > 70 && x < 390 && y > 140 && y < 250 && menu);
}
static void segment(float x1, float y1, float x2, float y2, bool menu, g::Col c) {
  float dx = x2 - x1, dy = y2 - y1, len = std::sqrt(dx * dx + dy * dy);
  if (len < 0.5f) return;
  int n = (int)std::ceil(len / 3);
  if (n > 2000) n = 2000;
  // runs of unblocked steps -> one line each (same pixels as the per-step drawWideLine)
  float px = x1, py = y1, sx = x1, sy = y1;
  bool pin = !blocked(px, py, menu), run = false;
  for (int k = 1; k <= n; k++) {
    float t = (float)k / n, qx = x1 + dx * t, qy = y1 + dy * t;
    bool qin = !blocked(qx, qy, menu);
    if (pin && qin) { if (!run) { sx = px; sy = py; run = true; } }
    else if (run) { g::line(sx, sy, px, py, c, 2.5f); run = false; }
    px = qx; py = qy; pin = qin;
  }
  if (run) g::line(sx, sy, px, py, c, 2.5f);
}

static void route(float ox, const g::Ref &rng, double brt, bool navon, int mode, double dm, bool menu) {
  int n = n_fms + n_appr, n_main = n - (int)n_app.v();
  if (n <= 0) return;
  g::save(); g::translate(ox, 0);
  double rc = range_coef((int)rng.v(), dm, true);
  float yoff = (float)(-4 + 130 * (mode == 5) + 21);
  g::Col mag = g::rgba(0.76f, 0.21f, 0.77f, (float)brt);
  if (navon && n > 1) {
    for (int i = 1; i < n; i++) {   // Lua i = 2..n (1-based)
      if (i == n_main || !pts[i - 1].real || !pts[i].real) continue;
      segment((float)(pts[i - 1].x / rc * 678 + 235 + 14.5), (float)(pts[i - 1].y / rc * 678 + yoff + 17),
              (float)(pts[i].x / rc * 678 + 235 + 14.5), (float)(pts[i].y / rc * 678 + yoff + 17), menu, mag);
    }
  }
  int gd = (int)gps_dest.v(), ga = (int)gps_dest_app.v();
  for (int k = 0; k < n; k++) {
    int i = k + 1;
    bool act = (i == gd && i <= n_main) || (i == ga + n_main + 1 && i > n_main);
    float x = (float)(pts[k].x / rc * 678 + 235), y = (float)(pts[k].y / rc * 678 + yoff);
    bool hide = blocked(x, y, menu) || !navon;
    bool hide_txt = y > 320 || (x > 320 && y > 250) || (x < 120 && y > 290) || y > 370 || x > 420 || x < 0 || y < 0 || !navon ||
                    (x < 130 && y < 66) || (x > 50 && x < 390 && y > 140 && y < 250 && menu);
    if (!hide) g::tex(act ? wp_mag_img : wp_img, x, y, 29, 34, g::rgba(1, 1, 1, (float)brt));
    if (!hide_txt && pts[k].name[0]) g::text(verdana, x + 29, y + 12, pts[k].name, 18, act ? mag : g::rgba(1, 1, 1, (float)brt));
  }
  g::restore();
}

// ---- tcas_nd_draw.lua ----------------------------------------------------------------------------------------------
static void tcas_nd(float ox, const g::Ref &rng, double brt, bool navon, int mode, double dm) {
  double xm = xpdr_mode.v();
  if (!(xm > 5 || xm == 4) || !navon) return;
  const avx::TcasScreen &S = avx::tcas_screen();
  double rc = range_coef((int)rng.v(), dm, false);
  g::Col wb = g::rgba(1, 1, 1, (float)brt);
  for (int i = 1; i < 20; i++) {
    const avx::TcasTarget &t = S.targets[i];
    if (t.mark == -1) continue;
    int img = t.mark == 1 ? prox_trf : t.mark == 2 ? ta_trf : t.mark > 2 ? ra_trf : non_intr;
    float x = (float)(t.x / 1852 / rc * 678 + 235) + ox, y = (float)(t.y / 1852 / rc * 678 - 4 + 130 * (mode == 5) + 21);
    float lx = x - ox;
    if (y > 320 || (lx > 360 && y > 250) || (lx < 120 && y > 290) || y > 370 || lx > 460 || lx < 5 || y < 0) continue;
    g::tex(img, x, y, 17, 17, wb);
    float above = t.z > 0 ? 1.f : t.z < 0 ? -1.f : 0.f;
    g::Col c = t.mark < 2 ? wb : t.mark == 2 ? g::rgba(1, 1, 0, (float)brt) : g::rgba(1, 0, 0, (float)brt);
    int dn = t.mark < 2 ? blu_dn : t.mark == 2 ? yel_dn : red_dn, up = t.mark < 2 ? blu_up : t.mark == 2 ? yel_up : red_up;
    g::text(verdana, x - 10, y + above * 18 + 2, t.text, 18, c);
    if (t.rate == -1) g::tex(dn, x + 24, y, 12, 17, wb);
    else if (t.rate == 1) g::tex(up, x + 24, y, 12, 17, wb);
  }
}

static void nav_draw() {
  update_points();
  g::translate(2067, 1660);
  double bl = brt_l.v() * (1 - info_l.v()), br = brt_r.v() * (1 - info_r.v());
  route(0, range_c, bl, nav_l.v() > 0 && taws_l.v() != 2, (int)mode_l.v(), dist_l.v(), menu_l.v() == 1);
  route(500, range_f, br, nav_r.v() > 0 && taws_r.v() != 2, (int)mode_r.v(), dist_r.v(), menu_r.v() == 1);
  tcas_nd(0, range_c, bl, tcas_l.v() + tcas_al.v() > 0, (int)mode_l.v(), dist_l.v());
  tcas_nd(500, range_f, br, tcas_r.v() + tcas_ar.v() > 0, (int)mode_r.v(), dist_r.v());
}

// ---- radar_test_draw.lua (666 x 513) -------------------------------------------------------------------------------
static void radar_test_one(int disp_range, float brt, int mode, double dm) {
  float angle = (float)(120 - (sweep.v() + 57) * 1.0526);
  double rc = 1 * (1 + 0.1 * dm);
  float off = mode == 5 ? 188.f : 0.f;
  if (disp_range == 1) rc = 40.0 / 8;
  else if (disp_range == 2) rc = 40.0 / 20 * 1.04 * (1 + 0.1 * dm);
  else if (disp_range == 4) { rc = 40.0 / 100 * 0.95 * (1 + 0.15 * dm); off -= 5; }
  else if (disp_range == 5) { rc = 40.0 / 200 * 0.95 * (1 + 0.15 * dm); off -= 5; }
  float r = (float)rc, cy = 35 + off;
  auto rings = [&]() {
    g::arc(336, cy, 292 * r, 230 * r, 30, 120, g::rgba(1, 1, 1, brt));
    g::arc(336, cy, 292 * r, 230 * r, 30, angle, g::rgba(1, 0, 1, brt));
  };
  auto outer = [&]() {
    g::arc(336, cy, 354 * r, 292 * r, 30, 120, g::rgba(1, 0, 0, brt));
    g::arc(336, cy, 416 * r, 354 * r, 30, 120, g::rgba(0.094f, 0.557f, 0.816f, brt));
    g::arc(336, cy, 416 * r, 354 * r, 30, angle, g::rgba(0.957f, 1, 0, brt));
    g::arc(336, cy, 478 * r, 416 * r, 30, 120, g::rgba(0.016f, 0.596f, 0.016f, brt));
  };
  bool test = wx_test.v() > 0;
  if (off == 0) {
    if (disp_range > 1) rings();
    if (disp_range > 2) outer();
    if (test) g::arc(336, cy, 292 * r * 0.5f, 230 * r * 0.33f, 30, 120, g::rgba(1, 0, 0, brt));
  } else {
    if (disp_range > 2) { rings(); outer(); }
    if (test && disp_range > 1) g::arc(336, cy, 292 * r * 0.5f, 230 * r * 0.33f, 30, 120, g::rgba(1, 0, 0, brt));
  }
}
static void radar_test() {
  if (wx_mode.v() != 0 || radar_pow.v() <= 0) return;
  g::translate(1034, 1270);
  if (wx_l.v() > 0 || wx_la.v() > 0) radar_test_one((int)range_c.v(), (float)brt_l.v(), (int)mode_l.v(), dist_l.v());
  if (wx_r.v() > 0 || wx_ra.v() > 0) {
    g::save(); g::translate(0, 770);
    radar_test_one((int)range_f.v(), (float)brt_r.v(), (int)mode_r.v(), dist_l.v());   // xp154: dist_mode_l on both
    g::restore();
  }
}

T154_SCREEN(nav_draw, scr::PANEL, 900, init, nav_draw)
T154_SCREEN(radar_test, scr::PANEL, 910, nullptr, radar_test)

}  // namespace scr_nav
}  // namespace t154
