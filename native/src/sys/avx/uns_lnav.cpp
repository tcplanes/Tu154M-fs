// Tu-154M native, AVX: UNS-1 uns_lnav.lua - lateral guidance (legs, fly-by / RF / big turns, direct-to with the live
// wind-aware turn, HDG / INTERCEPT, PVOR, SXTK, holds with entries, approach arming / activation / missed approach)
// and the ABSU coupling outputs (GTN750_* -> NVU mode).
#include "uns.h"
#include "uns_ctx.h"

namespace t154 {
namespace avx {
namespace uns {

static const double DTO_LEAD_S = 2.5, HOLD_BANK = 25, HOLD_EFF = 24, HOLD_LEAD_S = 3;
static const double ROLL_RATE = 4, ROLL_LAG = 0.8;
double absu_inv(double b) { double a = std::fabs(b); if (a > 15) a = (a + 6.75) / 1.45; return b < 0 ? -a : a; }
static int mode_code(const char *m) {
  static const char *M[] = {"NONE", "FPL", "DTO", "HDG", "PVOR", "HOLD", "DR"};
  for (int i = 0; i < 7; i++) if (!std::strcmp(M[i], m)) return i;
  return 0;
}
static int hold_seq = 0;

void flyby_geom(double d_abs, double R, double avail_in, double len_out, double *lead, double *r, bool *big) {
  avail_in = std::fmax(0.1, has(avail_in) ? avail_in : 99);
  if (d_abs > 120) { *lead = std::fmin(R * std::tan(60 * D2R), avail_in); *r = R; *big = true; return; }
  double t = std::tan(d_abs / 2 * D2R);
  double ld = std::fmin(std::fmin(R * t, avail_in), std::fmax(0.1, (has(len_out) ? len_out : 99) * 0.5));
  double rr = ld / t;
  if (rr < R * std::tan(BANK * D2R) / std::tan(25 * D2R)) { *lead = std::fmin(R * t, avail_in); *r = R; *big = true; return; }
  *lead = ld; *r = rr; *big = false;
}

static Item *TO() { return LN.to_it ? itp(LN.to_it) : nullptr; }
int to_index() { return LN.to_it ? fpl_index(LN.to_it) : 0; }
int fr_index() { return LN.fr_it ? fpl_index(LN.fr_it) : 0; }

// next WPT item after index i (0 = none; *blk = the stopping item's index)
int next_wpt(int i, int *blk) {
  if (blk) *blk = 0;
  for (int k = i + 1; k <= FPL.n; k++) {
    const Item &it = IT(k);
    if (it.t == IT_WPT) return k;
    if (it.t != IT_HOLD && !it.skip) { if (blk) *blk = k; return 0; }
  }
  return 0;
}
void hold_item_remove(int hold_id) {
  int n = 0;
  for (int k = FPL.n; k >= 1; k--) { const Item &it = IT(k); if (it.t == IT_HOLD && (hold_id < 0 || it.hold_ref == hold_id)) { fpl_remove(k); n++; } }
  if (n > 0) { FPL.ver++; save_request(); }
}
bool hold_item_insert(const Hold &h) {
  hold_item_remove(-1);
  int ti = to_index(); if (!ti) ti = 1;
  for (int k = ti; k <= FPL.n; k++) {
    const Item &it = IT(k);
    if (it.t == IT_WPT && it.w.id == h.fix.id) {
      Item hi; hi.uid = new_uid(); hi.t = IT_HOLD; hi.label = "(HOLD)"; hi.hold_ref = h.id;
      fpl_insert(k + 1, hi);
      return true;
    }
  }
  return false;
}
int prev_wpt_index(int i) { for (int k = i - 1; k >= 1; k--) if (IT(k).t == IT_WPT) return k; return 0; }

static bool from_point(Wpt *A) {
  if (LN.has_fr_pt) { *A = Wpt(); A->id = LN.fr_pt.id; A->lat = LN.fr_pt.lat; A->lon = LN.fr_pt.lon; A->cf = LN.fr_pt.cf; return true; }
  if (LN.fr_it) { *A = itp(LN.fr_it)->w; return true; }
  return false;
}
static bool leg_from(Wpt *out) {
  Wpt A;
  if (!from_point(&A)) return false;
  Item *to = TO();
  if (to && to->icpt && has(LN.icpt_ray) && LN.icpt_it == LN.to_it) {
    *out = Wpt(); out->id = A.id;
    gc_dest(POS.lat, POS.lon, norm360(LN.icpt_ray + 180), 5, &out->lat, &out->lon);
    return true;
  }
  if (!LN.has_fr_pt && LN.fr_it && to) { *out = leg_start(to, A); return true; }
  *out = A;
  return true;
}
static void icpt_live(int uid) {
  if (LN.icpt_it != uid) { LN.icpt_it = uid; LN.icpt_ray = NIL; LN.icpt_ok = false; }
  int i = fpl_index(uid);
  if (!i) return;
  Item &it = IT(i);
  double ray; bool est;
  if (it.leg == "VI") { ray = POS.trk; est = std::fabs(norm180(it.crs - POS.hdg_mag)) < 3; }
  else { ray = norm360(it.crs + magvar_at(POS.lat, POS.lon)); est = std::fabs(norm180(ray - POS.trk)) < 3; }
  LN.icpt_ok = false;
  if (!est) return;
  double la, lo;
  if (icpt_point(FPL.items, FPL.n, i, POS.lat, POS.lon, ray, &la, &lo)) { it.w.lat = la; it.w.lon = lo; LN.icpt_ray = ray; LN.icpt_ok = true; }
}

static void set_leg_common(int to_uid, const char *why) {
  LN.to_it = to_uid;
  LN.has_turn = false;
  LN.in_lead = 0;
  LN.dto_dir = 0;
  LN.dto_hold.has = false;
  LN.dto_big = false;
  LN.dto_live = false;
  LN.dr = false;
  LN.linked = to_uid != 0;
  if (!(LN.mode == "HDG") && !(LN.mode == "HOLD") && !(LN.mode == "PVOR")) LN.mode = to_uid ? "FPL" : "NONE";
  Wpt f; bool hf = from_point(&f);
  dlog(1, "LNAV leg %s -> %s (%s)", hf ? f.id.c() : "-", to_uid ? itp(to_uid)->w.id.c() : "-", why ? why : "");
}
void lnav_set_leg_item(int fr_uid, int to_uid, const char *why) {
  LN.fr_it = fr_uid; LN.has_fr_pt = false;
  set_leg_common(to_uid, why);
}
void lnav_set_leg_pt(const Pt *fr, int to_uid, const char *why) {
  LN.fr_it = 0;
  if (fr) { LN.fr_pt = *fr; LN.has_fr_pt = true; } else LN.has_fr_pt = false;
  set_leg_common(to_uid, why);
}
static void set_fr_ppos(double lat, double lon) {
  LN.fr_pt.id = "*PPOS*"; LN.fr_pt.lat = lat; LN.fr_pt.lon = lon; LN.fr_pt.cf = false; LN.fr_pt.arc_n = 0; LN.has_fr_pt = true;
}

bool lnav_autolink(const char *why) {
  int n = FPL.n;
  if (n < 2) { lnav_set_leg_item(0, 0, "no flight plan"); return false; }
  if (!POS.valid) return false;
  if (POS.on_ground || POS.gs < 60) {
    int a = 0;
    for (int k = 1; k <= n; k++) if (IT(k).t == IT_WPT) { a = k; break; }
    int b = a ? next_wpt(a) : 0;
    if (a && b && IT(a).proc == "ORIG" && (IT(b).proc == "RWYDEP" || IT(b).w.kind == "RWY") && next_wpt(b)) { a = b; b = next_wpt(b); }
    if (a && b) { lnav_set_leg_item(IT(a).uid, IT(b).uid, why ? why : "autolink ground"); return true; }
    return false;
  }
  double best = 1e9; int bk = 0;
  for (int k = 1; k <= n; k++) {
    const Item &it = IT(k);
    if (it.t == IT_WPT && !(it.proc == "ORIG" && !FPL.dep.rwy.empty())) {
      int j = next_wpt(k);
      if (j) {
        const Wpt &B = IT(j).w;
        Wpt A = leg_start(&IT(j), it.w);
        double x, at, len; gc_xtk(A.lat, A.lon, B.lat, B.lon, POS.lat, POS.lon, &x, &at, &len);
        if (at > -2 && at < len) { double cost = std::fabs(x); if (cost < best) { best = cost; bk = k; } }
      }
    }
  }
  if (bk && best < 30) { lnav_set_leg_item(IT(bk).uid, IT(next_wpt(bk)).uid, why ? why : "autolink air"); return true; }
  return false;
}

void lnav_fpl_changed() {
  if (LN.to_it && !fpl_index(LN.to_it)) {
    dlog(1, "LNAV: TO waypoint %s removed from the flight plan", itp(LN.to_it)->w.id.c());
    LN.to_it = 0; LN.linked = false;
    if (LN.mode == "FPL") LN.mode = "NONE";
    msg_add("MANUAL LEG CHANGE REQD", 1);
    lnav_autolink("fpl edit");
  } else if (LN.fr_it && !fpl_index(LN.fr_it)) {
    Item *fr = itp(LN.fr_it);
    if (fr->proc == "RWYDEP" && (POS.on_ground || POS.gs < 60)) lnav_autolink("runway deleted");
    else {
      LN.fr_pt.id = fr->w.id; LN.fr_pt.lat = fr->w.lat; LN.fr_pt.lon = fr->w.lon; LN.fr_pt.cf = false; LN.fr_pt.arc_n = 0; LN.has_fr_pt = true;
      LN.fr_it = 0;
    }
  } else if (!LN.to_it && !(LN.mode == "HDG")) lnav_autolink("fpl edit");
  if (LN.dr && LN.fr_it) {
    int i = fpl_index(LN.fr_it);
    int j = i ? next_wpt(i) : 0;
    if (j) { LN.dr = false; lnav_set_leg_item(LN.fr_it, IT(j).uid, "discontinuity removed"); }
  }
}

// ---------------------------------------------------------------- direct to
static bool turn_done(double bw, double h, int d) {
  double rem = d > 0 ? norm360(bw - h) : norm360(h - bw);
  return rem <= 2.5 || rem >= 357.5;
}
static void push_pt(DtoPath *r, double la, double lo) { if (r->n < 398) { r->pts[r->n++] = la; r->pts[r->n++] = lo; } }
void dto_path(double lat0, double lon0, double trk, const Wpt &w, double R, int dir, bool wind, DtoPath *res) {
  double b = gc_brg(lat0, lon0, w.lat, w.lon);
  int d = dir ? dir : (norm180(b - trk) >= 0 ? 1 : -1);
  res->n = 0; push_pt(res, lat0, lon0); res->tlat = lat0; res->tlon = lon0; res->dir = 0; res->straight = NIL;
  if (!dir && std::fabs(norm180(b - trk)) < 3) return;
  double wx, wy; to_xy(lat0, lon0, w.lat, w.lon, &wx, &wy);
  auto rgt = [](double h, double *x, double *y) { *x = std::cos(h * D2R); *y = -std::sin(h * D2R); };
  double rx, ry; rgt(trk, &rx, &ry);
  double fx = std::sin(trk * D2R), fy = std::cos(trk * D2R);
  double s = 0;
  while (s < 4 * R && std::pow(wx - (s * fx + d * R * rx), 2) + std::pow(wy - (s * fy + d * R * ry), 2) <= R * R * 1.1) s += R / 20;
  if (s >= 4 * R) return;
  if (s > 0) {
    double la, lo; from_xy(lat0, lon0, s * fx, s * fy, &la, &lo);
    push_pt(res, la, lo);
    res->straight = s;
  }
  double cx = s * fx + d * R * rx, cy = s * fy + d * R * ry;
  double wtas = POS.tas, wdir = POS.wind_dir, wspd = POS.wind_spd;
  if (wind && wspd >= 3 && wtas > 100) {
    double vwx = -wspd * std::sin(wdir * D2R), vwy = -wspd * std::cos(wdir * D2R);
    double uw = fx * vwx + fy * vwy;
    double disc = uw * uw - (vwx * vwx + vwy * vwy) + wtas * wtas;
    if (disc > 0) {
      double sg = uw + std::sqrt(disc);
      double psi = std::atan2(sg * fx - vwx, sg * fy - vwy) * R2D;
      double dth = (2 * D2R) / (wtas / turn_radius(wtas, BANK));
      double px = s * fx, py = s * fy;
      for (int i = 1; i <= 180; i++) {
        double pm = psi + d;
        double vx = wtas * std::sin(pm * D2R) + vwx, vy = wtas * std::cos(pm * D2R) + vwy;
        px += vx * dth; py += vy * dth;
        psi += d * 2;
        double la, lo; from_xy(lat0, lon0, px, py, &la, &lo);
        push_pt(res, la, lo);
        double gx = wtas * std::sin(psi * D2R) + vwx, gy = wtas * std::cos(psi * D2R) + vwy;
        double gtrk = std::atan2(gx, gy) * R2D;
        double bw = std::atan2(wx - px, wy - py) * R2D;
        if (turn_done(bw, gtrk, d)) { res->tlat = la; res->tlon = lo; res->dir = d; break; }
      }
      return;
    }
  }
  for (int i = 1; i <= 180; i++) {
    double h = trk + d * 2 * i;
    double qx, qy; rgt(h, &qx, &qy);
    double px = cx - d * R * qx, py = cy - d * R * qy;
    double la, lo; from_xy(lat0, lon0, px, py, &la, &lo);
    push_pt(res, la, lo);
    double bw = std::atan2(wx - px, wy - py) * R2D;
    if (turn_done(bw, h, d)) { res->tlat = la; res->tlon = lo; res->dir = d; break; }
  }
}
static void dto_fr_from_path(const DtoPath &g) {
  LN.fr_pt.id = "*PPOS*"; LN.fr_pt.lat = g.tlat; LN.fr_pt.lon = g.tlon; LN.fr_pt.cf = false;
  LN.fr_pt.arc_n = g.n; std::memcpy(LN.fr_pt.arc, g.pts, sizeof(double) * g.n);
  LN.has_fr_pt = true;
}
void lnav_dto(int uid, char dir) {
  if (!uid) return;
  cancel_hold(true);
  LN.mode = "FPL"; LN.hdg_sel = NIL; LN.has_pvor = false;
  int forced = dir == 'L' ? -1 : (dir == 'R' ? 1 : 0);
  static DtoPath g;
  dto_path(POS.lat, POS.lon, POS.trk, itp(uid)->w, turn_radius(std::fmax(POS.gs, 150), BANK), forced, true, &g);
  static Pt p;
  p.id = "*PPOS*"; p.lat = g.tlat; p.lon = g.tlon; p.cf = false; p.arc_n = g.n; std::memcpy(p.arc, g.pts, sizeof(double) * g.n);
  lnav_set_leg_pt(&p, uid, "DTO");
  LN.dto_dir = g.dir > 0 ? 'R' : (g.dir < 0 ? 'L' : 0);
  LN.dto_live = LN.dto_dir != 0;
  LN.dto_redraw = 0;
  if (has(g.straight) && LN.dto_dir) { LN.dto_hold.has = true; LN.dto_hold.trk = POS.trk; LN.dto_hold.lat = POS.lat; LN.dto_hold.lon = POS.lon; LN.dto_hold.s = g.straight; }
  DBG_seq++;
}
void lnav_dto_new(const Wpt &w, char dir) {
  int pos = to_index(); if (!pos) pos = FPL.n + 1;
  if (pos <= FPL.n && IT(pos).proc == "ORIG") pos++;
  Item it = item_wpt(w); it.via = "DIR";
  int uid = it.uid;
  fpl_insert(pos, it);
  fpl_insert(pos + 1, item_disc("*NO LINK*"));
  fpl_changed(F("DTO new wpt %s", w.id.c()));
  lnav_dto(uid, dir);
}

void lnav_cmd_hdg(double hdg, char dir) {
  LN.mode = "HDG"; LN.hdg_sel = norm360(hdg); LN.hdg_dir = dir;
  dlog(1, "CMD HDG %03d %c", (int)std::floor(LN.hdg_sel), dir ? dir : '-');
}
bool lnav_hdg_icpt_possible(double hdg_mag) {
  if (!LN.to_it || isnil(hdg_mag)) return false;
  Wpt A; if (!leg_from(&A)) return false;
  const Wpt &B = TO()->w;
  double x; gc_xtk(A.lat, A.lon, B.lat, B.lon, POS.lat, POS.lon, &x, nullptr, nullptr);
  double d = norm180(hdg_mag + POS.magvar - gc_brg(A.lat, A.lon, B.lat, B.lon));
  if (std::fabs(d) < 3 || std::fabs(d) > 150) return std::fabs(x) < 0.3 && std::fabs(d) < 90;
  return (x > 0 && d < 0) || (x < 0 && d > 0);
}
void lnav_set_icpt(bool on) { LN.hdg_icpt = on; dlog(1, "HDG mode %s", on ? "INTERCEPT" : "HDG SEL"); }
static void hdg_icpt_check(double gs) {
  if (!(LN.hdg_icpt && LN.to_it && has(LN.hdg_sel))) return;
  if (!lnav_hdg_icpt_possible(LN.hdg_sel)) { if (!LN.noicpt_msg) { LN.noicpt_msg = true; msg_add("NO INTERCEPT", 1); } }
  else LN.noicpt_msg = false;
  Wpt A; if (!leg_from(&A)) return;
  const Wpt B = TO()->w;
  double x; gc_xtk(A.lat, A.lon, B.lat, B.lon, POS.lat, POS.lon, &x, nullptr, nullptr);
  double ang = std::fabs(norm180(POS.trk - gc_brg(A.lat, A.lon, B.lat, B.lon)));
  double cap = turn_radius(std::fmax(gs, 120), BANK) * (1 - std::cos(std::fmin(ang, 90) * D2R)) + 0.05;
  if (std::fabs(x) <= cap && lnav_hdg_icpt_possible(POS.trk_mag)) {
    LN.mode = "FPL"; LN.hdg_sel = NIL; LN.hdg_dir = 0; LN.hdg_icpt = false; LN.icpt_done = true;
    dlog(1, "HDG INTERCEPT: leg %s captured (xtk %.2f)", B.id.empty() ? "?" : B.id.c(), x);
  }
}
void lnav_cancel_hdg() {
  LN.hdg_icpt = false;
  if (LN.mode == "HDG") { LN.mode = LN.to_it ? "FPL" : "NONE"; LN.hdg_sel = NIL; dlog(1, "CMD HDG cancelled"); }
}
void lnav_pvor(const Wpt &w, double crs_mag, bool inbound) {
  double ct = norm360(crs_mag + magvar_at(w.lat, w.lon));
  LN.pvor.w = w; LN.pvor.crs = crs_mag; LN.pvor.crs_true = ct; LN.pvor.inbound = inbound; LN.has_pvor = true;
  LN.mode = "PVOR";
  dlog(1, "PVOR %s %03d %s", w.id.c(), (int)std::floor(crs_mag), inbound ? "INBD" : "OUTBD");
}
void lnav_cancel_pvor() { if (LN.mode == "PVOR") { LN.has_pvor = false; LN.mode = LN.to_it ? "FPL" : "NONE"; } }
void lnav_set_offset(double nm) { LN.offset = nm; dlog(1, "SXTK offset %.1f NM", nm); }

// ---------------------------------------------------------------- holding
void arm_hold(Hold h) {
  if (!h.id) h.id = ++hold_seq;
  h.inbd_true = norm360(h.inbd + magvar_at(h.fix.lat, h.fix.lon));
  h.armed = true; h.active = false; h.phase = "ARMED"; h.exit = false;
  LN.hold = h; LN.has_hold = true;
  hold_item_insert(LN.hold);
  fpl_changed("hold line");
  dlog(1, "HOLD armed at %s inbd %03d %c leg %g entry %s", h.fix.id.c(), (int)std::floor(h.inbd), h.turn, has(h.leg_nm) ? h.leg_nm : h.leg_min, h.entry.c());
}
void cancel_hold(bool silent) {
  if (LN.has_hold) {
    if (!silent) dlog(1, "HOLD cancelled at %s", LN.hold.fix.id.c());
    hold_item_remove(LN.hold.id);
    LN.has_hold = false;
    if (LN.mode == "HOLD") LN.mode = LN.to_it ? "FPL" : "NONE";
  }
}
void exit_hold() { if (LN.has_hold && LN.hold.active) { LN.hold.exit = true; dlog(1, "HOLD exit requested"); } }

static const char *hold_entry_type(const char *entry, double inbd_true, char turn, double trk) {
  if (entry[0] && std::strcmp(entry, "AUTO")) return entry;
  double out = inbd_true + 180;
  double rel = norm180(trk - out);
  double rel_hs = turn == 'R' ? -rel : rel;
  if (rel_hs > 0 && rel_hs <= 70) return "TEARDROP";
  if (rel_hs <= 0 && rel_hs >= -110) return "PARALLEL";
  return "DIRECT";
}
static void line_guid(double x0, double y0, double x1, double y1, double x, double y, double *xtk, double *dtk, double *along, double *len) {
  double dx = x1 - x0, dy = y1 - y0;
  double l = std::sqrt(dx * dx + dy * dy);
  if (l < 1e-6) { *xtk = 0; *dtk = 0; *along = 0; *len = 0; return; }
  double ux = dx / l, uy = dy / l;
  double px = x - x0, py = y - y0;
  *along = px * ux + py * uy;
  *xtk = px * uy - py * ux;
  *dtk = norm360(std::atan2(ux, uy) * R2D);
  *len = l;
}
static void arc_guid(double cx, double cy, double r, int dir, double x, double y, double *xtk, double *dtk, double *brg) {
  double px = x - cx, py = y - cy;
  double d = std::sqrt(px * px + py * py);
  double b = norm360(std::atan2(px, py) * R2D);
  *xtk = -dir * (d - r); *dtk = norm360(b + dir * 90); *brg = b;
}
const char *lnav_hold_entry(const Hold *h, double *trk_out) {
  if (!h) return "AUTO";
  double ib = has(h->inbd_true) ? h->inbd_true : norm360(h->inbd + magvar_at(h->fix.lat, h->fix.lon));
  double trk = gc_dist(POS.lat, POS.lon, h->fix.lat, h->fix.lon) > 0.5 ? gc_brg(POS.lat, POS.lon, h->fix.lat, h->fix.lon) : POS.trk;
  if (trk_out) *trk_out = trk;
  return hold_entry_type("AUTO", ib, h->turn, trk);
}
void hold_dims(double inbd_true, double leg_nm, double leg_min, double gs, double *R, double *L) {
  double tas = POS.tas, ws = POS.wind_spd, wd = POS.wind_dir;
  double gmax = gs, gin = gs;
  if (tas > 100 && ws >= 1) {
    double wx = -ws * std::sin(wd * D2R), wy = -ws * std::cos(wd * D2R);
    double ux = std::sin(inbd_true * D2R), uy = std::cos(inbd_true * D2R);
    double along = ux * wx + uy * wy, cross = ux * wy - uy * wx;
    gmax = tas + ws;
    gin = along + std::sqrt(std::fmax(0, tas * tas - cross * cross));
  }
  *R = turn_radius(gmax, HOLD_EFF);
  *L = has(leg_nm) ? leg_nm : (has(leg_min) ? leg_min : 1) * std::fmax(gin, 150) / 60;
}
static void hold_geom(Hold &h, double gs) { hold_dims(h.inbd_true, h.leg_nm, h.leg_min, gs, &h.R, &h.L); }

// returns false when no guidance (TO_FIX / done)
static bool hold_update(Hold &h, double gs, double *oxtk, double *odtk, double *off, double *oR) {
  double la0 = h.fix.lat, lo0 = h.fix.lon;
  double x, y; to_xy(la0, lo0, POS.lat, POS.lon, &x, &y);
  double I = h.inbd_true * D2R;
  double ux = std::sin(I), uy = std::cos(I);
  int sg = h.turn == 'R' ? 1 : -1;
  double sx = sg * uy, sy = -sg * ux;
  if (!(has(h.R) && has(h.L))) hold_geom(h, gs);
  double R = h.R, L = h.L;
  double lead_nm = gs * HOLD_LEAD_S / 3600;
  int dirh = sg;
  double xtk = 0, dtk = h.inbd_true, along = 0, len = 0, ff = 0;
  const char *ph = h.phase.c();
  auto is = [&](const char *p) { return !std::strcmp(ph, p); };
  if (is("ARMED") || is("TO_FIX")) { h.phase = "TO_FIX"; return false; }
  else if (is("INBD")) {
    line_guid(-ux * L, -uy * L, 0, 0, x, y, &xtk, &dtk, &along, &len);
    if (along >= len - std::fmax(0.02, lead_nm)) {
      if (h.exit) { h.done = true; return false; }
      if (h.term == "HA" && has(h.alt) && POS.alt >= h.alt - 100) { h.done = true; return false; }
      h.phase = "TURN1"; h.circuits++;
      hold_geom(h, gs);
    }
  } else if (is("TURN1")) {
    double cx = sx * R, cy = sy * R, b;
    arc_guid(cx, cy, R, dirh, x, y, &xtk, &dtk, &b);
    ff = dirh * std::atan(std::pow(gs * 0.514444, 2) / (G * R * 1852)) * R2D;
    double b_start = norm360(std::atan2(-sx, -sy) * R2D);
    double prog = dirh > 0 ? norm360(b - b_start) : norm360(b_start - b);
    if (prog >= 174 && prog < 300) h.phase = "OUTBD";
  } else if (is("OUTBD")) {
    line_guid(sx * 2 * R, sy * 2 * R, sx * 2 * R - ux * L, sy * 2 * R - uy * L, x, y, &xtk, &dtk, &along, &len);
    if (along >= len - lead_nm) h.phase = "TURN2";
  } else if (is("TURN2")) {
    double cx = sx * R - ux * L, cy = sy * R - uy * L, b;
    arc_guid(cx, cy, R, dirh, x, y, &xtk, &dtk, &b);
    ff = dirh * std::atan(std::pow(gs * 0.514444, 2) / (G * R * 1852)) * R2D;
    double b_start = norm360(std::atan2(sx * 2 * R - ux * L - cx, sy * 2 * R - uy * L - cy) * R2D);
    double prog = dirh > 0 ? norm360(b - b_start) : norm360(b_start - b);
    if (prog >= 174 && prog < 300) h.phase = "INBD";
  } else if (is("P_OUT")) {
    double Lp = L + R;
    line_guid(0, 0, -ux * Lp, -uy * Lp, x, y, &xtk, &dtk, &along, &len);
    if (along >= len) { h.phase = "P_BACK"; h.force = -sg; }
  } else if (is("P_BACK")) {
    double tgt = norm360(h.inbd_true - sg * 45);
    xtk = 0; dtk = tgt;
    if (std::fabs(norm180(POS.trk - tgt)) < 10) { h.force = 0; h.phase = "INBD"; }
  } else if (is("T_OUT")) {
    double c = I + 3.14159265358979323846 - sg * 30 * D2R;
    line_guid(0, 0, std::sin(c) * L, std::cos(c) * L, x, y, &xtk, &dtk, &along, &len);
    if (along >= len) { h.phase = "T_BACK"; h.force = sg; }
  } else if (is("T_BACK")) {
    line_guid(-ux * L * 1.5, -uy * L * 1.5, 0, 0, x, y, &xtk, &dtk, &along, &len);
    if (std::fabs(norm180(POS.trk - h.inbd_true)) < 45) { h.force = 0; h.phase = "INBD"; }
  }
  *oxtk = xtk; *odtk = dtk; *off = ff; *oR = R;
  return true;
}
static void hold_enter(Hold &h) {
  h.active = true; h.armed = false; h.circuits = 0;
  hold_geom(h, POS.gs);
  const char *e = hold_entry_type(h.entry.c(), h.inbd_true, h.turn, POS.trk);
  h.entry_used = e;
  if (h.term == "HF") h.exit = true;
  if (!std::strcmp(e, "PARALLEL")) h.phase = "P_OUT";
  else if (!std::strcmp(e, "TEARDROP")) h.phase = "T_OUT";
  else if (std::fabs(norm180(POS.trk - h.inbd_true)) > 70) h.phase = "OUTBD";
  else h.phase = "TURN1";
  LN.mode = "HOLD";
  dlog(1, "HOLD entered at %s, entry %s (trk %.0f inbd %.0f true)", h.fix.id.c(), e, POS.trk, h.inbd_true);
}

// ---------------------------------------------------------------- guidance
static Turn make_turn(const Wpt &B, double cin, double cout, double R, double lead) {
  double d = norm180(cout - cin);
  int dir = d > 0 ? 1 : -1;
  if (isnil(lead)) lead = R * std::tan(std::fabs(d) / 2 * D2R);
  double t1la, t1lo; gc_dest(B.lat, B.lon, norm360(cin + 180), lead, &t1la, &t1lo);
  Turn T;
  gc_dest(t1la, t1lo, norm360(cin + dir * 90), R, &T.c.lat, &T.c.lon);
  T.r = R; T.dir = dir > 0 ? 'R' : 'L'; T.d = dir; T.b1 = norm360(cin - dir * 90); T.sweep = std::fabs(d); T.cout = cout;
  return T;
}
static double roll_lead_s(double bank) { return std::fabs(bank) / ROLL_RATE / 2 + ROLL_LAG; }
double turn_gs(double cin, double cout, double gs) {
  double tas = POS.tas, ws = POS.wind_spd, wd = POS.wind_dir;
  if (ws < 3 || tas < 100) return gs;
  double wx = -ws * std::sin(wd * D2R), wy = -ws * std::cos(wd * D2R);
  double ux = std::sin(cin * D2R), uy = std::cos(cin * D2R);
  double along = ux * wx + uy * wy, cross = ux * wy - uy * wx;
  double tas_e = std::sqrt(std::pow(gs - along, 2) + cross * cross);
  double d = norm180(cout - cin);
  int n = (int)std::fmax(1, std::ceil(std::fabs(d) / 10));
  double best = gs;
  for (int k = 0; k <= n; k++) {
    double th = (cin + d * k / n) * D2R;
    double vx = std::sin(th), vy = std::cos(th);
    double a = vx * wx + vy * wy, c = vx * wy - vy * wx;
    double disc = tas_e * tas_e - c * c;
    if (disc > 0) best = std::fmax(best, a + std::sqrt(disc));
  }
  return best;
}
void flyby_geom_wind(double d_abs, double cin, double cout, double gs, double bank, double avail_in, double len_out, double *lead, double *r, bool *big, double *Ru) {
  double Rw = turn_radius(turn_gs(cin, cout, gs), bank);
  flyby_geom(d_abs, Rw, avail_in, len_out, lead, r, big);
  if (!*big) { *Ru = Rw; return; }
  double R0 = turn_radius(gs, bank);
  flyby_geom(d_abs, R0, avail_in, len_out, lead, r, big);
  *Ru = R0;
}
static double intercept(double xtk_nm, double gs, double maxa) {
  double L = clamp(gs * 0.514444 * 15, 1500, 5000) / 1852;
  return clamp(-std::atan(xtk_nm / L) * R2D, -maxa, maxa);
}
static double roll_law(double dtk_true, double xtk_nm, double ff, double gs) {
  double icpt = intercept(xtk_nm, gs, 45);
  double err = norm180(dtk_true + icpt - POS.trk);
  LN.icpt = icpt;
  double roll = ff + 1.2 * err;
  return absu_inv(clamp(roll, -25, 25));
}
static void seq_to_next(const char *why) {
  int ti = to_index();
  if (!ti) return;
  int blk = 0;
  int j = next_wpt(ti, &blk);
  int B = LN.to_it;
  if (j) { lnav_set_leg_item(B, IT(j).uid, why); DBG_seq++; }
  else {
    LN.dr = true; LN.dr_trk = LN.dtk_true; LN.fr_it = B; LN.has_fr_pt = false; LN.to_it = 0;
    msg_add("CURRENT LEG EXTENDED", 1);
    dlog(1, "LNAV: no TO after %s (%s), holding track %.0f", itp(B)->w.id.c(), blk ? IT(blk).label.c() : "end", nz(LN.dr_trk));
  }
}

void lnav_update(double dt) {
  double gs = std::fmax(POS.gs, 1);
  LN.last_dt = dt;
  if (dt > 0 && has(LN.trk_prev)) {
    double r = norm180(POS.trk - LN.trk_prev) / dt;
    LN.trk_rate = nz(LN.trk_rate) + (r - nz(LN.trk_rate)) * std::fmin(1, dt / 0.6);
  }
  LN.trk_prev = POS.trk;
  LN.valid = false;
  LN.ff = 0;
  double roll = 0, xtk = 0, dtk = POS.trk;
  bool alert = false;
  if (!PWR.on || !POS.valid) { LN.roll = 0; return; }

  // procedural hold at the TO waypoint: armed automatically
  Item *pit = TO();
  if (pit && pit->hold.has && pit->hold.pub && !LN.has_hold && !pit->hold_done && !(LN.mode == "HDG") && !POS.on_ground) {
    const HoldDef &ph = pit->hold;
    Hold h; h.fix = pit->w; h.inbd = nz(ph.inbd_mag); h.turn = ph.turn ? ph.turn : 'R'; h.leg_nm = ph.leg_nm; h.leg_min = ph.leg_min; h.entry = "AUTO";
    h.term = ph.term.empty() ? "HM" : ph.term.c(); h.alt = pit->alt.has() ? pit->alt.a1 : NIL; h.proc_it = pit->uid; h.pub = true;
    arm_hold(h);
  }
  Hold *h = LN.has_hold ? &LN.hold : nullptr;
  if (h && h->armed && has(h->inbd_true)) hold_geom(*h, gs);
  if (h && h->armed && !h->hgs_msg && gs > 60) {
    double dd = gc_dist(POS.lat, POS.lon, h->fix.lat, h->fix.lon);
    double lim = POS.alt < 14000 ? 250 : (POS.alt < 20000 ? 260 : 285);
    if (dd / gs * 60 < 3 && gs > lim) { h->hgs_msg = true; msg_add("HIGH GNDSPD FOR HOLDING", 1); }
  }
  if (h && h->armed && LN.to_it && TO()->w.id == h->fix.id) {
    double d = gc_dist(POS.lat, POS.lon, h->fix.lat, h->fix.lon);
    if (d < std::fmax(0.4, gs / 3600 * 3)) hold_enter(*h);
  }

  if (LN.mode == "HDG") {
    double err = norm180(LN.hdg_sel - POS.hdg_mag);
    if (LN.hdg_dir && std::fabs(err) > 25) {
      roll = (LN.hdg_dir == 'R' ? 1 : -1) * BANK;
      if ((LN.hdg_dir == 'R' && err > 0 && err < 25) || (LN.hdg_dir == 'L' && err < 0 && err > -25)) LN.hdg_dir = 0;
    } else {
      LN.hdg_dir = 0;
      roll = clamp(1.2 * err, -BANK, BANK);
    }
    dtk = norm360(LN.hdg_sel + POS.magvar); xtk = 0;
    LN.valid = true;
    hdg_icpt_check(gs);
  } else if (LN.mode == "HOLD" && h && h->active) {
    double hx, hd, hff, R;
    bool g = hold_update(*h, gs, &hx, &hd, &hff, &R);
    if (h->done) {
      dlog(1, "HOLD exited at %s after %d circuits", h->fix.id.c(), h->circuits);
      if (h->proc_it) { int k = fpl_index(h->proc_it); if (k) IT(k).hold_done = true; else itp(h->proc_it)->hold_done = true; }
      S16 fixid = h->fix.id;
      hold_item_remove(h->id);
      LN.has_hold = false; LN.mode = "FPL";
      if (LN.to_it && TO()->w.id == fixid) seq_to_next("hold exit");
    } else if (g) {
      LN.ff = hff;
      xtk = hx; dtk = hd;
      if (h->force) {
        double err = norm180(dtk - POS.trk);
        if ((h->force > 0 && err < -10) || (h->force < 0 && err > 10) || std::fabs(err) > 120) roll = h->force * HOLD_BANK;
        else roll = roll_law(dtk, xtk, hff, gs);
      } else roll = roll_law(dtk, xtk, hff, gs);
      LN.valid = true;
    } else LN.mode = "FPL";
  } else if (LN.mode == "PVOR" && LN.has_pvor) {
    const Pvor &p = LN.pvor;
    double Alat, Alon, Blat, Blon;
    if (p.inbound) { gc_dest(p.w.lat, p.w.lon, norm360(p.crs_true + 180), 200, &Alat, &Alon); Blat = p.w.lat; Blon = p.w.lon; }
    else { Alat = p.w.lat; Alon = p.w.lon; gc_dest(p.w.lat, p.w.lon, p.crs_true, 200, &Blat, &Blon); }
    double x, at, len; gc_xtk(Alat, Alon, Blat, Blon, POS.lat, POS.lon, &x, &at, &len);
    xtk = x - LN.offset;
    double pla, plo; gc_dest(Alat, Alon, gc_brg(Alat, Alon, Blat, Blon), std::fmax(0, at), &pla, &plo);
    dtk = gc_brg(pla, plo, Blat, Blon);
    roll = roll_law(dtk, xtk, 0, gs);
    LN.dist_to = gc_dist(POS.lat, POS.lon, p.w.lat, p.w.lon);
    LN.valid = true;
  } else if (LN.dr) {
    dtk = has(LN.dr_trk) ? LN.dr_trk : POS.trk; xtk = 0;
    roll = clamp(1.2 * norm180(dtk - POS.trk), -BANK, BANK);
    LN.valid = true;
  } else if (LN.to_it) {
    LN.mode = "FPL";
    if (LN.ovfly_dct) {
      if (LN.fr_it || !LN.has_fr_pt || LN.ovfly_dct != LN.to_it || LN.dto_dir) LN.ovfly_dct = 0;
      else {
        double brg = gc_brg(POS.lat, POS.lon, TO()->w.lat, TO()->w.lon);
        if (std::fabs(norm180(brg - POS.trk)) < 2) LN.ovfly_dct = 0;
        else set_fr_ppos(POS.lat, POS.lon);
      }
    }
    if (TO()->icpt && !LN.has_turn) icpt_live(LN.to_it);
    Wpt A; const Wpt B = TO()->w;
    if (!leg_from(&A)) { set_fr_ppos(POS.lat, POS.lon); A = Wpt(); A.id = "*PPOS*"; A.lat = POS.lat; A.lon = POS.lon; }
    double ff = 0, x = 0, at = 0, len = 0;
    const Arc arc = TO()->arc;
    if (LN.has_turn) {
      const Turn &T = LN.turn;
      double cx, cy; to_xy(T.c.lat, T.c.lon, POS.lat, POS.lon, &cx, &cy);
      double ax, ad, b; arc_guid(0, 0, T.r, T.d, cx, cy, &ax, &ad, &b);
      double prog = T.d > 0 ? norm360(b - T.b1) : norm360(T.b1 - b);
      if (prog > 300) prog -= 360;
      ff = T.d * std::atan(std::pow(gs * 0.514444, 2) / (G * T.r * 1852)) * R2D;
      x = ax - LN.offset; dtk = ad;
      double out_lead = (gs * 0.514444 / (T.r * 1852)) * R2D * roll_lead_s(ff);
      if (prog >= T.sweep - std::fmax(1, out_lead) || (std::fabs(norm180(POS.trk - T.cout)) < 3 && prog > T.sweep * 0.5)) LN.has_turn = false;
      double x2; gc_xtk(A.lat, A.lon, B.lat, B.lon, POS.lat, POS.lon, &x2, &at, &len);
      LN.dist_to = gc_dist(POS.lat, POS.lon, B.lat, B.lon);
    } else if (arc.has) {
      double cx, cy; to_xy(arc.c.lat, arc.c.lon, POS.lat, POS.lon, &cx, &cy);
      int d = arc.dir == 'L' ? -1 : 1;
      double ax, ad, b; arc_guid(0, 0, arc.r, d, cx, cy, &ax, &ad, &b);
      double b1 = gc_brg(arc.c.lat, arc.c.lon, A.lat, A.lon);
      double b2 = gc_brg(arc.c.lat, arc.c.lon, B.lat, B.lon);
      double sweep = d > 0 ? norm360(b2 - b1) : norm360(b1 - b2);
      double prog = d > 0 ? norm360(b - b1) : norm360(b1 - b);
      if (prog > 300) prog -= 360;
      ff = d * std::atan(std::pow(gs * 0.514444, 2) / (G * arc.r * 1852)) * R2D;
      if (std::fabs(ff) > 25 && LN.rf_msg != LN.to_it) { LN.rf_msg = LN.to_it; msg_add("RADIUS REQ EXCESS BANK", 1); }
      x = ax - LN.offset; dtk = ad;
      len = sweep * D2R * arc.r; at = prog * D2R * arc.r;
      LN.dist_to = std::fmax(0, len - at);
    } else {
      gc_xtk(A.lat, A.lon, B.lat, B.lon, POS.lat, POS.lon, &x, &at, &len);
      x -= LN.offset;
      double rem = len - at;
      if (rem > 0.05) {
        double pla, plo; gc_dest(A.lat, A.lon, gc_brg(A.lat, A.lon, B.lat, B.lon), std::fmax(0, at), &pla, &plo);
        dtk = gc_brg(pla, plo, B.lat, B.lon);
      } else dtk = norm360(gc_brg(B.lat, B.lon, A.lat, A.lon) + 180);
      LN.dist_to = gc_dist(POS.lat, POS.lon, B.lat, B.lon);
    }
    xtk = x;
    LN.atk = at; LN.leg_len = len;
    bool dh = LN.dto_dir && LN.dto_hold.has;
    if (dh && gc_dist(LN.dto_hold.lat, LN.dto_hold.lon, POS.lat, POS.lon) >= LN.dto_hold.s) { LN.dto_hold.has = false; dh = false; }
    double live_roll = NIL;
    if (LN.dto_dir && LN.dto_live && !dh) {
      int d = LN.dto_dir == 'R' ? 1 : -1;
      double brg = gc_brg(POS.lat, POS.lon, B.lat, B.lon);
      double e = norm180(brg - POS.trk);
      double rem_t = d > 0 ? norm360(brg - POS.trk) : norm360(POS.trk - brg);
      if (rem_t > 330) rem_t -= 360;
      double rate = nz(LN.trk_rate);
      if ((std::fabs(e) < 1.5 && std::fabs(rate) < 0.8) || std::fabs(e) < 0.4) {
        LN.dto_dir = 0; LN.dto_live = false;
        set_fr_ppos(POS.lat, POS.lon);
        dtk = brg; xtk = 0;
        live_roll = roll_law(brg, 0, 0, gs);
      } else {
        double cmax = absu_inv(BANK);
        dtk = brg; xtk = 0;
        if (rem_t > 90) live_roll = d * cmax;
        else {
          double dist = std::fmax(gc_dist(POS.lat, POS.lon, B.lat, B.lon), 0.3);
          double w_brg = (gs / 3600) * std::sin(e * D2R) / dist * R2D;
          double w_cmd = w_brg + (e - rate * DTO_LEAD_S) / 8;
          double v = std::fmax(POS.tas > 0 ? POS.tas : gs, 100) * 0.514444;
          double bank = std::atan(v * w_cmd * D2R / G) * R2D;
          live_roll = absu_inv(clamp(bank, -BANK, BANK));
        }
        LN.dto_redraw += LN.last_dt;
        if (LN.dto_redraw >= 1) {
          LN.dto_redraw = 0;
          static DtoPath g;
          dto_path(POS.lat, POS.lon, POS.trk, B, turn_radius(std::fmax(POS.gs, 150), BANK), d, true, &g);
          dto_fr_from_path(g);
          if (has(g.straight)) { LN.dto_hold.has = true; LN.dto_hold.trk = POS.trk; LN.dto_hold.lat = POS.lat; LN.dto_hold.lon = POS.lon; LN.dto_hold.s = g.straight; }
        }
      }
    } else if (LN.dto_dir && !dh) {
      double err = norm180(dtk - POS.trk);
      double eb = norm180(gc_brg(POS.lat, POS.lon, B.lat, B.lon) - POS.trk);
      if (std::fabs(err) < 30 && (LN.dto_big || std::fabs(eb) < 60)) { LN.dto_dir = 0; LN.dto_big = false; }
    }
    if (dh) roll = clamp(1.2 * norm180(LN.dto_hold.trk - POS.trk), -BANK, BANK);
    else if (has(live_roll)) roll = live_roll;
    else if (LN.dto_dir) roll = (LN.dto_dir == 'R' ? 1 : -1) * absu_inv(BANK);
    else roll = roll_law(dtk, xtk, ff, gs);
    const Item *pl = TO();
    if (has(pl->crs) && (is_hdg_leg(pl->leg.c()) || pl->leg == "CI") && !LN.has_turn && !LN.dto_dir && !dh && isnil(live_roll) && LN.mode == "FPL") {
      bool hdg = is_hdg_leg(pl->leg.c());
      double cur = hdg ? POS.hdg_mag : POS.trk;
      double tgt = hdg ? pl->crs : norm360(pl->crs + magvar_at(POS.lat, POS.lon));
      double d = turn_delta(cur, tgt, pl);
      roll = absu_inv(std::fabs(d) > 25 ? (d > 0 ? BANK : -BANK) : clamp(1.2 * d, -BANK, BANK));
      xtk = 0; ff = 0;
      dtk = hdg ? norm360(pl->crs + POS.magvar) : tgt;
    }
    LN.ff = ff;
    LN.valid = true;

    // sequencing / turn anticipation
    if (!LN.has_turn && LN.to_it) {
      int ti = to_index();
      int j = ti ? next_wpt(ti) : 0;
      double rem = len - at;
      double lead = 0, tr = NIL; bool big = false;
      double cin = norm360(gc_brg(B.lat, B.lon, A.lat, A.lon) + 180);
      if (arc.has) cin = norm360(gc_brg(arc.c.lat, arc.c.lon, B.lat, B.lon) + (arc.dir == 'L' ? -90 : 90));
      double cout = NIL, dsg = 0;
      bool hold_here = LN.has_hold && LN.hold.armed && LN.hold.fix.id == B.id;
      const Item *to = TO();
      if (j && !to->ovfly && !hold_here && !to->has_cond) {
        const Item &N = IT(j);
        if (N.arc.has) cout = norm360(gc_brg(N.arc.c.lat, N.arc.c.lon, B.lat, B.lon) + (N.arc.dir == 'L' ? -90 : 90));
        else { double ct = cf_true(&N); cout = has(ct) ? ct : gc_brg(B.lat, B.lon, N.w.lat, N.w.lon); }
        dsg = turn_delta(cin, cout, &N);
        double dch = std::fabs(dsg);
        if (dch > 1) { double ru; flyby_geom_wind(dch, cin, cout, gs, BANK, len - LN.in_lead, gc_dist(B.lat, B.lon, N.w.lat, N.w.lon), &lead, &tr, &big, &ru); }
      }
      LN.lead = lead;
      double antic = 0;
      if (lead > 0.05 && has(tr) && !big) {
        double phi = std::atan(std::pow(gs * 0.514444, 2) / (G * tr * 1852)) * R2D;
        antic = gs / 3600 * roll_lead_s(phi);
      }
      bool passed = rem <= lead + antic || rem < 0.02 || LN.dist_to < 0.05;
      double alt_term = to->has_cond ? to->cond_alt : NIL;
      if (has(alt_term)) passed = POS.alt >= alt_term - 30;
      if (to->icpt && !LN.icpt_ok) { Wpt nn; double lc; if (icpt_line(FPL.items, FPL.n, ti, &nn, &lc, nullptr)) passed = false; }
      alert = isnil(alt_term) && (rem - lead) / gs * 3600 < 20 && (j != 0 || hold_here);
      if (isnil(alt_term) && (rem - lead) / gs * 3600 < 15 && LN.alert_msg != LN.to_it) {
        LN.alert_msg = LN.to_it;
        if (j || hold_here) msg_add("WAYPOINT ALERT", 1); else msg_add("NEXT LEG UNDEFINED", 1);
      }
      if (LN.dto_dir && LN.dist_to > 0.3) passed = false;
      if (passed && !hold_here && (POS.gs > 50 || !POS.on_ground)) {
        bool has_t = false; Turn turn; char big_dir = 0;
        bool est = std::fabs(xtk) < 0.3 && rem > -0.3;
        if (lead > 0.05 && has(cout) && est) {
          if (big) big_dir = dsg > 0 ? 'R' : 'L';
          else { turn = make_turn(B, cin, cout, tr, lead); has_t = true; }
        }
        bool was_ovfly = to->ovfly;
        bool was_float = B.kind == "COND";
        seq_to_next(F("sequenced %s (rem %.2f lead %.2f%s)", B.id.c(), rem, lead, big ? " big turn" : ""));
        if (has_t && LN.to_it) { LN.turn = turn; LN.has_turn = true; LN.in_lead = lead; }
        if (big_dir && LN.to_it) { LN.dto_dir = big_dir; LN.dto_big = true; }
        double ct = LN.to_it ? cf_true(TO()) : NIL;
        if (has(ct) && !has_t && !big_dir) {
          double d;
          const char *mode = cf_entry(TO(), POS.lat, POS.lon, POS.trk, gs, &d);
          if (mode && !std::strcmp(mode, "DIRECT") && !LN.has_hold) lnav_dto(LN.to_it, d > 0 ? 'R' : 'L');
          else if (!mode || std::strcmp(mode, "INTERCEPT")) { LN.dto_dir = d > 0 ? 'R' : 'L'; LN.dto_big = true; }
          dlog(1, "LNAV: CF %s course %.0f mag, change %.0f, %s", TO()->w.id.c(), TO()->crs, d, mode ? mode : "nil");
        } else if (LN.to_it && TO()->leg == "DF" && was_float && !LN.has_hold) lnav_dto(LN.to_it, TO()->tdir);
        else if (was_ovfly && LN.to_it) { LN.fr_it = 0; set_fr_ppos(POS.lat, POS.lon); LN.ovfly_dct = LN.to_it; }
      }
    }
  } else LN.mode = "NONE";

  LN.xtk = xtk; LN.dtk_true = dtk;
  LN.dtk = norm360(dtk - POS.magvar);
  LN.roll = roll;
  LN.ete = LN.dist_to / gs * 60;
  double fs = 5;
  const Item *to = TO();
  if (LN.fs_man == 'E') fs = 5;
  else if (LN.fs_man == 'T') fs = 1;
  else if (LN.appr == 2) { double d = nz(appr_eoa_dist()); fs = clamp(d * 1852 * std::tan(2 * D2R) / 1852, 0.3, 1.0); }
  else if (LN.appr_missed) fs = 1;
  else if ((to && (to->proc == "SID" || to->proc == "STAR" || to->proc == "APP" || to->proc == "MAP")) || LN.appr == 1) fs = 1;
  LN.fs = fs;
  if (FMS_ID == fms_nav_id()) set(D_uns_wpt_alert, b2i(alert));
  lnav_outputs();
  dbg_set(0, mode_code(LN.mode.c())); dbg_set(1, to_index() ? to_index() : -1); dbg_set(2, xtk); dbg_set(3, LN.dtk); dbg_set(4, POS.trk_mag);
  dbg_set(5, roll); dbg_set(6, POS.gs); dbg_set(7, LN.dist_to); dbg_set(8, LN.has_turn ? LN.turn.d : 0);
  dbg_set(13, LN.offset); dbg_set(18, LN.lead); dbg_set(19, LN.leg_len); dbg_set(20, LN.atk); dbg_set(21, LN.icpt); dbg_set(22, LN.ff);
  dbg_set(23, POS.magvar); dbg_set(26, DBG_seq); dbg_set(27, LN.appr);
  static const char *HP[] = {"ARMED", "TO_FIX", "INBD", "TURN1", "OUTBD", "TURN2", "P_OUT", "P_BACK", "T_OUT", "T_BACK"};
  static const int HV[] = {1, 1, 2, 3, 4, 5, 6, 7, 8, 9};
  double hpv = 0;
  if (LN.has_hold) { hpv = -1; for (int i = 0; i < 10; i++) if (LN.hold.phase == HP[i]) hpv = HV[i]; }
  dbg_set(9, hpv);
}

void lnav_outputs() {
  if (FMS_ID != fms_nav_id()) return;
  bool valid = LN.valid && PWR.on;
  set(D_SC_GTN750_flag, b2i(!valid));
  set(D_uns_lnav_valid, b2i(valid));
  if (valid) {
    set(D_SC_GTN750_dtk, LN.dtk);
    set(D_SC_GTN750_dev, -LN.xtk * 1.852);
    set(D_SC_GTN750_hdef, clamp(-LN.xtk / (LN.fs / 2.5), -2.5, 2.5));
    set(D_SC_GTN750_roll, LN.roll);
    set(D_SC_GTN750_roll_valid, 1);
  } else {
    set(D_SC_GTN750_dev, 0); set(D_SC_GTN750_hdef, 0); set(D_SC_GTN750_roll, 0); set(D_SC_GTN750_roll_valid, 0);
  }
  set(D_uns_dtk, LN.dtk); set(D_uns_xtk_nm, LN.xtk); set(D_uns_roll_cmd, LN.roll); set(D_uns_to_dist_nm, LN.dist_to); set(D_uns_to_ete_min, LN.ete);
}

// ---------------------------------------------------------------- approach
static void appr_items(int *first, int *fafi, int *mapi, int *eoa) {
  *first = *fafi = *mapi = *eoa = 0;
  for (int k = 1; k <= FPL.n; k++) {
    const Item &it = IT(k);
    if (it.t == IT_WPT && it.proc == "APP" && !*first) *first = k;
    if (it.faf && !*fafi) *fafi = k;
    if (it.map && !*mapi) *mapi = k;
    if (it.t == IT_EOA && !*eoa) *eoa = k;
  }
}
bool appr_type_ok() {
  if (FPL.arr.app.empty()) return false;
  char t = FPL.arr.app.s[0];
  return t != 'I' && t != 'L' && t != 'B' && t != 'G';
}
double appr_eoa_dist() {
  int first, fafi, mapi, eoa; appr_items(&first, &fafi, &mapi, &eoa);
  double lat, lon;
  navdb::CifpRwy *r;
  if (mapi) { lat = IT(mapi).w.lat; lon = IT(mapi).w.lon; }
  else if (!FPL.arr.rwy.empty() && FPL.has_dest && get_runway(FPL.dest.id.c(), FPL.arr.rwy.c(), &r)) { lat = r->lat; lon = r->lon; }
  else if (FPL.has_dest) { lat = FPL.dest.lat; lon = FPL.dest.lon; }
  else return NIL;
  return gc_dist(POS.lat, POS.lon, lat, lon);
}
bool lnav_appr_avail() { double d = appr_eoa_dist(); return !FPL.arr.app.empty() && appr_type_ok() && has(d) && d < 50; }
static void appr_set(int n, const char *why) {
  if (LN.appr == n) return;
  LN.appr = n;
  static const char *NM[] = {"off", "armed", "active"};
  dlog(1, "APPROACH %s (%s)", NM[n], why ? why : "");
  if (n == 2) LN.appr_missed = false;
}
bool lnav_arm_appr() { if (lnav_appr_avail()) { LN.appr_missed = false; LN.fs_man = 0; appr_set(1, "ARM APPR"); return true; } return false; }
bool lnav_act_appr() {
  if (LN.appr != 1) return false;
  int first, fafi, mapi, eoa; appr_items(&first, &fafi, &mapi, &eoa);
  if (!first) return false;
  const Wpt A = IT(first).w;
  int j = next_wpt(first);
  double crs = j ? gc_brg(A.lat, A.lon, IT(j).w.lat, IT(j).w.lon) : POS.trk;
  static Pt p; p.id = "INBOUND"; p.cf = false; p.arc_n = 0;
  gc_dest(A.lat, A.lon, norm360(crs + 180), 15, &p.lat, &p.lon);
  lnav_set_leg_pt(&p, IT(first).uid, "ACT APPR");
  lnav_cmd_hdg(POS.hdg_mag, 0);
  appr_set(2, "ACT APPR");
  return true;
}
bool lnav_missed_appr(const char **err) {
  int first, fafi, mapi, eoa; appr_items(&first, &fafi, &mapi, &eoa);
  if (!eoa) { if (err) *err = "NO MISSED APPR"; return false; }
  IT(eoa).skip = true;
  appr_set(0, "MISSD APPR"); LN.appr_missed = true;
  if (LN.dr) {
    int j = next_wpt(eoa), pk = prev_wpt_index(eoa);
    if (j) {
      LN.dr = false;
      if (pk) lnav_set_leg_item(IT(pk).uid, IT(j).uid, "missed approach");
      else { static Pt p; p.id = "*PPOS*"; p.lat = POS.lat; p.lon = POS.lon; p.cf = false; p.arc_n = 0; lnav_set_leg_pt(&p, IT(j).uid, "missed approach"); }
    }
  }
  return true;
}
void appr_update() {
  if (FPL.arr.app.empty()) { if (LN.appr != 0) appr_set(0, "no approach"); return; }
  int first, fafi, mapi, eoa; appr_items(&first, &fafi, &mapi, &eoa);
  double d = appr_eoa_dist();
  int ti = to_index();
  if (LN.appr == 0 && !LN.appr_missed && has(d) && d < 30 && appr_type_ok()) appr_set(1, "auto 30 NM");
  if (LN.appr == 0 && !LN.appr_missed && first && ti == first && LN.dist_to < 3 && appr_type_ok() && !LN.appr_aval_msg) {
    LN.appr_aval_msg = true; msg_add("APPR ARM AVAIL", 1);
  }
  if (LN.appr == 1 && !(LN.mode == "HOLD") && ti && first && ti >= first) {
    int lead = fafi ? fafi : first;
    if (ti > lead || (ti == lead && LN.dist_to < 5 && std::fabs(LN.xtk) < 5) || (LN.has_fr_pt && LN.fr_pt.id == "*PPOS*")) appr_set(2, "inbound");
  }
  if (LN.appr == 2 && LN.mode == "HOLD") appr_set(1, "holding");
  const Item *to = LN.to_it ? TO() : nullptr;
  if ((LN.appr > 0 || LN.appr_missed) && to && !(to->proc == "APP") && !(to->proc == "MAP") && !(to->proc == "STAR") && !(LN.has_hold && LN.hold.active)) {
    if (LN.appr == 2 || LN.appr_missed) { appr_set(0, "left approach"); LN.appr_missed = false; }
  }
}

}  // namespace uns
}  // namespace avx
}  // namespace t154
