// Tu-154M native, AVX: port of the non-click logic of xp154 main_panel/uns1/uns_mfd.lua (MFD-640).
// Split with CLICKS (cmd_avionics.cpp owns MfdState): keys, key animation, power / self test / boot, menu, D_mfd_power and
// D_mfd_wx_inst = 0 when off are CLICKS. Here: the WX instrument + radar range follow, the navaid map database (1 deg
// grid over navdb), visible navaids, the terrain probe sweep and EGPWS buckets, the PLAN page stepping (MFD.plan_k), the
// route geometry (route_legs_cached) and the data fields - published to GFX as avx::mfd_screen() (avx_screens.h).
// N/A in MSFS: the TerrainRadar plugin (TRP: prediction / aural / elevation band / auto TERR) - TRP.found stays false.
// Deviation (status/AVX.md): route_legs draws normal fly-by arcs, the LNAV turn at the FROM fix and RF arcs exactly as
// xp154; the LNAV simulations (big turns, CF intercepts, overfly rejoin, heading-leg turns: lnav_sim / overfly_path /
// hdg_leg_path) are drawn as straight lines to the fix.
#include "uns_pg.h"
#include "avx_screens.h"
#include "../clicks/clicks_state.h"
#include "../../core/sc_hooks.h"

namespace t154 {
namespace avx {

static MfdScreen S;
const MfdScreen &mfd_screen() { return S; }

namespace uns {

static const int MW = 768;
static const int MFD_RANGES[7] = {5, 10, 20, 40, 80, 160, 320};
struct Geo { double x, y, r; };
static const Geo GEO_ARC{384, 162.3, 369.6}, GEO_ROSE{384, 274, 230}, GEO_I_ARC{384, 88, 354}, GEO_I_ROSE{384, 238, 196};

static const SimRef s_xpwx{"sim/cockpit2/EFIS/EFIS_weather_mode", -1}, s_xprng{"sim/cockpit/switches/EFIS_map_range_selector", -1};
static const SimRef s_elev{"sim/flightmodel/position/elevation", -1}, s_vvi{"sim/flightmodel/position/vh_ind_fpm", -1};
static const SimRef s_oat{"sim/weather/temperature_ambient_c", -1}, s_palt{"sim/flightmodel2/position/pressure_altitude", -1};

static int g_plan_k = 0;   // MFD.plan_k (1-based FPL index, 0 = nil)
static struct PlanBlob { PlanBlob() { schook::blob_add("mfd_plan_k", &g_plan_k, (int)sizeof g_plan_k); } } g_plan_blob;

int mfd_src_id() { return clicks::mfd_state().src == 2 ? 2 : 1; }
bool mfd_fms_ok() { return PWR.on && POS.valid && !PWR.swl; }

// ---------------------------------------------------------------- azimuthal equidistant projection (aeqd)
struct Aeqd { double lat0 = 1e9, lon0 = 1e9, s0 = 0, c0 = 1; };
static void aeqd_set(Aeqd &P, double lat0, double lon0) { P.lat0 = lat0; P.lon0 = lon0; P.s0 = std::sin(lat0 * D2R); P.c0 = std::cos(lat0 * D2R); }
static void aeqd_ll(const Aeqd &P, double x, double y, double *la, double *lo) {
  double cang = std::sqrt(x * x + y * y) / R_NM;
  if (cang < 1e-12) { *la = P.lat0; *lo = P.lon0; return; }
  double sc = std::sin(cang), cc = std::cos(cang), xn = x / R_NM, yn = y / R_NM;
  double s = clamp(cc * P.s0 + yn * sc * P.c0 / cang, -1, 1);
  *lo = norm180(P.lon0 + std::atan2(xn * sc, cang * P.c0 * cc - yn * P.s0 * sc) * R2D);
  *la = std::asin(s) * R2D;
}

// ---------------------------------------------------------------- PLAN page stepping (step_plan)
static void step_plan(int d) {
  int w[MAXI], n = 0;
  for (int k = 1; k <= FPL.n; k++) if (IT(k).t == IT_WPT) w[n++] = k;
  if (!n) { g_plan_k = 0; return; }
  int pos = 1;
  for (int i = 0; i < n; i++) if (w[i] == g_plan_k) pos = i + 1;
  if (!g_plan_k) { pos = 1; int ti = to_index(); for (int i = 0; i < n; i++) if (w[i] == ti) pos = i + 1; d = 0; }
  pos = (int)clamp(pos + d, 1, n);
  g_plan_k = w[pos - 1];
}
static void hook_step_plan(int d) { FmsWith w(mfd_src_id()); step_plan(d); }
static void hook_plan_reset() { g_plan_k = 0; }
static bool hook_fms_dual() { return fms_dual(); }

// ---------------------------------------------------------------- navaid map database (nm_loader: 1 deg grid)
static const int NCELL = 180 * 360, NM_MAX = 160000;
static int nm_start[NCELL + 1];        // counting sort: entries of cell c are nm_ent[nm_start[c] .. nm_start[c+1])
static int nm_ent[NM_MAX];
static int nm_state = 0, nm_t = 0, nm_ref = 0, nm_last = 0, nm_n = 0;   // state 0 wait, 1 count, 2 fill, 3 ready
static const int NM_TYPES[3] = {navdb::T_AIRPORT, navdb::T_VOR, navdb::T_NDB};
static int cell_of(double la, double lo) {
  int a = (int)std::floor(la) + 90, b = (int)std::floor(norm180(lo)) + 180;
  if (a < 0) a = 0; if (a > 179) a = 179; if (b < 0) b = 0; if (b > 359) b = 359;
  return a * 360 + b;
}
static bool nm_type_begin() {
  while (nm_t < 3) {
    int f = navdb::first_of_type(NM_TYPES[nm_t]), l = navdb::last_of_type(NM_TYPES[nm_t]);
    if (f >= 0 && l >= f) { nm_ref = f; nm_last = l; return true; }
    nm_t++;
  }
  return false;
}
static void nm_loader() {
  if (nm_state == 3) return;
  if (nm_state == 0) {
    if (!navdb::xplm_ready()) return;
    std::memset(nm_start, 0, sizeof nm_start);
    nm_state = 1; nm_t = 0; nm_n = 0;
    if (!nm_type_begin()) { nm_state = 3; return; }
  }
  for (int budget = 6000; budget > 0; budget--) {
    const navdb::Rec *r = navdb::rec(nm_ref);
    if (r && r->id[0] && r->type == NM_TYPES[nm_t]) {
      int c = cell_of(r->lat, r->lon);
      if (nm_state == 1) { if (nm_n < NM_MAX) { nm_start[c + 1]++; nm_n++; } }
      else if (nm_n < NM_MAX) { nm_ent[nm_start[c]++] = nm_ref; nm_n++; }
    }
    if (nm_ref >= nm_last) {
      nm_t++;
      if (!nm_type_begin()) {
        if (nm_state == 1) {   // prefix sums, then the fill pass (nm_start[c] advances to the cell's end)
          for (int c = 0; c < NCELL; c++) nm_start[c + 1] += nm_start[c];
          nm_state = 2; nm_t = 0; nm_n = 0;
          // fill uses nm_start[c] as cursor: keep the start of every cell in nm_ent order by shifting afterwards
          if (!nm_type_begin()) { nm_state = 3; return; }
        } else {
          // cursors now sit at each cell's end = the next cell's start: shift back by one cell
          for (int c = NCELL; c > 0; c--) nm_start[c] = nm_start[c - 1];
          nm_start[0] = 0;
          nm_state = 3;
          dlog(1, "MFD map database ready: %d airports / VOR / NDB", nm_n);
          return;
        }
      }
      continue;
    }
    nm_ref++;
  }
}

static MfdNavaid *nm_list(int kind, int **cnt, int *mx) {
  if (kind == 0) { *cnt = &S.n_apt; *mx = 45; return S.apt; }
  if (kind == 1) { *cnt = &S.n_vor; *mx = 40; return S.vor; }
  *cnt = &S.n_ndb; *mx = 40; return S.ndb;
}
static bool apt_id4(const char *s) {
  for (int i = 0; i < 4; i++) if (!((s[i] >= 'A' && s[i] <= 'Z') || (s[i] >= 'a' && s[i] <= 'z'))) return false;
  return s[4] == 0;
}
// visible navaids around the aircraft (sorted insertion keeps the nearest max)
static void nm_refresh(int rng) {
  S.n_apt = S.n_vor = S.n_ndb = 0;
  double rad = rng * 1.45, dla = rad / 60, dlo = rad / (60 * std::fmax(0.15, std::cos(POS.lat * D2R)));
  for (int la = (int)std::floor(POS.lat - dla); la <= (int)std::floor(POS.lat + dla); la++) {
    if (la < -90 || la > 89) continue;
    for (int lo = (int)std::floor(POS.lon - dlo); lo <= (int)std::floor(POS.lon + dlo); lo++) {
      int c = (la + 90) * 360 + ((int)norm180(lo) + 180) % 360;
      for (int e = nm_start[c]; e < nm_start[c + 1]; e++) {
        const navdb::Rec *r = navdb::rec(nm_ent[e]);
        if (!r) continue;
        double x, y; to_xy(POS.lat, POS.lon, r->lat, r->lon, &x, &y);
        double d = std::sqrt(x * x + y * y);
        int kind = r->type == navdb::T_AIRPORT ? 0 : (r->type == navdb::T_VOR ? 1 : 2);
        if (d > rad || (kind == 0 && rng > 40 && !apt_id4(r->id))) continue;
        int *cnt, mx; MfdNavaid *L = nm_list(kind, &cnt, &mx);
        int n = *cnt;
        if (n == mx && d >= L[n - 1].d) continue;
        int i = n < mx ? n : mx - 1;
        while (i > 0 && L[i - 1].d > d) { L[i] = L[i - 1]; i--; }
        std::snprintf(L[i].id, sizeof L[i].id, "%s", r->id);
        L[i].lat = r->lat; L[i].lon = r->lon; L[i].d = d; L[i].freq = r->freq;
        if (n < mx) (*cnt)++;
      }
    }
  }
  S.nav_serial++;
}

// ---------------------------------------------------------------- terrain (EGPWS style, 16 px cells)
static const int TNX = MFD_TNX, TNY = MFD_TNY, TCELL = MFD_TC, PER_FRAME = 110;
static const double TERR_SWEEP_S = 3.0, TERR_RING = 48, TERR_X0 = 106, TERR_Y0 = 67, TERR_RX = MW - 106;
static float tr_e[TNX * TNY];   // ft MSL, NaN = none
static int tr_i = 0; static double tr_acc = 0; static Aeqd tr_P;
static double rwy_elev = NIL;

static void terr_update(const Geo &g, int rng, double hdg_t, double dt) {
  tr_acc += (TNX * TNY) * std::fmax(0, dt) / TERR_SWEEP_S;
  int n = (int)std::floor(tr_acc);
  tr_acc -= n;
  if (n > PER_FRAME) { n = PER_FRAME; tr_acc = 0; }
  if (tr_P.lat0 != POS.lat || tr_P.lon0 != POS.lon) aeqd_set(tr_P, POS.lat, POS.lon);
  double h = hdg_t * D2R, ch = std::cos(h), sh = std::sin(h), ppn = g.r / rng;
  for (int q = 0; q < n; q++) {
    tr_i = tr_i % (TNX * TNY) + 1;
    int i = tr_i;
    double cx = ((i - 1) % TNX) * TCELL + TCELL / 2.0, cy = ((i - 1) / TNX) * TCELL + TCELL / 2.0;
    double ddx = cx - g.x, ddy = cy - g.y, rr = g.r - TERR_RING + TCELL;
    if (ddx * ddx + ddy * ddy <= rr * rr && cx >= TERR_X0 - TCELL && cx <= TERR_RX + TCELL && cy >= TERR_Y0 - TCELL) {
      double dx = ddx / ppn, dy = ddy / ppn;
      double x = dx * ch + dy * sh, y = -dx * sh + dy * ch, la, lo, m;
      aeqd_ll(tr_P, x, y, &la, &lo);
      tr_e[i - 1] = terrain_msl(la, lo, &m) ? (float)(m * 3.28084) : NAN;
    } else tr_e[i - 1] = NAN;
  }
}
static int bucket(double acf, double terr) {   // wet: no MSFS flag (never water)
  double hgt = terr - acf;
  if (hgt < -2000) { if (hgt > -5000 || terr < 1000) return 0; return terr < (acf - 5000) / 2 ? 1 : 2; }
  if (hgt < -1000) return 1; if (hgt < -500) return 2; if (hgt < 1000) return 3; if (hgt < 2000) return 4;
  return 5;
}
static void terr_cells(bool on) {
  S.terr_valid = on;
  double hi = NIL, lo = NIL, acf = s_elev.get() * 3.28084;
  for (int i = 0; i < TNX * TNY; i++) {
    double e = tr_e[i]; int bk = 0;
    if (on && e == e) {
      if (isnil(hi) || e > hi) hi = e;
      if (isnil(lo) || e < lo) lo = e;
      bk = bucket(acf, e);
      if (bk > 0 && has(rwy_elev) && std::fabs(e - rwy_elev) < 400) bk = 0;
    }
    S.terr[i] = (uint8_t)bk;
  }
  S.terr_hi_ft = hi; S.terr_lo_ft = lo;
}

// ---------------------------------------------------------------- route geometry (route_legs, simplified: see header)
static const double MAP_BANK = 22;
static int next_wpt_k(int k) {
  for (int j = k + 1; j <= FPL.n; j++) { const Item &n = IT(j); if (n.t == IT_WPT) return j; if (n.t != IT_HOLD) return 0; }
  return 0;
}
static double pred_gs(int k, const Item &it, int ti) {
  double gs = std::fmax(POS.gs, 150);
  if (ti && k == ti && POS.valid && gc_dist(POS.lat, POS.lon, it.w.lat, it.w.lon) < 5) return gs;
  double cap = NIL;
  if (it.proc == "APP" || it.proc == "MAP" || it.proc == "RWYARR") cap = 190;
  else if (it.proc == "STAR" || it.proc == "SID") cap = 250;
  double a = has(it.alt.a2) ? it.alt.a2 : it.alt.a1;
  if (it.alt.has() && has(a) && a <= 10000) cap = std::fmin(nz(cap, 250), 250);
  if (has(cap)) return std::fmax(std::fmin(gs, cap), 150);
  return gs;
}
static double lp[2 * 1200]; static int lpn;   // current leg points
static double cp[2 * 400]; static int cpn;    // carry (exit path of the previous turn)
static void ladd(double la, double lo) { if (lpn < 1200) { lp[2 * lpn] = la; lp[2 * lpn + 1] = lo; lpn++; } }
static void cadd(double la, double lo) { if (cpn < 400) { cp[2 * cpn] = la; cp[2 * cpn + 1] = lo; cpn++; } }
static void leg_push(int k) {
  if (S.n_legs >= MFD_MAX_LEGS || S.n_pts + lpn > MFD_MAX_PTS) return;
  MfdLeg &L = S.legs[S.n_legs++]; L.k = k; L.p0 = S.n_pts; L.n = lpn;
  std::memcpy(&S.pts[2 * S.n_pts], lp, sizeof(double) * 2 * lpn); S.n_pts += lpn;
}
static bool is_rwy_id(const char *id) { return id[0] == 'R' && id[1] == 'W' && id[2] >= '0' && id[2] <= '9'; }

static void route_legs() {
  const clicks::MfdState &M = clicks::mfd_state();
  S.n_legs = 0; S.n_pts = 0; S.has_to_entry = false;
  cpn = 0;
  int prev_k = 0; double prev_exit = 0;
  int ti = to_index(), fr_k = LN.fr_it ? fpl_index(LN.fr_it) : 0;
  for (int k = 1; k <= FPL.n; k++) {
    Item &it = IT(k);
    if (it.t == IT_HOLD) continue;
    if (it.t != IT_WPT || (it.proc == "ORIG" && it.w.kind != "RWY")) { cpn = 0; prev_k = 0; prev_exit = 0; continue; }
    const Wpt &B = it.w;
    lpn = 0;
    if (prev_k) {
      const Wpt &A = IT(prev_k).w;
      if (cpn) for (int i = 0; i < cpn; i++) ladd(cp[2 * i], cp[2 * i + 1]); else ladd(A.lat, A.lon);
      if (it.arc.has && M.curves) {   // RF leg
        const Wpt &c0 = it.arc.c;
        double r = it.arc.r > 0 ? it.arc.r : gc_dist(c0.lat, c0.lon, B.lat, B.lon);
        int dir = it.arc.dir == 'L' ? -1 : 1;
        double b0 = gc_brg(c0.lat, c0.lon, A.lat, A.lon), b1 = gc_brg(c0.lat, c0.lon, B.lat, B.lon);
        double sweep = dir > 0 ? norm360(b1 - b0) : norm360(b0 - b1);
        int n = (int)std::fmax(4, std::floor(sweep / 4));
        for (int i = 1; i <= n; i++) { double la, lo; gc_dest(c0.lat, c0.lon, norm360(b0 + dir * sweep * i / n), r, &la, &lo); ladd(la, lo); }
      }
    }
    cpn = 0;
    int nk = next_wpt_k(k);
    double entry_la = B.lat, entry_lo = B.lon, exit = 0;
    bool is_rwy = it.proc == "RWYDEP" || it.proc == "ORIG" || is_rwy_id(B.id.c());
    bool to_dest = nk && IT(nk).proc == "DEST";
    bool dto_in = k == ti && LN.has_fr_pt && LN.to_it == it.uid;
    bool behind = fr_k && (k < fr_k || (k == fr_k && !LN.has_turn && !LN.dto_dir && !LN.ovfly_dct));
    double ncf = nk ? cf_true(&IT(nk)) : NIL;
    if (behind) {
    } else if (M.curves && fr_k && k == fr_k && LN.has_turn && nk) {
      const Turn &T = LN.turn;
      int n = (int)std::fmax(3, std::floor(T.sweep / 6));
      for (int i = 0; i <= n; i++) { double la, lo; gc_dest(T.c.lat, T.c.lon, norm360(T.b1 + T.d * T.sweep * i / n), T.r, &la, &lo); cadd(la, lo); }
      entry_la = cp[0]; entry_lo = cp[1];
      exit = LN.in_lead;
    } else if (M.curves && (prev_k || dto_in) && nk && !it.hold.has && !it.has_cond && !it.arc.has && !IT(nk).arc.has && !is_rwy && !to_dest) {
      double Ala = dto_in ? LN.fr_pt.lat : IT(prev_k).w.lat, Alo = dto_in ? LN.fr_pt.lon : IT(prev_k).w.lon;
      const Wpt &Cw = IT(nk).w;
      double cft = cf_true(&it);
      double cin = (!dto_in && has(cft)) ? cft : norm360(gc_brg(B.lat, B.lon, Ala, Alo) + 180);
      double cout = has(ncf) ? ncf : gc_brg(B.lat, B.lon, Cw.lat, Cw.lon);
      double d = turn_delta(cin, cout, &IT(nk));
      int dir = d > 0 ? 1 : -1;
      double len_in = gc_dist(Ala, Alo, B.lat, B.lon), len_out = gc_dist(B.lat, B.lon, Cw.lat, Cw.lon);
      double gs = pred_gs(k, it, ti);
      if (std::fabs(d) > 1 && !it.ovfly) {
        double lead, r, Ru; bool big;
        flyby_geom_wind(std::fabs(d), cin, cout, gs, MAP_BANK, len_in - (dto_in ? 0 : prev_exit), len_out, &lead, &r, &big, &Ru);
        if (!big) {
          double t1la, t1lo, cla, clo; gc_dest(B.lat, B.lon, norm360(cin + 180), lead, &t1la, &t1lo);
          gc_dest(t1la, t1lo, norm360(cin + dir * 90), r, &cla, &clo);
          double b0 = norm360(cin - dir * 90);
          int n = (int)std::fmax(3, std::floor(std::fabs(d) / 6));
          for (int i = 0; i <= n; i++) { double la, lo; gc_dest(cla, clo, norm360(b0 + dir * std::fabs(d) * i / n), r, &la, &lo); cadd(la, lo); }
          exit = lead; entry_la = t1la; entry_lo = t1lo;
        }
      }
    }
    if (has(ncf) && !cpn) { Wpt Sw = leg_start(&IT(nk), B); cadd(Sw.lat, Sw.lon); }
    prev_exit = exit;
    if (k == ti) { S.has_to_entry = true; S.to_entry[0] = entry_la; S.to_entry[1] = entry_lo; }
    if (prev_k) {
      const Wpt &A = IT(prev_k).w;
      double cft = cf_true(&it);
      double cin = has(cft) ? cft : norm360(gc_brg(B.lat, B.lon, A.lat, A.lon) + 180);
      double ux = std::sin(cin * D2R), uy = std::cos(cin * D2R), ex, ey;
      to_xy(B.lat, B.lon, entry_la, entry_lo, &ex, &ey);
      double lim = ex * ux + ey * uy;
      int m = lpn > 0 ? 1 : 0;
      for (int i = 1; i < lpn; i++) {
        double px, py; to_xy(B.lat, B.lon, lp[2 * i], lp[2 * i + 1], &px, &py);
        if (px * ux + py * uy < lim - 0.01) { lp[2 * m] = lp[2 * i]; lp[2 * m + 1] = lp[2 * i + 1]; m++; }
      }
      lpn = m;
      ladd(entry_la, entry_lo);
      leg_push(k);
    }
    prev_k = k;
  }
  S.route_serial++;
}
// route_legs_cached: at once on a change of its inputs, else every RL_MAX_AGE s
static struct { double t = -1; int ver = -1, ti = -1, fr = -1, to = -1, n = -1, fms = -1; bool hold = false, curves = false, frpt = false; } RL;
static void route_cached() {
  const clicks::MfdState &M = clicks::mfd_state();
  double now = os_clock();
  bool hold = LN.has_hold && LN.hold.active;
  bool same = RL.t >= 0 && now - RL.t < 1.0 && RL.ver == FPL.ver && RL.ti == to_index() && RL.fr == LN.fr_it && RL.to == LN.to_it &&
              RL.frpt == LN.has_fr_pt && RL.hold == hold && RL.curves == M.curves && RL.fms == FMS_ID && RL.n == FPL.n;
  if (same) return;
  route_legs();
  RL.t = now; RL.ver = FPL.ver; RL.ti = to_index(); RL.fr = LN.fr_it; RL.to = LN.to_it; RL.frpt = LN.has_fr_pt;
  RL.hold = hold; RL.curves = M.curves; RL.fms = FMS_ID; RL.n = FPL.n;
}

// ---------------------------------------------------------------- data fields (DF)
static const char *DF_ORDER[24] = {"UTC", "ETA", "ETE", "SAT", "OAT", "TAT", "ISA", "TGT", "VSR", "TODV", "TOD", "VDEV",
                                   "VS", "GS", "TAS", "MACH", "WIND", "DTK", "TRK", "XTK", "BRG", "DIS", "FOB", "OFF"};
static double isa_dev() {
  double pa = s_palt.get(); if (!(pa == pa)) pa = POS.alt;
  double isa = pa < 36089 ? (15 - 1.98 * pa / 1000) : -56.5;
  return POS.sat - isa;
}
static void df_z(char *o, int n, double sec) {
  if (isnil(sec)) { std::snprintf(o, n, "--:--"); return; }
  sec = lua_mod(sec, 86400); std::snprintf(o, n, "%02d:%02d", (int)std::floor(sec / 3600), (int)std::floor(sec / 60) % 60);
}
static void df_hm(char *o, int n, double min) {
  if (isnil(min) || min < 0) { std::snprintf(o, n, "-+--"); return; }
  int m = (int)std::floor(min + 0.5); std::snprintf(o, n, "%d+%02d", m / 60, m % 60);
}
static void df_t(char *o, int n, double v) { if (isnil(v)) std::snprintf(o, n, "---"); else std::snprintf(o, n, "%d", (int)std::floor(v + 0.5)); }
static void df_vs(char *o, int n, double v) { if (isnil(v)) std::snprintf(o, n, "-----"); else std::snprintf(o, n, "%+d", (int)(std::floor(v / 10 + 0.5) * 10)); }
static void df_tod(MfdScreen::Df &f) {
  if (VN.tod > 0) {
    if (VN.tod >= 10) std::snprintf(f.val, sizeof f.val, "%d", (int)std::floor(VN.tod + 0.5)); else std::snprintf(f.val, sizeof f.val, "%.1f", VN.tod);
    std::snprintf(f.unit, sizeof f.unit, "NM"); df_hm(f.extra, sizeof f.extra, VN.tod / std::fmax(POS.gs, 60) * 60);
  } else std::snprintf(f.val, sizeof f.val, "---");
}
static void df_vdev(MfdScreen::Df &f) { if (VN.mode == "DESCENT") df_vs(f.val, sizeof f.val, VN.vdev); else std::snprintf(f.val, sizeof f.val, "-----"); }
static void df_fill(MfdScreen::Df &f, int idx) {
  f.lab[0] = f.val[0] = f.unit[0] = f.extra[0] = 0;
  if (idx < 0 || idx > 23) idx = 23;
  const char *id = DF_ORDER[idx];
  std::snprintf(f.lab, sizeof f.lab, "%s", id);
  char *v = f.val; int n = sizeof f.val;
  if (!std::strcmp(id, "UTC")) df_z(v, n, POS.zulu);
  else if (!std::strcmp(id, "ETA")) df_z(v, n, PERF.eta_dest);
  else if (!std::strcmp(id, "ETE")) df_hm(v, n, PERF.ete_dest);
  else if (!std::strcmp(id, "SAT")) df_t(v, n, POS.sat);
  else if (!std::strcmp(id, "OAT")) { double o = s_oat.get(); df_t(v, n, o == o ? o : POS.sat); }
  else if (!std::strcmp(id, "TAT")) df_t(v, n, (POS.sat + 273.15) * (1 + 0.2 * POS.mach * POS.mach) - 273.15);
  else if (!std::strcmp(id, "ISA")) std::snprintf(v, n, "%+d", (int)std::floor(isa_dev() + 0.5));
  else if (!std::strcmp(id, "TGT")) { if (has(VN.tgt_alt)) std::snprintf(v, n, "@%s", fmt_alt(VN.tgt_alt, FPL.ta)); else std::snprintf(v, n, "------"); }
  else if (!std::strcmp(id, "VSR")) {
    bool act = VN.mode != "INACTIVE";
    double x = NIL;
    if (act) x = std::fabs(VN.vs_req) > 1 ? VN.vs_req : (has(VN.vs_set) ? VN.tgt_vs : NIL);
    df_vs(v, n, x);
  } else if (!std::strcmp(id, "TODV")) {
    if (VN.mode == "DESCENT") { std::snprintf(f.lab, sizeof f.lab, "VDEV"); df_vdev(f); } else { std::snprintf(f.lab, sizeof f.lab, "TOD"); df_tod(f); }
  } else if (!std::strcmp(id, "TOD")) df_tod(f);
  else if (!std::strcmp(id, "VDEV")) df_vdev(f);
  else if (!std::strcmp(id, "VS")) { std::snprintf(f.lab, sizeof f.lab, "V/S"); double x = s_vvi.get(); df_vs(v, n, x == x ? x : NIL); }
  else if (!std::strcmp(id, "GS")) { df_t(v, n, POS.gs); std::snprintf(f.unit, sizeof f.unit, "KT"); }
  else if (!std::strcmp(id, "TAS")) { df_t(v, n, POS.tas); std::snprintf(f.unit, sizeof f.unit, "KT"); }
  else if (!std::strcmp(id, "MACH")) std::snprintf(v, n, ".%03d", (int)std::floor(POS.mach * 1000 + 0.5) % 1000);
  else if (!std::strcmp(id, "WIND")) std::snprintf(v, n, "%03d/%d", (int)std::floor(norm360(POS.wind_dir - POS.magvar) + 0.5) % 360, (int)std::floor(POS.wind_spd + 0.5));
  else if (!std::strcmp(id, "DTK")) { if (LN.valid) std::snprintf(v, n, "%03d", (int)std::floor(LN.dtk + 0.5) % 360); else std::snprintf(v, n, "---"); }
  else if (!std::strcmp(id, "TRK")) std::snprintf(v, n, "%03d", (int)std::floor(POS.trk_mag + 0.5) % 360);
  else if (!std::strcmp(id, "XTK")) { double x = LN.xtk; std::snprintf(v, n, "%.1f%s", std::fabs(x), x > 0.05 ? "R" : (x < -0.05 ? "L" : "")); std::snprintf(f.unit, sizeof f.unit, "NM"); }
  else if (!std::strcmp(id, "BRG")) {
    if (LN.to_it) { const Wpt &t = itp(LN.to_it)->w; std::snprintf(v, n, "%03d", (int)std::floor(norm360(gc_brg(POS.lat, POS.lon, t.lat, t.lon) - POS.magvar) + 0.5) % 360); }
    else std::snprintf(v, n, "---");
  } else if (!std::strcmp(id, "DIS")) {
    double d = LN.dist_to;
    if (d >= 100) std::snprintf(v, n, "%d", (int)std::floor(d + 0.5)); else std::snprintf(v, n, "%.1f", d);
    std::snprintf(f.unit, sizeof f.unit, "NM");
  } else if (!std::strcmp(id, "FOB")) { std::snprintf(v, n, "%.1f", POS.fob / 1000); std::snprintf(f.unit, sizeof f.unit, "T"); }
  else f.lab[0] = 0;   // OFF
}
// MFD.df <-> SETTINGS.mfd_df (xp154 df_set: SETTINGS.mfd_df + save_request; SETTINGS is the "SETTINGS" section of
// work/uns1_save.bin). The saved file arrives asynchronously, so the direction comes from a last-synced copy: SETTINGS
// changed (file loaded) -> MFD slots; MFD slots changed (DATA FIELDS menu, CLICKS) -> SETTINGS + save. -1 = default.
static int last_set[8] = {-1, -1, -1, -1, -1, -1, -1, -1}, last_mfd[8];
static bool df_seeded = false;
static void df_sync() {
  clicks::MfdState &M = clicks::mfd_state();
  if (!df_seeded) { df_seeded = true; std::memcpy(last_mfd, M.df, sizeof last_mfd); }   // the defaults are no change
  if (std::memcmp(last_set, SETTINGS.mfd_df, sizeof last_set)) {        // settings loaded (or changed elsewhere)
    for (int i = 0; i < 8; i++) { int v = SETTINGS.mfd_df[i]; if (v >= 0 && v < 24) M.df[i] = v; }
    std::memcpy(last_set, SETTINGS.mfd_df, sizeof last_set); std::memcpy(last_mfd, M.df, sizeof last_mfd);
  } else if (std::memcmp(last_mfd, M.df, sizeof last_mfd)) {            // DATA FIELDS edited on the MFD
    std::memcpy(SETTINGS.mfd_df, M.df, sizeof last_mfd);
    std::memcpy(last_set, SETTINGS.mfd_df, sizeof last_set); std::memcpy(last_mfd, M.df, sizeof last_mfd);
    save_request();
  }
}

// ---------------------------------------------------------------- system entry points (uns1.cpp)
static double nm_vis_t = 99; static int nm_vis_key = -1;
static bool terr_was = false;

void mfd_init() {
  clicks::MfdState &M = clicks::mfd_state();
  M.step_plan = hook_step_plan; M.plan_reset = hook_plan_reset; M.fms_dual = hook_fms_dual;
  M.trp_found = false;   // TerrainRadar plugin: N/A
  for (int i = 0; i < TNX * TNY; i++) tr_e[i] = NAN;
  S.terr_hi_ft = S.terr_lo_ft = NIL; S.range_nm = 40;
}
void mfd_off() {
  S.fms_ok = false;
  if (terr_was) { terr_cells(false); terr_was = false; }
}
void mfd_update(double dt) {
  clicks::MfdState &M = clicks::mfd_state();
  nm_loader();
  if (!M.on) { mfd_off(); return; }
  bool booted = M.boot >= clicks::MFD_BOOT_END && M.boot_ack;
  S.fms_ok = mfd_fms_ok();
  // WX: the MFD range follows the radar range; the WX instrument shows on the MAP page
  bool wx = get(D_mfd_wx) == 1 && M.page == clicks::MFD_MAP && booted;
  if (wx) set(D_mfd_range, clamp(s_xprng.get() + 1, 1, 7 - 1));
  set(D_mfd_wx_inst, (wx && s_xpwx.get() >= 1 && M.test_t <= 0) ? (get(D_mfd_arc) == 1 ? 1 : 2) : 0);
  int ri = (int)clamp(get(D_mfd_range), 0, 6);
  int rng = MFD_RANGES[ri];
  S.range_nm = rng;
  // navaids
  nm_vis_t += dt;
  int key = rng * 2 + (M.page == clicks::MFD_PLAN ? 1 : 0);
  if (nm_state == 3 && POS.valid && (nm_vis_t > 2 || key != nm_vis_key)) { nm_vis_t = 0; nm_vis_key = key; nm_refresh(rng); }
  // terrain
  bool terr = get(D_mfd_terr) == 1 && M.page == clicks::MFD_MAP;
  if (terr && POS.valid) {
    bool arc = get(D_mfd_arc) == 1;
    bool inset = M.inset && M.page == clicks::MFD_MAP && get(D_mfd_wx) != 1;
    const Geo &g = inset ? (arc ? GEO_I_ARC : GEO_I_ROSE) : (arc ? GEO_ARC : GEO_ROSE);
    terr_update(g, rng, POS.hdg_mag + POS.magvar, dt);
    const Wpt *apt = nullptr;
    if (FPL.has_dest && gc_dist(POS.lat, POS.lon, FPL.dest.lat, FPL.dest.lon) < 15) apt = &FPL.dest;
    else if (FPL.has_orig) apt = &FPL.orig;
    rwy_elev = (apt && has(apt->elev) && gc_dist(POS.lat, POS.lon, apt->lat, apt->lon) < 15) ? apt->elev : NIL;
    terr_cells(true); terr_was = true;
  } else if (terr_was) { terr_cells(false); terr_was = false; }
  // plan page centre, route geometry, data fields
  S.plan_k = g_plan_k;
  if (POS.valid) route_cached();
  df_sync();
  S.isa_dev = isa_dev();
  for (int i = 0; i < 8; i++) df_fill(S.df[i], M.df[i]);
  dbg_set(30, get(D_mfd_wx_inst)); dbg_set(31, nm_n);
}

}  // namespace uns
}  // namespace avx
}  // namespace t154
