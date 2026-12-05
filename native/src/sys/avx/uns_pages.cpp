// Tu-154M native, AVX: port of xp154 main_panel/uns1/uns_pages.lua part 1 - messages, page stack, view helpers,
// INIT / STBY / NAV / HDGPG / MNVR / HOLDFIX / HOLD / PVOR / SXTK / DTO / FPL / FPLSUM / FPLMENU and press().
#include "uns_pg.h"

namespace t154 {
namespace avx {
namespace uns {

static const char DEGS[2] = {DEG, 0};
const char *MON[12] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};

// ---------------------------------------------------------------- page registry
static const Page *g_pages[192];
static int g_npages = 0;
void pages_register(const Page *p) {
  for (int i = 0; i < g_npages; i++) if (streq(g_pages[i]->name, p->name)) { g_pages[i] = p; return; }
  if (g_npages < 192) g_pages[g_npages++] = p;
}
// SCN 1002.6 page set (uns_sw.lua PAGES_1002): overlays the base set while SW_NEW()
static const Page *g_p1002[128]; static int g_n1002 = 0;
void pages_register_1002(const Page *p) {
  for (int i = 0; i < g_n1002; i++) if (streq(g_p1002[i]->name, p->name)) { g_p1002[i] = p; return; }
  if (g_n1002 < 128) g_p1002[g_n1002++] = p;
}
const Page *page_find_1002(const char *name) {
  for (int i = 0; i < g_n1002; i++) if (streq(g_p1002[i]->name, name)) return g_p1002[i];
  return nullptr;
}
bool page_is_1002(const Page *p) { for (int i = 0; i < g_n1002; i++) if (g_p1002[i] == p) return true; return false; }
const Page *page_find(const char *name) {
  if (SW_NEW()) if (const Page *p = page_find_1002(name)) return p;
  for (int i = 0; i < g_npages; i++) if (streq(g_pages[i]->name, name)) return g_pages[i];
  return nullptr;
}
const Page *page_find_base(const char *name) {
  for (int i = 0; i < g_npages; i++) if (streq(g_pages[i]->name, name)) return g_pages[i];
  return nullptr;
}

// ---------------------------------------------------------------- messages
static int msg_seq = 0;
void msg_add(const char *text, int lvl) {
  msg_seq++;
  Fms &f = *CUR;
  Msg m; bool found = false;
  for (int i = 0; i < f.nmsgs; i++)
    if (f.msgs[i].text == text) {
      m = f.msgs[i]; found = true;
      for (int j = i; j < f.nmsgs - 1; j++) f.msgs[j] = f.msgs[j + 1];
      f.nmsgs--; break;
    }
  if (!found) { m = Msg(); m.text = text; m.lvl = lvl; }
  m.new_ = true; m.t = POS.zulu; m.seq = msg_seq;
  if (f.nmsgs == 4) { for (int j = 0; j < 3; j++) f.msgs[j] = f.msgs[j + 1]; f.nmsgs = 3; }
  f.msgs[f.nmsgs++] = m;   // seq ascending = arrival order (already sorted)
  dlog(1, "MSG %s", text);
}
bool msg_is_dl(const Msg &m) {
  const char *x = m.text.c();
  return starts(x, "UNILINK") || starts(x, "CPDLC") || std::strstr(x, "ACARS") || std::strstr(x, "TELEX") || std::strstr(x, "PDC") ||
         std::strstr(x, "WX") || std::strstr(x, "ATIS");
}
int msg_new_count() { int n = 0; for (int i = 0; i < CUR->nmsgs; i++) if (CUR->msgs[i].new_) n++; return n; }
void flash(const char *text) { UI.err = text; UI.err_t = 3; dlog(1, "CDU: %s", text); }

void goto_page(const char *name, int sub, bool keep) {
  const Page *p = page_find(name);
  if (!p) { flash("NOT AVAILABLE"); return; }
  if (UI.page != name && !keep) {
    if (UI.nstack == 12) { for (int i = 0; i < 11; i++) UI.stack[i] = UI.stack[i + 1]; UI.nstack = 11; }
    UI.stack[UI.nstack].page = UI.page; UI.stack[UI.nstack].sub = UI.sub; UI.nstack++;
  }
  UI.page = name; UI.sub = sub ? sub : 1; UI.cur = ""; UI.buf = ""; UI.del_armed = 0;
  if (p->open) p->open();
  dlog(1, "PAGE %s %d", name, UI.sub);
}
void go_back() {
  if (UI.nstack <= 0) return;
  UI.nstack--;
  UI.page = UI.stack[UI.nstack].page; UI.sub = UI.stack[UI.nstack].sub; UI.cur = ""; UI.buf = ""; UI.del_armed = 0;
  const Page *p = page_find(UI.page.c());
  if (p && p->open) p->open();
}
void set_cursor(const char *id) { UI.cur = id; UI.buf = ""; UI.del_armed = 0; }

void want_list(int kinds) {
  UI.list_ret.has = true; UI.list_ret.page = UI.page; UI.list_ret.sub = UI.sub; UI.list_ret.cur = UI.cur; CTX.list_kinds = kinds;
}
void confirm_wpt(const Wpt *cands, int n, WptCb on_accept) {
  WiCtx &w = CTX.wi;
  w.has = true; w.n = n > 32 ? 32 : n; for (int i = 0; i < w.n; i++) w.cands[i] = cands[i];
  w.i = 1; w.cb = on_accept; w.info = on_accept == nullptr; w.ret_page = UI.page; w.ret_sub = UI.sub;
  goto_page("WPTINFO");
}
void ask_wpt(const char *entry, const Wpt &ref, WptCb on_accept) {
  static Wpt w, cands[32];
  int nc = 0; const char *err = nullptr;
  if (!make_wpt_from_entry(entry, &ref, &w, cands, &nc, &err)) { flash(err ? err : "NOT IN DATA BASE"); return; }
  if (nc > 1) confirm_wpt(cands, nc, on_accept); else confirm_wpt(&w, 1, on_accept);
}
Wpt pos_wpt() { Wpt w; w.id = "*PPOS*"; w.lat = POS.lat; w.lon = POS.lon; return w; }
const Wpt *ref_pos(Wpt *tmp) {
  int ti = to_index();
  if (CTX.ins_pos) for (int k = CTX.ins_pos - 1; k >= 1; k--) if (k <= FPL.n && IT(k).t == IT_WPT) return &IT(k).w;
  if (ti) return &IT(ti).w;
  *tmp = pos_wpt(); return tmp;
}

// ---------------------------------------------------------------- formatting helpers
const char *hhmm(double sec) {
  if (isnil(sec)) return "--:--";
  sec = lua_mod(sec, 86400);
  return F("%02d:%02d", (int)std::floor(sec / 3600), (int)std::floor(lua_mod(sec, 3600) / 60));
}
const char *hplus(double min) {
  if (isnil(min) || min < 0) return "--+--";
  return F("%02d+%02d", (int)std::floor(min / 60), (int)std::floor(lua_mod(min, 60)));
}
const char *cons_txt(const Cons &c) {
  if (!c.has()) return "------";
  char sym = c.d == '+' ? ARR_U : (c.d == '-' || c.d == 'B') ? ARR_D : '@';
  return F("%c %s", sym, lpad(fmt_alt(c.a1, FPL.ta), 5));
}
const char *fmt_cons(const Cons &c, double ta) {
  if (!c.has()) return "";
  const char *s = c.d == 'B' ? F("%s-%s", fmt_alt(c.a2, ta), fmt_alt(c.a1, ta)) : fmt_alt(c.a1, ta);
  if (c.d == '+') s = F("%sA", s); else if (c.d == '-') s = F("%sB", s);
  if (c.pilot) s = F("@%s", s);
  return s;
}
const char *latlon_txt(double lat, double lon) {
  double alat = std::fabs(lat), alon = std::fabs(lon);
  return F("%c%02d %04.1f %c%03d %04.1f", lat >= 0 ? 'N' : 'S', (int)std::floor(alat), lua_mod(alat, 1) * 60, lon >= 0 ? 'E' : 'W',
           (int)std::floor(alon), lua_mod(alon, 1) * 60);
}
const char *sub_s(const char *s, int i, int j) {
  int n = slen(s);
  if (i < 0) i = n + i + 1; if (i < 1) i = 1;
  if (j < 0) j = n + j + 1; if (j > n) j = n;
  if (j < i) return "";
  return F("%.*s", j - i + 1, s + i - 1);
}
bool is_digits(const char *s) { if (!*s) return false; for (; *s; s++) if (*s < '0' || *s > '9') return false; return true; }
bool is_alpha4(const char *s) {
  if (slen(s) != 4) return false;
  for (int i = 0; i < 4; i++) { char c = s[i]; if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'))) return false; }
  return true;
}
void FLD(View &v, int r, int c, const char *s, int col, const char *id, int w, bool right) {
  bool active = id && cur_is(id);
  const char *str = s ? s : "";
  if (active) {
    if (!UI.buf.empty()) str = UI.buf.c();
    int l = slen(str); if (w < l) w = l;
    str = F("%s%*s", str, w - l, "");
  }
  if (right) c = 25 - slen(str);
  V_put(v, r, c, str, col, false, active);
}
bool leg_data(const Wpt *a, const Wpt *b, double *crs, double *dist) {
  if (!a || !b) return false;
  *crs = norm360(gc_brg(a->lat, a->lon, b->lat, b->lon) - magvar_at(a->lat, a->lon));
  *dist = gc_dist(a->lat, a->lon, b->lat, b->lon);
  return true;
}
static void sim_date(int *d, int *m, int *y) {
  int doy = (int)sim("sim/time/local_date_days");   // 0-based day of the year
  int yr = (int)sim("sim/time/local_date_year"); if (yr < 2000) yr = 2026;
  static const int ML[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  bool leap = (yr % 4 == 0 && yr % 100 != 0) || yr % 400 == 0;
  int mo = 0; doy = doy < 0 ? 0 : doy;
  while (mo < 11) { int l = ML[mo] + (mo == 1 && leap ? 1 : 0); if (doy < l) break; doy -= l; mo++; }
  *d = doy + 1; *m = mo + 1; *y = yr;
}

const char *fpl_eta_txt(int k, int ti) {
  if (!ti || k < ti || !POS.valid || POS.gs < 50) return "--:--";
  double tsec = 0, flat = POS.lat, flon = POS.lon;
  double tas = POS.tas > 100 ? POS.tas : POS.gs;
  for (int j = ti; j <= k && j <= FPL.n; j++) {
    const Item &it = IT(j);
    if (it.t != IT_WPT) continue;
    double dd = gc_dist(flat, flon, it.w.lat, it.w.lon), gs = POS.gs, wd, ws;
    if (j > ti && fpl_wind_at(j, &wd, &ws)) {
      double g2 = tas - ws * std::cos((wd - gc_brg(flat, flon, it.w.lat, it.w.lon)) * D2R);
      gs = g2 > 60 ? g2 : 60;
    }
    tsec += dd / gs * 3600; flat = it.w.lat; flon = it.w.lon;
  }
  tsec = lua_mod(POS.zulu + tsec, 86400);
  return F("%02d:%02d", (int)std::floor(tsec / 3600), (int)lua_mod(std::floor(tsec / 60), 60));
}

// ---------------------------------------------------------------- ON/OFF DIM inset
void dim_inset_build(View &v) {
  for (int r = 2; r <= 11; r++) {
    int c = 1;
    while (c <= 24) {
      if (v.cells[r][c].ch && v.cells[r][c].ch != ' ') {
        int c2 = c;
        while (c2 < 24 && v.cells[r][c2 + 1].ch && v.cells[r][c2 + 1].ch != ' ') c2++;
        if (c2 >= 14) for (int k = c; k <= c2; k++) v.cells[r][k] = Cell();
        c = c2 + 1;
      } else c++;
    }
    for (int k = 15; k <= 24; k++) v.cells[r][k] = Cell();
  }
  PR(v, 3, "BRT"); PR(v, 5, "DIM");
  LBR(v, 6, "BRIGHTNESS"); TR(v, 7, F("%d%%", (int)std::floor(get(CUR->u_brt) * 100 + 0.5)), C_G);
  PR(v, 9, "CANCEL");
  if (CTX.stby_armed) PRI(v, 11, "OFF"); else PR(v, 11, "OFF/STBY");
  for (int r = 0; r < 12; r++) for (int c = 0; c < 25; c++) v.ov_cells[r][c] = Cell();
  for (int r = 2; r <= 11; r++) for (int c = 15; c <= 24; c++) v.ov_cells[r][c] = v.cells[r][c];
  v.overlay = true; v.ov_c0 = 13.75; v.ov_r0 = 1.3; v.ov_r1 = 11.98;
}
void dim_inset_lsk(int r) {
  D b = CUR->u_brt;
  if (r == 1) set(b, std::fmin(1, get(b) + 0.1));
  else if (r == 2) set(b, std::fmax(0.1, get(b) - 0.1));
  else if (r == 4) UI.dim_inset = false;
  else if (r == 5) {
    if (CTX.stby_armed) { UI.dim_inset = false; PWR.user_off = true; PWR.stby_z = POS.zulu; dlog(1, "FMS to standby"); }
    else CTX.stby_armed = true;
  }
}

// ---------------------------------------------------------------- INIT / STBY
static int init_field(const char *id, int op, const char *, const char **) {
  if (!streq(id, "accept")) return op == FE_HAS ? 0 : -1;
  if (op == FE_HAS) return 1;
  if (op == FE_PM) return -1;
  PWR.accepted = true; UI.cur = ""; CTX.init_xfl = false; dlog(1, "INIT position accepted"); return 1;
}
static void init_build(View &v, int) {
  v.title = "INIT";
  if (!PWR.accepted) T(v, 1, 1, "POS", C_A);
  int d, m, y; sim_date(&d, &m, &y);
  LBR(v, 2, "DATE");
  LB(v, 3, 1, "INITIAL POS"); TR(v, 3, F("%02d-%s-%02d", d, MON[m - 1], y % 100), C_A);
  LB(v, 4, 1, "ID"); T(v, 4, 6, CTX.init_xfl ? "<XFILL>" : "<GPS>", C_G); LBR(v, 4, "UTC");
  double la = POS.lat, lo = POS.lon;
  T(v, 5, 1, la >= 0 ? "N" : "S", C_A); T(v, 5, 4, F("%02d %04.1f", (int)std::floor(std::fabs(la)), lua_mod(std::fabs(la), 1) * 60), C_A);
  TR(v, 5, F("%s:%02d", hhmm(POS.zulu), (int)std::floor(lua_mod(POS.zulu, 60))), C_A);
  T(v, 6, 1, lo >= 0 ? "E" : "W", C_A); T(v, 6, 3, F("%03d %04.1f", (int)std::floor(std::fabs(lo)), lua_mod(std::fabs(lo), 1) * 60), C_A);
  T(v, 7, 1, "STANDARD/EXTENDED", C_G);
  LB(v, 8, 1, "NAV DATABASE EXPIRES");
  // NAVDB.eff "... - DD/MON/YYYY" -> "DD-MON-YYYY", else AIRAC <cycle>
  char exp[32]; exp[0] = 0;
  const char *e = navdb::eff();
  const char *dash = e ? std::strrchr(e, '-') : nullptr;
  const char *src = dash ? dash + 1 : e;
  if (src) { while (*src == ' ') src++; int i = 0; for (; src[i] && i < 31; i++) exp[i] = src[i] == '/' ? '-' : src[i]; exp[i] = 0; }
  if (!std::strchr(exp, '-')) std::snprintf(exp, sizeof exp, "AIRAC %s", navdb::cycle());
  T(v, 9, 1, exp, C_G);
  if (xfill_avail("INIT")) PR(v, 7, "XFILL");
  if (xfill_avail("MSTR")) PR(v, 9, "MSTR XFILL");
  if (!PWR.accepted) FLD(v, 11, 1, F("%cACCEPT", ARR_L), C_W, "accept");
  LB(v, 11, 9, "FMC VER"); TR(v, 11, "1000.3", C_G);
  if (!PWR.accepted && !has_cur()) UI.cur = "accept";
}
static void init_lsk(char s, int r, int) {
  if (s == 'L' && r == 5 && !PWR.accepted) init_field("accept", FE_ENTER, "", nullptr);
  else if (s == 'R' && r == 3 && xfill_avail("INIT")) fms_xfill("INIT");
  else if (s == 'R' && r == 4 && xfill_avail("MSTR")) fms_xfill("MSTR");
}
static void stby_build(View &v, int) {
  bool pf = PWR.resume_kind == "POWER";
  v.title = pf ? "POWER FAIL" : "STANDBY RESUME"; v.title_col = C_A; v.nopage = true;
  LB(v, 3, 2, "POS"); T(v, 3, 6, latlon_txt(POS.lat, POS.lon), C_G);
  LB(v, 5, 2, "UTC"); T(v, 5, 6, hhmm(POS.zulu), C_G);
  LB(v, 6, 2, "DURATION"); T(v, 6, 12, hplus(nz(PWR.off_time) / 60), C_G);
  if (!pf) { TC(v, 8, "CHECK FPL DATA AND", C_A); TC(v, 9, "CONFIRM WEIGHTS", C_A); }
  T(v, 10, 1, "** PRESS ANY MODE KEY **", C_C, true); T(v, 11, 1, "**    TO CONTINUE     **", C_C, true);
}

// ---------------------------------------------------------------- NAV
const char *nav_status(int *col) {
  if (LN.mode == "HOLD") { *col = C_M; return "HOLDING"; }
  if (LN.has_hold && LN.hold.armed) { *col = C_C; return "HOLD ARMED"; }
  if (LN.mode == "HDG") { *col = C_C; return "HEADING"; }
  if (LN.mode == "PVOR") { *col = C_C; return "PVOR"; }
  if (LN.dr || (!LN.to_it && FPL.n > 0)) { *col = C_Y; return "FPL UNLINKED"; }
  if (LN.appr == 2) { *col = C_G; return "APPR ACTV"; }
  if (LN.appr == 1) { *col = C_C; return "APPR ARM"; }
  if (LN.offset != 0) { *col = C_C; return F("SXTK %.1f%s", std::fabs(LN.offset), LN.offset > 0 ? "R" : "L"); }
  return nullptr;
}
void nav_top(View &v, bool nxmode, bool notimes) {
  double gs = POS.gs > 60 ? POS.gs : 60;
  Wpt fw; const Wpt *f = nullptr;
  if (LN.has_fr_pt) { fw.id = LN.fr_pt.id; fw.lat = LN.fr_pt.lat; fw.lon = LN.fr_pt.lon; f = &fw; }
  else if (LN.fr_it) f = &itp(LN.fr_it)->w;
  const Item *toi = LN.to_it ? itp(LN.to_it) : nullptr;
  const Wpt *to = toi ? &toi->w : nullptr;
  int ti = to_index();
  int j = ti ? next_wpt(ti) : 0;
  const Wpt *nx = j ? &IT(j).w : nullptr;
  T(v, 3, 1, "FR", C_W); FLD(v, 3, 4, f ? f->id.c() : "-----", C_G, "fr", 7);
  if (!nxmode && !notimes) T(v, 3, 14, "--:--", C_G);   // LN.fr_time is never set in xp154
  const char *to_lbl = (toi && !LN.has_fr_pt && !toi->proc.empty()) ? leg_label(toi, DEGS) : nullptr;
  bool to_flt = is_floating(toi);
  if (to && !nxmode) {
    if (to_lbl) T(v, 4, 2, to_lbl, C_M);
    else { T(v, 4, 2, crs_deg(LN.dtk), C_M); TR(v, 4, F("%sNM", fmt_dist(LN.dist_to)), C_M, false, 12); }
    if (!notimes && !to_flt) T(v, 4, 14, hplus(LN.ete), C_M);
  }
  T(v, 5, 1, "TO", C_W); FLD(v, 5, 4, to ? to->id.c() : "-----", C_M, "to", 7);
  if (!nxmode && !notimes && !to_flt) T(v, 5, 14, to ? hhmm(POS.zulu + LN.ete * 60) : "--:--", C_M);
  if (!nxmode && to_flt && !toi->nav_id.empty()) T(v, 5, 14, toi->nav_id.c(), C_M);
  if (nxmode) { T(v, 7, 1, "NX", C_W); FLD(v, 7, 4, "-----", C_G, "nx", 5); }
  else if (nx) {
    const Item &N = IT(j);
    double c = 0, d = 0; leg_data(to, nx, &c, &d);
    const char *nx_lbl = !N.proc.empty() ? leg_label(&N, DEGS) : nullptr;
    if (nx_lbl) T(v, 6, 2, nx_lbl, C_G);
    else { T(v, 6, 2, crs_deg(c), C_G); TR(v, 6, F("%sNM", fmt_dist(d)), C_G, false, 12); }
    T(v, 7, 1, "NX", C_W); T(v, 7, 4, nx->id.c(), C_G);
    if (is_floating(&N) || to_flt) { if (!N.nav_id.empty()) T(v, 7, 14, N.nav_id.c(), C_G); }
    else if (!notimes) {
      T(v, 6, 14, hplus(d / gs * 60), C_G);
      if (FPL.arr.app.empty()) T(v, 7, 14, hhmm(POS.zulu + (LN.ete + d / gs * 60) * 60), C_G);
    }
  } else { T(v, 7, 1, "NX", C_W); T(v, 7, 4, "-----", C_G); }
}
void nav_bottom(View &v, bool no_row11) {
  const Wpt *to = LN.to_it ? &itp(LN.to_it)->w : nullptr;
  double xt = LN.xtk;
  const char *mode = LN.appr == 2 ? "(A)" : (LN.fs < 2 ? "(T)" : "(E)");
  T(v, 9, 1, "XTK", C_W); T(v, 9, 6, mode, C_W); T(v, 9, 10, F("%s%.2f", xt >= 0 ? "R" : "L", std::fmin(99.99, std::fabs(xt))), C_G);
  T(v, 9, 16, "GS", C_W); TR(v, 9, F("%d", (int)std::floor(POS.gs + 0.5)), C_G);
  double hw = POS.wind_spd * std::cos((POS.wind_dir - POS.trk) * D2R);
  T(v, 10, 1, hw >= 0 ? "HEADWIND" : "TAILWIND", C_W); TR(v, 10, F("%d", (int)std::floor(std::fabs(hw) + 0.5)), C_G, false, 13);
  T(v, 10, 16, "BRG", C_W); TR(v, 10, to ? fmt_crs(norm360(gc_brg(POS.lat, POS.lon, to->lat, to->lon) - POS.magvar)) : "---", C_G);
  if (!no_row11) {
    T(v, 11, 1, "WIND", C_W);
    T(v, 11, 6, F("%03dT/%3d", (int)lua_mod(std::floor(norm360(POS.wind_dir) + 0.5), 360), (int)std::floor(POS.wind_spd + 0.5)), C_G);
    double tke = norm180(POS.trk_mag - LN.dtk);
    T(v, 11, 16, "TKE", C_W); TR(v, 11, F("%s %03d", tke >= 0 ? "R" : "L", (int)std::floor(std::fabs(tke) + 0.5)), C_G);
  }
}
static void nav_nx_list(View &v) {
  int ti = to_index(), n = 0;
  for (int k = ti + 1; k <= FPL.n; k++) {
    const Item &it = IT(k);
    if (it.t != IT_WPT) continue;
    if (++n > 9) break;
    T(v, n + 1, 14, num2(k), C_W); T(v, n + 1, 17, sub_s(it.w.id.c(), 1, 8), C_G);
  }
}
static void cb_dto_new_nx(const Wpt &w) { lnav_dto_new(w, 0); CTX.want_nx = true; CTX.after_wi = "NAV"; }
static int nav_fields(const char *id, int op, const char *b, const char **err) {
  bool fr = streq(id, "fr"), to = streq(id, "to"), nx = streq(id, "nx");
  if (op == FE_HAS) return fr || to || nx;
  if (op == FE_PM || !(fr || to || nx)) return -1;
  double n = tonum(b);
  if (fr) {
    if (isnil(n) || n < 1 || n > FPL.n || IT((int)n).t != IT_WPT) { *err = "INVALID ENTRY"; return 0; }
    int j = next_wpt((int)n);
    if (!j) { *err = "NO TO WPT"; return 0; }
    lnav_set_leg_item(IT((int)n).uid, IT(j).uid, "relink FR"); LN.mode = "FPL";
    UI.cur = "to";
    return 1;
  }
  if (to) {
    if (!*b) return 1;
    if (has(n) && is_digits(b)) {
      if (n < 1 || n > FPL.n || IT((int)n).t != IT_WPT) { *err = "INVALID ENTRY"; return 0; }
      int pk = prev_wpt_index((int)n);
      if (pk) lnav_set_leg_item(IT(pk).uid, IT((int)n).uid, "relink TO");
      else { Pt p; p.id = "*PPOS*"; p.lat = POS.lat; p.lon = POS.lon; lnav_set_leg_pt(&p, IT((int)n).uid, "relink TO"); }
      LN.mode = "FPL";
      return 1;
    }
    ask_wpt(b, pos_wpt(), cb_dto_new_nx);
    return 1;
  }
  if (!*b) { UI.cur = ""; return 1; }
  int k = to_index();
  if (isnil(n) || !k || n <= k || n > FPL.n || IT((int)n).t != IT_WPT) { *err = "INVALID ENTRY"; return 0; }
  if (n > k + 1) fpl_delete_range(k + 1, (int)n - 1);
  fpl_changed(F("NX linked: lines %d-%d removed", k + 1, (int)n - 1));
  return 1;
}
static int nav_n() { return 2; }
static void nav_build(View &v, int sub) {
  v.title = "NAV";
  if (CTX.want_nx) { CTX.want_nx = false; UI.cur = "nx"; UI.buf = ""; }
  if (sub == 1) {
    bool nxm = cur_is("nx");
    nav_top(v, nxm);
    if (nxm) { nav_nx_list(v); PR(v, 11, "RETURN"); return; }
    V_line(v, 19, 1.25, 19, 7.05, C_O); V_line(v, 0, 7.05, 24, 7.05, C_O);
    PR(v, 3, "HDG"); PR(v, 5, "MNVR");
    if (LN.appr == 2) { v.title = "NAV APPR"; PR(v, 7, "MISSD APPR"); }
    else if (LN.appr == 1) PR(v, 7, "ACT APPR");
    else if (!FPL.arr.app.empty() && appr_type_ok()) { if (lnav_appr_avail()) PR(v, 7, "ARM APPR"); else TR(v, 7, "ARM APPR", C_G, true); }
    int sc = 0; const char *st = nav_status(&sc);
    if (st) TC(v, 8, st, sc, true);
    nav_bottom(v);
  } else {
    bool gps = POS.valid && !SETTINGS.gps_desel;
    LB(v, 2, 1, "FMS1 POS"); PL(v, 3, sub_s(latlon_txt(POS.lat, POS.lon), 1, 21), C_G);
    T(v, 5, 1, F("FMS1 Q: %02d", gps ? 1 : 12), C_G);
    T(v, 6, 1, gps ? "GPS" : "DR", C_G, true);
    PR(v, 7, "UPDATE SENS"); PR(v, 9, "SENSORS");
    PL(v, 11, "HOLD POS"); PR(v, 11, "RETURN");
  }
}
static void nav_lsk(char s, int r, int sub) {
  if (sub == 2) {
    if (s == 'L' && r == 1) { CTX.g[0] = 0; goto_page("DEFPOS"); }
    else if (s == 'L' && r == 5) goto_page("HOLDPOS");
    else if (s == 'R' && r == 3) flash("SENSORS UPDATED");
    else if (s == 'R' && r == 4) goto_page("DATA", 3);
    else if (s == 'R' && r == 5) UI.sub = 1;
    return;
  }
  if (cur_is("nx")) { if (s == 'L' && r == 3) set_cursor("nx"); else if (s == 'R' && r == 5) UI.cur = ""; return; }
  if (s == 'R' && r == 3) {
    if (LN.appr == 2) { const char *e = nullptr; if (!lnav_missed_appr(&e)) flash(e ? e : "INVALID"); }
    else if (LN.appr == 1) { if (lnav_act_appr()) goto_page("HDGPG"); }
    else if (!FPL.arr.app.empty()) { if (!lnav_arm_appr()) flash("APPR NOT AVAILABLE"); }
    return;
  }
  if (s == 'L' && r == 1) set_cursor("fr");
  else if (s == 'L' && r == 2) set_cursor("to");
  else if (s == 'L' && r == 3 && LN.to_it) set_cursor("nx");
  else if (s == 'R' && r == 1) goto_page("HDGPG");
  else if (s == 'R' && r == 2) goto_page("MNVR");
}

// ---------------------------------------------------------------- NAV HEADING
static void hdg_open() { UI.cur = "hdg"; UI.buf = ""; }
static void hdg_build(View &v, int) {
  if (LN.icpt_done) { LN.icpt_done = false; UI.page = "NAV"; UI.sub = 1; UI.cur = ""; }
  v.title = "NAV"; v.nopage = true;
  bool active = LN.mode == "HDG";
  if (active) TC(v, 2, LN.hdg_icpt ? "INTERCEPT" : "HDG SEL", C_C, true);
  nav_top(v, false, true);
  V_line(v, 0, 7.05, 24, 7.05, C_O);
  LBR(v, 2, "CMD HDG");
  double cmd = active ? LN.hdg_sel : POS.hdg_mag;
  const char *txt = active ? F("%s %s", LN.hdg_dir ? F("%c", LN.hdg_dir) : "", fmt_crs(cmd)) : fmt_crs(cmd);
  FLD(v, 3, 1, txt, active ? C_M : C_G, "hdg", 5, true);
  if (active && LN.hdg_icpt) PR(v, 5, "HDG SEL");
  else if (lnav_hdg_icpt_possible(cmd)) PR(v, 5, "INTERCEPT");
  else TR(v, 5, "NO INTCPT", C_G, true);
  PR(v, 7, "MNVR");
  nav_bottom(v, true);
  PR(v, 11, active ? "CNCL HDG" : "RETURN");
}
static void hdg_lsk(char s, int r, int) {
  if (s == 'L' && r == 1) set_cursor("fr");
  else if (s == 'L' && r == 2) set_cursor("to");
  else if (s == 'R' && r == 1) set_cursor("hdg");
  else if (s == 'R' && r == 2) {
    if (LN.mode == "HDG" && LN.hdg_icpt) lnav_set_icpt(false);
    else {
      double cmd = LN.mode == "HDG" ? LN.hdg_sel : POS.hdg_mag;
      if (!lnav_hdg_icpt_possible(cmd)) { flash("NO INTCPT"); return; }
      if (LN.mode != "HDG") lnav_cmd_hdg(cmd, 0);
      lnav_set_icpt(true);
    }
  } else if (s == 'R' && r == 3) goto_page("MNVR");
  else if (s == 'R' && r == 5) { if (LN.mode == "HDG") lnav_cancel_hdg(); else goto_page("NAV"); }
}
void buf_toggle_suffix(char a, char b, bool cycle_off) {
  int l = UI.buf.len();
  char last = l ? UI.buf.s[l - 1] : 0;
  if (last == a) UI.buf.s[l - 1] = b;
  else if (last == b) { if (cycle_off) UI.buf.s[l - 1] = 0; else UI.buf.s[l - 1] = a; }
  else { char x[2] = {a, 0}; UI.buf.cat(x); }
}
static int hdg_fields(const char *id, int op, const char *b, const char **err) {
  if (streq(id, "fr") || streq(id, "to")) return op == FE_HAS ? 1 : (op == FE_PM ? -1 : nav_fields(id, op, b, err));
  if (!streq(id, "hdg")) return op == FE_HAS ? 0 : -1;
  if (op == FE_HAS) return 1;
  if (op == FE_PM) { buf_toggle_suffix('L', 'R', false); return 1; }
  if (!*b) { lnav_cmd_hdg(POS.hdg_mag, 0); return 1; }
  int l = slen(b);
  if ((b[0] == 'L' || b[0] == 'R') && l > 1 && is_digits(b + 1)) {
    lnav_cmd_hdg(POS.hdg_mag + (b[0] == 'R' ? 1 : -1) * tonum(b + 1), b[0]); return 1;
  }
  char d = 0; char num[8];
  if (l >= 2 && (b[l - 1] == 'L' || b[l - 1] == 'R')) { d = b[l - 1]; l--; }
  if (l < 1 || l > 3) { *err = "INVALID ENTRY"; return 0; }
  std::memcpy(num, b, l); num[l] = 0;
  if (!is_digits(num) || tonum(num) > 360) { *err = "INVALID ENTRY"; return 0; }
  double h = tonum(num);
  if (!d) d = norm180(h - POS.hdg_mag) >= 0 ? 'R' : 'L';
  lnav_cmd_hdg(h, d); return 1;
}

// ---------------------------------------------------------------- MANEUVER
static void mnvr_build(View &v, int) {
  v.title = "MANEUVER"; v.nopage = true;
  const Hold *h = LN.has_hold ? &LN.hold : nullptr;
  PL(v, 3, "HOLDING DEFN");
  if (h && h->active) {
    if (h->exit) { T(v, 5, 2, "PROCEED", C_C, true); PL(v, 9, "CONTINUE HOLD"); } else PL(v, 5, "PROCEED");
    if (h->term == "HA" || h->term == "HF") PL(v, 9, "CONTINUE HOLD");
    PL(v, 7, "DISARM HOLD");
  } else if (h && h->armed) PL(v, 7, "DISARM HOLD");
  PR(v, 3, "HDG "); PR(v, 5, LN.mode == "PVOR" ? "CNCL PVOR" : "PVOR "); PR(v, 7, "SXTK "); PR(v, 11, "RETURN");
}
static void mnvr_lsk(char s, int r, int) {
  Hold *h = LN.has_hold ? &LN.hold : nullptr;
  if (s == 'L' && r == 1) goto_page("HOLDFIX");
  else if (s == 'L' && r == 2 && h && h->active) { if (!h->exit) exit_hold(); }
  else if (s == 'L' && r == 4 && h && h->active) { h->exit = false; h->term = "HM"; dlog(1, "HOLD continue (HM)"); }
  else if (s == 'L' && r == 3 && h) {
    bool active = h->active;
    cancel_hold(false);
    if (active && LN.to_it) { int ti = to_index(); int j = ti ? next_wpt(ti) : 0; if (j) lnav_dto(IT(j).uid, 0); }
  } else if (s == 'R' && r == 1) goto_page("HDGPG");
  else if (s == 'R' && r == 2) { if (LN.mode == "PVOR") lnav_cancel_pvor(); else goto_page("PVOR"); }
  else if (s == 'R' && r == 3) goto_page("SXTK");
  else if (s == 'R' && r == 5) goto_page("NAV");
}

// ---------------------------------------------------------------- HOLD FIX / HOLDING
int fpl_wpt_list(int from, int *out, int max) {
  int n = 0;
  if (!from) { from = to_index(); if (!from) from = 1; }
  for (int k = from; k <= FPL.n && n < max; k++) if (IT(k).t == IT_WPT) out[n++] = k;
  return n;
}
static int holdfix_n() { int l[MAXI]; int n = fpl_wpt_list(0, l, MAXI); int p = (n + 6) / 7; return p < 1 ? 1 : p; }
static void holdfix_open() { UI.cur = "fix"; UI.buf = ""; }
static void holdfix_build(View &v, int sub) {
  v.title = "HOLD FIX";
  int l[MAXI]; int n = fpl_wpt_list(0, l, MAXI);
  int ti = to_index();
  for (int i = 1; i <= 7; i++) {
    int idx = (sub - 1) * 7 + i;
    if (idx > n) break;
    int k = l[idx - 1];
    T(v, i + 2, 12, num2(k), C_W); if (k == ti) T(v, i + 2, 15, ">", C_W);
    T(v, i + 2, 16, IT(k).w.id.c(), k == ti ? C_M : C_G);
  }
  LB(v, 4, 1, "HOLD FIX"); FLD(v, 5, 1, ti ? F("%d", ti) : "", C_G, "fix", 5);
}
static void holdfix_lsk(char s, int r, int) { if (s == 'L' && r == 2) set_cursor("fix"); }
static void cb_holdfix(const Wpt &w) { CTX.has_hold_fix = true; CTX.hold_fix = w; CTX.after_wi = "HOLD"; }
static int holdfix_fields(const char *id, int op, const char *b, const char **) {
  if (!streq(id, "fix")) return op == FE_HAS ? 0 : -1;
  if (op == FE_HAS) return 1;
  if (op == FE_PM) return -1;
  const char *bb = b;
  if (!*bb) { int ti = to_index(); if (!ti) return 0; bb = F("%d", ti); }
  double n = tonum(bb);
  if (has(n) && n >= 1 && n <= FPL.n && IT((int)n).t == IT_WPT) { CTX.has_hold_fix = true; CTX.hold_fix = IT((int)n).w; goto_page("HOLD"); return 1; }
  ask_wpt(bb, pos_wpt(), cb_holdfix);
  return 1;
}

Hold *HD() { return (CTX.hd_ln && LN.has_hold) ? &LN.hold : &CTX.hd; }
void hold_retrue(Hold *h) {
  if (h && h->fix.valid() && (h->armed || h->active)) { h->inbd_true = norm360(h->inbd + magvar_at(h->fix.lat, h->fix.lon)); FPL.ver++; }
}
void hold_open() {
  if (LN.has_hold) { CTX.hd = LN.hold; CTX.hd_ln = true; CTX.hd_has = true; return; }
  CTX.hd_ln = false; CTX.hd_has = true;
  Hold d; d.inbd = 0; d.turn = 'R'; d.leg_min = 1.0; d.entry = "AUTO";
  bool hasfix = false;
  if (CTX.has_hold_fix) { d.fix = CTX.hold_fix; hasfix = true; }
  else if (LN.to_it) { d.fix = itp(LN.to_it)->w; hasfix = true; }
  CTX.has_hold_fix = false;
  if (hasfix) {
    const Wpt &fix = d.fix;
    const navdb::Hold *pub = published_hold(fix.id.c(), fix.region.empty() ? nullptr : fix.region.c());
    const HoldDef *hit = nullptr;
    for (int k = 1; k <= FPL.n; k++) { const Item &it = IT(k); if (it.t == IT_WPT && it.w.id == fix.id && it.hold.has) hit = &it.hold; }
    if (hit) { d.inbd = nz(hit->inbd_mag); d.turn = hit->turn ? hit->turn : 'R'; d.leg_nm = hit->leg_nm; d.leg_min = hit->leg_min; }
    else if (pub) {
      d.inbd = pub->inbd; d.turn = pub->turn;
      d.leg_min = pub->leg_min > 0 ? pub->leg_min : NIL; d.leg_nm = pub->leg_nm > 0 ? pub->leg_nm : NIL; d.pub = true;
    } else {
      Wpt frw; bool hasfr = false;
      if (LN.to_it && itp(LN.to_it)->w.id == fix.id && itp(LN.to_it)->w.lat == fix.lat && itp(LN.to_it)->w.lon == fix.lon) {
        if (LN.has_fr_pt) { frw.lat = LN.fr_pt.lat; frw.lon = LN.fr_pt.lon; hasfr = true; }
        else if (LN.fr_it) { frw = itp(LN.fr_it)->w; hasfr = true; }
      }
      if (!hasfr)
        for (int k = 1; k <= FPL.n; k++) {
          const Item &it = IT(k);
          if (it.t == IT_WPT && it.w.id == fix.id) { int pk = prev_wpt_index(k); if (pk) { frw = IT(pk).w; hasfr = true; } break; }
        }
      if (!hasfr) { frw.lat = POS.lat; frw.lon = POS.lon; }
      if (gc_dist(frw.lat, frw.lon, fix.lat, fix.lon) > 0.05) d.inbd = norm360(gc_brg(fix.lat, fix.lon, frw.lat, frw.lon) + 180 - POS.magvar);
    }
    if (isnil(d.leg_min) && isnil(d.leg_nm)) d.leg_min = 1.0;
  }
  CTX.hd = d;
}
static bool hold_fix_on_fpl(const Hold *h) {
  if (!h->fix.valid()) return false;
  int ti = to_index(); if (!ti) ti = 1;
  for (int k = ti; k <= FPL.n; k++) if (IT(k).t == IT_WPT && IT(k).w.id == h->fix.id) return true;
  return false;
}
static int hold_n() { return 2; }
static void hold_build(View &v, int sub) {
  const Hold *h = HD();
  v.title = "HOLDING";
  bool hasfix = h->fix.valid();
  if (sub == 2) {
    LB(v, 2, 1, "FIX"); T(v, 3, 1, hasfix ? h->fix.id.c() : "-----", C_G);
    LB(v, 4, 1, "PUBLISHED"); T(v, 5, 1, h->pub ? "YES" : "NO", C_G);
    LB(v, 6, 1, "CIRCUITS"); T(v, 7, 1, F("%d", h->circuits), C_G);
    LB(v, 8, 1, "PHASE"); T(v, 9, 1, h->active ? h->phase.c() : (h->armed ? "ARMED" : "-"), C_G);
    LBR(v, 2, "SPEED"); TR(v, 3, F("%d", (int)std::floor(POS.gs)), C_G);
    PR(v, 11, "RETURN");
    return;
  }
  LB(v, 2, 1, "FIX"); FLD(v, 3, 1, hasfix ? h->fix.id.c() : "-----", C_G, "fix", 5);
  LB(v, 4, 1, "INBD"); FLD(v, 5, 1, F("%03d", (int)lua_mod(std::floor(h->inbd + 0.5), 360)), C_G, "inbd", 3);
  LB(v, 6, 1, "DIR"); FLD(v, 7, 1, F("%03d", (int)lua_mod(std::floor(h->inbd + 180.5), 360)), C_G, "dir", 3);
  LB(v, 8, 1, "TURN"); T(v, 9, 1, h->turn == 'L' ? "LEFT" : "RIGHT", C_G);
  LBR(v, 2, "TIME"); FLD(v, 3, 1, has(h->leg_min) ? F("%.1f", h->leg_min) : "-.-", C_G, "lt", 4, true);
  double gs = POS.gs > 150 ? POS.gs : 150;
  LBR(v, 4, "DIST"); FLD(v, 5, 1, has(h->leg_nm) ? F("%.1f", h->leg_nm) : F("%.1f", nz(h->leg_min, 1) * gs / 60), C_G, "ld", 4, true);
  LBR(v, 6, "ETA");
  const char *eta = "--:--";
  if (hasfix) { double d = gc_dist(POS.lat, POS.lon, h->fix.lat, h->fix.lon); if (POS.gs > 50) eta = hhmm(POS.zulu + d / POS.gs * 3600); }
  TR(v, 7, eta, C_G);
  const char *e = !h->entry_used.empty() ? h->entry_used.c() : (!h->entry.empty() && h->entry != "AUTO") ? h->entry.c() : (hasfix ? lnav_hold_entry(h, nullptr) : "AUTO");
  const char *en = streq(e, "DIRECT") ? "DRECT" : streq(e, "PARALLEL") ? "PARLL" : streq(e, "TEARDROP") ? "TRDRP" : e;
  LBR(v, 8, "ENTRY");
  if (h->active) TR(v, 9, en, C_G);
  else TR(v, 9, F("%s%c", en, ARR_R), (!h->entry.empty() && h->entry != "AUTO") ? C_C : C_G);
  V_line(v, 5.8, 1.15, 17.85, 1.15, C_O); V_line(v, 17.85, 1.15, 17.85, 9.95, C_O);
  V_line(v, 17.85, 9.95, 5.8, 9.95, C_O); V_line(v, 5.8, 9.95, 5.8, 1.15, C_O);
  v.special = VS_HOLD; v.sp[0] = h->turn == 'L' ? 1 : 0;
  if (h->active) PL(v, 11, "DISARM HOLD");
  else if (h->armed || !hold_fix_on_fpl(h)) PL(v, 11, "DTO HOLD");
  else FLD(v, 11, 1, F("%cARM HOLD", ARR_L), C_W, nullptr);
  PR(v, 11, "RETURN");
}
static void hold_lsk(char s, int r, int sub) {
  if (!CTX.hd_has || sub != 1) { if (s == 'R' && r == 5) goto_page("NAV"); return; }
  Hold *h = HD();
  if (s == 'L' && r <= 3) {
    if (h->active) { flash("HOLD ACTIVE"); return; }
    static const char *F3[3] = {"fix", "inbd", "dir"};
    set_cursor(F3[r - 1]);
  } else if (s == 'L' && r == 4) { if (!h->active) h->turn = h->turn == 'L' ? 'R' : 'L'; }
  else if (s == 'R' && r == 1) set_cursor("lt");
  else if (s == 'R' && r == 2) set_cursor("ld");
  else if (s == 'R' && r == 4) { if (!h->active) goto_page("HOLDENTRY", 1, true); }
  else if (s == 'L' && r == 5) {
    if (h->active) { cancel_hold(false); CTX.hd_has = false; hold_open(); }
    else if (h->armed || !hold_fix_on_fpl(h)) {
      if (!h->fix.valid()) { flash("NO FIX"); return; }
      if (!h->armed) { h->inbd_true = norm360(h->inbd + magvar_at(h->fix.lat, h->fix.lon)); h->armed = true; h->phase = "ARMED"; }
      int itk = 0; int ti = to_index(); if (!ti) ti = 1;
      for (int k = ti; k <= FPL.n; k++) if (IT(k).t == IT_WPT && IT(k).w.id == h->fix.id) { itk = k; break; }
      Hold hc = *h;
      if (itk) lnav_dto(IT(itk).uid, 0); else lnav_dto_new(hc.fix, 0);
      LN.hold = hc; LN.has_hold = true; CTX.hd_ln = true;
      hold_item_insert(LN.hold); goto_page("NAV");
    } else {
      if (!h->fix.valid()) { flash("NO FIX"); return; }
      arm_hold(*h);
      CTX.hd_ln = true;
    }
  } else if (s == 'R' && r == 5) goto_page("NAV");
}
static void cb_hold_fix(const Wpt &w) { CTX.has_hold_fix = true; CTX.hold_fix = w; LN.has_hold = false; hold_open(); }
static int hold_fields(const char *id, int op, const char *b, const char **err) {
  static const char *ids[5] = {"fix", "inbd", "dir", "lt", "ld"};
  int f = -1; for (int i = 0; i < 5; i++) if (streq(id, ids[i])) f = i;
  if (op == FE_HAS) return f >= 0;
  if (f < 0 || op == FE_PM) return -1;
  double c = tonum(b);
  Hold *h = HD();
  switch (f) {
    case 0:
      if (has(c) && c >= 1 && c <= FPL.n && IT((int)c).t == IT_WPT) { CTX.has_hold_fix = true; CTX.hold_fix = IT((int)c).w; LN.has_hold = false; hold_open(); return 1; }
      ask_wpt(b, pos_wpt(), cb_hold_fix); return 1;
    case 1: if (isnil(c) || c > 360) { *err = "INVALID ENTRY"; return 0; } h->inbd = lua_mod(c, 360); h->pub = false; hold_retrue(h); return 1;
    case 2: if (isnil(c) || c > 360) { *err = "INVALID ENTRY"; return 0; } h->inbd = lua_mod(c + 180, 360); h->pub = false; hold_retrue(h); return 1;
    case 3: if (isnil(c) || c <= 0 || c > 10) { *err = "INVALID ENTRY"; return 0; } h->leg_min = c; h->leg_nm = NIL; return 1;
    default: if (isnil(c) || c <= 0 || c > 50) { *err = "INVALID ENTRY"; return 0; } h->leg_nm = c; h->leg_min = NIL; return 1;
  }
}

// ---------------------------------------------------------------- PVOR / SXTK
static void pvor_build(View &v, int) {
  v.title = "PVOR";
  bool hw = false; Wpt w; double crs = NIL; int inbound = -1;   // -1 nil
  if (LN.has_pvor) { hw = true; w = LN.pvor.w; crs = LN.pvor.crs; inbound = LN.pvor.inbound ? 1 : 0; }
  else if (CTX.has_pv) { hw = true; w = CTX.pv_w; }
  LBR(v, 2, "WPT"); FLD(v, 3, 1, hw ? w.id.c() : "-----", C_G, "w", 5, true);
  const char *dash = F("---%c", DEG);
  LBR(v, 4, "DESIRED TRACK"); FLD(v, 5, 1, (has(crs) && inbound >= 0) ? crs_deg(crs) : dash, C_G, "dt", 4, true);
  LBR(v, 6, "RADIAL", 19);
  T(v, 7, 12, "INBOUND", C_W, true); FLD(v, 7, 1, (inbound == 1 && has(crs)) ? crs_deg(norm360(crs + 180)) : dash, C_G, "in", 4, true);
  T(v, 9, 12, "OUTBOUND", C_W, true); FLD(v, 9, 1, (inbound == 0 && has(crs)) ? crs_deg(crs) : dash, C_G, "out", 4, true);
  if (LN.mode == "PVOR") PL(v, 11, "CNCL PVOR");
  PR(v, 11, "RETURN");
}
static void pvor_lsk(char s, int r, int) {
  static const char *F4[4] = {"w", "dt", "in", "out"};
  if (s == 'R' && r <= 4) set_cursor(F4[r - 1]);
  else if (s == 'L' && r == 5) lnav_cancel_pvor();
  else if (s == 'R' && r == 5) goto_page("MNVR");
}
static void cb_pv(const Wpt &w) { CTX.has_pv = true; CTX.pv_w = w; }
static int pvor_fields(const char *id, int op, const char *b, const char **err) {
  int f = streq(id, "w") ? 0 : streq(id, "dt") ? 1 : streq(id, "in") ? 2 : streq(id, "out") ? 3 : -1;
  if (op == FE_HAS) return f >= 0;
  if (f < 0 || op == FE_PM) return -1;
  double c = tonum(b);
  if (f == 0) {
    if (has(c) && c >= 1 && c <= FPL.n && IT((int)c).t == IT_WPT) { CTX.has_pv = true; CTX.pv_w = IT((int)c).w; UI.cur = "dt"; return 1; }
    ask_wpt(b, pos_wpt(), cb_pv); return 1;
  }
  const Wpt *pw = CTX.has_pv ? &CTX.pv_w : (LN.has_pvor ? &LN.pvor.w : nullptr);
  if (isnil(c) || !pw) { *err = "INVALID ENTRY"; return 0; }
  Wpt w = *pw;
  if (f == 1) lnav_pvor(w, c, true); else if (f == 2) lnav_pvor(w, norm360(c + 180), true); else lnav_pvor(w, c, false);
  return 1;
}
static void sxtk_build(View &v, int) {
  v.title = "SXTK"; v.nopage = true;
  LB(v, 2, 1, "OFFSET");
  FLD(v, 3, 1, LN.offset != 0 ? F("%s%4.1f", LN.offset > 0 ? "R" : "L", std::fabs(LN.offset)) : "L/R --.-", C_G, "off", 5);
  LB(v, 4, 1, "PARALLEL TO ACTIVE FPL");
  if (LN.offset != 0) PL(v, 11, "CNCL SXTK");
  PR(v, 11, "RETURN");
  if (!has_cur() && LN.offset == 0) UI.cur = "off";
}
static void sxtk_lsk(char s, int r, int) {
  if (s == 'L' && r == 1) set_cursor("off");
  else if (s == 'L' && r == 5) lnav_set_offset(0);
  else if (s == 'R' && r == 5) goto_page("MNVR");
}
static bool numdot(const char *s) { if (!*s) return false; for (; *s; s++) if (!((*s >= '0' && *s <= '9') || *s == '.')) return false; return true; }
static int sxtk_fields(const char *id, int op, const char *b, const char **err) {
  if (!streq(id, "off")) return op == FE_HAS ? 0 : -1;
  if (op == FE_HAS) return 1;
  if (op == FE_PM) {
    if (UI.buf.s[0] == 'L') UI.buf.s[0] = 'R';
    else if (UI.buf.s[0] == 'R') UI.buf.s[0] = 'L';
    else { Str<32> t; t.fmt("L%s", UI.buf.c()); UI.buf = t; }
    return 1;
  }
  char side = 0; char num[24]; int l = slen(b);
  if (l > 0 && (b[0] == 'L' || b[0] == 'R') && numdot(b + 1)) { side = b[0]; std::snprintf(num, sizeof num, "%s", b + 1); }
  else if (numdot(b)) std::snprintf(num, sizeof num, "%s", b);
  else if (l > 1 && (b[l - 1] == 'L' || b[l - 1] == 'R')) { side = b[l - 1]; std::snprintf(num, sizeof num, "%.*s", l - 1, b); if (!numdot(num)) num[0] = 0; }
  else num[0] = 0;
  double n = tonum(num);
  if (isnil(n) || n > 99) { *err = "INVALID ENTRY"; return 0; }
  lnav_set_offset(side == 'L' ? -n : n); return 1;
}

// ---------------------------------------------------------------- D TO
static void dto_open() { CTX.dto_dir = "AUTO"; UI.cur = "dto"; UI.buf = ""; }
static void dto_build(View &v, int sub) {
  v.title = "D TO";
  T(v, 2, 4, "DIRECT", C_G); FLD(v, 2, 12, "", C_G, "dto", 6);
  int l[MAXI]; int n = fpl_wpt_list(0, l, MAXI);
  int ti = to_index();
  for (int i = 1; i <= 7; i++) {
    int idx = (sub - 1) * 7 + i; if (idx > n) break;
    int k = l[idx - 1];
    T(v, i + 2, 1, num2(k), C_W); if (k == ti) T(v, i + 2, 4, ">", C_W);
    T(v, i + 2, 5, IT(k).w.id.c(), k == ti ? C_M : C_G);
  }
  const char *d = CTX.dto_dir.c();
  struct O { int r; const char *t, *k; } o[3] = {{3, "LEFT", "L"}, {5, "RIGHT", "R"}, {7, "AUTO", "AUTO"}};
  for (auto &x : o) { if (streq(d, x.k)) TR(v, x.r, x.t, C_C); else PR(v, x.r, x.t); }
  PR(v, 9, "HOLDING"); PL(v, 11, "PVOR"); PR(v, 11, "RETURN");
}
static void dto_lsk(char s, int r, int) {
  if (s == 'R' && r == 1) CTX.dto_dir = "L";
  else if (s == 'R' && r == 2) CTX.dto_dir = "R";
  else if (s == 'R' && r == 3) CTX.dto_dir = "AUTO";
  else if (s == 'R' && r == 4) goto_page("HOLDFIX");
  else if (s == 'L' && r == 5) goto_page("PVOR");
  else if (s == 'R' && r == 5) go_back();
  if (s == 'R' && r <= 3) UI.cur = "dto";
}
static char dto_dirc() { return CTX.dto_dir == "AUTO" ? 0 : CTX.dto_dir.s[0]; }
static void cb_dto_off(const Wpt &w) { lnav_dto_new(w, dto_dirc()); CTX.want_nx = true; CTX.after_wi = "NAV"; }
static int dto_fields(const char *id, int op, const char *b, const char **err) {
  if (!streq(id, "dto")) return op == FE_HAS ? 0 : -1;
  if (op == FE_HAS) return 1;
  if (op == FE_PM) return -1;
  if (!*b) return 0;
  double n = tonum(b);
  char dir = dto_dirc();
  if (has(n)) {
    if (n < 1 || n > FPL.n || IT((int)n).t != IT_WPT) { *err = "INVALID ENTRY"; return 0; }
    lnav_dto(IT((int)n).uid, dir); goto_page("NAV"); return 1;
  }
  int ti = to_index(); if (!ti) ti = 1;
  for (int k = ti; k <= FPL.n; k++) if (IT(k).t == IT_WPT && IT(k).w.id == b) { lnav_dto(IT(k).uid, dir); goto_page("NAV"); return 1; }
  ask_wpt(b, pos_wpt(), cb_dto_off);
  return 1;
}

// ---------------------------------------------------------------- FPL
int fpl_rows(int *out, int max) {
  int n = 0;
  bool comp = CTX.fpl_mode == "COMPRESSED";
  for (int k = 1; k <= FPL.n && n < max - 1; k++) {
    const Item &it = IT(k);
    if (comp && it.t == IT_WPT && !it.via.empty() && it.via != "DIR" && it.proc.empty()) {
      bool nxsame = k + 1 <= FPL.n && IT(k + 1).via == it.via;
      if (!nxsame) out[n++] = k;
    } else out[n++] = k;
  }
  out[n++] = FPL.n + 1;
  return n;
}
static int fpl_n() { int r[MAXI + 1]; int n = fpl_rows(r, MAXI + 1); int p = (n + 4) / 5; return p < 1 ? 1 : p; }
static void fpl_prevnext(int d) {
  int n = fpl_n();
  if (d < 0 && UI.sub == 1) { goto_page("FPLSUM", 1, true); return; }
  if (d > 0 && UI.sub == n) { goto_page("FPLSUM", 1, true); return; }
  UI.sub += d; UI.cur = ""; UI.del_armed = 0;
}
static int sel_line() { return (UI.cur.s[0] == 'L' && UI.cur.s[1] >= '1' && UI.cur.s[1] <= '9' && !UI.cur.s[2]) ? UI.cur.s[1] - '0' : 0; }
static const Hold *item_hold(const Item &it) { return (it.t == IT_HOLD && LN.has_hold && LN.hold.id == it.hold_ref) ? &LN.hold : nullptr; }
static void fpl_build(View &v, int sub) {
  v.title = "FPL";
  int rows[MAXI + 1]; int nr = fpl_rows(rows, MAXI + 1);
  int ti = to_index();
  int selected = sel_line();
  const char *mode = CTX.fpl_mode.c();
  bool defn = streq(mode, "DEFN");
  if (!selected && !defn) LBR(v, 2, streq(mode, "PPOS") ? "PPOS" : (streq(mode, "DEST") ? "TO DEST" : "ALT/FL"));
  for (int i = 1; i <= 5; i++) {
    int idx = (sub - 1) * 5 + i;
    if (idx > nr) continue;
    int k = rows[idx - 1];
    int r = 2 * i + 1;
    const char *fid = F("L%d", i);
    if (k <= FPL.n) {
      Item &it = IT(k);
      int col = k == ti ? C_M : C_G;
      if (it.t == IT_WPT) {
        T(v, r, 1, num2(k), C_W); if (k == ti) T(v, r, 3, ">", col);
        bool nxh = k + 1 <= FPL.n && IT(k + 1).t == IT_HOLD;
        FLD(v, r, 4, F("%s%s", it.w.id.c(), (it.ovfly || nxh) ? "*" : ""), col, fid, 7);
        bool flt = is_floating(&it);
        if (!selected && !defn) {
          if (!flt) T(v, r, 12, fpl_eta_txt(k, ti), col);
          else if (!it.nav_id.empty()) T(v, r, 13, it.nav_id.c(), col);
        }
        int pk = prev_wpt_index(k);
        const Wpt *a = pk ? &IT(pk).w : nullptr;
        if (defn) {
          if (it.has_cond || it.w.id.s[0] == '(') T(v, r, 12, "FLOATING WPT", col, true);
          else { const char *ll = latlon_txt(it.w.lat, it.w.lon); T(v, r, 12, sub_s(ll, 1, 8), col, true); T(v, r - 1, 12, sub_s(ll, 10), col, true); }
        } else if (streq(mode, "PPOS")) {
          if (!flt) { Wpt p = pos_wpt(); double c, d; leg_data(&p, &it.w, &c, &d); TR(v, r - 1, crs_deg(c), col, true, 8); TR(v, r - 1, F("%sNM", fmt_dist(d)), col, true, 17); }
        } else if (streq(mode, "CLEARANCE")) {
          T(v, r - 1, 3, it.via.empty() ? "DIR" : it.via.c(), col, true);
        } else if (a && it.proc == "RWYDEP") {
        } else if (a) {
          const char *lbl = !it.proc.empty() ? leg_label(&it, DEGS) : nullptr;
          if (lbl) T(v, r - 1, 3, lbl, col, true);
          else { double c, d; leg_data(a, &it.w, &c, &d); TR(v, r - 1, crs_deg(c), col, true, 8); TR(v, r - 1, F("%sNM", fmt_dist(d)), col, true, 17); }
        }
        if (!selected && !defn) {
          const char *ct = (flt && !it.alt.has()) ? "" : cons_txt(it.alt);
          if (it.hold.has) T(v, r, 12, F("HOLD %s", it.hold.turn == 'L' ? "L" : "R"), C_C);
          TR(v, r, ct, it.alt.has() ? (it.alt.pilot ? C_C : C_G) : C_G);
          const char *rid = F("R%d", i);
          if (cur_is(rid)) FLD(v, r, 1, it.alt.has() ? fmt_alt(it.alt.a1, FPL.ta) : "", C_G, rid, 6, true);
        }
      } else if (it.t == IT_HOLD && item_hold(it)) {
        const Hold *h = item_hold(it);
        int hc = h->active ? C_M : C_G;
        T(v, r - 1, 2, F("%cHLD%03d%c", ARR_R, (int)lua_mod(std::floor(h->inbd + 0.5), 360), DEG), hc, true);
        T(v, r - 1, 12, h->fix.id.c(), hc, true);
        const char *term = (h->term == "HA" && has(h->alt)) ? F("(%dFT)", (int)std::floor(h->alt)) : (h->term == "HF" && h->fix.valid()) ? h->fix.id.c() : "(HOLD)";
        T(v, r, 1, num2(k), C_W); FLD(v, r, 4, term, hc, fid, 7);
        if (!selected) T(v, r, 12, fpl_eta_txt(k - 1, ti), hc);
      } else {
        T(v, r, 1, num2(k), C_W);
        FLD(v, r, 4, !it.label.empty() ? it.label.c() : (it.t == IT_DISC ? "DISC" : it.t == IT_EOA ? "EOA" : "HOLD"), C_W, fid, 9);
      }
    } else {
      T(v, r, 1, num2(k), C_W);
      if (cur_is(fid)) FLD(v, r, 4, "", C_G, fid, 7);
    }
  }
  if (selected) {
    int idx = (sub - 1) * 5 + selected;
    int k = idx <= nr ? rows[idx - 1] : 0;
    V_line(v, 17.9, 1.3, 17.9, 11, C_W, 1.5);
    if (k && k <= FPL.n) {
      const Item &it = IT(k);
      if (UI.del_armed == k) PRI(v, 3, "DEL"); else PR(v, 3, "DEL");
      if (it.t == IT_WPT) { PR(v, 5, "INFO"); PR(v, 9, "OVFLY", it.ovfly ? C_C : C_W); PR(v, 11, "HOLD"); }
      PR(v, 7, "GAP", C_C);
    }
  }
}
static void fpl_lsk(char s, int r, int sub) {
  int rows[MAXI + 1]; int nr = fpl_rows(rows, MAXI + 1);
  int idx = (sub - 1) * 5 + r;
  int k = idx <= nr ? rows[idx - 1] : 0;
  int selected = sel_line();
  if (s == 'L') { if (k) { set_cursor(F("L%d", r)); CTX.ins_pos = k; } return; }
  if (selected) {
    int si = (sub - 1) * 5 + selected;
    int sk = si <= nr ? rows[si - 1] : 0;
    if (!sk || sk > FPL.n) { UI.cur = ""; return; }
    Item &it = IT(sk);
    if (r == 1) {
      if (UI.del_armed == sk) {
        fpl_delete(sk); UI.del_armed = 0; fpl_changed(F("delete line %d", sk));
        int nrows[MAXI + 1]; int nn = fpl_rows(nrows, MAXI + 1);
        int ix = si < nn ? si : nn;
        UI.sub = (ix - 1) / 5 + 1;
        set_cursor(F("L%d", (ix - 1) % 5 + 1)); CTX.ins_pos = nrows[ix - 1];
      } else UI.del_armed = sk;
    } else if (r == 2 && it.t == IT_WPT) confirm_wpt(&it.w, 1, nullptr);
    else if (r == 3) { fpl_insert(sk, item_disc("*GAP*")); UI.cur = ""; fpl_changed(F("gap at %d", sk)); }
    else if (r == 4 && it.t == IT_WPT) { it.ovfly = !it.ovfly; fpl_changed(F("ovfly %s", it.w.id.c())); }
    else if (r == 5 && it.t == IT_WPT) { CTX.has_hold_fix = true; CTX.hold_fix = it.w; LN.has_hold = false; goto_page("HOLD"); }
    return;
  }
  if (k && k <= FPL.n && IT(k).t == IT_WPT) set_cursor(F("R%d", r));
}
static int g_fpl_pos = 0;
static void cb_origin(const Wpt &w) { set_origin(w); lnav_autolink("origin"); }
static void cb_dest(const Wpt &w) { set_dest(w); }
static void cb_dest_link(const Wpt &w) { set_dest(w); lnav_autolink("dest"); }
static void cb_fpl_insert(const Wpt &w) {
  Item it = item_wpt(w); it.via = "DIR";
  fpl_insert(g_fpl_pos, it);
  fpl_changed(F("insert %s at %d", w.id.c(), g_fpl_pos));
  if (!LN.to_it) lnav_autolink("insert");
}
static int fpl_fields(const char *id, int op, const char *b, const char **err) {
  char side = id[0];
  if (!((side == 'L' || side == 'R') && id[1] >= '1' && id[1] <= '5' && !id[2])) return op == FE_HAS ? 0 : -1;
  if (op == FE_HAS) return 1;
  int r = id[1] - '0';
  int rows[MAXI + 1]; int nr = fpl_rows(rows, MAXI + 1);
  int idx = (UI.sub - 1) * 5 + r;
  int k = idx <= nr ? rows[idx - 1] : 0;
  if (side == 'R') {
    if (op == FE_PM) {
      int l = UI.buf.len(); char last = l ? UI.buf.s[l - 1] : 0;
      if (last == 'A') UI.buf.s[l - 1] = 'B'; else if (last == 'B') UI.buf.s[l - 1] = 0; else UI.buf.cat("A");
      return 1;
    }
    if (!k || k > FPL.n || IT(k).t != IT_WPT) return 0;
    Item &it = IT(k);
    if (!*b) return 1;
    if (streq(b, "0") || streq(b, "DEL")) { it.alt = Cons(); fpl_changed(F("alt removed %s", it.w.id.c())); return 1; }
    char num[24]; const char *p = b; if (*p == '-') p++;
    int l = slen(p); char suf = 0;
    if (l && (p[l - 1] == 'A' || p[l - 1] == 'B')) { suf = p[l - 1]; l--; }
    std::snprintf(num, sizeof num, "%.*s", l, p);
    double a = parse_alt(num);
    if (isnil(a)) { *err = "INVALID ENTRY"; return 0; }
    it.alt = Cons(); it.alt.d = suf == 'A' ? '+' : suf == 'B' ? '-' : '@'; it.alt.a1 = a; it.alt.pilot = true;
    fpl_changed(F("alt %s %s", it.w.id.c(), fmt_cons(it.alt, NIL)));
    return 1;
  }
  if (op == FE_PM) return -1;
  if (!k) return 0;
  if (!*b) return 1;
  double n = tonum(b);
  if (has(n) && is_digits(b)) {
    if (n == 99) { fpl_clear(); lnav_set_leg_item(0, 0, "99 delete"); UI.sub = 1; return 1; }
    if (n == 98) { fpl_delete_range(k, FPL.n); fpl_changed(F("98 delete from %d", k)); return 1; }
    if (n > k && n <= FPL.n) { fpl_delete_range(k, (int)n - 1); fpl_changed(F("lines %d-%d deleted (%d moved up)", k, (int)n - 1, (int)n)); return 1; }
    *err = "INVALID ENTRY"; return 0;
  }
  Wpt a;
  if (FPL.n == 0 && is_alpha4(b)) {
    if (!get_airport(b, &a)) { *err = "NOT IN DATA BASE"; return 0; }
    confirm_wpt(&a, 1, cb_origin); return 1;
  }
  if (k <= FPL.n && IT(k).proc == "DEST" && is_alpha4(b)) {
    if (!get_airport(b, &a)) { *err = "NOT IN DATA BASE"; return 0; }
    confirm_wpt(&a, 1, cb_dest); return 1;
  }
  if (!FPL.has_dest && k == FPL.n + 1 && is_alpha4(b) && FPL.has_orig) {
    if (get_airport(b, &a)) { confirm_wpt(&a, 1, cb_dest_link); return 1; }
  }
  if (navdb::airway_exists(b)) {
    Wpt tmp[1];
    if (lookup_ident(b, nullptr, nullptr, nullptr, tmp, 1) == 0) { CTX.awy.has = true; CTX.awy.name = b; CTX.awy.pos = k; goto_page("AWY"); return 1; }
  }
  g_fpl_pos = k;
  CTX.ins_pos = k;
  Wpt tmp; const Wpt *ref = ref_pos(&tmp);
  ask_wpt(b, *ref, cb_fpl_insert);
  return 1;
}

static void fplsum_build(View &v, int) {
  v.title = "FPL SUMMARY"; v.nopage = true;
  LB(v, 2, 1, "DEPART"); LBR(v, 2, "ARRIVE");
  T(v, 3, 1, FPL.has_orig ? FPL.orig.id.c() : "----", C_G); TR(v, 3, FPL.has_dest ? FPL.dest.id.c() : "----", C_G);
  LB(v, 4, 1, "ETD UTC"); LBR(v, 4, "ETA UTC");
  T(v, 5, 1, hhmm(PERF.takeoff_z), C_G); TR(v, 5, hhmm(PERF.eta_dest), C_G);
  LB(v, 6, 6, "LCL"); LB(v, 6, 20, "LCL");
  double tot = 0; const Wpt *prev = nullptr;
  for (int k = 1; k <= FPL.n; k++) {
    const Item &it = IT(k);
    if (it.t == IT_WPT) { if (prev && it.proc != "RWYDEP") tot += gc_dist(prev->lat, prev->lon, it.w.lat, it.w.lon); prev = &it.w; }
    else if (it.t == IT_DISC) prev = nullptr;
  }
  if (tot > 0) {
    TC(v, 3, F("%dNM", (int)std::floor(tot + 0.5)), C_W);
    double tas = POS.tas > 100 ? POS.tas : 400;
    int m = (int)std::floor(tot / tas * 60 + 0.5);
    TC(v, 5, F("%d+%02d", m / 60, m % 60), C_W);
  }
  TC(v, 10, "KGS", C_C);
  T(v, 7, 1, has(PERF.takeoff_z) ? hhmm(PERF.takeoff_z + FUELD.zulu_off * 3600) : "--:--", C_G);
  TR(v, 7, has(PERF.eta_dest) ? hhmm(PERF.eta_dest + FUELD.zulu_off * 3600) : "--:--", C_G);
  LB(v, 8, 1, "TAS (MAN)"); LBR(v, 8, "RESERVES");
  T(v, 9, 1, F("%d", (int)std::floor(POS.tas)), C_G); TR(v, 9, F("%d", (int)(FUELD.alt_f + FUELD.hold_f + FUELD.extra)), C_G);
  LB(v, 10, 1, "FF (MAN)"); LBR(v, 10, "MIN FUEL");
  T(v, 11, 1, F("%d", (int)std::floor(POS.ff)), C_G); TR(v, 11, has(PERF.fuel_dest) ? F("%d", (int)std::floor(PERF.fuel_dest)) : "-----", C_G);
}
static void fplsum_prevnext(int d) { goto_page("FPL", d > 0 ? 1 : fpl_n(), true); }

static int two() { return 2; }
static void fplmenu_build(View &v, int sub) {
  v.title = "FPL MENU";
  const char *m = CTX.fpl_mode.c();
  if (sub == 1) {
    PL(v, 3, "COMPRESSED", streq(m, "COMPRESSED") ? C_C : C_W); PR(v, 3, "STORE FPL");
    PL(v, 5, "CLEARANCE", streq(m, "CLEARANCE") ? C_C : C_W); if (xfill_avail("FPL")) PR(v, 5, "XFILL FPL");
    PL(v, 7, "PPOS TO WPT", streq(m, "PPOS") ? C_C : C_W); PR(v, 7, "RAIM PRED", C_C);
    PL(v, 9, "DEPART"); PR(v, 9, "ARRIVE");
    PL(v, 11, CTX.clr_armed ? "CONFIRM DEL" : "DELETE FPL", CTX.clr_armed ? C_Y : C_W); PR(v, 11, "RETURN");
    if (cur_is("store")) { LB(v, 2, 14, "NAME"); FLD(v, 4, 1, "", C_G, "store", 8, true); }
  } else {
    PL(v, 5, "WPT TO DEST", streq(m, "DEST") ? C_C : C_W); PR(v, 5, "TEMP COMP");
    LBR(v, 6, "FLT NBR"); FLD(v, 7, 1, !FPL.flt_id.empty() ? FPL.flt_id.c() : "-------", C_G, "flt", 7, true);
    PL(v, 7, "WPT DEFN"); PL(v, 9, "FPL WIND"); PR(v, 11, "RETURN");
  }
}
static void fpl_mode_set(const char *m) { if (CTX.fpl_mode == m) CTX.fpl_mode = "NORMAL"; else CTX.fpl_mode = m; goto_page("FPL"); }
static void fplmenu_lsk(char s, int r, int sub) {
  if (sub == 1) {
    if (s == 'L') {
      if (r == 1) fpl_mode_set("COMPRESSED");
      else if (r == 2) fpl_mode_set("CLEARANCE");
      else if (r == 3) fpl_mode_set("PPOS");
      else if (r == 4) goto_page("DEPART");
      else if (r == 5) {
        if (CTX.clr_armed) { fpl_clear(); lnav_set_leg_item(0, 0, "delete fpl"); CTX.clr_armed = false; goto_page("FPL"); }
        else CTX.clr_armed = true;
      }
    } else {
      if (r == 1) set_cursor("store");
      else if (r == 2) { if (xfill_avail("FPL")) fms_xfill("FPL"); }
      else if (r == 3) flash("RAIM AVAILABLE");
      else if (r == 4) goto_page("ARRIVE");
      else if (r == 5) goto_page("FPL");
    }
  } else {
    if (s == 'L' && r == 3) fpl_mode_set("DEST");
    else if (s == 'L' && r == 4) { def_reset(); goto_page("DEFWPT"); }
    else if (s == 'L' && r == 5) flash("NO WIND DATA");
    else if (s == 'R' && r == 3) flash("TEMP COMP NOT INSTALLED");
    else if (s == 'R' && r == 4) set_cursor("flt");
    else if (s == 'R' && r == 5) goto_page("FPL");
  }
}
static int fplmenu_fields(const char *id, int op, const char *b, const char **err) {
  bool st = streq(id, "store"), fl = streq(id, "flt");
  if (op == FE_HAS) return st || fl;
  if (op == FE_PM || !(st || fl)) return -1;
  if (st) {
    const char *name = *b ? b : F("%s%s", FPL.has_orig ? FPL.orig.id.c() : "", FPL.has_dest ? FPL.dest.id.c() : "");
    if (!*name) { *err = "NO FPL"; return 0; }
    store_route(name); flash(F("STORED %s", name)); return 1;
  }
  if (!*b || slen(b) > 8) { *err = "INVALID ENTRY"; return 0; }
  FPL.flt_id = b; SETTINGS.callsign = b; DL.callsign = b; save_request(); return 1;
}

// ---------------------------------------------------------------- page table (part 1)
static const Page P_INIT = {"INIT", nullptr, init_build, init_lsk, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, init_field};
static const Page P_STBY = {"STBY", nullptr, stby_build, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr};
static const Page P_NAV = {"NAV", nav_n, nav_build, nav_lsk, nullptr, "NAVDISP", nullptr, nullptr, nullptr, nullptr, nullptr, nav_fields};
static const Page P_HDG = {"HDGPG", nullptr, hdg_build, hdg_lsk, hdg_open, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, hdg_fields};
static const Page P_MNVR = {"MNVR", nullptr, mnvr_build, mnvr_lsk, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr};
static const Page P_HOLDFIX = {"HOLDFIX", holdfix_n, holdfix_build, holdfix_lsk, holdfix_open, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, holdfix_fields};
static const Page P_HOLD = {"HOLD", hold_n, hold_build, hold_lsk, hold_open, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, hold_fields};
static const Page P_PVOR = {"PVOR", nullptr, pvor_build, pvor_lsk, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, pvor_fields};
static const Page P_SXTK = {"SXTK", nullptr, sxtk_build, sxtk_lsk, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, sxtk_fields};
static const Page P_DTO = {"DTO", holdfix_n, dto_build, dto_lsk, dto_open, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, dto_fields};
static const Page P_FPL = {"FPL", fpl_n, fpl_build, fpl_lsk, nullptr, "FPLMENU", nullptr, fpl_prevnext, nullptr, nullptr, nullptr, fpl_fields};
static const Page P_FPLSUM = {"FPLSUM", nullptr, fplsum_build, nullptr, nullptr, nullptr, nullptr, fplsum_prevnext, nullptr, nullptr, nullptr, nullptr};
static const Page P_FPLMENU = {"FPLMENU", two, fplmenu_build, fplmenu_lsk, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, fplmenu_fields};
void pages_register_1() {
  const Page *L[] = {&P_INIT, &P_STBY, &P_NAV, &P_HDG, &P_MNVR, &P_HOLDFIX, &P_HOLD, &P_PVOR, &P_SXTK, &P_DTO, &P_FPL, &P_FPLSUM, &P_FPLMENU};
  for (auto p : L) pages_register(p);
}

// ---------------------------------------------------------------- keys (press)
static const char *func_page(const char *key) {
  static const char *K[10][2] = {{"nav", "NAV"}, {"data", "DATA"}, {"vnav", "VNAV"}, {"dto", "DTO"}, {"list", "LIST"},
                                 {"fuel", "FUEL"}, {"fpl", "FPL"}, {"perf", "PERF"}, {"tune", "TUNE"}, {"msg", "MSG"}};
  for (auto &k : K) if (streq(key, k[0])) return k[1];
  return nullptr;
}
static int page_n(const Page *p) { return p->n ? p->n() : 1; }
void key_log(const char *key);
void press(const char *key) {
  if (sw_press_filter(key)) return;   // uns_sw.lua press wrapper (S/W load, video, static test)
  key_log(key);
  if (!PWR.on) {
    if (streq(key, "pwr_dim") && PWR.has_power) { PWR.user_off = false; dlog(1, "FMS on (ON/OFF DIM)"); }
    return;
  }
  const Page *p = page_find(UI.page.c());
  if (!p) { goto_page("NAV"); return; }
  if (UI.page == "LANDING" && !streq(key, "prev") && !streq(key, "next")) { UI.page = "NAV"; UI.sub = 1; p = page_find("NAV"); }
  char side = 0; int row = 0;
  if (starts(key, "lsk_") && (key[4] == 'l' || key[4] == 'r') && key[5] >= '0' && key[5] <= '9' && !key[6]) { side = key[4]; row = key[5] - '0'; }
  if (UI.dim_inset) {
    if (side == 'r') { sw_dim_lsk(row); return; }
    UI.dim_inset = false;
    if (streq(key, "pwr_dim")) return;
  }
  if (side) { if (p->lsk) p->lsk(side == 'l' ? 'L' : 'R', row, UI.sub); return; }
  const char *fp = func_page(key);
  if (fp) {
    const Page *msgp = page_find("MSG");
    if (streq(key, "msg") && UI.page == "MSG") { if (msgp && msgp->close) msgp->close(); go_back(); return; }
    if (UI.page == "MSG" && msgp && msgp->close) msgp->close();
    if (streq(key, "list") && p->on_list && p->on_list()) return;
    if (streq(key, "list") && has_cur()) want_list(0);
    if (UI.page == fp && !streq(key, "list") && !has_cur()) {
      int n = page_n(p);
      if (n > 1) { UI.sub = UI.sub % n + 1; UI.del_armed = 0; return; }
    }
    if (streq(fp, "FPL")) {
      int ti = to_index(); int sub = 0;
      if (ti) {
        int rows[MAXI + 1]; int nr = fpl_rows(rows, MAXI + 1);
        for (int i = 1; i <= nr; i++) if (rows[i - 1] >= ti) { sub = (i - 1) / 5 + 1; break; }
      }
      goto_page("FPL", sub);
      return;
    }
    goto_page(fp);
    return;
  }
  if (streq(key, "pwr_dim")) { UI.dim_inset = true; CTX.stby_armed = false; return; }
  if (streq(key, "menu")) {
    if (p->menu_fn) p->menu_fn(); else if (p->menu) goto_page(p->menu); else flash("NO MENU");
    return;
  }
  if (streq(key, "prev") || streq(key, "next")) {
    int d = streq(key, "next") ? 1 : -1;
    if (p->prevnext) { p->prevnext(d); return; }
    int n = page_n(p);
    UI.sub = (int)lua_mod(UI.sub - 1 + d, n) + 1;
    UI.del_armed = 0;
    return;
  }
  if (streq(key, "back")) {
    if (!UI.buf.empty()) UI.buf.s[UI.buf.len() - 1] = 0;
    else if (has_cur()) { UI.cur = ""; UI.del_armed = 0; }
    else {
      const Page *msgp = page_find("MSG");
      if (UI.page == "MSG" && msgp && msgp->close) msgp->close();
      if (UI.page == "WPTINFO" && CTX.wi.has) { CTX.wi.has = false; UI.page = CTX.wi.ret_page; UI.sub = CTX.wi.ret_sub; }
      else go_back();
    }
    return;
  }
  if (streq(key, "enter")) {
    if (has_cur()) {
      if (p->field) {
        Str<32> b = UI.buf; S16 cur_before = UI.cur;
        const char *err = nullptr;
        int res = p->field(cur_before.c(), FE_ENTER, b.c(), &err);
        if (res == 0) { flash(err ? err : "INVALID ENTRY"); UI.buf = ""; }
        else if (res > 0) { if (UI.cur == cur_before) UI.cur = ""; UI.buf = ""; }
        if (res >= 0) dlog(1, "ENTER %s.%s '%s' -> %s", UI.page.c(), cur_before.c(), cur_before == "logon" ? "***" : b.c(), res ? "ok" : "false");
      }
    } else if (p->enter) p->enter();
    return;
  }
  if (streq(key, "plus_minus")) {
    int h = (has_cur() && p->field) ? p->field(UI.cur.c(), FE_PM, UI.buf.c(), nullptr) : -1;
    if (h < 0 && has_cur()) {
      int l = UI.buf.len(); char last = l ? UI.buf.s[l - 1] : 0;
      if (!l) UI.buf = "-";
      else if (last == '/') UI.buf.cat("-");
      else if (last == '-') UI.buf.s[l - 1] = 0;
      else UI.buf.cat("/");
    }
    return;
  }
  char ch = 0;
  if (starts(key, "key_") && key[4] && !key[5] && ((key[4] >= '0' && key[4] <= '9') || (key[4] >= 'A' && key[4] <= 'Z') || (key[4] >= 'a' && key[4] <= 'z'))) ch = key[4];
  if (streq(key, "slash")) ch = '/'; else if (streq(key, "dot")) ch = '.'; else if (streq(key, "minus")) ch = '-';
  if (ch) {
    if (!has_cur()) {
      if (p->field && p->field("dto", FE_HAS, "", nullptr) == 1) UI.cur = "dto";
      else { flash("SELECT A FIELD"); return; }
    }
    if (UI.buf.len() < 24) { char x[2] = {ch, 0}; UI.buf.cat(x); }
  }
}

}  // namespace uns
}  // namespace avx
}  // namespace t154
