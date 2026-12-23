#include <cstdlib>
#include "uns.h"
#include "uns_ctx.h"

namespace t154 {
namespace avx {
namespace uns {

Routes ROUTES;
static int auto_n = 0;

void fpl_changed(const char *reason) {
  FPL.ver++;
  for (int k = 1; k <= FPL.n; k++) {
    const Item &it = IT(k);
    if (it.t == IT_WPT && (it.w.kind == "FIX" || it.w.kind == "VOR" || it.w.kind == "NDB")) navdb::want_fix(it.w.id.c(), it.w.region.c());
  }
  dlog(1, "FPL change: %s (items %d)", reason, FPL.n);
  lnav_fpl_changed();
  save_request();
}

static int MV_SIGN = 0;
double magvar_at(double lat, double lon) {
  double v0;
  if (!MV_SIGN && POS.valid && std::fabs(POS.magvar_auto) > 1 && navdb::magvar(POS.lat, POS.lon, &v0) && std::fabs(v0) > 0.5) {
    MV_SIGN = (v0 * POS.magvar_auto > 0) ? 1 : -1;
    dlog(1, "magvar: sim model %.1f vs aircraft %.1f -> sign %d", v0, POS.magvar_auto, MV_SIGN);
  }
  double v;
  if (MV_SIGN && navdb::magvar(lat, lon, &v)) return MV_SIGN * v;
  return POS.magvar;
}

double cf_true(const Item *it) {
  if (!it || !(it->leg == "CF") || isnil(it->crs) || it->t != IT_WPT) return NIL;
  return norm360(it->crs + magvar_at(it->w.lat, it->w.lon));
}
Wpt leg_start(const Item *it, const Wpt &A) {
  double ct = cf_true(it);
  if (isnil(ct)) return A;
  const Wpt &B = it->w;
  double along = gc_dist(B.lat, B.lon, A.lat, A.lon) * std::cos((gc_brg(B.lat, B.lon, A.lat, A.lon) - ct - 180) * D2R);
  Wpt r; r.id = A.id; r.kind = A.kind; r.cf = true;
  gc_dest(B.lat, B.lon, norm360(ct + 180), std::fmax(along, 0.5), &r.lat, &r.lon);
  return r;
}
double turn_delta(double cin, double cout, const Item *it) {
  double d = norm180(cout - cin);
  char td = it ? it->tdir : 0;
  if (td == 'L' && d > 20) d -= 360; else if (td == 'R' && d < -20) d += 360;
  return d;
}
double cf_reversal_delta(double d, const Item *it, double lat, double lon) {
  if (!it || it->tdir || std::fabs(d) < 120) return d;
  double ct = cf_true(it);
  if (isnil(ct)) return d;
  double px, py; to_xy(it->w.lat, it->w.lon, lat, lon, &px, &py);
  double xr = px * std::cos(ct * D2R) - py * std::sin(ct * D2R);
  if (std::fabs(xr) < 0.3) return d;
  if (xr > 0 && d < 0) d += 360; else if (xr < 0 && d > 0) d -= 360;
  return d;
}
void turn_rollout(double lat, double lon, double trk, double tgt, int d, double gs, double bank, double wtas, double wdir, double wspd, double *olat, double *olon) {
  double tas = std::fmax(nz(gs), 100), wx = 0, wy = 0;
  if (wspd >= 3 && wtas > 100) {
    tas = wtas;
    wx = -wspd * std::sin(wdir * D2R); wy = -wspd * std::cos(wdir * D2R);
  }
  double rx = std::cos(trk * D2R), ry = -std::sin(trk * D2R);
  double psi = trk - std::asin(clamp((wx * rx + wy * ry) / tas, -0.9, 0.9)) * R2D;
  double rate = G * std::tan(bank * D2R) / (tas * 0.514444) * R2D;
  double x = 0, y = 0, dt = 0.5, turned = 0;
  for (int i = 0; i < 1440; i++) {
    double vx = tas * std::sin(psi * D2R) + wx, vy = tas * std::cos(psi * D2R) + wy;
    double t = std::atan2(vx, vy) * R2D;
    double rem = d > 0 ? norm360(tgt - t) : norm360(t - tgt);
    if (turned > 5 && (rem < rate * dt || rem > 355)) break;
    psi += d * rate * dt; turned += rate * dt;
    x += vx * dt / 3600; y += vy * dt / 3600;
  }
  from_xy(lat, lon, x, y, olat, olon);
}
const char *cf_entry(const Item *it, double lat, double lon, double trk, double gs, double *dout) {
  double ct = cf_true(it);
  *dout = 0;
  if (isnil(ct)) return nullptr;
  double d = cf_reversal_delta(turn_delta(trk, ct, it), it, lat, lon);
  *dout = d;
  if (std::fabs(d) <= 30) return "INTERCEPT";
  const Wpt &Fx = it->w;
  double nx = std::cos(ct * D2R), ny = -std::sin(ct * D2R);
  double ux = std::sin(ct * D2R), uy = std::cos(ct * D2R);
  double px, py; to_xy(Fx.lat, Fx.lon, lat, lon, &px, &py);
  double x0 = px * nx + py * ny;
  double la, lo; turn_rollout(lat, lon, trk, ct, d > 0 ? 1 : -1, gs, BANK, POS.tas, POS.wind_dir, POS.wind_spd, &la, &lo);
  double qx, qy; to_xy(Fx.lat, Fx.lon, la, lo, &qx, &qy);
  double xf = qx * nx + qy * ny, af = qx * ux + qy * uy;
  if ((x0 * xf < 0 && std::fabs(xf) > 0.15) || af > -0.5) return "DIRECT";
  return "TURN";
}

static const char *path_type(const char *leg) {
  static const char *CRS[] = {"CF", "CA", "CD", "CR", "CI", "FA", "FC", "FD"};
  static const char *HDG[] = {"VA", "VD", "VR", "VI", "VM"};
  for (const char *x : CRS) if (!std::strcmp(leg, x)) return "CRS";
  for (const char *x : HDG) if (!std::strcmp(leg, x)) return "HDG";
  return nullptr;
}
bool is_hdg_leg(const char *leg) { const char *p = path_type(leg); return p && !std::strcmp(p, "HDG"); }
const char *leg_label(const Item *it, const char *deg) {
  if (!it || it->t != IT_WPT || it->leg.empty()) return nullptr;
  if (it->leg == "DF" && !it->proc.empty()) return "DIRECT";
  const char *p = path_type(it->leg.c());
  if (p && has(it->crs)) return F("%s%s%s", p, fmt_crs(it->crs), deg ? deg : "");
  return nullptr;
}
bool is_floating(const Item *it) { return it && it->t == IT_WPT && it->w.kind == "COND"; }

bool icpt_line(const Item *list, int n, int i, Wpt *Nout, double *lc, bool *before) {
  for (int k = i + 1; k <= n; k++) {
    const Item &N = list[k - 1];
    if (N.t == IT_WPT) {
      double ct = cf_true(&N);
      if (has(ct)) { *Nout = N.w; *lc = ct; if (before) *before = true; return true; }
      for (int m = k + 1; m <= n; m++) {
        const Item &Fi = list[m - 1];
        if (Fi.t == IT_WPT) {
          if (has(Fi.crs) && Fi.leg.s[0] == 'F') { *Nout = N.w; *lc = norm360(Fi.crs + magvar_at(N.w.lat, N.w.lon)); if (before) *before = false; return true; }
          break;
        } else if (Fi.t != IT_HOLD) break;
      }
      return false;
    } else if (N.t != IT_HOLD) return false;
  }
  return false;
}
bool icpt_point(const Item *list, int n, int i, double lat, double lon, double ray, double *olat, double *olon) {
  Wpt N; double lc;
  if (!icpt_line(list, n, i, &N, &lc, nullptr)) return false;
  double la, lo;
  if (!gc_intersect(lat, lon, ray, N.lat, N.lon, norm360(lc + 180), &la, &lo))
    if (!gc_intersect(lat, lon, ray, N.lat, N.lon, lc, &la, &lo)) return false;
  double d = gc_dist(lat, lon, la, lo);
  if (d > 150 || (d > 0.05 && std::fabs(norm180(gc_brg(lat, lon, la, lo) - ray)) > 5)) return false;
  *olat = la; *olon = lo;
  return true;
}

static void new_id(const char *prefix, S16 *out) { auto_n++; out->fmt("%s%02d", prefix, auto_n % 100); }

bool make_wpt_from_entry(const char *src, const Wpt *ref, Wpt *out, Wpt *cands, int *ncands, const char **err, int *at_index) {
  char s[40]; upper_nospace(src, s, sizeof s);
  if (ncands) *ncands = 0;
  if (at_index) *at_index = 0;
  if (!s[0]) { *err = "INVALID ENTRY"; return false; }
  double rlat = ref ? ref->lat : POS.lat, rlon = ref ? ref->lon : POS.lon;
  double la, lo;
  if (parse_latlon(s, &la, &lo)) {
    *out = Wpt();
    out->id.fmt("%c%02d%c%03d", la >= 0 ? 'N' : 'S', (int)std::floor(std::fabs(la)), lo >= 0 ? 'E' : 'W', (int)std::floor(std::fabs(lo)));
    out->id.s[7] = 0;
    out->lat = la; out->lon = lo; out->kind = "LL";
    return true;
  }
  char parts[6][32];
  int np = split(s, '/', parts, 6);
  if (np == 4) {
    Wpt a, b;
    bool fa = find_wpt(parts[0], &rlat, &rlon, nullptr, &a), fb = find_wpt(parts[2], &rlat, &rlon, nullptr, &b);
    double b1 = tonum(parts[1]), b2 = tonum(parts[3]);
    if (!fa || !fb) { *err = "NOT IN DATA BASE"; return false; }
    if (isnil(b1) || isnil(b2)) { *err = "INVALID ENTRY"; return false; }
    double ilat, ilon;
    if (!gc_intersect(a.lat, a.lon, norm360(b1 + magvar_at(a.lat, a.lon)), b.lat, b.lon, norm360(b2 + magvar_at(b.lat, b.lon)), &ilat, &ilon)) { *err = "NO INTERSECTION"; return false; }
    *out = Wpt(); new_id("RR", &out->id); out->lat = ilat; out->lon = ilon; out->kind = "PBD"; out->name = s;
    return true;
  } else if (np == 3) {
    Wpt a;
    bool fa = find_wpt(parts[0], &rlat, &rlon, nullptr, &a);
    double brg = tonum(parts[1]), d = tonum(parts[2]);
    if (!fa) { *err = "NOT IN DATA BASE"; return false; }
    if (isnil(brg) || isnil(d) || d <= 0 || d > 999) { *err = "INVALID ENTRY"; return false; }
    *out = Wpt();
    gc_dest(a.lat, a.lon, norm360(brg + magvar_at(a.lat, a.lon)), d, &out->lat, &out->lon);
    out->id.fmt("%.3s%02d", a.id.c(), (int)std::floor(d + 0.5) % 100);
    out->kind = "PBD"; out->name = s;
    return true;
  } else if (np == 2) {
    const char *p = parts[1];
    bool ok = (p[0] == '+' || p[0] == '-') && p[1] >= '0' && p[1] <= '9';
    if (ok) {
      int k = 1; while (p[k] >= '0' && p[k] <= '9') k++;
      if (p[k] == '.') k++;
      while (p[k] >= '0' && p[k] <= '9') k++;
      ok = p[k] == 0;
    }
    if (ok) {
      int i = 0;
      for (int k = 1; k <= FPL.n; k++) if (IT(k).t == IT_WPT && IT(k).w.id == parts[0]) { i = k; break; }
      if (!i) { *err = "WPT NOT IN FPL"; return false; }
      double d = tonum(p);
      const Wpt &w = IT(i).w;
      const Wpt *other = nullptr;
      if (d < 0) { for (int k = i - 1; k >= 1; k--) if (IT(k).t == IT_WPT) { other = &IT(k).w; break; } }
      else { for (int k = i + 1; k <= FPL.n; k++) if (IT(k).t == IT_WPT) { other = &IT(k).w; break; } }
      if (!other) { *err = "INVALID ENTRY"; return false; }
      Wpt r;
      gc_dest(w.lat, w.lon, gc_brg(w.lat, w.lon, other->lat, other->lon), std::fabs(d), &r.lat, &r.lon);
      r.id.fmt("%.3s%c%d", w.id.c(), d < 0 ? '-' : '+', (int)std::floor(std::fabs(d)));
      r.kind = "PBD"; r.name = s;
      *out = r;
      if (at_index) *at_index = i;
      return true;
    }
  }
  if (std::strlen(s) > 7) { *err = "INVALID ENTRY"; return false; }
  static Wpt list[32]; int nl = 0;
  if (!find_wpt(s, &rlat, &rlon, nullptr, out, list, &nl, 32)) {
    if (navdb::fix_searching(s)) { std::snprintf(g_srch_id, sizeof g_srch_id, "%s", s); *err = "SEARCHING..."; } else *err = "NOT IN DATA BASE";
    return false;
  }
  if (nl > 1 && cands && ncands) { for (int i = 0; i < nl && i < 32; i++) cands[i] = list[i]; *ncands = nl; }
  return true;
}

void fpl_delete(int pos) {
  if (pos < 1 || pos > FPL.n) return;
  Item it = IT(pos);
  if (it.proc == "ORIG") FPL.has_orig = false;
  if (it.proc == "DEST") FPL.has_dest = false;
  fpl_remove(pos);
  if (it.t == IT_HOLD && LN.has_hold && LN.hold.id == it.hold_ref) cancel_hold(false);
  if (it.proc == "RWYDEP" && FPL.has_orig && !(FPL.n >= 1 && IT(1).proc == "ORIG")) {
    Item o = item_wpt(FPL.orig); o.proc = "ORIG";
    fpl_insert(1, o);
    FPL.dep.rwy = "";
  }
}
void fpl_delete_range(int a, int b) { for (int k = b; k >= a; k--) fpl_delete(k); }
void fpl_clear() {
  FPL.n = 0; FPL.has_orig = false; FPL.has_dest = false; FPL.dep = Dep(); FPL.arr = ArrP();
  fpl_changed("cleared");
}
void set_origin(const Wpt &apt) {
  if (FPL.n >= 1 && IT(1).proc == "ORIG") fpl_remove(1);
  for (int k = FPL.n; k >= 1; k--) { const S8 &p = IT(k).proc; if (p == "SID" || p == "RWYDEP") fpl_remove(k); }
  FPL.orig = apt; FPL.has_orig = true; FPL.dep = Dep();
  Item o = item_wpt(apt); o.proc = "ORIG";
  fpl_insert(1, o);
  fpl_changed(F("origin %s", apt.id.c()));
}
void set_dest(const Wpt &apt) {
  for (int k = FPL.n; k >= 1; k--) {
    const Item &it = IT(k);
    if (it.proc == "DEST" || it.proc == "STAR" || it.proc == "APP" || it.proc == "MAP" || it.t == IT_EOA || it.proc == "RWYARR" || it.arr) fpl_remove(k);
  }
  FPL.dest = apt; FPL.has_dest = true; FPL.arr = ArrP();
  Item d = item_wpt(apt); d.proc = "DEST";
  fpl_insert(FPL.n + 1, d);
  fpl_changed(F("destination %s", apt.id.c()));
}
int dest_index() { for (int k = FPL.n; k >= 1; k--) if (IT(k).proc == "DEST") return k; return FPL.n + 1; }

int insert_airway(int pos, const char *awy, const char *exit_id, const char **err) {
  const Wpt *prev = nullptr;
  for (int k = pos - 1; k >= 1; k--) if (IT(k).t == IT_WPT) { prev = &IT(k).w; break; }
  if (!prev) { *err = "NO ENTRY WAYPOINT"; return -1; }
  navdb::want_airway(awy, prev->id.c(), prev->region.c());
  if (!navdb::awy_ready()) { *err = "AIRWAYS LOADING"; return -1; }
  static Wpt list[256];
  Wpt pv = *prev;
  int n = airway_path(awy, pv, exit_id, list, 256, err);
  if (n < 0) return -1;
  for (int i = 0; i < n; i++) { Item it = item_wpt(list[i]); it.via = awy; fpl_insert(pos + i, it); }
  fpl_changed(F("airway %s %s-%s (%d wpts)", awy, pv.id.c(), exit_id, n));
  return n;
}

static Cons cons(const navdb::CifpLeg *l) {
  Cons c;
  if (isnil(l->alt1)) return c;
  const char *d = l->altd;
  if (!std::strcmp(d, "+") || !std::strcmp(d, "H") || !std::strcmp(d, "J") || !std::strcmp(d, "V")) { c.d = '+'; c.a1 = l->alt1; }
  else if (!std::strcmp(d, "-") || !std::strcmp(d, "Y")) { c.d = '-'; c.a1 = l->alt1; }
  else if (!std::strcmp(d, "B") && has(l->alt2)) { c.d = 'B'; c.a1 = std::fmax(l->alt1, l->alt2); c.a2 = std::fmin(l->alt1, l->alt2); }
  else { c.d = '@'; c.a1 = l->alt1; }
  return c;
}
static bool proc_fix(const navdb::CifpLeg *l, const char *icao, const Wpt *prev, Wpt *out) {
  if (!l->fix[0]) return false;
  if (l->fix[0] == 'R' && l->fix[1] == 'W' && l->fix[2] >= '0' && l->fix[2] <= '9') {
    navdb::CifpRwy *r;
    if (get_runway(icao, l->fix, &r)) {
      *out = Wpt(); out->id = l->fix; out->lat = r->lat; out->lon = r->lon; out->kind = "RWY"; out->elev = r->elev; out->hdg = r->hdg; out->apt = icao;
      return true;
    }
  }
  double la = prev ? prev->lat : POS.lat, lo = prev ? prev->lon : POS.lon;
  if (!l->region[0]) return find_wpt(l->fix, &la, &lo, nullptr, out);
  static Wpt list[32];
  if (lookup_ident(l->fix, &la, &lo, l->region, list, 32) > 0) { *out = list[0]; return true; }
  Wpt a;
  if (!find_wpt(l->fix, &la, &lo, nullptr, out)) return false;
  return !get_airport(icao, &a) || gc_dist(a.lat, a.lon, out->lat, out->lon) < 150;
}

struct ProcCtx { const char *kind; const char *icao; const char *name; const Wpt *start; double elev; };
static int legs_to_items(const navdb::CifpLeg *const *legs, int nlegs, const ProcCtx &ctx, Item *items, int maxi) {
  int n = 0;
  int nfix = 0, nmiss = 0; const char *miss1 = "";
  bool has_prev = ctx.start != nullptr;
  Wpt prev; if (ctx.start) prev = *ctx.start;
  double prev_alt = nz(ctx.elev);
  bool after_map = false;
  const char *kind = ctx.kind;
  auto add = [&](Item it) -> Item * {
    if (n >= maxi) return nullptr;
    it.proc = after_map ? "MAP" : kind;
    if (it.via.empty()) it.via = ctx.name;
    items[n] = it;
    if (it.t == IT_WPT) { prev = it.w; has_prev = true; }
    return &items[n++];
  };
  auto last_wpt = [&]() -> Item * { for (int k = n - 1; k >= 0; k--) if (items[k].t == IT_WPT) return &items[k]; return nullptr; };
  auto tdir = [](const navdb::CifpLeg *l) -> char { return (!std::strcmp(l->turn, "L") || !std::strcmp(l->turn, "R")) ? l->turn[0] : 0; };
  auto cond_point = [&](const navdb::CifpLeg *l, double alt) {
    if (!has_prev) return;
    double crs_mag = nz(l->crs);
    double d = std::fmax(1.0, ((has(alt) ? alt : prev_alt + 1000) - prev_alt) / 600);
    Wpt w;
    gc_dest(prev.lat, prev.lon, norm360(crs_mag + magvar_at(prev.lat, prev.lon)), d, &w.lat, &w.lon);
    if (has(alt)) w.id.fmt("(%dFT)", (int)std::floor(alt + 0.5)); else w.id = "(VECT)";
    w.kind = "COND";
    Item it = item_wpt(w);
    it.leg = (!std::strcmp(l->pt, "VA") || !std::strcmp(l->pt, "FA")) ? l->pt : "CA";
    it.crs = l->crs; it.tdir = tdir(l); it.has_cond = true; it.cond_alt = alt;
    if (has(alt)) { it.alt.d = '+'; it.alt.a1 = alt; }
    add(it);
    if (has(alt)) prev_alt = alt;
  };
  auto dme_point = [&](const navdb::CifpLeg *l) {
    if (!has_prev || isnil(l->crs)) return;
    Wpt nav;
    if (!find_wpt(l->nav, &prev.lat, &prev.lon, l->nav_region[0] ? l->nav_region : nullptr, &nav)) { cond_point(l, l->alt1); return; }
    double brg = norm360(l->crs + magvar_at(prev.lat, prev.lon));
    double best = NIL, bs = 1e9;
    for (int i = 1; i <= 320; i++) {
      double s = i * 0.25;
      double la, lo; gc_dest(prev.lat, prev.lon, brg, s, &la, &lo);
      double e = std::fabs(gc_dist(la, lo, nav.lat, nav.lon) - nz(l->dist));
      if (e < bs) { bs = e; best = s; }
    }
    Wpt w;
    gc_dest(prev.lat, prev.lon, brg, has(best) ? best : 1, &w.lat, &w.lon);
    w.id.fmt("%.3s%02d", nav.id.c(), (int)std::floor(nz(l->dist) + 0.5)); w.kind = "COND";
    Item it = item_wpt(w); it.leg = l->pt; it.crs = l->crs; it.tdir = tdir(l); it.alt = cons(l);
    add(it);
  };
  for (int li = 0; li < nlegs; li++) {
    const navdb::CifpLeg *l = legs[li];
    const char *pt = l->pt;
    Wpt fixw; bool hf = proc_fix(l, ctx.icao, has_prev ? &prev : nullptr, &fixw);
    if (l->fix[0]) { nfix++; if (!hf && !nmiss++) miss1 = l->fix; }
    auto is = [&](const char *x) { return !std::strcmp(pt, x); };
    if (is("IF") || is("TF") || is("CF") || is("DF") || is("AF") || is("RF") || is("HA") || is("HF") || is("HM") || is("PI")) {
      if (!hf) continue;
      Item *lw = last_wpt();
      Item *it;
      if (lw && lw->w.id == fixw.id && !is("RF")) {
        it = lw;
        Cons c = cons(l); if (c.has()) it->alt = c;
      } else {
        Item ni = item_wpt(fixw); ni.leg = pt; ni.alt = cons(l); ni.spd = l->spd; ni.ovfly = l->desc[0] && l->desc[1] == 'Y';
        if (is("CF") && has(l->crs)) { ni.crs = l->crs; ni.tdir = tdir(l); }
        if (is("DF")) ni.tdir = tdir(l);
        it = add(ni);
        if (!it) continue;
      }
      if (is("RF") && l->center[0]) {
        Wpt c;
        if (find_wpt(l->center, &fixw.lat, &fixw.lon, l->center_region[0] ? l->center_region : nullptr, &c)) {
          it->arc.has = true; it->arc.c = c;
          it->arc.r = has(l->arc_r) ? l->arc_r : gc_dist(c.lat, c.lon, fixw.lat, fixw.lon);
          it->arc.dir = l->turn[0] ? l->turn[0] : 'R';
        }
      }
      if (is("HA") || is("HF") || is("HM")) {
        HoldDef &h = it->hold;
        h.has = true; h.inbd_mag = l->crs; h.turn = l->turn[0] ? l->turn[0] : 'R';
        h.leg_nm = (has(l->dist) && l->dist > 0) ? l->dist : NIL;
        h.leg_min = has(l->time) ? l->time : ((isnil(l->dist) || l->dist == 0) ? 1 : NIL);
        h.term = pt; h.pub = true;
      }
      char d4 = (std::strlen(l->desc) >= 4) ? l->desc[3] : 0;
      if (!std::strcmp(kind, "APP") && d4 == 'F') it->faf = true;
      if (!std::strcmp(kind, "APP") && !after_map && d4 == 'M') {
        it->map = true;
        if (n < maxi) { Item e; e.uid = new_uid(); e.t = IT_EOA; e.label = "*EOA*"; e.proc = "APP"; items[n++] = e; }
        after_map = true;
      }
      if (has(l->alt1)) prev_alt = l->alt1;
    } else if (is("FA") || is("FC") || is("FD") || is("FM")) {
      if (hf) { Item *lw = last_wpt(); if (!(lw && lw->w.id == fixw.id)) { Item ni = item_wpt(fixw); ni.leg = "IF"; add(ni); } }
      if (is("FA")) cond_point(l, l->alt1);
      else if (is("FD")) dme_point(l);
      else if (is("FC") && has_prev && has(l->crs)) {
        Wpt w;
        gc_dest(prev.lat, prev.lon, norm360(l->crs + magvar_at(prev.lat, prev.lon)), has(l->dist) ? l->dist : 1, &w.lat, &w.lon);
        w.id.fmt("%.3s%02d", prev.id.c(), (int)std::floor(nz(l->dist) + 0.5)); w.kind = "COND";
        Item ni = item_wpt(w); ni.leg = "FC"; ni.crs = l->crs; ni.alt = cons(l);
        add(ni);
      } else if (is("FM")) add(item_disc("*VECTORS*"));
    } else if (is("CA") || is("VA")) cond_point(l, l->alt1);
    else if (is("CD") || is("VD")) dme_point(l);
    else if ((is("CR") || is("VR")) && has_prev && has(l->crs)) {
      Wpt nav;
      if (find_wpt(l->nav, &prev.lat, &prev.lon, nullptr, &nav) && has(l->theta)) {
        double la, lo;
        if (gc_intersect(prev.lat, prev.lon, norm360(l->crs + magvar_at(prev.lat, prev.lon)), nav.lat, nav.lon, norm360(l->theta + magvar_at(nav.lat, nav.lon)), &la, &lo)) {
          Wpt w; w.id.fmt("(R-%s)", fmt_crs(l->theta)); w.lat = la; w.lon = lo; w.kind = "COND";
          Item ni = item_wpt(w); ni.leg = pt; ni.crs = l->crs; ni.tdir = tdir(l); ni.nav_id = nav.id.c(); ni.alt = cons(l);
          add(ni);
        }
      }
    } else if ((is("VI") || is("CI")) && has_prev && has(l->crs)) {
      Wpt w; w.id = "(INTCPT)"; w.lat = prev.lat; w.lon = prev.lon; w.kind = "COND";
      Item ni = item_wpt(w); ni.leg = pt; ni.crs = l->crs; ni.tdir = tdir(l); ni.icpt = true; ni.alt = cons(l);
      add(ni);
    }
  }
  {
    static char last[96] = ""; static int nlog = 0; char b[96];
    std::snprintf(b, sizeof b, "%s %s %s: %d legs, %d with a fix, %d dropped%s%s", ctx.icao ? ctx.icao : "", kind, ctx.name ? ctx.name : "", nlegs, nfix, nmiss, nmiss ? ", first " : "", miss1);
    if (nlog < 100 && std::strcmp(b, last) != 0) { nlog++; std::snprintf(last, sizeof last, "%s", b); log("FMS: procedure %s", b); }
  }
  for (int i = 1; i <= n; i++) {
    Item &it = items[i - 1];
    if (!it.icpt) continue;
    const Wpt *P = ctx.start;
    for (int k = i - 1; k >= 1; k--) if (items[k - 1].t == IT_WPT) { P = &items[k - 1].w; break; }
    bool ok = false;
    if (P) {
      double la, lo;
      if (icpt_point(items, n, i, P->lat, P->lon, norm360(it.crs + magvar_at(P->lat, P->lon)), &la, &lo)) { it.w.lat = la; it.w.lon = lo; ok = true; }
    }
    if (!ok && P) gc_dest(P->lat, P->lon, norm360(it.crs + magvar_at(P->lat, P->lon)), 3, &it.w.lat, &it.w.lon);
  }
  return n;
}

static Item s_ins[MAXI], s_items[MAXI];
static const navdb::CifpLeg *s_legs[400];

bool load_departure(const char *rw, const char *sid, const char *trans, const char **err) {
  if (rw && !rw[0]) rw = nullptr;
  if (sid && !sid[0]) sid = nullptr;
  if (trans && !trans[0]) trans = nullptr;
  if (!FPL.has_orig) { *err = "NO ORIGIN"; return false; }
  for (int k = FPL.n; k >= 1; k--) { const Item &it = IT(k); if (it.proc == "SID" || it.proc == "RWYDEP" || (it.t == IT_DISC && it.dep)) fpl_remove(k); }
  char icao[8]; std::snprintf(icao, 8, "%s", FPL.orig.id.c());
  int nins = 0;
  Wpt start = FPL.orig;
  bool oi = FPL.n >= 1 && IT(1).proc == "ORIG";
  bool has_rwy = false; Item rwy_it;
  if (rw) {
    navdb::CifpRwy *r;
    if (get_runway(icao, rw, &r)) {
      start = Wpt(); start.id = rw; start.lat = r->lat; start.lon = r->lon; start.kind = "RWY";
      start.elev = has(r->elev) ? r->elev : FPL.orig.elev; start.hdg = r->hdg; start.apt = icao;
      rwy_it = item_wpt(start); rwy_it.proc = "RWYDEP"; rwy_it.via = sid ? sid : "RWY"; has_rwy = true;
    }
  }
  int nsid = 0;
  if (sid) {
    int nl = proc_legs(icao, navdb::CIFP_SID, sid, rw, trans, s_legs, 400);
    ProcCtx c{"SID", icao, sid, &start, has(start.elev) ? start.elev : nz(FPL.orig.elev)};
    nsid = legs_to_items(s_legs, nl, c, s_items, MAXI);
  }
  const Item *first = nsid > 0 ? &s_items[0] : nullptr;
  if (has_rwy) {
    if (oi) { fpl_remove(1); oi = false; }
    if (!(first && first->t == IT_WPT && first->w.id == rw)) s_ins[nins++] = rwy_it;
  } else {
    if (oi) IT(1).w = FPL.orig;
    else { Item o = item_wpt(FPL.orig); o.proc = "ORIG"; s_ins[nins++] = o; }
  }
  for (int i = 0; i < nsid && nins < MAXI; i++) s_ins[nins++] = s_items[i];
  int pos = 2;
  if (!(FPL.n >= 1 && IT(1).proc == "ORIG")) pos = 1;
  for (int i = 0; i < nins; i++) fpl_insert(pos + i, s_ins[i]);
  int ai = pos + nins;
  if (sid && ai <= FPL.n && nins > 0) {
    const Item &after = IT(ai), &last = s_ins[nins - 1];
    if (after.t == IT_WPT && last.t == IT_WPT) {
      if (after.w.id == last.w.id && !(after.proc == "DEST")) fpl_remove(ai);
      else if (!(after.proc == "DEST")) { Item d = item_disc("*NO LINK*"); d.dep = true; fpl_insert(ai, d); }
    }
  }
  FPL.dep.rwy = rw ? rw : ""; FPL.dep.sid = sid ? sid : ""; FPL.dep.trans = trans ? trans : "";
  fpl_changed(F("departure %s %s %s", rw ? rw : "nil", sid ? sid : "nil", trans ? trans : "nil"));
  return true;
}

bool load_arrival(const char *star, const char *strans, const char *app, const char *atrans, const char *rw_in, const char **err) {
  auto z = [](const char *x) -> const char * { return (x && x[0]) ? x : nullptr; };
  star = z(star); strans = z(strans); app = z(app); atrans = z(atrans);
  const char *rw = z(rw_in);
  char rwbuf[12];
  if (!FPL.has_dest) { *err = "NO DESTINATION"; return false; }
  for (int k = FPL.n; k >= 1; k--) {
    const Item &it = IT(k);
    if (it.proc == "STAR" || it.proc == "APP" || it.proc == "MAP" || it.proc == "RWYARR" || it.t == IT_EOA || (it.t == IT_DISC && it.arr)) fpl_remove(k);
  }
  char icao[8]; std::snprintf(icao, 8, "%s", FPL.dest.id.c());
  int nins = 0;
  int di = dest_index();
  const Wpt *prevw = nullptr; Wpt pw;
  for (int k = di - 1; k >= 1; k--) if (IT(k).t == IT_WPT) { pw = IT(k).w; prevw = &pw; break; }
  if (star) {
    int nl = proc_legs(icao, navdb::CIFP_STAR, star, rw, strans, s_legs, 400);
    ProcCtx c{"STAR", icao, star, prevw, 10000};
    int ni = legs_to_items(s_legs, nl, c, s_items, MAXI);
    for (int i = 0; i < ni && nins < MAXI; i++) s_ins[nins++] = s_items[i];
  }
  if (app) {
    int nl = proc_legs(icao, navdb::CIFP_APPCH, app, nullptr, atrans, s_legs, 400);
    char an[24]; std::snprintf(an, sizeof an, "%s", app_name(app));
    ProcCtx c{"APP", icao, an, prevw, nz(FPL.dest.elev)};
    int ni = legs_to_items(s_legs, nl, c, s_items, MAXI);
    if (nins > 0) {
      const Item &lastw = s_ins[nins - 1];
      if (ni > 0 && s_items[0].t == IT_WPT && lastw.t == IT_WPT && s_items[0].w.id == lastw.w.id) nins--;
      else { Item d = item_disc("*NO LINK*"); d.arr = true; s_ins[nins++] = d; }
    }
    for (int i = 0; i < ni && nins < MAXI; i++) s_ins[nins++] = s_items[i];
    if (!rw) {
      char num[8] = "";
      char c0 = app[0];
      if (((c0 >= 'A' && c0 <= 'Z') || (c0 >= 'a' && c0 <= 'z')) && app[1] >= '0' && app[1] <= '9' && app[2] >= '0' && app[2] <= '9') {
        num[0] = app[1]; num[1] = app[2]; int k = 2;
        char d = app[3]; if ((d >= 'A' && d <= 'Z') || (d >= 'a' && d <= 'z')) num[k++] = d;
        num[k] = 0;
      }
      std::snprintf(rwbuf, sizeof rwbuf, "RW%s", num); rw = rwbuf;
    }
  } else if (rw) {
    navdb::CifpRwy *r;
    if (get_runway(icao, rw, &r)) {
      Wpt w; w.id = rw; w.lat = r->lat; w.lon = r->lon; w.kind = "RWY"; w.elev = r->elev; w.hdg = r->hdg; w.apt = icao;
      Item it = item_wpt(w); it.proc = "RWYARR"; s_ins[nins++] = it;
    }
  }
  for (int i = 0; i < nins; i++) s_ins[i].arr = true;
  if (nins > 0 && prevw && s_ins[0].t == IT_WPT && s_ins[0].w.id == prevw->id) {
    int k = di - 1;
    while (k > 0 && IT(k).t != IT_WPT) k--;
    if (k > 0 && !(IT(k).proc == "ORIG")) { fpl_remove(k); di--; }
  } else if (nins > 0 && prevw && star) {
    for (int i = nins; i > 0; i--) s_ins[i] = s_ins[i - 1];
    Item d = item_disc("*NO LINK*"); d.arr = true; s_ins[0] = d; nins++;
  }
  for (int i = 0; i < nins; i++) fpl_insert(di + i, s_ins[i]);
  FPL.arr.star = star ? star : ""; FPL.arr.trans = strans ? strans : ""; FPL.arr.app = app ? app : "";
  FPL.arr.apptrans = atrans ? atrans : ""; FPL.arr.rwy = rw ? rw : "";
  fpl_changed(F("arrival %s %s %s %s %s", star ? star : "nil", strans ? strans : "nil", app ? app : "nil", atrans ? atrans : "nil", rw ? rw : "nil"));
  return true;
}

bool store_route(const char *name) {
  Route *r = nullptr;
  for (int i = 0; i < ROUTES.n; i++) if (ROUTES.r[i].name == name) r = &ROUTES.r[i];
  if (!r) { if (ROUTES.n >= 40) return false; r = &ROUTES.r[ROUTES.n++]; }
  *r = Route(); r->name = name;
  auto push = [&](const Wpt &w, const char *via, bool front) {
    if (r->n >= 100) return;
    Wpt x; x.id = w.id; x.lat = w.lat; x.lon = w.lon; x.kind = w.kind; x.region = w.region; x.elev = w.elev;
    if (front) { for (int i = r->n; i > 0; i--) { r->w[i] = r->w[i - 1]; r->via[i] = r->via[i - 1]; } r->w[0] = x; r->via[0] = ""; r->n++; }
    else { r->w[r->n] = x; r->via[r->n] = via; r->n++; }
  };
  for (int k = 1; k <= FPL.n; k++) {
    const Item &it = IT(k);
    if (it.t == IT_WPT && !(it.proc == "SID") && !(it.proc == "STAR") && !(it.proc == "APP") && !(it.proc == "MAP") && !(it.proc == "RWYDEP") && !(it.proc == "RWYARR")) {
      const Wpt &w = (it.proc == "ORIG" && FPL.has_orig) ? FPL.orig : it.w;
      push(w, it.via.c(), false);
    }
  }
  if (FPL.has_orig && !(FPL.n >= 1 && IT(1).proc == "ORIG")) push(FPL.orig, "", true);
  save_request();
  dlog(1, "route stored %s (%d wpts)", name, r->n);
  return true;
}
bool copy_route(const char *name, const char **err) {
  const Route *r = nullptr;
  for (int i = 0; i < ROUTES.n; i++) if (ROUTES.r[i].name == name) r = &ROUTES.r[i];
  if (!r) { *err = "ROUTE NOT FOUND"; return false; }
  FPL.n = 0; FPL.dep = Dep(); FPL.arr = ArrP(); FPL.has_orig = false; FPL.has_dest = false;
  for (int i = 0; i < r->n; i++) {
    Wpt wp; const Wpt &w = r->w[i];
    wp.id = w.id; wp.lat = w.lat; wp.lon = w.lon; wp.kind = w.kind; wp.region = w.region; wp.elev = w.elev;
    Item it = item_wpt(wp); it.via = r->via[i];
    if (i == 0 && w.kind == "APT") { it.proc = "ORIG"; FPL.orig = wp; FPL.has_orig = true; }
    if (i == r->n - 1 && w.kind == "APT") { it.proc = "DEST"; FPL.dest = wp; FPL.has_dest = true; }
    fpl_insert(FPL.n + 1, it);
  }
  fpl_changed(F("route copied %s", name));
  return true;
}

static double save_pending = 0;
void save_request() { save_pending = 2; }
void save_tick(double dt) {
  if (save_pending > 0) { save_pending -= dt; if (save_pending <= 0) save_now(); }
}
unsigned save_layout_sig() {
  return (unsigned)(sizeof(Item) * 131 + sizeof(Wpt) * 17 + sizeof(Settings) * 7 + sizeof(Fueld) * 3 + sizeof(Route) + sizeof(PltDb) * 5) ^ 0x554e53u;
}
static char *save_buf = nullptr;
static size_t save_cap = 0, save_len = 0;
static void save_reserve(size_t need) {
  if (need <= save_cap) return;
  char *nb = (char *)std::realloc(save_buf, need);
  if (nb) { save_buf = nb; save_cap = need; }
}
static void put_bytes(const char *tag, const void *p, unsigned n) {
  save_reserve(save_len + 2 * (size_t)n + 64);
  if (save_len + 2 * (size_t)n + 40 > save_cap) { dlog(0, "save: section %s (%u bytes) skipped, no memory", tag, n); return; }
  int l = std::snprintf(save_buf + save_len, save_cap - save_len, "%s %u ", tag, n);
  if (l <= 0) return;
  save_len += (size_t)l;
  const unsigned char *b = (const unsigned char *)p;
  static const char *HX = "0123456789abcdef";
  for (unsigned i = 0; i < n; i++) { save_buf[save_len++] = HX[b[i] >> 4]; save_buf[save_len++] = HX[b[i] & 15]; }
  save_buf[save_len++] = '\n';
}
void save_now() {
  save_len = 0;
  save_reserve(64 + 2 * (sizeof PILOT + sizeof ROUTES + sizeof PLTDB + sizeof SETTINGS + sizeof FUELD + sizeof(Item) * (size_t)FPL.n +
                         2 * sizeof FPL.orig + sizeof FPL.dep + sizeof FPL.arr + sizeof FPL.crz + sizeof FPL.flt_id + sizeof DL.logon) + 64 * 32);
  if (!save_buf) return;
  save_len = (size_t)std::snprintf(save_buf, save_cap, "UNS1SAVE %u\n", save_layout_sig());
  put_bytes("SETTINGS", &SETTINGS, sizeof SETTINGS);
  put_bytes("HOPLOG", &DL.logon, sizeof DL.logon);
  put_bytes("FUELD", &FUELD, sizeof FUELD);
  int n = 0;
  for (int k = 1; k <= FPL.n; k++) n++;
  put_bytes("FPLN", &n, sizeof n);
  put_bytes("FPLI", FPL.items, sizeof(Item) * FPL.n);
  put_bytes("ORIG", &FPL.orig, sizeof FPL.orig); put_bytes("HORIG", &FPL.has_orig, 1);
  put_bytes("DEST", &FPL.dest, sizeof FPL.dest); put_bytes("HDEST", &FPL.has_dest, 1);
  put_bytes("DEP", &FPL.dep, sizeof FPL.dep); put_bytes("ARR", &FPL.arr, sizeof FPL.arr);
  put_bytes("CRZ", &FPL.crz, sizeof FPL.crz); put_bytes("FLTID", &FPL.flt_id, sizeof FPL.flt_id);
  put_bytes("PILOT", &PILOT, sizeof PILOT);
  put_bytes("PLTDB", &PLTDB, sizeof PLTDB);
  put_bytes("ROUTES", &ROUTES, sizeof ROUTES);
  write_file("work/uns1_save.bin", save_buf, (unsigned)save_len);
}
static int hexv(char c) { return c >= '0' && c <= '9' ? c - '0' : (c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1); }
bool load_sections(const char *data, unsigned len, bool (*sink)(const char *tag, const unsigned char *b, unsigned n)) {
  unsigned sig = 0;
  if (std::sscanf(data, "UNS1SAVE %u", &sig) != 1 || sig != save_layout_sig()) return false;
  const char *p = std::strchr(data, '\n');
  static unsigned char *bytes = nullptr; static unsigned bcap = 0;
  while (p && (unsigned)(p - data) < len) {
    p++;
    char tag[16]; unsigned n = 0; int used = 0;
    if (std::sscanf(p, "%15s %u %n", tag, &n, &used) < 2) break;
    const char *h = p + used;
    if ((size_t)(h - data) + 2 * (size_t)n > len) break;
    if (n > bcap) { unsigned char *nb = (unsigned char *)std::realloc(bytes, n); if (!nb) break; bytes = nb; bcap = n; }
    for (unsigned i = 0; i < n; i++) {
      int a = hexv(h[2 * i]), b = hexv(h[2 * i + 1]);
      if (a < 0 || b < 0) return true;
      bytes[i] = (unsigned char)(a * 16 + b);
    }
    sink(tag, bytes, n);
    p = std::strchr(h + 2 * n, '\n');
  }
  return true;
}
static int load_fpln = 0;
static bool load_sink(const char *tag, const unsigned char *b, unsigned n) {
  auto cp = [&](void *dst, unsigned sz) { if (n == sz) std::memcpy(dst, b, sz); };
  if (!std::strcmp(tag, "PILOT")) cp(&PILOT, sizeof PILOT);
  else if (!std::strcmp(tag, "ROUTES")) cp(&ROUTES, sizeof ROUTES);
  else if (!std::strcmp(tag, "PLTDB")) { cp(&PLTDB, sizeof PLTDB); pltdb_loaded(); }
  else if (!std::strcmp(tag, "SETTINGS")) cp(&SETTINGS, sizeof SETTINGS);
  else if (!std::strcmp(tag, "FUELD")) cp(&FUELD, sizeof FUELD);
  else if (!std::strcmp(tag, "FPLN")) { int v = 0; if (n == sizeof v) std::memcpy(&v, b, n); load_fpln = v < 0 ? 0 : (v > MAXI ? MAXI : v); }
  else if (!std::strcmp(tag, "FPLI")) {
    if (n == sizeof(Item) * (unsigned)load_fpln) {
      std::memcpy(FPL.items, b, n); FPL.n = load_fpln;
      int mx = 0; for (int k = 0; k < FPL.n; k++) if (FPL.items[k].uid > mx) mx = FPL.items[k].uid;
      while (new_uid() < mx) {}
    }
  }
  else if (!std::strcmp(tag, "HOPLOG")) { cp(&DL.logon, sizeof DL.logon); DL.logon.s[sizeof DL.logon.s - 1] = 0; }
  else if (!std::strcmp(tag, "ORIG")) cp(&FPL.orig, sizeof FPL.orig);
  else if (!std::strcmp(tag, "HORIG")) cp(&FPL.has_orig, 1);
  else if (!std::strcmp(tag, "DEST")) cp(&FPL.dest, sizeof FPL.dest);
  else if (!std::strcmp(tag, "HDEST")) cp(&FPL.has_dest, 1);
  else if (!std::strcmp(tag, "DEP")) cp(&FPL.dep, sizeof FPL.dep);
  else if (!std::strcmp(tag, "ARR")) cp(&FPL.arr, sizeof FPL.arr);
  else if (!std::strcmp(tag, "CRZ")) cp(&FPL.crz, sizeof FPL.crz);
  else if (!std::strcmp(tag, "FLTID")) cp(&FPL.flt_id, sizeof FPL.flt_id);
  return true;
}
static void load_done(const char *, const char *data, unsigned len, void *) {
  if (!data) return;
  FmsWith w(1);
  if (!load_sections(data, len, load_sink)) { dlog(0, "saved state unreadable, ignored"); return; }
  for (int k = FPL.n; k >= 1; k--) if (IT(k).t == IT_HOLD) fpl_remove(k);
  for (int k = 1; k <= FPL.n; k++) {
    if (IT(k).proc == "ORIG") { FPL.orig = IT(k).w; FPL.has_orig = true; }
    else if (IT(k).proc == "DEST") { FPL.dest = IT(k).w; FPL.has_dest = true; }
  }
  if (FPL.n >= 2 && IT(1).t == IT_WPT && IT(1).proc == "ORIG") {
    const Item &nx = IT(2);
    if (nx.t == IT_WPT && (nx.proc == "RWYDEP" || (nx.w.kind == "RWY" && !FPL.dep.rwy.empty()))) fpl_remove(1);
  }
  FPL.ver++;
  dlog(1, "restored: %d flight plan items, %d pilot waypoints, %d routes", FPL.n, PILOT.n, ROUTES.n);
}
void load_saved() { read_file("work/uns1_save.bin", load_done, nullptr); }

}
}
}

namespace t154 {
namespace avx {
namespace uns {
int proc_items(const char *kind, const char *icao, const char *name, const Wpt *start, double elev, const navdb::CifpLeg *const *legs, int nl, Item *out, int max) {
  ProcCtx c; c.kind = kind; c.icao = icao; c.name = name; c.start = start; c.elev = elev;
  return legs_to_items(legs, nl, c, out, max);
}
void nav_diag(const char *op, const char *a, const char *b, const char *c) {
  FmsWith w(1);
  if (!std::strcmp(op, "fix")) {
    Wpt o; const char *err = "";
    if (make_wpt_from_entry(a, nullptr, &o, nullptr, nullptr, &err)) log("test nav fix %s: %.5f %.5f region %s", a, o.lat, o.lon, o.region.c());
    else log("test nav fix %s: %s", a, err ? err : "?");
    return;
  }
  if (std::strcmp(op, "star") != 0) { log("test nav: star / fix"); return; }
  if (cifp_pending(a)) { log("test nav star %s: pending", a); return; }
  static const navdb::CifpLeg *lg[400]; static Item it[MAXI];
  const int nl = proc_legs(a, navdb::CIFP_STAR, b, c[0] ? c : nullptr, nullptr, lg, 400);
  const int n = proc_items("STAR", a, b, nullptr, 0, lg, nl, it, MAXI);
  char s[400] = ""; size_t k = 0;
  for (int i = 0; i < n && k < sizeof s - 16; i++) k += (size_t)std::snprintf(s + k, sizeof s - k, " %s", it[i].t == IT_WPT ? it[i].w.id.c() : "*");
  log("test nav star %s %s %s: %d legs -> %d items:%s", a, b, c, nl, n, s);
}
}
}
}
