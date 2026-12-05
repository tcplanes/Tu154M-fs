// Tu-154M native, AVX: port of xp154 main_panel/uns1/uns_pages.lua part 2 - WPTINFO / AWY / DEPART / ARRIVE / LIST.
#include "uns_pg.h"

namespace t154 {
namespace avx {
namespace uns {

// ---------------------------------------------------------------- WPT INFO (waypoint identification)
static int wi_n() { return CTX.wi.has ? (CTX.wi.n > 0 ? CTX.wi.n : 1) : 1; }
static void wi_enter() {
  WiCtx &c = CTX.wi;
  if (!c.has || c.info) return;
  Wpt w = c.cands[c.i - 1];
  WptCb cb = c.cb;
  c.has = false;
  UI.page = c.ret_page; UI.sub = c.ret_sub; UI.cur = ""; UI.buf = "";
  if (cb) cb(w);
  if (!CTX.after_wi.empty()) { S16 p = CTX.after_wi; CTX.after_wi = ""; goto_page(p.c()); }
}
static void wi_build(View &v, int) {
  WiCtx &c = CTX.wi;
  if (!c.has || c.n < 1) { go_back(); return; }
  const Wpt &w = c.cands[c.i - 1];
  v.title = w.id.c(); v.sub_override = c.i;
  char name[48];
  const char *src = !w.name.empty() ? w.name.c() : (!w.apt.empty() ? F("TERMINAL %s", w.apt.c()) : "");
  { char t[48]; trim(src, t, sizeof t); int i = 0; for (; t[i] && i < 47; i++) name[i] = (t[i] >= 'a' && t[i] <= 'z') ? t[i] - 32 : t[i]; name[i] = 0; }
  if (std::strchr(name, ' ') && slen(name) > 14) { const char *ls = std::strrchr(name, ' '); if (ls && ls[1]) std::memmove(name, ls + 1, slen(ls + 1) + 1); }
  if (name[0]) TC(v, 2, sub_s(name, 1, 22), C_G);
  const char *k = w.kind.c();
  const char *kind = streq(k, "APT") ? "ARPT" : streq(k, "VOR") ? "VOR" : streq(k, "NDB") ? "NDB" : streq(k, "DME") ? "DME" :
                     streq(k, "FIX") ? "INT" : (streq(k, "PLT") || streq(k, "LL")) ? "PLT" : (*k ? k : "WPT");
  Wpt *pw = pilot_find(w.id.c());
  bool plt = pw && pw->lat == w.lat && pw->lon == w.lon;
  LB(v, 3, 1, plt ? "PLT" : "NAV"); LB(v, 4, 1, kind);
  double la = std::fabs(w.lat), lo = std::fabs(w.lon);
  T(v, 3, 6, F("%s  %02d %05.2f", w.lat >= 0 ? "N" : "S", (int)std::floor(la), (la - std::floor(la)) * 60), C_G);
  T(v, 4, 6, F("%s %03d %05.2f", w.lon >= 0 ? "E" : "W", (int)std::floor(lo), (lo - std::floor(lo)) * 60), C_G);
  if (has(w.freq) && w.freq > 0 && (w.kind == "VOR" || w.kind == "NDB" || w.kind == "DME")) {
    LB(v, 6, 1, "FREQ");
    TR(v, 6, w.kind == "NDB" ? F("%g", w.freq) : fmt_freq_vor(w.freq), C_G, false, 16);
  }
  if (has(w.elev)) { LB(v, 8, 1, "ELEV"); TR(v, 8, F("%d", (int)std::floor(w.elev + 0.5)), C_G, false, 16); }
  double mv = magvar_at(w.lat, w.lon);
  LB(v, 9, 1, "MAG VAR"); T(v, 9, 9, mv >= 0 ? "E" : "W", C_G); TR(v, 9, F("%.1f", std::fabs(mv)), C_G, false, 16);
  if (c.info) UI.cur = "";
  else { FLD(v, 11, 1, F("%cACCEPT", ARR_L), C_W, "acc"); UI.cur = "acc"; }
  PR(v, 11, "RETURN");
}
static void wi_lsk(char s, int r, int) {
  if (s == 'L' && r == 5) { if (!(CTX.wi.has && CTX.wi.info)) wi_enter(); }
  else if (s == 'R' && r == 5) {
    if (CTX.wi.has) { CTX.wi.has = false; UI.page = CTX.wi.ret_page; UI.sub = CTX.wi.ret_sub; UI.cur = ""; }
  }
}
static int wi_fields(const char *id, int op, const char *, const char **) {
  if (!streq(id, "acc")) return op == FE_HAS ? 0 : -1;
  if (op == FE_HAS) return 1;
  if (op == FE_PM) return -1;
  wi_enter(); return 1;
}
static void wi_prevnext(int d) { WiCtx &c = CTX.wi; if (c.has && c.n > 0) c.i = (int)lua_mod(c.i - 1 + d, c.n) + 1; }

// ---------------------------------------------------------------- AIRWAYS
// exit list of the airway from the entry fix; refilled when on-demand airway segments arrive (simulator nav data)
static void awy_fill() {
  AwyCtx &a = CTX.awy;
  a.has_entry = false; a.n = 0; a.ver = navdb::awy_version();
  for (int k = a.pos - 1; k >= 1; k--) if (k <= FPL.n && IT(k).t == IT_WPT) { a.entry = IT(k).w; a.has_entry = true; break; }
  if (a.has_entry) navdb::want_airway(a.name.c(), a.entry.id.c(), a.entry.region.c());
  if (a.has_entry && navdb::airway_exists(a.name.c())) {
    static const navdb::AwySeg *segs[2000];
    int ns = navdb::airway_segments(a.name.c(), segs, 2000);
    // BFS over the airway graph from the entry fix: fixes in order of reach
    static S8 q[400]; int nq = 0, h = 0;
    q[nq++] = a.entry.id;
    auto seen = [&](const char *x) { for (int i = 0; i < nq; i++) if (q[i] == x) return true; return false; };
    while (h < nq && nq < 400) {
      S8 x = q[h++];
      for (int s = 0; s < ns && nq < 400; s++) {
        const char *y = nullptr;
        if (x == segs[s]->a) y = segs[s]->b; else if (x == segs[s]->b) y = segs[s]->a;
        if (y && !seen(y)) { q[nq++] = y; if (a.n < 200) a.list[a.n++] = y; }
      }
    }
  }
}
static void awy_open() {
  if (!CTX.awy.has) return;
  awy_fill();
  UI.cur = "exit";
}
static int awy_n() { int p = (CTX.awy.n + 11) / 12; return p < 1 ? 1 : p; }
static void awy_build(View &v, int sub) {
  AwyCtx &a = CTX.awy;
  if (a.has && a.ver != navdb::awy_version()) awy_fill();
  v.title = "AIRWAYS";
  T(v, 2, 1, "FRM", C_G); T(v, 2, 5, a.has_entry ? a.entry.id.c() : "-----", C_W);
  T(v, 3, 1, "VIA", C_G); T(v, 3, 5, a.name.c(), C_W);
  T(v, 3, 14, "TO", C_W); FLD(v, 3, 18, "", C_G, "exit", 7);
  for (int i = 1; i <= 12; i++) {
    int n = (sub - 1) * 12 + i;
    if (n > a.n) break;
    int col0 = i <= 6 ? 1 : 12, r = 5 + (i - 1) % 6;
    TR(v, r, F("%d", n), C_W, false, col0 + 2); T(v, r, col0 + 4, sub_s(a.list[n - 1].c(), 1, 7), C_W);
  }
  if (!navdb::awy_ready()) T(v, 10, 1, "AIRWAYS LOADING", C_Y, true);
  PR(v, 11, "RETURN");
}
static void awy_lsk(char s, int r, int) { if (s == 'R' && r == 1) set_cursor("exit"); else if (s == 'R' && r == 5) goto_page("FPL"); }
static int awy_fields(const char *id, int op, const char *b, const char **err) {
  if (!streq(id, "exit")) return op == FE_HAS ? 0 : -1;
  if (op == FE_HAS) return 1;
  if (op == FE_PM) return -1;
  AwyCtx &a = CTX.awy;
  if (!a.has) return 0;
  double n = tonum(b);
  const char *x = (has(n) && n >= 1 && n <= a.n) ? a.list[(int)n - 1].c() : b;
  S8 xid = x;
  int cnt = insert_airway(a.pos, a.name.c(), xid.c(), err);
  if (cnt < 0) return 0;
  if (!LN.to_it) lnav_autolink("airway");
  int pg = (a.pos + 4) / 5;
  goto_page("FPL", pg < 1 ? 1 : pg);
  return 1;
}

// ---------------------------------------------------------------- DEPARTURE / ARRIVAL helpers
const char *rwy_short(const char *x) { return starts(x, "RW") ? x + 2 : x; }

void list_left(View &v, int sub, const char *label, const char *const *list, int n, NameFn fmt) {
  LB(v, 2, 1, label);
  for (int i = 1; i <= 8; i++) {
    int idx = (sub - 1) * 8 + i;
    if (idx > n) break;
    const char *x = list[idx - 1];
    T(v, i + 2, 1, F("%d", idx), C_W); T(v, i + 2, 4, sub_s(fmt ? fmt(x) : x, 1, 8), C_G);
  }
}
const char *pick(const char *const *list, int n, const char *b, NameFn nm) {
  for (int i = 0; i < n; i++) {
    const char *x = list[i];
    if (streq(x, b) || (starts(x, "RW") && streq(x + 2, b)) || (nm && streq(nm(x), b))) return x;
  }
  double k = tonum(b);
  if (has(k) && k >= 1 && k <= n && k == std::floor(k)) return list[(int)k - 1];
  return nullptr;
}
static const char *L_[400];
enum { DL_RWY, DL_SID, DL_TRANS };
static int dep_list(int which, const char **out) {
  if (!FPL.has_orig) return 0;
  const char *o = FPL.orig.id.c();
  if (which == DL_RWY) return runway_list(o, out, 400);
  if (which == DL_SID) return procs_for(o, navdb::CIFP_SID, CTX.dep.rwy.c(), out, 400);
  if (CTX.dep.sid.empty()) return 0;
  return proc_transitions(o, navdb::CIFP_SID, CTX.dep.sid.c(), out, 400);
}
static int dep_which(const char *cur) { return streq(cur, "rwy") ? DL_RWY : streq(cur, "sid") ? DL_SID : streq(cur, "trans") ? DL_TRANS : -1; }
static int dep_n() { int w = dep_which(UI.cur.c()); if (w < 0) return 1; int n = dep_list(w, L_); int p = (n + 7) / 8; return p < 1 ? 1 : p; }
static void dep_open() {
  CTX.dep.rwy = FPL.dep.rwy; CTX.dep.sid = FPL.dep.sid; CTX.dep.trans = FPL.dep.trans;
  UI.cur = FPL.has_orig ? "rwy" : "orig";
}
static void dep_build(View &v, int sub) {
  v.title = "DEPARTURE";
  DepCtx &d = CTX.dep;
  const char *cur = UI.cur.c();
  int w = dep_which(cur);
  if (w >= 0) {
    static const char *lab[3] = {"SEL RUNWAY", "SEL SID", "SEL TRANS"};
    int n = dep_list(w, L_);
    list_left(v, sub, lab[w], L_, n, w == DL_RWY ? rwy_short : nullptr);
  }
  LBR(v, 2, "DEPART"); FLD(v, 3, 1, FPL.has_orig ? FPL.orig.id.c() : "----", C_G, "orig", 4, true);
  LBR(v, 4, "RUNWAY"); T(v, 5, 20, "#", C_A); FLD(v, 5, 1, !d.rwy.empty() ? rwy_short(d.rwy.c()) : "--", C_G, "rwy", 3, true);
  LBR(v, 6, "SID");
  const char *sid = !d.sid.empty() ? d.sid.c() : "------", *tr = !d.trans.empty() ? d.trans.c() : "------";
  if (streq(cur, "sid") || streq(cur, "trans")) FLD(v, 7, 1, streq(cur, "sid") ? sid : tr, C_G, cur, 6, true);
  else TR(v, 7, sub_s(F("%s.%s", sid, tr), 1, 13), C_G);
  PR(v, 11, "FPL");
}
static void dep_lsk(char s, int r, int) {
  if (s == 'R' && r == 1) set_cursor("orig");
  else if (s == 'R' && r == 2) set_cursor("rwy");
  else if (s == 'R' && r == 3) set_cursor("sid");
  else if (s == 'R' && r == 5) goto_page("FPL");
}
static void dep_apply() {
  const char *err = nullptr;
  if (!load_departure(CTX.dep.rwy.c(), CTX.dep.sid.c(), CTX.dep.trans.c(), &err)) flash(err ? err : "INVALID");
  else lnav_autolink("departure");
}
static void cb_dep_orig(const Wpt &w) { set_origin(w); lnav_autolink("origin"); CTX.dep = DepCtx(); UI.cur = "rwy"; UI.sub = 1; }
static int dep_fields(const char *id, int op, const char *b, const char **err) {
  int w = dep_which(id); bool orig = streq(id, "orig");
  if (op == FE_HAS) return w >= 0 || orig;
  if (op == FE_PM || (w < 0 && !orig)) return -1;
  if (orig) {
    if (!is_alpha4(b)) { *err = "INVALID ENTRY"; return 0; }
    Wpt a; if (!get_airport(b, &a)) { *err = "NOT IN DATA BASE"; return 0; }
    confirm_wpt(&a, 1, cb_dep_orig); return 1;
  }
  if (*b) {
    int n = dep_list(w, L_);
    const char *x = pick(L_, n, b);
    if (!x) { *err = "INVALID ENTRY"; return 0; }
    if (w == DL_RWY) { CTX.dep.rwy = x; CTX.dep.sid = ""; CTX.dep.trans = ""; }
    else if (w == DL_SID) { CTX.dep.sid = x; CTX.dep.trans = ""; }
    else CTX.dep.trans = x;
  }
  dep_apply();
  if (w == DL_RWY) { UI.cur = dep_list(DL_SID, L_) > 0 ? "sid" : ""; UI.sub = 1; }
  else if (w == DL_SID) { UI.cur = dep_list(DL_TRANS, L_) > 0 ? "trans" : ""; UI.sub = 1; }
  else UI.cur = "";
  return 1;
}

enum { AL_RWY, AL_STAR, AL_STRANS, AL_APP, AL_ATRANS };
static int arr_list(int which, const char **out) {
  if (!FPL.has_dest) return 0;
  const char *d = FPL.dest.id.c();
  ArrCtx &a = CTX.arr;
  switch (which) {
    case AL_RWY: return runway_list(d, out, 400);
    case AL_STAR: {
      static const char *all[400], *rws[64];
      int na = procs_for(d, navdb::CIFP_STAR, nullptr, all, 400), n = 0;
      for (int i = 0; i < na; i++) { int nr = proc_runways(d, navdb::CIFP_STAR, all[i], rws, 64); if (rwy_ok(rws, nr, a.rwy.c())) out[n++] = all[i]; }
      return n;
    }
    case AL_STRANS: return a.star.empty() ? 0 : proc_transitions(d, navdb::CIFP_STAR, a.star.c(), out, 400);
    case AL_APP: {
      static const char *all[400];
      int na = procs_for(d, navdb::CIFP_APPCH, nullptr, all, 400), n = 0;
      for (int i = 0; i < na; i++) {
        const char *x = all[i];
        // "^%a(%d%d%a?)": letter, two digits, optional letter
        char num[5] = {0}; bool hn = false;
        if (((x[0] >= 'A' && x[0] <= 'Z') || (x[0] >= 'a' && x[0] <= 'z')) && x[1] >= '0' && x[1] <= '9' && x[2] >= '0' && x[2] <= '9') {
          num[0] = x[1]; num[1] = x[2]; if ((x[3] >= 'A' && x[3] <= 'Z') || (x[3] >= 'a' && x[3] <= 'z')) num[2] = x[3]; hn = true;
        }
        if (!hn || a.rwy.empty() || streq(F("RW%s", num), a.rwy.c())) out[n++] = x;
      }
      return n;
    }
    default: return a.app.empty() ? 0 : proc_transitions(d, navdb::CIFP_APPCH, a.app.c(), out, 400);
  }
}
static int arr_which(const char *c) {
  return streq(c, "rwy") ? AL_RWY : streq(c, "star") ? AL_STAR : streq(c, "strans") ? AL_STRANS : streq(c, "app") ? AL_APP : streq(c, "atrans") ? AL_ATRANS : -1;
}
static int arr_n() { int w = arr_which(UI.cur.c()); if (w < 0) return 1; int n = arr_list(w, L_); int p = (n + 7) / 8; return p < 1 ? 1 : p; }
static void arr_pair(View &v, int r, const char *tr, const char *pr, const char *trid, const char *prid, int maxw) {
  const char *ts = (tr && *tr) ? tr : "-----", *ps = (pr && *pr) ? pr : "------";
  if (cur_is(trid) && !UI.buf.empty()) ts = UI.buf.c();
  if (cur_is(prid) && !UI.buf.empty()) ps = UI.buf.c();
  bool act = cur_is(trid) || cur_is(prid);
  maxw -= act ? 1 : 0;
  char tsb[40], psb[40];
  std::snprintf(tsb, sizeof tsb, "%s", ts); std::snprintf(psb, sizeof psb, "%s", ps);
  int lt = slen(tsb), lp = slen(psb);
  if (lt + 1 + lp > maxw) { int m = maxw - lt - 1; if (m < 1) m = 1; if (m < lp) psb[m] = 0; lp = slen(psb); }
  int c0 = 25 - (lt + 1 + lp);
  V_put(v, r, c0, tsb, C_G, false, cur_is(trid));
  V_put(v, r, c0 + lt, ".", C_G);
  V_put(v, r, c0 + lt + 1, psb, C_G, false, cur_is(prid));
  if (act) V_put(v, r, c0 - 1, "#", C_A);
}
static void arr_open() {
  CTX.arr.star = FPL.arr.star; CTX.arr.strans = FPL.arr.trans; CTX.arr.app = FPL.arr.app; CTX.arr.atrans = FPL.arr.apptrans; CTX.arr.rwy = FPL.arr.rwy;
  UI.cur = FPL.has_dest ? "rwy" : "dest";
}
static void arr_build(View &v, int sub) {
  v.title = "ARRIVAL";
  ArrCtx &a = CTX.arr;
  int w = arr_which(UI.cur.c());
  int nlist = 0;
  if (w >= 0) {
    static const char *lab[5] = {"SEL RUNWAY", "SEL STAR", "SEL TRANSITION", "SEL APPR", "SEL TRANSITION"};
    int n = arr_list(w, L_);
    nlist = n - (sub - 1) * 8; if (nlist > 8) nlist = 8; if (nlist < 0) nlist = 0;
    list_left(v, sub, lab[w], L_, n, w == AL_RWY ? rwy_short : (w == AL_APP ? app_name : nullptr));
  }
  auto room = [&](int r) { return (r - 2 <= nlist) ? 13 : 22; };
  LBR(v, 2, "ARRIVE"); FLD(v, 3, 1, FPL.has_dest ? FPL.dest.id.c() : "----", C_G, "dest", 4, true);
  const char *rs = !a.rwy.empty() ? rwy_short(a.rwy.c()) : "--";
  LBR(v, 4, "RUNWAY"); FLD(v, 5, 1, rs, C_G, "rwy", 3, true);
  if (w == AL_RWY) { int l = !UI.buf.empty() ? UI.buf.len() : slen(rs); if (l < 3) l = 3; T(v, 5, 24 - l, "#", C_A); }
  LBR(v, 6, "STAR");
  arr_pair(v, 7, a.strans.c(), a.star.c(), "strans", "star", room(7));
  LBR(v, 8, "APPR");
  arr_pair(v, 9, a.atrans.c(), !a.app.empty() ? app_name(a.app.c()) : nullptr, "atrans", "app", room(9));
  PR(v, 11, "FPL");
}
static void arr_lsk(char s, int r, int) {
  if (s != 'R') return;
  if (r == 1) set_cursor("dest"); else if (r == 2) set_cursor("rwy"); else if (r == 3) set_cursor("star");
  else if (r == 4) set_cursor("app"); else if (r == 5) goto_page("FPL");
}
static void arr_apply() {
  ArrCtx &a = CTX.arr; const char *err = nullptr;
  if (!load_arrival(a.star.c(), a.strans.c(), a.app.c(), a.atrans.c(), a.rwy.c(), &err)) flash(err ? err : "INVALID");
}
static void arr_nxt(const char *f) { UI.cur = f; UI.sub = 1; }
static void cb_arr_dest(const Wpt &w) { set_dest(w); lnav_autolink("dest"); CTX.arr = ArrCtx(); UI.cur = "rwy"; UI.sub = 1; }
static int arr_fields(const char *id, int op, const char *b, const char **err) {
  int w = arr_which(id); bool dest = streq(id, "dest");
  if (op == FE_HAS) return w >= 0 || dest;
  if (op == FE_PM || (w < 0 && !dest)) return -1;
  ArrCtx &a = CTX.arr;
  if (dest) {
    if (!is_alpha4(b)) { *err = "INVALID ENTRY"; return 0; }
    Wpt ap; if (!get_airport(b, &ap)) { *err = "NOT IN DATA BASE"; return 0; }
    confirm_wpt(&ap, 1, cb_arr_dest); return 1;
  }
  if (*b) {
    int n = arr_list(w, L_);
    const char *x = pick(L_, n, b, w == AL_APP ? app_name : nullptr);
    if (!x) { *err = "INVALID ENTRY"; return 0; }
    switch (w) {
      case AL_RWY: a.rwy = x; a.star = ""; a.app = ""; break;
      case AL_STAR: a.star = x; a.strans = ""; break;
      case AL_STRANS: a.strans = x; break;
      case AL_APP: a.app = x; a.atrans = ""; break;
      default: a.atrans = x;
    }
  }
  switch (w) {
    case AL_RWY: arr_nxt("star"); break;
    case AL_STAR: arr_nxt(arr_list(AL_STRANS, L_) > 0 ? "strans" : "app"); break;
    case AL_STRANS: arr_nxt("app"); break;
    case AL_APP: if (!a.app.empty() && arr_list(AL_ATRANS, L_) > 0) arr_nxt("atrans"); else { UI.cur = ""; arr_apply(); } break;
    default: UI.cur = ""; arr_apply();
  }
  return 1;
}

// ---------------------------------------------------------------- LIST
static const char *list_name(int k) {
  switch (k) { case LK_APT: return "AIRPORT"; case LK_VOR: return "VORS"; case LK_NDB: return "NDBS"; case LK_INT: return "INTS";
    case LK_FPL: return "FPLAN"; case LK_PLT: return "PILOT"; case LK_AWY: return "AIRWAYS"; case LK_RDR: return "RADAR"; default: return ""; }
}
static void list_fill() {
  int k = CTX.lk; int &n = CTX.nll; n = 0;
  int kinds[1];
  if (k == LK_APT) { kinds[0] = navdb::T_AIRPORT; n = nearest_list(POS.lat, POS.lon, kinds, 1, 150, 21, CTX.ll); }
  else if (k == LK_VOR) { kinds[0] = navdb::T_VOR; n = nearest_list(POS.lat, POS.lon, kinds, 1, 150, 21, CTX.ll); }
  else if (k == LK_NDB) { kinds[0] = navdb::T_NDB; n = nearest_list(POS.lat, POS.lon, kinds, 1, 100, 21, CTX.ll); }
  else if (k == LK_INT) { kinds[0] = navdb::T_FIX; n = nearest_list(POS.lat, POS.lon, kinds, 1, 40, 21, CTX.ll); }
  else if (k == LK_FPL) { for (int i = 1; i <= FPL.n && n < MAXI; i++) if (IT(i).t == IT_WPT) CTX.ll[n++] = IT(i).w; }
  else if (k == LK_PLT) { for (int i = 0; i < PILOT.n && n < MAXI; i++) CTX.ll[n++] = PILOT.w[i]; }
  else if (k == LK_RDR) { for (int i = 0; i < XT.nrdr && n < MAXI; i++) CTX.ll[n++] = XT.rdr[i].w; }   // uns_pages2.lua L.fill
  else if (k == LK_AWY) {
    Wpt tmp; const Wpt *rp = ref_pos(&tmp);
    CTX.lfrom = rp->id;
    if (!rp->id.empty()) {
      const char *names[64]; int na = airways_at(rp->id.c(), names, 64);
      for (int i = 0; i < na && n < MAXI; i++) { Wpt w; w.id = names[i]; w.kind = "AWY"; w.d_ = NIL; CTX.ll[n++] = w; }
    }
  }
  for (int i = 0; i < n; i++) if (k == LK_FPL || k == LK_PLT || k == LK_RDR) CTX.ll[i].d_ = NIL;   // distance from POS at draw time
}
static void list_open() {
  int k = (UI.list_ret.has && CTX.list_kinds) ? CTX.list_kinds : LK_VOR;
  CTX.lk = k;
  list_fill();
  UI.cur = "pick";
}
static int list_n() { int p = (CTX.nll + 6) / 7; return p < 1 ? 1 : p; }
static bool ret_fpl() { return UI.list_ret.has && UI.list_ret.page == "FPL"; }
static void list_build(View &v, int sub) {
  v.title = "LIST";
  int k = CTX.lk;
  PL(v, 3, "APT", k == LK_APT ? C_C : C_W); PL(v, 5, "NDB", k == LK_NDB ? C_C : C_W); PL(v, 7, "INT", k == LK_INT ? C_C : C_W); PL(v, 9, "FPLAN", k == LK_FPL ? C_C : C_W);
  PR(v, 3, "VOR", (k == LK_VOR || k == LK_PLT) ? C_C : C_W); TR(v, 4, "/PLT", C_W);
  PR(v, 5, "AIR", k == LK_AWY ? C_C : C_W); TR(v, 6, "WAYS", C_W);
  if (ret_fpl()) { T(v, 10, 2, "COPY", C_W); PL(v, 11, "RTE"); PR(v, 7, "GAP", C_C); }
  PR(v, 9, "RDR", k == LK_RDR ? C_C : C_W);   // radar waypoints (uns_pages2.lua)
  PR(v, 11, "RTN");
  double X0 = 6.15, X1 = 18.85, Y0 = 2.1, Y1 = 10.2;
  V_line(v, X0, Y0, X1, Y0, C_W, 1.5); V_line(v, X1, Y0, X1, Y1, C_W, 1.5); V_line(v, X1, Y1, X0, Y1, C_W, 1.5); V_line(v, X0, Y1, X0, Y0, C_W, 1.5);
  T(v, 3, 8, sub_s(list_name(k), 1, 8), C_G); T(v, 3, 16, "#", C_G); FLD(v, 3, 17, "", C_W, "pick", 2);
  int first = 4, per = 7;
  if (k == LK_AWY) { T(v, 4, 7, "FROM", C_G); T(v, 4, 12, sub_s(!CTX.lfrom.empty() ? CTX.lfrom.c() : "-----", 1, 7), C_W); first = 5; per = 6; }
  for (int i = 1; i <= per; i++) {
    int idx = (sub - 1) * per + i;
    if (idx > CTX.nll) break;
    const Wpt &x = CTX.ll[idx - 1];
    T(v, i + first - 1, 7, F("%d", idx), C_W);
    T(v, i + first - 1, 9, sub_s(x.id.c(), 1, 6), C_G);
    double d = has(x.d_) && x.d_ != 0 ? x.d_ : (x.kind != "AWY" ? gc_dist(POS.lat, POS.lon, x.lat, x.lon) : NIL);
    if (has(d)) TR(v, i + first - 1, F("%d", (int)std::floor(d + 0.5)), C_G, false, 18);
  }
  if (CTX.nll == 0) T(v, 5, 9, "NONE", C_C);
}
static void list_cat(int k) { CTX.lk = k; UI.sub = 1; list_fill(); UI.cur = "pick"; }
static void list_lsk(char s, int r, int) {
  if (s == 'L' && r == 5) { if (ret_fpl() && page_find("ROUTES")) { UI.list_ret.has = false; goto_page("ROUTES"); } }
  else if (s == 'L') { static const int K[4] = {LK_APT, LK_NDB, LK_INT, LK_FPL}; list_cat(r <= 4 ? K[r - 1] : LK_APT); }
  else if (r == 1) list_cat(CTX.lk == LK_VOR ? LK_PLT : LK_VOR);
  else if (r == 2) list_cat(LK_AWY);
  else if (r == 4) list_cat(LK_RDR);
  else if (r == 3 && ret_fpl()) {
    ListRet ret = UI.list_ret; UI.list_ret.has = false;
    int k = CTX.ins_pos;
    UI.page = ret.page; UI.sub = ret.sub; UI.cur = "";
    if (k) { fpl_insert(k, item_disc("*GAP*")); fpl_changed(F("gap (list) at %d", k)); }
  } else if (r == 5) {
    if (UI.list_ret.has) { ListRet ret = UI.list_ret; UI.list_ret.has = false; UI.page = ret.page; UI.sub = ret.sub; UI.cur = ret.cur; }
    else go_back();
  }
}
static void list_pick(const Wpt &x) {
  ListRet r = UI.list_ret;
  UI.list_ret.has = false;
  if (x.kind == "AWY") {
    int k = CTX.ins_pos ? CTX.ins_pos : FPL.n + 1;
    CTX.awy = AwyCtx(); CTX.awy.has = true; CTX.awy.name = x.id; CTX.awy.pos = k;
    UI.page = "FPL"; goto_page("AWY"); return;
  }
  if (r.has) {
    UI.page = r.page; UI.sub = r.sub; UI.cur = r.cur; UI.buf = x.id.c();
    if (r.page == "DTO") { lnav_dto_new(x, 0); goto_page("NAV"); }
  } else confirm_wpt(&x, 1, nullptr);
}
static int list_fields(const char *id, int op, const char *b, const char **err) {
  if (!streq(id, "pick")) return op == FE_HAS ? 0 : -1;
  if (op == FE_HAS) return 1;
  if (op == FE_PM) return -1;
  double n = tonum(b);
  if (isnil(n) || n < 1 || n > CTX.nll || n != std::floor(n)) { *err = "INVALID ENTRY"; return 0; }
  Wpt x = CTX.ll[(int)n - 1];
  list_pick(x); return 1;
}

static const Page P_WI = {"WPTINFO", wi_n, wi_build, wi_lsk, nullptr, nullptr, nullptr, wi_prevnext, nullptr, wi_enter, nullptr, wi_fields};
static const Page P_AWY = {"AWY", awy_n, awy_build, awy_lsk, awy_open, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, awy_fields};
static const Page P_DEP = {"DEPART", dep_n, dep_build, dep_lsk, dep_open, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, dep_fields};
static const Page P_ARR = {"ARRIVE", arr_n, arr_build, arr_lsk, arr_open, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, arr_fields};
static const Page P_LIST = {"LIST", list_n, list_build, list_lsk, list_open, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, list_fields};
void pages_register_2() {
  const Page *L[] = {&P_WI, &P_AWY, &P_DEP, &P_ARR, &P_LIST};
  for (auto p : L) pages_register(p);
}

}  // namespace uns
}  // namespace avx
}  // namespace t154
