// Tu-154M native, AVX: port of xp154 main_panel/uns1/uns_pages2.lua part B - FUEL 1/5..5/5, FUEL ONBOARD (by tank),
// FUEL OPTIONS, NAV DISPLAY, PATH VNAV 1/2 2/2, VWPT, VERTICAL TO, TEMP COMP (tcomp_corr / tcomp_cancel), HDG SOURCE,
// position bias (pos_bias_apply), radar waypoints (radar_wpt_add, D TO first choice), AFIS MENU, TERMINAL WX LIST / TERMINAL
// WX, REQUEST SIGMETS, WINDS ALOFT, the ACARS menu additions and the 10 s PERF / FUEL snapshot (frozen_build).
#include "uns_pg.h"

namespace t154 {
namespace avx {
namespace uns {

static const int LSKROW[6] = {0, 3, 5, 7, 9, 11};
static const char *i0(double x) { return isnil(x) ? "-----" : F("%d", (int)std::floor(x + 0.5)); }

// ---------------------------------------------------------------- FUEL
struct FuelC { double ff, gs, dist, fob, ete = NIL, eta = NIL, endur = NIL, range = NIL, req = NIL, ovhd = NIL, endur_d = NIL, range_d = NIL; const char *to; bool alt; };
static FuelC fuel_calc() {
  FuelC c;
  c.ff = has(CTX.fman_ff) ? CTX.fman_ff : POS.ff;
  c.gs = has(CTX.fman_gs) ? CTX.fman_gs : POS.gs;
  c.dist = PERF.dist_dest; c.to = FPL.has_dest ? FPL.dest.id.c() : "----"; c.alt = false; c.fob = POS.fob;
  if (CTX.fman_has_alt) { c.dist = gc_dist(POS.lat, POS.lon, CTX.fman_alt.lat, CTX.fman_alt.lon); c.to = CTX.fman_alt.id.c(); c.alt = true; }
  if (has(c.dist) && c.gs > 30) { c.ete = c.dist / c.gs * 60; c.eta = lua_mod(POS.zulu + c.ete * 60, 86400); }
  if (c.ff > 50) {
    c.endur = POS.fob / c.ff * 60; c.range = c.endur / 60 * c.gs;
    if (has(c.ete)) { c.req = c.ff * c.ete / 60; c.ovhd = POS.fob - c.req; c.endur_d = std::fmax(0, c.ovhd) / c.ff * 60; c.range_d = c.endur_d / 60 * c.gs; }
  }
  return c;
}
static double zfw() { return has(FUELD.zfw_man) ? FUELD.zfw_man : FUELD.bow + FUELD.pax * FUELD.pax_wt + FUELD.cargo; }
static double reserves() { return has(FUELD.res) ? FUELD.res : FUELD.alt_f + FUELD.hold_f + FUELD.extra; }
static const char *nmkg(double a, double ff) {
  if (ff <= 50) return "---";
  const char *s = F("%.3f", a / ff);
  return s[0] == '0' ? s + 1 : s;
}
static int five() { return 5; }
static int two() { return 2; }
static void fuel_open() { CTX.fman_ff = NIL; CTX.fman_gs = NIL; CTX.fman_has_alt = false; if (FUELD.init && FUELD.fob_conf) UI.sub = 2; }
static void fuel_build(View &v, int sub) {
  v.title = "FUEL";
  const Fueld &Fd = FUELD;
  if (sub == 1) {
    LB(v, 2, 1, "BASIC WT"); T(v, 2, 10, "KGS", C_C); LBR(v, 2, "ALTERNATE");
    FLD(v, 3, 1, F("%d", (int)Fd.bow), C_G, "bow", 6); FLD(v, 3, 1, F("%d", (int)Fd.alt_f), C_G, "altf", 5, true);
    LB(v, 4, 1, "PAX("); FLD(v, 4, 5, lpad(F("%d", (int)Fd.pax), 3), C_G, "paxn", 3); LB(v, 4, 8, F(")@%d", (int)Fd.pax_wt)); LBR(v, 4, "HOLD");
    FLD(v, 5, 1, F("%d", (int)(Fd.pax * Fd.pax_wt)), C_G, "paxw", 5); FLD(v, 5, 1, F("%d", (int)Fd.hold_f), C_G, "holdf", 5, true);
    LB(v, 6, 1, "CARGO"); LBR(v, 6, "EXTRA");
    FLD(v, 7, 1, F("%d", (int)Fd.cargo), C_G, "cargo", 5); FLD(v, 7, 1, F("%d", (int)Fd.extra), C_G, "extra", 5, true);
    LB(v, 8, 1, "ZFW"); LBR(v, 8, "TOTAL RESRVS");
    FLD(v, 9, 1, F("%d", (int)zfw()), has(Fd.zfw_man) ? C_C : C_G, "zfw", 6); FLD(v, 9, 1, F("%d", (int)reserves()), has(Fd.res) ? C_C : C_G, "res", 5, true);
    LB(v, 10, 1, "GROSS WT"); LBR(v, 10, "FUEL ONBOARD");
    T(v, 11, 1, Fd.fob_conf ? F("%d", (int)(zfw() + std::floor(POS.fob))) : "------", C_G);
    FLD(v, 11, 1, F("%d", (int)std::floor(POS.fob)), Fd.fob_conf ? C_G : C_Y, "fob", 6, true);
    if (!has_cur() && !Fd.init) UI.cur = "paxn";
  } else if (sub == 2 || sub == 3) {
    FuelC c = fuel_calc();
    LB(v, 2, 1, "FUEL FLOW"); T(v, 2, 11, "KGS", C_C); LBR(v, 2, "GS");
    FLD(v, 3, 1, i0(c.ff), has(CTX.fman_ff) ? C_C : C_G, "mff", 5); FLD(v, 3, 1, i0(c.gs), has(CTX.fman_gs) ? C_C : C_G, "mgs", 4, true);
    if (sub == 2) {
      bool to = has(PERF.takeoff_z);
      LB(v, 4, 1, "T/O"); T(v, 4, 5, to ? hhmm(PERF.takeoff_z) : "--:--", C_G); LB(v, 4, 12, "ELAPSED"); TR(v, 4, to ? hplus(PERF.airborne_t / 60) : "--+--", C_G);
      LB(v, 5, 1, "TO"); FLD(v, 5, 4, F("%s%s", c.to, c.alt ? "(A)" : ""), C_G, "falt", 7);
      T(v, 5, 13, has(c.ete) ? hplus(c.ete) : "--+--", C_G); TR(v, 5, has(c.dist) ? F("%dNM", (int)std::floor(c.dist)) : "---NM", C_G);
      LB(v, 6, 1, "ETA UTC"); T(v, 6, 13, has(c.eta) ? hhmm(c.eta) : "--:--", C_G);
      FLD(v, 7, 1, F("%+d", (int)FUELD.zulu_off), C_G, "zoff", 3); LB(v, 7, 5, "LCL"); T(v, 7, 13, has(c.eta) ? hhmm(c.eta + FUELD.zulu_off * 3600) : "--:--", C_G);
      LB(v, 8, 4, "NOW"); LB(v, 8, 15, "OVHD"); TR(v, 8, c.to, C_G);
      auto r9 = [&](int r, const char *l, const char *a, const char *b) { T(v, r, 1, a, C_G); LB(v, r, 8, l); TR(v, r, b, C_G); };
      r9(9, "FUEL ONBRD", i0(POS.fob), has(c.ovhd) ? i0(c.ovhd) : "-----");
      r9(10, "ENDURANCE", hplus(c.endur), hplus(c.endur_d));
      r9(11, "RANGE", has(c.range) ? i0(c.range) : "---", has(c.range_d) ? i0(c.range_d) : "---");
    } else {
      double dep = has(FUELD.start_fob) ? FUELD.start_fob : POS.fob;
      double res = reserves();
      auto row = [&](int r, const char *l, const char *val, int col) { LB(v, r, 2, l); TR(v, r, val, col); };
      LB(v, 4, 1, "FUEL");
      row(5, "AT DEPARTURE", i0(dep), C_G); row(6, "USED", i0(PERF.used), C_G); row(7, "ONBOARD", i0(POS.fob), C_G);
      row(8, "REQUIRED", i0(c.req), C_G);
      row(9, "OVERHEAD", i0(c.ovhd), (has(c.ovhd) && c.ovhd < 0) ? C_Y : C_G);
      row(10, "RESERVES", i0(res), C_G);
      double ex = has(c.ovhd) ? c.ovhd - res : NIL;
      row(11, "EXCESS", i0(ex), (has(ex) && ex < 0) ? C_Y : C_G);
    }
  } else if (sub == 4) {
    auto row = [&](int r, const char *l, const char *val) { LB(v, r, 1, l); TR(v, r, val, C_G); };
    double hw = POS.wind_spd * std::cos((POS.wind_dir - POS.trk) * D2R);
    row(3, "GROSS WT", i0(PERF.gw != 0 ? PERF.gw : POS.gw)); row(4, "FUEL ONBOARD", i0(POS.fob));
    row(5, "LANDING WT", i0(PERF.lw)); row(6, "OVERHEAD", i0(PERF.fuel_dest));
    row(7, "GND NM/KG", nmkg(POS.gs, POS.ff));
    row(8, "AIR NM/KG", nmkg(POS.tas, POS.ff));
    row(9, hw >= 0 ? "HEADWIND" : "TAILWIND", i0(std::fabs(hw)));
    row(10, "ESAD", has(PERF.takeoff_z) ? i0(PERF.esad) : "---");
    double isa = 15 - 1.98 * POS.alt / 1000;
    row(11, "TEMP", F("ISA%+03d", (int)std::floor(POS.sat - isa + 0.5)));
  } else {
    LB(v, 2, 9, "FLOW"); LBR(v, 2, "USED");
    for (int e = 1; e <= 3; e++) {
      int r = 1 + e * 2;
      LB(v, r, 1, F("ENG %d", e));
      bool man = has(FUELD.ff_man[e - 1]), fail = PERF.ff_fail[e - 1];
      const char *txt = fail ? "FAIL" : F("%s%s", i0(POS.ffe[e - 1]), man ? "(MAN)" : "");
      FLD(v, r, 8, txt, fail ? C_Y : (man ? C_C : C_G), F("ff%d", e), 9);
      TR(v, r, i0(PERF.used_e[e - 1]), C_G);
    }
    LB(v, 9, 1, "TOTAL"); T(v, 9, 8, i0(POS.ff), C_G); TR(v, 9, i0(PERF.used), C_G);
  }
}
static void fuel_lsk(char s, int r, int sub) {
  if (sub == 1) {
    static const char *L[5] = {"bow", "paxn", "cargo", "zfw", nullptr}, *R[5] = {"altf", "holdf", "extra", "res", "fob"};
    const char *f = s == 'L' ? L[r - 1] : R[r - 1];
    if (s == 'L' && r == 2 && cur_is("paxn")) f = "paxw";   // second press: total passenger weight
    if (s == 'R' && r == 5 && FUELD.by_tank) { goto_page("FUELTANK"); return; }
    if (f) set_cursor(f);
  } else if (sub == 2 || sub == 3) {
    if (s == 'L' && r == 1) set_cursor("mff"); else if (s == 'R' && r == 1) set_cursor("mgs");
    else if (sub == 2 && s == 'L' && r == 2) set_cursor("falt"); else if (sub == 2 && s == 'L' && r == 3) set_cursor("zoff");
  } else if (sub == 5) {
    if (s == 'L' && r <= 3) set_cursor(F("ff%d", r));
  }
}
static int fnum(double *dst, const char *b, double lo, double hi, const char *after, const char **err) {
  double x = tonum(b); if (isnil(x) || x < lo || x > hi) { *err = "INVALID ENTRY"; return 0; }
  *dst = x; FUELD.init = true; save_request();
  if (after) UI.cur = after;   // "keep": stays on the next field
  return 1;
}
static int fuel_fields(const char *id, int op, const char *b, const char **err) {
  static const char *ids[] = {"bow", "cargo", "altf", "holdf", "extra", "paxn", "paxw", "zfw", "res", "fob", "mff", "mgs", "falt", "zoff", "ff1", "ff2", "ff3"};
  bool known = false; for (auto x : ids) if (streq(id, x)) known = true;
  if (op == FE_HAS) return known;
  if (!known) return -1;
  if (op == FE_PM) {
    if (!streq(id, "zoff")) return -1;
    if (UI.buf.c()[0] == '-') UI.buf = UI.buf.c() + 1; else UI.buf = F("-%s", UI.buf.c());
    return 1;
  }
  if (streq(id, "bow")) return fnum(&FUELD.bow, b, 30000, 70000, nullptr, err);
  if (streq(id, "cargo")) return fnum(&FUELD.cargo, b, 0, 20000, nullptr, err);
  if (streq(id, "altf")) return fnum(&FUELD.alt_f, b, 0, 40000, nullptr, err);
  if (streq(id, "holdf")) return fnum(&FUELD.hold_f, b, 0, 20000, nullptr, err);
  if (streq(id, "extra")) return fnum(&FUELD.extra, b, 0, 20000, nullptr, err);
  double x = tonum(b);
  if (streq(id, "paxn")) {
    if (isnil(x) || x < 0 || x > 999) { *err = "INVALID ENTRY"; return 0; }
    FUELD.pax = x; FUELD.zfw_man = NIL; FUELD.init = true; save_request(); UI.cur = "cargo"; return 1;
  }
  if (streq(id, "paxw")) {   // recalculates the average passenger weight
    if (isnil(x) || x < 0 || x > 40000) { *err = "INVALID ENTRY"; return 0; }
    if (FUELD.pax > 0) FUELD.pax_wt = std::floor(x / FUELD.pax + 0.5);
    FUELD.zfw_man = NIL; save_request(); return 1;
  }
  if (streq(id, "zfw")) {
    if (!*b) { FUELD.zfw_man = NIL; return 1; }
    if (isnil(x) || x < 30000 || x > 120000) { *err = "INVALID ENTRY"; return 0; }
    FUELD.zfw_man = x; FUELD.init = true; save_request(); return 1;
  }
  if (streq(id, "res")) {
    if (!*b) { FUELD.res = NIL; return 1; }
    if (isnil(x) || x > 60000) { *err = "INVALID ENTRY"; return 0; }
    FUELD.res = x; save_request(); return 1;
  }
  if (streq(id, "fob")) {   // confirm (ENTER) or enter; on the ground the entry resets USED (manual 5-121)
    if (*b && (isnil(x) || x < 0 || x > 60000)) { *err = "INVALID ENTRY"; return 0; }
    FUELD.fob_conf = true; FUELD.init = true;
    if (POS.on_ground) { FUELD.start_fob = POS.fob; PERF.used = 0; for (int e = 0; e < 3; e++) PERF.used_e[e] = 0; }
    save_request(); return 1;
  }
  if (streq(id, "mff")) {
    if (!*b) { CTX.fman_ff = NIL; return 1; }
    if (isnil(x) || x <= 0 || x > 30000) { *err = "INVALID ENTRY"; return 0; }
    CTX.fman_ff = x; return 1;
  }
  if (streq(id, "mgs")) {
    if (!*b) { CTX.fman_gs = NIL; return 1; }
    if (isnil(x) || x <= 0 || x > 700) { *err = "INVALID ENTRY"; return 0; }
    CTX.fman_gs = x; return 1;
  }
  if (streq(id, "falt")) {
    if (!*b) { CTX.fman_has_alt = false; return 1; }
    Wpt a; if (!is_alpha4(b) || !get_airport(b, &a)) { *err = "NOT IN DATA BASE"; return 0; }
    CTX.fman_has_alt = true; CTX.fman_alt = a; return 1;
  }
  if (streq(id, "zoff")) {
    if (isnil(x) || std::fabs(x) > 13) { *err = "INVALID ENTRY"; return 0; }
    FUELD.zulu_off = x; save_request(); return 1;
  }
  // ff1..ff3: manual engine fuel flow; BACK (empty) + ENTER removes it and resets FAIL
  int e = id[2] - '1';
  if (!*b) { FUELD.ff_man[e] = NIL; PERF.ff_fail[e] = false; PERF.ff_zero[e] = 0; return 1; }
  if (isnil(x) || x < 0 || x > 20000) { *err = "INVALID ENTRY"; return 0; }
  FUELD.ff_man[e] = x; PERF.ff_fail[e] = false; return 1;
}

// tank quantities (FUEL ENTRY BY TANK) from the aircraft tanks
static void fueltank_build(View &v, int) {
  v.title = "FUEL ONBOARD"; v.nopage = true;
  static const char *names[6] = {"TANK 1", "TANK 2L", "TANK 2R", "TANK 3L", "TANK 3R", "TANK 4"};
  double tot = 0;
  for (int i = 0; i < 6; i++) {
    double q = sim("sim/flightmodel/weight/m_fuel", i);
    if (!(q == q)) q = 0;
    tot += q;
    LB(v, i + 2, 1, names[i]); TR(v, i + 2, i0(q), C_G);
  }
  LB(v, 9, 1, "TOTAL"); TR(v, 9, i0(tot), C_G);
  PR(v, 11, "RETURN");
}
static void fueltank_lsk(char s, int r, int) { if (s == 'R' && r == 5) goto_page("FUEL", 1, true); }

static void fuelopt_build(View &v, int) {
  v.title = "FUEL OPTIONS"; v.nopage = true;
  double kg = CTX.fconv; bool hk = has(kg);
  auto conv = [&](int r, const char *lab, double fct) { LB(v, r, 1, lab); T(v, r + 1, 1, hk ? F("%d", (int)std::floor(kg * fct + 0.5)) : "-----", C_G); };
  LB(v, 2, 1, "LBS"); FLD(v, 3, 1, hk ? F("%d", (int)std::floor(kg * 2.20462 + 0.5)) : "-----", C_G, "lbs", 6);
  LB(v, 4, 1, "KGS"); FLD(v, 5, 1, hk ? F("%d", (int)std::floor(kg + 0.5)) : "-----", C_G, "kgs", 6);
  conv(6, "US GAL", 1 / 3.04); conv(8, "IMP GAL", 1 / 3.65); conv(10, "LITERS", 1 / 0.803);
  if (xfill_avail("FUEL")) PR(v, 3, "XFILL");   // dual FMS, fuel initialized in the other FMS
  LBR(v, 4, "FUEL ENTRY"); PR(v, 5, FUELD.by_tank ? "BY TANK" : "BY TOTAL");
  LBR(v, 6, "AVG PAX WT"); FLD(v, 7, 1, F("%d", (int)FUELD.pax_wt), C_G, "paxwt", 3, true);
  PR(v, 11, "RETURN");
}
static void fuelopt_lsk(char s, int r, int) {
  if (s == 'L' && r == 1) set_cursor("lbs"); else if (s == 'L' && r == 2) set_cursor("kgs");
  else if (s == 'R' && r == 1) { if (xfill_avail("FUEL")) fms_xfill("FUEL"); }
  else if (s == 'R' && r == 2) { FUELD.by_tank = !FUELD.by_tank; save_request(); if (FUELD.by_tank) goto_page("FUELTANK"); }
  else if (s == 'R' && r == 3) set_cursor("paxwt");
  else if (s == 'R' && r == 5) goto_page("FUEL", 1, true);
}
static int fuelopt_fields(const char *id, int op, const char *b, const char **err) {
  bool k = streq(id, "lbs") || streq(id, "kgs") || streq(id, "paxwt");
  if (op == FE_HAS) return k;
  if (!k || op == FE_PM) return -1;
  double x = tonum(b);
  if (streq(id, "paxwt")) { if (isnil(x) || x < 40 || x > 150) { *err = "INVALID ENTRY"; return 0; } FUELD.pax_wt = x; save_request(); return 1; }
  if (isnil(x)) { *err = "INVALID ENTRY"; return 0; }
  CTX.fconv = streq(id, "lbs") ? x / 2.20462 : x; return 1;
}

// ---------------------------------------------------------------- NAV DISPLAY (manual 5-30): CDI sensitivity
static void navdisp_build(View &v, int) {
  v.title = "NAV DISPLAY"; v.nopage = true;
  char use = LN.fs >= 4.9 ? 'E' : (LN.appr == 2 ? 'A' : 'T');
  static const char K[3] = {'E', 'T', 'A'}; static const char *N[3] = {"ENROUTE", "TERMINAL", "APPROACH"};
  for (int i = 0; i < 3; i++) {
    int r = LSKROW[i + 1];
    if (K[i] == use) { T(v, r, 2, N[i], C_G, true); T(v, r, 12, "IN USE", C_G, true); } else PL(v, r, N[i]);
  }
  if (LN.fs_man) PR(v, 3, F("%s CANCEL", LN.fs_man == 'T' ? "TERM" : "ENR"));
  LB(v, 8, 1, "CDI FULL SCALE"); T(v, 9, 1, F("%.1fNM", LN.fs), C_G);
  if (LN.appr == 1) T(v, 9, 14, "APPR ARM", C_C, true);
  PR(v, 11, "RETURN");
}
static void navdisp_lsk(char s, int r, int) {
  if (s == 'L' && (r == 1 || r == 2)) { LN.fs_man = r == 1 ? 'E' : 'T'; if (LN.appr > 0) LN.appr = 0; }
  else if (s == 'L' && r == 3) { LN.fs_man = 0; if (LN.appr == 0 && !lnav_arm_appr()) flash("APPR NOT AVAILABLE"); }
  else if (s == 'R' && r == 1) LN.fs_man = 0;
  else if (s == 'R' && r == 5) goto_page("NAV");
}

// ---------------------------------------------------------------- PATH VNAV 1/2 2/2, VWPT, VERTICAL TO
static const char *alt_txt(double a) { return isnil(a) ? "------" : F("@%s", fmt_alt(a, FPL.ta)); }
static const char *vs_txt(double x) { return isnil(x) ? "" : F("%+d", (int)(std::floor(x / 10 + 0.5) * 10)); }
static const char *off_txt(double o) {
  if (isnil(o) || std::fabs(o) < 0.05) return "";
  int r = o >= 0 ? (int)std::floor(o + 0.5) : -(int)std::floor(-o + 0.5);
  return F("%+d", r);
}
static VEnt VL[9];
// materialise the displayed list as pilot entries (the first edit turns the prefilled list into the pilot profile)
static void vnav_user_from_list() {
  if (VN.n_user == 0) {
    int n = vnav_list(VL);
    for (int i = 0; i < n && i < 9; i++) { VEnt e; e.it = VL[i].it; e.off = has(VL[i].off) ? VL[i].off : 0; e.alt = VL[i].alt; VN.user[VN.n_user++] = e; }
  }
}
static void vrow(View &v, int r, const VEnt &e, int i, int fa) {
  const Item *it = itp(e.it);
  int f = fa ? fa : 1;
  const char *lab = i == f ? "TO" : (i > f ? "NX" : "");
  T(v, r, 1, lab, C_W, true);
  FLD(v, r, 4, F("%s%s", it->w.id.c(), off_txt(e.off)), i == fa ? C_M : C_G, F("w%d", i), 8);
  if (cur_is(F("o%d", i))) {
    T(v, r, 4, it->w.id.c(), C_G);
    const char *ot = off_txt(e.off);
    FLD(v, r, 4 + slen(it->w.id.c()), *ot ? ot : "+0", C_G, F("o%d", i), 4);
  }
  double a = has(e.alt) ? e.alt : e.fill;
  FLD(v, r, 12, alt_txt(a), has(e.alt) ? (i == fa ? C_M : C_G) : C_D, F("a%d", i), 7);
  if (i > (fa ? fa : 99) && has(e.vsr)) T(v, r - 1, 12, vs_txt(e.vsr), C_G, true);
}
static void vnav_build(View &v, int sub) {
  v.title = "PATH VNAV";
  int n = vnav_list(VL);
  int fa = 0; for (int i = 1; i <= n; i++) if ((has(VL[i - 1].alt) || has(VL[i - 1].fill)) && !fa) fa = i;
  if (sub == 1) {
    if (VN.mode == "DESCENT") { T(v, 2, 1, "VDEV", C_W, true); T(v, 2, 6, vs_txt(VN.vdev), C_G); }
    else if (VN.mode == "CRUISE" && VN.tod > 0) {
      // distance and time to the top of descent: TOD  8.0NM/0:03 (time at the present ground speed)
      int m = POS.gs > 30 ? (int)std::floor(VN.tod / POS.gs * 60 + 0.5) : -1;
      T(v, 2, 1, "TOD", C_W, true);
      T(v, 2, 5, F("%sNM/%s", fmt_dist(VN.tod), m >= 0 ? F("%d:%02d", m / 60, m % 60) : "-:--"), C_G);
    }
    LBR(v, 2, "TGT V/S");
    T(v, 3, 1, "FR", C_W, true); T(v, 3, 4, "PPOS", C_W);
    FLD(v, 3, 1, has(VN.vs_set) ? F("%d", (int)-VN.tgt_vs) : "-----", C_G, "tvs", 5, true);
    if (VN.has_tgt) { T(v, 4, 4, F("%sNM", fmt_dist(VN.dist)), C_G); T(v, 4, 11, vs_txt(VN.vs_req), C_G); }
    if (has(VN.lock_fpa)) TR(v, 4, F("%.2f%c", VN.lock_fpa, DEG), C_G);
    for (int i = 1; i <= 4; i++) if (i <= n) vrow(v, 3 + i * 2, VL[i - 1], i, fa);
    if (!VN.mode.empty() && VN.mode != "INACTIVE") PR(v, 9, "CNCL");
    PR(v, 11, "VTO");
    if (!CTX.verr.empty()) TC(v, 1, CTX.verr.c(), C_Y, true);
  } else {
    for (int i = 5; i <= 9; i++) { int r = 3 + (i - 5) * 2; if (i <= n) vrow(v, r, VL[i - 1], i, fa); else T(v, r, 4, "-----", C_G); }
  }
}
static void vnav_lsk(char s, int r, int sub) {
  CTX.verr = "";
  if (sub == 1) {
    if (s == 'R' && r == 1) set_cursor("tvs");
    else if (s == 'R' && r == 4 && VN.mode != "INACTIVE") vnav_cancel("CNCL");
    else if (s == 'R' && r == 5) goto_page("VTO");
    else if (s == 'L' && r >= 2) { CTX.vslot = r - 1; goto_page("VWPT"); }
  } else if (s == 'L') { CTX.vslot = r + 4; goto_page("VWPT"); }
}
static void buf_neg() { if (UI.buf.c()[0] == '-') UI.buf = UI.buf.c() + 1; else UI.buf = F("-%s", UI.buf.c()); }
static int vnav_fields(const char *id, int op, const char *b, const char **err) {
  if (streq(id, "tvs")) {
    if (op == FE_HAS) return 1;
    if (op == FE_PM) return -1;
    double x = tonum(b); if (isnil(x)) { *err = "INVALID ENTRY"; return 0; }
    const char *e = nullptr;
    if (!vnav_set_tgt_vs(std::fabs(x), &e)) { CTX.verr = e ? e : ""; *err = e; return 0; }
    return 1;
  }
  char kind = id[0]; bool ok = (kind == 'o' || kind == 'a') && id[1] >= '0' && id[1] <= '9' && !id[2];
  if (op == FE_HAS) return ok;
  if (!ok) return -1;
  int i = id[1] - '0';
  if (kind == 'o') {
    if (op == FE_PM) { buf_neg(); return 1; }
    vnav_user_from_list(); if (i < 1 || i > VN.n_user) return 0;
    VEnt &e = VN.user[i - 1];
    if (*b) { double x = tonum(b); if (isnil(x) || std::fabs(x) > 99) { *err = "INVALID ENTRY"; return 0; } e.off = x; }
    UI.cur = F("a%d", i); return 1;   // "keep"
  }
  if (op == FE_PM) return -1;
  vnav_user_from_list(); if (i < 1 || i > VN.n_user) return 0;
  VEnt &e = VN.user[i - 1];
  if (!*b) return 1;
  double a = (is_digits(b) && slen(b) == 3 && tonum(b) <= 640) ? tonum(b) * 100 : tonum(b);
  if (isnil(a) || a > 64000) { *err = "INVALID ENTRY"; return 0; }
  // level or descending sequence, FPA within the maximum
  for (int j = i - 1; j >= 1; j--) {
    const VEnt &p = VN.user[j - 1];
    if (has(p.alt)) {
      if (a > p.alt) { CTX.verr = "INVALID ENTRY"; *err = "INVALID ENTRY"; return 0; }
      int k1 = fpl_index(p.it), k2 = fpl_index(e.it);
      double d1 = k1 ? dist_along_to(k1) : NIL, d2 = k2 ? dist_along_to(k2) : NIL;
      if (has(d1) && has(d2)) {
        double dd = (d2 + e.off) - (d1 + p.off);
        if (dd > 0 && std::atan((p.alt - a) / (dd * FT_PER_NM)) * R2D > VN.max_fpa) { CTX.verr = "FPA TOO STEEP"; *err = "FPA TOO STEEP"; return 0; }
      }
      break;
    }
  }
  e.alt = a; return 1;
}
// vertical waypoint select (manual 5-66): flight plan waypoints ahead; enter the reference number ("99" deletes VNAV)
static void vwpt_open() { UI.cur = "n"; }
static int vwpt_n() {
  int c = 0, ti = to_index(); if (!ti) ti = 1;
  for (int k = ti; k <= FPL.n; k++) if (IT(k).t == IT_WPT) c++;
  int p = (c + 8) / 9; return p < 1 ? 1 : p;
}
static void vwpt_build(View &v, int sub) {
  v.title = "PATH VNAV";
  int i = CTX.vslot;
  T(v, 3, 1, "FR", C_W, true); T(v, 3, 4, "PPOS", C_W);
  T(v, 5, 1, i == 1 ? "TO" : "NX", C_W, true); FLD(v, 5, 4, "", C_G, "n", 3);
  int ti = to_index(); if (!ti) ti = 1;
  int c = 0;
  for (int k = ti; k <= FPL.n; k++) {
    const Item &it = IT(k);
    if (it.t == IT_WPT && !it.has_cond) {
      c++;
      int slot = c - (sub - 1) * 9;
      if (slot >= 1 && slot <= 9) { T(v, slot + 1, 14, num2(k), C_W); T(v, slot + 1, 17, sub_s(it.w.id.c(), 1, 8), C_G); }
    }
  }
  PR(v, 11, "RETURN");
}
static void vback(char s, int r, int) { if (s == 'R' && r == 5) goto_page("VNAV", 1, true); }
static int vwpt_fields(const char *id, int op, const char *b, const char **err) {
  if (!streq(id, "n")) return op == FE_HAS ? 0 : -1;
  if (op == FE_HAS) return 1;
  if (op == FE_PM) return -1;
  char pre[8] = "";
  if (!*b) {   // prefilled with the slot's waypoint
    int n = vnav_list(VL);
    if (CTX.vslot >= 1 && CTX.vslot <= n) { int k = fpl_index(VL[CTX.vslot - 1].it); if (k) std::snprintf(pre, sizeof pre, "%d", k); }
    b = pre;
  }
  double nn = tonum(b);
  if (nn == 99) { vnav_cancel("99"); goto_page("VNAV", 1, true); return 1; }
  int ti = to_index(); if (!ti) ti = 1;
  if (isnil(nn) || nn < 1 || nn > FPL.n || nn != std::floor(nn)) { *err = "INVALID ENTRY"; return 0; }
  int n = (int)nn;
  const Item &it = IT(n);
  if (it.t != IT_WPT || it.has_cond || n < ti) { *err = "INVALID ENTRY"; return 0; }
  vnav_user_from_list();
  int i = CTX.vslot < VN.n_user + 1 ? CTX.vslot : VN.n_user + 1;
  if (i < 1) i = 1;
  // the preceding vertical waypoint must come before it in the flight plan
  if (i >= 2 && fpl_index(VN.user[i - 2].it) >= n) { *err = "INVALID ENTRY"; return 0; }
  VEnt nl[20]; int m = 0;
  for (int j = 1; j <= i - 1; j++) nl[m++] = VN.user[j - 1];
  VEnt ne; ne.it = it.uid; ne.off = 0; ne.alt = (i <= VN.n_user && VN.user[i - 1].it == it.uid) ? VN.user[i - 1].alt : NIL;
  nl[m++] = ne;
  for (int j = i; j <= VN.n_user; j++) { const VEnt &x = VN.user[j - 1]; if (x.it != it.uid && fpl_index(x.it) > n && m < 20) nl[m++] = x; }
  if (m > 9) m = 9;
  VN.n_user = m; for (int j = 0; j < m; j++) VN.user[j] = nl[j];
  UI.page = "VNAV"; UI.sub = i <= 4 ? 1 : 2; UI.cur = F("o%d", i); UI.buf = "";
  return 1;
}
// VERTICAL TO (manual 5-72): 7 waypoints per page, NEXT / PREV page through them; the reference numbers continue
static const int VTO_ROWS = 7;
static int vto_count() { int n = vnav_list(VL), k = 0; for (int i = 0; i < n; i++) if (has(VL[i].alt) || has(VL[i].fill)) k++; return k; }
static int vto_n() { int p = (vto_count() + VTO_ROWS - 1) / VTO_ROWS; return p < 1 ? 1 : p; }
static void vto_open() { UI.cur = "n"; }
static void vto_build(View &v, int sub) {
  v.title = "VERTICAL";
  LB(v, 2, 1, "V TO"); FLD(v, 3, 1, "", C_G, "n", 2);
  int n = vnav_list(VL);
  int r = 4, np = vto_n();
  int sb = sub < 1 ? 1 : (sub > np ? np : sub);
  int skip = (sb - 1) * VTO_ROWS;
  for (int i = 1; i <= n; i++) {
    const VEnt &e = VL[i - 1];
    double a = has(e.alt) ? e.alt : e.fill;
    if (has(a) && skip > 0) { skip--; a = NIL; }
    if (has(a) && r <= 10) {
      int k = fpl_index(e.it);
      double d = k ? dist_along_to(k) : NIL;
      T(v, r, 1, num2(i), C_W); T(v, r, 4, itp(e.it)->w.id.c(), C_G); T(v, r, 11, alt_txt(a), C_G);
      if (has(d)) TR(v, r, vs_txt((a - POS.alt) / std::fmax((d + e.off) / std::fmax(POS.gs, 120) * 60, 0.01)), C_G);
      r++;
    }
  }
  LBR(v, 3, "VSR");
  PR(v, 11, "RETURN");
}
static int vto_fields(const char *id, int op, const char *b, const char **err) {
  if (!streq(id, "n")) return op == FE_HAS ? 0 : -1;
  if (op == FE_HAS) return 1;
  if (op == FE_PM) return -1;
  double n = tonum(b); if (isnil(n)) { *err = "INVALID ENTRY"; return 0; }
  const char *e = nullptr;
  if (!vnav_vto((int)n, &e)) { *err = e; return 0; }
  goto_page("VNAV", 1, true); return 1;
}

// ---------------------------------------------------------------- TEMP COMP (manual 5-101)
// ICAO: dH = H (15 - T0) / (273 + T0 - 0.5 L0 (H + Hss)), L0 = 0.00198 C/ft; corrected altitudes written into the plan
double tcomp_corr(double alt, double t0, double elev) {
  double h = alt - elev;
  if (h <= 0 || t0 >= 15) return 0;
  return std::floor(h * (15 - t0) / (273 + t0 - 0.5 * 0.00198 * (h + elev)) + 0.5);
}
static int tcomp_items(int *l) { int n = 0; for (int k = 1; k <= FPL.n; k++) { const Item &it = IT(k); if (it.t == IT_WPT && (it.proc == "APP" || it.proc == "MAP") && it.alt.has()) l[n++] = k; } return n; }
void tcomp_cancel() {
  for (int k = 1; k <= FPL.n; k++) { Item &it = IT(k); if (it.alt_chart.has()) { it.alt = it.alt_chart; it.alt_chart = Cons(); } }
  XT.tcomp.on = false; FPL.ver++;
}
static void tcomp_apply() {
  tcomp_cancel();
  Tcomp &T0 = XT.tcomp;
  int l[MAXI]; int n = tcomp_items(l);
  for (int i = 0; i < n; i++) {
    Item &it = IT(l[i]);
    it.alt_chart = it.alt;
    Cons c = it.alt;
    c.a1 = c.a1 + tcomp_corr(c.a1, T0.temp, T0.elev);
    if (has(c.a2)) c.a2 = c.a2 + tcomp_corr(c.a2, T0.temp, T0.elev);
    it.alt = c;
  }
  T0.on = true; T0.app = FPL.arr.app; FPL.ver++;
  dlog(1, "TEMP COMP ON %d C elev %d", (int)T0.temp, (int)T0.elev);
}
static int tempcomp_n() { if (!XT.tcomp.on) return 1; int l[MAXI]; int n = tcomp_items(l); int p = (n + 3) / 4; return 1 + (p < 1 ? 1 : p); }
static void tempcomp_open() {
  Tcomp &T0 = XT.tcomp;
  if (T0.on && T0.app != FPL.arr.app) tcomp_cancel();   // a new approach cancels TEMP COMP
  if (isnil(T0.elev) && FPL.has_dest) {
    navdb::CifpRwy *r = nullptr;
    bool gr = !FPL.arr.rwy.empty() && get_runway(FPL.dest.id.c(), FPL.arr.rwy.c(), &r) && r;
    T0.elev = std::floor(gr && has(r->elev) ? r->elev : nz(FPL.dest.elev));
  }
}
static void tempcomp_build(View &v, int sub) {
  v.title = "TEMP COMP";
  const Tcomp &T0 = XT.tcomp;
  if (sub == 1) {
    if (T0.on) TC(v, 2, "TEMP COMP ON", C_C, true);
    LB(v, 4, 1, "ARPT TEMP"); FLD(v, 5, 1, has(T0.temp) ? F("%dC", (int)T0.temp) : "---C", C_G, "temp", 4);
    LBR(v, 4, "ARPT ELEV"); FLD(v, 5, 1, has(T0.elev) ? F("%d", (int)T0.elev) : "----", C_G, "elev", 5, true);
    // calculator: any altitude -> correction / compensated altitude
    LB(v, 8, 1, "MSL ALT"); LB(v, 8, 9, "CORR"); LBR(v, 8, "COMP ALT");
    FLD(v, 9, 1, has(CTX.tc_alt) ? F("%g", CTX.tc_alt) : "-----", C_G, "calc", 5);
    if (has(CTX.tc_alt) && has(T0.temp) && has(T0.elev)) {
      double c = tcomp_corr(CTX.tc_alt, T0.temp, T0.elev);
      T(v, 9, 9, F("%g", c), C_G); TR(v, 9, F("%g", CTX.tc_alt + c), C_G);
    }
    if (T0.on) PL(v, 11, "CANCEL"); else if (has(T0.temp) && has(T0.elev)) PL(v, 11, "ACTIVATE");
    PR(v, 11, "RETURN");
  } else {
    LB(v, 2, 1, "MSL ALT"); LB(v, 2, 9, "HAA"); LB(v, 2, 14, "CORR"); LBR(v, 2, "COMP");
    int l[MAXI]; int n = tcomp_items(l);
    for (int i = 1; i <= 4; i++) {
      int idx = (sub - 2) * 4 + i;
      if (idx < 1 || idx > n) continue;
      const Item &it = IT(l[idx - 1]); int r = 1 + i * 2;
      double ch = it.alt_chart.has() ? it.alt_chart.a1 : it.alt.a1;
      T(v, r, 1, it.w.id.c(), C_G); T(v, r + 1, 1, F("%g", ch), C_G); T(v, r + 1, 9, F("%g", std::fmax(0, ch - nz(T0.elev))), C_G);
      T(v, r + 1, 14, F("%g", it.alt.a1 - ch), C_G); TR(v, r + 1, F("%g", it.alt.a1), C_C);
    }
  }
}
static void tempcomp_lsk(char s, int r, int sub) {
  if (sub != 1) { if (s == 'R' && r == 5) UI.sub = 1; return; }
  const Tcomp &T0 = XT.tcomp;
  if (s == 'L' && r == 2) set_cursor("temp"); else if (s == 'R' && r == 2) set_cursor("elev"); else if (s == 'L' && r == 4) set_cursor("calc");
  else if (s == 'L' && r == 5) { if (T0.on) tcomp_cancel(); else if (has(T0.temp) && has(T0.elev)) tcomp_apply(); }
  else if (s == 'R' && r == 5) goto_page("FPLMENU", 2, true);
}
static int tempcomp_fields(const char *id, int op, const char *b, const char **err) {
  bool k = streq(id, "temp") || streq(id, "elev") || streq(id, "calc");
  if (op == FE_HAS) return k;
  if (!k) return -1;
  if (op == FE_PM) { if (!streq(id, "temp")) return -1; buf_neg(); return 1; }
  Tcomp &T0 = XT.tcomp;
  if (streq(id, "temp")) {   // C, or F with a trailing F; the +/- key gives the minus sign
    char t[16]; std::snprintf(t, sizeof t, "%s", b);
    int L = slen(t); char u = 0;
    if (L && (t[L - 1] == 'C' || t[L - 1] == 'F')) { u = t[L - 1]; t[--L] = 0; }
    const char *p = t[0] == '-' ? t + 1 : t;
    if (!*p || !is_digits(p)) { *err = "INVALID ENTRY"; return 0; }
    double n = tonum(t);
    if (u == 'F') n = std::floor((n - 32) * 5 / 9 + 0.5);
    if (n > 0 || n < -99) { *err = "INVALID ENTRY"; return 0; }
    T0.temp = n; if (T0.on) tcomp_apply(); return 1;
  }
  double x = tonum(b);
  if (streq(id, "elev")) {
    if (isnil(x) || x < -1500 || x > 15000) { *err = "INVALID ENTRY"; return 0; }
    T0.elev = x; if (T0.on) tcomp_apply(); return 1;
  }
  if (isnil(x)) { *err = "INVALID ENTRY"; return 0; }
  CTX.tc_alt = x; return 1;
}

// ---------------------------------------------------------------- HDG SOURCE (manual 7-51)
static void hdgsrc_build(View &v, int) {
  v.title = "HDG SOURCE"; v.nopage = true;
  bool mh = has(SETTINGS.man_hdg);
  TC(v, 2, mh ? "MAN" : "ANALOG", C_G, true);
  if (mh) PL(v, 3, "ANALOG"); else T(v, 3, 2, "ANALOG", C_G, true);
  T(v, 5, 2, "IRS1", C_G, true); T(v, 7, 2, "AHRS1", C_G, true);   // not installed
  T(v, 11, 2, "OTHER FMS", C_G, true);
  PR(v, 11, "RETURN");
}
static void hdgsrc_lsk(char s, int r, int) {
  if (s == 'L' && r == 1) { SETTINGS.man_hdg = NIL; save_request(); goto_page("DATA", 4, true); }
  else if (s == 'R' && r == 5) goto_page("DATA", 4, true);
}

// ---------------------------------------------------------------- position bias (manual 5-113): GPS removes it within ~2 min
void pos_bias_apply() {
  Extra &x = XT;
  double t = sim("sim/time/total_running_time_sec");
  double dt = has(x.bias_t) ? std::fmax(0, std::fmin(1, t - x.bias_t)) : 0;
  x.bias_t = t;
  if (x.bias_dlat == 0 && x.bias_dlon == 0) return;
  if (POS.valid && !SETTINGS.gps_desel) {
    double k = std::exp(-dt / 40);
    x.bias_dlat *= k; x.bias_dlon *= k;
    if (std::fabs(x.bias_dlat) < 1e-6 && std::fabs(x.bias_dlon) < 1e-6) { x.bias_dlat = 0; x.bias_dlon = 0; }
  }
  POS.lat += x.bias_dlat; POS.lon += x.bias_dlon;
}

// ---------------------------------------------------------------- radar waypoints (manual 7-54): <R1> .. <R25>
Wpt radar_wpt_add(double lat, double lon) {
  Extra &x = XT;
  int n = 1;
  for (int i = 1; i <= 25; i++) { bool used = false; for (int j = 0; j < x.nrdr; j++) if (x.rdr[j].n == i) used = true; if (!used) { n = i; break; } }
  if (x.nrdr >= 25) x.nrdr--;
  for (int j = x.nrdr; j > 0; j--) x.rdr[j] = x.rdr[j - 1];
  RdrW &r = x.rdr[0];
  r = RdrW(); r.n = n; r.w.id = F("<R%d>", n); r.w.lat = lat; r.w.lon = lon; r.w.kind = "RDR";
  x.nrdr++;
  dlog(1, "radar waypoint %s %.4f %.4f", r.w.id.c(), lat, lon);
  return r.w;
}
bool rdr_lookup(const char *id, Wpt *out) {
  if (!CUR || !CUR->x) return false;
  const char *p = id; if (*p == '<') p++;
  if (*p != 'R' && *p != 'r') return false;
  p++;
  int num = 0, nd = 0; while (*p >= '0' && *p <= '9') { num = num * 10 + (*p - '0'); p++; nd++; }
  if (!nd) return false;
  if (*p == '>') p++;
  if (*p) return false;
  for (int j = 0; j < XT.nrdr; j++) if (XT.rdr[j].n == num) { *out = XT.rdr[j].w; return true; }
  return false;
}
// D TO: the last radar waypoint is the first choice
static void (*dto_build_old)(View &, int) = nullptr;
static void dto_build_new(View &v, int sub) { if (dto_build_old) dto_build_old(v, sub); if (XT.nrdr > 0 && sub == 1) T(v, 2, 19, XT.rdr[0].w.id.c(), C_C, true); }

// ---------------------------------------------------------------- AFIS (manual Appendix A) over the Hoppie data link
static Str<720> TWXT;
static const char *twx_text(const char *id, double *tm) {
  int np = 0; TWXT = ""; *tm = NIL;
  for (int i = 0; i < DL.ninbox && np < 3; i++) {
    const DlMsg &m = DL.inbox[i];
    if (m.type == "info" && m.from == id) {
      if (np) TWXT += " ";
      TWXT += m.text.c(); np++;
      if (isnil(*tm)) *tm = m.time;
    }
  }
  return np ? TWXT.c() : nullptr;
}
static S32 WL[64];
static int wrap24(const char *s, int w) {
  int n = 0; char line[64] = ""; int ll = 0;
  const char *p = s ? s : "";
  while (*p) {
    while (*p == ' ' || *p == '\r' || *p == '\n' || *p == '\t') p++;
    if (!*p) break;
    char word[64]; int wl = 0;
    while (*p && *p != ' ' && *p != '\r' && *p != '\n' && *p != '\t') { if (wl < 63) { char c = *p; word[wl++] = (c >= 'a' && c <= 'z') ? c - 32 : c; } p++; }
    word[wl] = 0;
    if (ll + wl + (ll ? 1 : 0) > w) {
      if (n < 64) WL[n++] = line;
      ll = wl < w ? wl : w; std::memcpy(line, word, ll); line[ll] = 0;
    } else {
      if (ll) line[ll++] = ' ';
      std::memcpy(line + ll, word, wl); ll += wl; line[ll] = 0;
    }
  }
  if (ll && n < 64) WL[n++] = line;
  return n;
}
static void afis_build(View &v, int) {
  v.title = "AFIS MENU"; v.nopage = true;
  PL(v, 3, "CREATE MSG"); PL(v, 5, "READ MSG"); PL(v, 7, "TERM WX"); PL(v, 9, "SIGMETS"); PL(v, 11, "WINDS");
  PR(v, 3, "FPL"); PR(v, 9, "AFIS OPTIONS"); PR(v, 11, "RETURN");
}
static void afis_lsk(char s, int r, int) {
  static const char *L[5] = {"TELEX", "DLLOG", "TWXLIST", "SIGMET", "WINDSALOFT"};
  if (s == 'L') goto_page(L[r - 1]);
  else if (r == 1) goto_page("SBFPL"); else if (r == 4) goto_page("DLSETUP"); else if (r == 5) goto_page("FPL");
}
struct TwxSlot { char s; int lsk, row; };
static const TwxSlot TWX_SLOTS[5] = {{'L', 2, 5}, {'L', 3, 7}, {'L', 4, 9}, {'R', 2, 5}, {'R', 3, 7}};
static void twxlist_open() {
  if (DL.ntwx == 0) {
    if (FPL.has_orig) DL.twx[DL.ntwx++] = FPL.orig.id.c();
    if (FPL.has_dest) DL.twx[DL.ntwx++] = FPL.dest.id.c();
  }
}
static void twxlist_build(View &v, int) {
  v.title = "TERMINAL WX"; v.nopage = true;
  bool missing = false;
  for (int i = 1; i <= 5; i++) {
    const TwxSlot &sl = TWX_SLOTS[i - 1];
    const char *id = i <= DL.ntwx ? DL.twx[i - 1].c() : nullptr;
    double tm; bool got = id && twx_text(id, &tm);
    if (id && !got) missing = true;
    const char *txt = id ? (got ? id : F("(%s)", id)) : "----";
    FLD(v, sl.row, 1, txt, C_G, F("s%d", i), 6, sl.s == 'R');
  }
  if (DL.twx_waiting && missing) T(v, 10, 1, "(WAITING)", C_C, true); else if (DL.twx_waiting) DL.twx_waiting = false;
  PL(v, 11, "XMIT REQUEST"); PR(v, 11, "RETURN");
}
static void twxlist_lsk(char s, int r, int) {
  if (r == 5) {
    if (s == 'R') { goto_page("DL"); return; }
    if (DL.logon.empty()) { flash("NO COMM"); return; }
    for (int i = 0; i < DL.ntwx; i++) { dl_info("METAR", DL.twx[i].c()); dl_info("TAF", DL.twx[i].c()); }
    DL.twx_waiting = true; return;
  }
  for (int i = 1; i <= 5; i++) {
    const TwxSlot &sl = TWX_SLOTS[i - 1];
    if (sl.s == s && sl.lsk == r) {
      // first press: cursor (new identifier), second press: the report
      const char *f = F("s%d", i);
      if (cur_is(f) && i <= DL.ntwx) { CTX.twx = DL.twx[i - 1]; goto_page("TWX"); } else set_cursor(f);
      return;
    }
  }
}
static int twxlist_fields(const char *id, int op, const char *b, const char **err) {
  bool ok = id[0] == 's' && id[1] >= '1' && id[1] <= '9' && !id[2];
  if (op == FE_HAS) return ok;
  if (!ok || op == FE_PM) return -1;
  int i = id[1] - '0';
  if (!*b) { if (i <= DL.ntwx) { CTX.twx = DL.twx[i - 1]; goto_page("TWX"); } return 1; }
  if (streq(b, "DEL") || streq(b, "0")) {
    if (i <= DL.ntwx) { for (int j = i; j < DL.ntwx; j++) DL.twx[j - 1] = DL.twx[j]; DL.ntwx--; }
    return 1;
  }
  if (!is_alpha4(b)) { *err = "INVALID ENTRY"; return 0; }
  int k = i < DL.ntwx + 1 ? i : DL.ntwx + 1;
  DL.twx[k - 1] = b; if (k > DL.ntwx) DL.ntwx = k;
  return 1;
}
static int twx_n() { double tm; const char *t = twx_text(CTX.twx.c(), &tm); if (!t) return 1; int p = (wrap24(t, 24) + 5) / 6; return p < 1 ? 1 : p; }
static void twx_build(View &v, int sub) {
  v.title = "TERMINAL WX";
  const char *id = !CTX.twx.empty() ? CTX.twx.c() : "----";
  double tm; const char *t = twx_text(id, &tm);
  LB(v, 2, 1, id); if (has(tm)) LBR(v, 2, F("%sZ", hhmm(tm)));
  if (!t) TC(v, 6, DL.twx_waiting ? "WAITING FOR DATA" : "NO DATA", C_C);
  else {
    int n = wrap24(t, 24);
    for (int i = 1; i <= 6; i++) { int k = (sub - 1) * 6 + i; if (k <= n) T(v, 3 + i, 1, WL[k - 1].c(), C_G, true); }
  }
  PR(v, 11, "RETURN");
}
static void twx_lsk(char s, int r, int) { if (s == 'R' && r == 5) goto_page("TWXLIST"); }
// SIGMETs / winds aloft: the network has no such service: the request is sent and the pages show NO DATA
static void sigmet_open() {
  if (CTX.sg_has) return;
  const char *f = nullptr, *t = nullptr;
  for (int k = 1; k <= FPL.n; k++) { const Item &it = IT(k); if (it.t == IT_WPT) { if (!f) f = it.w.id.c(); t = it.w.id.c(); } else if (it.t == IT_DISC && f) break; }
  CTX.sg_has = true; CTX.sg_fr = f ? f : ""; CTX.sg_to = t ? t : ""; CTX.sg_req = false;
}
static void sigmet_build(View &v, int) {
  v.title = "REQUEST SIGMETS"; v.nopage = true;
  LB(v, 4, 1, "FR:"); FLD(v, 4, 5, !CTX.sg_fr.empty() ? CTX.sg_fr.c() : "-----", C_G, "fr", 5);
  LB(v, 6, 1, "TO:"); FLD(v, 6, 5, !CTX.sg_to.empty() ? CTX.sg_to.c() : "-----", C_G, "to", 5);
  if (CTX.sg_req) TC(v, 8, "NO DATA", C_C);
  PL(v, 9, "DISPLAY SIGMETS"); PL(v, 11, "XMIT REQUEST"); PR(v, 11, "RETURN");
}
static void sigmet_lsk(char s, int r, int) {
  if (s == 'L' && r == 2) set_cursor("fr"); else if (s == 'L' && r == 3) set_cursor("to");
  else if (s == 'L' && (r == 4 || r == 5)) { CTX.sg_has = true; CTX.sg_req = true; }
  else if (s == 'R' && r == 5) goto_page("AFISMENU");
}
static int sigmet_fields(const char *id, int op, const char *b, const char **) {
  bool fr = streq(id, "fr"), to = streq(id, "to");
  if (op == FE_HAS) return fr || to;
  if (!(fr || to) || op == FE_PM) return -1;
  if (!*b) return 1;
  if (fr) CTX.sg_fr = b; else CTX.sg_to = b;
  return 1;
}
static void winds_open() {
  if (CTX.wa_has) return;
  CTX.wa_has = true; CTX.nwa = 0;
  for (int k = 1; k <= FPL.n && CTX.nwa < 5; k++) { const Item &it = IT(k); if (it.t == IT_WPT && it.w.kind != "COND") CTX.wa[CTX.nwa++] = it.w.id.c(); }
}
static void winds_build(View &v, int) {
  v.title = "WINDS ALOFT"; v.nopage = true;
  for (int i = 1; i <= 4; i++) FLD(v, LSKROW[i], 1, i <= CTX.nwa ? F("(%s)", CTX.wa[i - 1].c()) : "-----", C_G, F("w%d", i), 7);
  if (CTX.wa_req) TC(v, 10, "NO DATA", C_C, true);
  PL(v, 11, "XMIT REQUEST"); PR(v, 11, "RETURN");
}
static void winds_lsk(char s, int r, int) {
  if (s == 'L' && r <= 4) set_cursor(F("w%d", r)); else if (s == 'L' && r == 5) CTX.wa_req = true; else if (s == 'R' && r == 5) goto_page("AFISMENU");
}
static int winds_fields(const char *id, int op, const char *b, const char **) {
  bool ok = id[0] == 'w' && id[1] >= '1' && id[1] <= '9' && !id[2];
  if (op == FE_HAS) return ok;
  if (!ok || op == FE_PM) return -1;
  int i = id[1] - '0';
  if (!*b) return 1;
  if (i > CTX.nwa) { i = CTX.nwa + 1; CTX.nwa = i; }   // Lua: UI.ctx.wa[i] = b (sparse); kept dense here
  CTX.wa[i - 1] = b; return 1;
}
// ACARS menu: R3 TERM WX, R4 MSG LOG
static void (*dl_build_old)(View &, int) = nullptr;
static void (*dl_lsk_old)(char, int, int) = nullptr;
static void dl_build_new(View &v, int sub) { if (dl_build_old) dl_build_old(v, sub); PR(v, 7, "TERM WX"); PR(v, 9, "MSG LOG"); }
static void dl_lsk_new(char s, int r, int sub) {
  if (s == 'R' && r == 3) { goto_page("TWXLIST"); return; }
  if (s == 'R' && r == 4) { goto_page("DLLOG"); return; }
  if (dl_lsk_old) dl_lsk_old(s, r, sub);
}

// ---------------------------------------------------------------- PERF / FUEL: values refreshed every 10 s (frozen_build)
static const double PERF_REFRESH_S = 10;
struct Snap { double t = NIL; const char *page = nullptr; Pos pos; Perf perf; };
static Snap snaps[2];
static void frozen(const char *name, void (*b)(View &, int), View &v, int sub) {
  Snap &s = snaps[FMS_ID == 2 ? 1 : 0];
  double now = sim("sim/time/total_running_time_sec");
  if (s.page != name || isnil(s.t) || now - s.t >= PERF_REFRESH_S || now < s.t) { s.t = now; s.page = name; s.pos = POS; s.perf = PERF; }
  Pos lp = POS; Perf lf = PERF;
  POS = s.pos; PERF = s.perf;
  b(v, sub);
  POS = lp; PERF = lf;
}
static void (*perf_build_old)(View &, int) = nullptr;
static void perf_build_frozen(View &v, int sub) { if (perf_build_old) frozen("PERF", perf_build_old, v, sub); }
static void fuel_build_frozen(View &v, int sub) { frozen("FUEL", fuel_build, v, sub); }

static const Page P_FUEL = {"FUEL", five, fuel_build_frozen, fuel_lsk, fuel_open, "FUELOPT", nullptr, nullptr, nullptr, nullptr, nullptr, fuel_fields};
static const Page P_FUELTANK = {"FUELTANK", nullptr, fueltank_build, fueltank_lsk, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr};
static const Page P_FUELOPT = {"FUELOPT", nullptr, fuelopt_build, fuelopt_lsk, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, fuelopt_fields};
static const Page P_NAVDISP = {"NAVDISP", nullptr, navdisp_build, navdisp_lsk, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr};
static const Page P_VNAV = {"VNAV", two, vnav_build, vnav_lsk, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, vnav_fields};
static const Page P_VWPT = {"VWPT", vwpt_n, vwpt_build, vback, vwpt_open, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, vwpt_fields};
static const Page P_VTO = {"VTO", vto_n, vto_build, vback, vto_open, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, vto_fields};
static const Page P_TEMPCOMP = {"TEMPCOMP", tempcomp_n, tempcomp_build, tempcomp_lsk, tempcomp_open, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, tempcomp_fields};
static const Page P_HDGSRC = {"HDGSRC", nullptr, hdgsrc_build, hdgsrc_lsk, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr};
static const Page P_AFIS = {"AFISMENU", nullptr, afis_build, afis_lsk, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr};
static const Page P_TWXLIST = {"TWXLIST", nullptr, twxlist_build, twxlist_lsk, twxlist_open, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, twxlist_fields};
static const Page P_TWX = {"TWX", twx_n, twx_build, twx_lsk, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr};
static const Page P_SIGMET = {"SIGMET", nullptr, sigmet_build, sigmet_lsk, sigmet_open, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, sigmet_fields};
static const Page P_WINDS = {"WINDSALOFT", nullptr, winds_build, winds_lsk, winds_open, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, winds_fields};

void pages2_register_b() {
  const Page *L[] = {&P_FUEL, &P_FUELTANK, &P_FUELOPT, &P_NAVDISP, &P_VNAV, &P_VWPT, &P_VTO, &P_TEMPCOMP, &P_HDGSRC, &P_AFIS, &P_TWXLIST, &P_TWX, &P_SIGMET, &P_WINDS};
  for (auto p : L) pages_register(p);
  static Page dto, dl, perf;
  if (const Page *p = page_find_base("DTO")) if (p->build != dto_build_new) { dto = *p; dto_build_old = p->build; dto.build = dto_build_new; pages_register(&dto); }
  if (const Page *p = page_find_base("DL")) if (p->build != dl_build_new) { dl = *p; dl_build_old = p->build; dl_lsk_old = p->lsk; dl.build = dl_build_new; dl.lsk = dl_lsk_new; pages_register(&dl); }
  if (const Page *p = page_find_base("PERF")) if (p->build != perf_build_frozen) { perf = *p; perf_build_old = p->build; perf.build = perf_build_frozen; pages_register(&perf); }
}

}  // namespace uns
}  // namespace avx
}  // namespace t154
