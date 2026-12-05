// Tu-154M native, AVX: port of xp154 main_panel/uns1/uns_sw1002.lua - UNS-1 SCN 1002.6 pages, part A (Operator's
// Manual 2423sv1002/1102): ON/OFF DIM window, MESSAGE, DATA 1/4..4/4, CABIN DISP, MAINT, S/W VERSION, NAV 1/3..3/3,
// NAV APPR, NAV LEG, NAV REF, INIT, POWER FAIL / STANDBY RESUME. Registered in the 1002 set (pages_register_1002).
// 1002 style: small labels amber (C_LA), data large green, active leg magenta, modes cyan, prompts white, frames brown.
#include "uns_pg.h"
#include "navdb.h"
#include <cmath>
#include <cstring>
#include <cstdio>

namespace t154 {
namespace avx {
namespace uns {
namespace s2 {
static void L(View &v, int r, int c, const char *s) { V_put(v, r, c, s, C_LA, true); }
static void LR(View &v, int r, const char *s) { TR(v, r, s, C_LA, true); }
static void hline(View &v, double r) { V_line(v, 0.6, r, 24.4, r, C_BR, 1.2); }
static void vline(View &v, double c, double r0, double r1) { V_line(v, c, r0, c, r1, C_BR, 1.2); }
static const char DEGS[2] = {DEG, 0};
static const char *deg(double c) { return crs_deg(c); }

// ---------------------------------------------------------------- helpers (Lua S2 table)
const char *lat11(double la) { double a = std::fabs(la); return F("%s  %02d %05.2f", la >= 0 ? "N" : "S", (int)std::floor(a), lua_mod(a, 1) * 60); }
const char *lon11(double lo) { double a = std::fabs(lo); return F("%s %03d %05.2f", lo >= 0 ? "E" : "W", (int)std::floor(a), lua_mod(a, 1) * 60); }
const char *sim_date() {
  int doy = (int)sim("sim/time/local_date_days");
  int y = (int)sim("sim/time/local_date_year"); if (y < 2000) y = 2026;
  int md[12] = {31, (y % 4 == 0) ? 29 : 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  int d = doy + 1, m = 1;
  while (m <= 12 && d > md[m - 1]) { d -= md[m - 1]; m++; }
  return F("%02d-%s-%02d", d, MON[(m > 12 ? 12 : m) - 1], y % 100);
}
bool gps_ok() { return POS.valid && !SETTINGS.gps_desel; }
static double dr_since = NIL;
// navigation mode and ANP (estimate of position uncertainty, NM, 95 %)
const char *nav_mode(double *anp) {
  if (gps_ok()) { dr_since = NIL; *anp = 0.05; return "GPS"; }
  double t = sim("sim/time/total_running_time_sec");
  if (isnil(dr_since)) dr_since = t;
  if (POS.tas > 50) { *anp = std::fmin(99.99, 0.05 + (t - dr_since) / 3600 * 8); return "DR"; }
  *anp = 99.99; return "NO SENSOR";
}
// RNP: approach 0.30, terminal 1.00 (within 30 NM of the departure / destination airport), enroute 2.00; manual entry
double rnp(bool *man) {
  *man = false;
  if (has(SETTINGS.rnp_man)) { *man = true; return SETTINGS.rnp_man; }
  if (LN.appr == 2) return 0.30;
  if (FPL.has_orig && gc_dist(POS.lat, POS.lon, FPL.orig.lat, FPL.orig.lon) < 30) return 1.00;
  if (FPL.has_dest && gc_dist(POS.lat, POS.lon, FPL.dest.lat, FPL.dest.lon) < 30) return 1.00;
  return 2.00;
}
static bool leg(const Wpt *a, const Wpt *b, double *c, double *d) {
  if (!a || !b) return false;
  *c = norm360(gc_brg(a->lat, a->lon, b->lat, b->lon) - magvar_at(a->lat, a->lon)); *d = gc_dist(a->lat, a->lon, b->lat, b->lon);
  return true;
}
// status annunciation (cyan, upper left of the NAV page)
static const char *nav_status(int *col) {
  *col = C_C;
  if (LN.mode == "HOLD") return "HOLDING";
  if (LN.has_hold && LN.hold.armed) return "HOLD ARMED";
  if (LN.mode == "HDG") return LN.hdg_icpt ? "INTERCEPT" : "HDG SEL";
  if (LN.mode == "PVOR") return "PVOR";
  if (LN.dr || (!LN.to_it && FPL.n > 0)) { *col = C_Y; return "FPL UNLINKED"; }
  if (LN.appr == 1) return "APPR ARMED";
  if (LN.offset != 0) return F("SXTK %.1f%s", std::fabs(LN.offset), LN.offset > 0 ? "R" : "L");
  return nullptr;
}
static const char *appr_title() {
  if (FPL.arr.app.empty() || !FPL.has_dest) return nullptr;
  const char *a = FPL.arr.app.c();
  const char *t = "RNV";
  switch (a[0]) { case 'R': t = "RNV"; break; case 'V': case 'D': case 'S': t = "VOR"; break; case 'N': case 'Q': t = "NDB"; break; case 'I': t = "ILS"; break; case 'L': t = "LOC"; break; case 'P': t = "GPS"; break; }
  char rw[5] = "";
  for (const char *p = a; *p; p++) if (p[0] >= '0' && p[0] <= '9' && p[1] >= '0' && p[1] <= '9') { rw[0] = p[0]; rw[1] = p[1]; if (p[2] == 'L' || p[2] == 'R' || p[2] == 'C') rw[2] = p[2]; break; }
  return F("%s %s %s", FPL.dest.id.c(), t, rw);
}
static const Wpt *fr_w() { if (LN.has_fr_pt) { static Wpt w; w = Wpt(); w.id = LN.fr_pt.id.c(); w.lat = LN.fr_pt.lat; w.lon = LN.fr_pt.lon; return &w; } return LN.fr_it ? &itp(LN.fr_it)->w : nullptr; }

// FR / TO / NX block (rows 3..7), 1002 layout [35]; nxmode: NX field open for linking (manual 3-42)
static void nav_top2(View &v, bool nxmode, bool notimes) {
  double gs = std::fmax(POS.gs, 60);
  const Wpt *f = fr_w();
  const Item *toi = LN.to_it ? itp(LN.to_it) : nullptr;
  const Wpt *to = toi ? &toi->w : nullptr;
  int ti = to_index();
  int j = ti ? next_wpt(ti) : 0;
  const Wpt *nx = j ? &IT(j).w : nullptr;
  T(v, 3, 1, "FR", C_LA, true); FLD(v, 3, 4, f ? f->id.c() : "----------", C_G, "fr", 7);
  // procedural legs (p.41): path type instead of course / distance; floating terminators no times
  const char *to_lbl = (toi && !LN.has_fr_pt && !toi->proc.empty()) ? leg_label(toi, DEGS) : nullptr;
  bool to_flt = toi && is_floating(toi);
  if (to && !nxmode) {
    if (to_lbl) T(v, 4, 2, to_lbl, C_M, true); else { T(v, 4, 2, deg(LN.dtk), C_M, true); TR(v, 4, F("%sNM", fmt_dist(LN.dist_to)), C_M, true, 12); }
    if (!notimes && !to_flt) TR(v, 4, hplus(LN.ete), C_M, true, 17);
  }
  T(v, 5, 1, "TO", C_LA, true); FLD(v, 5, 4, to ? to->id.c() : "----------", C_M, "to", 7);
  if (to && !nxmode && !notimes && !to_flt) T(v, 5, 14, hhmm(POS.zulu + LN.ete * 60), C_M);
  if (to && !nxmode && to_flt && !toi->nav_id.empty()) T(v, 5, 14, toi->nav_id.c(), C_M);
  if (nxmode) { T(v, 7, 1, "NX", C_LA, true); FLD(v, 7, 4, "-----", C_G, "nx", 5); }
  else if (nx) {
    const Item &N = IT(j);
    double c = 0, d = 0; leg(to, nx, &c, &d);
    const char *nx_lbl = !N.proc.empty() ? leg_label(&N, DEGS) : nullptr;
    if (nx_lbl) T(v, 6, 2, nx_lbl, C_G, true); else { T(v, 6, 2, deg(c), C_G, true); TR(v, 6, F("%sNM", fmt_dist(d)), C_G, true, 12); }
    T(v, 7, 1, "NX", C_LA, true); T(v, 7, 4, nx->id.c(), C_G);
    if (is_floating(&N) || to_flt) { if (!N.nav_id.empty()) T(v, 7, 14, N.nav_id.c(), C_G); }
    else if (!notimes) { TR(v, 6, hplus(d / gs * 60), C_G, true, 17); T(v, 7, 14, hhmm(POS.zulu + (LN.ete + d / gs * 60) * 60), C_G); }
  } else { T(v, 7, 1, "NX", C_LA, true); T(v, 7, 4, "----------", C_G); }
}
static void nav_nx_list(View &v) {
  int ti = to_index(), n = 0;
  for (int k = ti + 1; k <= FPL.n; k++) {
    const Item &it = IT(k);
    if (it.t == IT_WPT) { if (++n > 9) break; T(v, n + 1, 14, F("%2d", k), C_W); T(v, n + 1, 17, sub_s(it.w.id.c(), 1, 8), C_G); }
  }
}
static const char *xtk_txt() { double x = LN.xtk; return F("%s%.2f", x >= 0 ? "R" : "L", std::fmin(99.99, std::fabs(x))); }
static const char *fs_txt() { return LN.appr == 2 ? "(A)" : (LN.fs < 2 ? "(T)" : "(E)"); }
static const char *wind_txt() { return F("%03dT/%3d", (int)lua_mod(std::floor(norm360(POS.wind_dir) + 0.5), 360), (int)std::floor(POS.wind_spd + 0.5)); }
static void appr_prompt(View &v) {
  if (LN.appr == 2) { T(v, 6, 20, "CNCL", C_W, true); PR(v, 7, "APPR"); }
  else if (LN.appr == 1) { T(v, 6, 20, "ACT", C_W, true); PR(v, 7, "APPR"); }
  else if (!FPL.arr.app.empty() && appr_type_ok() && lnav_appr_avail()) { T(v, 6, 20, "ARM", C_W, true); PR(v, 7, "APPR"); }
  else TR(v, 7, "APPR", C_GR, true);
}
static void appr_lsk() {
  if (LN.appr == 2) { const char *e = nullptr; if (!lnav_missed_appr(&e)) flash(e ? e : "NOT AVAILABLE"); }
  else if (LN.appr == 1) { if (lnav_act_appr()) goto_page("HDGPG"); }
  else if (!FPL.arr.app.empty()) { if (!lnav_arm_appr()) flash("APPR NOT AVAILABLE"); }
}
static int base_field(const char *page, const char *id, int op, const char *b, const char **err) {
  const Page *p = page_find_base(page);
  return (p && p->field) ? p->field(id, op, b, err) : (op == FE_HAS ? 0 : -1);
}

// ---------------------------------------------------------------- NAV 1/3..3/3, NAV APPR
static int nl_pages();
static void navleg_build(View &v, int sub);
static int three() { return 3; }
static void nav_build(View &v, int sub) {
  v.title = "NAV"; v.tgap = 4;
  // NX link after an off-plan TO / DTO (manual p.183): the NAV LEG page with the NX field open
  if (CTX.want_nx) { CTX.want_nx = false; CTX.nl_cur = "nx"; goto_page("NAVLEG"); v.n = nl_pages(); navleg_build(v, UI.sub); return; }
  bool ap = LN.appr == 2;
  if (ap) { v.title = "NAV APPR"; v.tgap = 1; }
  if (sub <= 2) {
    bool nxm = cur_is("nx");
    int sc; const char *st = nav_status(&sc);
    if (ap) { const char *an = appr_title(); if (an) T(v, 2, 1, an, C_C, true); }
    else if (st) T(v, 2, 1, st, sc, true);
    nav_top2(v, nxm, false);
    if (nxm) { nav_nx_list(v); PR(v, 11, "RETURN"); return; }
    vline(v, 18.1, 2.4, 7.9); hline(v, 8.0);
    PR(v, 3, "HDG"); PR(v, 5, "MNVR");
    appr_prompt(v);
    if (sub == 1) {
      T(v, 9, 1, F("XTK%s", fs_txt()), C_LA, true); T(v, 9, 8, xtk_txt(), C_G);
      T(v, 9, 14, "GS", C_LA, true); TR(v, 9, F("%d", (int)std::floor(POS.gs + 0.5)), C_G);
      T(v, 10, 1, "WND", C_LA, true); T(v, 10, 5, wind_txt(), C_G);
      double anp; nav_mode(&anp);
      T(v, 10, 14, "ANP", C_LA, true); TR(v, 10, F("%.2f", anp), C_G);
      if (ap) { T(v, 11, 1, "VDEV", C_LA, true); TR(v, 11, F("%+d", (int)std::floor(VN.vdev + 0.5)), C_G, false, 12); }
      bool man; double r = rnp(&man);
      T(v, 11, 14, man ? "RNP(M)" : "RNP", C_LA, true); TR(v, 11, F("%.2f", r), C_G);
    } else {
      const Wpt *to = LN.to_it ? &itp(LN.to_it)->w : nullptr;
      T(v, 9, 1, F("XTK %s", fs_txt()), C_LA, true); T(v, 9, 9, xtk_txt(), C_G);
      T(v, 9, 16, "GS", C_LA, true); TR(v, 9, F("%d", (int)std::floor(POS.gs + 0.5)), C_G);
      double hw = POS.wind_spd * std::cos((POS.wind_dir - POS.trk) * D2R);
      T(v, 10, 1, hw >= 0 ? "HEADWIND" : "TAILWIND", C_LA, true); TR(v, 10, F("%d", (int)std::floor(std::fabs(hw) + 0.5)), C_G, false, 13);
      T(v, 10, 16, "BRG", C_LA, true); TR(v, 10, to ? deg(norm360(gc_brg(POS.lat, POS.lon, to->lat, to->lon) - POS.magvar)) : F("---%c", DEG), C_G);
      T(v, 11, 1, "WIND", C_LA, true); T(v, 11, 6, wind_txt(), C_G);
      double tke = norm180(POS.trk_mag - LN.dtk);
      T(v, 11, 16, "TKE", C_LA, true); TR(v, 11, F("%s%03d%c", tke >= 0 ? "R" : "L", (int)std::floor(std::fabs(tke) + 0.5), DEG), C_G);
    }
  } else {
    // NAV 3/3 [45]: FMS position, RNP / ANP, nav mode, bearing / distance to the end of approach
    double anp; const char *mode = nav_mode(&anp);
    bool man; double r = rnp(&man);
    L(v, 2, 1, "FMS1 POS"); L(v, 2, 15, "RNP"); LR(v, 2, "ANP");
    T(v, 3, 1, lat11(POS.lat), C_G); T(v, 4, 1, lon11(POS.lon), C_G);
    TR(v, 3, F("%s%.2f/ %.2f", man ? "(M)" : "", r, anp), C_G);
    LR(v, 4, "NAV MODE"); TR(v, 5, mode, streq(mode, "GPS") ? C_G : C_Y);
    L(v, 7, 1, "BRG /DIST TO EOA");
    double eoa = appr_eoa_dist();
    if (has(eoa) && eoa != 0 && FPL.has_dest) {
      const Wpt &e = FPL.dest;
      double c = norm360(gc_brg(POS.lat, POS.lon, e.lat, e.lon) - POS.magvar);
      T(v, 8, 1, F("%s/%s", deg(c), fmt_dist(eoa)), C_G); T(v, 8, 12, "NM", C_G, true);
    } else { T(v, 8, 1, F("---%c/**.*", DEG), C_G); T(v, 8, 10, "NM", C_G, true); }
    PR(v, 9, "UPDATE SENS");
    PL(v, 11, "HOLD POS"); PR(v, 11, "SENSORS");
  }
}
static void nav_lsk(char s, int r, int sub) {
  if (sub == 3) {
    if (s == 'L' && r == 1) { CTX.dp_has = false; CTX.dp_np = false; CTX.dp_verify = false; goto_page("DEFPOS"); }
    else if (s == 'L' && r == 5) goto_page("HOLDPOS");
    else if (s == 'R' && r == 4) flash("SENSORS UPDATED");
    else if (s == 'R' && r == 5) goto_page("DATA", 2);
    return;
  }
  if (cur_is("nx")) { if (s == 'L' && r == 3) set_cursor("nx"); else if (s == 'R' && r == 5) UI.cur = ""; return; }
  if (s == 'R' && r == 3) { appr_lsk(); return; }
  // FR / TO / NX: the NAV LEG page with that field open (manual p.181)
  if (s == 'L' && r == 1) { CTX.nl_cur = "fr"; goto_page("NAVLEG"); }
  else if (s == 'L' && r == 2) { CTX.nl_cur = "to"; goto_page("NAVLEG"); }
  else if (s == 'L' && r == 3 && LN.to_it) { CTX.nl_cur = "nx"; goto_page("NAVLEG"); }
  else if (s == 'R' && r == 1) goto_page("HDGPG"); else if (s == 'R' && r == 2) goto_page("MNVR");
}
static int nav_fields(const char *id, int op, const char *b, const char **err) { return base_field("NAV", id, op, b, err); }

// ---------------------------------------------------------------- NAV LEG (manual 1002.6 p.181 "Manual Leg Change")
static const int NL_ROWS = 8;
static int nl_list(int *l) { int n = 0; for (int k = 1; k <= FPL.n; k++) if (IT(k).t == IT_WPT && !IT(k).has_cond) l[n++] = k; return n; }
static int nl_pages() { int l[MAXI]; int p = (nl_list(l) + NL_ROWS - 1) / NL_ROWS; return p < 1 ? 1 : p; }
static int nl_page_of(int ref) {
  if (!ref) return 1;
  int l[MAXI]; int n = nl_list(l);
  for (int i = 0; i < n; i++) if (l[i] >= ref) return i / NL_ROWS + 1;
  return nl_pages();
}
static void nl_back() { if (UI.page != "NAVLEG") return; go_back(); if (UI.page != "NAV") goto_page("NAV"); }
static void navleg_open() {
  UI.cur = !CTX.nl_cur.empty() ? CTX.nl_cur.c() : "fr"; CTX.nl_cur = ""; UI.buf = "";
  int ref = cur_is("fr") ? (fr_index() ? fr_index() : to_index()) : to_index();
  int p = nl_page_of(ref), np = nl_pages();
  UI.sub = p < np ? p : np;
}
static void navleg_build(View &v, int sub) {
  v.title = "NAV LEG"; v.tgap = 3; v.pgfmt = "%d/%2d";
  const Wpt *f = fr_w();
  const Wpt *to = LN.to_it ? &itp(LN.to_it)->w : nullptr;
  int ti = to_index(); int j = ti ? next_wpt(ti) : 0;
  const Wpt *nx = j ? &IT(j).w : nullptr;
  T(v, 3, 1, "FR", C_LA, true); FLD(v, 3, 4, f ? f->id.c() : "----------", C_G, "fr", 10);
  T(v, 5, 1, "TO", C_LA, true); FLD(v, 5, 4, to ? to->id.c() : "----------", C_M, "to", 10);
  T(v, 7, 1, "NX", C_LA, true);
  if (cur_is("nx")) FLD(v, 7, 4, "-----", C_G, "nx", 10); else T(v, 7, 4, nx ? nx->id.c() : "----------", C_G);
  int l[MAXI]; int n = nl_list(l), np = nl_pages();
  int pg = sub < 1 ? 1 : (sub > np ? np : sub);
  for (int r = 1; r <= NL_ROWS; r++) {
    int idx = (pg - 1) * NL_ROWS + r;
    if (idx > n) break;
    const Item &it = IT(l[idx - 1]);
    T(v, r + 2, 14, F("%2d", l[idx - 1]), C_W);
    T(v, r + 2, 17, sub_s(F("%s%s", it.w.id.c(), it.ovfly ? "*" : ""), 1, 8), C_G);
  }
  PR(v, 11, "RETURN");
}
static void navleg_lsk(char s, int r, int) {
  if (s == 'L' && r == 1) set_cursor("fr");
  else if (s == 'L' && r == 2) set_cursor("to");
  else if (s == 'L' && r == 3 && LN.to_it) set_cursor("nx");
  else if (s == 'R' && r == 5) nl_back();
}
static void cb_nl_fr(const Wpt &w) {
  Pt p; p.id = w.id.c(); p.lat = w.lat; p.lon = w.lon;
  lnav_set_leg_pt(&p, LN.to_it, "relink FR off plan");
  CTX.nl_cur = "to"; CTX.after_wi = "NAVLEG";
}
static int navleg_fields(const char *id, int op, const char *b, const char **err) {
  bool k = streq(id, "fr") || streq(id, "to") || streq(id, "nx");
  if (op == FE_HAS) return k;
  if (!k || op == FE_PM) return -1;
  if (streq(id, "fr")) {
    if (!*b) { UI.cur = "to"; return 1; }
    if (is_digits(b)) return base_field("NAV", "fr", FE_ENTER, b, err);
    ask_wpt(b, pos_wpt(), cb_nl_fr);
    return 1;
  }
  int res = base_field("NAV", id, FE_ENTER, b, err);
  if (res == 0) return 0;
  if (UI.page == "NAVLEG") nl_back();   // (off the plan: WPT INFO is open now, the NX field follows)
  return 1;
}

// ---------------------------------------------------------------- NAV REF [44]
static void navref_build(View &v, int) {
  v.title = "NAV REF";
  double anp; const char *mode = nav_mode(&anp);
  bool man; double r = rnp(&man);
  L(v, 2, 15, "RNP"); LR(v, 2, "ANP");
  if (man) T(v, 3, 11, "(M)", C_G, true);
  FLD(v, 3, 15, F("%.2f", r), C_G, "rnp", 4);
  TR(v, 3, F("/%5.2f", anp), C_G);
  L(v, 4, 1, "GNSS SELECT"); LR(v, 4, "NAV MODE");
  PL(v, 5, SETTINGS.gps_desel ? "OFF" : "AUTO"); TR(v, 5, mode, C_G);
  LR(v, 6, "TIME IN");
  if (!(CTX.nm_mode == mode) || isnil(CTX.nm_since)) CTX.nm_since = POS.zulu;
  CTX.nm_mode = mode;
  TR(v, 7, hplus(lua_mod(POS.zulu - CTX.nm_since, 86400) / 60), C_G);
  PR(v, 11, "RETURN");
}
static void navref_lsk(char s, int r, int) {
  if (s == 'R' && r == 1) set_cursor("rnp");
  else if (s == 'L' && r == 2) { SETTINGS.gps_desel = !SETTINGS.gps_desel; save_request(); }
  else if (s == 'R' && r == 5) go_back();
}
static int navref_fields(const char *id, int op, const char *b, const char **err) {
  if (!streq(id, "rnp")) return op == FE_HAS ? 0 : -1;
  if (op == FE_HAS) return 1;
  if (op == FE_PM) return -1;
  if (!*b || streq(b, "0")) { SETTINGS.rnp_man = NIL; return 1; }
  double n = tonum(b); if (isnil(n) || n < 0.1 || n > 99.99) { *err = "INVALID ENTRY"; return 0; }
  SETTINGS.rnp_man = n; save_request(); return 1;
}

}  // namespace s2

// ---------------------------------------------------------------- ON/OFF DIM window [9-12]
using namespace s2;
enum { DW_MAIN, DW_DISPLAY, DW_OFF };
static void win_clear(View &v, int c0) {
  for (int r = 2; r <= 11; r++) {
    int c = 1;
    while (c <= 24) {
      const Cell &e = v.cells[r][c];
      if (e.ch && e.ch != ' ') {
        int c2 = c;
        while (c2 < 24 && v.cells[r][c2 + 1].ch && v.cells[r][c2 + 1].ch != ' ') c2++;
        if (c2 >= c0) for (int k = c; k <= c2; k++) v.cells[r][k] = Cell();
        c = c2 + 1;
      } else c++;
    }
    for (int k = c0; k <= 24; k++) v.cells[r][k] = Cell();
  }
}
void s2_dim_build(View &v) {
  win_clear(v, 15);
  int w = CTX.dimw;
  if (w == DW_DISPLAY) { PR(v, 3, "UP"); PR(v, 5, "DOWN"); PR(v, 7, "CANCEL"); PR(v, 9, "VIDEO"); }
  else if (w == DW_OFF) { PR(v, 3, "CONFIRM"); TR(v, 4, "OFF", C_W); PR(v, 7, "CANCEL"); PR(v, 9, "CONFIRM"); TR(v, 10, "STANDBY", C_W); }
  else { PR(v, 3, "BRIGHT"); PR(v, 5, "DIM"); PR(v, 7, "CANCEL"); PR(v, 9, "DISPLAY"); PRI(v, 11, "OFF"); }
  for (int r = 0; r < 12; r++) for (int c = 0; c < 25; c++) v.ov_cells[r][c] = Cell();
  for (int r = 2; r <= 11; r++) for (int c = 15; c <= 24; c++) v.ov_cells[r][c] = v.cells[r][c];
  v.overlay = true; v.ov_c0 = 14.1; v.ov_r0 = 1.3; v.ov_r1 = 11.98;
}
void s2_dim_lsk(int r) {
  int w = CTX.dimw;
  if (w == DW_DISPLAY) {
    double o = nz(SETTINGS.disp_off);
    if (r == 1) { SETTINGS.disp_off = std::fmin(0.5, o + 0.1); save_request(); }
    else if (r == 2) { SETTINGS.disp_off = std::fmax(-0.5, o - 0.1); save_request(); }
    else if (r == 3) CTX.dimw = DW_MAIN;
    else if (r == 4) { UI.dim_inset = false; CTX.dimw = DW_MAIN; CTX.video = true; }
  } else if (w == DW_OFF) {
    if (r == 1) { UI.dim_inset = false; CTX.dimw = DW_MAIN; PWR.hard_off = true; PWR.user_off = true; dlog(1, "FMS off (CONFIRM OFF)"); }
    else if (r == 3) CTX.dimw = DW_MAIN;
    else if (r == 4) { UI.dim_inset = false; CTX.dimw = DW_MAIN; PWR.user_off = true; PWR.stby_z = POS.zulu; dlog(1, "FMS to standby"); }
  } else {
    D b = CUR->u_brt;
    if (r == 1) set(b, std::fmin(1, get(b) + 0.1));
    else if (r == 2) set(b, std::fmax(0.1, get(b) - 0.1));
    else if (r == 3) UI.dim_inset = false;
    else if (r == 4) CTX.dimw = DW_DISPLAY;
    else if (r == 5) CTX.dimw = DW_OFF;
  }
}

namespace s2 {
// ---------------------------------------------------------------- MESSAGE [11, 43]
static int one() { return 1; }
static void msg_close() { for (int i = 0; i < CUR->nmsgs; i++) CUR->msgs[i].new_ = false; }
static void msg_build(View &v, int) {
  v.title = "MESSAGE";
  int r = 3;
  for (int i = 0; i < 6 && i < CUR->nmsgs && r <= 9; i++) {
    const Msg &m = CUR->msgs[i];
    T(v, r, 1, sub_s(m.text.c(), 1, 24), m.new_ ? C_W : C_D);
    if (std::strstr(m.text.c(), "GNSS") || std::strstr(m.text.c(), "GPS")) if (r == 3 || r == 5 || r == 7 || r == 9) PR(v, r, "NAV REF");
    r++;
  }
  if (CUR->nmsgs == 0) T(v, 3, 1, "NO MESSAGES", C_W);
  PL(v, 11, "UNILINK"); PR(v, 11, "RETURN");
}
static void msg_lsk(char s, int r, int) {
  if (s == 'R' && r == 5) { msg_close(); go_back(); return; }
  if (s == 'L' && r == 5) { msg_close(); goto_page("DL"); return; }
  if (s == 'R' && r <= 4) { msg_close(); goto_page("NAVREF"); }
}

// ---------------------------------------------------------------- INIT [152]
static const char *exp_date() {
  // NAVDB.eff "...- DD/MON/YYYY" or "DD/MON/YYYY" -> DD-MON-YY, else AIRAC <cycle>
  const char *e = navdb::eff(); if (!e) e = "";
  static char out[24];
  const char *best = nullptr;
  for (const char *p = e; *p; p++) {
    if (*p >= '0' && *p <= '9' && (p == e || !(p[-1] >= '0' && p[-1] <= '9'))) {
      const char *q = p; while (*q >= '0' && *q <= '9') q++;
      if (*q != '/') continue;
      const char *a = q + 1; int na = 0; while ((a[na] >= 'A' && a[na] <= 'Z') || (a[na] >= 'a' && a[na] <= 'z')) na++;
      if (!na || a[na] != '/') continue;
      const char *y = a + na + 1; int ny = 0; while (y[ny] >= '0' && y[ny] <= '9') ny++;
      if (!ny) continue;
      bool after_dash = false; for (const char *b = p - 1; b >= e && (*b == ' ' || *b == '-'); b--) if (*b == '-') after_dash = true;
      if (!best || after_dash) best = p;
      if (after_dash) break;
    }
  }
  if (!best) { std::snprintf(out, sizeof out, "AIRAC %s", navdb::cycle()); return out; }
  int n = 0; const char *p = best;
  while (*p && n < 20) { char c = *p; if (c == '/') c = '-'; else if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'))) break; out[n++] = c; p++; }
  out[n] = 0;
  // -(dd)(dd)$ -> -dd (25-NOV-2026 -> 25-NOV-26)
  char *ld = std::strrchr(out, '-');
  if (ld && slen(ld + 1) == 4 && is_digits(ld + 1)) { ld[1] = ld[3]; ld[2] = ld[4]; ld[3] = 0; }
  return out;
}
static int init_fields(const char *id, int op, const char *, const char **) {
  if (!streq(id, "accept")) return op == FE_HAS ? 0 : -1;
  if (op == FE_HAS) return 1;
  if (op == FE_PM) return -1;
  PWR.accepted = true; UI.cur = ""; CTX.init_xfl = false; dlog(1, "INIT position accepted"); return 1;
}
static void init_build(View &v, int) {
  v.title = "INIT";
  if (!PWR.accepted) v.tleft = "POS";
  int dc = PWR.accepted ? C_G : C_W;
  LR(v, 2, "DATE"); L(v, 3, 1, "INITIAL POS"); TR(v, 3, sim_date(), dc);
  L(v, 4, 1, "ID"); T(v, 4, 5, CTX.init_xfl ? "<XFILL>" : (gps_ok() ? "<GPS>" : "<DR>"), C_G); LR(v, 4, "UTC");
  T(v, 5, 1, lat11(POS.lat), dc); TR(v, 5, F("%s:%02d", hhmm(POS.zulu), (int)std::floor(lua_mod(POS.zulu, 60))), dc);
  T(v, 6, 1, lon11(POS.lon), dc);
  if (xfill_avail("INIT")) PR(v, 7, "XFILL");   // manual 3-156: dual installation, data valid in the other FMS
  L(v, 8, 1, "NAV DATABASE EXPIRES");
  T(v, 9, 1, exp_date(), C_G); if (xfill_avail("MSTR")) PR(v, 9, "MSTR XFILL");
  L(v, 10, 9, "PERF DB"); TR(v, 10, "------", C_G);
  if (!PWR.accepted) { char a[8]; std::snprintf(a, sizeof a, "%cACCEPT", ARR_L); FLD(v, 11, 1, a, C_W, "accept"); }
  L(v, 11, 9, "FMC VER"); TR(v, 11, sw_ver(), C_G);
  if (!PWR.accepted && !has_cur()) UI.cur = "accept";
}
static void init_lsk(char s, int r, int) {
  if (s == 'L' && r == 5 && !PWR.accepted) { const char *e = nullptr; init_fields("accept", FE_ENTER, "", &e); }
  else if (s == 'R' && r == 3 && xfill_avail("INIT")) fms_xfill("INIT");
  else if (s == 'R' && r == 4 && xfill_avail("MSTR")) fms_xfill("MSTR");
}
// POWER FAIL / STANDBY RESUME [240]
static void stby_build(View &v, int) {
  v.title = PWR.resume_kind == "POWER" ? "POWER FAIL" : "STANDBY RESUME"; v.title_col = C_W; v.nopage = true;
  const char *la = lat11(POS.lat);
  T(v, 3, 4, "POS", C_W); T(v, 3, 9, F("%c%s", la[0], la + 2), C_G); T(v, 4, 9, lon11(POS.lon), C_G);
  T(v, 6, 4, "UTC", C_W); T(v, 6, 15, hhmm(POS.zulu), C_G);
  int sec = (int)std::floor(nz(PWR.off_time));
  T(v, 8, 2, "DURATION", C_W); T(v, 8, 13, F("%d MIN %d SEC", sec / 60, sec % 60), C_G);
  T(v, 10, 1, "** PRESS ANY MODE KEY **", C_G); T(v, 11, 1, "**    TO CONTINUE     **", C_G);
}

// ---------------------------------------------------------------- DATA 1/4 .. 4/4 [16-26]
static const char *lr1(double x) { return F("%s%04.1f", x < 0 ? "L " : "R ", std::fabs(x)); }
static int four() { return 4; }
static void data_open() { CTX.d3sel = false; }
static void data_build(View &v, int sub) {
  v.title = "DATA";
  if (sub == 1) {
    PL(v, 3, "NAV DATA"); PL(v, 5, "PILOT DATA"); PL(v, 7, "CO DATA"); PL(v, 9, "DISK"); PL(v, 11, "TAWS");
    PR(v, 3, "CABIN DISP"); PR(v, 5, "EFIS DISP"); PR(v, 7, "UNILINK"); if (xfill_menu_avail()) PR(v, 9, "X FILL"); PR(v, 11, "MAINT");
  } else if (sub == 2) {
    double anp; const char *mode = nav_mode(&anp);
    LR(v, 2, "NAV MODE"); TR(v, 3, mode, streq(mode, "GPS") ? C_G : C_Y);
    T(v, 4, 16, "ANP=", C_LA, true); TR(v, 4, F("%.2f", anp), C_G);
    PL(v, 3, ""); T(v, 3, 2, "GPS1", C_G, true);
    T(v, 3, 8, SETTINGS.gps_desel ? "(D)" : (POS.valid ? "NAV" : "FAIL"), (SETTINGS.gps_desel || !POS.valid) ? C_Y : C_G);
    PR(v, 5, "ADC1");
    T(v, 7, 15, "DME", C_G, true); PR(v, 7, "");
    T(v, 9, 15, "VOR", C_G, true); PR(v, 9, "");
  } else if (sub == 3) {
    L(v, 2, 1, "FMS1 POS");
    T(v, 3, 1, lat11(POS.lat), C_G); T(v, 4, 1, lon11(POS.lon), C_G);
    if (CTX.d3sel) {
      L(v, 2, 17, "GPS1 POS");
      TR(v, 3, lat11(POS.lat), C_G); TR(v, 4, lon11(POS.lon), C_G);
      L(v, 5, 3, "DIFF"); T(v, 5, 8, "N  00 00.00", C_G, true); T(v, 6, 8, "E 000 00.00", C_G, true);
      T(v, 7, 2, "GPS1", C_G, true);
    } else { PL(v, 7, ""); T(v, 7, 2, "GPS1", C_G, true); }
    T(v, 7, 8, SETTINGS.gps_desel ? "(D)" : "0.0", C_G);
  } else {
    double th = sim("sim/flightmodel/position/theta"), ph = sim("sim/flightmodel/position/phi");
    if (!(th == th)) th = 0; if (!(ph == ph)) ph = 0;
    bool mh = has(SETTINGS.man_hdg);
    L(v, 2, 1, "HDG("); T(v, 2, 5, mh ? "MAN" : "GMK", C_G, true); L(v, 2, 8, ")");
    FLD(v, 3, 1, deg(POS.hdg_mag), C_G, "hdg", 4);
    LR(v, 2, "DATE"); TR(v, 3, sim_date(), C_G);
    L(v, 4, 1, "PITCH("); T(v, 4, 7, "GMK", C_G, true); L(v, 4, 10, ")");
    T(v, 5, 1, F("%s %04.1f", th >= 0 ? "+" : "-", std::fabs(th)), C_G);
    LR(v, 4, "UTC"); TR(v, 5, F("%s:%02d", hhmm(POS.zulu), (int)std::floor(lua_mod(POS.zulu, 60))), C_G);
    L(v, 6, 1, "ROLL("); T(v, 6, 6, "GMK", C_G, true); L(v, 6, 9, ")");
    T(v, 7, 1, lr1(ph), C_G);
    LR(v, 6, "ROLL CMD"); TR(v, 7, LN.valid ? lr1(LN.roll) : "----", C_G);
    L(v, 8, 1, "VARIATION");
    double mv = POS.magvar; bool man = has(SETTINGS.man_var);
    FLD(v, 9, 1, F("%s%03d%s", mv < 0 ? "W" : "E", (int)std::floor(std::fabs(mv) + 0.5), man ? "(MAN)" : ""), man ? C_C : C_G, "var", 4);
    L(v, 10, 1, "MAGVAR("); T(v, 10, 8, "I", C_G, true); L(v, 10, 10, ")");
    T(v, 11, 1, "2025 REV 00", C_G);
  }
}
static void data_lsk(char s, int r, int sub) {
  if (sub == 1) {
    if (s == 'L') {
      if (r == 1) goto_page("NAVDATA"); else if (r == 2) goto_page("PLTMENU"); else if (r == 3) flash("NO CO DATA BASE");
      else if (r == 4) goto_page("DISK"); else if (r == 5) flash("TAWS NOT CONFIGURED");
    } else {
      if (r == 1) goto_page("CABIN"); else if (r == 2) flash("EFIS DISP NOT CONFIGURED"); else if (r == 3) goto_page("DL");
      else if (r == 4) { if (xfill_menu_avail()) fms_xfill("MSTR"); } else if (r == 5) goto_page("MAINT");
    }
  } else if (sub == 2) {
    if (s == 'L' && r == 1) goto_page("GPSSTAT"); else if (s == 'R' && r == 2) goto_page("ADCSTAT");
    else if (s == 'R' && r == 3) goto_page("DMESTAT"); else if (s == 'R' && r == 4) goto_page("VORSTAT");
  } else if (sub == 3) {
    if (s == 'L' && r == 1) { CTX.dp_has = false; CTX.dp_np = false; CTX.dp_verify = false; goto_page("DEFPOS"); }
    else if (s == 'L' && r == 3) CTX.d3sel = !CTX.d3sel;
  } else {
    if (s == 'L' && r == 1) set_cursor("hdg"); else if (s == 'L' && r == 4) set_cursor("var");
  }
}
static bool data_on_list() { if (UI.page == "DATA" && cur_is("hdg")) { goto_page("HDGSRC"); return true; } return false; }
static int data_fields(const char *id, int op, const char *b, const char **err) {
  bool var = streq(id, "var"), hdg = streq(id, "hdg");
  if (op == FE_HAS) return var || hdg;
  if (!(var || hdg) || op == FE_PM) return -1;
  if (!*b || streq(b, "0")) { if (var) SETTINGS.man_var = NIL; else SETTINGS.man_hdg = NIL; save_request(); return 1; }
  if (hdg) {
    double n = tonum(b); if (isnil(n) || n > 360) { *err = "INVALID ENTRY"; return 0; }
    SETTINGS.man_hdg = lua_mod(n, 360); save_request(); return 1;
  }
  char h = 0; const char *p = b;
  if (*p == 'E' || *p == 'W') h = *p++;
  const char *q = p; int nd = 0; while (*q >= '0' && *q <= '9') { q++; nd++; }
  if (!nd) { *err = "INVALID ENTRY"; return 0; }
  if (*q == '.') { q++; while (*q >= '0' && *q <= '9') q++; }
  if (*q) { *err = "INVALID ENTRY"; return 0; }
  double n = tonum(p); if (n > 180) { *err = "INVALID ENTRY"; return 0; }
  SETTINGS.man_var = h == 'W' ? -n : n; save_request(); return 1;
}

// ---------------------------------------------------------------- CABIN DISP [18]
struct Cab { const char *name; char side; int row; double dur; };
static const Cab CABIN[6] = {{"TAKE OFF", 'L', 1, 45}, {"OVER WATER", 'R', 1, 60}, {"CRUISE", 'L', 2, 30}, {"DESCENT", 'R', 2, 30}, {"TURBULENCE", 'L', 3, 20}, {"LANDING", 'R', 3, 30}};
static void cabin_build(View &v, int) {
  v.title = "CABIN DISP";
  for (int i = 1; i <= 6; i++) {
    const Cab &c = CABIN[i - 1];
    int r = 1 + c.row * 2;
    bool playing = CTX.cabin == i && lua_mod(POS.zulu - CTX.cabin_z, 86400) < c.dur;
    if (CTX.cabin == i && !playing) CTX.cabin = 0;
    if (c.side == 'L') { L(v, r - 1, 1, c.name); PL(v, r, playing ? "CANCEL" : "PLAY"); }
    else { LR(v, r - 1, c.name); PR(v, r, playing ? "CANCEL" : "PLAY"); }
  }
  PR(v, 11, "RETURN");
}
static void cabin_lsk(char s, int r, int) {
  if (s == 'R' && r == 5) { go_back(); return; }
  for (int i = 1; i <= 6; i++) if (CABIN[i - 1].side == s && CABIN[i - 1].row == r) { if (CTX.cabin == i) CTX.cabin = 0; else { CTX.cabin = i; CTX.cabin_z = POS.zulu; } }
}

// ---------------------------------------------------------------- MAINT [19], S/W VERSION [20]
static void maint_build(View &v, int) {
  v.title = "MAINT";
  PL(v, 3, "CONFIG"); PL(v, 5, "PAS"); PL(v, 7, "STATIC TEST"); PL(v, 9, "DYNAMIC TEST"); PL(v, 11, "S/W VERS");
  PR(v, 3, "MAINT LOG"); PR(v, 5, "CLEAR LOG"); PR(v, 7, "DIAG"); PR(v, 9, "PERF VER"); PR(v, 11, "RETURN");
}
static void maint_lsk(char s, int r, int) {
  if (s == 'L') {
    if (r == 1) goto_page("CONFIG");
    else if (r == 2) flash(POS.on_ground ? "PAS NOT INSTALLED" : "ON GROUND ONLY");
    else if (r == 3) sw_static_test();
    else if (r == 4) flash(POS.on_ground ? "TEST PASSED" : "ON GROUND ONLY");
    else if (r == 5) goto_page("SWVERS");
  } else {
    if (r == 1 || r == 3) goto_page("MAINTLOG");
    else if (r == 2) { DBG_errors = 0; DBG_last_error = ""; flash("LOG CLEARED"); }
    else if (r == 4) flash("NO ADVANCED PERFORMANCE");
    else if (r == 5) goto_page("DATA");
  }
}
static void swvers_build(View &v, int) {
  v.title = "S/W VERSION"; v.nopage = true;
  // SW_COMP["1002.6"]
  L(v, 5, 1, "FMC"); TR(v, 5, "1002.6", C_G, false, 10); L(v, 5, 13, "BSTRP"); TR(v, 5, "12.0", C_G);
  L(v, 6, 1, "CDU"); TR(v, 6, "10.6", C_G, false, 10); L(v, 6, 13, "PAS"); TR(v, 6, "11.0", C_G);
  L(v, 7, 1, "AUX"); TR(v, 7, "1.6", C_G, false, 10); L(v, 7, 13, "GG12W"); TR(v, 7, "FC05", C_G);
  PL(v, 11, "LOAD S/W"); PR(v, 11, "RETURN");
}
static void swvers_lsk(char s, int r, int) { if (s == 'L' && r == 5) goto_page("SWLOAD"); else if (s == 'R' && r == 5) go_back(); }

static const Page PA[] = {
  {"NAV", three, nav_build, nav_lsk, nullptr, "NAVMENU", nullptr, nullptr, nullptr, nullptr, nullptr, nav_fields},
  {"NAVLEG", nl_pages, navleg_build, navleg_lsk, navleg_open, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, navleg_fields},
  {"NAVREF", nullptr, navref_build, navref_lsk, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, navref_fields},
  {"MSG", one, msg_build, msg_lsk, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, msg_close, nullptr},
  {"INIT", nullptr, init_build, init_lsk, nullptr, "NAVMENU", nullptr, nullptr, nullptr, nullptr, nullptr, init_fields},
  {"STBY", nullptr, stby_build, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr},
  {"DATA", four, data_build, data_lsk, data_open, nullptr, nullptr, nullptr, data_on_list, nullptr, nullptr, data_fields},
  {"CABIN", nullptr, cabin_build, cabin_lsk, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr},
  {"MAINT", nullptr, maint_build, maint_lsk, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr},
  {"SWVERS", nullptr, swvers_build, swvers_lsk, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr},
};
}  // namespace s2

void sw1002_register_a() {
  for (auto &p : s2::PA) pages_register_1002(&p);
  // the S/W LOAD and WARNING pages of uns_sw.lua drawn in the 1002 style as well
  static Page swload, swwarn;
  if (const Page *p = page_find_base("SWLOAD")) { swload = *p; pages_register_1002(&swload); }
  if (const Page *p = page_find_base("SWWARN")) { swwarn = *p; pages_register_1002(&swwarn); }
}

}  // namespace uns
}  // namespace avx
}  // namespace t154
