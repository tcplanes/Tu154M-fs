// Tu-154M native, AVX: port of xp154 main_panel/uns1/uns_sw1002b.lua - UNS-1 SCN 1002.6 pages, part B: NAV MENU,
// SYNC, MAP DISPLAY, MANEUVER, VNAV PATH / VERTICAL TO / VNAV MENU, DTO, DIVERT, LIST, FPL (empty plan prompts,
// waypoint options), FPL MENU 1/3..3/3, WPT FUEL / WPT TEMP, PERF / MAN PERF, PERF MENU, SPD LIM, ETP/PNR, TUNE,
// sensor status GPS / ADC / VOR / DME, LANDING, UNILINK + CPDLC (logon, ATC REQUEST, ATC LOG). 1002 set only.
// Base pages (PAGES_BASE) are looked up at run time (page_find_base), so the registration-time wrappers of
// uns_pages2 (PERF frozen, DL TERM WX) stay in effect underneath.
#include "uns_pg.h"
#include "navdb.h"
#include <cmath>
#include <cstring>
#include <cstdio>
#include <cstdlib>

namespace t154 {
namespace avx {
namespace uns {
namespace s2 {
const char *lat11(double la);   // uns_sw1002.cpp
const char *lon11(double lo);
}
bool fpl_invert(const char **err);   // uns_pages2.cpp (invert_fpl)
const char *tune_fmt(int khz);      // uns_tune.cpp
namespace s2b {

using s2::lat11;
using s2::lon11;
static const int LSKROW[6] = {0, 3, 5, 7, 9, 11};
static void L(View &v, int r, int c, const char *s) { V_put(v, r, c, s, C_LA, true); }
static void LR(View &v, int r, const char *s) { TR(v, r, s, C_LA, true); }
static void hline(View &v, double r) { V_line(v, 0.6, r, 24.4, r, C_BR, 1.2); }
static void vline(View &v, double c, double r0, double r1) { V_line(v, c, r0, c, r1, C_BR, 1.2); }
static const char *deg(double c) { return crs_deg(c); }
static void frame(View &v, double c0, double r0, double c1, double r1, int col = C_BR) {
  V_line(v, c0, r0, c1, r0, col, 1.5); V_line(v, c1, r0, c1, r1, col, 1.5); V_line(v, c1, r1, c0, r1, col, 1.5); V_line(v, c0, r1, c0, r0, col, 1.5);
}
static const Page *B(const char *name) { return page_find_base(name); }
static int bfield(const char *page, const char *id, int op, const char *b, const char **err) {
  const Page *p = B(page); return (p && p->field) ? p->field(id, op, b, err) : (op == FE_HAS ? 0 : -1);
}
static void blsk(const char *page, char s, int r, int sub) { const Page *p = B(page); if (p && p->lsk) p->lsk(s, r, sub); }
static void bbuild(const char *page, View &v, int sub) { const Page *p = B(page); if (p && p->build) p->build(v, sub); }
static int wpt_list(int *l) {   // fpl_wpt_list(): WPT lines from the TO line (or 1)
  int from = to_index(); if (!from) from = 1;
  int n = 0; for (int k = from; k <= FPL.n; k++) if (IT(k).t == IT_WPT) l[n++] = k;
  return n;
}
static int wpt_pages(int per) { int l[MAXI]; int n = wpt_list(l); int p = (n + per - 1) / per; return p < 1 ? 1 : p; }
static void la_recolor(View &v) { for (int r = 1; r <= 11; r++) for (int c = 1; c <= 24; c++) { Cell &e = v.cells[r][c]; if (e.ch && e.small && e.col == C_W && !e.inv) e.col = C_LA; } }
static double isa_dev() { double isa = POS.alt < 36089 ? 15 - 1.98 * POS.alt / 1000 : -56.5; return POS.sat - isa; }
static int idx_of(const char *id, char pfx) { return (id[0] == pfx && id[1] >= '1' && id[1] <= '9' && !id[2]) ? id[1] - '0' : 0; }

// ---------------------------------------------------------------- NAV MENU [63], SYNC [67], MAP DISPLAY [235, 245]
static void navmenu_build(View &v, int) {
  v.title = "NAV MENU"; v.nopage = true;
  PL(v, 3, "TRANS HOVER"); PL(v, 5, "MAP DISPLAY"); PL(v, 7, "SYNC", fms_sync_cfg() ? C_W : C_GR); PL(v, 9, "MONOCHROME", SETTINGS.mono ? C_C : C_W); PL(v, 11, "FMS 2ND CRS");
  PR(v, 3, "PATTERNS"); PR(v, 5, "DRIFT TGT"); PR(v, 7, "LAT/LONG XING"); PR(v, 9, "FIX"); PR(v, 11, "RETURN");
}
static void navmenu_lsk(char s, int r, int) {
  if (s == 'L') {
    if (r == 1) flash("MMMS ONLY");
    else if (r == 2) goto_page("MAPDISP");
    else if (r == 3) { if (fms_sync_cfg()) goto_page("SYNC"); else flash("SYNC NOT CONFIGURED"); }
    else if (r == 4) { SETTINGS.mono = !SETTINGS.mono; save_request(); }
    else if (r == 5) flash("2ND CRS NOT CONFIGURED");
  } else {
    if (r == 1 || r == 2) flash("MMMS ONLY");
    else if (r == 3) { if (page_find("LLXING")) goto_page("LLXING"); else flash("NOT AVAILABLE"); }
    else if (r == 4) { if (page_find("FIX")) goto_page("FIX"); else flash("NOT AVAILABLE"); }
    else if (r == 5) goto_page("NAV");
  }
}
// dual installation (uns_fms2): INIT SYNC FROM / TO the other FMS (press twice: CONFIRM), SELECT INDEPENDENT
static void sync_pr(View &v, int row, const char *txt, const char *key, bool avail) {
  if (!avail) PL(v, row, txt, C_GR); else if (CTX.sync_arm == key) PL(v, row, "CONFIRM", C_Y); else PL(v, row, txt);
}
static void sync_build(View &v, int) {
  v.title = "SYNC";
  bool dual = fms_sync_cfg(), synced = dual && PAIR.sync;
  TC(v, 2, synced ? "SYNCHRONIZED" : "INDEPENDENT", C_C, true);
  bool avail = dual && !synced;
  L(v, 4, 1, "INIT SYNC"); sync_pr(v, 5, "FROM FMS2", "FROM", avail);
  if (synced) { LR(v, 6, "SELECT"); PR(v, 7, "INDEPENDENT"); }
  L(v, 8, 1, "INIT SYNC"); sync_pr(v, 9, "TO FMS2", "TO", avail);
  TR(v, 11, F("RETURN%c", ARR_R), C_LA);
}
static void sync_lsk(char s, int r, int) {
  bool dual = fms_sync_cfg();
  if (s == 'R' && r == 5) { CTX.sync_arm = ""; go_back(); return; }
  if (!dual) { if (s == 'L' && (r == 2 || r == 4)) flash("SINGLE FMS INSTALLATION"); return; }
  if (s == 'L' && (r == 2 || r == 4)) {
    if (PAIR.sync) { flash("FMS SYNCHRONIZED"); return; }
    const char *key = r == 2 ? "FROM" : "TO";
    if (CTX.sync_arm == key) { CTX.sync_arm = ""; fms_sync_init(key); } else CTX.sync_arm = key;
    return;
  }
  CTX.sync_arm = "";
  if (s == 'R' && r == 3 && PAIR.sync) fms_select_indep();
}
static void mapdisp_build(View &v, int) {
  v.title = "MAP DISPLAY"; v.nopage = true;
  if (SETTINGS.mapd) { PL(v, 3, "DISABLE"); T(v, 3, 10, "M/APPR DISP", C_W, true); PL(v, 5, "DISABLE"); T(v, 5, 10, "FPL DISP", C_W, true); }
  else { PL(v, 3, "ENABLE"); T(v, 3, 10, "M/APPR DISP", C_W, true); }
  PR(v, 11, "RETURN");
}
static void mapdisp_lsk(char s, int r, int) {
  if (s == 'L' && r == 1) { SETTINGS.mapd = !SETTINGS.mapd; save_request(); }
  else if (s == 'L' && r == 2 && SETTINGS.mapd) { SETTINGS.mapd = false; save_request(); }
  else if (s == 'R' && r == 5) go_back();
}

// ---------------------------------------------------------------- MANEUVER [50, 188]
static void mnvr_build(View &v, int sub) { bbuild("MNVR", v, sub); la_recolor(v); if (LN.has_hold) TC(v, 2, "HOLDING", C_C, true); }

// ---------------------------------------------------------------- VNAV PATH 1/2 2/2 [72-86], VNAV MENU [82]
static const char *vs_txt(double x) { if (isnil(x)) return ""; return F("%+d", (int)(std::floor(x / 10 + 0.5) * 10)); }
static const char *alt_txt(double a) { if (isnil(a)) return "------"; return F("@%s", fmt_alt(a, FPL.ta)); }
static double ealt(const VEnt &e) { return has(e.alt) ? e.alt : e.fill; }
// distance, flight path angle and vertical speed of the leg ending at vertical waypoint i (1-based)
static bool vleg(const VEnt *l, int n, int i, double *d, double *fpa, double *vs) {
  if (i < 1 || i > n) return false;
  const VEnt &e = l[i - 1];
  int k = fpl_index(e.it); if (!k) return false;
  double d2 = dist_along_to(k); if (isnil(d2)) return false;
  double d1 = 0, a1 = POS.alt, poff = 0;
  if (i > 1) {
    const VEnt &p = l[i - 2];
    int kp = fpl_index(p.it); d1 = kp ? nz(dist_along_to(kp)) : 0;
    if (has(ealt(p))) a1 = ealt(p);
    poff = p.off;
  }
  double a2 = has(ealt(e)) ? ealt(e) : a1;
  *d = std::fmax(0.1, (d2 + e.off) - (d1 + poff));
  *fpa = std::atan((a2 - a1) / (*d * 6076.12)) * 57.2958;
  *vs = std::tan(*fpa / 57.2958) * std::fmax(POS.gs, 100) * 6076.12 / 60;
  return true;
}
static const char *off_txt(double o) { if (isnil(o) || o == 0) return ""; return F("%+d", (int)o); }
static void vrow(View &v, int r, const VEnt *l, int n, int i, const char *lab, int labcol, bool mag) {
  T(v, r, 1, lab, labcol, true);
  if (i > n) { T(v, r, 4, "-----", C_G); return; }
  const VEnt &e = l[i - 1];
  const char *id = sub_s(itp(e.it)->w.id.c(), 1, 7);
  int idl = slen(id);
  char oid[4] = {'o', (char)('0' + i), 0}, wid[4] = {'w', (char)('0' + i), 0}, aid[4] = {'a', (char)('0' + i), 0};
  if (cur_is(oid)) {
    Str<12> idc = id;
    T(v, r, 4, idc.c(), mag ? C_M : C_G);
    const char *o = off_txt(e.off);
    FLD(v, r, 4 + idl, *o ? o : "+0", C_G, oid, 4);
  } else FLD(v, r, 4, F("%s%s", id, off_txt(e.off)), mag ? C_M : C_G, wid, 10);
  FLD(v, r, 18, alt_txt(ealt(e)), has(e.alt) ? (mag ? C_M : C_G) : C_D, aid, 7);
  double d, fpa, vs;
  if (vleg(l, n, i, &d, &fpa, &vs)) {
    TR(v, r - 1, F("%sNM", fmt_dist(d)), C_G, true, 10);
    TR(v, r - 1, F("%.2f%c", fpa, DEG), C_G, true, 18);
    TR(v, r - 1, vs_txt(vs), C_G, true);
  }
}
static int two() { return 2; }
static void vnav_build(View &v, int sub) {
  v.title = "VNAV PATH";
  static VEnt l[9]; int n = vnav_list(l);
  int cs = (!UI.cur.empty() && (UI.cur.c()[0] == 'o' || UI.cur.c()[0] == 'a' || UI.cur.c()[0] == 'w')) ? idx_of(UI.cur.c(), UI.cur.c()[0]) : 0;
  if (cs >= 3 && sub == 1) { UI.sub = 2; sub = 2; }
  if (sub == 1) {
    if (VN.mode == "DESCENT") { T(v, 2, 2, "VPATH", C_C, true); L(v, 4, 2, "VDEV"); T(v, 4, 7, vs_txt(VN.vdev), C_G); }
    else if (VN.tod > 0) {
      const char *td = fmt_dist(VN.tod); Str<12> tds = td; int tl = slen(td);
      int m = POS.gs > 30 ? (int)std::floor(VN.tod / POS.gs * 60 + 0.5) : -1;
      T(v, 4, 2, F("TOD %s", tds.c()), C_G); T(v, 4, 6 + tl, "NM", C_G, true);
      T(v, 4, 8 + tl, m >= 0 ? F("/%d+%02d", m / 60, m % 60) : "/-+--", C_G);
    }
    LR(v, 2, "TGT V/S"); FLD(v, 3, 19, has(VN.vs_set) ? F("%d", (int)VN.tgt_vs) : "-----", C_G, "tvs", 6);
    double fp = has(VN.lock_fpa) ? VN.lock_fpa : VN.cur_fpa;
    if (has(fp)) TR(v, 4, F("%.2f%c", -fp, DEG), C_G);
    L(v, 5, 1, "FR"); T(v, 5, 4, "PPOS", C_G);
    vrow(v, 7, l, n, 1, "TO", C_LA, true);
    vrow(v, 9, l, n, 2, "NX", C_LA, false);
    hline(v, 10.0);
  } else {
    for (int j = 1; j <= 4; j++) vrow(v, 1 + j * 2, l, n, j + 2, F("+%d", j), C_W, false);
    hline(v, 10.0);
  }
  bool act = !VN.mode.empty() && VN.mode != "INACTIVE";
  PL(v, 11, "CNCL VNAV", act ? C_W : C_GR);
  if (sub == 1) PR(v, 11, "VTO");
}
static void vnav_lsk(char s, int r, int sub) {
  bool pend = CTX.vto_pend; S8 pf = CTX.vto_pend_f;
  CTX.vchain = 0;   // any line select key ends a waypoint entry chain
  if (s == 'L' && r == 5) { CTX.vto_pend = false; if (!VN.mode.empty() && VN.mode != "INACTIVE") vnav_cancel("CNCL"); return; }
  if (sub == 1) {
    if (s == 'R' && r == 1) set_cursor("tvs");
    else if (s == 'R' && r == 5) goto_page("VTO");
    else if (s == 'L' && (r == 3 || r == 4)) { CTX.vslot = r - 2; goto_page("VWPT"); }
    else if (s == 'R' && (r == 3 || r == 4)) set_cursor(F("a%d", r - 2));
  } else {
    if (s == 'L' && r <= 4) { CTX.vslot = r + 2; goto_page("VWPT"); }
    else if (s == 'R' && r <= 4) set_cursor(F("a%d", r + 2));
  }
  // a pending VTO stays only while the cursor is back in that waypoint's altitude field
  if (pend && (UI.page != "VNAV" || !(UI.cur == pf.c()))) CTX.vto_pend = false;
}
// entry chain (user 2026-11-12): waypoint (VWPT) -> offset -> altitude (ENTER alone confirms the plan's) -> TGT V/S
static int vnav_fields(const char *id, int op, const char *b, const char **err) {
  if (op != FE_ENTER) return bfield("VNAV", id, op, b, err);
  if (streq(id, "tvs")) {
    CTX.vchain = 0;
    if (!*b) {
      if (has(VN.vs_set)) return 1;
      if (!vnav_set_tgt_vs(SETTINGS.def_vs, err)) return 0;
      return 1;
    }
    return bfield("VNAV", id, op, b, err);
  }
  int oi = idx_of(id, 'o');
  if (oi) {
    int res = bfield("VNAV", id, op, b, err);   // base: stores the offset, cursor -> "a<i>"
    if (res != 0) {
      CTX.vchain = oi;
      if (oi <= VN.n_user) {
        VEnt &u = VN.user[oi - 1];
        const Cons &c = itp(u.it)->alt;
        if (isnil(u.alt) && c.has() && c.d != '+' && has(c.a1)) u.alt = c.a1;
      }
    }
    return res;
  }
  int i = idx_of(id, 'a');
  if (!i) return bfield("VNAV", id, op, b, err);
  static VEnt l[9];
  if (!*b) {
    int n = vnav_list(l);
    if (VN.n_user == 0) { for (int j = 0; j < n && j < 9; j++) { VEnt u; u.it = l[j].it; u.off = l[j].off; u.alt = l[j].alt; VN.user[VN.n_user++] = u; } }
    VEnt *u = i <= VN.n_user ? &VN.user[i - 1] : nullptr;
    if (u && isnil(u->alt) && i <= n && has(l[i - 1].fill)) u->alt = l[i - 1].fill;
    if (CTX.vchain == i && !(u && has(u->alt))) { *err = "INVALID ENTRY"; return 0; }
  }
  int res = bfield("VNAV", id, op, b, err);
  if (res != 0 && CTX.vchain == i && !CTX.vto_pend) { UI.sub = 1; UI.cur = "tvs"; UI.buf = ""; return 1; }
  if (res != 0 && *b && CTX.vto_pend && CTX.vto_pend_f == id) {
    CTX.vto_pend = false;
    int n = vnav_list(l), k = 0;
    for (int j = 1; j <= n; j++) if (l[j - 1].it == CTX.vto_pend_it) { k = j; break; }
    if (k && i <= VN.n_user && VN.user[i - 1].it == CTX.vto_pend_it) {
      const char *e2 = nullptr;
      if (vnav_vto(k, &e2)) { UI.cur = ""; UI.sub = 1; UI.err = ""; } else flash(e2 ? e2 : "INVALID ENTRY");
    }
  }
  return res;
}
// VERTICAL TO [199]: 6 waypoints per page, reference numbers continue over the pages
static int vto_n() { static VEnt l[9]; int n = vnav_list(l); int p = (n + 5) / 6; return p < 1 ? 1 : p; }
static void vto_open() { UI.cur = "n"; UI.buf = ""; CTX.vto_pend = false; }
static void vto_build(View &v, int sub) {
  v.title = "VERTICAL TO";
  L(v, 3, 1, "VTO"); FLD(v, 3, 7, "", C_G, "n", 7);
  LR(v, 3, "VSR"); LR(v, 4, "FPM");
  static VEnt l[9]; int n = vnav_list(l);
  int np = (n + 5) / 6; if (np < 1) np = 1;
  int s = sub < 1 ? 1 : (sub > np ? np : sub);
  int base = (s - 1) * 6;
  bool w2 = n >= 10;
  for (int k = 1; k <= 6; k++) {
    int r = 4 + k, i = base + k;
    if (i > n && base != 0) continue;
    T(v, r, 1, w2 ? F("%2d", i) : F("%d", i), C_G, true);
    int ic = w2 ? 4 : 3;
    if (i <= n) {
      const VEnt &e = l[i - 1];
      double a = ealt(e);
      T(v, r, ic, itp(e.it)->w.id.c(), C_G, true);
      T(v, r, 13, has(a) ? alt_txt(a) : "@-----", has(a) ? C_G : C_D, true);
      int fk = fpl_index(e.it);
      double d = fk ? dist_along_to(fk) : NIL;
      if (has(a) && has(d) && d > 0.5) TR(v, r, vs_txt((a - POS.alt) / std::fmax((d + e.off) / std::fmax(POS.gs, 120) * 60, 0.01)), C_G, true);
    } else { T(v, r, ic, "-----", C_D, true); T(v, r, 13, "@-----", C_D, true); }
  }
  PR(v, 11, "RETURN");
}
static void vto_lsk(char s, int r, int) { if (s == 'L' && r == 1) set_cursor("n"); else if (s == 'R' && r == 5) goto_page("VNAV", 1, true); }
static int vto_fields(const char *id, int op, const char *b, const char **err) {
  if (!streq(id, "n")) return op == FE_HAS ? 0 : -1;
  if (op == FE_HAS) return 1;
  if (op == FE_PM) return -1;
  static VEnt l[9]; int nl = vnav_list(l);
  if (nl == 0) { *err = "NO VERTICAL WPTS"; return 0; }
  double x = tonum(b); int n = 0;
  if (has(x)) n = (int)x;
  else for (int i = 1; i <= nl; i++) if (itp(l[i - 1].it)->w.id == b) { n = i; break; }
  if (n < 1 || n > nl) { *err = "INVALID ENTRY"; return 0; }
  const VEnt &e = l[n - 1];
  if (isnil(ealt(e))) {
    // no altitude at the selected waypoint (user 2026-11-11): VNAV PATH with the cursor in its altitude field
    static Str<28> m; m.fmt("NO ALTITUDE AT %s", itp(e.it)->w.id.c());
    if (n > 6) { *err = m.c(); return 0; }
    CTX.vto_pend = true; CTX.vto_pend_it = e.it; CTX.vto_pend_f.fmt("a%d", n);
    goto_page("VNAV", n <= 2 ? 1 : 2, true);
    set_cursor(F("a%d", n));
    flash(m.c());
    return 1;
  }
  CTX.vto_pend = false;
  if (!vnav_vto(n, err)) return 0;
  goto_page("VNAV", 1, true); return 1;
}
static void vnavmenu_build(View &v, int) {
  v.title = "VNAV MENU";
  TC(v, 2, "DEFAULTS", C_C, true);
  LR(v, 4, "TGT V/S"); FLD(v, 5, 19, F("-%d", (int)SETTINGS.def_vs), C_G, "dvs", 6);
  LR(v, 6, "TGT FPA"); FLD(v, 7, 18, F("-%.2f%c", SETTINGS.def_fpa, DEG), C_G, "fpa", 6);
  PR(v, 11, "RETURN");
}
static void vnavmenu_lsk(char s, int r, int) {
  if (s == 'R' && r == 2) set_cursor("dvs"); else if (s == 'R' && r == 3) set_cursor("fpa"); else if (s == 'R' && r == 5) goto_page("VNAV");
}
static int vnavmenu_fields(const char *id, int op, const char *b, const char **err) {
  bool dvs = streq(id, "dvs"), fpa = streq(id, "fpa");
  if (op == FE_HAS) return dvs || fpa;
  if (!dvs && !fpa) return -1;
  if (op == FE_PM) { if (UI.buf.c()[0] == '-') { Str<32> t = UI.buf.c() + 1; UI.buf = t.c(); } else { Str<32> t; t.fmt("-%s", UI.buf.c()); UI.buf = t.c(); } return 1; }
  double x = tonum(b); if (isnil(x)) { *err = "INVALID ENTRY"; return 0; }
  x = std::fabs(x);
  if (dvs) { if (x < 100 || x > 6000) { *err = "INVALID ENTRY"; return 0; } SETTINGS.def_vs = x; }
  else { if (x < 1 || x > 6) { *err = "INVALID ENTRY"; return 0; } SETTINGS.def_fpa = x; VN.fpa = x; }
  save_request(); return 1;
}

// ---------------------------------------------------------------- DTO [88], DIVERT [191]
static int dto_n() { return wpt_pages(8); }
static void dto_open() { const Page *p = B("DTO"); if (p && p->open) p->open(); }
static void dto_build(View &v, int sub) {
  v.title = "DTO"; v.tgap = 3; v.pgfmt = "%d/%2d";
  const char *d = CTX.dto_dir.c();
  const char *lab = streq(d, "L") ? "LEFT DIRECT" : streq(d, "R") ? "RIGHT DIRECT" : "DIRECT";
  L(v, 2, 11 - slen(lab), lab); FLD(v, 2, 12, "", C_G, "dto", 7);
  int l[MAXI]; int n = wpt_list(l);
  int ti = to_index();
  for (int i = 1; i <= 8; i++) {
    int j = (sub - 1) * 8 + i;
    if (j > n) break;
    int k = l[j - 1];
    TR(v, i + 2, F("%d", k), C_W, false, 2);
    if (k == ti) T(v, i + 2, 3, ">", C_W);
    T(v, i + 2, 4, IT(k).w.id.c(), k == ti ? C_M : C_G);
  }
  PR(v, 5, "ATC REQUEST"); PR(v, 7, "DIRECTION"); PR(v, 9, "HOLDING"); PR(v, 11, "DIVERT");
  PL(v, 11, "PVOR");
}
static bool alnum_s(const char *s) { if (!*s) return false; for (; *s; s++) if (!((*s >= 'A' && *s <= 'Z') || (*s >= 'a' && *s <= 'z') || (*s >= '0' && *s <= '9'))) return false; return true; }
static void cpr_clear() { CTX.cpr_alt = NIL; CTX.cpr_spd = ""; CTX.cpr_dto = ""; CTX.cpr_free = ""; CTX.cpr_due = ""; }
static void dto_lsk(char s, int r, int) {
  if (s == 'R' && r == 2) {
    // ATC REQUEST: the CPDLC request page with the DIRECT TO field (a waypoint typed into DIRECT is taken over)
    bool tb = cur_is("dto") && !UI.buf.empty() && alnum_s(UI.buf.c()) && slen(UI.buf.c()) <= 7;
    cpr_clear(); if (tb) CTX.cpr_dto = UI.buf.c();
    goto_page("CPDLCREQ");
    if (!tb) set_cursor("dto");
  } else if (s == 'R' && r == 3) {
    const char *d = CTX.dto_dir.c();
    CTX.dto_dir = streq(d, "AUTO") ? "L" : streq(d, "L") ? "R" : "AUTO"; UI.cur = "dto";
  } else if (s == 'R' && r == 4) goto_page("HOLDFIX");
  else if (s == 'R' && r == 5) goto_page("DIVERT");
  else if (s == 'L' && r == 5) goto_page("PVOR");
}
static int dto_fields(const char *id, int op, const char *b, const char **err) { return bfield("DTO", id, op, b, err); }
static void divert_open() {
  static const int K[1] = {navdb::T_AIRPORT};
  CTX.ndv = nearest_list(POS.lat, POS.lon, K, 1, 200, 12, CTX.dv); UI.cur = "dv"; UI.buf = "";
}
static int divert_n() { int p = (CTX.ndv + 3) / 4; return p < 1 ? 1 : p; }
static void divert_build(View &v, int sub) {
  v.title = "DIVERT";
  L(v, 2, 5, "DIRECT"); FLD(v, 2, 12, "", C_G, "dv", 7);
  for (int i = 1; i <= 4; i++) {
    int j = (sub - 1) * 4 + i;
    if (j > CTX.ndv) break;
    const Wpt &x = CTX.dv[j - 1];
    int r = 1 + i * 2;
    double c = norm360(gc_brg(POS.lat, POS.lon, x.lat, x.lon) - POS.magvar);
    T(v, r, 1, F("%d", j), C_W); T(v, r, 4, x.id.c(), C_G);
    Str<12> dg = deg(c);
    T(v, r, 10, F("%s/%3d", dg.c(), (int)std::floor(x.d_ + 0.5)), C_G);
    TR(v, r, F("%dFT", (int)std::floor(nz(x.elev) + 0.5)), C_G);
    char nm[20]; int k = 0; for (const char *p = x.name.c(); *p && k < 18; p++) nm[k++] = (*p >= 'a' && *p <= 'z') ? *p - 32 : *p; nm[k] = 0;
    T(v, r + 1, 6, nm, C_G, true);
  }
  PR(v, 11, "RETURN");
}
static void divert_lsk(char s, int r, int) { if (s == 'R' && r == 5) go_back(); }
static int divert_fields(const char *id, int op, const char *b, const char **err) {
  if (!streq(id, "dv")) return op == FE_HAS ? 0 : -1;
  if (op == FE_HAS) return 1;
  if (op == FE_PM) return -1;
  double n = tonum(b);
  Wpt x;
  if (has(n) && n >= 1 && n <= CTX.ndv) x = CTX.dv[(int)n - 1];
  else if (!get_airport(b, &x)) { *err = "NOT IN DATA BASE"; return 0; }
  lnav_dto_new(x, 0); goto_page("NAV"); return 1;
}

// ---------------------------------------------------------------- LIST [14, 89, 90]
static const char *lname(int k) {
  switch (k) { case LK_APT: return "AIRPORTS"; case LK_VOR: case LK_PLT: return "VOR/PLT"; case LK_NDB: return "NDB"; case LK_INT: return "INT"; case LK_FPL: return "FPLAN"; case LK_AWY: return "AIRWAYS"; case LK_RDR: return "RADAR"; }
  return "";
}
static int list_n() { const Page *p = B("LIST"); return (p && p->n) ? p->n() : 1; }
static void list_open() { CTX.plnlang = false; const Page *p = B("LIST"); if (p && p->open) p->open(); }
static int list_fields(const char *id, int op, const char *b, const char **err) { return bfield("LIST", id, op, b, err); }
static void list_build(View &v, int sub) {
  v.title = "LIST"; v.tgap = 3; v.pgfmt = "%d/%2d";
  int k = CTX.lk, per = 7;
  if (CTX.plnlang) {
    L(v, 2, 6, lname(k)); L(v, 2, 19, "#"); FLD(v, 2, 20, "", C_W, "pick", 2);
    for (int i = 1; i <= per; i++) {
      int idx = (sub - 1) * per + i;
      if (idx > CTX.nll) break;
      const Wpt &x = CTX.ll[idx - 1];
      char nm[16]; int q = 0; for (const char *p = x.name.c(); *p && q < 15; p++) nm[q++] = (*p >= 'a' && *p <= 'z') ? *p - 32 : *p; nm[q] = 0;
      T(v, i + 2, 1, F("%d", idx), C_W, true); T(v, i + 2, 3, sub_s(x.id.c(), 1, 5), C_G, true); T(v, i + 2, 10, nm, C_G, true);
    }
    PR(v, 11, "RETURN");
    return;
  }
  PL(v, 3, "APT"); PL(v, 5, "NDB"); PL(v, 7, "INT");
  bool fromfpl = UI.list_ret.has && UI.list_ret.page == "FPL";
  T(v, 10, 1, "COPY", C_W, true); PL(v, 11, "RTE");
  if (k == LK_VOR || k == LK_PLT) { PR(v, 3, "PLN"); TR(v, 4, "LANG", C_W, true); } else { PR(v, 3, "VOR"); TR(v, 4, "/PLT", C_W, true); }
  PR(v, 5, "AIR"); TR(v, 6, "WAYS", C_W, true);
  PR(v, 7, "GAP", fromfpl ? C_W : C_GR);
  PR(v, 11, "RTN");
  frame(v, 6.2, 2.1, 18.8, 11.0);
  L(v, 3, 8, lname(k)); L(v, 3, 16, "#"); FLD(v, 3, 17, "", C_W, "pick", 1);
  int first = 4;
  if (k == LK_AWY) { L(v, 4, 8, "FROM"); T(v, 4, 13, sub_s(CTX.lfrom.empty() ? "-----" : CTX.lfrom.c(), 1, 6), C_G, true); first = 5; per = 6; }
  for (int i = 1; i <= per; i++) {
    int idx = (sub - 1) * per + i;
    if (idx > CTX.nll) break;
    const Wpt &x = CTX.ll[idx - 1];
    T(v, i + first - 1, 8, F("%d", idx), C_W, true);
    T(v, i + first - 1, 10, sub_s(x.id.c(), 1, 6), C_G, true);
    double d = x.d_ != 0 ? x.d_ : ((x.lat != 0 || x.lon != 0) ? gc_dist(POS.lat, POS.lon, x.lat, x.lon) : NIL);
    if (has(d) && k != LK_AWY) TR(v, i + first - 1, F("%d", (int)std::floor(d + 0.5)), C_G, true, 18);
  }
  if (CTX.nll == 0) T(v, 5, 10, "NONE", C_C, true);
}
static void list_lsk(char s, int r, int sub) {
  if (CTX.plnlang) { if (s == 'R' && r == 5) CTX.plnlang = false; return; }
  // categories through the base page's keys (list_cat: kind, page 1, fill, cursor "pick")
  if (s == 'L') {
    if (r >= 1 && r <= 3) { CTX.plnlang = false; blsk("LIST", 'L', r, sub); }
    else if (r == 5) { UI.list_ret.has = false; goto_page("ROUTES"); }
    return;
  }
  if (r == 1) { if (CTX.lk == LK_VOR || CTX.lk == LK_PLT) CTX.plnlang = true; else { CTX.lk = LK_APT; blsk("LIST", 'R', 1, sub); } }   // base: != VOR -> VOR
  else if (r == 2) { CTX.plnlang = false; blsk("LIST", 'R', 2, sub); }
  else if (r == 3 || r == 5) blsk("LIST", s, r, sub);
}

// ---------------------------------------------------------------- FPL: empty plan prompts [101], waypoint options [104]
static int fpl_n() { const Page *p = B("FPL"); return (p && p->n) ? p->n() : 1; }
static int sel_line() { const char *c = UI.cur.c(); return (c[0] == 'L' && c[1] >= '1' && c[1] <= '9' && !c[2]) ? c[1] - '0' : 0; }
static void fpl_build(View &v, int sub) {
  bbuild("FPL", v, sub);
  v.tgap = 3; v.pgfmt = v.n < 10 ? "%d/%2d" : "%d/%d";
  la_recolor(v);
  // the 1000.3 page draws a vertical rule for its waypoint options whenever a line is selected; the 1002 page its own
  bool had_opts = v.cells[3][21].ch == 'D';
  for (int i = v.ngfx - 1; i >= 0; i--)
    if (std::fabs(v.gfx[i].c1 - 17.9f) < 0.01f && v.gfx[i].c1 == v.gfx[i].c2) { for (int j = i; j < v.ngfx - 1; j++) v.gfx[j] = v.gfx[j + 1]; v.ngfx--; }
  if (FPL.n == 0) {
    TR(v, 4, "DISPATCH", C_W, true); PR(v, 5, "RTE");
    TR(v, 6, "COPY", C_W, true); PR(v, 7, "PLT RTE");
    TR(v, 8, "COPY", C_W, true); PR(v, 9, "CO RTE");
    if (xfill_avail("FPL")) PR(v, 11, "XFILL");
    return;
  }
  if (sel_line() && had_opts) {
    for (int r = 2; r <= 11; r++) for (int c = 18; c <= 24; c++) v.cells[r][c] = Cell();
    vline(v, 17.9, 2.4, 11);
    if (UI.del_armed) PRI(v, 3, "DEL"); else PR(v, 3, "DEL");
    PR(v, 5, "INFO"); PR(v, 7, "TUNE"); PR(v, 9, "OVFLY"); PR(v, 11, "OFFST");
  }
}
static void fpl_lsk(char s, int r, int sub) {
  if (FPL.n == 0 && s == 'R') {
    if (r == 2) { if (page_find("SBFPL")) goto_page("SBFPL"); else flash("NO DISPATCH RTE"); }
    else if (r == 3) goto_page("ROUTES");
    else if (r == 4) flash("NO CO ROUTES");
    else if (r == 5 && xfill_avail("FPL")) fms_xfill("FPL");
    return;
  }
  int sl = sel_line();
  int sk = sl ? (sub - 1) * 5 + sl : 0;
  if (sl && s == 'R' && sk >= 1 && sk <= FPL.n) {
    if (r == 3) { UI.cur = ""; goto_page("TUNE"); return; }
    if (r == 5) { UI.cur = ""; goto_page("SXTK"); return; }
  }
  blsk("FPL", s, r, sub);
}

// ---------------------------------------------------------------- FPL MENU 1/3 [108], 2/3 [114], 3/3 [130]
static int three() { return 3; }
static void fplmenu_build(View &v, int sub) {
  v.title = "FPL MENU";
  const char *m = CTX.fpl_mode.c();
  if (sub == 1) {
    PL(v, 3, "COMPRESSED", streq(m, "COMPRESSED") ? C_C : C_W); PR(v, 3, "STORE FPL");
    PL(v, 5, "CLEARANCE", streq(m, "CLEARANCE") ? C_C : C_W); if (xfill_avail("FPL")) PR(v, 5, "XFILL FPL");
    PL(v, 7, "PPOS TO WPT", streq(m, "PPOS") ? C_C : C_W); TR(v, 6, "REQUEST", C_W, true); PR(v, 7, "ATC RTE");
    PL(v, 9, "DEPART"); PR(v, 9, "ARRIVE");
    PL(v, 11, CTX.clr_armed ? "CONFIRM DEL" : "DELETE FPL", CTX.clr_armed ? C_Y : C_W); PR(v, 11, "RETURN");
    if (cur_is("store")) { L(v, 2, 14, "NAME"); FLD(v, 4, 18, "", C_G, "store", 7); }
  } else if (sub == 2) {
    PL(v, 3, "REF ALT"); PR(v, 3, CTX.inv_armed ? "CONFIRM INV" : "INVERT FPL", CTX.inv_armed ? C_Y : C_W);
    PL(v, 5, "WPT TO DEST", streq(m, "DEST") ? C_C : C_W); PR(v, 5, "TEMP COMP");
    PL(v, 7, "WPT DEFN", streq(m, "DEFN") ? C_C : C_W); PR(v, 7, "FLT LOG");
    PL(v, 9, "FPL WINDS"); PR(v, 9, "UNILINK RTE");
    PR(v, 11, "RETURN");
  } else {
    PL(v, 3, "FPL RNP/SPD"); PL(v, 5, "WPT FUEL"); PL(v, 7, "RAIM PRED"); PL(v, 9, "WPT TEMP");
    PR(v, 11, "RETURN");
  }
}
static void fpl_mode(const char *mm) { if (CTX.fpl_mode == mm) CTX.fpl_mode = "NORMAL"; else CTX.fpl_mode = mm; goto_page("FPL"); }
static void fplmenu_lsk(char s, int r, int sub) {
  if (sub == 1) {
    if (s == 'R' && r == 3) {
      // REQUEST ATC RTE: route clearance request to the CPDLC unit
      if (DL.cpdlc.empty()) flash("NO CPDLC CONNECTION");
      else if (cpdlc_downlink("REQUEST ROUTE CLEARANCE", "Y", -1)) flash("REQUEST SENT");
      return;
    }
    blsk("FPLMENU", s, r, 1);
  } else if (sub == 2) {
    if (s == 'L') {
      if (r == 1) { CTX.fpl_mode = "NORMAL"; goto_page("FPL"); }
      else if (r == 2) fpl_mode("DEST"); else if (r == 3) fpl_mode("DEFN");
      else if (r == 4) { if (page_find("FPLWIND")) goto_page("FPLWIND"); else flash("NO WIND DATA"); }
    } else {
      if (r == 1) {
        if (CTX.inv_armed) { CTX.inv_armed = false; const char *e = nullptr; if (!fpl_invert(&e)) flash("NO FPL"); else goto_page("FPL"); }
        else CTX.inv_armed = true;
      } else if (r == 2) { if (page_find("TEMPCOMP")) goto_page("TEMPCOMP"); }
      else if (r == 3) { if (page_find("FLTLOG")) goto_page("FLTLOG"); }
      else if (r == 4) goto_page("DL");
      else if (r == 5) goto_page("FPL");
    }
  } else {
    if (s == 'L') {
      if (r == 1) flash("NO RNP/SPD DATA");
      else if (r == 2) goto_page("WPTFUEL");
      else if (r == 3) { if (page_find("RAIMPRED")) goto_page("RAIMPRED"); }
      else if (r == 4) goto_page("WPTTEMP");
    } else if (r == 5) goto_page("FPL");
  }
}
static int fplmenu_fields(const char *id, int op, const char *b, const char **err) { return bfield("FPLMENU", id, op, b, err); }

// WPT FUEL [132], WPT TEMP [134]
typedef void (*PerWpt)(View &v, int r, int k, const Item &it, int col);
static void wpt_rows(View &v, int sub, PerWpt fn) {
  int l[MAXI]; int n = wpt_list(l);
  int ti = to_index(); if (!ti) ti = 1;
  for (int i = 1; i <= 5; i++) {
    int j = (sub - 1) * 5 + i;
    if (j > n) break;
    int k = l[j - 1], r = 1 + i * 2;
    const Item &it = IT(k);
    int col = k == ti ? C_M : C_G;
    T(v, r, 1, F("%d", k), C_W); if (k == ti) T(v, r, 2, ">", C_W);
    T(v, r, 4, it.w.id.c(), col);
    fn(v, r, k, it, col);
  }
}
static int wpt5_n() { return wpt_pages(5); }
static void wf_row(View &v, int r, int k, const Item &it, int col) {
  int ti = to_index(); if (!ti) ti = 1;
  if (k < ti) { TR(v, r, "-----", C_G); return; }
  double d = dist_along_to(k);
  double f = (has(d) && POS.gs > 50 && POS.ff > 0) ? POS.fob - d / POS.gs * POS.ff : NIL;
  TR(v, r, has(f) ? F("%d", (int)std::floor(f)) : "-----", col);
  int pk = prev_wpt_index(k);
  if (pk) {
    const Wpt &a = IT(pk).w;
    double c = norm360(gc_brg(a.lat, a.lon, it.w.lat, it.w.lon) - magvar_at(a.lat, a.lon));
    T(v, r - 1, 3, deg(c), col, true); TR(v, r - 1, F("%sNM", fmt_dist(gc_dist(a.lat, a.lon, it.w.lat, it.w.lon))), col, true, 15);
  }
}
static void wptfuel_build(View &v, int sub) { v.title = "WPT FUEL"; LR(v, 2, "KGS"); wpt_rows(v, sub, wf_row); }
static double g_isa = 0;
static void wt_row(View &v, int r, int, const Item &it, int col) {
  double a = has(it.alt.a1) ? it.alt.a1 : (has(FPL.crz) ? FPL.crz : POS.alt);
  double t = (a < 36089 ? 15 - 1.98 * a / 1000 : -56.5) + g_isa;
  T(v, r, 16, "(M)", C_G, true); TR(v, r, F("%d", (int)std::floor(t + 0.5)), col);
}
static void wpttemp_build(View &v, int sub) {
  v.title = "WPT TEMP";
  L(v, 2, 18, "OAT"); LR(v, 2, F("%cC", DEG));
  g_isa = isa_dev();
  wpt_rows(v, sub, wt_row);
}

// ---------------------------------------------------------------- PERF 1/2 [135], MAN PERF 2/2 [136]
struct VF { const char *id, *lab; int row; };
static const VF VFIELDS[4] = {{"v1", "V1", 5}, {"vr", "VR", 7}, {"v2", "V2", 9}, {"vref", "VREF", 11}};
static double *vsp(const char *id) {
  if (streq(id, "v1")) return &FUELD.v1; if (streq(id, "vr")) return &FUELD.vr; if (streq(id, "v2")) return &FUELD.v2;
  if (streq(id, "vref")) return &FUELD.vref; if (streq(id, "toepr")) return &FUELD.toepr; if (streq(id, "mctepr")) return &FUELD.mctepr;
  return nullptr;
}
static void perf_build(View &v, int sub) {
  if (sub == 1) {
    bbuild("PERF", v, sub);
    v.title = "PERF"; v.tgap = 1;
    for (int r = 1; r <= 11; r++) for (int c = 1; c <= 24; c++) { Cell &e = v.cells[r][c]; if (e.ch && e.small && e.col == C_W) e.col = C_LA; }
  } else {
    v.title = "MAN PERF";
    T(v, 2, 1, F("TU154%s", sw_acft()), C_G);
    for (const VF &f : VFIELDS) {
      double x = *vsp(f.id);
      L(v, f.row - 1, 1, f.lab);
      FLD(v, f.row, 1, has(x) ? F("%d", (int)x) : "---", C_G, f.id, 3);
      if (has(x)) T(v, f.row, 4, "KTS(M)", C_G, true);
    }
    LR(v, 4, "T/O EPR"); T(v, 5, 13, "(M)", C_G, true); FLD(v, 5, 21, has(FUELD.toepr) ? F("%.2f", FUELD.toepr) : "-.--", C_G, "toepr", 4);
    LR(v, 6, "MCT EPR"); T(v, 7, 13, "(M)", C_G, true); FLD(v, 7, 21, has(FUELD.mctepr) ? F("%.2f", FUELD.mctepr) : "-.--", C_G, "mctepr", 4);
    PR(v, 11, "MAN SEL");
  }
}
static void perf_lsk(char s, int r, int sub) {
  if (sub != 2) { blsk("PERF", s, r, sub); return; }
  if (s == 'L' && r >= 2) set_cursor(VFIELDS[r - 2].id);
  else if (s == 'R' && r == 2) set_cursor("toepr");
  else if (s == 'R' && r == 3) set_cursor("mctepr");
  else if (s == 'R' && r == 5) flash("MANUAL V SPEEDS SELECTED");
}
static int perf_fields(const char *id, int op, const char *b, const char **err) {
  double *p = vsp(id);
  if (!p) return bfield("PERF", id, op, b, err);
  if (op == FE_HAS) return 1;
  if (op == FE_PM) return -1;
  bool epr = streq(id, "toepr") || streq(id, "mctepr");
  if (!epr && (!*b || streq(b, "0"))) { *p = NIL; return 1; }
  double x = tonum(b);
  if (epr) { if (isnil(x) || x < 1 || x > 3) { *err = "INVALID ENTRY"; return 0; } *p = x; }
  else { if (isnil(x) || x < 80 || x > 250) { *err = "INVALID ENTRY"; return 0; } *p = std::floor(x); }
  save_request(); return 1;
}
// PERF MENU 1/2 2/2 [137, 139], SPD LIM [138], ETP/PNR [140]
static const char *spdlim_txt(const int *x) { int s = x[0] ? x[0] : 250, a = x[0] ? x[1] : 10000; return F("%d/%d", s, a); }
static void perfmenu_build(View &v, int sub) {
  v.title = "PERF MENU";
  if (sub == 1) {
    T(v, 2, 1, F("TU154%s", sw_acft()), C_G);
    PL(v, 3, "SPD LIM");
    bool f = SETTINGS.temp_f;
    PR(v, 3, f ? F("C%c", DEG) : F("F%c", DEG)); T(v, 5, 19, "ON", C_LA, true); TR(v, 5, f ? F("F%c", DEG) : F("C%c", DEG), C_G);
    PL(v, 11, "ETP/PNR"); PR(v, 11, "RETURN");
  } else {
    L(v, 2, 1, "SPD DECEL"); FLD(v, 3, 1, F("%.2f", nz(SETTINGS.spd_decel, 1.0)), C_G, "decel", 4); T(v, 3, 6, "KT/SEC", C_G, true);
    LR(v, 2, "SPD LIM"); TR(v, 3, spdlim_txt(SETTINGS.spd_lim), C_G);
    L(v, 4, 1, "TRANS ALT"); FLD(v, 5, 1, F("%d", (int)FPL.ta), C_G, "ta", 5);
    PR(v, 11, "RETURN");
  }
}
static void perfmenu_lsk(char s, int r, int sub) {
  if (sub == 1) {
    if (s == 'L' && r == 1) goto_page("SPDLIM");
    else if (s == 'R' && r == 1) { SETTINGS.temp_f = !SETTINGS.temp_f; save_request(); }
    else if (s == 'L' && r == 5) goto_page("ETPPNR");
    else if (s == 'R' && r == 5) goto_page("PERF");
  } else {
    if (s == 'L' && r == 1) set_cursor("decel"); else if (s == 'L' && r == 2) set_cursor("ta"); else if (s == 'R' && r == 5) goto_page("PERF");
  }
}
static int perfmenu_fields(const char *id, int op, const char *b, const char **err) {
  if (streq(id, "ta")) return bfield("PERFMENU", id, op, b, err);
  if (!streq(id, "decel")) return op == FE_HAS ? 0 : -1;
  if (op == FE_HAS) return 1;
  if (op == FE_PM) return -1;
  double x = tonum(b); if (isnil(x) || x < 0.25 || x > 5) { *err = "INVALID ENTRY"; return 0; }
  SETTINGS.spd_decel = x; save_request(); return 1;
}
static bool parse_spdlim(const char *b, int *out) {
  const char *sl = std::strchr(b, '/'); if (!sl || sl == b || !sl[1]) return false;
  for (const char *p = b; p < sl; p++) if (*p < '0' || *p > '9') return false;
  for (const char *p = sl + 1; *p; p++) if (*p < '0' || *p > '9') return false;
  int s = std::atoi(b), a = std::atoi(sl + 1);
  if (s < 100 || s > 400 || a < 1000 || a > 45000) return false;
  out[0] = s; out[1] = a; return true;
}
static void spdlim_build(View &v, int) {
  v.title = "SPD LIM";
  LR(v, 2, "SPD CSTR"); TR(v, 3, F("%c%s", ARR_D, spdlim_txt(SETTINGS.spd_cstr)), C_G);
  T(v, 5, 12, "VMAX", C_LA, true); PR(v, 5, SETTINGS.vmax ? "DISABLE" : "ENABLE");
  L(v, 7, 1, "CLB"); L(v, 8, 1, "SPD LIM"); FLD(v, 9, 1, F("%c%s", ARR_D, spdlim_txt(SETTINGS.clb_lim)), C_G, "clb", 10);
  LR(v, 7, "DES"); LR(v, 8, "SPD LIM");
  Str<16> d; d.fmt("%c%s", ARR_D, spdlim_txt(SETTINGS.spd_lim));
  FLD(v, 9, 25 - slen(d.c()), d.c(), C_G, "des", slen(d.c()));
  PR(v, 11, "RETURN");
}
static void spdlim_lsk(char s, int r, int) {
  if (s == 'R' && r == 2) { SETTINGS.vmax = !SETTINGS.vmax; save_request(); }
  else if (s == 'L' && r == 4) set_cursor("clb"); else if (s == 'R' && r == 4) set_cursor("des");
  else if (s == 'R' && r == 5) go_back();
}
static int spdlim_fields(const char *id, int op, const char *b, const char **err) {
  bool clb = streq(id, "clb"), des = streq(id, "des");
  if (op == FE_HAS) return clb || des;
  if (!clb && !des) return -1;
  if (op == FE_PM) return -1;
  int x[2]; if (!parse_spdlim(b, x)) { *err = "INVALID ENTRY"; return 0; }
  int *t = clb ? SETTINGS.clb_lim : SETTINGS.spd_lim; t[0] = x[0]; t[1] = x[1];
  save_request(); return 1;
}
static void etp_build(View &v, int) {
  v.title = "ETP/PNR";
  L(v, 2, 9, "DTO"); L(v, 2, 15, "DTO"); LR(v, 2, "FUEL");
  L(v, 3, 9, "TIME"); L(v, 3, 15, "DIST"); LR(v, 3, "OVHD");
  L(v, 4, 17, "NM"); LR(v, 4, "KGS");
  for (int i = 1; i <= 4; i++) {
    int r = 3 + i * 2;
    L(v, r - 1, 1, F("ARPT%d", i));
    const Wpt *a = CTX.etp_has[i - 1] ? &CTX.etp[i - 1] : nullptr;
    FLD(v, r, 1, a ? a->id.c() : "----", C_G, F("e%d", i), 4);
    if (a) {
      double d = gc_dist(POS.lat, POS.lon, a->lat, a->lon);
      double gs = std::fmax(std::fmax(POS.gs, POS.tas), 100);
      double tmin = d / gs * 60;
      T(v, r, 8, hplus(tmin), C_G); TR(v, r, F("%d", (int)std::floor(d + 0.5)), C_G, false, 18);
      TR(v, r, F("%d", (int)std::floor(POS.fob - POS.ff * tmin / 60)), C_G);
    }
  }
}
static void etp_lsk(char s, int r, int) { if (s == 'L' && r >= 2) set_cursor(F("e%d", r - 1)); }
static int etp_fields(const char *id, int op, const char *b, const char **err) {
  int i = idx_of(id, 'e'); if (i > 4) i = 0;
  if (op == FE_HAS) return i != 0;
  if (!i || op == FE_PM) return -1;
  if (!*b) { CTX.etp_has[i - 1] = false; return 1; }
  Wpt a; if (!get_airport(b, &a)) { *err = "NOT IN DATA BASE"; return 0; }
  CTX.etp[i - 1] = a; CTX.etp_has[i - 1] = true; return 1;
}

// ---------------------------------------------------------------- TUNE [145]: control window in the centre (brown frame)
static void tune_open() { const Page *p = B("TUNE"); if (p && p->open) p->open(); }
static int tune_fields(const char *id, int op, const char *b, const char **err) { return bfield("TUNE", id, op, b, err); }
static void tune_build(View &v, int) {
  v.title = "TUNE"; v.tgap = 3;
  // the 1000.3 page draws the window contents; take its data, place it in the 1002 layout
  static View tmp; tmp.clear(); bbuild("TUNE", tmp, 1);
  int r0 = XT.tune.radio; if (r0 < 1 || r0 > 2) r0 = 1;
  PL(v, 3, "COM 1"); PR(v, 3, "COM 2");
  PR(v, 9, "RCL"); PR(v, 11, "RTN");
  frame(v, 6.85, 2.15, 17.9, 10.85);
  T(v, 3, 10, F("COM %d", r0), C_G);
  char act[8]; for (int c = 8; c <= 14; c++) { char ch = tmp.cells[3][c].ch; act[c - 8] = ch ? ch : ' '; } act[7] = 0;
  T(v, 5, 8, "ACT", C_G, true);
  FLD(v, 5, 11, act, C_W, "act", 7);
  T(v, 6, 8, "RCL", C_W, true); T(v, 6, 11, tune_fmt(SETTINGS.tune_rcl[r0 - 1]), C_C, true);
  for (int i = 1; i <= 4; i++) {
    T(v, 6 + i, 9, F("%d", i), C_W, true);
    FLD(v, 6 + i, 11, tune_fmt(SETTINGS.tune_pre[r0 - 1][i - 1]), C_C, F("p%d", i), 7);
  }
}
static void tune_lsk(char s, int r, int) {
  if (r == 1) blsk("TUNE", s, 1, 1);
  else if (s == 'R' && r == 4) blsk("TUNE", 'L', 2, 1);
  else if (s == 'R' && r == 5) go_back();
  else if (s == 'L' && r == 2) set_cursor("act");
}

// ---------------------------------------------------------------- sensor status: GPS1 [294], ADC1 [280], VOR [284], DME [281]
static void gps_build(View &v, int) {
  v.title = "GPS1";
  bool ok = POS.valid && !SETTINGS.gps_desel;
  L(v, 2, 1, "GPS"); T(v, 2, 8, SETTINGS.gps_desel ? "NAV (D)" : (POS.valid ? "NAV" : "FAIL"), SETTINGS.gps_desel ? C_W : C_G);
  LR(v, 2, "ADDRESS"); TR(v, 3, "-----", C_G);
  L(v, 3, 1, "EPU"); T(v, 3, 8, ok ? "0.1" : "-.-", C_G);
  L(v, 4, 1, "#SATS"); T(v, 4, 8, ok ? "09" : "00", C_G); LR(v, 4, "DATA"); TR(v, 5, "----", C_G);
  L(v, 5, 1, "INTEG"); T(v, 5, 8, ok ? "RAIM" : "NONE", C_G);
  L(v, 6, 1, "HIL"); T(v, 6, 8, ok ? "0.07" : "-.--", C_G); T(v, 6, 12, "NM", C_G, true);
  L(v, 7, 1, "HDOP"); T(v, 7, 8, "0.90", C_G);
  L(v, 8, 1, "VDOP"); T(v, 8, 8, "1.30", C_G);
  L(v, 9, 1, "273"); T(v, 9, 8, "062580", C_G); PR(v, 9, SETTINGS.gps_desel ? "SELECT GPS" : "DESEL GPS");
  L(v, 10, 1, "277"); T(v, 10, 8, "000000", C_G);
  L(v, 11, 1, "VER"); T(v, 11, 8, "0001", C_G); PR(v, 11, "RETURN");
}
static void gps_lsk(char s, int r, int) {
  if (s == 'R' && r == 4) { SETTINGS.gps_desel = !SETTINGS.gps_desel; save_request(); if (SETTINGS.gps_desel) msg_add("GPS 1 DESELECT", 1); }
  else if (s == 'R' && r == 5) goto_page("DATA", 2, true);
}
// XFILL (dual FMS): TAS / SAT / ALT from the other side's ADC, marked (XFL); LOCAL returns to the own ADC
static void adc_build(View &v, int) {
  bool xfl = CTX.adc_xfl && fms_dual();
  v.title = xfl ? "ADC2" : "ADC1";
  L(v, 2, 3, "STATUS"); T(v, 2, 10, xfl ? "XFILL" : "NORMAL", C_G, true);
  if (!xfl) { LR(v, 2, "IAS"); TR(v, 3, F("%.1f", sim("sim/cockpit2/gauges/indicators/airspeed_kts_pilot")), C_G); }
  L(v, 4, 1, "TAS"); if (!xfl) LR(v, 4, "MACH");
  const char *xs = xfl ? "(XFL)" : "";
  T(v, 5, 1, F("%d%s", (int)std::floor(POS.tas + 0.5), xs), C_G); if (!xfl) TR(v, 5, F("%.3f", POS.mach), C_G);
  L(v, 6, 1, "BARO ALT"); LR(v, 6, "SAT");
  T(v, 7, 1, F("%d%s", (int)std::floor(POS.alt + 0.5), xs), C_G); TR(v, 7, F("%+03d%s", (int)std::floor(POS.sat + 0.5), xs), C_G);
  double pa = sim("sim/flightmodel2/position/pressure_altitude"); if (!(pa == pa)) pa = POS.alt;
  L(v, 8, 1, "PRESS ALT"); TR(v, 8, F("ISA%+03d", (int)std::floor(isa_dev() + 0.5)), C_G);
  T(v, 9, 1, F("%d", (int)std::floor(pa + 0.5)), C_G); if (!xfl) PR(v, 9, "SELECT ADC");
  PL(v, 11, xfl ? "LOCAL" : "XFILL"); PR(v, 11, "RETURN");
}
static void adc_lsk(char s, int r, int) {
  bool xfl = CTX.adc_xfl && fms_dual();
  if (s == 'R' && r == 5) goto_page("DATA", 2, true);
  else if (s == 'R' && r == 4 && !xfl) flash("ADC1 SELECTED");
  else if (s == 'L' && r == 5) { if (!fms_dual()) flash("XFILL NOT CONFIGURED"); else CTX.adc_xfl = !CTX.adc_xfl; }
}
// tuned navaid of NAV receiver n: ident, radial from the station, distance (station looked up by frequency, 10 s cache)
struct Tuned { int f = 0; bool has = false; char id[8] = ""; double lat = 0, lon = 0, t = -1e9; double rad = NIL, dist = NIL; };
static Tuned g_tuned[2];
static const Tuned &tuned(int n) {
  Tuned &c = g_tuned[n - 1];
  int f = (int)sim(n == 1 ? "sim/cockpit2/radios/actuators/nav1_frequency_hz" : "sim/cockpit2/radios/actuators/nav2_frequency_hz");
  if (c.f != f || c.t + 10 < POS.zulu || c.t > POS.zulu) {
    c.f = f; c.has = false; c.id[0] = 0; c.t = POS.zulu;
    double la = POS.lat, lo = POS.lon;
    int ref = navdb::find(nullptr, nullptr, &la, &lo, &f, navdb::T_VOR);
    if (ref >= 0) { const navdb::Rec *r = navdb::rec(ref); if (r && r->id[0]) { std::snprintf(c.id, sizeof c.id, "%s", r->id); c.lat = r->lat; c.lon = r->lon; c.has = true; } }
  }
  double b = sim(n == 1 ? "sim/cockpit2/radios/indicators/nav1_bearing_deg_mag" : "sim/cockpit2/radios/indicators/nav2_bearing_deg_mag");
  double d = sim(n == 1 ? "sim/cockpit2/radios/indicators/nav1_dme_distance_nm" : "sim/cockpit2/radios/indicators/nav2_dme_distance_nm");
  c.rad = c.has ? norm360((b == b ? b : 0) + 180) : NIL;
  c.dist = c.has ? gc_dist(POS.lat, POS.lon, c.lat, c.lon) : d;
  return c;
}
static void vor_build(View &v, int) {
  v.title = "VOR";
  const Tuned &t = tuned(1);
  L(v, 2, 3, "STATUS"); T(v, 2, 10, t.has ? "NORMAL" : "NO DATA", t.has ? C_G : C_Y, true);
  PR(v, 3, "BACKUP"); TR(v, 4, "NVD", C_W, true); PR(v, 5, "INHBT");
  L(v, 5, 1, "IDENT"); T(v, 5, 9, t.has ? t.id : "---", C_G);
  L(v, 7, 1, "FREQ"); T(v, 7, 9, F("%.2f", t.f / 100.0), C_G); PR(v, 7, "TEST");
  L(v, 9, 1, "RADIAL"); T(v, 9, 9, has(t.rad) ? F("%.1f", t.rad) : "---.-", C_G); PR(v, 9, "SELECT VOR");
  L(v, 11, 1, "DIST"); TR(v, 11, has(t.dist) ? F("%.1f", t.dist) : "--.-", C_G, false, 12); PR(v, 11, "RETURN");
}
static void sens_lsk(char s, int r, int) { if (s == 'R' && r == 5) goto_page("DATA", 2, true); else if (s == 'R') flash("NOT AVAILABLE"); }
static void dme_build(View &v, int) {
  v.title = "DME";
  L(v, 2, 5, "STATUS"); T(v, 2, 13, "NORMAL", C_G, true);
  T(v, 3, 5, "BACKUP", C_G); T(v, 3, 12, "IN USE", C_G);
  PR(v, 3, "RRS");
  for (int n = 1; n <= 2; n++) {
    const Tuned &t = tuned(n);
    if (t.has) { T(v, 3 + n, 7, t.id, C_G, true); TR(v, 3 + n, F("%.1f", nz(t.dist)), C_G, true, 17); }
  }
  PR(v, 5, "NVD"); TR(v, 6, "INHBT", C_W);
  L(v, 9, 1, "MAN DME"); PR(v, 9, "SELECT DME");
  L(v, 11, 1, "MAN DME"); T(v, 11, 9, "----", C_G); PR(v, 11, "RETURN");
}

// ---------------------------------------------------------------- LANDING 1/2 [236]
static void landing_build(View &v, int sub) {
  if (sub != 1) { bbuild("LANDING", v, sub); v.title = "LANDING"; return; }
  v.title = "LANDING";
  L(v, 3, 1, "TIME"); L(v, 3, 7, "TAKEOFF"); T(v, 3, 15, hhmm(PERF.takeoff_z), C_G); T(v, 3, 21, "UTC", C_LA, true);
  L(v, 4, 7, "LANDING"); T(v, 4, 15, hhmm(PERF.land_z), C_G);
  L(v, 5, 7, "TOTAL"); TR(v, 5, hplus(PERF.airborne_t / 60), C_G, false, 19);
  double init = has(FUELD.start_fob) ? FUELD.start_fob : POS.fob;
  L(v, 7, 1, "FUEL"); L(v, 7, 7, "INITIAL"); TR(v, 7, F("%d", (int)std::floor(init)), C_G, false, 19);
  L(v, 8, 7, "ONBOARD"); TR(v, 8, F("%d", (int)std::floor(POS.fob)), C_G, false, 19);
  L(v, 9, 7, "USED"); TR(v, 9, F("%d", (int)std::floor(PERF.used != 0 ? PERF.used : init - POS.fob)), C_G, false, 19); T(v, 9, 21, "KGS", C_LA, true);
}

// ---------------------------------------------------------------- UNILINK + CPDLC over the Hoppie network
static int cp_msgs(const DlMsg **out, int max) {   // newest first, as DL.inbox
  int n = 0; for (int i = 0; i < DL.ninbox && n < max; i++) if (DL.inbox[i].type == "cpdlc") out[n++] = &DL.inbox[i];
  return n;
}
static int cp_open_n() { int n = 0; for (int i = 0; i < DL.ninbox; i++) if (cpdlc_open(DL.inbox[i])) n++; return n; }
static const char *cp_status(int *col) {
  if (!DL.cpdlc.empty()) { *col = C_G; return "CONNECTED"; }
  if (!DL.cpdlc_pending.empty()) { *col = C_C; return "LOGON SENT"; }
  if (!DL.enabled) { *col = C_Y; return "DATALINK OFF"; }
  if (DL.logon.empty()) { *col = C_Y; return "NO LOGON CODE"; }
  if (DL.callsign.empty()) { *col = C_Y; return "NO FLT ID"; }
  *col = C_W; return "NOT CONNECTED";
}
static const char *cp_send_check() {
  if (!DL.enabled) return "DATALINK OFF";
  if (DL.logon.empty()) return "NO LOGON CODE";
  if (DL.callsign.empty()) return "NO FLT ID";
  return nullptr;
}
static void dl_build(View &v, int sub) { bbuild("DL", v, sub); PL(v, 9, "CPDLC"); }
static void dl_lsk(char s, int r, int sub) { if (s == 'L' && r == 4) { goto_page("CPDLC"); return; } blsk("DL", s, r, sub); }
static int dl_n() { const Page *p = B("DL"); return (p && p->n) ? p->n() : 1; }
static void dl_open() { const Page *p = B("DL"); if (p && p->open) p->open(); }
static int dl_fields(const char *id, int op, const char *b, const char **err) { return bfield("DL", id, op, b, err); }

static void cpdlc_open_pg() { CTX.cp_off_armed = false; }
static void cpdlc_build(View &v, int) {
  v.title = "CPDLC"; v.nopage = true;
  const char *stn = !CTX.cp_stn.empty() ? CTX.cp_stn.c() : (DL.cpdlc.empty() && !DL.cpdlc_pending.empty()) ? DL.cpdlc_pending.c() : nullptr;
  L(v, 2, 1, "LOGON TO"); FLD(v, 3, 1, stn ? stn : "----", C_G, "stn", 4);
  LR(v, 2, "FLT ID"); TR(v, 3, !DL.callsign.empty() ? DL.callsign.c() : "--------", C_G);
  L(v, 4, 1, "CURRENT ATC"); T(v, 5, 1, !DL.cpdlc.empty() ? DL.cpdlc.c() : "----", !DL.cpdlc.empty() ? C_G : C_D);
  if (!DL.cpdlc.empty() && !DL.cpdlc_name.empty()) { int cl = slen(DL.cpdlc.c()); T(v, 5, 2 + cl, sub_s(DL.cpdlc_name.c(), 1, 22 - cl), C_G, true); }
  L(v, 6, 1, "NEXT ATC"); T(v, 7, 1, !DL.cpdlc_next.empty() ? DL.cpdlc_next.c() : "----", !DL.cpdlc_next.empty() ? C_C : C_D);
  int sc; const char *st = cp_status(&sc);
  LR(v, 6, "STATUS"); TR(v, 7, st, sc);
  int n = cp_open_n();
  if (n > 0) TR(v, 8, F("%d OPEN", n), C_Y, true);
  PL(v, 9, "ATC REQUEST"); PR(v, 9, "ATC LOG");
  if (!DL.cpdlc.empty()) { if (CTX.cp_off_armed) PL(v, 11, "CONFIRM LOGOFF", C_Y); else PL(v, 11, "LOGOFF"); }
  else PL(v, 11, "LOGON", !DL.cpdlc_pending.empty() ? C_GR : C_W);
  PR(v, 11, "RETURN");
}
static void cpdlc_lsk(char s, int r, int) {
  bool armed = CTX.cp_off_armed;
  CTX.cp_off_armed = false;
  if (s == 'L' && r == 1) set_cursor("stn");
  else if (s == 'L' && r == 4) goto_page("CPDLCREQ");
  else if (s == 'R' && r == 4) goto_page("CPDLCLOG");
  else if (s == 'L' && r == 5) {
    if (!DL.cpdlc.empty()) { if (armed) { cpdlc_logoff(); flash("CPDLC LOGOFF"); } else CTX.cp_off_armed = true; }
    else if (!DL.cpdlc_pending.empty()) flash("LOGON IN PROGRESS");
    else {
      const char *why = cp_send_check();
      if (why) flash(why);
      else if (CTX.cp_stn.empty()) flash("ENTER ATC UNIT");
      else if (cpdlc_logon(CTX.cp_stn.c())) { static Str<24> m; m.fmt("LOGON SENT %s", CTX.cp_stn.c()); flash(m.c()); }
    }
  } else if (s == 'R' && r == 5) goto_page("DL");
}
static int cpdlc_fields(const char *id, int op, const char *b, const char **err) {
  if (!streq(id, "stn")) return op == FE_HAS ? 0 : -1;
  if (op == FE_HAS) return 1;
  if (op == FE_PM) return -1;
  if (!alnum_s(b) || slen(b) > 8) { *err = "INVALID ENTRY"; return 0; }
  CTX.cp_stn = b; return 1;
}
// ATC REQUEST: the elements entered are sent as one request (response required); CLEAR empties the page
static const char *cp_compose(bool *req) {
  static Str<240> s; s = ""; *req = false;
  if (has(CTX.cpr_alt)) {
    double a = CTX.cpr_alt;
    s.fmt("REQUEST %s TO %s%s", a > POS.alt ? "CLIMB" : "DESCENT", fmt_alt(a, FPL.ta), a < FPL.ta ? " FT" : ""); *req = true;
  }
  if (!CTX.cpr_dto.empty()) { if (!s.empty()) s += " "; s += "REQUEST DIRECT TO "; s += CTX.cpr_dto.c(); *req = true; }
  if (!CTX.cpr_spd.empty()) { if (!s.empty()) s += " "; s += "REQUEST "; s += CTX.cpr_spd.c(); *req = true; }
  if (*req && !CTX.cpr_due.empty()) {
    const char *d = CTX.cpr_due == "WEATHER" ? "DUE TO WEATHER" : CTX.cpr_due == "A/C PERF" ? "DUE TO AIRCRAFT PERFORMANCE" : nullptr;
    if (d) { if (!s.empty()) s += " "; s += d; }
  }
  if (!CTX.cpr_free.empty()) { if (!s.empty()) s += " "; s += CTX.cpr_free.c(); }
  return s.c();
}
static void cpr_build(View &v, int) {
  v.title = "ATC REQUEST"; v.nopage = true;
  L(v, 2, 1, "ALTITUDE"); FLD(v, 3, 1, has(CTX.cpr_alt) ? fmt_alt(CTX.cpr_alt, FPL.ta) : "-----", C_G, "alt", 5);
  LR(v, 2, "SPEED"); FLD(v, 3, 1, !CTX.cpr_spd.empty() ? CTX.cpr_spd.c() : "---", C_G, "spd", 4, true);
  L(v, 4, 1, "DIRECT TO"); FLD(v, 5, 1, !CTX.cpr_dto.empty() ? CTX.cpr_dto.c() : "-----", C_G, "dto", 7);
  L(v, 6, 1, "FREE TEXT"); FLD(v, 7, 1, !CTX.cpr_free.empty() ? CTX.cpr_free.c() : "-----", C_G, "free", 22);
  L(v, 8, 1, "DUE TO"); PL(v, 9, !CTX.cpr_due.empty() ? CTX.cpr_due.c() : "-----", !CTX.cpr_due.empty() ? C_C : C_W);
  bool req; const char *txt = cp_compose(&req);
  if (*txt) T(v, 10, 1, sub_s(txt, 1, 24), C_C, true);
  PR(v, 9, "SEND", (!DL.cpdlc.empty() && *txt) ? C_W : C_GR);
  PL(v, 11, "CLEAR"); PR(v, 11, "RETURN");
}
static void cpr_lsk(char s, int r, int) {
  if (s == 'L' && r == 1) set_cursor("alt");
  else if (s == 'R' && r == 1) set_cursor("spd");
  else if (s == 'L' && r == 2) set_cursor("dto");
  else if (s == 'L' && r == 3) set_cursor("free");
  else if (s == 'L' && r == 4) CTX.cpr_due = CTX.cpr_due.empty() ? "WEATHER" : CTX.cpr_due == "WEATHER" ? "A/C PERF" : "";
  else if (s == 'R' && r == 4) {
    bool req; const char *txt = cp_compose(&req);
    if (!*txt) flash("NO REQUEST");
    else if (DL.cpdlc.empty()) flash("NO CPDLC CONNECTION");
    else if (cpdlc_downlink(txt, req ? "Y" : "N", -1)) { cpr_clear(); flash("REQUEST SENT"); }
  } else if (s == 'L' && r == 5) { cpr_clear(); UI.cur = ""; UI.buf = ""; }
  else if (s == 'R' && r == 5) go_back();
}
static int cpr_fields(const char *id, int op, const char *b, const char **err) {
  bool alt = streq(id, "alt"), spd = streq(id, "spd"), dto = streq(id, "dto"), fr = streq(id, "free");
  if (op == FE_HAS) return alt || spd || dto || fr;
  if (!(alt || spd || dto || fr) || op == FE_PM) return -1;
  if (alt) { double a = parse_alt(b); if (isnil(a) || a > 60000) { *err = "INVALID ENTRY"; return 0; } CTX.cpr_alt = a; return 1; }
  if (spd) {
    // M.78 / .78 / M78 -> "M.78"; 100..450 -> "nnn KT"
    const char *p = b; bool mach = false;
    if (*p == 'M') { mach = true; p++; }
    if (*p == '.') { mach = true; p++; }
    int nd = 0; while (p[nd] >= '0' && p[nd] <= '9') nd++;
    if (p[nd]) { *err = "INVALID ENTRY"; return 0; }
    if (mach && nd == 2) { CTX.cpr_spd.fmt("M.%s", p); return 1; }
    if (!mach && nd == 3) { int k = std::atoi(p); if (k >= 100 && k <= 450) { CTX.cpr_spd.fmt("%d KT", k); return 1; } }
    *err = "INVALID ENTRY"; return 0;
  }
  if (dto) { if (!alnum_s(b) || slen(b) > 7) { *err = "INVALID ENTRY"; return 0; } CTX.cpr_dto = b; return 1; }
  char t[32]; trim(b, t, sizeof t);
  if (!*t) { CTX.cpr_free = ""; return 1; }
  CTX.cpr_free = sub_s(t, 1, 22); return 1;
}
// ATC LOG: CPDLC messages, newest first, four per page
static int cplog_n() { static const DlMsg *l[40]; int n = cp_msgs(l, 40); int p = (n + 3) / 4; return p < 1 ? 1 : p; }
static void cplog_build(View &v, int sub) {
  v.title = "ATC LOG";
  static const DlMsg *l[40]; int n = cp_msgs(l, 40);
  for (int i = 1; i <= 4; i++) {
    int j = (sub - 1) * 4 + i;
    if (j > n) break;
    const DlMsg &m = *l[j - 1];
    int r = LSKROW[i];
    const char *st = nullptr; int sc = C_C;
    bool dn = m.dir == "DN";
    if (dn) { if (!m.reply.empty()) st = m.reply.c(); else if (m.cp.has && m.cp.ra == "Y") { st = "OPEN"; sc = C_W; } }
    else if (cpdlc_open(m)) { st = m.standby ? "STBY" : "OPEN"; sc = C_Y; }
    else if (!m.answered.empty()) st = m.answered.c();
    Str<24> stc; if (st) stc = st;
    T(v, r - 1, 1, sub_s(F("%s %s %s", hhmm(m.time), dn ? "DN" : "UP", m.from.c()), 1, 16), C_LA, true);
    if (st) TR(v, r - 1, sub_s(stc.c(), 1, 8), sc, true);
    V_put(v, r, 1, F("%c%s", dn ? ARR_R : ARR_L, sub_s(m.text.c(), 1, 23)), m.new_ ? C_Y : (dn ? C_C : C_G));
  }
  if (n == 0) TC(v, 5, "NO CPDLC MESSAGES", C_W);
  PR(v, 11, "RETURN");
}
static void cplog_lsk(char s, int r, int sub) {
  if (s == 'R' && r == 5) { goto_page("CPDLC"); return; }
  static const DlMsg *l[40]; int n = cp_msgs(l, 40);
  int j = (sub - 1) * 4 + r;
  if (r <= 4 && j <= n) { CTX.dlm = l[j - 1]->seq; CTX.dlm_ret = l[j - 1]->seq; CTX.dlm_ret_page = "CPDLCLOG"; CTX.dlm_ret_sub = sub; goto_page("DLMSG"); }
}
// message page opened from the ATC LOG: RETURN goes back there
static void dlmsg_lsk(char s, int r, int sub) {
  if (s == 'R' && r == 5 && CTX.dlm_ret && CTX.dlm_ret == CTX.dlm) { CTX.cp_armed = 0; CTX.dlm_ret = 0; goto_page(CTX.dlm_ret_page.c(), CTX.dlm_ret_sub, true); return; }
  blsk("DLMSG", s, r, sub);
}

static const Page PB[] = {
  {"NAVMENU", nullptr, navmenu_build, navmenu_lsk, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr},
  {"SYNC", nullptr, sync_build, sync_lsk, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr},
  {"MAPDISP", nullptr, mapdisp_build, mapdisp_lsk, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr},
  {"VNAV", two, vnav_build, vnav_lsk, nullptr, "VNAVMENU", nullptr, nullptr, nullptr, nullptr, nullptr, vnav_fields},
  {"VTO", vto_n, vto_build, vto_lsk, vto_open, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, vto_fields},
  {"VNAVMENU", nullptr, vnavmenu_build, vnavmenu_lsk, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, vnavmenu_fields},
  {"DTO", dto_n, dto_build, dto_lsk, dto_open, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, dto_fields},
  {"DIVERT", divert_n, divert_build, divert_lsk, divert_open, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, divert_fields},
  {"LIST", list_n, list_build, list_lsk, list_open, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, list_fields},
  {"FPLMENU", three, fplmenu_build, fplmenu_lsk, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, fplmenu_fields},
  {"WPTFUEL", wpt5_n, wptfuel_build, nullptr, nullptr, "FPLMENU", nullptr, nullptr, nullptr, nullptr, nullptr, nullptr},
  {"WPTTEMP", wpt5_n, wpttemp_build, nullptr, nullptr, "FPLMENU", nullptr, nullptr, nullptr, nullptr, nullptr, nullptr},
  {"PERF", two, perf_build, perf_lsk, nullptr, "PERFMENU", nullptr, nullptr, nullptr, nullptr, nullptr, perf_fields},
  {"PERFMENU", two, perfmenu_build, perfmenu_lsk, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, perfmenu_fields},
  {"SPDLIM", nullptr, spdlim_build, spdlim_lsk, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, spdlim_fields},
  {"ETPPNR", nullptr, etp_build, etp_lsk, nullptr, "PERFMENU", nullptr, nullptr, nullptr, nullptr, nullptr, etp_fields},
  {"TUNE", nullptr, tune_build, tune_lsk, tune_open, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, tune_fields},
  {"GPSSTAT", nullptr, gps_build, gps_lsk, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr},
  {"ADCSTAT", nullptr, adc_build, adc_lsk, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr},
  {"VORSTAT", nullptr, vor_build, sens_lsk, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr},
  {"DMESTAT", nullptr, dme_build, sens_lsk, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr},
  {"CPDLC", nullptr, cpdlc_build, cpdlc_lsk, cpdlc_open_pg, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, cpdlc_fields},
  {"CPDLCREQ", nullptr, cpr_build, cpr_lsk, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, cpr_fields},
  {"CPDLCLOG", cplog_n, cplog_build, cplog_lsk, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr},
};
// copies of base pages with one function replaced (Lua wrap / setmetatable __index = B.x)
static Page g_mnvr, g_fpl, g_fplsum, g_landing, g_dl, g_dlmsg;
}  // namespace s2b

void sw1002_register_b() {
  using namespace s2b;
  for (auto &p : PB) pages_register_1002(&p);
  if (const Page *p = page_find_base("MNVR")) { g_mnvr = *p; g_mnvr.build = mnvr_build; pages_register_1002(&g_mnvr); }
  if (const Page *p = page_find_base("FPL")) { g_fpl = *p; g_fpl.n = fpl_n; g_fpl.build = fpl_build; g_fpl.lsk = fpl_lsk; pages_register_1002(&g_fpl); }
  if (const Page *p = page_find_base("FPLSUM")) { g_fplsum = *p; pages_register_1002(&g_fplsum); }
  if (const Page *p = page_find_base("LANDING")) { g_landing = *p; g_landing.build = landing_build; pages_register_1002(&g_landing); }
  if (const Page *p = page_find_base("DL")) { g_dl = *p; g_dl.n = dl_n; g_dl.open = p->open ? dl_open : nullptr; g_dl.build = dl_build; g_dl.lsk = dl_lsk; g_dl.field = p->field ? dl_fields : nullptr; pages_register_1002(&g_dl); }
  if (const Page *p = page_find_base("DLMSG")) { g_dlmsg = *p; g_dlmsg.lsk = dlmsg_lsk; pages_register_1002(&g_dlmsg); }
}

}  // namespace uns
}  // namespace avx
}  // namespace t154
