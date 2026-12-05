// Tu-154M native EFB: Calculations app (efb_apps.lua APP_IMPL.calc: fuel, descent, QFE, magnetic fork) on the iPad logic
// datarefs (src/sys/efb/ipad.cpp).
#include <cmath>
#include <cstring>
#include "apps.h"

namespace t154 {
namespace efbg {
using namespace efb;

#define PAY(n) EDR("tu154b2/custom/payload/" n)
#define TEFB(n) EDR("sim/custom/t154_efb/" n)

static Step S[16];
static float calc_fuel(float w) {
  float xs[2], cw;
  int nc = cols(w, xs, &cw);
  float y = 16;
  auto inrow = [&](float x, float yy, const char *label, const char *val, const char *unit, Step *s) {
    text(x + 18, yy + 22, fit(label, 19, false, cw - 330), 19, false, TL, C.text);
    stepper_dr(x + cw - 300, yy, 282, val, unit, s);
  };
  Col t1 = rgba(0.93f, 0.96f, 1), t2 = rgba(0.97f, 0.96f, 0.90f);
  if (C.dark) { t1 = C.panel; t2 = C.panel; }
  card(xs[0], y, cw, 300, L(TX_cf_main), &t1);
  inrow(xs[0], y + 52, L(TX_cf_dist), fmt("%s km \xC2\xB7 %s nm", fnum(get(PAY("main_dist"))), fnum(get(EDR("sim/custom/payload/main_dist_nm")))), "", stp(S[0], PAY("main_dist"), 10, 100, 6000));
  inrow(xs[0], y + 104, L(TX_cf_fl), fmt("FL%d \xC2\xB7 %s m", (int)floor(get(PAY("main_fl"))), fnum(get(EDR("sim/custom/payload/main_fl_meters")))), "", stp(S[1], PAY("main_fl"), 10, 140, 410));
  inrow(xs[0], y + 156, L(TX_cf_wind), fnum(get(TEFB("fc_wind_corr"))), "km/h", stp(S[2], TEFB("fc_wind_corr"), 5, -300, 300));
  inrow(xs[0], y + 208, L(TX_cf_taxi), fnum(get(PAY("taxi_fuel"))), L(TX_kg), stp(S[3], PAY("taxi_fuel"), 50, 0, 2000));
  text(xs[0] + 18, y + 284, L(TX_cf_wind_hint), 15, false, TL, C.text3);
  float y2 = y + 316;
  card(xs[0], y2, cw, 270, L(TX_cf_alt), &t2);
  inrow(xs[0], y2 + 52, L(TX_cf_alt_dist), fmt("%s km", fnum(get(PAY("alt_dist")))), "", stp(S[4], PAY("alt_dist"), 10, 0, 2000));
  inrow(xs[0], y2 + 104, L(TX_cf_alt_fl), fmt("FL%d", (int)floor(get(PAY("alt_fl")))), "", stp(S[5], PAY("alt_fl"), 10, 100, 410));
  inrow(xs[0], y2 + 156, L(TX_cf_wind), fnum(get(TEFB("fc_wind_corr_alt"))), "km/h", stp(S[6], TEFB("fc_wind_corr_alt"), 5, -300, 300));
  inrow(xs[0], y2 + 208, L(TX_cf_add), fnum(get(PAY("nav_fuel"))), L(TX_kg), stp(S[7], PAY("nav_fuel"), 100, 0, 10000));
  float x2 = xs[nc - 1], y3 = nc > 1 ? y : y2 + 286;
  card(x2, y3, cw, 330, L(TX_cf_result));
  row(x2 + 18, y3 + 52, cw - 36, L(TX_cf_trip), fnum(get(TEFB("fc_main"))), L(TX_kg));
  row(x2 + 18, y3 + 96, cw - 36, L(TX_cf_reserve), fnum(get(TEFB("fc_alt"))), L(TX_kg));
  row(x2 + 18, y3 + 140, cw - 36, L(TX_cf_total), fnum(get(TEFB("fc_full"))), L(TX_kg), &C.accent);
  row(x2 + 18, y3 + 184, cw - 36, L(TX_cf_lw), fnum(get(TEFB("landing_weight"))), L(TX_kg));
  row(x2 + 18, y3 + 228, cw - 36, L(TX_cf_ete), fmt("%d:%02d", (int)get(TEFB("fc_ete_h")), (int)get(TEFB("fc_ete_m"))), L(TX_h_min), nullptr, true);
  BtnOpt o; o.primary = true; o.id = hid("cflc");
  button(x2 + 18, y3 + 272, cw - 36, 46, L(TX_ld_load_calc), [](const Hit &, float, float) {
    cmd_once("t154_efb/x/fuel_calc_load"); toast(L(TX_app_calc), L(TX_ld_load_calc_done), GL_check);
  }, 0, 0, o);
  return fmaxf(y2 + 270, y3 + 330) + 20;
}
static float calc_descent(float w) {
  float cw = fminf(w - 40, 760), x = (w - cw) / 2, y = 16;
  card(x, y, cw, 360, L(TX_cd_title));
  static Lines LL;
  wrap(L(TX_cd_info), 18, false, cw - 36, LL);
  for (int n = 0; n < LL.n; n++) text(x + 18, y + 40 + (n + 1) * 24, LL.s[n], 18, false, TL, C.text2);
  float yy = y + 60 + LL.n * 24;
  row(x + 18, yy, cw - 36, L(TX_cd_alt), fnum(sim("sim/flightmodel/position/y_agl")), "m"); yy += 44;
  row(x + 18, yy, cw - 36, L(TX_cd_gs), fnum(sim("sim/flightmodel/position/groundspeed") * 3.6), "km/h"); yy += 44;
  row(x + 18, yy, cw - 36, L(TX_cd_norm), fnum(get(TEFB("des_distance_md"))), "km", &C.accent); yy += 44;
  row(x + 18, yy, cw - 36, L(TX_cd_max), fnum(get(TEFB("des_distance_mkr"))), "km", &C.accent, true);
  if (get(TEFB("show_des_calc_notify")) == 1) {
    rrect(x, y + 376, cw, 60, 6, C.warn_bg); glyph(GL_warn, x + 14, y + 390, 30, C.amber);
    text(x + 56, y + 406, fit(L(TX_cd_err), 18, false, cw - 120), 18, false, TL, C.text);
    hit(x, y + 376, cw, 60, [](const Hit &, float, float) { set(TEFB("show_des_calc_notify"), 0); });
  }
  BtnOpt o; o.primary = true; o.id = hid("cdc");
  button(x, y + 450, cw, 54, L(TX_cd_calc), [](const Hit &, float, float) { cmd_once("t154_efb/x/descent_calc"); }, 0, 0, o);
  return y + 520;
}
static float calc_qfe(float w) {
  float cw = fminf(w - 40, 760), x = (w - cw) / 2, y = 16;
  card(x, y, cw, 180, L(TX_cq_in));
  text(x + 18, y + 74, fmt("%s (%s m)", L(TX_cq_elev), fnum(get(TEFB("qfe_elev_m")))), 19, false, TL, C.text);
  stepper_dr(x + cw - 300, y + 52, 282, fnum(get(TEFB("qfe_elev"))), "ft", stp(S[8], TEFB("qfe_elev"), 5, -1000, 3000));
  text(x + 18, y + 126, "QNH", 19, false, TL, C.text);
  stepper_dr(x + cw - 300, y + 104, 282, fnum(get(TEFB("qfe_qnh"))), "hPa", stp(S[9], TEFB("qfe_qnh"), 1, 900, 1100));
  card(x, y + 196, cw, 186, "QFE");
  row(x + 18, y + 248, cw - 36, "QFE", fnum(get(TEFB("qfe_hpa")), 1), "hPa", &C.accent);
  row(x + 18, y + 292, cw - 36, "QFE", fnum(get(TEFB("qfe_mmhg")), 1), L(TX_mmhg), &C.accent);
  row(x + 18, y + 336, cw - 36, "QFE", fnum(get(TEFB("qfe_inhg")), 2), "inHg", nullptr, true);
  return y + 400;
}
static char fork_dep[8], fork_arr[8];
static void letters_only(char *d, const char *s) { int n = 0; for (; *s && n < 4; s++) if (*s >= 'A' && *s <= 'Z') d[n++] = *s; d[n] = 0; }
static Field FD = {"fork_dep", 4, true, false, false, []() -> const char * { return fork_dep; }, [](const char *s) { letters_only(fork_dep, s); }, nullptr, nullptr, nullptr};
static Field FA = {"fork_arr", 4, true, false, false, []() -> const char * { return fork_arr; }, [](const char *s) { letters_only(fork_arr, s); }, nullptr, nullptr, nullptr};
static void letters_to(const char *code, const char *prefix) {
  char b[64];
  for (int k = 0; k < 4; k++) {
    char ch = code[k];
    int n = (ch >= 'A' && ch <= 'Z') ? ch - 64 : 1;
    snprintf(b, sizeof b, "sim/custom/t154_efb/%s%d", prefix, k + 1);
    set((D)dyn(b, 'f'), n);
  }
}
static float calc_fork(float w) {
  float cw = fminf(w - 40, 760), x = (w - cw) / 2, y = 16;
  card(x, y, cw, 300, L(TX_ck_title));
  static Lines LL;
  wrap(L(TX_ck_info), 18, false, cw - 36, LL);
  for (int n = 0; n < LL.n; n++) text(x + 18, y + 40 + (n + 1) * 24, LL.s[n], 18, false, TL, C.text2);
  float yy = y + 64 + LL.n * 24;
  FD.label = L(TX_ck_dep); FA.label = L(TX_ck_arr);
  text(x + 18, yy + 22, L(TX_ck_dep), 20, false, TL, C.text);
  field(x + 180, yy, 160, &FD, "");
  text(x + 370, yy + 22, L(TX_ck_arr), 20, false, TL, C.text);
  field(x + 530, yy, 160, &FA, "");
  BtnOpt o; o.primary = true; o.id = hid("ckc");
  button(x + 18, yy + 64, cw - 36, 50, L(TX_ck_calc), [](const Hit &, float, float) {
    if (strlen(fork_dep) != 4 || strlen(fork_arr) != 4) { toast(L(TX_app_calc), L(TX_ck_need), GL_warn); return; }
    letters_to(fork_dep, "fork_dep"); letters_to(fork_arr, "fork_arr");
    later(0.25, []() { cmd_once("t154_efb/calc_fork"); });
  }, 0, 0, o);
  double fr = get(TEFB("fork_result"));
  card(x, y + 316, cw, 110, L(TX_ck_result));
  text(x + cw / 2, y + 380, fmt("%+.1f\xC2\xB0", fr), 40, true, TC, C.accent);
  return y + 440;
}
void app_calc(float w, float h, int i) {
  const char *labels[4] = {L(TX_cc_tab_fuel), L(TX_cc_tab_descent), L(TX_cc_tab_qfe), L(TX_cc_tab_fork)};
  int sel = tabs(i, w, labels, 4);
  BodyFn f = sel == 1 ? calc_fuel : sel == 2 ? calc_descent : sel == 3 ? calc_qfe : calc_fork;
  body(20 + sel, w, h, 57, f);
}

}  // namespace efbg
}  // namespace t154
