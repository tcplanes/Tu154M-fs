// Tu-154M native EFB: Tablet launcher + Load and Balance app (efb_apps.lua APP_IMPL.eftab / APP_IMPL.load).
// Same datarefs as xp154 (tu154b2/custom/payload/*, sim/custom/t154_efb/*); LOAD NOW = the load_fast_btn pulse, whose
// effect lives in src/sys/efb/lb.cpp. MSFS has no Tablet: the launcher shows the "not installed" text and the iPad button.
#include <cmath>
#include <cstdlib>
#include "apps.h"

namespace t154 {
namespace efbg {
using namespace efb;

// ---- Tablet ----------------------------------------------------------------------------------------------------------------------
void app_eftab(float w, float h, int) {
  rect(0, 0, w, h, C.win_bg);
  float cx = w / 2;
  icon(IC_eftab, cx - 60, 30, 120);
  text(cx, 180, "Tablet", 34, true, TC, C.text);
  static Lines LL;
  wrap(L(TX_avt_missing), 20, false, fminf(w - 60, 620), LL);
  for (int n = 0; n < LL.n; n++) text(cx, 220 + (n + 1) * 28, LL.s[n], 20, false, TC, C.text2);
  float y = 240 + LL.n * 28 + 20, bw = fminf(w - 60, 440);
  BtnOpt o; o.primary = true; o.glyph = GL_image; o.disabled = true; o.id = hid("avt1");
  button(cx - bw / 2, y, bw, 54, L(TX_avt_open), nullptr, 0, 0, o);
  BtnOpt o2; o2.glyph = GL_send; o2.id = hid("avt2");
  button(cx - bw / 2, y + 66, bw, 54, L(TX_avt_ipad), [](const Hit &, float, float) {
    set(EDR("sim/custom/t154_efb/enabled"), 1);
    toast("Tablet", L(TX_avt_ipad_done), GL_info);
  }, 0, 0, o2);
  text(cx, y + 150, L(TX_avt_note), 17, false, TC, C.text3);
}

// ---- Load and Balance ---------------------------------------------------------------------------------------------------------------
#define PAY(n) EDR("tu154b2/custom/payload/" n)
#define TEFB(n) EDR("sim/custom/t154_efb/" n)
struct Zone { const char *name, *roman; int cap; };
static const Zone ZONES[5] = {{"zone_1", "I", 18}, {"zone_2", "II", 44}, {"zone_4", "IV", 48}, {"zone_5", "V", 42}, {"zone_6", "VI", 14}};
struct TankDef { const char *name, *label; float cap; int fuel_idx; };
static const TankDef TANKS[6] = {{"tank_3L", "3L", 5405, 5}, {"tank_2L", "2L", 9500, 3}, {"tank_1", "1", 3300, 0},
                                 {"tank_4", "4", 6595, 1}, {"tank_2R", "2R", 9500, 2}, {"tank_3R", "3R", 5405, 4}};
static D zone_id[5], tank_id[6];
static SimH m_fuel[6], m_st[9];   // 06/12 GitHub #5: sim rows - as EFB slots (dr) the page showed 0 kg in every tank
static bool ids_ok = false;
static void ids() {
  if (ids_ok) return;
  ids_ok = true;
  char b[96];
  for (int i = 0; i < 5; i++) { snprintf(b, sizeof b, "tu154b2/custom/payload/%s", ZONES[i].name); zone_id[i] = dr(b); }
  for (int i = 0; i < 6; i++) { snprintf(b, sizeof b, "tu154b2/custom/payload/%s", TANKS[i].name); tank_id[i] = dr(b); }
  for (int i = 0; i < 6; i++) m_fuel[i] = sim_h("sim/flightmodel/weight/m_fuel", i);
  for (int i = 0; i < 9; i++) m_st[i] = sim_h("sim/flightmodel/weight/m_stations", i);
}
static double SIMV(const char *n) { return sim(n); }   // draw-time sim reads (not in update())
static const double LIM_ZFW = 74000, LIM_TOW = 100000, LIM_LW = 80000;
static double lb_trip() { return get(TEFB("fc_main")) + get(PAY("nav_fuel")); }
static double lb_lw() { return get(TEFB("takeoff_weight")) - lb_trip(); }
static double cg2(double v) { return floor(v * 100 + 0.5) / 100; }
static const char *cg_flag(double v, double fwd) { return v < fwd ? "  FWD!" : v > 32 ? "  AFT!" : ""; }
static Col ref_cg_col(double v, double tow, double fwd) {
  if (v < fwd || v > 40 || (v > 32 && tow >= 80000)) return C.red;
  if (v > 32) return C.amber;
  return C.green;
}
struct WRow { const char *label, *value, *unit; Col col; bool has_col; };
static WRow wrow(const char *label, double v, double lim, const Col *col = nullptr) {
  bool over = lim > 0 && v > lim;
  WRow r{label, over ? fmt("%s  %s", fnum(v), L(TX_ld_over)) : fnum(v), L(TX_kg), over ? C.red : (col ? *col : C.text), over || col};
  return r;
}
static WRow vrow(const char *label, const char *v, const char *unit, const Col *col = nullptr) { return WRow{label, v, unit, col ? *col : C.text, col != nullptr}; }

static void draw_cg_chart(float x, float y, float w, float h, const float (*pts)[2], const char *const *labs, const Col *cols_, int n) {
  card(x, y, w, h, L(TX_ld_cg_chart));
  float px = x + 70, py = y + 50, pw = w - 100, ph = h - 100;
  const float m0 = 50, m1 = 105, c0 = 14, c1 = 42;
  auto X = [&](float c) { return px + (c - c0) / (c1 - c0) * pw; };
  auto Y = [&](float m) { return py + ph - (m - m0) / (m1 - m0) * ph; };
  rect(X(18), py, X(32) - X(18), ph, rgba(0.13f, 0.70f, 0.30f, 0.10f));
  rect(X(32), Y(80), X(40) - X(32), Y(m0) - Y(80), rgba(0.85f, 0.55f, 0.0f, 0.08f));
  for (int c = 15; c <= 40; c += 5) { rect(X((float)c), py, 1, ph, C.line2); textf(X((float)c), py + ph + 16, 15, false, TC, C.text3, "%d", c); }
  for (int m = 50; m <= 100; m += 10) { rect(px, Y((float)m), pw, 1, C.line2); textf(px - 8, Y((float)m), 15, false, TR, C.text3, "%d", m); }
  text(px + pw, py + ph + 36, "% MAC", 15, false, TR, C.text3);
  text(px - 8, py - 2, L(TX_t), 15, false, TR, C.text3);
  frame(X(18), py, X(32) - X(18), ph, rgba(0.13f, 0.70f, 0.30f, 0.6f), 1);
  rect(X(21), py, 2, ph, rgba(0.85f, 0.55f, 0.0f, 0.7f));
  text(X(21) + 6, py + 12, "TO", 14, true, TL, rgba(0.85f, 0.55f, 0.0f));
  bool prev = false; float qx = 0, qy = 0;
  for (int k = 0; k < n; k++) {
    if (pts[k][0] > 1 && pts[k][1] > 1) {
      float x2 = X(fmaxf(c0, fminf(c1, pts[k][0]))), y2 = Y(fmaxf(m0, fminf(m1, pts[k][1])));
      if (prev) line(qx, qy, x2, y2, 2, C.text2);
      circle(x2, y2, 8, cols_[k]); text(x2 + 12, y2 + 2, labs[k], 15, true, TL, cols_[k]);
      prev = true; qx = x2; qy = y2;
    }
  }
}
static float mac_card(float x, float y, float w) {
  float h = 196;
  card(x, y, w, h, L(TX_ld_cg_chart));
  double cz = get(TEFB("cax_nf")), ct = get(TEFB("cax_to"));
  float sx = x + 24, sw = w - 48;
  auto X = [&](double v) { return sx + (float)((fmax(14, fmin(42, v)) - 14) / 28) * sw; };
  double tow = get(TEFB("takeoff_weight"));
  for (int k = 0; k < 2; k++) {
    float yy = y + 52 + k * 66;
    double v = k == 0 ? cz : ct, lo = k == 0 ? 18 : 21, hi = 32;
    Col base = k == 0 ? C.accent : C.amber;
    Col col = ref_cg_col(v, tow, lo);
    bool ok = !(col.r == C.red.r && col.g == C.red.g && col.b == C.red.b);
    text(sx, yy + 12, k == 0 ? "ZFW" : "TOW", 17, true, TL, C.text2);
    text(x + w - 24, yy + 12, fmt("%s %% MAC", fnum(cg2(v), 2)), 20, true, TR, col);
    rrect(sx, yy + 30, sw, 12, 6, rgba(0.86f, 0.87f, 0.89f));
    rect(X(lo), yy + 30, X(hi) - X(lo), 12, rgba(0.13f, 0.70f, 0.30f, 0.45f));
    float mx = X(v);
    float tri[6] = {mx - 9, yy + 24, mx + 9, yy + 24, mx, yy + 38};
    poly(tri, 3, ok ? base : C.red);
    rect(mx - 1.5f, yy + 30, 3, 14, ok ? base : C.red);
  }
  for (int v = 15; v <= 40; v += 5) textf(X(v), y + h - 14, 14, false, TC, C.text3, "%d", v);
  return h;
}
static float summary_card(float x, float y, float w, const WRow *rows, int n) {
  float h = 50 + n * 40.f;
  card(x, y, w, h, L(TX_ld_sheet));
  for (int k = 0; k < n; k++) row(x + 18, y + 44 + k * 40, w - 36, rows[k].label, rows[k].value, rows[k].unit, rows[k].has_col ? &rows[k].col : nullptr, k == n - 1);
  return h;
}
static void zone_seat(const Hit &h, float, float) {
  D id = zone_id[h.a];
  int count = (int)floor(get(id));
  set(id, h.b == count ? h.b - 1 : h.b);
}
static void zone_block(float x, float y, float w, float h, int zi, int count) {
  int cap = ZONES[zi].cap, ncols = (cap + 5) / 6;
  float cs = fminf((w - 8) / ncols, (h - 8) / 6);
  float gx = x + (w - ncols * cs) / 2, gy = y + (h - 6 * cs) / 2;
  int n = 0;
  for (int c = 1; c <= ncols; c++)
    for (int r = 1; r <= 6; r++) {
      n++;
      if (n > cap) continue;
      float sx = gx + (c - 1) * cs + 1.5f, sy = gy + (r - 1) * cs + 1.5f;
      rrect(sx, sy, cs - 3, cs - 3, fmaxf(2, cs * 0.22f), n <= count ? C.accent : rgba(0.82f, 0.84f, 0.88f));
      hit(sx - 1, sy - 1, cs, cs, zone_seat, zi, n);
    }
}
static Step ZSTEP[5], INSTEP[6], TSTEP[6];
static void hold_down(const Hit &h, float px, float) {
  float max = h.b == 1 ? 12900.f : 10400.f;
  set(h.b == 1 ? PAY("cargo_1") : PAY("cargo_2"), floor(fmax(0, fmin(1, px / h.w)) * max / 100 + 0.5) * 100);
}
static void load_fast(const Hit &, float, float) { pulse(PAY("load_fast_btn")); toast(L(TX_app_load), L(TX_ld_fast_done), GL_check); }
static void load_slow(const Hit &h, float, float) {
  pulse(EDR("sim/custom/payload/load_slow_btn_new"));
  if (!h.a) toast(L(TX_app_load), L(TX_ld_slow_done), GL_info);
}
static float load_payload(float w) {
  ids();
  float y = 16, cw = w - 40, ch = 330;
  card(20, y, cw, ch, L(TX_ld_cabin));
  float fx = 40, fy = y + 72, fw = cw - 40, fh = 150;
  Col hull = rgba(0.95f, 0.96f, 0.97f);
  rrect(fx + fh * 0.30f, fy, fw - fh * 0.30f - 40, fh, fh * 0.42f, hull);
  float nose[10] = {fx, fy + fh * 0.62f, fx + fh * 0.18f, fy + fh * 0.18f, fx + fh * 0.55f, fy, fx + fh * 0.55f, fy + fh, fx + fh * 0.18f, fy + fh};
  poly(nose, 5, hull);
  float wind[8] = {fx + fh * 0.16f, fy + fh * 0.22f, fx + fh * 0.38f, fy + fh * 0.12f, fx + fh * 0.40f, fy + fh * 0.30f, fx + fh * 0.20f, fy + fh * 0.36f};
  poly(wind, 4, rgba(0.20f, 0.24f, 0.32f));
  float tail[8] = {fx + fw - 40, fy + fh * 0.1f, fx + fw, fy + fh * 0.30f, fx + fw, fy + fh * 0.62f, fx + fw - 40, fy + fh * 0.9f};
  poly(tail, 4, hull);
  rect(fx + fh * 0.45f, fy + fh * 0.70f, fw - fh * 0.45f - 30, 2, rgba(0.15f, 0.30f, 0.60f, 0.5f));
  float x0 = fx + fh * 0.62f, x1 = fx + fw - 70, gap = 0.06f;
  int caps = 0; for (auto &z : ZONES) caps += z.cap;
  float span = (x1 - x0) * (1 - gap), zx = x0;
  for (int k = 0; k < 5; k++) {
    float zw = span * ZONES[k].cap / caps;
    int cnt = (int)floor(get(zone_id[k]));
    rect(zx + 2, fy + 8, zw - 4, fh * 0.58f, rgba(1, 1, 1, 0.55f));
    zone_block(zx + 2, fy + 8, zw - 4, fh * 0.58f, k, cnt);
    text(zx + zw / 2, fy - 16, fmt("%s   %d/%d", ZONES[k].roman, cnt, ZONES[k].cap), 17, true, TC, cnt > 0 ? C.accent : C.text2);
    ZSTEP[k] = Step{zone_id[k], 1, 0, (float)ZONES[k].cap};
    step_btns(zx + zw / 2 - 46, fy + fh + 12, 44, 38, &ZSTEP[k], hid("zm", k), hid("zp", k));
    zx += zw;
    if (k == 1) {
      float gw = (x1 - x0) * gap;
      rect(zx + 3, fy + 8, gw - 6, fh * 0.58f, rgba(0.98f, 0.93f, 0.80f));
      text(zx + gw / 2, fy + 8 + fh * 0.29f, "K", 18, true, TC, C.amber);
      zx += gw;
    }
  }
  float hz = x1 - x0;
  for (int hh = 1; hh <= 2; hh++) {
    float hx = hh == 1 ? x0 + hz * 0.02f : x0 + hz * 0.56f, hw = hh == 1 ? hz * 0.40f : hz * 0.36f, max = hh == 1 ? 12900.f : 10400.f;
    double v = get(hh == 1 ? PAY("cargo_1") : PAY("cargo_2"));
    float hy = fy + fh * 0.72f;
    rrect(hx, hy, hw, fh * 0.22f, 4, rgba(0.86f, 0.87f, 0.89f));
    rrect(hx, hy, hw * fminf(1, (float)v / max), fh * 0.22f, 4, rgba(0.80f, 0.55f, 0.15f, 0.85f));
    text(hx + hw / 2, hy + fh * 0.11f, fmt("%s %d  %s %s", L(TX_ld_hold), hh, fnum(v), L(TX_kg)), 15, true, TC, C.text);
    Hit &r = hit(hx, hy, hw, fh * 0.22f);
    r.b = hh; r.down = hold_down;
  }
  text(40, y + ch - 18, L(TX_ld_cabin_hint), 15, false, TL, C.text3);
  y += ch + 16;
  bool wide = w >= 1000;
  float lw = wide ? floorf((cw - 20) * 0.55f) : cw, rx = wide ? 40 + lw : 20, rw = wide ? cw - lw - 20 : cw;
  static Lines hint;
  wrap(L(TX_ld_ref_hint), 15, false, lw - 36, hint);
  static const struct { const char *n; int tx; float st, lo, hi; bool kg; } IN[6] = {
    {"tu154b2/custom/payload/cargo_1", TX_ld_hold1, 100, 0, 12900, true}, {"tu154b2/custom/payload/cargo_2", TX_ld_hold2, 100, 0, 10400, true},
    {"tu154b2/custom/payload/kitchens", TX_ld_galley, 10, 0, 500, true}, {"tu154b2/custom/payload/various", TX_ld_various, 10, 50, 500, true},
    {"tu154b2/custom/payload/crew_num", TX_ld_crew, 1, 3, 5, false}, {"tu154b2/custom/payload/cabin_num", TX_ld_cabin_crew, 1, 0, 7, false}};
  static D in_id[6]; static bool in_ok = false;
  if (!in_ok) { for (int k = 0; k < 6; k++) in_id[k] = dr(IN[k].n); in_ok = true; }
  float qh = 108 + 6 * 48 + 56 + hint.n * 20 + 16;
  card(20, y, lw, qh, L(TX_ld_presets));
  const char *labs[5] = {L(TX_ld_empty), "25%", "50%", "75%", "100%"};
  float pw = (lw - 36 - 4 * 8) / 5;
  for (int k = 0; k < 5; k++) { BtnOpt o; o.id = hid("pp", k); button(38 + k * (pw + 8), y + 50, pw, 46, labs[k], [](const Hit &h, float, float) { lb_preset(h.a); }, k, 0, o); }
  for (int n = 0; n < 6; n++) {
    float yy = y + 108 + n * 48;
    text(38, yy + 20, fit(L((Tx)IN[n].tx), 18, false, lw - 300), 18, false, TL, C.text);
    INSTEP[n] = Step{in_id[n], IN[n].st, IN[n].lo, IN[n].hi};
    stepper_dr(lw - 250, yy, 230, fnum(get(in_id[n])), IN[n].kg ? L(TX_kg) : "", &INSTEP[n], 40);
  }
  float by = y + 108 + 6 * 48 + 4, bw = (lw - 48) / 2;
  { BtnOpt o; o.primary = true; o.id = hid("lf"); button(38, by, bw, 44, L(TX_ld_fast), load_fast, 0, 0, o); }
  { BtnOpt o; o.id = hid("ls"); button(50 + bw, by, bw, 44, L(TX_ld_slow), load_slow, 0, 0, o); }
  for (int n = 0; n < hint.n; n++) text(38, by + 66 + n * 20, hint.s[n], 15, false, TL, C.text3);
  float ry = wide ? y : y + qh + 16;
  float mh = mac_card(rx, ry, rw);
  WRow rows[4] = {vrow(L(TX_ld_r_pax), fmt("%s / %s", fnum(get(TEFB("pass_count"))), fnum(get(TEFB("pass_weight")))), L(TX_kg)),
                  vrow(L(TX_ld_r_cargo), fnum(get(TEFB("cargo_weight"))), L(TX_kg)),
                  wrow(L(TX_ld_r_zfw), floor(get(TEFB("nofuel_weight")) / 10) * 10, LIM_ZFW, &C.accent),
                  wrow(L(TX_ld_r_tow), get(TEFB("takeoff_weight")), LIM_TOW)};
  float sh = summary_card(rx, ry + mh + 16, rw, rows, 4);
  if (get(EDR("sim/custom/start_smooth_loading")) == 1) {
    rrect(20, y - 10, cw, 6, 3, C.line);
    rrect(20, y - 10, cw * (float)fmax(0, fmin(1, get(EDR("sim/custom/pax_req")) / 100)), 6, 3, C.accent);
  }
  return fmaxf(y + qh, ry + mh + 16 + sh) + 20;
}

static float FUEL_CUSTOM = 20000;
static float load_fuel(float w) {
  ids();
  float y = 16, cw = w - 40, dh = 300;
  card(20, y, cw, dh, L(TX_ld_tanks));
  float k = fminf((cw - 60) / 40, (dh - 70) / 17);
  float cx = 20 + cw / 2, top = y + 60 - 17.5f * k;
  auto P2 = [&](const float *in, int n, float *out) { for (int i = 0; i < n; i++) { out[2 * i] = cx + in[2 * i] * k; out[2 * i + 1] = top + in[2 * i + 1] * k; } };
  Col wing = rgba(0.88f, 0.89f, 0.92f), bodyc = rgba(0.95f, 0.96f, 0.97f);
  float q[16];
  { const float a[8] = {-1.9f, 19.5f, -18.7f, 31.2f, -18.7f, 33.2f, -1.9f, 28.0f}; P2(a, 4, q); poly(q, 4, wing); }
  { const float a[8] = {1.9f, 19.5f, 18.7f, 31.2f, 18.7f, 33.2f, 1.9f, 28.0f}; P2(a, 4, q); poly(q, 4, wing); }
  rect(cx - 1.9f * k, top + 17.5f * k, 3.8f * k, 14 * k, bodyc);
  auto LE = [](float s) { return 19.5f + (s - 1.9f) * 11.7f / 16.8f; };
  auto TE = [](float s) { return 28.0f + (s - 1.9f) * 5.2f / 16.8f; };
  Col blue = rgba(0.16f, 0.55f, 0.85f, 0.9f);
  auto frac = [&](int ti) { return (float)fmax(0, fmin(1, get(tank_id[ti]) / TANKS[ti].cap)); };
  auto wing_tank = [&](float side, float s1, float s2, float f) {
    float a[8] = {s1 * side, LE(s1), s2 * side, LE(s2), s2 * side, TE(s2), s1 * side, TE(s1)};
    P2(a, 4, q); poly(q, 4, rgba(0.78f, 0.82f, 0.88f));
    if (f > 0.005f) {
      float s3 = s1 + (s2 - s1) * f;
      float b[8] = {s1 * side, LE(s1), s3 * side, LE(s3), s3 * side, TE(s3), s1 * side, TE(s1)};
      P2(b, 4, q); poly(q, 4, blue);
    }
  };
  // TANKS order: 3L 2L 1 4 2R 3R
  wing_tank(-1, 2.1f, 9.0f, frac(1)); wing_tank(1, 2.1f, 9.0f, frac(4));
  wing_tank(-1, 9.2f, 16.0f, frac(0)); wing_tank(1, 9.2f, 16.0f, frac(5));
  auto body_tank = [&](float y1, float y2, float f) {
    rect(cx - 1.6f * k, top + y1 * k, 3.2f * k, (y2 - y1) * k, rgba(0.78f, 0.82f, 0.88f));
    if (f > 0.005f) rect(cx - 1.6f * k, top + (y2 - (y2 - y1) * f) * k, 3.2f * k, (y2 - y1) * f * k, blue);
  };
  body_tank(19.8f, 23.6f, frac(2)); body_tank(23.9f, 27.6f, frac(3));
  static const float LAB[6][2] = {{-12.6f, 28.2f}, {-5.6f, 25.3f}, {0, 21.7f}, {0, 25.8f}, {5.6f, 25.3f}, {12.6f, 28.2f}};
  static char tips[6][160];
  for (int i = 0; i < 6; i++) {
    float px = cx + LAB[i][0] * k, py = top + LAB[i][1] * k;
    text(px, py - 9, TANKS[i].label, 17, true, TC, C.text);
    text(px, py + 11, fnum(get(tank_id[i])), 14, false, TC, C.text2);
    snprintf(tips[i], sizeof tips[i], "%s %s: %s / %s %s  (%s %s)", L(TX_ld_tank), TANKS[i].label, fnum(get(tank_id[i])), fnum(TANKS[i].cap), L(TX_kg),
             L(TX_ld_fuel_onboard), fnum(sim(m_fuel[TANKS[i].fuel_idx])));
    hit(px - 40, py - 22, 80, 44).tip = tips[i];
  }
  text(40, y + dh - 16, L(TX_ld_tank_legend), 15, false, TL, C.text3);
  y += dh + 16;
  float tw = (cw - 5 * 10) / 6;
  for (int i = 0; i < 6; i++) {
    float tx = 20 + i * (tw + 10);
    card(tx, y, tw, 138, nullptr);
    text(tx + tw / 2, y + 22, fmt("%s %s", L(TX_ld_tank), TANKS[i].label), 17, true, TC, C.text);
    text(tx + tw / 2, y + 50, fnum(get(tank_id[i])), 20, true, TC, C.accent);
    text(tx + tw / 2, y + 74, fmt("%s %s", fnum(sim(m_fuel[TANKS[i].fuel_idx])), L(TX_ld_fuel_onboard_s)), 13, false, TC, C.text3);
    TSTEP[i] = Step{tank_id[i], 25, 0, TANKS[i].cap};
    BtnOpt o; o.glyph = GL_minus; o.gs = 18; o.rep = true; o.id = hid("tm", i);
    Hit *a = button(tx + 8, y + 90, tw / 2 - 12, 38, "", step_dec, 0, 0, o); if (a) a->p = &TSTEP[i];
    o.glyph = GL_plus; o.id = hid("tp", i);
    Hit *b = button(tx + tw / 2 + 4, y + 90, tw / 2 - 12, 38, "", step_inc, 0, 0, o); if (b) b->p = &TSTEP[i];
  }
  y += 138 + 16;
  bool wide = w >= 1000;
  float lw = wide ? floorf((cw - 20) * 0.55f) : cw, rx = wide ? 40 + lw : 20, rw = wide ? cw - lw - 20 : cw;
  card(20, y, lw, 262, L(TX_ld_fuel_plan));
  const char *labs[5] = {"15 t", "20 t", "25 t", L(TX_ld_full), L(TX_ld_current)};
  float pw = (lw - 36 - 4 * 8) / 5;
  for (int kk = 0; kk < 5; kk++) {
    BtnOpt o; o.id = hid("fp", kk);
    button(38 + kk * (pw + 8), y + 50, pw, 46, labs[kk], [](const Hit &h, float, float) {
      static const double KG[4] = {15000, 20000, 25000, 99999};
      if (h.a < 4) fuel_request(KG[h.a]); else { run_command_name("t154_efb/x/fuel_current", BEGIN); run_command_name("t154_efb/x/fuel_current", END); }
    }, kk, 0, o);
  }
  text(38, y + 128, L(TX_ld_custom), 18, false, TL, C.text);
  stepper(lw - 410, y + 108, 230, fnum(FUEL_CUSTOM), L(TX_kg), [](const Hit &, float, float) { FUEL_CUSTOM = fmaxf(3000, fminf(39700, FUEL_CUSTOM - 500)); },
          [](const Hit &, float, float) { FUEL_CUSTOM = fmaxf(3000, fminf(39700, FUEL_CUSTOM + 500)); }, 0, 0, 40);
  { BtnOpt o; o.primary = true; o.id = hid("fdist"); button(lw - 168, y + 108, 150, 40, L(TX_ld_distribute), [](const Hit &, float, float) { fuel_request(FUEL_CUSTOM); }, 0, 0, o); }
  { BtnOpt o; o.id = hid("flc"); button(38, y + 160, lw - 36, 40, fmt("%s  (%s %s)", L(TX_ld_load_calc), fnum(get(TEFB("fc_full"))), L(TX_kg)),
                                         [](const Hit &, float, float) { fuel_request(get(TEFB("fc_full"))); }, 0, 0, o); }
  float bw = (lw - 48) / 2;
  { BtnOpt o; o.primary = true; o.id = hid("lf2"); button(38, y + 210, bw, 42, L(TX_ld_fast), load_fast, 0, 0, o); }
  { BtnOpt o; o.id = hid("ls2"); button(50 + bw, y + 210, bw, 42, L(TX_ld_slow), load_slow, 1, 0, o); }
  float ry = wide ? y : y + 278;
  float mh = mac_card(rx, ry, rw);
  double plan = 0;
  for (int i = 0; i < 6; i++) plan += get(tank_id[i]);
  // GitHub #5 (06/12): below 33 t the plan puts CG ballast fuel into tank 4 on top of the requested amount (book
  // practice); it is now shown, so the planned total no longer looks like a wrong load.
  const double ballast = plan - get(tank_id[3]) < 33100 ? get(tank_id[3]) : 0;   // tank 4 holds real fuel only once 1..3 are full
  const int ln = lang();
  WRow rows[5] = {vrow(L(TX_ld_fuel_planned), fnum(plan), L(TX_kg), &C.accent),
                  vrow(ln == 0 ? "в т.ч. балласт (бак 4)" : ln == 2 ? "w tym balast (zbiornik 4)" : "incl. ballast (tank 4)", fnum(ballast), L(TX_kg)),
                  vrow(L(TX_ld_fuel_onboard), fnum(SIMV("sim/flightmodel/weight/m_fuel_total")), L(TX_kg)),
                  wrow(L(TX_ld_r_tow), get(TEFB("takeoff_weight")), LIM_TOW), wrow(L(TX_ld_r_lw), lb_lw(), LIM_LW)};
  float sh = summary_card(rx, ry + mh + 16, rw, rows, 5);
  return fmaxf(y + 262, ry + mh + 16 + sh) + 20;
}

// stabilizer setting badges (FWD orange, CTR white, AFT green; dark text)
static const Col STAB_TXT = {0.07f, 0.07f, 0.08f, 1};
static int stab_key(double cg, Col &fill, Col &edge) {
  if (cg > 32) { fill = rgba(0.24f, 0.70f, 0.35f); edge = rgba(0.08f, 0.42f, 0.18f); return TX_ld_st_aft; }
  if (cg >= 24) { fill = rgba(1, 1, 1); edge = rgba(0.45f, 0.45f, 0.47f); return TX_ld_st_ctr; }
  fill = rgba(0.96f, 0.56f, 0.13f); edge = rgba(0.70f, 0.36f, 0.00f); return TX_ld_st_fwd;
}
static void draw_stab_block(float x0, float x1) {
  int keys[4] = {TX_ld_st_to, TX_ld_st_cr, TX_ld_st_ld, TX_ld_st_now};
  double vals[4] = {get(TEFB("cax_to")), get(TEFB("cax_cr")), get(TEFB("cax_ld")), get(TEFB("cax_now"))};
  int n = vals[3] > 1 ? 4 : 3;
  float ps = 14, vs = 17, pad = 30, bw[4], total = 0;
  for (int pass = 0; pass < 2; pass++) {
    total = 0;
    for (int k = 0; k < n; k++) {
      Col f, e; int sk = stab_key(vals[k], f, e);
      bw[k] = measure(L((Tx)keys[k]), ps) + measure(L((Tx)sk), vs, true) + pad;
      total += bw[k] + (k > 0 ? (k == 3 ? 16 : 8) : 0);
    }
    if (x1 - x0 >= total || pass == 1) break;
    ps = 12; vs = 15; pad = 20;
  }
  if (x1 - x0 < total) return;
  float x = x1 - total;
  if (x1 - x0 >= total + measure(L(TX_ld_stab), 15) + 14) text(x - 12, 27, L(TX_ld_stab), 15, false, TR, C.text3);
  float m = (pad - 4) / 2;
  for (int k = 0; k < n; k++) {
    x += k > 0 ? (k == 3 ? 16 : 8) : 0;
    Col f, e; int sk = stab_key(vals[k], f, e);
    rrect(x, 12, bw[k], 30, 15, f); rframe(x, 12, bw[k], 30, 15, e, 1);
    text(x + m, 27, L((Tx)keys[k]), ps, false, TL, STAB_TXT);
    text(x + bw[k] - m, 27, L((Tx)sk), vs, true, TR, STAB_TXT);
    x += bw[k];
  }
}
static void stab_badge(float xr, float y, double cg) {
  Col f, e; int sk = stab_key(cg, f, e);
  const char *s = L((Tx)sk);
  float bw = measure(s, 17, true) + 30;
  rrect(xr - bw, y, bw, 30, 15, f); rframe(xr - bw, y, bw, 30, 15, e, 1);
  text(xr - bw / 2, y + 15, s, 17, true, TC, STAB_TXT);
}

// live load sheet (what the aircraft flies with now)
static double live_cg(double m, double cz, double t1, double t4, double t2l, double t2r, double t3l, double t3r) {
  double tot = m + t1 + t4 + t2l + t2r + t3l + t3r;
  if (m <= 0 || tot <= 0) return 0;
  double mom = m * (cz - 45.0) * 0.052845 + t1 * (-1.7934) + t4 * (-3.6923) + (t2l + t2r) * (-1.9428) + (t3l + t3r) * 2.3579;
  return 45.0 + (mom / tot) / 0.052845;
}
static float load_sheet(float w) {
  ids();
  float cw = w - 40, y = 16;
  double st[9], tk[6];
  for (int i = 0; i < 9; i++) st[i] = sim(m_st[i]);
  for (int i = 0; i < 6; i++) tk[i] = sim(m_fuel[i]);
  Live lv; lb_live(lv);
  double empty = SIMV("sim/aircraft/weight/acf_m_empty"), gross = SIMV("sim/flightmodel/weight/m_total"), fuel = SIMV("sim/flightmodel/weight/m_fuel_total");
  double dow = empty + st[2] + st[3], cab1 = st[4] + st[5], cab2 = st[6] + st[7] + st[8], traffic = st[0] + st[1] + cab1 + cab2, zfw = gross - fuel;
  double cg_zfw = 45.0 + SIMV("sim/flightmodel/misc/cgz_ref_to_default") / 0.052845;
  double land = get(TEFB("fc_main")) > 0 ? fmax(0, get(TEFB("fuel_weight")) - lb_trip()) : 6000;
  double burn = fmax(0, fuel - land), lwt = gross - burn;
  double cg_now = 45.0 + SIMV("sim/flightmodel2/misc/cg_offset_z") / 0.052845;
  double cg_lw = cg_now;
  if (burn > 0) {
    double t2 = tk[3] + tk[2], t3 = tk[5] + tk[4], a2 = t2 - burn, a3 = t3, a4 = tk[1], a1 = tk[0];
    if (a2 < 100) { a2 = 100; a3 = t3 - (burn - t2); if (a3 < 100) { a3 = 100; a4 = tk[1] - (burn - (t2 + t3)); if (a4 < 50) { a4 = 50; a1 = tk[0] - (burn - (t2 + t3 + a4)); if (a1 < 50) a1 = 50; } } }
    cg_lw = live_cg(zfw, cg_zfw, a1, a4, a2 / 2, a2 / 2, a3 / 2, a3 / 2);
  }
  bool ok = gross > 1000 && zfw > 1000;
  static Lines sub;
  wrap(L(TX_ld_live_sub), 16, false, cw - 90, sub);
  float bh = 62 + sub.n * 21.f;
  card(20, y, cw, bh, nullptr);
  const char *pill = L(TX_ld_live);
  float pw = measure(pill, 15, true) + 44;
  rrect(20 + cw - 18 - pw, y + 14, pw, 28, 14, C.green);
  circle(20 + cw - 18 - pw + 14, y + 28, 5, rgba(1, 1, 1, ((int)floor(UI_now * 2)) % 2 == 0 ? 1 : 0.35f));
  text(20 + cw - 18 - pw / 2 + 8, y + 28, pill, 15, true, TC, rgba(1, 1, 1));
  circle(44, y + 29, 8, C.green);
  text(62, y + 29, fit(L(TX_ld_live_title), 22, true, cw - pw - 90), 22, true, TL, C.text);
  for (int n = 0; n < sub.n; n++) text(62, y + 58 + n * 21, sub.s[n], 16, false, TL, C.text2);
  y += bh + 16;
  float xs[2] = {20, 20}, ccw = cw; int ncol = 1;
  if (w >= 1200) { ccw = (w - 60) / 2; xs[1] = 40 + ccw; ncol = 2; }
  auto kg = [&](double v) { return ok ? fnum(v) : "\xE2\x80\x94"; };
  auto lrow = [&](const char *lab, double v, double lim, const Col *c = nullptr) { return ok ? wrow(lab, v, lim, c) : vrow(lab, "\xE2\x80\x94", L(TX_kg)); };
  auto cardrows = [&](float x, float yy, const char *title, const WRow *r, int n) {
    float h = 50 + n * 44.f + 6;
    card(x, yy, ccw, h, title);
    for (int k = 0; k < n; k++) row(x + 18, yy + 46 + k * 44, ccw - 36, r[k].label, r[k].value, r[k].unit, r[k].has_col ? &r[k].col : nullptr, k == n - 1);
    return h;
  };
  WRow wr[14] = {vrow(L(TX_ld_l_empty), kg(empty), L(TX_kg)), vrow(L(TX_ld_l_ckpt), kg(st[2]), L(TX_kg)), vrow(L(TX_ld_l_galley), kg(st[3]), L(TX_kg)),
                 vrow(L(TX_ld_r_dow), kg(dow), L(TX_kg), &C.accent), vrow(L(TX_ld_l_cab1), kg(cab1), L(TX_kg)), vrow(L(TX_ld_l_cab2), kg(cab2), L(TX_kg)),
                 vrow(L(TX_ld_hold1), kg(st[0]), L(TX_kg)), vrow(L(TX_ld_hold2), kg(st[1]), L(TX_kg)), vrow(L(TX_ld_r_traffic), kg(traffic), L(TX_kg)),
                 lrow(L(TX_ld_r_zfw), zfw, LIM_ZFW, &C.accent), vrow(L(TX_ld_r_fuel), kg(fuel), L(TX_kg)), lrow(L(TX_ld_l_gross), gross, LIM_TOW, &C.accent),
                 vrow(L(TX_ld_l_burn), kg(burn), L(TX_kg)), lrow(L(TX_ld_l_lw), lwt, LIM_LW)};
  float h1 = cardrows(xs[0], y, L(TX_ld_live_w), wr, 14);
  float x2 = xs[ncol - 1], y2 = ncol > 1 ? y : y + h1 + 16;
  bool on_gnd = SIMV("sim/flightmodel/failures/onground_any") > 0.5;
  struct { int tx; double v, fwd; } CR[3] = {{TX_ld_l_cgz, cg_zfw, 18}, {TX_ld_l_cgn, cg_now, on_gnd ? 21.0 : 18.0}, {TX_ld_l_cgl, cg_lw, 18}};
  float h2 = 50 + 4 * 44.f + 6;
  card(x2, y2, ccw, h2, L(TX_ld_live_cg));
  for (int k = 0; k < 3; k++) {
    bool has = ok && CR[k].v > 1;
    Col c = has ? ref_cg_col(CR[k].v, gross, CR[k].fwd) : C.text;
    row(x2 + 18, y2 + 46 + k * 44, ccw - 36, L((Tx)CR[k].tx), has ? fmt("%s%s", fnum(cg2(CR[k].v), 2), cg_flag(CR[k].v, CR[k].fwd)) : "\xE2\x80\x94", "% MAC", has ? &c : nullptr);
  }
  float sy = y2 + 46 + 3 * 44;
  text(x2 + 18, sy + 20, fit(L(TX_ld_l_stab), 20, false, ccw * 0.62f), 20, false, TL, C.text2);
  if (ok && cg_now > 1) stab_badge(x2 + ccw - 18, sy + 5, cg_now); else text(x2 + ccw - 18, sy + 20, "\xE2\x80\x94", 22, true, TR, C.text);
  WRow fr[7];
  for (int i = 0; i < 6; i++) fr[i] = vrow(fmt("%s %s", L(TX_ld_tank), TANKS[i].label), kg(tk[TANKS[i].fuel_idx]), L(TX_kg));
  fr[6] = vrow(L(TX_ld_l_fuel_tot), kg(fuel), L(TX_kg), &C.accent);
  float h3 = cardrows(x2, y2 + h2 + 16, L(TX_ld_live_f), fr, 7);
  float yb = fmaxf(y + h1, y2 + h2 + 16 + h3) + 16;
  float pts[3][2] = {{(float)cg_zfw, (float)(zfw / 1000)}, {(float)cg_now, (float)(gross / 1000)}, {(float)cg_lw, (float)(lwt / 1000)}};
  const char *labs[3] = {"ZFW", L(TX_ld_st_now), "LW"};
  Col pc[3] = {C.accent, C.amber, C.green};
  draw_cg_chart(20, yb, cw, 440, pts, labs, pc, ok ? 3 : 0);
  yb += 440 + 14;
  if (!ok) { text(40, yb + 10, L(TX_ld_l_nodata), 18, true, TL, C.red); yb += 30; }
  static Lines hint;
  wrap(L(TX_ld_live_hint), 15, false, cw - 20, hint);
  for (int n = 0; n < hint.n; n++) text(30, yb + 10 + n * 20, hint.s[n], 15, false, TL, C.text3);
  (void)lv;
  return yb + hint.n * 20 + 24;
}

void app_load(float w, float h, int i) {
  const char *labels[3] = {L(TX_ld_tab_payload), L(TX_ld_tab_fuel), L(TX_ld_tab_sheet)};
  int sel = tabs(i, w, labels, 3);
  float tx = 16;
  for (int k = 0; k < 3; k++) tx += measure(labels[k], 23, k + 1 == sel) + 30;
  draw_stab_block(tx + 16, w - 16);
  body(10 + sel, w, h, 57, sel == 1 ? load_payload : sel == 2 ? load_fuel : load_sheet);
}

}  // namespace efbg
}  // namespace t154
