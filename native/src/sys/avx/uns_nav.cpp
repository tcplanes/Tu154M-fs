// Tu-154M native, AVX: UNS-1 uns_navdb.lua - the FMS's view of the navigation database (ident lookup with duplicates,
// nearest lists, airways, CIFP procedures / runways, published holds). The data itself (PRIVATE nav files) is in
// navdb.cpp; this file is the Lua API on top of it, same answers in the same order.
#include "uns_ctx.h"
#include <cstdlib>

namespace t154 {
namespace avx {
namespace uns {

PilotDb PILOT;
Wpt *pilot_find(const char *id) {
  for (int i = 0; i < PILOT.n; i++) if (PILOT.w[i].id == id) return &PILOT.w[i];
  return nullptr;
}

void navdb_tick() { navdb::tick(); }

static const char *kind_name(int k) {
  switch (k) { case navdb::K_FIX: return "FIX"; case navdb::K_NDB: return "NDB"; case navdb::K_VOR: return "VOR"; case navdb::K_DME: return "DME"; case navdb::K_APT: return "APT"; }
  return "FIX";
}
static void rec_to_wpt(const navdb::Rec *r, const char *id, Wpt *w) {
  *w = Wpt();
  w->id = id; w->lat = r->lat; w->lon = r->lon; w->region = r->region; w->kind = kind_name(r->kind); w->freq = r->freq;
  if (r->kind == navdb::K_FIX) { w->apt = r->apt; } else w->name = r->name;
}

bool get_airport(const char *icao, Wpt *out) {
  if (const Wpt *p = plt_airport(icao)) { *out = *p; return true; }   // pilot data base (uns_pilot.lua)
  int ref = navdb::find(nullptr, icao, nullptr, nullptr, nullptr, navdb::T_AIRPORT);
  if (ref < 0) return false;
  const navdb::Rec *r = navdb::rec(ref);
  if (!r || std::strcmp(r->id, icao) != 0) return false;
  *out = Wpt();
  out->id = icao; out->lat = r->lat; out->lon = r->lon; out->kind = "APT"; out->elev = r->elev_m * 3.28084; out->name = r->name ? r->name : "";
  return true;
}

// fallback before the index is ready: nearest X-Plane-style search (exact ident only)
static int xp_lookup(const char *id, const double *rlat, const double *rlon, Wpt *out, int max) {
  static const int TY[4] = {navdb::T_FIX, navdb::T_VOR, navdb::T_NDB, navdb::T_DME};
  static const char *KN[4] = {"FIX", "VOR", "NDB", "DME"};
  int n = 0;
  for (int t = 0; t < 4 && n < max; t++) {
    int ref = navdb::find(nullptr, id, rlat, rlon, nullptr, TY[t]);
    if (ref < 0) continue;
    const navdb::Rec *r = navdb::rec(ref);
    if (!r || std::strcmp(r->id, id) != 0) continue;
    Wpt &w = out[n++]; w = Wpt();
    w.id = id; w.lat = r->lat; w.lon = r->lon; w.kind = KN[t]; w.freq = r->freq; w.name = r->name ? r->name : "";
  }
  return n;
}

int lookup_ident(const char *id_in, const double *rlat, const double *rlon, const char *region, Wpt *out, int max) {
  char id[24]; int k = 0;
  for (; id_in[k] && k < 23; k++) id[k] = (char)((id_in[k] >= 'a' && id_in[k] <= 'z') ? id_in[k] - 32 : id_in[k]);
  id[k] = 0;
  int n = 0;
  { Wpt r; if (rdr_lookup(id, &r)) { if (max > 0) out[0] = r; return max > 0 ? 1 : 0; } }   // radar waypoints (uns_pages2.lua)
  if (Wpt *p = pilot_find(id)) if (n < max) out[n++] = *p;
  if (std::strlen(id) == 4) {
    bool alpha = true;
    for (int i = 0; i < 4; i++) if (!((id[i] >= 'A' && id[i] <= 'Z'))) alpha = false;
    Wpt a;
    if (alpha && n < max && get_airport(id, &a)) out[n++] = a;
  }
  if (navdb::idx_ready()) {
    static const navdb::Rec *recs[64];
    int m = navdb::lookup(id, recs, 64);
    for (int i = 0; i < m && n < max; i++) {
      if (region && region[0] && std::strcmp(recs[i]->region, region) != 0) continue;
      rec_to_wpt(recs[i], id, &out[n++]);
    }
  } else {
    n += xp_lookup(id, rlat, rlon, out + n, max - n);
  }
  if (rlat && rlon) {
    for (int i = 0; i < n; i++) out[i].d_ = gc_dist(*rlat, *rlon, out[i].lat, out[i].lon);
    for (int i = 1; i < n; i++) {   // stable insertion sort by distance
      Wpt t = out[i]; int j = i - 1;
      while (j >= 0 && out[j].d_ > t.d_) { out[j + 1] = out[j]; j--; }
      out[j + 1] = t;
    }
  }
  // pilot data base airports / alignment points first (uns_pilot.lua lookup_ident; a pilot airport found above is not doubled)
  for (int pass = 0; pass < 2; pass++) {
    const Wpt *p = pass == 0 ? plt_airport(id) : plt_align(id);
    if (!p || max <= 0) continue;
    bool dup = false;
    for (int i = 0; i < n; i++) if (out[i].id == p->id && out[i].lat == p->lat && out[i].lon == p->lon) { Wpt t = out[i]; for (int j = i; j > 0; j--) out[j] = out[j - 1]; out[0] = t; dup = true; break; }
    if (dup) continue;
    if (n >= max) n = max - 1;
    for (int j = n; j > 0; j--) out[j] = out[j - 1];
    out[0] = *p; n++;
  }
  return n;
}

bool find_wpt(const char *id, const double *rlat, const double *rlon, const char *region, Wpt *out, Wpt *list, int *nlist, int max) {
  static Wpt tmp[32];
  Wpt *L = list ? list : tmp; int mx = list ? max : 32;
  int n = lookup_ident(id, rlat, rlon, region, L, mx);
  if (n == 0 && region) n = lookup_ident(id, rlat, rlon, nullptr, L, mx);
  if (nlist) *nlist = n;
  if (n == 0) return false;
  if (out) *out = L[0];
  return true;
}

// nearest navaids / airports around a point (X-Plane search on a 5 x 5 sample grid)
int nearest_list(double lat, double lon, const int *kinds, int nk, double radius_nm, int max, Wpt *out) {
  static int seen[25 * 8];
  int ns = 0, n = 0;
  double step = radius_nm / 2.5;
  static Wpt buf[25 * 8];
  for (int dy = -2; dy <= 2; dy++)
    for (int dx = -2; dx <= 2; dx++) {
      double la, lo; from_xy(lat, lon, dx * step, dy * step, &la, &lo);
      for (int i = 0; i < nk; i++) {
        int ref = navdb::find(nullptr, nullptr, &la, &lo, nullptr, kinds[i]);
        if (ref < 0) continue;
        bool dup = false;
        for (int s = 0; s < ns; s++) if (seen[s] == ref) { dup = true; break; }
        if (dup) continue;
        if (ns < 25 * 8) seen[ns++] = ref;
        const navdb::Rec *r = navdb::rec(ref);
        double d = gc_dist(lat, lon, r->lat, r->lon);
        if (d <= radius_nm && r->id[0] && n < 25 * 8) {
          Wpt &w = buf[n++]; w = Wpt();
          int k = kinds[i];
          w.id = r->id; w.lat = r->lat; w.lon = r->lon;
          w.kind = (k == navdb::T_AIRPORT) ? "APT" : (k == navdb::T_VOR) ? "VOR" : (k == navdb::T_NDB) ? "NDB" : "FIX";
          w.freq = r->freq; w.name = r->name ? r->name : ""; w.d_ = d; w.elev = r->elev_m * 3.28084;
        }
      }
    }
  for (int i = 1; i < n; i++) { Wpt t = buf[i]; int j = i - 1; while (j >= 0 && buf[j].d_ > t.d_) { buf[j + 1] = buf[j]; j--; } buf[j + 1] = t; }
  if (max <= 0) max = 30;
  if (n > max) n = max;
  for (int i = 0; i < n; i++) out[i] = buf[i];
  return n;
}

// ---------------------------------------------------------------- airways
// fixes of airway `name` from fix a (previous waypoint) to fix b; waypoints excluding a. Breadth-first over the
// segment graph (pass 1 honours the direction restriction, pass 2 ignores it), as uns_navdb.lua airway_path.
int airway_path(const char *name, const Wpt &a, const char *b, Wpt *out, int max, const char **err) {
  static const navdb::AwySeg *segs[2000];
  int ns = navdb::airway_segments(name, segs, 2000);
  if (ns == 0) { *err = "AIRWAY NOT FOUND"; return -1; }
  // nodes "id region"
  struct Node { char id[8], reg[4]; int adj[8]; int nadj; int prev; };
  static Node nodes[2048];
  static char errbuf[64];
  for (int pass = 1; pass <= 2; pass++) {
    int nn = 0;
    auto node = [&](const char *id, const char *reg) {
      for (int i = 0; i < nn; i++) if (!std::strcmp(nodes[i].id, id) && !std::strcmp(nodes[i].reg, reg)) return i;
      if (nn >= 2048) return -1;
      Node &x = nodes[nn]; std::snprintf(x.id, 8, "%s", id); std::snprintf(x.reg, 4, "%s", reg); x.nadj = 0; x.prev = -2;
      return nn++;
    };
    auto link = [&](int x, int y) { if (x >= 0 && y >= 0 && nodes[x].nadj < 8) nodes[x].adj[nodes[x].nadj++] = y; };
    for (int i = 0; i < ns; i++) {
      const navdb::AwySeg *s = segs[i];
      int k1 = node(s->a, s->ra), k2 = node(s->b, s->rb);
      if (pass == 2 || s->dir != 'B') link(k1, k2);
      if (pass == 2 || s->dir != 'F') link(k2, k1);
    }
    // start nodes: ident a.id, region preferred first
    static int starts[64]; int nst = 0;
    for (int i = 0; i < nn && nst < 64; i++) {
      if (!(a.id == nodes[i].id)) continue;
      if (a.region.empty() || a.region == nodes[i].reg) {
        for (int j = nst; j > 0; j--) starts[j] = starts[j - 1];
        starts[0] = i; nst++;
      } else starts[nst++] = i;
    }
    static int q[2048];
    for (int si = 0; si < nst; si++) {
      int st = starts[si];
      for (int i = 0; i < nn; i++) nodes[i].prev = -2;   // -2 = unvisited (nil)
      nodes[st].prev = -1;
      int head = 0, tail = 0; q[tail++] = st;
      int goal = -1;
      while (head < tail) {
        int k = q[head++];
        if (!std::strcmp(nodes[k].id, b) && k != st) { goal = k; break; }
        for (int j = 0; j < nodes[k].nadj; j++) { int nb = nodes[k].adj[j]; if (nodes[nb].prev == -2) { nodes[nb].prev = k; if (tail < 2048) q[tail++] = nb; } }
      }
      if (goal >= 0) {
        static int keys[512]; int nk = 0;
        int k = goal;
        while (k >= 0 && k != st && nk < 512) { keys[nk++] = k; k = nodes[k].prev; }
        int n = 0; double plat = a.lat, plon = a.lon;
        for (int i = nk - 1; i >= 0; i--) {
          Wpt w;
          if (!find_wpt(nodes[keys[i]].id, &plat, &plon, nodes[keys[i]].reg, &w)) {
            std::snprintf(errbuf, sizeof errbuf, "FIX %s NOT IN DATABASE", nodes[keys[i]].id); *err = errbuf; return -1;
          }
          if (n < max) out[n++] = w;
          plat = w.lat; plon = w.lon;
        }
        if (pass == 2) dlog(1, "airway %s %s-%s flown against its direction restriction", name, a.id.c(), b);
        return n;
      }
    }
  }
  std::snprintf(errbuf, sizeof errbuf, "%s NOT ON %s", b, name); *err = errbuf;
  return -1;
}
int airways_at(const char *id, const char **out, int max) { return navdb::airways_at(id, out, max); }

// ---------------------------------------------------------------- CIFP
bool cifp_pending(const char *icao) { navdb::CifpState st; cifp_m(icao, &st); return st == navdb::CIFP_PENDING; }

bool get_runway(const char *icao, const char *rw, navdb::CifpRwy **out) {
  const navdb::Cifp *P = cifp_m(icao);
  if (!P) return false;
  navdb::CifpRwy *r = navdb::cifp_rwy(P, rw);
  if (!r) return false;
  if (!r->hdg_done) {
    // RW(%d%d)(%a?)
    if (rw[0] == 'R' && rw[1] == 'W' && rw[2] >= '0' && rw[2] <= '9' && rw[3] >= '0' && rw[3] <= '9' &&
        (rw[4] == 0 || (((rw[4] >= 'A' && rw[4] <= 'Z') || (rw[4] >= 'a' && rw[4] <= 'z')) && rw[5] == 0))) {
      int num = (rw[2] - '0') * 10 + (rw[3] - '0');
      char side = rw[4];
      int opp = (num + 18 - 1) % 36 + 1;
      char os = side == 'L' ? 'R' : (side == 'R' ? 'L' : side);
      char ok[8]; if (os) std::snprintf(ok, 8, "RW%02d%c", opp, os); else std::snprintf(ok, 8, "RW%02d", opp);
      navdb::CifpRwy *o = navdb::cifp_rwy(P, ok);
      if (o) { r->hdg = gc_brg(r->lat, r->lon, o->lat, o->lon); r->len = gc_dist(r->lat, r->lon, o->lat, o->lon) * 1852; }
      else { r->hdg = num * 10; r->len = NAN; }
      r->hdg_done = true;
    }
  }
  *out = r;
  return true;
}
int runway_list(const char *icao, const char **out, int max) {
  const navdb::Cifp *P = cifp_m(icao);
  if (!P) return 0;
  int n = 0;
  for (int i = 0; i < P->n_rwy && n < max; i++) out[n++] = P->rwy[i].id;   // sorted by id
  return n;
}
const char *app_name(const char *id) {
  static const char *T[26] = {};
  static bool init = false;
  if (!init) {
    init = true;
    T['I' - 'A'] = "ILS"; T['L' - 'A'] = "LOC"; T['D' - 'A'] = "VORD"; T['V' - 'A'] = "VOR"; T['N' - 'A'] = "NDB"; T['Q' - 'A'] = "NDBD";
    T['R' - 'A'] = "RNV"; T['P' - 'A'] = "GPS"; T['J' - 'A'] = "GLS"; T['X' - 'A'] = "LDA"; T['U' - 'A'] = "SDF"; T['B' - 'A'] = "LBC";
    T['H' - 'A'] = "RNP"; T['S' - 'A'] = "VOR"; T['G' - 'A'] = "IGS"; T['F' - 'A'] = "FMS"; T['T' - 'A'] = "TCN";
  }
  char c = id[0];
  bool alpha = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
  if (!alpha) return F("%s", id);
  const char *t = (c >= 'A' && c <= 'Z') ? T[c - 'A'] : nullptr;
  if (!t) return F("%s", id);
  return F("%s%s", t, id + 1);
}
static bool rw_match(const char *key, const char *rw) {
  if (!key[0] || !std::strcmp(key, "ALL")) return true;
  if (!rw || !rw[0]) return true;
  if (!std::strcmp(key, rw)) return true;
  int kl = (int)std::strlen(key), rl = (int)std::strlen(rw);
  if (kl > 0 && key[kl - 1] == 'B' && kl - 1 == rl - 1 && std::strncmp(key, rw, kl - 1) == 0) return true;   // RW33B
  return false;
}
// "%a(%d%d%a?)" of an approach id: runway number part, false when none
static bool app_rw_num(const char *name, char *num) {
  char c = name[0];
  if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'))) return false;
  if (!(name[1] >= '0' && name[1] <= '9' && name[2] >= '0' && name[2] <= '9')) return false;
  num[0] = name[1]; num[1] = name[2]; int k = 2;
  char d = name[3];
  if ((d >= 'A' && d <= 'Z') || (d >= 'a' && d <= 'z')) num[k++] = d;
  num[k] = 0;
  return true;
}
int procs_for(const char *icao, int kind, const char *rw, const char **out, int max) {
  const navdb::Cifp *P = cifp_m(icao);
  if (!P) return 0;
  int n = 0;
  for (int i = 0; i < P->n_proc[kind] && n < max; i++) {
    const navdb::CifpProc &pr = P->proc[kind][i];
    if (kind == navdb::CIFP_APPCH) {
      char num[8];
      bool hn = app_rw_num(pr.name, num);
      if (!rw || !rw[0] || !hn || (std::strlen(rw) > 2 && !std::strcmp(rw + 2, num) && rw[0] == 'R' && rw[1] == 'W')) out[n++] = pr.name;
    } else {
      bool ok = false, any_rw = false;
      for (int t = 0; t < pr.n_trans; t++) {
        const char *k = pr.trans[t].name;
        if (starts(k, "RW") || !std::strcmp(k, "ALL")) { any_rw = true; if (rw_match(k, rw)) ok = true; }
      }
      if (ok || !any_rw) out[n++] = pr.name;
    }
  }
  return n;
}
int proc_runways(const char *icao, int kind, const char *name, const char **out, int max) {
  const navdb::Cifp *P = cifp_m(icao);
  if (!P) return -1;
  const navdb::CifpProc *pr = navdb::cifp_proc(P, kind, name);
  if (!pr) return -1;
  int n = 0; bool all = false;
  for (int t = 0; t < pr->n_trans; t++) {
    const char *k = pr->trans[t].name;
    if (!std::strcmp(k, "ALL")) all = true; else if (starts(k, "RW") && n < max) out[n++] = k;
  }
  if (all || n == 0) return -1;
  return n;
}
bool rwy_ok(const char *const *list, int n, const char *rw) {
  if (n < 0 || !list || !rw || !rw[0]) return true;
  for (int i = 0; i < n; i++) if (rw_match(list[i], rw)) return true;
  return false;
}
int proc_transitions(const char *icao, int kind, const char *name, const char **out, int max) {
  const navdb::Cifp *P = cifp_m(icao);
  if (!P) return 0;
  const navdb::CifpProc *pr = navdb::cifp_proc(P, kind, name);
  if (!pr) return 0;
  int n = 0;
  for (int t = 0; t < pr->n_trans && n < max; t++) {
    const char *k = pr->trans[t].name;
    if (kind == navdb::CIFP_APPCH) { if (k[0]) out[n++] = k; }
    else if (!(starts(k, "RW") || !std::strcmp(k, "ALL") || !k[0])) out[n++] = k;
  }
  return n;
}
int proc_legs(const char *icao, int kind, const char *name, const char *rw, const char *trans, const navdb::CifpLeg **out, int max) {
  const navdb::Cifp *P = cifp_m(icao);
  if (!P) return 0;
  const navdb::CifpProc *pr = navdb::cifp_proc(P, kind, name);
  if (!pr) return 0;
  const navdb::CifpTrans *rwseg = nullptr, *first_rw = nullptr;
  const navdb::CifpTrans *common = navdb::cifp_trans(pr, "");
  const navdb::CifpTrans *tr = (trans && trans[0]) ? navdb::cifp_trans(pr, trans) : nullptr;
  for (int t = 0; t < pr->n_trans; t++) {
    const char *k = pr->trans[t].name;
    if (starts(k, "RW") || !std::strcmp(k, "ALL")) {
      if (!first_rw) first_rw = &pr->trans[t];
      if (rw_match(k, rw)) { rwseg = &pr->trans[t]; if (rw && !std::strcmp(k, rw)) break; }
    }
  }
  if (!rwseg && !(rw && rw[0])) rwseg = first_rw;
  int n = 0;
  auto app = [&](const navdb::CifpTrans *t) { if (t) for (int i = 0; i < t->n && n < max; i++) out[n++] = t->legs[i]; };
  if (kind == navdb::CIFP_SID) { app(rwseg); app(common); app(tr); }
  else if (kind == navdb::CIFP_STAR) { app(tr); app(common); app(rwseg); }
  else { app(tr); app(common); }
  return n;
}
const navdb::Hold *published_hold(const char *id, const char *region) { return navdb::published_hold(id, region); }

}  // namespace uns
}  // namespace avx
}  // namespace t154
