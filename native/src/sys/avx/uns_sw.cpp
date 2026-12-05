// Tu-154M native, AVX: port of xp154 main_panel/uns1/uns_sw.lua - FMS software versions SCN 1000.3 / 1002.6: S/W LOAD
// (ground only, stopped) -> WARNING -> CONFIRM -> ~30 s load -> all FMS data erased -> restart with the self test.
// The pilot data base and stored routes are kept. Version: SETTINGS.sw (saved). Page set switching: page_find()
// overlays the 1002 set (pages_register_1002) while SW_NEW(). Also: CDU static test, the screens drawn instead of a
// page (load progress, CDU DATA BUS FAIL, NO VIDEO SOURCE, 1002 self test) and the 1002 title row style.
#include "uns_pg.h"
#include <new>

namespace t154 {
namespace avx {
namespace uns {

double FMC_BUS_DELAY = 5.5;   // s from power on until the FMC answers on the CDU data bus (uns1.lua)
static const char *SW_BASE = "1000.3", *SW_NEW_VER = "1002.6";
struct SwComp { const char *ver, *fmc, *cdu, *aux, *bstrp, *pas, *gg; };
static const SwComp SW_COMP[2] = {{"1000.3", "1000.3", "10.2", "1.4", "11.0", "10.1", "FC03"}, {"1002.6", "1002.6", "10.6", "1.6", "12.0", "11.0", "FC05"}};
static const SwComp &comp(const char *v) { return streq(v, SW_NEW_VER) ? SW_COMP[1] : SW_COMP[0]; }
static bool g_sw_new = false;
static S16 g_applied;

bool SW_NEW() { return g_sw_new; }
// the native build is the Tu-154M (xp154: from the .acf name, "154M" -> "M")
const char *sw_acft() { return "M"; }
// default (no version stored) = SCN 1002.6 (user 2026-11-12); 1000.3 only after it was loaded with LOAD S/W
const char *sw_ver() { return SETTINGS.sw == SW_BASE ? SW_BASE : SW_NEW_VER; }
const char *sw_other() { return streq(sw_ver(), SW_BASE) ? SW_NEW_VER : SW_BASE; }

static const char *load_block_reason() {
  if (!POS.on_ground) return "ON GROUND ONLY";
  if (POS.gs >= 1) return "AIRCRAFT MUST BE STOPPED";
  return nullptr;
}

// ---------------------------------------------------------------- pages common to both versions
static void swvers_build(View &v, int) {
  v.title = "S/W VERSIONS"; v.nopage = true;
  const SwComp &c = comp(SW_BASE);
  LB(v, 2, 1, "FMC"); T(v, 3, 1, c.fmc, C_G); LBR(v, 2, "AUX"); TR(v, 3, c.aux, C_G);
  LB(v, 4, 1, "ANA"); T(v, 5, 1, "A", C_G); LBR(v, 4, "BSTRP"); TR(v, 5, c.bstrp, C_G);
  LB(v, 6, 1, "ARINC"); T(v, 7, 1, "11", C_G); LBR(v, 6, "ASCB"); TR(v, 7, "----", C_G);
  LB(v, 8, 1, "NAV DB"); T(v, 9, 1, navdb::cycle(), C_G);
  PL(v, 11, "LOAD S/W"); PR(v, 11, "RETURN");
}
static void swvers_lsk(char s, int r, int) { if (s == 'L' && r == 5) goto_page("SWLOAD"); else if (s == 'R' && r == 5) go_back(); }

// MAINT > STATIC TEST: CDU test patterns cycling every STEST_T s until BACK (ground only)
static const double STEST_T = 2.5; static const int STEST_N = 7;
void sw_static_test() {
  if (!POS.on_ground) { flash("ON GROUND ONLY"); return; }
  CTX.stest = true; CTX.stest_t = 0;
  UI.dim_inset = false;
  dlog(1, "CDU static test started");
}
static void (*maint_lsk_old)(char, int, int) = nullptr;
static void maint_lsk_new(char s, int r, int sub) { if (s == 'L' && r == 2) { sw_static_test(); return; } if (maint_lsk_old) maint_lsk_old(s, r, sub); }
static void (*config_build_old)(View &, int) = nullptr;
static void config_build_new(View &v, int sub) {
  if (config_build_old) config_build_old(v, sub);
  for (int c = 18; c <= 24; c++) v.cells[3][c] = Cell();
  TR(v, 3, sw_ver(), C_G);
}

static void swload_build(View &v, int) {
  v.title = "S/W LOAD"; v.nopage = true;
  auto lab = [&](int r, int c, const char *s) { if (SW_NEW()) V_put(v, r, c, s, C_LA, true); else LB(v, r, c, s); };
  lab(2, 1, "INSTALLED");
  T(v, 3, 1, F("FMC %s", sw_ver()), C_G);
  lab(4, 1, "LOADABLE S/W");
  PL(v, 5, F("FMC %s", sw_other()));
  lab(6, 1, "SOURCE"); T(v, 7, 1, "DATA LOADER", C_G);
  const char *why = load_block_reason();
  lab(8, 1, "LOAD CONDITION");
  if (why) T(v, 9, 1, why, C_Y); else T(v, 9, 1, "ON GROUND/STOPPED", C_G);
  PR(v, 11, "RETURN");
}
static void swload_lsk(char s, int r, int) {
  if (s == 'L' && r == 2) {
    const char *why = load_block_reason();
    if (why) { flash(why); return; }
    CTX.sw_to = sw_other();
    goto_page("SWWARN");
  } else if (s == 'R' && r == 5) go_back();
}
static void sw_load_start(const char *to) {
  PWR.swl = true; PWR.swl_from = sw_ver(); PWR.swl_to = to; PWR.swl_t = 0;
  UI.dim_inset = false; UI.cur = ""; UI.buf = "";
  dlog(1, "S/W load %s -> %s started", sw_ver(), to);
}
static void swwarn_build(View &v, int) {
  v.title = "WARNING"; v.nopage = true; v.title_col = C_Y;
  const char *to = !CTX.sw_to.empty() ? CTX.sw_to.c() : sw_other();
  TC(v, 3, "S/W VERSION CHANGE", C_W);
  TC(v, 4, F("FMC %s TO %s", sw_ver(), to), C_G);
  TC(v, 5, "ALL FMS DATA, FLIGHT", C_Y, true);
  TC(v, 6, "PLAN AND POSITION WILL", C_Y, true);
  TC(v, 7, "BE ERASED. FMS RESTARTS", C_Y, true);
  TC(v, 8, "KEEP AIRCRAFT STOPPED", C_Y, true);
  TC(v, 9, "AND POWER ON DURING LOAD", C_Y, true);
  PL(v, 11, "CANCEL"); PR(v, 11, "CONFIRM");
}
static void swwarn_lsk(char s, int r, int) {
  if (r != 5) return;
  if (s == 'L') { go_back(); return; }
  const char *why = load_block_reason();
  if (why) { flash(why); return; }
  sw_load_start(!CTX.sw_to.empty() ? CTX.sw_to.c() : sw_other());
}

// ---------------------------------------------------------------- load process
struct Step { const char *txt; double t; };
static int steps(const char *to, Step *st) {
  const SwComp &c = comp(to);
  st[0] = {"ERASE FLASH", 4}; st[1] = {F("FMC   %s", c.fmc), 10};
  static Str<20> s1, s2, s3, s4;
  s1.fmt("FMC   %s", c.fmc); st[1] = {s1.c(), 10};
  s2.fmt("CDU   %s", c.cdu); st[2] = {s2.c(), 4};
  s3.fmt("AUX   %s", c.aux); st[3] = {s3.c(), 3};
  s4.fmt("BSTRP %s", c.bstrp); st[4] = {s4.c(), 3};
  st[5] = {"CONFIG MODULE", 2}; st[6] = {"VERIFY CRC", 4};
  return 7;
}
static double total(const Step *st, int n) { double t = 0; for (int i = 0; i < n; i++) t += st[i].t; return t; }
static const double DONE_HOLD = 3.0;   // "LOAD COMPLETE / FMS RESTARTING" before the restart

// the whole FMS back to its power-up state (S/W load): flight plan, guidance, messages, entries
void sw_reset_all() {
  fpl_clear();
  FPL.has_orig = false; FPL.has_dest = false; FPL.dep = Dep(); FPL.arr = ArrP(); FPL.crz = NIL; FPL.flt_id = ""; FPL.ver++;
  LN.~Ln(); new (&LN) Ln();
  double vs = SETTINGS.def_vs, fpa = SETTINGS.def_fpa;
  VN.~Vn(); new (&VN) Vn();
  VN.tgt_vs = -vs; VN.fpa = fpa;
  Fueld &f = FUELD;
  f.bow = 55300; f.pax = 0; f.pax_wt = 80; f.cargo = 0; f.alt_f = 0; f.hold_f = 0; f.extra = 0;
  f.init = false; f.start_fob = NIL; f.zulu_off = 0; for (double &x : f.ff_man) x = NIL;
  XT.tcomp.on = false;
  XT.nrdr = 0;
  CUR->nmsgs = 0;
  SETTINGS.man_var = NIL; SETTINGS.man_hdg = NIL; SETTINGS.gps_desel = false;
  UI.page = "INIT"; UI.sub = 1; UI.cur = ""; UI.buf = ""; UI.nstack = 0; UI.err = ""; UI.dim_inset = false; UI.del_armed = 0;
  CUR->ctx->~Ctx(); new (CUR->ctx) Ctx();
  PWR.accepted = false; PWR.off_z = NIL; PWR.resume_kind = "";
  lnav_fpl_changed();
  save_request();
  dlog(1, "S/W load: FMS data erased");
}
static void finish() {
  SETTINGS.sw = PWR.swl_to;
  PWR.swl = false;
  sw_reset_all();
  PWR.boot_t = -FMC_BUS_DELAY;   // FMC restarting: CDU DATA BUS FAIL, then the power-up self test
  dlog(1, "S/W load complete: FMC %s", SETTINGS.sw.c());
}

// ---------------------------------------------------------------- page set switching
static void sw_apply(const char *v) {
  g_sw_new = !streq(v, SW_BASE);
  if (!page_find(UI.page.c())) { UI.page = "INIT"; UI.sub = 1; UI.cur = ""; }
  g_applied = v;
  dlog(1, "FMS S/W %s page set active", v);
}
// CONFIRM OFF (1002): the next start is a cold start (INIT page), not a STANDBY RESUME
static void sw_off_tick() { if (PWR.hard_off && !PWR.on) { PWR.off_z = NIL; PWR.accepted = false; PWR.hard_off = false; } }
void sw_tick(double dt) {
  const char *v = sw_ver();
  if (g_applied != v) sw_apply(v);
  sw_off_tick();
  if (CTX.stest) { CTX.stest_t += dt; if (!PWR.on) CTX.stest = false; }
  if (!SETTINGS.sw_fail.empty() && PWR.on && PWR.boot_t >= 3 && !PWR.swl) { msg_add("S/W LOAD FAILED", 2); SETTINGS.sw_fail = ""; save_request(); }
  if (!PWR.swl) return;
  if (!PWR.on) {
    // power removed during the load: the old software stays, the failed load is reported at the next start
    PWR.swl = false; SETTINGS.sw_fail = PWR.swl_to; save_request();
    dlog(0, "S/W load %s aborted (power)", PWR.swl_to.c());
    return;
  }
  PWR.swl_t += dt;
  Step st[7]; int n = steps(PWR.swl_to.c(), st);
  if (PWR.swl_t >= total(st, n) + DONE_HOLD) finish();
}

// keys are ignored while the software loads; any key ends the video mode; the static test ends with BACK only
bool sw_press_filter(const char *key) {
  if (PWR.swl && PWR.on) return true;
  if (CTX.video) { CTX.video = false; return true; }
  if (CTX.stest) {
    if (streq(key, "back")) { CTX.stest = false; dlog(1, "CDU static test ended"); }
    return true;
  }
  if (streq(key, "pwr_dim") && !UI.dim_inset) CTX.dimw = 0;
  return false;
}
// ON/OFF DIM window: the 1002 version while SCN 1002 is loaded
void sw_dim_build(View &v) { if (SW_NEW()) s2_dim_build(v); else dim_inset_build(v); }
void sw_dim_lsk(int r) { if (SW_NEW()) s2_dim_lsk(r); else dim_inset_lsk(r); }

// ---------------------------------------------------------------- screens drawn instead of a page
static const char CHARSET[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-+/.,:()#*<>=?!\x1b\x1a\x18\x19\x1f";
static void sw_test_pattern(View &v) {
  int k = (int)std::floor(CTX.stest_t / STEST_T) % STEST_N + 1;
  if (k == 1 || k == 2) {
    int i = 1, nc = (int)sizeof CHARSET - 1;
    for (int r = 1; r <= 11; r++) {
      char line[25];
      for (int c = 0; c < 24; c++) { line[c] = CHARSET[(i - 1) % nc]; i++; }
      line[24] = 0;
      V_put(v, r, 1, line, C_G, k == 2);
    }
  } else if (k == 3 || k == 6) {
    v.special = VS_SW_FILL; v.sp[0] = k;
  } else if (k == 4) {
    for (int r = 1; r <= 11; r++) for (int c = 1; c <= 24; c++) if ((r + c) % 2 == 0) V_put(v, r, c, " ", C_W, false, true);
  } else if (k == 5) {
    for (int c = 0; c <= 24; c += 2) V_line(v, c, 0.05, c, 11.95, C_G, 1);
    for (int r = 0; r <= 12; r++) V_line(v, 0, r, 24, r, C_G, 1);
    static const int LR[5] = {3, 5, 7, 9, 11};
    char al[2] = {ARR_L, 0}, ar[2] = {ARR_R, 0};
    for (int r : LR) { V_put(v, r, 1, al, C_W); V_put(v, r, 24, ar, C_W); }
    V_put(v, 6, 7, "STATIC TEST", C_W);
  } else {
    static const char *N[7] = {"GREEN", "WHITE", "CYAN", "MAGENTA", "AMBER", "YELLOW", "RED"};
    static const int CC[7] = {C_G, C_W, C_C, C_M, C_A, C_Y, C_R};
    char arr[14]; std::memset(arr, ARR_R, 13); arr[13] = 0;
    for (int i = 0; i < 7; i++) V_put(v, 2 + i, 2, F("%s %s", N[i], arr), CC[i]);
  }
  if (k != 3 && k != 6 && k != 4) { const char *cap = F(" STATIC TEST %d/%d  BACK ", k, STEST_N); V_put(v, 11, (24 - slen(cap)) / 2 + 1, cap, C_W, true, true); }
}
bool sw_draw_screen(View &v) {
  if (PWR.swl) {
    Step st[7]; int n = steps(PWR.swl_to.c(), st);
    double tot = total(st, n), el = PWR.swl_t;
    bool nw = PWR.swl_to != SW_BASE;
    V_put(v, 1, 9, "S/W LOAD", SW_NEW() ? C_G : C_C);
    const char *ft = F("FMC %s %c %s", PWR.swl_from.c(), ARR_R, PWR.swl_to.c());
    V_put(v, 2, (24 - slen(ft)) / 2 + 1, ft, C_W, true);
    double t = 0;
    for (int i = 0; i < n; i++) {
      int r = 3 + i;
      double a = t, d = t + st[i].t;
      int col; const char *stat;
      if (el >= d) { col = C_G; stat = "DONE"; }
      else if (el >= a) {
        col = C_W; stat = F("%3d%%", (int)std::floor((el - a) / st[i].t * 100));
        if (std::fmod(os_clock(), 0.8) < 0.4) { char ar[2] = {ARR_R, 0}; V_put(v, r, 1, ar, C_W); }
      } else { col = C_D; stat = "----"; }
      V_put(v, r, 2, st[i].txt, col, true);
      V_put(v, r, 25 - slen(stat), stat, col, true);
      t = d;
    }
    double frac = std::fmin(1, el / tot);
    if (el < tot) { v.special = VS_SW_BAR; v.sp[0] = frac; v.sp[1] = nw ? C_G : C_C; }   // after the load row 10 says LOAD COMPLETE
    if (el >= tot) {
      V_put(v, 10, (24 - 13) / 2 + 1, "LOAD COMPLETE", C_G);
      V_put(v, 11, (24 - 14) / 2 + 1, "FMS RESTARTING", C_W, true);
    } else {
      const char *pc = F("%d%%", (int)std::floor(frac * 100));
      V_put(v, 10, 25 - slen(pc), pc, C_W);
      if (std::fmod(os_clock(), 1.2) < 0.8) V_put(v, 11, 3, "DO NOT REMOVE POWER", C_Y, true);
    }
    return true;
  }
  if (PWR.boot_t < 0) { v.special = VS_BUS_FAIL; return true; }   // FMC not (yet) on the CDU data bus
  if (CTX.video) { V_put(v, 6, 5, "NO VIDEO SOURCE", C_W, true); return true; }
  if (CTX.stest) { sw_test_pattern(v); return true; }
  if (SW_NEW() && PWR.boot_t < 3) {
    // power-up self test (manual 3-151)
    V_put(v, 1, 9, "UNS - 1", C_G);
    V_put(v, 3, 1, F("TUPOLEV TU-154%s", sw_acft()), C_G);
    static const char *items[6] = {"CPU", "RAM", "DATABASE", "CONFIG MODULE", "AUXILIARY", "PAS/ARINC"};
    for (int i = 1; i <= 6; i++) {
      V_put(v, 4 + i, 3, items[i - 1], C_G);
      if (PWR.boot_t > 0.4 * i) V_put(v, 4 + i, 17, "PASS", C_G);
    }
    return true;
  }
  return false;
}

// ---------------------------------------------------------------- 1002 screen style
// green titles "NAME   n/N", [M] box at column 20, MSG (white) right of it; 1000.3 pages kept in SCN 1002 get amber labels
void sw_post_build(View &v, const Page *p) {
  if (!SW_NEW() || page_is_1002(p)) return;
  for (int r = 1; r <= 11; r++) for (int c = 1; c <= 24; c++) { Cell &e = v.cells[r][c]; if (e.ch && e.small && e.col == C_W && !e.inv) e.col = C_LA; }
  if (v.title_col == C_C) v.title_col = C_G;
}
bool sw_title(View &v, const Page *p, bool msgs, bool flashing) {
  if (!SW_NEW()) return false;
  if (!v.tgap && !page_is_1002(p)) v.tgap = UI.page == "FUEL" ? 3 : UI.page == "FPL" ? 3 : UI.page == "NAV" ? 4 : 0;
  if (SETTINGS.mono) { for (int r = 1; r <= 11; r++) for (int c = 1; c <= 24; c++) if (v.cells[r][c].ch) v.cells[r][c].col = C_G; v.title_col = C_G; }
  if (!v.notitle) {
    int sub = v.sub_override ? v.sub_override : UI.sub;
    char pg[16] = "";
    if (v.n >= 1 && !v.nopage) std::snprintf(pg, sizeof pg, !v.pgfmt.empty() ? v.pgfmt.c() : "%d/%d", sub, v.n);
    char full[48];
    if (pg[0]) { int g = v.tgap ? v.tgap : 1; std::snprintf(full, sizeof full, "%s%*s%s", v.title.c(), g, "", pg); }
    else std::snprintf(full, sizeof full, "%s", v.title.c());
    int cc = (24 - slen(full)) / 2 + 1; int c0 = v.tcol ? v.tcol : (cc < 1 ? 1 : cc);
    V_put(v, 1, c0, full, v.title_col ? v.title_col : C_G);
  }
  if (!v.tleft.empty()) V_put(v, 1, 2, v.tleft.c(), v.tleft_col ? v.tleft_col : C_W);
  if (fms_indep_mark()) V_put(v, 1, 1, "I", C_W, false, true);   // dual FMS, not synchronised
  if (p->menu || p->menu_fn) {
    double c = 20;
    V_put(v, 1, 20, "M", C_G);
    V_line(v, c - 0.92, 0.12, c - 0.08, 0.12, C_G, 1.5); V_line(v, c - 0.08, 0.12, c - 0.08, 0.92, C_G, 1.5);
    V_line(v, c - 0.08, 0.92, c - 0.92, 0.92, C_G, 1.5); V_line(v, c - 0.92, 0.92, c - 0.92, 0.12, C_G, 1.5);
  }
  if (msgs) V_put(v, 1, 21, "MSG", flashing ? C_DIMW : C_W);   // off phase dim (msg_blink_on)
  return true;
}

static const Page P_SWVERS = {"SWVERS", nullptr, swvers_build, swvers_lsk, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr};
static const Page P_SWLOAD = {"SWLOAD", nullptr, swload_build, swload_lsk, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr};
static const Page P_SWWARN = {"SWWARN", nullptr, swwarn_build, swwarn_lsk, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr};
// registered after all base pages (uns_sw.lua is included after the page files)
void sw_register() {
  pages_register(&P_SWVERS); pages_register(&P_SWLOAD); pages_register(&P_SWWARN);
  static Page maint, config;
  if (const Page *p = page_find_base("MAINT")) if (p->lsk != maint_lsk_new) { maint = *p; maint_lsk_old = p->lsk; maint.lsk = maint_lsk_new; pages_register(&maint); }
  if (const Page *p = page_find_base("CONFIG")) if (p->build != config_build_new) { config = *p; config_build_old = p->build; config.build = config_build_new; pages_register(&config); }
}

}  // namespace uns
}  // namespace avx
}  // namespace t154
