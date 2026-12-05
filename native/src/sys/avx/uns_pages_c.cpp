// Tu-154M native, AVX: port of xp154 main_panel/uns1/uns_pages.lua part 3 - VNAV / VNAVMENU / PERF / PERFMENU / FUEL /
// FUELOPT / DATA / MAINT / PILOT / DEFWPT / ROUTES / FMSFILES / MSG / LANDING / DIM / DL / DLSETUP / SBFPL / PDC / WX /
// CPDLC / TELEX / DLLOG / DLMSG.
// Native differences: LOAD .FMS lists nothing (no X-Plane "Output/FMS plans" folder in MSFS), the DATALINK SETUP PASTE
// prompt has no clipboard (MSFS WASM) and reports INVALID CLIPBOARD as xp154 did with an empty clipboard.
#include "uns_pg.h"

namespace t154 {
namespace avx {
namespace uns {

extern int DBG_errors;
extern Str<96> DBG_last_error;
int dbg_level();
void dbg_level_set(int l);
void dump_state(const char *reason);
void def_reset() { CTX.def_id = ""; CTX.def_has_w = false; CTX.def_pbd = ""; CTX.def_rr = ""; }
static const int LSKROW[6] = {0, 3, 5, 7, 9, 11};
static const char DEGS[2] = {DEG, 0};
static int one_char(const char *s) { return s[0]; }

// ---------------------------------------------------------------- PATH VNAV
static int vnav_cons_list(int *l, int max) {
  int n = 0, ti = to_index();
  if (!ti) return 0;
  for (int k = ti; k <= FPL.n && n < max; k++) {
    const Item &it = IT(k);
    if (it.t == IT_EOA) break;
    if (it.t == IT_WPT && it.alt.has()) l[n++] = k;
  }
  return n;
}
static int vnav_n() { int l[MAXI]; int n = vnav_cons_list(l, MAXI); int x = n - 4; if (x < 0) x = 0; return 1 + (x + 4) / 5; }
static void vnav_build(View &v, int sub) {
  v.title = "PATH VNAV";
  int l[MAXI]; int nl = vnav_cons_list(l, MAXI);
  if (sub == 1) {
    if (VN.tod > 0) { T(v, 2, 2, "TO", C_W, true); T(v, 2, 5, "TOD", C_W); T(v, 2, 9, F("%sNM", fmt_dist(VN.tod)), C_G); }
    LBR(v, 2, "TGT V/S");
    T(v, 3, 1, "FR", C_W); T(v, 3, 4, "PPOS", C_W);
    FLD(v, 3, 1, VN.use_vs ? F("%d", (int)VN.tgt_vs) : "-----", C_G, "tvs", 5, true);
    if (VN.has_tgt) { T(v, 4, 4, F("%sNM", fmt_dist(VN.dist)), C_G); TR(v, 4, F("%d", (int)(std::floor(VN.vs_req / 100 + 0.5) * 100)), C_G, false, 17); }
    TR(v, 4, F("%.1f%c", nz(VN.cur_fpa, VN.fpa), DEG), C_G);
    int tk = VN.tgt_it ? fpl_index(VN.tgt_it) : 0;
    int shown[4], ns = 0;
    if (tk) shown[ns++] = tk;
    for (int i = 0; i < nl && ns < 4; i++) if (l[i] != tk) shown[ns++] = l[i];
    static const int rows[4] = {5, 7, 9, 11};
    for (int i = 0; i < ns; i++) {
      const Item &it = IT(shown[i]);
      int r = rows[i];
      if (i == 0) T(v, r, 1, "TO", C_W); else if (i == 1) T(v, r, 1, "NX", C_W);
      FLD(v, r, 4, it.w.id.c(), i == 0 ? C_M : C_G, F("w%d", i + 1), 6);
      if (it.alt.has()) { T(v, r, 12, sub_s(cons_txt(it.alt), 1, 1), C_G); TR(v, r, fmt_alt(i == 0 ? VN.tgt_alt : it.alt.a1, FPL.ta), C_G, false, 17); }
    }
    V_line(v, 18.2, 2.3, 18.2, 11, C_O);
    if (VN.active) { T(v, 6, 19, "VDEV", C_W, true); TR(v, 7, F("%+d", (int)(std::floor(VN.vdev / 10 + 0.5) * 10)), C_G); }
  } else {
    int i0 = 4 + (sub - 2) * 5;
    for (int i = 1; i <= 5; i++) {
      int r = LSKROW[i];
      if (i0 + i <= nl) {
        const Item &it = IT(l[i0 + i - 1]);
        T(v, r, 4, it.w.id.c(), C_G); T(v, r, 12, sub_s(cons_txt(it.alt), 1, 1), C_W); T(v, r, 15, fmt_alt(it.alt.a1, FPL.ta), C_G);
      } else { T(v, r, 4, "-----", C_G); T(v, r, 12, "@", C_W); T(v, r, 15, "-----", C_G); }
    }
  }
}
static void vnav_lsk(char s, int r, int sub) {
  if (sub != 1) return;
  if (s == 'R' && r == 1) set_cursor("tvs");
  else if (s == 'L' && r >= 2) set_cursor(F("w%d", r - 1));
}
static void pm_sign() {
  if (UI.buf.s[0] == '-') { Str<32> t = UI.buf.s + 1; UI.buf = t; }
  else { Str<32> t; t.fmt("-%s", UI.buf.c()); UI.buf = t; }
}
static int vnav_fields(const char *id, int op, const char *b, const char **err) {
  bool tvs = streq(id, "tvs");
  bool w = id[0] == 'w' && id[1] >= '0' && id[1] <= '9' && !id[2];
  if (op == FE_HAS) return tvs || w;
  if (!tvs && !w) return -1;
  if (op == FE_PM) { if (tvs) { pm_sign(); return 1; } return -1; }
  double x = tonum(b);
  if (tvs) {
    if (isnil(x) || std::fabs(x) > 6000) { *err = "INVALID ENTRY"; return 0; }
    VN.tgt_vs = -std::fabs(x); VN.use_vs = true; return 1;
  }
  if (isnil(x) || x < 1 || x > FPL.n || x != std::floor(x) || IT((int)x).t != IT_WPT) {
    double a = parse_alt(b);
    if (has(a) && VN.tgt_it) { vnav_set_manual(VN.tgt_it, a, 0); return 1; }
    *err = "INVALID ENTRY"; return 0;
  }
  const Item &it = IT((int)x);
  double a = it.alt.has() && has(it.alt.a1) ? it.alt.a1 : (has(VN.tgt_alt) ? VN.tgt_alt : POS.alt);
  vnav_set_manual(it.uid, a, 0); return 1;
}
static void vnavmenu_build(View &v, int) {
  v.title = "VNAV MENU"; v.nopage = true;
  LB(v, 2, 1, "TGT FPA"); FLD(v, 3, 1, F("%.1f%c", VN.fpa, DEG), C_G, "fpa", 4);
  LB(v, 4, 1, "DEFAULT TGT V/S"); FLD(v, 5, 1, F("%g", SETTINGS.def_vs), C_G, "dvs", 5);
  LB(v, 6, 1, "PATH MODE"); T(v, 7, 1, VN.use_vs ? "V/S" : "FPA", C_G);
  PL(v, 9, VN.vto ? "VTO ON" : "VTO", VN.vto ? C_C : C_W);
  PL(v, 11, "CNCL VNAV"); PR(v, 11, "RETURN");
}
static void vnavmenu_lsk(char s, int r, int) {
  if (s == 'L' && r == 1) set_cursor("fpa");
  else if (s == 'L' && r == 2) set_cursor("dvs");
  else if (s == 'L' && r == 3) VN.use_vs = !VN.use_vs;
  else if (s == 'L' && r == 4) VN.vto = !VN.vto;
  else if (s == 'L' && r == 5) vnav_cancel(nullptr);
  else if (s == 'R' && r == 5) goto_page("VNAV");
}
static int vnavmenu_fields(const char *id, int op, const char *b, const char **err) {
  bool fpa = streq(id, "fpa"), dvs = streq(id, "dvs");
  if (op == FE_HAS) return fpa || dvs;
  if (op == FE_PM || !(fpa || dvs)) return -1;
  double x = tonum(b);
  if (fpa) {
    if (isnil(x) || x < 1 || x > 6) { *err = "INVALID ENTRY"; return 0; }
    VN.fpa = x; VN.use_vs = false; SETTINGS.def_fpa = x; save_request(); return 1;
  }
  if (isnil(x) || x < 500 || x > 6000) { *err = "INVALID ENTRY"; return 0; }
  SETTINGS.def_vs = x; VN.tgt_vs = -x; save_request(); return 1;
}

// ---------------------------------------------------------------- PERF / FUEL
static double wind_comp() { return POS.wind_spd * std::cos((POS.wind_dir - POS.trk) * D2R); }
static double nmkg_gnd() { return POS.ff > 50 ? POS.gs / POS.ff : NIL; }
static double nmkg_air() { return POS.ff > 50 ? POS.tas / POS.ff : NIL; }
static const char *f1(double x) {
  if (isnil(x)) return "---";
  const char *s = F("%.3f", x);
  return s[0] == '0' ? s + 1 : s;
}
static const char *dint(double x) { return F("%d", (int)std::floor(x)); }
static void perf_common(View &v) {
  const char *dest = FPL.has_dest ? FPL.dest.id.c() : "----";
  LB(v, 7, 4, "NOW"); LB(v, 7, 15, "OVHD"); TR(v, 7, dest, C_G);
  T(v, 9, 1, dint(POS.fob), C_G); LB(v, 9, 8, "FUEL ONBRD"); TR(v, 9, has(PERF.fuel_dest) ? dint(PERF.fuel_dest) : "-----", C_G);
  double end_dest = (has(PERF.fuel_dest) && POS.ff > 50) ? PERF.fuel_dest / POS.ff * 60 : NIL;
  T(v, 10, 1, hplus(PERF.endur), C_G); LB(v, 10, 8, "ENDURANCE"); TR(v, 10, hplus(end_dest), C_G);
  T(v, 11, 1, has(PERF.range) ? F("%.0f", PERF.range) : "---", C_G); LB(v, 11, 8, "RANGE");
  TR(v, 11, has(end_dest) ? F("%.0f", end_dest / 60 * POS.gs) : "---", C_G);
}
static void perf_build(View &v, int) {
  v.title = "PERF";
  double hw = wind_comp();
  LB(v, 2, 1, "GS"); T(v, 2, 5, dint(POS.gs), C_G); LB(v, 2, 12, hw >= 0 ? "HEADWIND" : "TAILWIND"); TR(v, 2, F("%d", (int)std::floor(std::fabs(hw) + 0.5)), C_G);
  double esad = (has(PERF.dist_dest) && POS.gs > 50) ? PERF.dist_dest * POS.tas / POS.gs : NIL;
  LB(v, 3, 1, "ESAD"); T(v, 3, 6, has(esad) ? dint(esad) : "---", C_G); LB(v, 3, 12, "TEMP"); TR(v, 3, dint(POS.sat), C_G);
  LB(v, 4, 1, "DIST"); T(v, 4, 6, has(PERF.dist_dest) ? dint(PERF.dist_dest) : "---", C_G); LB(v, 4, 12, "GND NM/KG"); TR(v, 4, f1(nmkg_gnd()), C_G);
  LB(v, 5, 1, "ETE"); T(v, 5, 5, has(PERF.ete_dest) ? hhmm(PERF.ete_dest * 60) : "--:--", C_G); LB(v, 5, 12, "AIR NM/KG"); TR(v, 5, f1(nmkg_air()), C_G);
  LB(v, 6, 6, "ETA"); T(v, 6, 10, hhmm(PERF.eta_dest), C_G); LB(v, 6, 16, "LCL");
  TR(v, 6, has(PERF.eta_dest) ? hhmm(PERF.eta_dest + FUELD.zulu_off * 3600) : "--:--", C_G);
  LB(v, 8, 8, "WT"); LB(v, 8, 16, "WT"); T(v, 8, 1, dint(PERF.gw ? PERF.gw : POS.gw), C_G); TR(v, 8, has(PERF.lw) ? dint(PERF.lw) : "-----", C_G);
  perf_common(v);
}
static void perfmenu_build(View &v, int) {
  v.title = "PERF MENU"; v.nopage = true;
  LB(v, 2, 1, "CRZ ALT"); FLD(v, 3, 1, has(FPL.crz) ? fmt_alt(FPL.crz, FPL.ta) : "-----", C_G, "crz", 5);
  LB(v, 4, 1, "TRANS ALT"); FLD(v, 5, 1, F("%g", FPL.ta), C_G, "ta", 5);
  PR(v, 11, "RETURN");
}
static void perfmenu_lsk(char s, int r, int) {
  if (s == 'L' && r == 1) set_cursor("crz"); else if (s == 'L' && r == 2) set_cursor("ta"); else if (s == 'R' && r == 5) goto_page("PERF");
}
static int perfmenu_fields(const char *id, int op, const char *b, const char **err) {
  bool crz = streq(id, "crz"), ta = streq(id, "ta");
  if (op == FE_HAS) return crz || ta;
  if (op == FE_PM || !(crz || ta)) return -1;
  if (crz) { double a = parse_alt(b); if (isnil(a)) { *err = "INVALID ENTRY"; return 0; } FPL.crz = a; save_request(); return 1; }
  double a = tonum(b); if (isnil(a) || a < 1000 || a > 20000) { *err = "INVALID ENTRY"; return 0; }
  FPL.ta = a; return 1;
}
static int five() { return 5; }
static int two() { return 2; }
static void fuel_open() { if (FUELD.init) UI.sub = 2; }
static void fuel_build(View &v, int sub) {
  v.title = "FUEL";
  Fueld &Fd = FUELD;
  double zfw = Fd.bow + Fd.pax * Fd.pax_wt + Fd.cargo;
  double res = Fd.alt_f + Fd.hold_f + Fd.extra;
  if (sub == 1) {
    LB(v, 2, 1, "BASIC WT"); T(v, 2, 10, "KGS", C_C); LBR(v, 2, "ALTERNATE");
    FLD(v, 3, 1, dint(Fd.bow), C_G, "bow", 6); FLD(v, 3, 1, dint(Fd.alt_f), C_G, "altf", 5, true);
    LB(v, 4, 1, "PAX("); T(v, 4, 5, lpad(F("%g", Fd.pax), 3), C_G); LB(v, 4, 8, ")@"); T(v, 4, 10, F("%g", Fd.pax_wt), C_G); LBR(v, 4, "HOLD");
    FLD(v, 5, 1, dint(Fd.pax * Fd.pax_wt), C_G, "pax", 5); FLD(v, 5, 1, dint(Fd.hold_f), C_G, "holdf", 5, true);
    LB(v, 6, 1, "CARGO"); LBR(v, 6, "EXTRA");
    FLD(v, 7, 1, dint(Fd.cargo), C_G, "cargo", 5); FLD(v, 7, 1, dint(Fd.extra), C_G, "extra", 5, true);
    LB(v, 8, 1, "ZFW"); LBR(v, 8, "TOTAL RESRVS");
    T(v, 9, 1, dint(zfw), C_G); TR(v, 9, dint(res), C_G);
    LB(v, 10, 1, "GROSS WT"); LBR(v, 10, "FUEL ONBOARD");
    T(v, 11, 1, dint(zfw + std::floor(POS.fob)), Fd.init ? C_G : C_D); TR(v, 11, dint(POS.fob), C_G);
    if (!has_cur() && !Fd.init) UI.cur = "pax";
  } else if (sub == 2) {
    LB(v, 2, 1, "FUELFLOW"); T(v, 2, 10, "KGS", C_C); LBR(v, 2, "GS");
    T(v, 3, 2, dint(POS.ff), C_G); TR(v, 3, dint(POS.gs), C_G);
    LB(v, 4, 1, "T/O"); T(v, 4, 5, hhmm(PERF.takeoff_z), C_G); LB(v, 4, 12, "ELAPSED"); TR(v, 4, has(PERF.takeoff_z) ? hplus(PERF.airborne_t / 60) : "--+--", C_G);
    LB(v, 5, 1, "TO"); T(v, 5, 5, FPL.has_dest ? FPL.dest.id.c() : "----", C_G); T(v, 5, 12, has(PERF.ete_dest) ? hhmm(PERF.ete_dest * 60) : "--:--", C_G);
    TR(v, 5, has(PERF.dist_dest) ? F("%d NM", (int)std::floor(PERF.dist_dest)) : "--- NM", C_G);
    LB(v, 6, 1, "ETA UTC"); T(v, 6, 12, hhmm(PERF.eta_dest), C_G);
    FLD(v, 7, 1, F("%+d", (int)Fd.zulu_off), C_G, "zoff", 3); LB(v, 7, 5, "LCL"); T(v, 7, 12, has(PERF.eta_dest) ? hhmm(PERF.eta_dest + Fd.zulu_off * 3600) : "--:--", C_G);
    LB(v, 8, 4, "NOW"); LB(v, 8, 15, "OVHD"); TR(v, 8, FPL.has_dest ? FPL.dest.id.c() : "----", C_G);
    double end_dest = (has(PERF.fuel_dest) && POS.ff > 50) ? PERF.fuel_dest / POS.ff * 60 : NIL;
    auto r9 = [&](int r, const char *l, const char *a, const char *b) { T(v, r, 1, a, C_G); LB(v, r, 8, l); TR(v, r, b, C_G); };
    r9(9, "FUEL ONBRD", dint(POS.fob), has(PERF.fuel_dest) ? dint(PERF.fuel_dest) : "-----");
    r9(10, "ENDURANCE", hplus(PERF.endur), hplus(end_dest));
    r9(11, "RANGE", has(PERF.range) ? dint(PERF.range) : "---", has(end_dest) ? dint(end_dest / 60 * POS.gs) : "---");
  } else if (sub == 3) {
    LB(v, 2, 1, "FUELFLOW"); LBR(v, 2, "GS");
    T(v, 3, 2, dint(POS.ff), C_G); TR(v, 3, dint(POS.gs), C_G);
    LB(v, 4, 1, "FUEL");
    double dep = has(Fd.start_fob) ? Fd.start_fob : POS.fob;
    double req = has(PERF.fuel_dest) ? POS.fob - PERF.fuel_dest : NIL;
    auto row = [&](int r, const char *l, const char *val) { LB(v, r, 2, l); TR(v, r, val, C_G); };
    row(5, "AT DEPARTURE", dint(dep));
    row(6, "USED", dint(PERF.used));
    row(7, "ONBOARD", dint(POS.fob));
    row(8, "REQUIRED", has(req) ? dint(req) : "-----");
    row(9, "OVERHEAD", has(PERF.fuel_dest) ? dint(PERF.fuel_dest) : "-----");
    row(10, "RESERVES", dint(res));
    double ex = has(PERF.fuel_dest) ? PERF.fuel_dest - res : NIL;
    LB(v, 11, 2, "EXCESS"); TR(v, 11, has(ex) ? dint(ex) : "-----", (has(ex) && ex < 0) ? C_Y : C_G);
  } else if (sub == 4) {
    auto row = [&](int r, const char *l, const char *val) { LB(v, r, 1, l); TR(v, r, val, C_G); };
    row(3, "GROSS WT", dint(PERF.gw ? PERF.gw : POS.gw));
    row(4, "FUEL ONBOARD", dint(POS.fob));
    row(5, "LANDING WT", has(PERF.lw) ? dint(PERF.lw) : "-----");
    row(6, "OVERHEAD", has(PERF.fuel_dest) ? dint(PERF.fuel_dest) : "-----");
    row(7, "GND NM/KG", f1(nmkg_gnd())); row(8, "AIR NM/KG", f1(nmkg_air()));
    double hw = wind_comp();
    row(9, hw >= 0 ? "HEADWIND" : "TAILWIND", F("%d", (int)std::floor(std::fabs(hw) + 0.5)));
    row(10, "ESAD", (has(PERF.dist_dest) && POS.gs > 50) ? dint(PERF.dist_dest * POS.tas / POS.gs) : "---");
    row(11, "TEMP", dint(POS.sat));
  } else {
    LB(v, 2, 10, "FLOW"); LBR(v, 2, "USED");
    for (int e = 1; e <= 3; e++) {
      int r = 1 + e * 2;
      LB(v, r, 1, F("ENG %d", e)); T(v, r, 9, dint(POS.ffe[e - 1]), C_G);
      TR(v, r, dint(PERF.used / 3), C_G);
    }
    LB(v, 11, 1, "TOTAL"); T(v, 11, 9, dint(POS.ff), C_G); TR(v, 11, dint(PERF.used), C_G);
  }
}
static void fuel_lsk(char s, int r, int sub) {
  if (sub == 1) {
    static const char *L[3] = {"bow", "pax", "cargo"}, *R[3] = {"altf", "holdf", "extra"};
    if (r <= 3) set_cursor(s == 'L' ? L[r - 1] : R[r - 1]);
  } else if (sub == 2 && s == 'L' && r == 3) set_cursor("zoff");
}
static int fuel_fields(const char *id, int op, const char *b, const char **err) {
  struct NF { const char *id; double *v; double lo, hi; } nf[5] = {
      {"bow", &FUELD.bow, 30000, 70000}, {"cargo", &FUELD.cargo, 0, 20000}, {"altf", &FUELD.alt_f, 0, 40000},
      {"holdf", &FUELD.hold_f, 0, 20000}, {"extra", &FUELD.extra, 0, 20000}};
  int f = -1; for (int i = 0; i < 5; i++) if (streq(id, nf[i].id)) f = i;
  bool pax = streq(id, "pax"), zoff = streq(id, "zoff");
  if (op == FE_HAS) return f >= 0 || pax || zoff;
  if (f < 0 && !pax && !zoff) return -1;
  if (op == FE_PM) { if (zoff) { pm_sign(); return 1; } return -1; }
  double x = tonum(b);
  if (f >= 0) {
    if (isnil(x) || x < nf[f].lo || x > nf[f].hi) { *err = "INVALID ENTRY"; return 0; }
    *nf[f].v = x; FUELD.init = true; save_request(); return 1;
  }
  if (pax) {
    if (isnil(x) || x < 0 || x > 180) { *err = "INVALID ENTRY"; return 0; }
    FUELD.pax = x; FUELD.init = true; UI.cur = "cargo"; return 1;
  }
  if (isnil(x) || std::fabs(x) > 14) { *err = "INVALID ENTRY"; return 0; }
  FUELD.zulu_off = x; return 1;
}
static void fuelopt_build(View &v, int) {
  v.title = "FUEL OPTIONS"; v.nopage = true;
  double kg = CTX.fconv;
  auto conv = [&](int r, const char *lab, double f) { LB(v, r, 1, lab); T(v, r + 1, 1, has(kg) ? F("%d", (int)std::floor(kg * f + 0.5)) : "-----", C_G); };
  LB(v, 2, 1, "LBS"); FLD(v, 3, 1, has(kg) ? F("%d", (int)std::floor(kg * 2.20462 + 0.5)) : "-----", C_G, "lbs", 6);
  LB(v, 4, 1, "KGS"); FLD(v, 5, 1, has(kg) ? F("%d", (int)std::floor(kg + 0.5)) : "-----", C_G, "kgs", 6);
  conv(6, "US GAL", 1 / 3.04); conv(8, "IMP GAL", 1 / 3.65); conv(10, "LITERS", 1 / 0.803);
  LBR(v, 6, "FUEL ENTRY"); TR(v, 7, "BY TOTAL", C_G);
  LBR(v, 8, "AVG PAX WT"); FLD(v, 9, 1, F("%g", FUELD.pax_wt), C_G, "paxwt", 3, true);
  LBR(v, 10, "WEIGHT UNIT"); TR(v, 11, "KGS", C_G);
}
static void fuelopt_lsk(char s, int r, int) {
  if (s == 'L' && r == 1) set_cursor("lbs"); else if (s == 'L' && r == 2) set_cursor("kgs"); else if (s == 'R' && r == 4) set_cursor("paxwt");
}
static int fuelopt_fields(const char *id, int op, const char *b, const char **err) {
  bool lbs = streq(id, "lbs"), kgs = streq(id, "kgs"), pw = streq(id, "paxwt");
  if (op == FE_HAS) return lbs || kgs || pw;
  if (op == FE_PM || !(lbs || kgs || pw)) return -1;
  double x = tonum(b);
  if (isnil(x)) { *err = "INVALID ENTRY"; return 0; }
  if (lbs) { CTX.fconv = x / 2.20462; return 1; }
  if (kgs) { CTX.fconv = x; return 1; }
  if (x < 40 || x > 120) { *err = "INVALID ENTRY"; return 0; }
  FUELD.pax_wt = x; save_request(); return 1;
}

// ---------------------------------------------------------------- DATA / MAINT
static void data_build(View &v, int sub) {
  v.title = "DATA";
  if (sub == 1) {
    LB(v, 2, 1, "NAV DATABASE"); T(v, 3, 1, F("AIRAC %s", navdb::cycle()), C_G); LBR(v, 2, "UTC"); TR(v, 3, hhmm(POS.zulu), C_G);
    PL(v, 5, "PILOT DATA"); PL(v, 7, "SENSORS"); PL(v, 9, "DATALINK"); PL(v, 11, "MAINT");
    PR(v, 5, "ROUTES"); PR(v, 7, "LOAD .FMS");
    LBR(v, 8, "INDEX/AIRWAYS");
    TR(v, 9, F("%s/%s", navdb::idx_ready() ? "OK" : "LOAD", navdb::awy_ready() ? "OK" : "LOAD"), navdb::awy_ready() ? C_G : C_Y);
  } else {
    v.title = "SENSORS";
    LB(v, 2, 1, "GPS 1"); T(v, 3, 1, POS.valid ? "NAV" : "FAIL", POS.valid ? C_G : C_Y); LBR(v, 2, "SATS/HFOM"); TR(v, 3, "10/0.03", C_G);
    LB(v, 4, 1, "ADC"); T(v, 5, 1, "VALID", C_G); LBR(v, 4, "TAS/MACH"); TR(v, 5, F("%d/.%03d", (int)std::floor(POS.tas), (int)std::floor(POS.mach * 1000)), C_G);
    LB(v, 6, 1, "HDG (GMK)"); T(v, 7, 1, fmt_crs(POS.hdg_mag), C_G); LBR(v, 6, "SAT"); TR(v, 7, dint(POS.sat), C_G);
    LB(v, 8, 1, "FUEL FLOW"); T(v, 9, 1, dint(POS.ff), C_G); LBR(v, 8, "BARO ALT"); TR(v, 9, dint(POS.alt), C_G);
    LB(v, 10, 1, "NVU/SNS"); T(v, 11, 1, AP.sns ? "SNS" : "NVU", AP.sns ? C_G : C_Y); LBR(v, 10, "ABSU ROLL");
    TR(v, 11, AP.roll_mode == 3 ? "NVU" : F("%g", AP.roll_mode), AP.roll_mode == 3 ? C_G : C_C);
  }
}
static void data_lsk(char s, int r, int sub) {
  if (sub != 1) return;
  if (s == 'L' && r == 2) goto_page("PILOT");
  else if (s == 'L' && r == 3) goto_page("DATA", 2, true);
  else if (s == 'L' && r == 4) goto_page("DL");
  else if (s == 'L' && r == 5) goto_page("MAINT");
  else if (s == 'R' && r == 2) goto_page("ROUTES");
  else if (s == 'R' && r == 3) goto_page("FMSFILES");
}
static void maint_build(View &v, int) {
  v.title = "MAINTENANCE"; v.nopage = true;
  LB(v, 2, 1, "FMS ERRORS"); T(v, 3, 1, F("%d", DBG_errors), DBG_errors > 0 ? C_Y : C_G); LBR(v, 2, F("LOG LEVEL %d", dbg_level()));
  LB(v, 4, 1, "SEQ / LNAV MODE"); T(v, 5, 1, F("%d / %s", DBG_seq, LN.mode.c()), C_G);
  LB(v, 6, 1, "LAST ERROR"); T(v, 7, 1, sub_s(!DBG_last_error.empty() ? DBG_last_error.c() : "NONE", -24), C_C, true);
  LB(v, 8, 1, "DATALINK"); T(v, 9, 1, sub_s(DL.last_result.c(), 1, 12), C_G); LBR(v, 6, "IDENTS"); TR(v, 7, F("%d", navdb::count()), C_G);
  LB(v, 10, 1, "ROLL/DTK OUT"); T(v, 11, 8, F("%+.1f/%s", LN.roll, fmt_crs(LN.dtk)), C_G);
  PL(v, 11, "DUMP"); PR(v, 3, "LOG LVL"); PR(v, 9, "RETURN");
}
static void maint_lsk(char s, int r, int) {
  if (s == 'L' && r == 5) { dump_state("CDU request"); flash("STATE DUMPED"); }
  else if (s == 'R' && r == 1) { dbg_level_set((dbg_level() + 1) % 3); SETTINGS.debug = dbg_level(); save_request(); }
  else if (s == 'R' && r == 4) goto_page("DATA");
}

// ---------------------------------------------------------------- PILOT WPT / DEFINE WPT / ROUTES / LOAD .FMS
static int sorted_pilot(int *idx) {   // indices into PILOT.w sorted by ident
  int n = PILOT.n;
  for (int i = 0; i < n; i++) idx[i] = i;
  for (int i = 1; i < n; i++) { int x = idx[i], j = i - 1; while (j >= 0 && std::strcmp(PILOT.w[idx[j]].id.c(), PILOT.w[x].id.c()) > 0) { idx[j + 1] = idx[j]; j--; } idx[j + 1] = x; }
  return n;
}
static void pilot_remove(int i) { for (int j = i; j < PILOT.n - 1; j++) PILOT.w[j] = PILOT.w[j + 1]; PILOT.n--; }
static int pilot_n() { int p = (PILOT.n + 3) / 4; return p < 1 ? 1 : p; }
static void pilot_build(View &v, int sub) {
  v.title = "PILOT WPT";
  int idx[100]; int n = sorted_pilot(idx);
  for (int i = 1; i <= 4; i++) {
    int r = LSKROW[i], k = (sub - 1) * 4 + i;
    if (k > n) break;
    const Wpt &w = PILOT.w[idx[k - 1]];
    T(v, r, 1, num2(k), C_W); T(v, r, 4, w.id.c(), C_G); T(v, r - 1, 4, latlon_txt(w.lat, w.lon), C_G, true);
    if (UI.del_armed == 1000 + k) PRI(v, r, "DEL"); else TR(v, r, "DEL", C_W);
  }
  PL(v, 11, "DEFINE WPT"); PR(v, 11, "RETURN");
}
static void pilot_lsk(char s, int r, int sub) {
  if (s == 'L' && r == 5) { def_reset(); goto_page("DEFWPT"); }
  else if (s == 'R' && r == 5) goto_page("DATA");
  else if (s == 'R' && r <= 4) {
    int idx[100]; int n = sorted_pilot(idx);
    int k = (sub - 1) * 4 + r;
    if (k > n) return;
    if (UI.del_armed == 1000 + k) { pilot_remove(idx[k - 1]); UI.del_armed = 0; save_request(); }
    else UI.del_armed = 1000 + k;
  }
}
static void defwpt_build(View &v, int) {
  v.title = "DEFINE WPT"; v.nopage = true;
  LB(v, 2, 1, "IDENT"); FLD(v, 3, 1, !CTX.def_id.empty() ? CTX.def_id.c() : "-----", C_G, "id", 5);
  LB(v, 4, 1, "LAT/LON"); FLD(v, 5, 1, CTX.def_has_w ? latlon_txt(CTX.def_lat, CTX.def_lon) : "N-- --.- E--- --.-", C_G, "ll", 18);
  LB(v, 6, 1, "REF WPT/RAD/DIS"); FLD(v, 7, 1, !CTX.def_pbd.empty() ? CTX.def_pbd.c() : "-----/---/---", C_G, "pbd", 14);
  LB(v, 8, 1, "REF/RAD REF/RAD"); FLD(v, 9, 1, !CTX.def_rr.empty() ? CTX.def_rr.c() : "-----/---/-----/---", C_G, "rr", 18);
  FLD(v, 11, 1, F("%cSTORE", ARR_L), C_W, nullptr); PR(v, 11, "RETURN");
}
static void defwpt_enter() {
  if (CTX.def_id.empty() || !CTX.def_has_w) { flash("INCOMPLETE"); return; }
  Wpt *w = pilot_find(CTX.def_id.c());
  if (!w) { if (PILOT.n >= 100) { flash("PILOT DATA FULL"); return; } w = &PILOT.w[PILOT.n++]; }
  *w = Wpt(); w->id = CTX.def_id; w->lat = CTX.def_lat; w->lon = CTX.def_lon; w->kind = "PLT";
  save_request(); dlog(1, "pilot wpt %s stored", CTX.def_id.c()); flash(F("STORED %s", CTX.def_id.c())); goto_page("PILOT");
}
static void defwpt_lsk(char s, int r, int) {
  static const char *F4[4] = {"id", "ll", "pbd", "rr"};
  if (s == 'L' && r <= 4) set_cursor(F4[r - 1]);
  else if (s == 'L' && r == 5) defwpt_enter();
  else if (s == 'R' && r == 5) go_back();
}
static bool alnum(const char *s) { if (!*s) return false; for (; *s; s++) if (!((*s >= '0' && *s <= '9') || (*s >= 'A' && *s <= 'Z') || (*s >= 'a' && *s <= 'z'))) return false; return true; }
static int defwpt_fields(const char *id, int op, const char *b, const char **err) {
  int f = streq(id, "id") ? 0 : streq(id, "ll") ? 1 : streq(id, "pbd") ? 2 : streq(id, "rr") ? 3 : -1;
  if (op == FE_HAS) return f >= 0;
  if (f < 0 || op == FE_PM) return -1;
  if (f == 0) { if (!alnum(b) || slen(b) > 5) { *err = "5 CHARACTERS MAX"; return 0; } CTX.def_id = b; UI.cur = "ll"; return 1; }
  if (f == 1) {
    double la, lo; if (!parse_latlon(b, &la, &lo)) { *err = "INVALID ENTRY"; return 0; }
    CTX.def_has_w = true; CTX.def_lat = la; CTX.def_lon = lo; CTX.def_pbd = ""; CTX.def_rr = ""; return 1;
  }
  static Wpt w, c[32]; int nc = 0; const char *e = nullptr;
  char parts[6][32];
  bool ok = make_wpt_from_entry(b, nullptr, &w, c, &nc, &e);
  if (!ok || split(b, '/', parts, 6) != (f == 2 ? 3 : 4)) { *err = e ? e : "INVALID ENTRY"; return 0; }
  CTX.def_has_w = true; CTX.def_lat = w.lat; CTX.def_lon = w.lon;
  if (f == 2) CTX.def_pbd = b; else CTX.def_rr = b;
  return 1;
}
static int sorted_routes(int *idx) {
  int n = ROUTES.n;
  for (int i = 0; i < n; i++) idx[i] = i;
  for (int i = 1; i < n; i++) { int x = idx[i], j = i - 1; while (j >= 0 && std::strcmp(ROUTES.r[idx[j]].name.c(), ROUTES.r[x].name.c()) > 0) { idx[j + 1] = idx[j]; j--; } idx[j + 1] = x; }
  return n;
}
static int routes_n() { int p = (ROUTES.n + 4) / 5; return p < 1 ? 1 : p; }
static void routes_build(View &v, int sub) {
  v.title = "PILOT ROUTES";
  int idx[40]; int n = sorted_routes(idx);
  for (int i = 1; i <= 5; i++) {
    int k = (sub - 1) * 5 + i, r = LSKROW[i];
    if (k > n) break;
    const Route &rt = ROUTES.r[idx[k - 1]];
    PL(v, r, sub_s(rt.name.c(), 1, 12), C_G); TR(v, r, F("%d WPT", rt.n), C_C);
  }
  if (n == 0) T(v, 5, 1, "NO ROUTES STORED", C_C);
  LB(v, 2, 1, "COPY TO FPL");
}
static void routes_lsk(char s, int r, int sub) {
  int idx[40]; int n = sorted_routes(idx);
  int k = (sub - 1) * 5 + r;
  if (k > n) return;
  S16 name = ROUTES.r[idx[k - 1]].name;
  if (s == 'L') { const char *e = nullptr; if (copy_route(name.c(), &e)) { lnav_autolink("route"); goto_page("FPL"); } else flash(e ? e : "INVALID"); }
  else {
    int i = idx[k - 1];
    for (int j = i; j < ROUTES.n - 1; j++) ROUTES.r[j] = ROUTES.r[j + 1];
    ROUTES.n--; save_request(); flash(F("DELETED %s", name.c()));
  }
}
static void fmsfiles_build(View &v, int) {
  v.title = "LOAD .FMS";
  T(v, 5, 1, "NO FILES IN", C_C); T(v, 6, 1, "OUTPUT/FMS PLANS", C_C);
}

// ---------------------------------------------------------------- MESSAGE / LANDING / PWR DIM
static void msg_close() { for (int i = 0; i < CUR->nmsgs; i++) CUR->msgs[i].new_ = false; }
static void msg_build(View &v, int) {
  v.title = "MESSAGE";
  for (int i = 1; i <= 4; i++) {
    if (i > CUR->nmsgs) break;
    const Msg &m = CUR->msgs[i - 1];
    int r = LSKROW[i];
    int col = m.new_ ? C_Y : C_G;
    T(v, r - 1, 1, hhmm(m.t), C_W, true);
    if (msg_is_dl(m)) PL(v, r, sub_s(m.text.c(), 1, 22), col); else T(v, r, 1, sub_s(m.text.c(), 1, 24), col);
  }
  if (CUR->nmsgs == 0) T(v, 5, 1, "NO MESSAGES", C_C);
  PR(v, 11, "RETURN");
}
static void msg_lsk(char s, int r, int) {
  if (s == 'R' && r == 5) { msg_close(); go_back(); return; }
  if (s == 'L' && r <= CUR->nmsgs && msg_is_dl(CUR->msgs[r - 1])) { msg_close(); goto_page("DLLOG"); }
}
static void landing_build(View &v, int sub) {
  v.title = "LANDING";
  if (sub == 1) {
    LB(v, 2, 1, "TAKEOFF"); T(v, 3, 1, hhmm(PERF.takeoff_z), C_G); LBR(v, 2, "LANDING"); TR(v, 3, hhmm(PERF.land_z), C_G);
    LB(v, 4, 1, "FLIGHT TIME"); T(v, 5, 1, hplus(PERF.airborne_t / 60), C_G); LBR(v, 4, "TRIP FUEL"); TR(v, 5, dint(nz(PERF.trip_fuel)), C_G);
    LB(v, 6, 1, "FUEL USED"); T(v, 7, 1, dint(PERF.used), C_G); LBR(v, 6, "FUEL ONBOARD"); TR(v, 7, dint(POS.fob), C_G);
  } else {
    LB(v, 2, 1, "LANDING POS"); T(v, 3, 1, latlon_txt(POS.lat, POS.lon), C_G);
    if (FPL.has_dest) {
      LB(v, 4, 1, F("DIS TO %s", FPL.dest.id.c()));
      T(v, 5, 1, F("%s NM", fmt_dist(gc_dist(POS.lat, POS.lon, FPL.dest.lat, FPL.dest.lon))), C_G);
    }
  }
}
static void dim_open() { CTX.stby_armed = false; }
static void dim_build(View &v, int) {
  v.title = "PWR/DIM"; v.nopage = true;
  PL(v, 3, "BRIGHT"); PL(v, 5, "DIM");
  LB(v, 6, 1, "BRIGHTNESS"); T(v, 7, 1, F("%d%%", (int)std::floor(get(CUR->u_brt) * 100 + 0.5)), C_G);
  PR(v, 7, "CANCEL"); PR(v, 9, "DISPLAY");
  PR(v, 11, CTX.stby_armed ? "CONFIRM STBY" : "OFF/STBY", CTX.stby_armed ? C_Y : C_W);
}
static void dim_lsk(char s, int r, int) {
  D b = CUR->u_brt;
  if (s == 'L' && r == 1) set(b, std::fmin(1, get(b) + 0.1));
  else if (s == 'L' && r == 2) set(b, std::fmax(0.1, get(b) - 0.1));
  else if (s == 'R' && r == 3) go_back();
  else if (s == 'R' && r == 4) flash("SINGLE DISPLAY");
  else if (s == 'R' && r == 5) {
    if (CTX.stby_armed) { PWR.user_off = true; PWR.stby_z = POS.zulu; dlog(1, "FMS to standby"); }
    else CTX.stby_armed = true;
  }
}

// ---------------------------------------------------------------- DATALINK
static const char *dl_state_txt(int *col) {
  if (!DL.enabled) { *col = C_Y; return "DATALINK OFF"; }
  if (DL.logon.empty()) { *col = C_Y; return "NO LOGON CODE"; }
  if (DL.callsign.empty()) { *col = C_Y; return "NO FLT NBR"; }
  if (DL.status < 0) { *col = C_Y; return "DATALINK ERROR"; }
  if (!DL.cpdlc.empty()) { *col = C_G; return F("CPDLC %s", DL.cpdlc.c()); }
  *col = C_G; return "HOPPIE ONLINE";
}
static void dl_build(View &v, int) {
  v.title = "ACARS"; v.nopage = true;
  int c; const char *t = dl_state_txt(&c); TC(v, 2, t, c, true);
  PL(v, 3, "PDC REQ"); PL(v, 5, "ATIS/WX"); PL(v, 7, "TELEX");
  PR(v, 3, "SETUP"); PR(v, 5, "FPL UPLINK"); PR(v, 11, "RETURN");
}
static void dl_lsk(char s, int r, int) {
  if (s == 'L') { static const char *P[3] = {"PDC", "WX", "TELEX"}; if (r <= 3) goto_page(P[r - 1]); }
  else if (r == 1) goto_page("DLSETUP");
  else if (r == 2) goto_page("SBFPL");
  else if (r == 5) goto_page("DATA");
}
static void dlsetup_build(View &v, int) {
  v.title = "DATALINK SETUP"; v.nopage = true;
  int ll = DL.logon.len(); if (ll > 12) ll = 12;
  static const char stars[] = "************";
  LB(v, 2, 1, "LOGON CODE"); FLD(v, 3, 1, !DL.logon.empty() ? F("%.*s", ll, stars) : "-----", C_G, "logon", 12);
  LB(v, 4, 1, "FLT NBR"); FLD(v, 5, 1, !DL.callsign.empty() ? DL.callsign.c() : "-----", C_G, "cs", 7);
  char sb[16]; { int i = 0; for (; SETTINGS.simbrief_id.s[i] && i < 12; i++) { char ch = SETTINGS.simbrief_id.s[i]; sb[i] = (ch >= 'a' && ch <= 'z') ? ch - 32 : ch; } sb[i] = 0; }
  LB(v, 6, 1, "SIMBRIEF ID"); FLD(v, 7, 1, sb[0] ? sb : "-----", C_G, "sbid", 12);
  LBR(v, 4, "NETWORK"); TR(v, 5, "HOPPIE", C_G);
  int c; LB(v, 8, 1, "STATUS"); T(v, 9, 1, dl_state_txt(&c), C_C);
  if (cur_is("logon") || cur_is("sbid")) PL(v, 11, "PASTE", C_C);
  PR(v, 3, DL.enabled ? "DISABLE" : "ENABLE", DL.enabled ? C_G : C_Y); PR(v, 11, "RETURN");
}
static void dlsetup_lsk(char s, int r, int) {
  if (s == 'L' && r == 5 && (cur_is("logon") || cur_is("sbid"))) flash("INVALID CLIPBOARD");   // no clipboard in MSFS WASM
  else if (s == 'L' && r == 3) set_cursor("sbid");
  else if (s == 'L' && r == 1) set_cursor("logon");
  else if (s == 'L' && r == 2) set_cursor("cs");
  else if (s == 'R' && r == 1) { DL.enabled = !DL.enabled; SETTINGS.dl_enabled = DL.enabled; save_request(); dlog(1, "datalink %s", DL.enabled ? "enabled" : "disabled"); }
  else if (s == 'R' && r == 5) goto_page("DL");
}
static int dlsetup_fields(const char *id, int op, const char *b, const char **err) {
  int f = streq(id, "logon") ? 0 : streq(id, "cs") ? 1 : streq(id, "sbid") ? 2 : -1;
  if (op == FE_HAS) return f >= 0;
  if (f < 0 || op == FE_PM) return -1;
  int l = slen(b);
  if (f == 0) { if (l < 4) { *err = "INVALID ENTRY"; return 0; } DL.logon = b; SETTINGS.hoppie_logon = b; save_request(); dlog(1, "datalink logon code entered (%d chars)", l); return 1; }
  if (f == 1) { if (!l || l > 8) { *err = "INVALID ENTRY"; return 0; } DL.callsign = b; FPL.flt_id = b; SETTINGS.callsign = b; save_request(); return 1; }
  if (!l || l > 32) { *err = "INVALID ENTRY"; return 0; }
  SETTINGS.simbrief_id = b; save_request(); return 1;
}

// SimBrief route preview lines (enroute only, 24 columns, word wrapped)
static bool sb_isalpha(char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); }
static bool sb_proc(const char *w) {
  // ^%a%a%a%a?%a?%d%a$  or  (^%a%a%a%a?%a?%d$ and #w >= 5)
  if (!w) return false;
  int l = slen(w), i = 0;
  while (i < l && sb_isalpha(w[i]) && i < 5) i++;
  if (i < 3 || i >= l || !(w[i] >= '0' && w[i] <= '9')) return false;
  if (i + 2 == l && sb_isalpha(w[i + 1])) return true;
  return i + 1 == l && l >= 5;
}
static int sb_route_lines(char out[][25], int max) {
  if (!SB.has_ofp) return 0;
  static char words[200][32]; int nw = 0;
  const char *p = SB.ofp.route.c();
  while (*p && nw < 200) {
    while (*p == ' ') p++;
    if (!*p) break;
    int l = 0; while (p[l] && p[l] != ' ') l++;
    std::snprintf(words[nw++], 32, "%.*s", l, p); p += l;
  }
  int a = 0, z = nw;
  if (z > a && sb_proc(words[a])) a++;
  if (z > a && sb_proc(words[z - 1])) z--;
  if (z > a && streq(words[a], "DCT")) a++;
  if (z > a && streq(words[z - 1], "DCT")) z--;
  int n = 0; char line[64] = "";
  for (int i = a; i < z; i++) {
    const char *w = words[i];
    if (line[0] && slen(line) + 1 + slen(w) > 24) { if (n < max) std::snprintf(out[n++], 25, "%s", line); std::snprintf(line, sizeof line, "%s", w); }
    else if (!line[0]) std::snprintf(line, sizeof line, "%s", w);
    else { int l = slen(line); std::snprintf(line + l, sizeof line - l, " %s", w); }
  }
  if (line[0] && n < max) std::snprintf(out[n++], 25, "%s", line);
  return n;
}
static char SBL[100][25];
static int sbfpl_n() { int l = sb_route_lines(SBL, 100); int x = (l - 5 + 8) / 9; if (l - 5 <= 0) x = 0; return 1 + x; }
static void sbfpl_open() { CTX.sb_load_armed = false; }
static void sbfpl_build(View &v, int sub) {
  v.title = "FPL UPLINK";
  const char *st; int sc;
  if (SB.busy) { st = "REQUESTING..."; sc = C_C; }
  else if (!SB.err.empty()) { st = SB.err.c(); sc = C_A; }
  else if (SB.has_ofp) { st = "RECEIVED"; sc = C_G; }
  else { st = "READY"; sc = C_W; }
  int nl = sb_route_lines(SBL, 100);
  if (sub == 1) {
    LBR(v, 2, "STATUS"); TR(v, 3, sub_s(st, 1, 13), sc);
    PL(v, 3, "REQUEST", SB.busy ? C_D : C_W);
    if (SETTINGS.simbrief_id.empty() && !SB.has_ofp) { T(v, 5, 1, "SET SIMBRIEF ID", C_A, true); T(v, 6, 1, "ON DATALINK SETUP", C_A, true); }
    if (SB.has_ofp) {
      const SbOfp &o = SB.ofp;
      LB(v, 4, 1, "ORIG/DEST"); T(v, 5, 1, F("%s/%s", o.orig.c(), o.dest.c()), C_G);
      const char *cs0 = !o.cs.empty() ? o.cs.c() : o.flt.c();
      char cs[10]; int i = 0; for (; cs0[i] && i < 8; i++) cs[i] = (cs0[i] >= 'a' && cs0[i] <= 'z') ? cs0[i] - 32 : cs0[i]; cs[i] = 0;
      LBR(v, 4, "FLT ID"); TR(v, 5, cs[0] ? cs : "--------", C_G);
    }
    for (int i = 1; i <= 5; i++) if (i <= nl) T(v, 5 + i, 1, SBL[i - 1], C_W);
  } else {
    int k0 = 5 + (sub - 2) * 9;
    for (int i = 1; i <= 9; i++) if (k0 + i <= nl) T(v, 1 + i, 1, SBL[k0 + i - 1], C_W);
  }
  if (SB.has_ofp) { if (CTX.sb_load_armed) V_put(v, 11, 1, F("%cLOAD ", ARR_L), C_W, false, true); else PL(v, 11, "LOAD", C_C); }
  PR(v, 11, "RETURN");
}
static void sbfpl_lsk(char s, int r, int sub) {
  if (s == 'L' && r == 1 && sub == 1) { CTX.sb_load_armed = false; sb_fetch(); }
  else if (s == 'L' && r == 5 && SB.has_ofp) {
    if (!CTX.sb_load_armed) { CTX.sb_load_armed = true; return; }
    CTX.sb_load_armed = false;
    const char *err = nullptr;
    if (sb_load(&err)) { flash("FPL LOADED - SEL DEP/ARR"); goto_page("FPL"); } else flash(err ? err : "LOAD FAILED");
  } else if (s == 'R' && r == 5) { CTX.sb_load_armed = false; goto_page("DL"); }
}
static void pdc_open() {
  if (!CTX.pdc_has) { CTX.pdc_has = true; CTX.pdc_st = FPL.has_orig ? FPL.orig.id.c() : ""; CTX.pdc_stand = ""; CTX.pdc_atis = ""; }
}
static void pdc_build(View &v, int) {
  v.title = "PDC REQUEST"; v.nopage = true;
  LB(v, 2, 1, "STATION"); FLD(v, 3, 1, !CTX.pdc_st.empty() ? CTX.pdc_st.c() : "----", C_G, "st", 6);
  LB(v, 4, 1, "STAND"); FLD(v, 5, 1, !CTX.pdc_stand.empty() ? CTX.pdc_stand.c() : "----", C_G, "stand", 5);
  LB(v, 6, 1, "ATIS"); FLD(v, 7, 1, !CTX.pdc_atis.empty() ? CTX.pdc_atis.c() : "-", C_G, "atis", 1);
  LBR(v, 2, "ORIG/DEST"); TR(v, 3, F("%s/%s", FPL.has_orig ? FPL.orig.id.c() : "----", FPL.has_dest ? FPL.dest.id.c() : "----"), C_G);
  PL(v, 11, "SEND"); PR(v, 11, "RETURN");
}
static void pdc_lsk(char s, int r, int) {
  static const char *F3[3] = {"st", "stand", "atis"};
  if (s == 'L' && r <= 3) set_cursor(F3[r - 1]);
  else if (s == 'L' && r == 5) {
    if (CTX.pdc_st.empty()) flash("NO STATION");
    else { dl_pdc(CTX.pdc_st.c(), CTX.pdc_stand.c(), CTX.pdc_atis.c()); flash("PDC SENT"); }
  } else if (s == 'R' && r == 5) goto_page("DL");
}
static int pdc_fields(const char *id, int op, const char *b, const char **) {
  int f = streq(id, "st") ? 0 : streq(id, "stand") ? 1 : streq(id, "atis") ? 2 : -1;
  if (op == FE_HAS) return f >= 0;
  if (f < 0 || op == FE_PM) return -1;
  if (f == 0) CTX.pdc_st = b; else if (f == 1) CTX.pdc_stand = b; else CTX.pdc_atis = sub_s(b, 1, 1);
  return 1;
}
static const char *WX_KINDS[3] = {"METAR", "TAF", "ATIS"};
static DlMsg *wx_reply() {
  if (!CTX.wxq_has) return nullptr;
  for (int i = 0; i < DL.ninbox; i++) {
    DlMsg &m = DL.inbox[i];
    if (m.type == "info" && m.from == CTX.wxq_icao.c() && m.time >= CTX.wxq_t - 1 && m.dir != "DN") return &m;
  }
  return nullptr;
}
static void wx_open() {
  if (!CTX.wx_has) { CTX.wx_has = true; CTX.wx = FPL.has_dest ? FPL.dest.id.c() : (FPL.has_orig ? FPL.orig.id.c() : ""); }
  CTX.wx_armed = 0;
}
static void wx_build(View &v, int) {
  v.title = "ATIS/WX REQ"; v.nopage = true;
  LB(v, 2, 1, "AIRPORT"); FLD(v, 3, 1, !CTX.wx.empty() ? CTX.wx.c() : "----", C_G, "apt", 4);
  DlMsg *rep = wx_reply();
  for (int k = 1; k <= 3; k++) {
    int row = LSKROW[k];
    if (CTX.wx_armed == k) { if (lua_mod(os_clock(), 0.8) < 0.5) PRI(v, row, WX_KINDS[k - 1]); else PR(v, row, WX_KINDS[k - 1]); }
    else if (CTX.wxq_has && !rep && CTX.wxq_k == k && CTX.wxq_icao == CTX.wx) PRI(v, row, WX_KINDS[k - 1]);
    else PR(v, row, WX_KINDS[k - 1]);
  }
  if (CTX.wx_armed) T(v, 10, 1, "PRESS AGAIN TO SEND", C_Y, true);
  else if (CTX.wxq_has && !rep) T(v, 10, 1, F("%s %s REQUESTED", CTX.wxq_kind.c(), CTX.wxq_icao.c()), C_C, true);
  if (rep) PL(v, 9, rep->new_ ? "NEW WX" : "VIEW WX", rep->new_ ? C_Y : C_W);
  PR(v, 11, "RETURN");
}
static void wx_lsk(char s, int r, int) {
  int armed = CTX.wx_armed;
  CTX.wx_armed = 0;
  if (s == 'L' && r == 1) set_cursor("apt");
  else if (s == 'R' && r <= 3) {
    if (CTX.wx.empty()) flash("NO AIRPORT");
    else if (armed != r) CTX.wx_armed = r;
    else {
      dl_info(WX_KINDS[r - 1], CTX.wx.c());
      CTX.wxq_has = true; CTX.wxq_k = r; CTX.wxq_kind = WX_KINDS[r - 1]; CTX.wxq_icao = CTX.wx; CTX.wxq_t = POS.zulu;
    }
  } else if (s == 'L' && r == 4) { DlMsg *m = wx_reply(); if (m) { CTX.dlm = m->seq; goto_page("DLMSG"); } }
  else if (s == 'R' && r == 5) goto_page("DL");
}
static int wx_fields(const char *id, int op, const char *b, const char **err) {
  if (!streq(id, "apt")) return op == FE_HAS ? 0 : -1;
  if (op == FE_HAS) return 1;
  if (op == FE_PM) return -1;
  if (!is_alpha4(b)) { *err = "INVALID ENTRY"; return 0; }
  CTX.wx = b; CTX.wx_armed = 0; return 1;
}
static void cpdlc_build(View &v, int) {
  v.title = "CPDLC"; v.nopage = true;
  bool con = !DL.cpdlc.empty();
  TC(v, 2, con ? F("CONNECTED %s", DL.cpdlc.c()) : DL.cpdlc_state.c(), con ? C_G : C_C, true);
  LB(v, 2, 1, "ATC"); FLD(v, 3, 1, !CTX.atc.empty() ? CTX.atc.c() : (con ? DL.cpdlc.c() : "----"), C_G, "atc", 6);
  PR(v, 3, con ? "LOGOFF" : "LOGON");
  LB(v, 4, 1, "REQ ALT"); FLD(v, 5, 1, "-----", C_G, "ralt", 5);
  LB(v, 6, 1, "REQ DIRECT"); FLD(v, 7, 1, "-----", C_G, "rdir", 7);
  LB(v, 8, 1, "REQ SPEED"); FLD(v, 9, 1, "---", C_G, "rspd", 5);
  LB(v, 10, 1, "FREE TEXT"); FLD(v, 11, 1, "-----", C_G, "free", 16);
  PR(v, 11, "LOG");
}
static void cpdlc_lsk(char s, int r, int) {
  static const char *F5[5] = {"atc", "ralt", "rdir", "rspd", "free"};
  if (s == 'L') set_cursor(F5[r - 1]);
  else if (r == 1) {
    if (!DL.cpdlc.empty()) cpdlc_logoff();
    else if (CTX.atc.empty()) flash("NO ATC CENTER");
    else cpdlc_logon(CTX.atc.c());
  } else if (r == 5) goto_page("DLLOG");
}
static int cpdlc_fields(const char *id, int op, const char *b, const char **err) {
  int f = streq(id, "atc") ? 0 : streq(id, "ralt") ? 1 : streq(id, "rdir") ? 2 : streq(id, "rspd") ? 3 : streq(id, "free") ? 4 : -1;
  if (op == FE_HAS) return f >= 0;
  if (f < 0 || op == FE_PM) return -1;
  switch (f) {
    case 0: if (!alnum(b)) { *err = "INVALID ENTRY"; return 0; } CTX.atc = b; return 1;
    case 1: {
      double a = parse_alt(b); if (isnil(a)) { *err = "INVALID ENTRY"; return 0; }
      cpdlc_downlink(F("REQUEST %s TO %s", a > POS.alt ? "CLIMB" : "DESCENT", fmt_alt(a, FPL.ta)), "Y", -1); return 1;
    }
    case 2: if (!alnum(b)) { *err = "INVALID ENTRY"; return 0; } cpdlc_downlink(F("REQUEST DIRECT TO %s", b), "Y", -1); return 1;
    case 3: {
      // ^M?%.?%d+$
      const char *p = b; if (*p == 'M') p++; if (*p == '.') p++;
      if (!is_digits(p)) { *err = "INVALID ENTRY"; return 0; }
      cpdlc_downlink(b[0] == 'M' ? F("REQUEST %s", b) : F("REQUEST %s KT", b), "Y", -1); return 1;
    }
    default: if (!*b) return 0; cpdlc_downlink(b, "N", -1); return 1;
  }
}
static void telex_build(View &v, int) {
  v.title = "TELEX"; v.nopage = true;
  LB(v, 2, 1, "TO"); FLD(v, 3, 1, !CTX.tx_to.empty() ? CTX.tx_to.c() : "-----", C_G, "to", 7);
  LB(v, 4, 1, "TEXT"); FLD(v, 5, 1, !CTX.tx.empty() ? CTX.tx.c() : "-----", C_G, "tx", 22);
  PL(v, 11, "SEND"); PR(v, 11, "RETURN");
}
static void telex_lsk(char s, int r, int) {
  if (s == 'L' && r == 1) set_cursor("to");
  else if (s == 'L' && r == 2) set_cursor("tx");
  else if (s == 'L' && r == 5) {
    if (!CTX.tx_to.empty() && !CTX.tx.empty()) { dl_telex(CTX.tx_to.c(), CTX.tx.c()); flash("TELEX SENT"); CTX.tx = ""; }
    else flash("INCOMPLETE");
  } else if (s == 'R' && r == 5) goto_page("DL");
}
static int telex_fields(const char *id, int op, const char *b, const char **) {
  int f = streq(id, "to") ? 0 : streq(id, "tx") ? 1 : -1;
  if (op == FE_HAS) return f >= 0;
  if (f < 0 || op == FE_PM) return -1;
  if (f == 0) CTX.tx_to = b; else CTX.tx = b;
  return 1;
}
static int dllog_n() { int p = (DL.ninbox + 4) / 5; return p < 1 ? 1 : p; }
static int msg_col(const DlMsg &m) { return m.new_ ? C_Y : (m.dir == "DN" ? C_C : C_G); }
static void dllog_build(View &v, int sub) {
  v.title = "MSG LOG";
  for (int i = 1; i <= 5; i++) {
    int k = (sub - 1) * 5 + i;
    if (k > DL.ninbox) break;
    const DlMsg &m = DL.inbox[k - 1];
    int r = LSKROW[i];
    T(v, r - 1, 1, sub_s(F("%s %s %s %s", hhmm(m.time), m.dir.c(), m.type == "cpdlc" ? "CPDLC" : "ACARS", m.from.c()), 1, 24), C_W, true);
    if (i < 5) V_put(v, r, 1, F("%c%s", m.dir == "DN" ? ARR_R : ARR_L, sub_s(m.text.c(), 1, 22)), msg_col(m));
  }
  if (DL.ninbox == 0) T(v, 5, 1, "NO MESSAGES", C_C);
  if (DL.ninbox > 0) {
    int k5 = (sub - 1) * 5 + 5;
    if (k5 <= DL.ninbox) { const DlMsg &m5 = DL.inbox[k5 - 1]; V_put(v, 11, 1, F("%c%s", m5.dir == "DN" ? ARR_R : ARR_L, sub_s(m5.text.c(), 1, 13)), msg_col(m5)); }
    if (CTX.log_clr_armed) PRI(v, 11, "CLR LOG"); else PR(v, 11, "CLR LOG");
  }
}
static void dllog_open() { CTX.log_clr_armed = false; }
static void dllog_lsk(char s, int r, int sub) {
  if (s == 'R' && r == 5) {
    if (DL.ninbox == 0) return;
    if (CTX.log_clr_armed) { DL.ninbox = 0; DL.unread = 0; CTX.log_clr_armed = false; UI.sub = 1; save_request(); }
    else CTX.log_clr_armed = true;
    return;
  }
  CTX.log_clr_armed = false;
  int k = (sub - 1) * 5 + r;
  if (k <= DL.ninbox) { CTX.dlm = DL.inbox[k - 1].seq; goto_page("DLMSG"); }
}
static DlMsg *dlm() { for (int i = 0; i < DL.ninbox; i++) if (DL.inbox[i].seq == CTX.dlm) return &DL.inbox[i]; return nullptr; }
static int wrap(const char *t, int w, char out[][25], int max) {
  int n = 0; char line[64] = "";
  while (*t) {
    while (*t == ' ' || *t == '\n') t++;
    if (!*t) break;
    int l = 0; while (t[l] && t[l] != ' ' && t[l] != '\n') l++;
    char word[64]; std::snprintf(word, sizeof word, "%.*s", l, t); t += l;
    if (slen(line) + slen(word) + 1 > w) { if (n < max) std::snprintf(out[n++], 25, "%s", line); std::snprintf(line, sizeof line, "%s", word); }
    else if (!line[0]) std::snprintf(line, sizeof line, "%s", word);
    else { int k = slen(line); std::snprintf(line + k, sizeof line - k, " %s", word); }
  }
  if (line[0] && n < max) std::snprintf(out[n++], 25, "%s", line);
  return n;
}
static char WL[40][25];
static int dlmsg_n() { DlMsg *m = dlm(); if (!m) return 1; int n = wrap(m->text.c(), 15, WL, 40); int p = (n + 8) / 9; return p < 1 ? 1 : p; }
static void dlmsg_open() {
  CTX.cp_armed = 0;
  DlMsg *m = dlm();
  if (m && m->new_) { m->new_ = false; DL.unread = DL.unread > 0 ? DL.unread - 1 : 0; }
}
// response labels per CPDLC response attribute
static const char *cp_lab(const char *ra, int k, bool full) {
  static const char *WU[3] = {"WILCO", "UNABLE", "STBY"}, *AN[3] = {"AFFIRM", "NEG", "STBY"}, *R[3] = {"ROGER", nullptr, "STBY"};
  static const char *WUf[3] = {"WILCO", "UNABLE", "STANDBY"}, *ANf[3] = {"AFFIRM", "NEGATIVE", "STANDBY"}, *Rf[3] = {"ROGER", nullptr, "STANDBY"};
  if (streq(ra, "WU") || streq(ra, "Y")) return full ? WUf[k - 1] : WU[k - 1];
  if (streq(ra, "AN")) return full ? ANf[k - 1] : AN[k - 1];
  if (streq(ra, "R")) return full ? Rf[k - 1] : R[k - 1];
  return nullptr;
}
static bool dto_in_text(const char *text, char *id, int n) {
  char up[256]; int i = 0; for (; text[i] && i < 255; i++) up[i] = (text[i] >= 'a' && text[i] <= 'z') ? text[i] - 32 : text[i]; up[i] = 0;
  const char *p = std::strstr(up, "DIRECT TO ");
  if (!p) return false;
  p += 10;
  int l = 0; while (p[l] && l < n - 1 && ((p[l] >= '0' && p[l] <= '9') || (p[l] >= 'A' && p[l] <= 'Z') || p[l] == '_')) { id[l] = p[l]; l++; }
  id[l] = 0;
  return l > 0;
}
static void dlmsg_build(View &v, int sub) {
  DlMsg *m = dlm();
  if (!m) return;
  v.title = F("%s%s", m->dir == "UP" ? "FROM " : "TO ", m->from.c());
  int nl = wrap(m->text.c(), 15, WL, 40);
  for (int i = 1; i <= 9; i++) { int k = (sub - 1) * 9 + i; if (k <= nl) T(v, i + 1, 1, WL[k - 1], C_G); }
  if (m->cp.has && m->dir == "UP" && m->answered.empty() && m->cp.ra != "NE" && m->cp.ra != "N") {
    for (int k = 1; k <= 3; k++) {
      const char *lab = cp_lab(m->cp.ra.c(), k, false);
      if (lab) { if (CTX.cp_armed == k) PRI(v, LSKROW[k], lab); else PR(v, LSKROW[k], lab); }
    }
    if (CTX.cp_armed) T(v, 10, 1, "PRESS AGAIN TO SEND", C_Y, true);
  } else if (!m->answered.empty()) TR(v, 2, m->answered.c(), C_C, true);
  char id[16];
  if (dto_in_text(m->text.c(), id, sizeof id) && m->dir == "UP") PR(v, 9, "DTO");
  PR(v, 11, "RETURN");
}
static void dlmsg_lsk(char s, int r, int) {
  DlMsg *m = dlm();
  if (!m || s != 'R') return;
  if (r <= 3 && m->cp.has && m->answered.empty()) {
    const char *ans = cp_lab(m->cp.ra.c(), r, true);
    if (ans) { if (CTX.cp_armed == r) { CTX.cp_armed = 0; cpdlc_respond(*m, ans); } else CTX.cp_armed = r; }
    return;
  } else if (r == 4) {
    char id[16];
    if (dto_in_text(m->text.c(), id, sizeof id)) {
      int ti = to_index(); if (!ti) ti = 1;
      for (int k = ti; k <= FPL.n; k++) if (IT(k).t == IT_WPT && IT(k).w.id == id) { lnav_dto(IT(k).uid, 0); goto_page("NAV"); return; }
      Wpt w; double la = POS.lat, lo = POS.lon;
      if (find_wpt(id, &la, &lo, nullptr, &w)) { lnav_dto_new(w, 0); goto_page("NAV"); } else flash("NOT IN DATA BASE");
    }
  } else if (r == 5) goto_page("DLLOG");
  CTX.cp_armed = 0;
}

#define PG(name, n, b, l, o, menu, pn, en, cl, fl) static const Page P_##b = {name, n, b, l, o, menu, nullptr, pn, nullptr, en, cl, fl};
PG("VNAV", vnav_n, vnav_build, vnav_lsk, nullptr, "VNAVMENU", nullptr, nullptr, nullptr, vnav_fields)
PG("VNAVMENU", nullptr, vnavmenu_build, vnavmenu_lsk, nullptr, nullptr, nullptr, nullptr, nullptr, vnavmenu_fields)
PG("PERF", nullptr, perf_build, nullptr, nullptr, "PERFMENU", nullptr, nullptr, nullptr, nullptr)
PG("PERFMENU", nullptr, perfmenu_build, perfmenu_lsk, nullptr, nullptr, nullptr, nullptr, nullptr, perfmenu_fields)
PG("FUEL", five, fuel_build, fuel_lsk, fuel_open, "FUELOPT", nullptr, nullptr, nullptr, fuel_fields)
PG("FUELOPT", nullptr, fuelopt_build, fuelopt_lsk, nullptr, nullptr, nullptr, nullptr, nullptr, fuelopt_fields)
PG("DATA", two, data_build, data_lsk, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr)
PG("MAINT", nullptr, maint_build, maint_lsk, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr)
PG("PILOT", pilot_n, pilot_build, pilot_lsk, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr)
PG("DEFWPT", nullptr, defwpt_build, defwpt_lsk, nullptr, nullptr, nullptr, defwpt_enter, nullptr, defwpt_fields)
PG("ROUTES", routes_n, routes_build, routes_lsk, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr)
PG("FMSFILES", nullptr, fmsfiles_build, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr)
PG("MSG", nullptr, msg_build, msg_lsk, nullptr, nullptr, nullptr, nullptr, msg_close, nullptr)
PG("LANDING", two, landing_build, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr)
PG("DIM", nullptr, dim_build, dim_lsk, dim_open, nullptr, nullptr, nullptr, nullptr, nullptr)
PG("DL", nullptr, dl_build, dl_lsk, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr)
PG("DLSETUP", nullptr, dlsetup_build, dlsetup_lsk, nullptr, nullptr, nullptr, nullptr, nullptr, dlsetup_fields)
PG("SBFPL", sbfpl_n, sbfpl_build, sbfpl_lsk, sbfpl_open, nullptr, nullptr, nullptr, nullptr, nullptr)
PG("PDC", nullptr, pdc_build, pdc_lsk, pdc_open, nullptr, nullptr, nullptr, nullptr, pdc_fields)
PG("WX", nullptr, wx_build, wx_lsk, wx_open, nullptr, nullptr, nullptr, nullptr, wx_fields)
PG("CPDLC", nullptr, cpdlc_build, cpdlc_lsk, nullptr, nullptr, nullptr, nullptr, nullptr, cpdlc_fields)
PG("TELEX", nullptr, telex_build, telex_lsk, nullptr, nullptr, nullptr, nullptr, nullptr, telex_fields)
PG("DLLOG", dllog_n, dllog_build, dllog_lsk, dllog_open, nullptr, nullptr, nullptr, nullptr, nullptr)
PG("DLMSG", dlmsg_n, dlmsg_build, dlmsg_lsk, dlmsg_open, nullptr, nullptr, nullptr, nullptr, nullptr)
#undef PG
void pages_register_3() {
  const Page *L[] = {&P_vnav_build, &P_vnavmenu_build, &P_perf_build, &P_perfmenu_build, &P_fuel_build, &P_fuelopt_build, &P_data_build,
                     &P_maint_build, &P_pilot_build, &P_defwpt_build, &P_routes_build, &P_fmsfiles_build, &P_msg_build, &P_landing_build,
                     &P_dim_build, &P_dl_build, &P_dlsetup_build, &P_sbfpl_build, &P_pdc_build, &P_wx_build, &P_cpdlc_build, &P_telex_build,
                     &P_dllog_build, &P_dlmsg_build};
  for (auto p : L) pages_register(p);
  (void)one_char; (void)DEGS;
}

}  // namespace uns
}  // namespace avx
}  // namespace t154
