// Tu-154M native EFB: the Failures & Maintenance app (efb_fail.lua UI). Logic + catalogue in src/sys/efb/fail.cpp.
#include <cmath>
#include <cstring>
#include "apps.h"

namespace t154 {
namespace efbg {

static const int CAT_TX[16] = {TX_fl_c_all, TX_fl_c_eng, TX_fl_c_apu, TX_fl_c_fuel, TX_fl_c_hydro, TX_fl_c_elec, TX_fl_c_ctrl, TX_fl_c_gear,
                               TX_fl_c_air, TX_fl_c_ice, TX_fl_c_fire, TX_fl_c_absu, TX_fl_c_nav, TX_fl_c_inst, TX_fl_c_light, TX_fl_c_other};
static const int CAT_GL[16] = {-1, GL_g_engine, -1, GL_g_fuel, -1, GL_g_plug, GL_plane, GL_g_chock, GL_g_window, GL_g_snow, GL_warn, -1, GL_globe, -1, -1, -1};
static struct {
  int cat = 0, n = 0, ncrit = 0, cnt[16], tot[16];
  bool all = false, instr = false, bad[300];
  double scan_t = -100;
} FL;
static int ITEMS[300], NI = 0;

static void scan() { FL.n = fail_scan(FL.ncrit, FL.cnt, FL.tot, FL.bad); FL.scan_t = UI_now; }
static void mx(int which, int msg) { mx_do(which); toast_tx(TX_app_fail, msg, GL_check); FL.scan_t = -100; }
static float chip_badge(float x, float y, int n, bool bad) {
  const char *s = fmt("%d", n);
  float bw = fmaxf(26, measure(s, 15, true) + 14);
  rrect(x - bw, y - 12, bw, 24, 12, bad ? C.red : C.chip);
  text(x - bw / 2, y, s, 15, true, TC, bad ? C.white : C.text2);
  return bw;
}
static void build_items(int cat) {
  NI = 0;
  for (int k = 0; k < kFailN && k < 300; k++)
    if ((cat == 0 || kFail[k].cat == cat) && (FL.all || FL.instr || FL.bad[k])) ITEMS[NI++] = k;
  // failed first, then critical, then by name (catalogue is already sorted by name): stable insertion sort
  for (int i = 1; i < NI; i++) {
    int v = ITEMS[i], j = i - 1;
    auto key = [](int k) { return (FL.bad[k] ? 0 : 2) + (kFail[k].crit ? 0 : 1); };
    while (j >= 0 && (key(ITEMS[j]) > key(v) || (key(ITEMS[j]) == key(v) && ITEMS[j] > v))) { ITEMS[j + 1] = ITEMS[j]; j--; }
    ITEMS[j + 1] = v;
  }
}
static void cat_row(int k, float x, float yy, float ww, float hh) {
  int n = k == 0 ? FL.n : FL.cnt[k];
  int tot = k == 0 ? kFailN : FL.tot[k];
  bool sel = FL.cat == k;
  rrect(x, yy, ww, hh, 6, sel ? alpha(C.accent, 0.14f) : C.panel);
  if (sel) rect(x, yy + 8, 4, hh - 16, C.accent);
  if (CAT_GL[k] >= 0) glyph(CAT_GL[k], x + 12, yy + (hh - 24) / 2, 24, n > 0 ? C.red : C.text2);
  else circle(x + 24, yy + hh / 2, 6, n > 0 ? C.red : C.text3);
  text(x + 46, yy + hh / 2, fit(L((Tx)CAT_TX[k]), 18, sel, ww - 100), 18, sel, TL, C.text);
  chip_badge(x + ww - 10, yy + hh / 2, n > 0 ? n : tot, n > 0);
  hit(x, yy, ww, hh, [](const Hit &h, float, float) { FL.cat = h.a; }, k);
}
static float fail_page(float w) {
  if (UI_now - FL.scan_t > 1.5) scan();
  float y = 16;
  if (kFailN == 0) { text(30, 60, L(TX_fl_no_file), 20, false, TL, C.red); return 120; }
  bool bad = FL.n > 0;
  card(20, y, w - 40, 110, nullptr, bad ? &C.bad_bg : &C.ok_bg);
  circle(70, y + 55, 28, bad ? C.red : C.green);
  glyph(bad ? GL_warn : GL_check, 52, y + 37, 36, C.white);
  text(116, y + 42, bad ? fmt(L(TX_fl_n), FL.n) : L(TX_fl_ok), 28, true, TL, C.text);
  if (bad && FL.ncrit > 0) text(116, y + 78, fmt(L(TX_fl_crit), FL.ncrit), 19, false, TL, C.red);
  else text(116, y + 78, fmt(L(TX_fl_items), kFailN), 18, false, TL, C.text2);
  float bw = fminf(260, (w - 40) * 0.34f);
  { BtnOpt o; o.primary = true; o.bg = bad ? &C.red : nullptr; o.glyph = GL_check; o.gs = 22; o.disabled = !bad; o.id = hid("flra");
    button(w - 40 - bw, y + 33, bw - 10, 46, L(TX_fl_repair_all), [](const Hit &, float, float) { mx(0, TX_fl_all_repaired); }, 0, 0, o); }
  y += 126;
  card(20, y, w - 40, 128, nullptr);
  text(38, y + 30, L(TX_fl_level), 19, false, TL, C.text2);
  int lv = fail_level();
  // "Off|Low|Medium|High"
  const char *lvs = L(TX_fl_lv);
  char names[4][32] = {"0", "1", "2", "3"};
  { int k = 0, j = 0; for (const char *p = lvs; *p && k < 4; p++) { if (*p == '|') { names[k][j] = 0; k++; j = 0; } else if (j < 31) names[k][j++] = *p; } if (k < 4) names[k][j] = 0; }
  float sx = 38 + measure(L(TX_fl_level), 19, false) + 20, sw = fminf(110, (w - 60 - sx) / 4);
  for (int k = 0; k < 4; k++) {
    BtnOpt o; o.primary = lv == k; o.size = 18; o.id = hid("fllv", k);
    button(sx + k * sw, y + 10, sw - 4, 40, names[k], [](const Hit &h, float, float) { fail_set_level(h.a); }, k, 0, o);
  }
  toggle(38, y + 76, FL.all, [](const Hit &, float, float) { FL.all = !FL.all; });
  text(100, y + 88, fit(L(TX_fl_show_all), 18, false, w / 2 - 120), 18, false, TL, C.text);
  if (w >= 820) {
    float tx = w / 2 + 10, ty = y + 76;
    toggle(tx, ty, FL.instr, [](const Hit &, float, float) { FL.instr = !FL.instr; });
    text(tx + 62, ty + 12, fit(L(TX_fl_instr), 18, false, w - tx - 100), 18, false, TL, FL.instr ? C.amber : C.text);
  }
  y += 144;
  if (w < 820) {
    card(20, y, w - 40, 56, nullptr);
    toggle(38, y + 16, FL.instr, [](const Hit &, float, float) { FL.instr = !FL.instr; });
    text(100, y + 28, fit(L(TX_fl_instr), 18, false, w - 140), 18, false, TL, FL.instr ? C.amber : C.text);
    y += 72;
  }
  int shown[16], ns = 0;
  for (int k = 0; k < 16; k++) if (k == 0 || FL.tot[k] > 0) shown[ns++] = k;
  if (FL.cat < 0 || FL.cat > 15) FL.cat = 0;
  float lx = 20, lw = w - 40, list_y = y;
  if (w >= 900) {
    float cw = 270;
    card(20, y, cw, 20 + ns * 46.f, nullptr);
    for (int n = 0; n < ns; n++) cat_row(shown[n], 26, y + 10 + n * 46, cw - 12, 42);
    lx = 20 + cw + 16; lw = w - 40 - cw - 16;
  } else {
    int colsn = (int)fmaxf(1, floorf((w - 40) / 260));
    float cw = (w - 40 - (colsn - 1) * 8) / colsn;
    for (int n = 0; n < ns; n++) cat_row(shown[n], 20 + (n % colsn) * (cw + 8), y + (n / colsn) * 46, cw, 42);
    y += ((ns + colsn - 1) / colsn) * 46 + 12;
    list_y = y;
  }
  build_items(FL.cat);
  float rh = 54;
  card(lx, list_y, lw, fmaxf(80, 56 + NI * rh), L((Tx)CAT_TX[FL.cat]));
  if (NI == 0) text(lx + 18, list_y + 70, L(TX_fl_none_cat), 19, false, TL, C.text2);
  float bwid = 130;
  for (int n = 0; n < NI; n++) {
    int k = ITEMS[n];
    const FailItem &e = kFail[k];
    bool b = FL.bad[k];
    float yy = list_y + 46 + n * rh;
    if (b) rect(lx + 2, yy, lw - 4, rh - 2, C.bad_row);
    circle(lx + 26, yy + rh / 2, 7, b ? C.red : C.green);
    float tx0 = lx + 46;
    if (e.crit) { glyph(GL_warn, tx0, yy + rh / 2 - 11, 22, C.red); tx0 += 28; }
    float tw = lw - (tx0 - lx) - bwid - 30;
    text(tx0, yy + rh / 2 - 8, fit(e.name, 19, b, tw), 19, b, TL, C.text);
    text(tx0, yy + rh / 2 + 13, fit(fmt("%s  \xC2\xB7  %s", L((Tx)CAT_TX[e.cat]), b ? L(TX_fl_state_bad) : L(TX_fl_state_ok)), 14, false, tw), 14, false, TL, b ? C.red : C.text3);
    if (b) {
      BtnOpt o; o.primary = true; o.size = 18; o.id = hid("flr", k);
      button(lx + lw - bwid - 14, yy + 8, bwid, rh - 16, L(TX_fl_repair), [](const Hit &h, float, float) {
        fail_set(h.a, false); FL.scan_t = -100; toast(L(TX_fl_repaired), kFail[h.a].name, GL_check);
      }, k, 0, o);
    } else if (FL.instr) {
      BtnOpt o; o.size = 18; o.outline = &C.amber; o.id = hid("fli", k);
      button(lx + lw - bwid - 14, yy + 8, bwid, rh - 16, L(TX_fl_inject), [](const Hit &h, float, float) {
        fail_set(h.a, true); FL.scan_t = -100; toast(L(TX_fl_injected), kFail[h.a].name, GL_warn);
      }, k, 0, o);
    } else text(lx + lw - 24, yy + rh / 2, L(TX_fl_state_ok), 17, false, TR, C.green);
    if (n < NI - 1) rect(lx + 18, yy + rh - 1, lw - 36, 1, C.line2);
  }
  float yend = list_y + fmaxf(80, 56 + NI * rh);
  if (w >= 900) yend = fmaxf(yend, list_y + 20 + ns * 46);
  return yend + 24;
}

// ---- maintenance ---------------------------------------------------------------------------------------------------------------
static void bar(float x, float y, float w, float frac, Col col) {
  frac = fmaxf(0, fminf(1, frac));
  rrect(x, y, w, 10, 5, C.track);
  if (frac > 0.01f) rrect(x, y, fmaxf(10, w * frac), 10, 5, col);
}
static Col lvl_col(float f) { return f < 0.15f ? C.red : f < 0.35f ? C.amber : C.green; }
struct MxRow { const char *l, *v; float frac; bool has_frac; const Col *col; };
static float mx_card(float x, float y, float cw, const char *title, const MxRow *rows, int n, const char *btn, int key, int msg) {
  float h = 60 + n * 50.f + 64;
  card(x, y, cw, h, title);
  for (int k = 0; k < n; k++) {
    float yy = y + 46 + k * 50;
    text(x + 18, yy + 18, rows[k].l, 18, false, TL, C.text2);
    text(x + cw - 18, yy + 18, rows[k].v, 19, true, TR, rows[k].col ? *rows[k].col : C.text);
    if (rows[k].has_frac) bar(x + 18, yy + 34, cw - 36, rows[k].frac, lvl_col(rows[k].frac));
  }
  BtnOpt o; o.glyph = GL_check; o.gs = 20; o.id = hid("mx", key);
  button(x + 18, y + h - 58, cw - 36, 44, btn, [](const Hit &h, float, float) { mx(h.a, h.b); }, key, msg, o);
  return h;
}
static float mx_page(float w) {
  float xs[2], cw;
  int nc = cols(w, xs, &cw);
  float col_y[2] = {16, 16};
  auto slot = [&]() { int k = 0; if (nc > 1 && col_y[1] < col_y[0]) k = 1; return k; };
  MxRow r[7];
  int k;
  // time before overhaul
  for (int j = 0; j < 4; j++) {
    double hrs = mx_value(0, j) / 3600;
    r[j] = {j == 0 ? L(TX_fl_c_apu) : fmt(L(TX_mx_eng), j), fmt("%s %s", fnum(hrs, 1), L(TX_mx_h)), (float)(hrs / 320), true, nullptr};
  }
  k = slot(); col_y[k] += mx_card(xs[k], col_y[k], cw, L(TX_mx_hours), r, 4, L(TX_mx_overhaul), 1, TX_mx_done) + 16;
  for (int j = 0; j < 2; j++) {
    double v = mx_value(1, j);
    r[j] = {j == 0 ? L(TX_mx_left) : L(TX_mx_right), fmt("%s %%", fnum(fmax(0, v) * 100)), (float)v, true, nullptr};
  }
  k = slot(); col_y[k] += mx_card(xs[k], col_y[k], cw, L(TX_mx_brakes), r, 2, L(TX_mx_brakes_do), 2, TX_mx_done) + 16;
  for (int j = 0; j < 3; j++) { double v = mx_value(2, j); r[j] = {fmt(L(TX_mx_eng), j + 1), fmt("%s %s", fnum(v, 1), L(TX_mx_l)), (float)(v / 30), true, nullptr}; }
  k = slot(); col_y[k] += mx_card(xs[k], col_y[k], cw, L(TX_mx_oil), r, 3, L(TX_mx_oil_do), 3, TX_mx_done) + 16;
  for (int j = 0; j < 3; j++) {
    double v = mx_value(3, j), full = kFailHydFull[j] > 0 ? kFailHydFull[j] : 1;
    r[j] = {fmt(L(TX_mx_sys), j + 1), fmt("%s %s", fnum(v, 1), L(TX_mx_l)), (float)(v / full), true, nullptr};
  }
  k = slot(); col_y[k] += mx_card(xs[k], col_y[k], cw, L(TX_mx_hyd), r, 3, L(TX_mx_hyd_do), 4, TX_mx_done) + 16;
  for (int j = 0; j < 7; j++) {
    bool used = mx_value(4, j) > 0;
    const char *lab = j < 3 ? fmt(L(TX_mx_bottle), j + 1) : j < 6 ? fmt(L(TX_mx_eng_ext), j - 2) : L(TX_mx_apu_ext);
    r[j] = {lab, used ? L(TX_mx_used) : L(TX_mx_charged), 0, false, used ? &C.red : &C.green};
  }
  k = slot(); col_y[k] += mx_card(xs[k], col_y[k], cw, L(TX_mx_fire), r, 7, L(TX_mx_fire_do), 5, TX_mx_done) + 16;
  {
    k = slot();
    float x = xs[k], y = col_y[k];
    static Lines LL;
    wrap(L(TX_mx_note), 17, false, cw - 36, LL);
    float h = 40 + LL.n * 22.f + 60;
    card(x, y, cw, h, nullptr);
    for (int n = 0; n < LL.n; n++) text(x + 18, y + 10 + (n + 1) * 22, LL.s[n], 17, false, TL, C.text2);
    BtnOpt o; o.id = hid("mxp");
    button(x + 18, y + h - 58, cw - 36, 44, L(TX_mx_panel), [](const Hit &, float, float) { D d = EDR("tu154b2/custom/panels/show_fail_panel"); set(d, 1 - get(d)); }, 0, 0, o);
    col_y[k] += h + 16;
  }
  return fmaxf(col_y[0], col_y[1]) + 8;
}

void app_fail(float w, float h, int i) {
  const char *labels[2] = {L(TX_fl_tab_fail), L(TX_fl_tab_mx)};
  int sel = tabs(i, w, labels, 2);
  body(4 + sel, w, h, 57, sel == 1 ? fail_page : mx_page);
}

}  // namespace efbg
}  // namespace t154
