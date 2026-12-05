// Tu-154M native, AVX: port of xp154 main_panel/nvu/navaid_cache.lua (+ nav_funcs.lua calcDistance / calcBearing /
// calcDest, rsbn_names_ru.lua): resolves the NVU plan legs and collects the navaids the PA-3 map draws.
// XPLM nav API = navdb.h. Runs only on invalidateMap() (plan changes), never per frame.
#include "avx.h"
#include "navdb.h"
#include "nvu.h"
#include <cctype>
#include <cstdio>
#include <cstring>

namespace t154 {
namespace avx {

namespace {
const double RAD = M_PI / 180, R_NM = 6378.145 / 1.852;
const int NAV_RSBN = 100;
struct Pair { const char *en, *ru; };
const Pair RSBN_NAMES[] = {
#include "nvu_rsbn_names.inc"
};
const char *translate(const char *en) {
  for (const Pair &p : RSBN_NAMES) if (strcmp(p.en, en) == 0) return p.ru;
  return en;
}
double calcDistance(double la1, double lo1, double la2, double lo2) {
  la1 *= RAD; lo1 *= RAD; la2 *= RAD; lo2 *= RAD;
  double c = std::sin(la1) * std::sin(la2) + std::cos(la1) * std::cos(la2) * std::cos(lo2 - lo1);
  return std::acos(c) * R_NM;   // NaN past 1 as Lua's math.acos
}
double calcBearing(double la1, double lo1, double la2, double lo2) {
  la1 *= RAD; lo1 *= RAD; la2 *= RAD; lo2 *= RAD;
  if (la1 == la2 && lo1 == lo2) return 0;
  double dl = lo2 - lo1;
  double y = std::sin(dl) * std::cos(la2), x = std::cos(la1) * std::sin(la2) - std::sin(la1) * std::cos(la2) * std::cos(dl);
  return std::atan2(y, x) / RAD;
}
void calcDest(double lat, double lon, double brg, double d, double *olat, double *olon) {
  double la1 = lat * RAD, lo1 = lon * RAD, b = brg * RAD;
  double la2 = std::asin(std::sin(la1) * std::cos(d / R_NM) + std::cos(la1) * std::sin(d / R_NM) * std::cos(b));
  double lo2 = lo1 + std::atan2(std::sin(b) * std::sin(d / R_NM) * std::cos(la1), std::cos(d / R_NM) - std::sin(la1) * std::sin(la2));
  *olat = la2 / RAD; *olon = lo2 / RAD;
}

int findNav(const char *name, const char *id, int type) { return navdb::find(name, id, nullptr, nullptr, nullptr, type); }

// resolveWaypointCoords
bool resolve(const char *raw, double *lat, double *lon) {
  char nm[40];
  const char *a = raw;
  while (*a && isspace((unsigned char)*a)) a++;
  const char *b = a + strlen(a);
  while (b > a && isspace((unsigned char)b[-1])) b--;
  int n = (int)(b - a);
  if (n <= 0) return false;
  if (n > 39) n = 39;
  for (int i = 0; i < n; i++) nm[i] = (char)toupper((unsigned char)a[i]);
  nm[n] = 0;
  int ref = -1;
  using namespace navdb;
  if (n == 4) {
    ref = findNav(nullptr, nm, T_AIRPORT);
    if (ref < 0) ref = findNav(nm, nm, T_FIX);
    if (ref < 0) ref = findNav(nm, nm, T_VOR);
    if (ref < 0) ref = findNav(nm, nm, T_NDB);
  } else if (n == 2 || n == 3) {
    ref = findNav(nm, nm, T_VOR);
    if (ref < 0) ref = findNav(nm, nm, T_NDB);
    if (ref < 0) ref = findNav(nm, nm, T_FIX);
    if (ref < 0) ref = findNav(nullptr, nm, T_AIRPORT);
  } else {
    ref = findNav(nm, nm, T_FIX);
    if (ref < 0) ref = findNav(nm, nm, T_VOR);
    if (ref < 0) ref = findNav(nm, nm, T_NDB);
    if (ref < 0) ref = findNav(nullptr, nm, T_AIRPORT);
  }
  const Rec *r = rec(ref);
  if (!r) return false;
  *lat = r->lat; *lon = r->lon;
  return true;
}

// per-leg resolved coordinates (xp154 stores them on the leg tables: they persist between builds)
struct LegGeo { bool hs, he; double slat, slon, elat, elon; };
LegGeo G[10];

bool exists(const NvuNavaid *l, int n, const char *id, int type) {
  for (int i = 0; i < n; i++) if (l[i].type == type && strcmp(l[i].id, id) == 0) return true;
  return false;
}
void fill(NvuNavaid &o, const navdb::Rec &r) {
  o = NvuNavaid{};
  o.type = r.type; o.lat = r.lat; o.lon = r.lon; o.freq = r.freq;
  snprintf(o.id, sizeof o.id, "%s", r.id); snprintf(o.name, sizeof o.name, "%s", r.name); o.hasDME = true;
}
void geo_to_leg(const LegGeo &g, double lat, double lon, double *S, double *Z) {
  if (!g.hs || !g.he) { *S = 0; *Z = 0; return; }
  double d = calcDistance(g.slat, g.slon, lat, lon);
  double bp = calcBearing(g.slat, g.slon, lat, lon), bl = calcBearing(g.slat, g.slon, g.elat, g.elon);
  double a = (bp - bl) * RAD;
  *S = d * std::cos(a) * 1.852; *Z = d * std::sin(a) * 1.852;
}
void rsbn_into(NvuNavaid &o, const navdb::Rsbn &b) {
  o = NvuNavaid{};
  o.type = NAV_RSBN; o.lat = b.lat; o.lon = b.lon; o.freq = b.chan;
  snprintf(o.id, sizeof o.id, "%s", b.id); snprintf(o.name, sizeof o.name, "%s", translate(b.name)); o.hasDME = true;
}

void collect_leg(int li, const NvuLeg &leg, NvuLegCache &c) {
  c.valid = false; c.n = 0;
  const LegGeo &g = G[li];
  if (!g.hs || !g.he) return;
  int samples = (int)std::fmax(3, std::floor(leg.S / 50));
  static const int TYPES[4] = {navdb::T_VOR, navdb::T_NDB, navdb::T_AIRPORT, navdb::T_FIX};
  for (int j = 0; j <= samples; j++) {
    double t = (double)j / samples;
    double la = g.slat + t * (g.elat - g.slat), lo = g.slon + t * (g.elon - g.slon);
    for (int ty : TYPES) {
      int ref = navdb::find(nullptr, nullptr, &la, &lo, nullptr, ty);
      const navdb::Rec *r = navdb::rec(ref);
      if (!r || exists(c.nav, c.n, r->id, r->type)) continue;
      NvuNavaid nv;
      fill(nv, *r);
      geo_to_leg(g, nv.lat, nv.lon, &nv.s, &nv.z);
      if (std::fabs(nv.z) <= 80 && c.n < 40) c.nav[c.n++] = nv;
    }
    for (int k = 0; k < navdb::rsbn_count(); k++) {
      const navdb::Rsbn &b = *navdb::rsbn(k);
      if (calcDistance(la, lo, b.lat, b.lon) > 100) continue;
      if (exists(c.nav, c.n, b.id, NAV_RSBN)) continue;
      NvuNavaid nv;
      rsbn_into(nv, b);
      geo_to_leg(g, nv.lat, nv.lon, &nv.s, &nv.z);
      if (std::fabs(nv.z) <= 80 && c.n < 40) c.nav[c.n++] = nv;
    }
  }
  c.valid = true;
}

// queryAirportNavaids: s = distance NM, z = bearing deg (chart polar coordinates)
void airport_navaids(NvuAirportChart &ch, double radius) {
  ch.n = 0;
  auto take = [&](double la, double lo) {
    static const int T2[2] = {navdb::T_VOR, navdb::T_NDB};
    for (int ty : T2) {
      int ref = navdb::find(nullptr, nullptr, &la, &lo, nullptr, ty);
      const navdb::Rec *r = navdb::rec(ref);
      if (!r) continue;
      double d = calcDistance(ch.lat, ch.lon, r->lat, r->lon);
      if (d <= radius && !exists(ch.nav, ch.n, r->id, r->type) && ch.n < 24) {
        NvuNavaid nv;
        fill(nv, *r);
        nv.s = d; nv.z = calcBearing(ch.lat, ch.lon, r->lat, r->lon);
        ch.nav[ch.n++] = nv;
      }
    }
  };
  for (int i = 0; i < 8; i++) {
    double la, lo;
    calcDest(ch.lat, ch.lon, i * 45.0, radius / 2, &la, &lo);
    take(la, lo);
  }
  take(ch.lat, ch.lon);
  for (int k = 0; k < navdb::rsbn_count(); k++) {
    const navdb::Rsbn &b = *navdb::rsbn(k);
    double d = calcDistance(ch.lat, ch.lon, b.lat, b.lon);
    if (d > radius || exists(ch.nav, ch.n, b.id, NAV_RSBN) || ch.n >= 24) continue;
    NvuNavaid nv;
    rsbn_into(nv, b);
    nv.s = d;   // xp154: the rsbn entry carries dist from queryRSBNNear
    nv.z = calcBearing(ch.lat, ch.lon, b.lat, b.lon);
    ch.nav[ch.n++] = nv;
  }
  // table.sort by dist (stable insertion sort; Lua's sort is not stable, ties are rare)
  for (int i = 1; i < ch.n; i++) {
    NvuNavaid x = ch.nav[i];
    int j = i - 1;
    while (j >= 0 && ch.nav[j].s > x.s) { ch.nav[j + 1] = ch.nav[j]; j--; }
    ch.nav[j + 1] = x;
  }
}

bool is_icao(const char *s) {   // %u%u%u%u
  for (int i = 0; i < 4; i++) if (!(s[i] >= 'A' && s[i] <= 'Z')) return false;
  return true;
}
// extractAirportsFromPlan
void extract(const NvuScreen &m, char *dep, char *arr) {
  dep[0] = arr[0] = 0;
  const char *nm = m.plan_name;
  if (strlen(nm) >= 9 && is_icao(nm) && nm[4] == '-' && is_icao(nm + 5)) { memcpy(dep, nm, 4); dep[4] = 0; memcpy(arr, nm + 5, 4); arr[4] = 0; }
  if (!dep[0] && m.n_legs > 0) {
    const char *n = m.legs[0].name;
    if (strlen(n) >= 5 && is_icao(n) && n[4] == '-') { memcpy(dep, n, 4); dep[4] = 0; }
    else if (strlen(n) == 4 && is_icao(n)) { memcpy(dep, n, 4); dep[4] = 0; }
  }
  if (!arr[0] && m.n_legs > 0) {
    const char *n = m.legs[m.n_legs - 1].name;
    size_t L = strlen(n);
    if (L >= 5 && n[L - 5] == '-' && is_icao(n + L - 4)) { memcpy(arr, n + L - 4, 4); arr[4] = 0; }
    else if (L == 4 && is_icao(n)) { memcpy(arr, n, 4); arr[4] = 0; }
  }
}
void chart(NvuAirportChart &ch, const char *icao) {
  ch = NvuAirportChart{};
  if (!icao[0]) return;
  int ref = navdb::find(nullptr, icao, nullptr, nullptr, nullptr, navdb::T_AIRPORT);
  const navdb::Rec *r = navdb::rec(ref);
  if (!r) return;
  snprintf(ch.icao, sizeof ch.icao, "%s", icao);
  snprintf(ch.name, sizeof ch.name, "%s", r->name[0] ? r->name : icao);
  ch.lat = r->lat; ch.lon = r->lon;
  ch.elevation_m = std::floor(r->elev_m * 0.3048);   // xp154: alt (XPLM m) * 0.3048 "feet to meters"
  airport_navaids(ch, 50);
  ch.valid = true;
}
}  // namespace

void nvu_build_navaid_cache(NvuScreen &m) {
  for (auto &c : m.leg_cache) { c.valid = false; c.n = 0; }
  // buildAirportChartCache
  char dep[8], arr[8];
  extract(m, dep, arr);
  chart(m.dep, dep);
  chart(m.arr, arr);
  int n = m.n_legs;
  if (n == 0) return;
  for (int i = 0; i < n; i++) {
    const char *name = m.legs[i].name;
    // ([^%-]+)%-([^%-]+): first "-" with non-empty sides
    const char *d = strchr(name, '-');
    bool pair = false;
    if (d && d > name && d[1] && d[1] != '-') {
      char s[32], e[32];
      int ls = (int)(d - name); if (ls > 31) ls = 31;
      memcpy(s, name, ls); s[ls] = 0;
      const char *q = d + 1; int le = 0;
      while (q[le] && q[le] != '-' && le < 31) le++;
      memcpy(e, q, le); e[le] = 0;
      pair = true;
      G[i].hs = resolve(s, &G[i].slat, &G[i].slon);
      G[i].he = resolve(e, &G[i].elat, &G[i].elon);
    }
    if (!pair) G[i].he = resolve(name, &G[i].elat, &G[i].elon);
  }
  for (int i = 1; i < n; i++)
    if (G[i - 1].he && !G[i].hs) { G[i].hs = true; G[i].slat = G[i - 1].elat; G[i].slon = G[i - 1].elon; }
  if (!G[0].hs) {
    G[0].hs = true;
    G[0].slat = ::t154::sim("sim/flightmodel/position/latitude", -1);
    G[0].slon = ::t154::sim("sim/flightmodel/position/longitude", -1);
  }
  for (int i = 0; i < n; i++) collect_leg(i, m.legs[i], m.leg_cache[i]);
}

}  // namespace avx
}  // namespace t154
