// Tu-154M native, AVX: UNS-1 uns_vnav.lua - advisory PATH VNAV (vertical waypoints, TGT V/S / FPA lock, TOD, VDEV, VTO,
// alerts) and fuel / performance (ETE / ETA / fuel at destination, endurance, per-engine flow fail, landing summary).
#include "uns.h"
#include "uns_ctx.h"

namespace t154 {
namespace avx {
namespace uns {

static double cons_top(const Cons &c) { if (!c.has()) return NIL; if (c.d == '+') return NIL; return c.a1; }
static double cons_any(const Cons &c) { if (!c.has()) return NIL; if (c.d == 'B') return c.a2; return c.a1; }

double dist_along_to(int k) {
  int ti = to_index();
  if (!ti || !k || k < ti) return NIL;
  double d = LN.dist_to;
  const Wpt *prev = &IT(ti).w;
  for (int i = ti + 1; i <= k; i++) {
    const Item &it = IT(i);
    if (it.t == IT_WPT) { d += gc_dist(prev->lat, prev->lon, it.w.lat, it.w.lon); prev = &it.w; }
  }
  return d;
}
double dist_to_dest() {
  int di = 0;
  for (int k = FPL.n; k >= 1; k--) if (IT(k).proc == "DEST") { di = k; break; }
  if (!di) return NIL;
  for (int k = 1; k <= FPL.n; k++) if (IT(k).map) { di = k; break; }
  return dist_along_to(di);
}

double vwpt_dist(const VEnt &e) {
  int k = fpl_index(e.it); if (!k) return NIL;
  double d = dist_along_to(k); if (isnil(d)) return NIL;
  return d + e.off;
}
int vnav_list(VEnt *l) {
  int n = 0;
  int ti = to_index();
  if (!ti) return 0;
  for (int i = 0; i < VN.n_user; i++) { double d = vwpt_dist(VN.user[i]); if (has(d) && d > -0.1 && n < 9) l[n++] = VN.user[i]; }
  if (n == 0) {
    for (int k = ti; k <= FPL.n; k++) {
      const Item &it = IT(k);
      if (it.t == IT_EOA || it.t == IT_DISC) break;
      if (it.t == IT_WPT && !it.has_cond && !(it.proc == "MAP")) { VEnt e; e.it = it.uid; e.off = 0; e.alt = cons_top(it.alt); e.auto_ = true; l[n++] = e; }
      if (n >= 9) break;
    }
  }
  double last = NIL;
  for (int i = 0; i < n; i++) { l[i].fill = NIL; if (has(l[i].alt)) last = l[i].alt; else if (has(last)) l[i].fill = last; }
  return n;
}
void vnav_set_manual(int it, double alt, double offset) {
  VN.n_user = 1; VN.user[0] = VEnt(); VN.user[0].it = it; VN.user[0].off = nz(offset); VN.user[0].alt = alt; VN.tod_msg = false;
}
void vnav_cancel(const char *why) {
  VN.n_user = 0; VN.vs_set = NIL; VN.vto = false; VN.active = false; VN.mode = "INACTIVE"; VN.lock_fpa = NIL;
  dlog(1, "VNAV cancelled %s", why ? why : "");
}
bool vnav_set_tgt_vs(double vs, const char **err) {
  static VEnt l[9]; int n = vnav_list(l);
  const VEnt *to = nullptr;
  for (int i = 0; i < n; i++) if (has(e_alt(l[i]))) { to = &l[i]; break; }
  if (!to) { *err = "NO VNAV WPT"; return false; }
  if (std::fabs(LN.xtk) > 12.5) { *err = "XTK TOO HIGH"; return false; }
  if (LN.offset != 0) { *err = "CLR SXTK"; return false; }
  double gs = std::fmax(POS.gs, 120);
  double fpa = std::atan(vs / (gs * 101.27)) * R2D;
  if (vs > 6000 || fpa > VN.max_fpa) { *err = "V/S TOO HIGH"; return false; }
  double d = nz(vwpt_dist(*to));
  double dh = POS.alt - e_alt(*to);
  if (dh > 0) {
    double vsr = dh / std::fmax(d / gs * 60, 0.01);
    if (vs < vsr - 10) dlog(1, "VNAV TGT V/S %d below VSR %d: VDEV high", (int)vs, (int)std::floor(vsr));
  }
  VN.vs_set = vs; VN.lock_fpa = fpa; VN.to_e = *to; VN.has_to_e = true; VN.mode = "CRUISE"; VN.tod_msg = false; VN.tod2_msg = false;
  dlog(1, "VNAV TGT V/S %d (FPA %.2f) to %s %s", (int)vs, fpa, itp(to->it)->w.id.c(), fmt_alt(e_alt(*to)));
  return true;
}
bool vnav_vto(int nsel, const char **err) {
  static VEnt l[9]; int n = vnav_list(l);
  if (nsel < 1 || nsel > n || isnil(e_alt(l[nsel - 1]))) { *err = "INVALID ENTRY"; return false; }
  const VEnt e = l[nsel - 1];
  double d = nz(vwpt_dist(e));
  if (d < 0.5) { *err = "INVALID ENTRY"; return false; }
  double fpa = std::atan((POS.alt - e_alt(e)) / (d * FT_PER_NM)) * R2D;
  if (fpa > VN.max_fpa) { *err = "FPA TOO STEEP"; return false; }
  VN.n_user = 0;
  for (int i = nsel; i <= n; i++) { VEnt k; k.it = l[i - 1].it; k.off = l[i - 1].off; k.alt = e_alt(l[i - 1]); VN.user[VN.n_user++] = k; }
  VN.lock_fpa = std::fmax(fpa, 0);
  VN.vs_set = std::floor(std::tan(VN.lock_fpa * D2R) * std::fmax(POS.gs, 120) * 101.27 + 0.5);
  VN.vto = true; VN.vto_lat = POS.lat; VN.vto_lon = POS.lon; VN.vto_alt = POS.alt; VN.vto_d0 = d;
  VN.mode = "DESCENT"; VN.to_e = VN.user[0]; VN.has_to_e = true;
  dlog(1, "VNAV VTO %s %s FPA %.2f", itp(e.it)->w.id.c(), fmt_alt(e_alt(e)), fpa);
  return true;
}

void vnav_update(double dt) {
  (void)dt;
  int ti = to_index();
  VN.tgt_it = 0; VN.has_tgt = false; VN.tgt_alt = NIL; VN.dist = -1;
  VN.active = false;
  if (VN.mode.empty()) VN.mode = "INACTIVE";
  if (!PWR.on || !POS.valid || !ti || POS.on_ground) {
    if (POS.on_ground && !(VN.mode == "INACTIVE") && PERF.landed) vnav_cancel("landing");
    VN.tod = -1; VN.vdev = 0; VN.vs_req = 0;
    vnav_outputs(); return;
  }
  if (!(VN.mode == "INACTIVE")) {
    if (std::fabs(LN.xtk) > 12.5) { vnav_cancel("xtk"); msg_add("VNAV DISCONNECT", 1); }
    else if (LN.appr == 2) vnav_cancel("approach active");
    else if (LN.offset != 0) vnav_cancel("sxtk");
  }
  VN.n_list = vnav_list(VN.list);
  VEnt *l = VN.list; int n = VN.n_list;
  double gs = std::fmax(POS.gs, 120);
  VEnt *to = nullptr; int ti_v = 0;
  for (int i = 0; i < n; i++) if (has(e_alt(l[i])) && nz(vwpt_dist(l[i]), -1) > 0) { to = &l[i]; ti_v = i + 1; break; }
  if (to) {
    double d = vwpt_dist(*to);
    double talt = e_alt(*to);
    VN.tgt_it = to->it; VN.tgt = itp(to->it)->w; VN.has_tgt = true; VN.tgt_alt = talt; VN.dist = d;
    double time_to = d / gs * 60;
    VN.vs_req = time_to > 0.05 ? (talt - POS.alt) / time_to : 0;
    double pd = d, pa = talt;
    for (int i = ti_v + 1; i <= n; i++) {
      VEnt &e = l[i - 1]; double dd = vwpt_dist(e); double a = e_alt(e);
      if (has(dd) && has(a)) { e.vsr = (a - pa) / std::fmax((dd - pd) / gs * 60, 0.01); pd = dd; pa = a; } else e.vsr = NIL;
    }
    if (VN.has_to_e && VN.to_e.it != to->it && !(VN.mode == "INACTIVE")) {
      VN.to_e = *to; VN.vto = false;
      double vsr = -VN.vs_req;
      if (vsr > 50) { VN.vs_set = std::floor(vsr + 0.5); VN.lock_fpa = std::atan(vsr / (gs * 101.27)) * R2D; VN.mode = "DESCENT"; }
      else VN.mode = "CRUISE";
    }
    if (!(VN.mode == "INACTIVE") && has(VN.lock_fpa)) {
      double fpa = VN.lock_fpa;
      VN.cur_fpa = fpa;
      VN.tgt_vs = -std::floor(std::tan(fpa * D2R) * gs * 101.27 + 0.5);
      double grad = std::tan(fpa * D2R) * FT_PER_NM;
      double path_alt = talt + d * grad;
      double tod_d = grad > 0 ? (d - (POS.alt - talt) / grad) : -1;
      VN.tod = tod_d;
      if (VN.mode == "CRUISE" && (tod_d <= 0 || path_alt < POS.alt + 100)) { VN.mode = "DESCENT"; dlog(1, "VNAV DESCENT at TOD"); }
      if (VN.mode == "DESCENT") { VN.active = true; VN.vdev = POS.alt - path_alt; VN.phase = "DES"; } else { VN.vdev = 0; VN.phase = "CRZ"; }
      if (VN.mode == "CRUISE" && tod_d > 0) {
        double tt = tod_d / gs * 3600;
        if (tt < 120 && !VN.tod2_msg) { VN.tod2_msg = true; msg_add("TOP OF DESCENT ALERT", 1); }
        if (tt < 15 && !VN.tod_msg) { VN.tod_msg = true; msg_add("VERTICAL WPT ALERT", 1); }
      }
      if (VN.mode == "DESCENT" && d / gs * 3600 < 15 && !VN.wpt_msg) { VN.wpt_msg = to->it; msg_add("VERTICAL WPT ALERT", 1); }
      if (VN.wpt_msg && VN.wpt_msg != to->it) VN.wpt_msg = 0;
    } else { VN.tod = -1; VN.vdev = 0; VN.phase = "CRZ"; VN.cur_fpa = NIL; }
  } else {
    VN.tod = -1; VN.vdev = 0; VN.vs_req = 0;
    if (!(VN.mode == "INACTIVE")) VN.mode = "CRUISE";
  }
  vnav_build_profile();
  vnav_outputs();
  dbg_set(10, VN.vdev); dbg_set(11, VN.vs_req); dbg_set(12, VN.tod);
}
void vnav_outputs() {
  if (FMS_ID != fms_nav_id()) return;
  set(D_uns_vnav_active, b2i(VN.active));
  set(D_uns_vdev_ft, VN.vdev);
  set(D_uns_vs_req, VN.vs_req);
  set(D_uns_tod_nm, VN.tod);
  set(D_uns_sc_tgt_vs, VN.tgt_vs);
  set(D_uns_sc_gs, POS.gs);
  set(D_uns_sc_trk, POS.trk); set(D_uns_sc_tas, POS.tas); set(D_uns_sc_mach, POS.mach);
}
void vnav_build_profile() {
  int n = 0;
  int ti = to_index();
  if (ti) {
    double d = LN.dist_to;
    const Wpt *prev = &IT(ti).w;
    for (int k = ti; k <= FPL.n && n < 120; k++) {
      const Item &it = IT(k);
      if (it.t == IT_WPT) {
        if (k > ti) { d += gc_dist(prev->lat, prev->lon, it.w.lat, it.w.lon); prev = &it.w; }
        VProf &p = VN.profile[n++];
        p.d = d; p.id = it.w.id; p.c = it.alt; p.alt = cons_any(it.alt); p.k = k;
        if (d > 400) break;
      } else if (it.t == IT_EOA) break;
    }
  }
  VN.n_prof = n;
}

// ---------------------------------------------------------------- fuel / performance
static void status_messages(double dt) {
  if (SETTINGS.gps_desel || !POS.valid) PERF.dr_t += dt; else { PERF.dr_t = 0; PERF.posunc = false; }
  if (PERF.dr_t > 28 * 30 && !PERF.posunc) { PERF.posunc = true; msg_add("POSITION UNCERTAIN", 1); }
  if (has(SETTINGS.man_var) && std::fabs(norm180(SETTINGS.man_var - POS.magvar_auto)) > 3) {
    if (!PERF.varw) { PERF.varw = true; msg_add("VARIATION WARNING", 1); }
  } else PERF.varw = false;
  if (!PERF.dbchk) {
    PERF.dbchk = true;
    // NAVDB.eff "...- DD/MON/YYYY": AIRAC end before the simulator date (day of year of the sim year)
    const char *eff = navdb::eff();
    const char *dash = std::strchr(eff ? eff : "", '-');
    int d = 0, y = 0; char mo[8] = "";
    if (dash && std::sscanf(dash + 1, " %d/%3[A-Za-z]/%d", &d, mo, &y) == 3) {
      static const char *MON[] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};
      int m = 0;
      for (int i = 0; i < 12; i++) { char u[4]; for (int k = 0; k < 3; k++) u[k] = (char)((mo[k] >= 'a' && mo[k] <= 'z') ? mo[k] - 32 : mo[k]); u[3] = 0; if (!std::strcmp(u, MON[i])) m = i + 1; }
      if (m) {
        // compare as (year, day of year): sim date = current sim year + local_date_days
        static const int CUM[] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
        double doy = sim("sim/time/local_date_days");
        double sim_year = sim("sim/time/local_date_year");   // MSFS: E:LOCAL YEAR
        if (isnil(sim_year) || sim_year < 2000) sim_year = y;
        double exp_key = y * 400.0 + CUM[m - 1] + d;
        double now_key = sim_year * 400.0 + doy + 1;
        if (now_key > exp_key) msg_add("DATABASE EXPIRED", 1);
      }
    }
  }
}
void perf_update(double dt) {
  if (!POS.valid) { status_messages(dt); return; }
  status_messages(dt);
  bool running = POS.ff > 50;
  if (running && isnil(FUELD.start_fob)) { FUELD.start_fob = POS.fob; PERF.block_start = POS.zulu; dlog(1, "fuel: engines running, FOB %.0f kg", POS.fob); }
  if (has(FUELD.start_fob)) PERF.used = std::fmax(0, FUELD.start_fob - POS.fob);
  for (int e = 0; e < 3; e++) {
    double v = POS.ffe[e];
    if (has(FUELD.start_fob)) PERF.used_e[e] += v * dt / 3600;
    double sensor = POS.ffs[e];
    if (!POS.on_ground && sensor < 5 && isnil(FUELD.ff_man[e])) {
      PERF.ff_zero[e] += dt;
      if (PERF.ff_zero[e] > 240 && !PERF.ff_fail[e]) { PERF.ff_fail[e] = true; msg_add("FUEL FLOW FAIL", 1); }
    } else { PERF.ff_zero[e] = 0; PERF.ff_fail[e] = false; }
  }
  double gs = std::fmax(POS.gs, 1);
  PERF.dist_dest = dist_to_dest();
  if (has(PERF.dist_dest) && POS.gs > 60) {
    PERF.ete_dest = PERF.dist_dest / gs * 60;
    PERF.eta_dest = lua_mod(POS.zulu + PERF.ete_dest * 60, 86400);
    PERF.fuel_dest = POS.fob - POS.ff * PERF.ete_dest / 60;
  } else { PERF.ete_dest = NIL; PERF.eta_dest = NIL; PERF.fuel_dest = NIL; }
  if (POS.ff > 50) { PERF.endur = POS.fob / POS.ff * 60; PERF.range = PERF.endur / 60 * gs; }
  else { PERF.endur = NIL; PERF.range = NIL; }
  PERF.gw = FUELD.init ? ((has(FUELD.zfw_man) ? FUELD.zfw_man : (FUELD.bow + FUELD.pax * FUELD.pax_wt + FUELD.cargo)) + POS.fob) : POS.gw;
  PERF.lw = has(PERF.fuel_dest) ? (PERF.gw - (POS.fob - PERF.fuel_dest)) : NIL;
  if (!POS.on_ground) {
    PERF.airborne_t += dt;
    PERF.esad += POS.tas * dt / 3600;
    if (isnil(PERF.takeoff_z) && !FUELD.fob_conf) msg_add("FUEL NOT CONFIRMED", 1);
    if (isnil(PERF.takeoff_z)) { PERF.takeoff_z = POS.zulu; PERF.takeoff_fuel = POS.fob; dlog(1, "takeoff at %s", fmt_zulu(POS.zulu)); }
    PERF.landed = false;
  } else if (PERF.airborne_t > 300 && POS.gs < 40 && !PERF.landed) {
    PERF.landed = true;
    PERF.land_z = POS.zulu;
    PERF.trip_fuel = (has(PERF.takeoff_fuel) ? PERF.takeoff_fuel : POS.fob) - POS.fob;
    dlog(1, "landed at %s, trip fuel %.0f kg", fmt_zulu(POS.zulu), PERF.trip_fuel);
    goto_page("LANDING");
  }
  dbg_set(28, POS.on_ground ? 0 : (VN.phase == "DES" ? 3 : 2));
}

}  // namespace uns
}  // namespace avx
}  // namespace t154
