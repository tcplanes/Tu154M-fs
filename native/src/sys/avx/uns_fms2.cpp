// Tu-154M native, AVX: port of xp154 main_panel/uns1/uns_fms2.lua - second FMS of the dual installation (Tu-154M:
// always fitted), crossfill (X FILL page), SYNC mode (SCN 1002), FMS2 screen relabelling and FMS2 persistence.
// Model: two Fms instances (state + page context + extras) in static storage; CUR points at the active one and
// fms_enter(id) switches it (Lua: globals swapped with INST[id]). All page / guidance / drawing code runs on CUR.
// CrewSC (uns_sync.lua) has no MSFS counterpart: the snapshot roots / apply hooks and the participant checks are
// left out (the native unit is always host / stand-alone).
#include "uns_pg.h"
#include "../../core/sc_hooks.h"
#include <cstring>
#include <cstdio>

namespace t154 {
namespace avx {
namespace uns {

// ---------------------------------------------------------------- instances
static Fms g_fms[2];
static Ctx g_ctx[2];
static Extra g_x[2];
Fms *CUR = &g_fms[0];
int FMS_ID = 1;
bool FMS2_ON = true;        // Tu-154M (sw_acft() == "M")
Pair PAIR;
static const double XFR_T = 2.6;   // s: CROSSFILL RECEIVE IN PROGRESS screen
static struct FmsBoot {
  FmsBoot() {
    for (int i = 0; i < 2; i++) { g_fms[i].ctx = &g_ctx[i]; g_fms[i].x = &g_x[i]; }
    g_fms[0].u_power = D_uns_power; g_fms[0].u_brt = D_uns_brt; g_fms[0].u_msg = D_uns_msg;
    g_fms[1].u_power = D_uns2_power; g_fms[1].u_brt = D_uns2_brt; g_fms[1].u_msg = D_uns2_msg;
    // shared cockpit: the crew PC shows the host's UNS (pages, flight plan, LNAV / VNAV, power-up test) - plain data only
    // (Fms: pos .. perf, never the ctx / x pointers or the dataref handles)
    static const char *const FN[2] = {"uns_fms1", "uns_fms2"}, *const CN[2] = {"uns_ctx1", "uns_ctx2"}, *const XN[2] = {"uns_x1", "uns_x2"};
    for (int i = 0; i < 2; i++) {
      schook::blob_add(FN[i], &g_fms[i].pos, (int)((char *)&g_fms[i].u_power - (char *)&g_fms[i].pos));
      schook::blob_add(CN[i], &g_ctx[i], (int)sizeof(Ctx));
      schook::blob_add(XN[i], &g_x[i], (int)sizeof(Extra));
    }
    schook::blob_add("uns_settings", &SETTINGS, (int)sizeof SETTINGS);
    schook::blob_add("uns_pilot", &PILOT, (int)sizeof PILOT);
    schook::blob_add("uns_routes", &ROUTES, (int)sizeof ROUTES);
    schook::blob_add("uns_pltdb", &PLTDB, (int)sizeof PLTDB);
    schook::blob_add("uns_pltdb_ver", &PLTDB_ver, (int)sizeof PLTDB_ver);
  }
} g_fms_boot;

Fms &fms_inst(int id) { return g_fms[id == 2 ? 1 : 0]; }
void fms_enter(int id) { if (id != 1 && id != 2) id = 1; CUR = &g_fms[id - 1]; FMS_ID = id; }
bool fms_dual() { return FMS2_ON; }
int fms_other_id() { return FMS_ID == 2 ? 1 : 2; }
int fms_nav_id() { return get(D_uns_nav_src) == 1 ? 2 : 1; }
// the selected navigation FMS without power: its outputs say "invalid" (flag, zero steering)
void fms_nav_outputs_off() {
  if (PWR.on) return;
  LN.valid = false; LN.roll = 0; LN.xtk = 0;
  VN.active = false; VN.vdev = 0; VN.vs_req = 0; VN.tod = -1;
  lnav_outputs(); vnav_outputs();
}

// ---------------------------------------------------------------- FMS2 screen text: own sensors 2, the other FMS 1
static bool upc(char c) { return c >= 'A' && c <= 'Z'; }
static bool wordc(char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'); }
// Lua gsub("(%u%u%u ?)([12])%f[%W]") with FMS / GPS / ADC: whole tokens only ("FMS 2ND CRS" stays)
static int relabel_line(char *s, int n) {
  int changed = 0, i = 0;
  while (i + 3 < n) {
    if (upc(s[i]) && upc(s[i + 1]) && upc(s[i + 2])) {
      int j = i + 3;
      if (j < n && s[j] == ' ') j++;
      if (j < n && (s[j] == '1' || s[j] == '2') && (j + 1 >= n || !wordc(s[j + 1]))) {
        bool w = (s[i] == 'F' && s[i + 1] == 'M' && s[i + 2] == 'S') || (s[i] == 'G' && s[i + 1] == 'P' && s[i + 2] == 'S') || (s[i] == 'A' && s[i + 1] == 'D' && s[i + 2] == 'C');
        if (w) { s[j] = s[j] == '1' ? '2' : '1'; changed++; }
        i = j + 1; continue;   // the match is consumed either way (gsub)
      }
    }
    i++;
  }
  return changed;
}
const char *fms_label(const char *s) {
  if (FMS_ID != 2 || !s) return s;
  static char buf[4][64]; static int k = 0;
  char *b = buf[k = (k + 1) & 3];
  std::snprintf(b, 64, "%s", s);
  relabel_line(b, (int)std::strlen(b));
  return b;
}
static void relabel_cells(Cell (*cells)[25]) {
  for (int r = 1; r <= 11; r++) {
    char line[25];
    bool any = false;
    for (int c = 1; c <= 24; c++) { char ch = cells[r][c].ch; line[c - 1] = ch ? ch : ' '; }
    line[24] = 0;
    if (!std::strstr(line, "FMS") && !std::strstr(line, "GPS") && !std::strstr(line, "ADC")) continue;
    char nl[25]; std::memcpy(nl, line, 25);
    if (!relabel_line(nl, 24)) continue;
    for (int c = 1; c <= 24; c++) if (nl[c - 1] != line[c - 1] && cells[r][c].ch) { cells[r][c].ch = nl[c - 1]; any = true; }
    (void)any;
  }
}
void fms_relabel(View &v) {
  if (FMS_ID != 2) return;
  relabel_cells(v.cells);
  if (v.overlay) relabel_cells(v.ov_cells);
  if (!v.title.empty()) { Str<32> t = fms_label(v.title.c()); v.title = t.c(); }
}
// SCN 1002, dual installation, not synchronised: inverse "I" at the top left (manual 3-67)
bool fms_indep_mark() { return FMS2_ON && SW_NEW() && SETTINGS.dual_sync && !PAIR.sync; }

// ---------------------------------------------------------------- copying data between the FMSs
enum { P_FPL = 1, P_LN = 2, P_VN = 4, P_FUELD = 8, P_TCOMP = 16, P_POSBIAS = 32 };
static const int SYNC_PARTS = P_FPL | P_LN | P_VN | P_FUELD | P_TCOMP;
static void fms_copy(int a, int b, int parts) {
  if (a == b) return;
  Fms &s = fms_inst(a), &d = fms_inst(b);
  int oldver = d.fpl.ver;
  if (parts & P_FPL) d.fpl = s.fpl;
  if (parts & P_LN) d.ln = s.ln;
  if (parts & P_VN) d.vn = s.vn;   // (xp154 keeps the destination's list / profile: both are rebuilt every frame here)
  if (parts & P_FUELD) d.fueld = s.fueld;
  if (parts & P_TCOMP) d.x->tcomp = s.x->tcomp;
  if (parts & P_POSBIAS) { d.x->bias_dlat = s.x->bias_dlat; d.x->bias_dlon = s.x->bias_dlon; d.x->bias_t = s.x->bias_t; }
  if (parts & P_FPL) d.fpl.ver = (oldver > s.fpl.ver ? oldver : s.fpl.ver) + 1;   // MFD / caches see a new plan
  dlog(1, "FMS%d -> FMS%d: parts %d", a, b, parts);
}
// flight plan crossfill into the active FMS: the FR / TO leg is kept when its waypoints are in the new plan (5-9)
static int find_id(const char *id) { for (int k = 1; k <= FPL.n; k++) if (IT(k).t == IT_WPT && IT(k).w.id == id) return k; return 0; }
static void xfill_fpl(int from) {
  S16 oto_id; bool has_fr = false; Wpt ofr;
  if (LN.to_it) oto_id = itp(LN.to_it)->w.id.c();
  if (LN.fr_it) { ofr = itp(LN.fr_it)->w; has_fr = true; }
  fms_copy(from, FMS_ID, P_FPL);
  for (int k = FPL.n; k >= 1; k--) if (IT(k).t == IT_HOLD) fpl_remove(k);
  int ki = oto_id.empty() ? 0 : find_id(oto_id.c());
  if (ki) {
    LN.to_it = IT(ki).uid;
    int kf = has_fr ? find_id(ofr.id.c()) : 0;
    if (kf && kf < ki) { LN.fr_it = IT(kf).uid; LN.has_fr_pt = false; }
    else if (has_fr) { LN.fr_it = 0; LN.has_fr_pt = true; LN.fr_pt.id = ofr.id.c(); LN.fr_pt.lat = ofr.lat; LN.fr_pt.lon = ofr.lon; LN.fr_pt.cf = false; LN.fr_pt.arc_n = 0; }
    LN.has_turn = false;
  } else {
    LN.to_it = 0; LN.fr_it = 0; LN.linked = false;
    if (LN.mode == "FPL" || LN.mode == "DTO") LN.mode = "NONE";
  }
  fpl_changed(F("crossfill %d", from));
  if (!LN.to_it && FPL.n > 1) lnav_autolink("crossfill");
}

// ---------------------------------------------------------------- crossfill (PULL configuration, manuals 5-8 / 3-156)
bool fms_sync_cfg() { return FMS2_ON && SW_NEW() && SETTINGS.dual_sync; }
static bool o_up(const Fms &o) { return o.pwr.on && o.pwr.boot_t >= 3; }
bool xfill_avail(const char *kind) {
  if (!FMS2_ON) return false;
  const Fms &o = fms_inst(fms_other_id());
  if (!o_up(o)) return false;
  if (fms_sync_cfg()) return streq(kind, "INIT") && !PWR.accepted && o.pwr.accepted;
  if (streq(kind, "INIT")) return o.pwr.accepted;
  if (streq(kind, "FPL")) return o.fpl.n > 0;
  if (streq(kind, "FUEL")) return o.fueld.init;
  if (streq(kind, "MSTR")) return o.pwr.accepted && o.fpl.n > 0 && o.fueld.init;
  return false;
}
// FMS n as text on the active FMS's screen (FMS2's screen swaps FMS1 / FMS2 when drawn, see fms_label)
const char *fms_txt(int n) { if (FMS_ID == 2) n = 3 - n; return F("FMS%d", n); }
static bool xfr_kind_ok(const char *k) { return streq(k, "FPL") || streq(k, "FUEL") || streq(k, "INIT") || streq(k, "MSTR"); }
// every crossfill entry point opens the X FILL page (user 2026-11-10): source selected there, then X-FILL
void fms_xfill(const char *kind) {
  if (!xfr_kind_ok(kind)) return;
  if (!FMS2_ON) { flash("XFILL NOT INSTALLED"); return; }
  if (fms_sync_cfg() && !(streq(kind, "INIT") && !PWR.accepted)) { flash("FMS SYNC MODE"); return; }
  CTX.xsel_has = true; CTX.xsel_kind = kind; CTX.xsel_src = 0;
  goto_page("XFILL");
}
bool xfill_menu_avail() { return FMS2_ON && !fms_sync_cfg(); }
bool fms_xfr_active() { return CTX.xfr_has; }
int fms_xfr_from() { return CTX.xfr_has ? CTX.xfr_from : 2; }
static void apply_xfill(int src, const char *kind) {
  const Fms &o = fms_inst(src);
  bool mstr = streq(kind, "MSTR");
  if (streq(kind, "FPL") || mstr) { if (o.fpl.n > 0) xfill_fpl(src); }
  if (streq(kind, "FUEL") || mstr) { if (o.fueld.init) { fms_copy(src, FMS_ID, P_FUELD); save_request(); } }
  if (streq(kind, "INIT") || mstr) fms_copy(src, FMS_ID, P_POSBIAS);
  dlog(1, "crossfill %s from FMS%d applied", kind, src);
}
static void xfr_finish(int from, const char *kind) {
  if (!o_up(fms_inst(from))) { flash("XFILL FAILED"); return; }
  apply_xfill(from, kind);
  if (streq(kind, "INIT") || streq(kind, "MSTR")) { PWR.accepted = true; CTX.init_xfl = true; }   // no ACCEPT step (user)
  CTX.xsel_has = false;
  if (streq(kind, "FPL")) goto_page("FPL"); else if (streq(kind, "FUEL")) goto_page("FUEL"); else goto_page("NAV");
  flash("XFILL COMPLETE");
}
static void fms_xfill_from(int n) {
  if (!CTX.xsel_has || n == FMS_ID) return;
  if (CTX.xsel_src == n) { CTX.xsel_src = 0; return; }
  if (!o_up(fms_inst(n))) { static Str<28> m; m.fmt("%s NOT AVAILABLE", fms_txt(n)); flash(m.c()); return; }
  CTX.xsel_src = n;
}
static void fms_xfill_go() {
  if (!CTX.xsel_has || !CTX.xsel_src) return;
  if (!o_up(fms_inst(CTX.xsel_src))) { static Str<28> m; m.fmt("%s NOT AVAILABLE", fms_txt(CTX.xsel_src)); flash(m.c()); return; }
  CTX.xfr_has = true; CTX.xfr_kind = CTX.xsel_kind.c(); CTX.xfr_t = 0; CTX.xfr_from = CTX.xsel_src;
  UI.dim_inset = false; UI.cur = ""; UI.buf = "";
  dlog(1, "crossfill %s from FMS%d started", CTX.xsel_kind.c(), CTX.xsel_src);
}
// per frame, in the context of each FMS
void fms_inst_tick(double dt) {
  if (!CTX.xfr_has) return;
  if (!PWR.on) { CTX.xfr_has = false; return; }
  CTX.xfr_t += dt;
  if (CTX.xfr_t >= XFR_T) { CTX.xfr_has = false; S8 k = CTX.xfr_kind.c(); xfr_finish(CTX.xfr_from, k.c()); }
}

// ---------------------------------------------------------------- SYNC mode (SCN 1002, manual 3-66 / 3-67)
static unsigned fnv(unsigned h, const void *p, unsigned n) { const unsigned char *b = (const unsigned char *)p; for (unsigned i = 0; i < n; i++) { h ^= b[i]; h *= 16777619u; } return h; }
static unsigned sync_sig() {
  unsigned h = 2166136261u;
  h = fnv(h, &FPL.n, sizeof FPL.n); h = fnv(h, FPL.items, sizeof(Item) * FPL.n);
  h = fnv(h, &FPL.orig, sizeof FPL.orig); h = fnv(h, &FPL.dest, sizeof FPL.dest); h = fnv(h, &FPL.dep, sizeof FPL.dep); h = fnv(h, &FPL.arr, sizeof FPL.arr);
  h = fnv(h, &LN.mode, sizeof LN.mode); h = fnv(h, &LN.to_it, sizeof LN.to_it); h = fnv(h, &LN.fr_it, sizeof LN.fr_it);
  h = fnv(h, &LN.offset, sizeof LN.offset); h = fnv(h, &LN.hdg_sel, sizeof LN.hdg_sel); h = fnv(h, &LN.has_pvor, 1); h = fnv(h, &LN.has_hold, 1);
  if (LN.has_hold) h = fnv(h, &LN.hold, sizeof LN.hold);
  if (LN.has_pvor) h = fnv(h, &LN.pvor, sizeof LN.pvor);
  h = fnv(h, &LN.appr, sizeof LN.appr);
  h = fnv(h, &VN.n_user, sizeof VN.n_user); h = fnv(h, VN.user, sizeof VN.user); h = fnv(h, &VN.vs_set, sizeof VN.vs_set); h = fnv(h, &VN.tgt_vs, sizeof VN.tgt_vs);
  h = fnv(h, &VN.vto, 1); h = fnv(h, &VN.mode, sizeof VN.mode); h = fnv(h, &VN.fpa, sizeof VN.fpa);
  h = fnv(h, &FUELD, sizeof FUELD); h = fnv(h, &XT.tcomp, sizeof XT.tcomp);
  return h;
}
bool fms_sync_init(const char *dir) {   // "FROM": other -> this, "TO": this -> other
  if (!fms_sync_cfg()) { flash("SYNC NOT CONFIGURED"); return false; }
  int me = FMS_ID, ot = fms_other_id();
  const Fms &o = fms_inst(ot);
  if (!(o.pwr.on && o.pwr.accepted)) { flash("FMS2 NOT INITIALIZED"); return false; }
  if (fms_inst(me).ln.appr == 2 || o.ln.appr == 2) { flash("APPROACH ACTIVE"); return false; }
  if (streq(dir, "FROM")) fms_copy(ot, me, SYNC_PARTS); else fms_copy(me, ot, SYNC_PARTS);
  PAIR.sync = true; PAIR.indep = false;
  dlog(1, "SYNC %s FMS%d established", dir, ot);
  return true;
}
void fms_select_indep() { PAIR.sync = false; PAIR.indep = true; dlog(1, "FMS independent mode selected"); }

// key press on FMS id: processed in its context; while synchronised, entries go to the other FMS
void fms_press(int id, const char *name) {
  FmsWith w(id);
  if (CTX.xfr_has) return;   // crossfill in progress: keys locked
  bool synced = FMS2_ON && SW_NEW() && PAIR.sync;
  unsigned s0 = synced ? sync_sig() : 0;
  press(name);
  if (synced && PAIR.sync && sync_sig() != s0) fms_copy(id, id == 1 ? 2 : 1, SYNC_PARTS);
}

// once per frame after both FMS frames
static bool last_acc[2] = {false, false};
void fms_pair_tick(double) {
  if (!FMS2_ON) return;
  Fms &t1 = g_fms[0], &t2 = g_fms[1];
  for (int i = 0; i < 2; i++) {
    const Fms &t = g_fms[i];
    bool a = t.pwr.on && t.pwr.accepted;
    if (a && !last_acc[i]) { PAIR.seq++; PAIR.acc[i + 1] = PAIR.seq; }
    last_acc[i] = a;
  }
  if (!fms_sync_cfg()) { PAIR.sync = false; return; }
  bool a1 = t1.pwr.on && t1.pwr.accepted && t1.pwr.boot_t >= 3;
  bool a2 = t2.pwr.on && t2.pwr.accepted && t2.pwr.boot_t >= 3;
  if (PAIR.sync && !(a1 && a2)) { PAIR.sync = false; dlog(1, "SYNC lost (FMS off / not initialized)"); }
  if (!PAIR.sync && !PAIR.indep && a1 && a2 && !(t1.ln.appr == 2 || t2.ln.appr == 2)) {
    // power-up synchronisation: the FMS initialized second takes the state of the first one (manual 3-67)
    int from = PAIR.acc[1] <= PAIR.acc[2] ? 1 : 2;
    fms_copy(from, from == 1 ? 2 : 1, SYNC_PARTS);
    PAIR.sync = true;
    dlog(1, "SYNC: FMS%d synchronised to FMS%d", from == 1 ? 2 : 1, from);
  }
}

// software version change: the other FMS restarts with the same SCN
static S8 sw_seen[2];
void fms_sw_check(bool had_load) {
  const char *v = sw_ver();
  S8 &s = sw_seen[FMS_ID - 1];
  if (s.empty()) { s = v; return; }
  if (s == v) return;
  s = v;
  if (had_load) return;
  PWR.swl = false;
  sw_reset_all();
  if (PWR.on) PWR.boot_t = -FMC_BUS_DELAY;
  dlog(1, "FMS%d restarted for S/W %s", FMS_ID, v);
}
// a page of the other set may be gone after a version change
void fms_page_check() { if (!page_find(UI.page.c())) { UI.page = "INIT"; UI.sub = 1; UI.cur = ""; } }

// the datalink is one unit shared by both FMSs: alerts go to both CDUs
void dl_msg_all(const char *text, int lvl) {
  msg_add(text, lvl);
  if (FMS2_ON) { FmsWith w(FMS_ID == 1 ? 2 : 1); msg_add(text, lvl); }
}

// ---------------------------------------------------------------- FMS2 persistence (work/uns1_save2.bin)
unsigned save_layout_sig();   // uns_fpl.cpp
static char s2buf[1 << 19];
static int s2len = 0;
static void put2(const char *tag, const void *p, unsigned n) {
  int l = std::snprintf(s2buf + s2len, sizeof s2buf - s2len, "%s %u ", tag, n);
  if (l <= 0) return;
  s2len += l;
  const unsigned char *b = (const unsigned char *)p;
  static const char *HX = "0123456789abcdef";
  for (unsigned i = 0; i < n && s2len < (int)sizeof s2buf - 3; i++) { s2buf[s2len++] = HX[b[i] >> 4]; s2buf[s2len++] = HX[b[i] & 15]; }
  if (s2len < (int)sizeof s2buf - 1) s2buf[s2len++] = '\n';
}
void fms2_save_now() {
  if (!FMS2_ON) return;
  const Fms &t = g_fms[1];
  s2len = std::snprintf(s2buf, sizeof s2buf, "UNS1SAVE %u\n", save_layout_sig());
  put2("FUELD", &t.fueld, sizeof t.fueld);
  put2("FPLN", &t.fpl.n, sizeof t.fpl.n);
  put2("FPLI", t.fpl.items, sizeof(Item) * t.fpl.n);
  put2("ORIG", &t.fpl.orig, sizeof t.fpl.orig); put2("HORIG", &t.fpl.has_orig, 1);
  put2("DEST", &t.fpl.dest, sizeof t.fpl.dest); put2("HDEST", &t.fpl.has_dest, 1);
  put2("DEP", &t.fpl.dep, sizeof t.fpl.dep); put2("ARR", &t.fpl.arr, sizeof t.fpl.arr);
  put2("CRZ", &t.fpl.crz, sizeof t.fpl.crz); put2("FLTID", &t.fpl.flt_id, sizeof t.fpl.flt_id);
  write_file("work/uns1_save2.bin", s2buf, (unsigned)s2len);
}
static int l2_n = 0;
static bool load2_sink(const char *tag, const unsigned char *b, unsigned n) {
  Fms &t = g_fms[1];
  auto cp = [&](void *dst, unsigned sz) { if (n == sz) std::memcpy(dst, b, sz); };
  if (!std::strcmp(tag, "FUELD")) cp(&t.fueld, sizeof t.fueld);
  else if (!std::strcmp(tag, "FPLN")) { int v = 0; if (n == sizeof v) std::memcpy(&v, b, n); l2_n = v < 0 ? 0 : (v > MAXI ? MAXI : v); }
  else if (!std::strcmp(tag, "FPLI")) {
    if (n == sizeof(Item) * (unsigned)l2_n) {
      std::memcpy(t.fpl.items, b, n); t.fpl.n = l2_n;
      int mx = 0; for (int k = 0; k < t.fpl.n; k++) if (t.fpl.items[k].uid > mx) mx = t.fpl.items[k].uid;
      while (new_uid() < mx) {}
    }
  }
  else if (!std::strcmp(tag, "ORIG")) cp(&t.fpl.orig, sizeof t.fpl.orig);
  else if (!std::strcmp(tag, "HORIG")) cp(&t.fpl.has_orig, 1);
  else if (!std::strcmp(tag, "DEST")) cp(&t.fpl.dest, sizeof t.fpl.dest);
  else if (!std::strcmp(tag, "HDEST")) cp(&t.fpl.has_dest, 1);
  else if (!std::strcmp(tag, "DEP")) cp(&t.fpl.dep, sizeof t.fpl.dep);
  else if (!std::strcmp(tag, "ARR")) cp(&t.fpl.arr, sizeof t.fpl.arr);
  else if (!std::strcmp(tag, "CRZ")) cp(&t.fpl.crz, sizeof t.fpl.crz);
  else if (!std::strcmp(tag, "FLTID")) cp(&t.fpl.flt_id, sizeof t.fpl.flt_id);
  return true;
}
static void load2_done(const char *, const char *data, unsigned len, void *) {
  if (!data) return;
  FmsWith w(2);
  if (!load_sections(data, len, load2_sink)) { dlog(0, "FMS2 saved state unreadable, ignored"); return; }
  for (int k = FPL.n; k >= 1; k--) if (IT(k).t == IT_HOLD) fpl_remove(k);
  FPL.ver++;
  dlog(1, "FMS2 restored: %d flight plan items", FPL.n);
}
static bool s2_loaded = false;
static unsigned s2_key = 0;
static double s2_pending = 0;
// per frame (FMS1 context): load once the navigation data base index is ready, save 2 s after a change
void fms2_save_tick(double dt) {
  if (!FMS2_ON) return;
  const Fms &t = g_fms[1];
  if (!s2_loaded) {
    if (navdb::idx_ready()) { s2_loaded = true; read_file("work/uns1_save2.bin", load2_done, nullptr); }
    return;
  }
  unsigned h = 2166136261u;
  h = fnv(h, &t.fpl.ver, sizeof t.fpl.ver); h = fnv(h, &t.fueld.bow, sizeof t.fueld.bow); h = fnv(h, &t.fueld.pax, sizeof t.fueld.pax);
  h = fnv(h, &t.fueld.cargo, sizeof t.fueld.cargo); h = fnv(h, &t.fueld.alt_f, sizeof t.fueld.alt_f); h = fnv(h, &t.fueld.hold_f, sizeof t.fueld.hold_f);
  h = fnv(h, &t.fueld.extra, sizeof t.fueld.extra);
  if (h != s2_key) { if (s2_key) s2_pending = 2; s2_key = h; }
  if (s2_pending > 0) { s2_pending -= dt; if (s2_pending <= 0) fms2_save_now(); }
}

// ---------------------------------------------------------------- pages
// SCN 1000.3 empty flight plan page: XFILL (UNS-1K manual 2-22)
static const Page *g_fpl_base = nullptr;
static Page g_fpl_x;
static void fplx_build(View &v, int sub) { g_fpl_base->build(v, sub); if (!SW_NEW() && FPL.n == 0 && xfill_avail("FPL")) PR(v, 11, "XFILL"); }
static void fplx_lsk(char s, int r, int sub) {
  if (!SW_NEW() && FPL.n == 0 && s == 'R' && r == 5 && xfill_avail("FPL")) { fms_xfill("FPL"); return; }
  g_fpl_base->lsk(s, r, sub);
}
// X FILL page: SOURCE FMS1 / FMS2 on R1 / R2 (own FMS grey), selected inverse; X-FILL [5L]; RETURN [5R]
static const int LSKROW[6] = {0, 3, 5, 7, 9, 11};
static const char *xdesc(const char *k) {
  if (streq(k, "MSTR")) return "INIT+FPL+FUEL"; if (streq(k, "INIT")) return "INITIALIZATION";
  if (streq(k, "FPL")) return "FLIGHT PLAN"; if (streq(k, "FUEL")) return "FUEL"; return k;
}
static void xfill_build(View &v, int) {
  const char *kind = CTX.xsel_has ? CTX.xsel_kind.c() : "MSTR";
  int src = CTX.xsel_has ? CTX.xsel_src : 0;
  v.title = "X FILL"; v.nopage = true;
  LBR(v, 2, "SOURCE");
  for (int n = 1; n <= 2; n++) {
    int r = LSKROW[n];
    if (n == FMS_ID) TR(v, r, fms_txt(n), C_GR);
    else if (src == n) PRI(v, r, fms_txt(n));
    else PR(v, r, fms_txt(n));
  }
  LB(v, 2, 1, "DATA"); T(v, 3, 1, xdesc(kind), C_G);
  LB(v, 8, 1, F("TO %s", fms_txt(FMS_ID)));
  if (src) PL(v, 11, "X-FILL"); else LB(v, 10, 1, "SELECT SOURCE");
  PR(v, 11, "RETURN");
}
static void xfill_lsk(char s, int r, int) {
  if (s == 'R' && (r == 1 || r == 2)) fms_xfill_from(r);
  else if (s == 'L' && r == 5 && CTX.xsel_has && CTX.xsel_src) fms_xfill_go();
  else if (s == 'R' && r == 5) { CTX.xsel_has = false; go_back(); }
}
static const Page P_XFILL = {"XFILL", nullptr, xfill_build, xfill_lsk, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr};
void fms2_register() {
  if (const Page *p = page_find_base("FPL")) {
    if (p->build && p->lsk) { g_fpl_base = p; g_fpl_x = *p; g_fpl_x.build = fplx_build; g_fpl_x.lsk = fplx_lsk; pages_register(&g_fpl_x); }
  }
  pages_register(&P_XFILL);
}

}  // namespace uns
}  // namespace avx
}  // namespace t154
