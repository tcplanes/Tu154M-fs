// Tu-154M native, AVX: port of xp154 main_panel/uns1/uns_pilot.lua - pilot defined data base (manual Section IV):
// airports, runways, alignment points, SIDs, STARs and approaches. Pilot procedures / runways are merged into the
// airport's CIFP structure (cifp_m), so they appear in DEPART / ARRIVE / DATA/NAV and are flown like data base procedures.
// Saved with the FMS state (PLTDB, uns_fpl.cpp save_now).
#include "uns_pg.h"
#include <utility>

namespace t154 {
namespace avx {
namespace uns {

PltDb PLTDB;
int PLTDB_ver = 0;
static const int LSKROW[6] = {0, 3, 5, 7, 9, 11};

static void plt_changed() { PLTDB_ver++; save_request(); }
void pltdb_loaded() {
  PltDb &d = PLTDB;
  auto clampi = [](int &n, int mx) { if (n < 0) n = 0; if (n > mx) n = mx; };
  clampi(d.napt, 16); clampi(d.nalign, 16); clampi(d.nrwy, 32); clampi(d.nproc, 32);
  for (int i = 0; i < d.nproc; i++) { clampi(d.proc[i].n, 20); clampi(d.proc[i].nm, 8); }
  PLTDB_ver++;
}
const Wpt *plt_airport(const char *icao) { for (int i = 0; i < PLTDB.napt; i++) if (PLTDB.apt[i].id == icao) return &PLTDB.apt[i]; return nullptr; }
const Wpt *plt_align(const char *id) { for (int i = 0; i < PLTDB.nalign; i++) if (PLTDB.align[i].id == id) return &PLTDB.align[i]; return nullptr; }

// ---------------------------------------------------------------- CIFP merge
static navdb::CifpLeg mk_leg(int i, const char *id, double alt, bool ovfly, char flag, char altd) {
  navdb::CifpLeg l; std::memset(&l, 0, sizeof l);
  l.seq = i * 10;
  std::snprintf(l.fix, sizeof l.fix, "%s", id);
  std::snprintf(l.desc, sizeof l.desc, "E%c %c", ovfly ? 'Y' : ' ', flag ? flag : ' ');
  std::snprintf(l.pt, sizeof l.pt, "%s", i == 1 ? "IF" : "TF");
  l.arc_r = l.theta = l.rho = l.crs = NAN; l.time = NAN; l.dist = 0; l.spd = NAN;
  if (has(alt)) { l.altd[0] = altd ? altd : '@'; l.altd[1] = 0; l.alt1 = alt; } else { l.altd[0] = 0; l.alt1 = NAN; }
  l.alt2 = NAN;
  return l;
}
static const int MP = 384, ML = 32 * 20;
struct MEnt {
  char icao[8] = ""; int ver = -1; const navdb::Cifp *base = nullptr; int use = 0;
  navdb::Cifp c; navdb::CifpProc proc[3][MP]; navdb::CifpRwy rwy[64]; navdb::CifpTrans tr[32];
  navdb::CifpLeg legs[ML]; const navdb::CifpLeg *lp[ML];
};
static MEnt ME[2];
static int me_tick = 0;
static bool plt_has(const char *icao) {
  for (int i = 0; i < PLTDB.nrwy; i++) if (PLTDB.rwy[i].icao == icao) return true;
  for (int i = 0; i < PLTDB.nproc; i++) if (PLTDB.proc[i].icao == icao) return true;
  return false;
}
static void merge(MEnt &m, const char *icao, const navdb::Cifp *base) {
  std::snprintf(m.icao, sizeof m.icao, "%s", icao); m.ver = PLTDB_ver; m.base = base;
  for (int k = 0; k < 3; k++) {
    int n = 0;
    if (base) for (int i = 0; i < base->n_proc[k] && n < MP; i++) m.proc[k][n++] = base->proc[k][i];
    m.c.n_proc[k] = n; m.c.proc[k] = m.proc[k];
  }
  // runways (kept sorted by id)
  int nr = 0;
  if (base) for (int i = 0; i < base->n_rwy && nr < 64; i++) m.rwy[nr++] = base->rwy[i];
  for (int i = 0; i < PLTDB.nrwy; i++) {
    const PltRwy &r = PLTDB.rwy[i];
    if (r.icao != icao) continue;
    navdb::CifpRwy *dst = nullptr;
    for (int j = 0; j < nr; j++) if (r.rw == m.rwy[j].id) dst = &m.rwy[j];
    if (!dst) { if (nr >= 64) continue; dst = &m.rwy[nr++]; }
    std::snprintf(dst->id, sizeof dst->id, "%s", r.rw.c());
    dst->lat = r.lat; dst->lon = r.lon; dst->elev = r.elev;
    dst->hdg = has(r.crs) ? norm360(r.crs + magvar_at(r.lat, r.lon)) : NAN; dst->len = NAN; dst->hdg_done = has(r.crs);
  }
  for (int a = 1; a < nr; a++) for (int b = a; b > 0 && std::strcmp(m.rwy[b - 1].id, m.rwy[b].id) > 0; b--) std::swap(m.rwy[b - 1], m.rwy[b]);
  m.c.n_rwy = nr; m.c.rwy = m.rwy;
  // procedures: one transition each (SID / STAR keyed by the runway or ALL, approaches "")
  int nt = 0, nl = 0;
  for (int i = 0; i < PLTDB.nproc && nt < 32; i++) {
    const PltProc &s = PLTDB.proc[i];
    if (s.icao != icao) continue;
    int k = s.kind;
    navdb::CifpTrans &t = m.tr[nt++];
    int l0 = nl, li = 0;
    auto add = [&](const char *id, double alt, bool ov, char flag, char altd) { if (nl < ML) { m.legs[nl] = mk_leg(++li, id, alt, ov, flag, altd); m.lp[nl] = &m.legs[nl]; nl++; } };
    if (k == navdb::CIFP_APPCH) {
      if (!s.opt.id.empty()) add(s.opt.id.c(), s.opt.alt, false, 0, '+');
      if (!s.faf.id.empty()) add(s.faf.id.c(), s.faf.alt, false, 'F', 0);
      add(s.rw.c(), s.eoa_alt, false, 'M', 0);
      for (int j = 0; j < s.nm; j++) add(s.missed[j].id.c(), s.missed[j].alt, false, 0, has(s.missed[j].alt) ? '+' : 0);
      t.name[0] = 0;
    } else {
      for (int j = 0; j < s.n; j++) add(s.fixes[j].id.c(), s.fixes[j].alt, s.fixes[j].ovfly, 0, 0);
      std::snprintf(t.name, sizeof t.name, "%s", s.rw.empty() ? "ALL" : s.rw.c());
    }
    t.n = nl - l0; t.legs = &m.lp[l0];
    navdb::CifpProc *dst = nullptr;
    for (int j = 0; j < m.c.n_proc[k]; j++) if (s.name == m.proc[k][j].name) dst = &m.proc[k][j];
    if (!dst) { if (m.c.n_proc[k] >= MP) continue; dst = &m.proc[k][m.c.n_proc[k]++]; }
    std::snprintf(dst->name, sizeof dst->name, "%s", s.name.c());
    dst->n_trans = 1; dst->trans = &t;
  }
}
const navdb::Cifp *cifp_m(const char *icao, navdb::CifpState *st) {
  navdb::CifpState bs;
  const navdb::Cifp *base = navdb::cifp(icao, &bs);
  if (st) *st = bs;
  if (!plt_has(icao)) return base;
  if (bs == navdb::CIFP_PENDING) return nullptr;
  if (st) *st = navdb::CIFP_READY;
  me_tick++;
  for (auto &m : ME) if (!std::strcmp(m.icao, icao) && m.ver == PLTDB_ver && m.base == base) { m.use = me_tick; return &m.c; }
  MEnt &m = ME[0].use <= ME[1].use ? ME[0] : ME[1];
  merge(m, icao, base); m.use = me_tick;
  return &m.c;
}

// ---------------------------------------------------------------- directory pages (list, select = edit, DEL twice, CREATE)
enum { D_PAPT, D_PALIGN, D_PRWY, D_PSID, D_PSTAR, D_PAPPR };
struct DE { Str<24> key; Str<32> label; int idx; };
static DE DL_[32];
static const char *proc_kind_name(int k) { return k == navdb::CIFP_STAR ? "STAR" : k == navdb::CIFP_APPCH ? "APPCH" : "SID"; }
static int dir_list(int d) {
  int n = 0;
  if (d == D_PAPT || d == D_PALIGN) {
    const Wpt *w = d == D_PAPT ? PLTDB.apt : PLTDB.align; int c = d == D_PAPT ? PLTDB.napt : PLTDB.nalign;
    for (int i = 0; i < c; i++) { DE &e = DL_[n++]; e.idx = i; e.key = w[i].id.c(); e.label.fmt("%s  %s", w[i].id.c(), sub_s(latlon_txt(w[i].lat, w[i].lon), 1, 8)); }
  } else if (d == D_PRWY) {
    for (int i = 0; i < PLTDB.nrwy; i++) { DE &e = DL_[n++]; e.idx = i; e.key.fmt("%s %s", PLTDB.rwy[i].icao.c(), PLTDB.rwy[i].rw.c()); e.label = e.key; }
  } else {
    int kind = d == D_PSID ? navdb::CIFP_SID : d == D_PSTAR ? navdb::CIFP_STAR : navdb::CIFP_APPCH;
    for (int i = 0; i < PLTDB.nproc; i++) {
      const PltProc &p = PLTDB.proc[i];
      if (p.kind != kind) continue;
      DE &e = DL_[n++]; e.idx = i; e.key.fmt("%s %s", p.icao.c(), p.name.c());
      if (kind == navdb::CIFP_APPCH) e.label.fmt("%s %s %s", p.icao.c(), p.typ.c(), p.rw.c());
      else if (!p.rw.empty()) e.label.fmt("%s %s", e.key.c(), p.rw.c());
      else e.label = e.key;
    }
  }
  for (int a = 1; a < n; a++) for (int b = a; b > 0 && std::strcmp(DL_[b - 1].key.c(), DL_[b].key.c()) > 0; b--) std::swap(DL_[b - 1], DL_[b]);
  return n;
}
static const char *dir_title(int d) {
  static const char *T_[6] = {"PLT AIRPORT", "ALIGN PT", "PLT RUNWAY", "PLT SID", "PLT STAR", "PLT APPROACH"};
  return T_[d];
}
template <class X> static void arr_remove(X *a, int &n, int i) { for (int j = i + 1; j < n; j++) a[j - 1] = a[j]; n--; }
static void dir_delete(int d, const DE &e) {
  if (d == D_PAPT) arr_remove(PLTDB.apt, PLTDB.napt, e.idx);
  else if (d == D_PALIGN) arr_remove(PLTDB.align, PLTDB.nalign, e.idx);
  else if (d == D_PRWY) arr_remove(PLTDB.rwy, PLTDB.nrwy, e.idx);
  else arr_remove(PLTDB.proc, PLTDB.nproc, e.idx);
  plt_changed();
}
static void open_edit(int d, const DE *e);
template <int D> static int dir_n() { int p = (dir_list(D) + 3) / 4; return p < 1 ? 1 : p; }
template <int D> static void dir_build(View &v, int sub) {
  v.title = dir_title(D);
  int n = dir_list(D);
  for (int i = 1; i <= 4; i++) {
    int k = (sub - 1) * 4 + i;
    if (k > n) break;
    int r = LSKROW[i];
    PL(v, r, DL_[k - 1].label.c());
    if (UI.del_armed == 2000 + k) PRI(v, r, "DEL"); else PR(v, r, "DEL");
  }
  if (n == 0) T(v, 5, 1, "DIRECTORY EMPTY", C_C);
  PL(v, 11, "CREATE"); PR(v, 11, "RETURN");
}
template <int D> static void dir_lsk(char s, int r, int sub) {
  int n = dir_list(D);
  if (r == 5) { if (s == 'L') open_edit(D, nullptr); else goto_page("PLTMENU"); return; }
  int k = (sub - 1) * 4 + r;
  if (k > n) return;
  DE e = DL_[k - 1];
  if (s == 'L') open_edit(D, &e);
  else if (UI.del_armed == 2000 + k) { UI.del_armed = 0; dir_delete(D, e); flash("DELETED"); }
  else UI.del_armed = 2000 + k;
}

// ---------------------------------------------------------------- position entry (LAT/LON or REF/RAD/DIS)
static bool pos_entry(const char *b, double *la, double *lo) {
  if (parse_latlon(b, la, lo)) return true;
  static Wpt w, cc[32]; int nc = 0; const char *e = nullptr;
  Wpt pw = pos_wpt();
  if (make_wpt_from_entry(b, &pw, &w, cc, &nc, &e)) { *la = w.lat; *lo = w.lon; return true; }
  return false;
}
static bool is_alnum_s(const char *s) {
  if (!*s) return false;
  for (; *s; s++) if (!((*s >= 'A' && *s <= 'Z') || (*s >= 'a' && *s <= 'z') || (*s >= '0' && *s <= '9'))) return false;
  return true;
}
// "^R?W?(%d%d?)([LRC]?)$" -> RWnn[LRC]
static bool parse_rw(const char *b, S8 *out) {
  const char *p = b;
  if (*p == 'R') p++;
  if (*p == 'W') p++;
  int n = 0, nd = 0; while (*p >= '0' && *p <= '9' && nd < 2) { n = n * 10 + (*p - '0'); p++; nd++; }
  if (!nd) return false;
  char sfx = 0; if (*p == 'L' || *p == 'R' || *p == 'C') sfx = *p++;
  if (*p) return false;
  if (n > 36) return false;
  if (sfx) out->fmt("RW%02d%c", n, sfx); else out->fmt("RW%02d", n);
  return true;
}

// ---------------------------------------------------------------- PLT AIRPORT / ALIGN PT edit
template <int D> static void pe_open() { if (CTX.pe.id.empty()) UI.cur = "id"; }
template <int D> static void pe_build(View &v, int) {
  const PeCtx &d = CTX.pe; int il = D == D_PAPT ? 4 : 5;
  v.title = dir_title(D); v.nopage = true;
  LB(v, 2, 1, "IDENT"); FLD(v, 3, 1, !d.id.empty() ? d.id.c() : (D == D_PAPT ? "----" : "-----"), C_G, "id", il);
  LB(v, 4, 1, "LAT/LON OR REF/RAD/DIS"); FLD(v, 5, 1, d.has_pos ? latlon_txt(d.lat, d.lon) : "N-- --.- E--- --.-", C_G, "pos", 18);
  if (D == D_PAPT) {
    LB(v, 6, 1, "ELEV FT"); FLD(v, 7, 1, has(d.elev) ? F("%d", (int)d.elev) : "----", C_G, "elev", 5);
    LB(v, 8, 1, "NAME"); FLD(v, 9, 1, !d.name.empty() ? d.name.c() : "------------", C_G, "name", 12);
  }
  PL(v, 11, "STORE"); PR(v, 11, "RETURN");
}
template <int D> static void pe_lsk(char s, int r, int) {
  const char *dir = D == D_PAPT ? "PAPT" : "PALIGN";
  if (s == 'L' && r == 1) set_cursor("id"); else if (s == 'L' && r == 2) set_cursor("pos");
  else if (s == 'L' && r == 3 && D == D_PAPT) set_cursor("elev"); else if (s == 'L' && r == 4 && D == D_PAPT) set_cursor("name");
  else if (s == 'L' && r == 5) {
    PeCtx &d = CTX.pe;
    if (d.id.empty() || !d.has_pos) { flash("INCOMPLETE"); return; }
    Wpt *arr = D == D_PAPT ? PLTDB.apt : PLTDB.align; int &n = D == D_PAPT ? PLTDB.napt : PLTDB.nalign;
    if (!d.old.empty() && d.old != d.id) for (int i = 0; i < n; i++) if (arr[i].id == d.old) { arr_remove(arr, n, i); break; }
    Wpt *dst = nullptr;
    for (int i = 0; i < n; i++) if (arr[i].id == d.id) dst = &arr[i];
    if (!dst) { if (n >= 16) { flash("DIRECTORY FULL"); return; } dst = &arr[n++]; }
    *dst = Wpt(); dst->id = d.id.c(); dst->lat = d.lat; dst->lon = d.lon; dst->kind = D == D_PAPT ? "APT" : "ALN"; dst->elev = d.elev; dst->name = d.name.c();
    plt_changed(); flash(F("STORED %s", d.id.c())); goto_page(dir);
  } else if (s == 'R' && r == 5) goto_page(dir);
}
template <int D> static int pe_fields(const char *id, int op, const char *b, const char **err) {
  bool k = streq(id, "id") || streq(id, "pos") || (D == D_PAPT && (streq(id, "elev") || streq(id, "name")));
  if (op == FE_HAS) return k;
  if (!k || op == FE_PM) return -1;
  PeCtx &d = CTX.pe;
  if (streq(id, "id")) { if (!is_alnum_s(b) || slen(b) > (D == D_PAPT ? 4 : 5)) { *err = "INVALID ENTRY"; return 0; } d.id = b; UI.cur = "pos"; return 1; }
  if (streq(id, "pos")) { double la, lo; if (!pos_entry(b, &la, &lo)) { *err = "INVALID ENTRY"; return 0; } d.has_pos = true; d.lat = la; d.lon = lo; return 1; }
  if (streq(id, "elev")) { double x = tonum(b); if (isnil(x) || x < -1500 || x > 15000) { *err = "INVALID ENTRY"; return 0; } d.elev = x; return 1; }
  if (slen(b) > 12) { *err = "INVALID ENTRY"; return 0; }
  d.name = b; return 1;
}

// ---------------------------------------------------------------- PLT RUNWAY edit
static void pr_open() { if (CTX.pr.icao.empty()) UI.cur = "apt"; }
static void pr_build(View &v, int) {
  const PrCtx &d = CTX.pr;
  v.title = "PLT RUNWAY"; v.nopage = true;
  LB(v, 2, 1, "AIRPORT"); FLD(v, 3, 1, !d.icao.empty() ? d.icao.c() : "----", C_G, "apt", 4);
  LBR(v, 2, "RUNWAY"); FLD(v, 3, 1, !d.rw.empty() ? d.rw.c() : "RW---", C_G, "rw", 5, true);
  LB(v, 4, 1, "THRESHOLD LAT/LON"); FLD(v, 5, 1, d.has_pos ? latlon_txt(d.lat, d.lon) : "N-- --.- E--- --.-", C_G, "pos", 18);
  LB(v, 6, 1, "ELEV FT"); FLD(v, 7, 1, has(d.elev) ? F("%d", (int)d.elev) : "----", C_G, "elev", 5);
  LBR(v, 6, "CRS"); FLD(v, 7, 1, has(d.crs) ? crs_deg(d.crs) : F("---%c", DEG), C_G, "crs", 4, true);
  PL(v, 11, "STORE"); PR(v, 11, "RETURN");
}
static void pr_lsk(char s, int r, int) {
  PrCtx &d = CTX.pr;
  if (s == 'L' && r == 1) set_cursor("apt"); else if (s == 'R' && r == 1) set_cursor("rw"); else if (s == 'L' && r == 2) set_cursor("pos");
  else if (s == 'L' && r == 3) set_cursor("elev"); else if (s == 'R' && r == 3) set_cursor("crs");
  else if (s == 'L' && r == 5) {
    if (d.icao.empty() || d.rw.empty() || !d.has_pos) { flash("INCOMPLETE"); return; }
    PltRwy *dst = nullptr;
    for (int i = 0; i < PLTDB.nrwy; i++) if (PLTDB.rwy[i].icao == d.icao && PLTDB.rwy[i].rw == d.rw) dst = &PLTDB.rwy[i];
    if (!dst) { if (PLTDB.nrwy >= 32) { flash("DIRECTORY FULL"); return; } dst = &PLTDB.rwy[PLTDB.nrwy++]; }
    dst->icao = d.icao; dst->rw = d.rw; dst->lat = d.lat; dst->lon = d.lon; dst->elev = nz(d.elev); dst->crs = d.crs;
    plt_changed(); flash(F("STORED %s", d.rw.c())); goto_page("PRWY");
  } else if (s == 'R' && r == 5) goto_page("PRWY");
}
static int pr_fields(const char *id, int op, const char *b, const char **err) {
  bool k = streq(id, "apt") || streq(id, "rw") || streq(id, "pos") || streq(id, "elev") || streq(id, "crs");
  if (op == FE_HAS) return k;
  if (!k || op == FE_PM) return -1;
  PrCtx &d = CTX.pr;
  if (streq(id, "apt")) { if (slen(b) != 4 || !is_alnum_s(b)) { *err = "INVALID ENTRY"; return 0; } d.icao = b; UI.cur = "rw"; return 1; }
  if (streq(id, "rw")) { if (!parse_rw(b, &d.rw)) { *err = "INVALID ENTRY"; return 0; } UI.cur = "pos"; return 1; }
  if (streq(id, "pos")) { double la, lo; if (!pos_entry(b, &la, &lo)) { *err = "INVALID ENTRY"; return 0; } d.has_pos = true; d.lat = la; d.lon = lo; return 1; }
  double x = tonum(b);
  if (streq(id, "elev")) { if (isnil(x)) { *err = "INVALID ENTRY"; return 0; } d.elev = x; return 1; }
  if (isnil(x) || x > 360) { *err = "INVALID ENTRY"; return 0; }
  d.crs = lua_mod(x, 360); return 1;
}

// ---------------------------------------------------------------- PLT SID / STAR edit
static int g_pp_k = 1;
static void cb_pp_fix(const Wpt &w) {
  PpCtx &d = CTX.pp;
  if (d.n >= 20) return;
  int k = g_pp_k < d.n + 1 ? g_pp_k : d.n + 1;
  for (int j = d.n; j >= k; j--) d.fixes[j] = d.fixes[j - 1];
  d.fixes[k - 1] = PltFix(); d.fixes[k - 1].id = w.id.c(); d.n++;
}
template <int K> static int pp_n() { int p = (CTX.pp.n + 1 + 3) / 4; return 1 + (p < 1 ? 1 : p); }
template <int K> static void pp_open() { if (CTX.pp.icao.empty()) UI.cur = "apt"; }
template <int K> static void pp_build(View &v, int sub) {
  const PpCtx &d = CTX.pp;
  const char *kn = proc_kind_name(K);
  v.title = F("PLT/%s", kn);
  if (sub == 1) {
    LBR(v, 2, "AIRPORT"); FLD(v, 3, 1, !d.icao.empty() ? d.icao.c() : "----", C_G, "apt", 4, true);
    LBR(v, 4, "RUNWAY"); FLD(v, 5, 1, !d.rw.empty() ? d.rw.c() : "--", C_G, "rw", 5, true);
    LBR(v, 6, kn); FLD(v, 7, 1, !d.name.empty() ? d.name.c() : "------", C_G, "name", 6, true);
    LB(v, 2, 1, "LEGS"); T(v, 3, 1, F("%d", d.n), C_G);
    PL(v, 7, F("%s LEGS", kn)); PL(v, 11, "STORE"); PR(v, 11, "RETURN");
  } else {
    int base = (sub - 2) * 4;
    for (int i = 1; i <= 4; i++) {
      int k = base + i, r = LSKROW[i];
      T(v, r, 1, num2(k), C_W);
      if (k <= d.n) {
        const PltFix &f = d.fixes[k - 1];
        FLD(v, r, 4, F("%s%s", f.id.c(), f.ovfly ? "*" : ""), C_G, F("f%d", i), 7);
        FLD(v, r, 1, has(f.alt) ? fmt_alt(f.alt, FPL.ta) : "-----", C_G, F("a%d", i), 6, true);
      } else if (k == d.n + 1) FLD(v, r, 4, "-----", C_G, F("f%d", i), 7);
    }
    PR(v, 11, "RETURN");
  }
}
template <int K> static void pp_lsk(char s, int r, int sub) {
  PpCtx &d = CTX.pp;
  const char *dir = K == navdb::CIFP_SID ? "PSID" : "PSTAR";
  if (sub == 1) {
    static const char *F3[3] = {"apt", "rw", "name"};
    if (s == 'R' && r <= 3) set_cursor(F3[r - 1]);
    else if (s == 'L' && r == 3) UI.sub = 2;
    else if (s == 'L' && r == 5) {
      if (d.icao.empty() || d.name.empty() || d.n == 0) { flash("INCOMPLETE"); return; }
      if (!d.old.empty() && d.old != d.name)
        for (int i = 0; i < PLTDB.nproc; i++) if (PLTDB.proc[i].kind == K && PLTDB.proc[i].icao == d.icao && PLTDB.proc[i].name == d.old) { arr_remove(PLTDB.proc, PLTDB.nproc, i); break; }
      PltProc *dst = nullptr;
      for (int i = 0; i < PLTDB.nproc; i++) if (PLTDB.proc[i].kind == K && PLTDB.proc[i].icao == d.icao && PLTDB.proc[i].name == d.name) dst = &PLTDB.proc[i];
      if (!dst) { if (PLTDB.nproc >= 32) { flash("DIRECTORY FULL"); return; } dst = &PLTDB.proc[PLTDB.nproc++]; }
      *dst = PltProc(); dst->icao = d.icao; dst->kind = K; dst->name = d.name; dst->rw = d.rw; dst->n = d.n;
      for (int j = 0; j < d.n; j++) dst->fixes[j] = d.fixes[j];
      plt_changed(); flash(F("STORED %s", d.name.c())); goto_page(dir);
    } else if (s == 'R' && r == 5) goto_page(dir);
  } else {
    if (s == 'R' && r == 5) { UI.sub = 1; return; }
    int k = (sub - 2) * 4 + r;
    if (s == 'L' && r <= 4) {
      const char *f = F("f%d", r);
      if (k <= d.n && cur_is(f)) d.fixes[k - 1].ovfly = !d.fixes[k - 1].ovfly;   // second press toggles fly-over
      else set_cursor(f);
    } else if (s == 'R' && r <= 4 && k <= d.n) set_cursor(F("a%d", r));
  }
}
template <int K> static int pp_fields(const char *id, int op, const char *b, const char **err) {
  bool fa = (id[0] == 'f' || id[0] == 'a') && id[1] >= '1' && id[1] <= '9' && !id[2];
  bool k = streq(id, "apt") || streq(id, "rw") || streq(id, "name") || fa;
  if (op == FE_HAS) return k;
  if (!k || op == FE_PM) return -1;
  PpCtx &d = CTX.pp;
  if (streq(id, "apt")) {
    Wpt a; if (slen(b) != 4 || !is_alnum_s(b) || !get_airport(b, &a)) { *err = "NOT IN DATA BASE"; return 0; }
    d.icao = b; UI.cur = "rw"; return 1;
  }
  if (streq(id, "rw")) {
    if (!*b) { d.rw = ""; UI.cur = "name"; return 1; }
    S8 rw; if (!parse_rw(b, &rw)) { *err = "INVALID ENTRY"; return 0; }
    navdb::CifpRwy *r = nullptr; if (!get_runway(d.icao.c(), rw.c(), &r)) { *err = "NOT IN DATA BASE"; return 0; }
    d.rw = rw; UI.cur = "name"; return 1;
  }
  if (streq(id, "name")) { if (!is_alnum_s(b) || slen(b) > 6) { *err = "INVALID ENTRY"; return 0; } d.name = b; return 1; }
  int i = id[1] - '0', kk = (UI.sub - 2) * 4 + i;
  if (id[0] == 'a') {
    if (kk < 1 || kk > d.n) return 0;
    if (!*b) { d.fixes[kk - 1].alt = NIL; return 1; }
    double a = parse_alt(b); if (isnil(a)) { *err = "INVALID ENTRY"; return 0; }
    d.fixes[kk - 1].alt = a; return 1;
  }
  if (streq(b, "DEL") || streq(b, "0")) { if (kk >= 1 && kk <= d.n) arr_remove(d.fixes, d.n, kk - 1); return 1; }
  Wpt ref; bool hr = false;
  if (kk >= 2 && kk - 1 <= d.n) { double la = POS.lat, lo = POS.lon; hr = find_wpt(d.fixes[kk - 2].id.c(), &la, &lo, nullptr, &ref); }
  if (!hr && !d.icao.empty()) hr = get_airport(d.icao.c(), &ref);
  if (!hr) ref = pos_wpt();
  g_pp_k = kk;
  ask_wpt(b, ref, cb_pp_fix);
  return 1;
}

// ---------------------------------------------------------------- PLT APPROACH (manual 4-60): R25-P etc.
static const char *ATYPES[7] = {"VFR", "VOR", "RNV", "TACAN", "ILS", "LOC", "BC"};
static const char ALET[7] = {'F', 'S', 'R', 'T', 'I', 'L', 'B'};
static const char *pa_name(const PaCtx &d) {
  char l = 'R';
  for (int i = 0; i < 7; i++) if (d.typ == ATYPES[i]) l = ALET[i];
  const char *rw = !d.rw.empty() ? d.rw.c() : "RW--";
  return F("%c%s-P", l, slen(rw) > 2 ? rw + 2 : "");
}
static bool pa_fpa(const PaCtx &d, double *fpa, double *dist) {
  if (d.icao.empty() || d.rw.empty() || d.faf.id.empty() || isnil(d.faf.alt)) return false;
  navdb::CifpRwy *r = nullptr;
  if (!get_runway(d.icao.c(), d.rw.c(), &r) || !r) return false;
  Wpt f; double la = r->lat, lo = r->lon;
  if (!find_wpt(d.faf.id.c(), &la, &lo, nullptr, &f)) return false;
  *dist = gc_dist(f.lat, f.lon, r->lat, r->lon);
  double eoa = has(d.eoa_alt) ? d.eoa_alt : nz(r->elev) + 50;
  *fpa = std::atan((d.faf.alt - eoa) / std::fmax(*dist * FT_PER_NM, 1)) * R2D;
  return true;
}
static PltFix *g_pa_tgt = nullptr; static double g_pa_alt = NIL; static int g_pa_k = 1;
static void cb_pa_fix(const Wpt &w) { if (g_pa_tgt) { g_pa_tgt->id = w.id.c(); if (has(g_pa_alt)) g_pa_tgt->alt = g_pa_alt; } }
static void cb_pa_missed(const Wpt &w) {
  PaCtx &d = CTX.pa;
  if (d.nm >= 8) return;
  int k = g_pa_k < d.nm + 1 ? g_pa_k : d.nm + 1;
  for (int j = d.nm; j >= k; j--) d.missed[j] = d.missed[j - 1];
  d.missed[k - 1] = PltFix(); d.missed[k - 1].id = w.id.c(); d.nm++;
}
static int pa_n() { return 2; }
static void pa_open() { if (CTX.pa.icao.empty()) UI.cur = "apt"; }
static void pa_build(View &v, int sub) {
  const PaCtx &d = CTX.pa;
  v.title = "PLT/APPR";
  if (sub == 1) {
    LBR(v, 2, "AIRPORT"); FLD(v, 3, 1, !d.icao.empty() ? d.icao.c() : "----", C_G, "apt", 4, true);
    LBR(v, 4, "RUNWAY"); FLD(v, 5, 1, !d.rw.empty() ? d.rw.c() : "RW--", C_G, "rw", 5, true);
    LBR(v, 6, "TYPE"); PR(v, 7, !d.typ.empty() ? d.typ.c() : "RNV");
    LB(v, 2, 1, "OPT WPT"); FLD(v, 3, 1, F("%s %s", !d.opt.id.empty() ? d.opt.id.c() : "-----", has(d.opt.alt) ? fmt_alt(d.opt.alt, FPL.ta) : "-----"), C_G, "opt", 12);
    LB(v, 4, 1, "FAF"); FLD(v, 5, 1, F("%s %s", !d.faf.id.empty() ? d.faf.id.c() : "-----", has(d.faf.alt) ? fmt_alt(d.faf.alt, FPL.ta) : "-----"), C_G, "faf", 12);
    LB(v, 6, 1, "EOA ALT"); FLD(v, 7, 1, has(d.eoa_alt) ? F("%d", (int)d.eoa_alt) : "----", C_G, "eoa", 5);
    double fpa, dist; bool ok = pa_fpa(d, &fpa, &dist);
    LB(v, 8, 1, "FPA"); T(v, 9, 1, ok ? F("%.2f%c", fpa, DEG) : F("-.--%c", DEG), C_G); if (ok) T(v, 9, 9, F("%sNM", fmt_dist(dist)), C_G, true);
    LBR(v, 8, "NAME"); TR(v, 9, pa_name(d), C_G);
    PL(v, 11, "STORE"); PR(v, 11, "RETURN");
  } else {
    LB(v, 2, 1, "MISSED APPROACH");
    for (int i = 1; i <= 4; i++) {
      int r = LSKROW[i];
      T(v, r, 1, num2(i), C_W);
      if (i <= d.nm) {
        const PltFix &m = d.missed[i - 1];
        FLD(v, r, 4, m.id.c(), C_G, F("m%d", i), 7); FLD(v, r, 1, has(m.alt) ? fmt_alt(m.alt, FPL.ta) : "-----", C_G, F("ma%d", i), 6, true);
      } else if (i == d.nm + 1) FLD(v, r, 4, "-----", C_G, F("m%d", i), 7);
    }
    PR(v, 11, "RETURN");
  }
}
static void pa_lsk(char s, int r, int sub) {
  PaCtx &d = CTX.pa;
  if (sub == 2) {
    if (s == 'R' && r == 5) UI.sub = 1; else if (s == 'L' && r <= 4) set_cursor(F("m%d", r)); else if (s == 'R' && r <= 4 && r <= d.nm) set_cursor(F("ma%d", r));
    return;
  }
  if (s == 'R' && r == 1) set_cursor("apt"); else if (s == 'R' && r == 2) set_cursor("rw");
  else if (s == 'R' && r == 3) { int i = 0; for (int k = 0; k < 7; k++) if (d.typ == ATYPES[k]) i = k; d.typ = ATYPES[(i + 1) % 7]; }
  else if (s == 'L' && r == 1) set_cursor("opt"); else if (s == 'L' && r == 2) set_cursor("faf"); else if (s == 'L' && r == 3) set_cursor("eoa");
  else if (s == 'L' && r == 5) {
    if (d.icao.empty() || d.rw.empty() || d.faf.id.empty() || isnil(d.faf.alt)) { flash("INCOMPLETE"); return; }
    double fpa, dist;
    if (pa_fpa(d, &fpa, &dist) && (fpa < 1.5 || fpa > 6.0)) { flash("FPA OUT OF RANGE"); return; }
    S8 name = pa_name(d);
    auto find = [&](const S8 &nm) { for (int i = 0; i < PLTDB.nproc; i++) if (PLTDB.proc[i].kind == navdb::CIFP_APPCH && PLTDB.proc[i].icao == d.icao && PLTDB.proc[i].name == nm) return i; return -1; };
    if (!d.old.empty() && d.old != name) { int o = find(d.old); if (o >= 0) arr_remove(PLTDB.proc, PLTDB.nproc, o); }
    int i = find(name);
    if (i < 0) { if (PLTDB.nproc >= 32) { flash("DIRECTORY FULL"); return; } i = PLTDB.nproc++; }
    PltProc &p = PLTDB.proc[i];
    p = PltProc(); p.icao = d.icao; p.kind = navdb::CIFP_APPCH; p.name = name; p.rw = d.rw; p.typ = d.typ;
    p.opt = d.opt; p.faf = d.faf; p.eoa_alt = d.eoa_alt; p.nm = d.nm; for (int j = 0; j < d.nm; j++) p.missed[j] = d.missed[j];
    plt_changed(); flash(F("STORED %s", name.c())); goto_page("PAPPR");
  } else if (s == 'R' && r == 5) goto_page("PAPPR");
}
static int pa_fields(const char *id, int op, const char *b, const char **err) {
  bool m = id[0] == 'm' && ((id[1] >= '1' && id[1] <= '9' && !id[2]) || (id[1] == 'a' && id[2] >= '1' && id[2] <= '9' && !id[3]));
  bool k = streq(id, "apt") || streq(id, "rw") || streq(id, "eoa") || streq(id, "opt") || streq(id, "faf") || m;
  if (op == FE_HAS) return k;
  if (!k || op == FE_PM) return -1;
  PaCtx &d = CTX.pa;
  if (streq(id, "apt")) {
    Wpt a; if (slen(b) != 4 || !is_alnum_s(b) || !get_airport(b, &a)) { *err = "NOT IN DATA BASE"; return 0; }
    d.icao = b; UI.cur = "rw"; return 1;
  }
  if (streq(id, "rw")) {
    S8 rw; if (!parse_rw(b, &rw)) { *err = "INVALID ENTRY"; return 0; }
    navdb::CifpRwy *r = nullptr; if (!get_runway(d.icao.c(), rw.c(), &r) || !r) { *err = "NOT IN DATA BASE"; return 0; }
    d.rw = rw; if (isnil(d.eoa_alt)) d.eoa_alt = std::floor(nz(r->elev) + 50);
    UI.cur = "faf"; return 1;
  }
  if (streq(id, "eoa")) { double x = tonum(b); if (isnil(x)) { *err = "INVALID ENTRY"; return 0; } d.eoa_alt = x; return 1; }
  if (streq(id, "opt") || streq(id, "faf")) {   // "IDENT/ALT" (+/- key gives the slash)
    char wid[16]; const char *sl = std::strchr(b, '/');
    int lw = sl ? (int)(sl - b) : slen(b);
    if (lw < 1 || lw > 15) { *err = "INVALID ENTRY"; return 0; }
    std::snprintf(wid, sizeof wid, "%.*s", lw, b);
    if (!is_alnum_s(wid)) { *err = "INVALID ENTRY"; return 0; }
    const char *as = sl ? sl + 1 : "";
    if (*as && !is_digits(as)) { *err = "INVALID ENTRY"; return 0; }
    g_pa_tgt = streq(id, "opt") ? &d.opt : &d.faf; g_pa_alt = *as ? parse_alt(as) : NIL;
    ask_wpt(wid, pos_wpt(), cb_pa_fix);
    return 1;
  }
  if (id[1] == 'a') {
    int i = id[2] - '0';
    double a = parse_alt(b); if (isnil(a)) { *err = "INVALID ENTRY"; return 0; }
    if (i <= d.nm) d.missed[i - 1].alt = a;
    return 1;
  }
  int i = id[1] - '0';
  if (streq(b, "DEL") || streq(b, "0")) { if (i <= d.nm) arr_remove(d.missed, d.nm, i - 1); return 1; }
  g_pa_k = i;
  ask_wpt(b, pos_wpt(), cb_pa_missed);
  return 1;
}

static void open_edit(int d, const DE *e) {
  if (d == D_PAPT || d == D_PALIGN) {
    PeCtx &p = CTX.pe; p = PeCtx();
    if (e) { const Wpt &w = (d == D_PAPT ? PLTDB.apt : PLTDB.align)[e->idx]; p.id = w.id.c(); p.has_pos = true; p.lat = w.lat; p.lon = w.lon; p.elev = w.elev; p.name = w.name.c(); p.old = w.id.c(); }
    goto_page(d == D_PAPT ? "PAPTE" : "PALIGNE");
  } else if (d == D_PRWY) {
    PrCtx &p = CTX.pr; p = PrCtx();
    if (e) { const PltRwy &r = PLTDB.rwy[e->idx]; p.icao = r.icao; p.rw = r.rw; p.has_pos = true; p.lat = r.lat; p.lon = r.lon; p.elev = r.elev; p.crs = r.crs; }
    goto_page("PRWYE");
  } else if (d == D_PSID || d == D_PSTAR) {
    PpCtx &p = CTX.pp; p = PpCtx(); p.kind = d == D_PSID ? navdb::CIFP_SID : navdb::CIFP_STAR;
    if (e) { const PltProc &s = PLTDB.proc[e->idx]; p.icao = s.icao; p.name = s.name; p.rw = s.rw; p.n = s.n; for (int j = 0; j < s.n; j++) p.fixes[j] = s.fixes[j]; p.old = s.name; }
    goto_page(d == D_PSID ? "PSIDE" : "PSTARE");
  } else {
    PaCtx &p = CTX.pa; p = PaCtx();
    if (e) {
      const PltProc &a = PLTDB.proc[e->idx];
      p.icao = a.icao; p.rw = a.rw; p.typ = a.typ; p.opt = a.opt; p.faf = a.faf; p.eoa_alt = a.eoa_alt; p.nm = a.nm;
      for (int j = 0; j < a.nm; j++) p.missed[j] = a.missed[j];
      p.old = a.name;
    }
    goto_page("PAPPRE");
  }
}

#define DIRP(NAME, D) {NAME, dir_n<D>, dir_build<D>, dir_lsk<D>, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr}
static const Page PLT_PAGES[] = {
  DIRP("PAPT", D_PAPT), DIRP("PALIGN", D_PALIGN), DIRP("PRWY", D_PRWY), DIRP("PSID", D_PSID), DIRP("PSTAR", D_PSTAR), DIRP("PAPPR", D_PAPPR),
  {"PAPTE", nullptr, pe_build<D_PAPT>, pe_lsk<D_PAPT>, pe_open<D_PAPT>, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, pe_fields<D_PAPT>},
  {"PALIGNE", nullptr, pe_build<D_PALIGN>, pe_lsk<D_PALIGN>, pe_open<D_PALIGN>, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, pe_fields<D_PALIGN>},
  {"PRWYE", nullptr, pr_build, pr_lsk, pr_open, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, pr_fields},
  {"PSIDE", pp_n<navdb::CIFP_SID>, pp_build<navdb::CIFP_SID>, pp_lsk<navdb::CIFP_SID>, pp_open<navdb::CIFP_SID>, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, pp_fields<navdb::CIFP_SID>},
  {"PSTARE", pp_n<navdb::CIFP_STAR>, pp_build<navdb::CIFP_STAR>, pp_lsk<navdb::CIFP_STAR>, pp_open<navdb::CIFP_STAR>, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, pp_fields<navdb::CIFP_STAR>},
  {"PAPPRE", pa_n, pa_build, pa_lsk, pa_open, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, pa_fields},
};
#undef DIRP
void pilot_register() { for (auto &p : PLT_PAGES) pages_register(&p); }

}  // namespace uns
}  // namespace avx
}  // namespace t154
