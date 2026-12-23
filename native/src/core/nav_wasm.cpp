#ifdef _MSFS_WASM
#include <MSFS/MSFS.h>
#include <MSFS/MSFS_WindowsTypes.h>
#include <SimConnect.h>
#include <MSFS/MSFS_CommBus.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdarg>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <deque>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "core_int.h"
#include "sc_wasm.h"
#include "../sys/avx/navdb.h"

namespace t154 {
namespace wsc {
namespace {
namespace navdb = t154::avx::navdb;
const double M2FT = 3.28083989501312;
const double M2NM = 1.0 / 1852.0;
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

void appf(std::string &s, const char *fmt, ...) {
  char b[1024];
  va_list a; va_start(a, fmt);
  int n = vsnprintf(b, sizeof b, fmt, a);
  va_end(a);
  if (n > 0) s.append(b, n < (int)sizeof b ? n : (int)sizeof b - 1);
}
std::string cstr(const char *p, size_t n) { size_t k = 0; while (k < n && p[k]) k++; std::string s(p, k); while (!s.empty() && s.back() == ' ') s.pop_back(); return s; }
double norm360(double v) { while (v < 0) v += 360; while (v >= 360) v -= 360; return v; }
double now_s() { return now_ms() / 1000.0; }

struct Rd {
  const uint8_t *p, *e; bool bad = false;
  Rd(const void *d, size_t n) : p((const uint8_t *)d), e((const uint8_t *)d + n) {}
  bool need(size_t n) { if (p + n > e) { bad = true; return false; } return true; }
  int32_t i32() { int32_t v = 0; if (need(4)) { memcpy(&v, p, 4); p += 4; } return v; }
  float f32() { float v = 0; if (need(4)) { memcpy(&v, p, 4); p += 4; } return v; }
  double f64() { double v = 0; if (need(8)) { memcpy(&v, p, 8); p += 8; } return v; }
  std::string str(size_t n) { std::string s; if (need(n)) { s = cstr((const char *)p, n); p += n; } return s; }
};

enum : DWORD { DEF_WPT = 3, DEF_APT = 4, DEF_WPTR = 5, DEF_POS = 6 };
enum : DWORD { REQ_LIST0 = 101, REQ_ONE0 = 1000 };
enum { L_APT, L_NDB, L_VOR, L_WPT, L_N };
struct Apt { char id[9]; float lat, lon; char reg[3]; };
struct Wix { uint64_t key; char reg[3]; };
inline uint64_t idkey(const char *s, size_t n) { uint64_t k = 0; for (size_t i = 0; i < 8; i++) k = (k << 8) | (uint8_t)(i < n && s[i] ? s[i] : 0); return k; }
std::vector<Apt> g_apt;
std::unordered_map<int, std::vector<int>> g_aptCell;
std::unordered_set<std::string> g_navAt;
std::vector<Wix> g_wix;
std::string g_txt[4];
enum { T_APT, T_NAV, T_FIX, T_CYC };
bool g_core = false;
int g_list = -1;
double g_listT0 = 0, g_listLast = 0, g_t0 = 0;
int g_cnt[L_N], g_nN = 0, g_nV = 0, g_nD = 0, g_nI = 0, g_nF = 0;
bool g_failed = false;

typedef void (*DataFn)(void *ctx, const SIMCONNECT_RECV_FACILITY_DATA *d, size_t n);
DWORD g_cId = 0; bool g_cEnded = false; DataFn g_cFn = nullptr; void *g_cCtx = nullptr; double g_cT0 = 0, g_lastReq = 0;
DWORD g_nextId = REQ_ONE0, g_cSend = 0;
double g_cIdle = 10;
struct MinHit { char type; std::string id, reg, apt; double lat, lon; };
std::vector<MinHit> g_min;

const char *reg_or(const char *r) { return r[0] ? r : "--"; }
std::string key3(const char *id, double lat, double lon) { char b[48]; snprintf(b, sizeof b, "%s|%d|%d", cstr(id, 9).c_str(), (int)lround(lat * 100), (int)lround(lon * 100)); return b; }
std::string nearest_apt(double lat, double lon) {
  int best = -1; double bd = 1e9;
  for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) {
    auto it = g_aptCell.find(((int)std::floor(lat) + dy) * 1000 + (int)std::floor(lon) + dx);
    if (it == g_aptCell.end()) continue;
    for (int i : it->second) {
      const Apt &a = g_apt[i];
      double dl = (a.lon - lon) * std::cos(lat * M_PI / 180), da = a.lat - lat, d = (da * da + dl * dl) * 3600;
      if (d < bd) { bd = d; best = i; }
    }
  }
  return (best >= 0 && bd < 64) ? cstr(g_apt[best].id, 9) : std::string("ENRT");
}

void on_apts(const SIMCONNECT_DATA_FACILITY_AIRPORT *d, DWORD n) {
  for (DWORD i = 0; i < n; i++) {
    std::string id = cstr(d[i].Ident, sizeof d[i].Ident);
    if (id.empty()) continue;
    char reg[3] = {d[i].Region[0], d[i].Region[1], 0};
    appf(g_txt[T_APT], "%s %s %13.9f %14.9f %6d P 0 0 0 0\n", id.c_str(), reg_or(reg), d[i].Latitude, d[i].Longitude, (int)lround(d[i].Altitude * M2FT));
    Apt a{}; snprintf(a.id, sizeof a.id, "%s", id.c_str()); a.lat = (float)d[i].Latitude; a.lon = (float)d[i].Longitude; memcpy(a.reg, reg, 3);
    g_aptCell[(int)std::floor(a.lat) * 1000 + (int)std::floor(a.lon)].push_back((int)g_apt.size());
    g_apt.push_back(a);
  }
}
void on_ndbs(const SIMCONNECT_DATA_FACILITY_NDB *d, DWORD n) {
  for (DWORD i = 0; i < n; i++) {
    std::string id = cstr(d[i].Ident, sizeof d[i].Ident);
    if (id.empty()) continue;
    char reg[3] = {d[i].Region[0], d[i].Region[1], 0};
    appf(g_txt[T_NAV], " 2 %13.9f %14.9f %6d %8u %5d %10.3f %5s ENRT %s %s\n", d[i].Latitude, d[i].Longitude, (int)lround(d[i].Altitude * M2FT),
         (unsigned)lround(d[i].fFrequency / 1000.0), 50, 0.0, id.c_str(), reg_or(reg), id.c_str());
    g_navAt.insert(key3(d[i].Ident, d[i].Latitude, d[i].Longitude));
    g_nN++;
  }
}
void on_vors(const SIMCONNECT_DATA_FACILITY_VOR *d, DWORD n) {
  std::string &o = g_txt[T_NAV];
  for (DWORD i = 0; i < n; i++) {
    const SIMCONNECT_DATA_FACILITY_VOR &f = d[i];
    std::string id = cstr(f.Ident, sizeof f.Ident);
    if (id.empty()) continue;
    char reg[3] = {f.Region[0], f.Region[1], 0};
    g_navAt.insert(key3(f.Ident, f.Latitude, f.Longitude));
    int f10k = (int)lround(f.fFrequency / 10000.0);
    double decl = -f.fMagVar;
    if (decl > 180) decl -= 360; else if (decl < -180) decl += 360;
    bool nav = f.Flags & 1, loc = f.Flags & 2, gs = f.Flags & 4, dme = f.Flags & 8;
    if (loc) {
      double mag = norm360(f.fLocalizer), tru = norm360(f.fLocalizer + decl);
      std::string apt = nearest_apt(f.Latitude, f.Longitude);
      appf(o, "%2d %13.9f %14.9f %6d %8d %5d %10.3f %5s %s %s -- %s\n", gs ? 4 : 5, f.Latitude, f.Longitude, (int)lround(f.Altitude * M2FT), f10k, 18,
           std::floor(mag + 0.5) * 360.0 + tru, id.c_str(), apt.c_str(), reg_or(reg), gs ? "ILS" : "LOC");
      if (gs) appf(o, " 6 %13.9f %14.9f %6d %8d %5d %10.3f %5s %s %s -- GS\n", f.GlideLat, f.GlideLon, (int)lround(f.GlideAlt * M2FT), f10k, 10,
                   std::floor(f.fGlideSlopeAngle * 100 + 0.5) * 1000.0 + tru, id.c_str(), apt.c_str(), reg_or(reg));
      if (dme) appf(o, "12 %13.9f %14.9f %6d %8d %5d %10.3f %5s %s %s -- DME-ILS\n", f.Latitude, f.Longitude, (int)lround(f.Altitude * M2FT), f10k, 18, 0.0,
                    id.c_str(), apt.c_str(), reg_or(reg));
      g_nI++;
      continue;
    }
    if (nav || !dme) {
      appf(o, " 3 %13.9f %14.9f %6d %8d %5d %10.3f %5s ENRT %s %s\n", f.Latitude, f.Longitude, (int)lround(f.Altitude * M2FT), f10k, 130, decl, id.c_str(),
           reg_or(reg), id.c_str());
      g_nV++;
    }
    if (dme) {
      appf(o, "%2d %13.9f %14.9f %6d %8d %5d %10.3f %5s ENRT %s %s\n", (nav || !dme) ? 12 : 13, f.Latitude, f.Longitude, (int)lround(f.Altitude * M2FT), f10k,
           130, 0.0, id.c_str(), reg_or(reg), id.c_str());
      if (!nav) g_nD++;
    }
  }
}
void on_wpts(const SIMCONNECT_DATA_FACILITY_WAYPOINT *d, DWORD n) {
  for (DWORD i = 0; i < n; i++) {
    std::string id = cstr(d[i].Ident, sizeof d[i].Ident);
    if (id.empty()) continue;
    char reg[3] = {d[i].Region[0], d[i].Region[1], 0};
    Wix w{}; w.key = idkey(id.c_str(), id.size()); memcpy(w.reg, reg, 3);
    g_wix.push_back(w);
    if (g_navAt.count(key3(d[i].Ident, d[i].Latitude, d[i].Longitude))) continue;
    appf(g_txt[T_FIX], "%13.9f %14.9f %s ENRT %s 11 0\n", d[i].Latitude, d[i].Longitude, id.c_str(), reg_or(reg));
    g_nF++;
  }
}

const SIMCONNECT_FACILITY_LIST_TYPE kListType[L_N] = {SIMCONNECT_FACILITY_LIST_TYPE_AIRPORT, SIMCONNECT_FACILITY_LIST_TYPE_NDB,
                                                       SIMCONNECT_FACILITY_LIST_TYPE_VOR, SIMCONNECT_FACILITY_LIST_TYPE_WAYPOINT};
void start_list(int t) {
  g_list = t; g_listT0 = g_listLast = now_s(); g_cnt[t] = 0;
  crumb("nav list %d request", t);
#ifdef T154_MSFS2020
  SimConnect_RequestFacilitiesList(handle(), kListType[t], REQ_LIST0 + t);
#else
  SimConnect_RequestAllFacilities(handle(), kListType[t], REQ_LIST0 + t);
#endif
}
void finish_core() {
  std::sort(g_wix.begin(), g_wix.end(), [](const Wix &a, const Wix &b) { return a.key < b.key; });
  g_wix.shrink_to_fit();
  std::unordered_set<std::string>().swap(g_navAt);
  g_txt[T_APT] += "99\n"; g_txt[T_NAV] += "99\n"; g_txt[T_FIX] += "99\n";
  g_txt[T_CYC] = "AIRAC cycle    : READ OK" + std::string(1, 10) + "Version        : 1" + std::string(1, 10);
  g_core = true;
  log("native: nav data from the simulator ready - %d airports, %d fixes, %d NDB, %d VOR, %d DME, %d ILS/LOC (%.1f s, %.1f MB text); procedures and airways on demand",
      (int)g_apt.size(), g_nF, g_nN, g_nV, g_nD, g_nI, now_s() - g_t0,
      (g_txt[0].size() + g_txt[1].size() + g_txt[2].size()) / 1048576.0);
}
struct Pend { int t; std::string raw; DWORD n = 0, pos = 0; bool last = false; };
std::deque<Pend> g_pend;
const size_t kRec[L_N] = {sizeof(SIMCONNECT_DATA_FACILITY_AIRPORT), sizeof(SIMCONNECT_DATA_FACILITY_NDB), sizeof(SIMCONNECT_DATA_FACILITY_VOR),
                          sizeof(SIMCONNECT_DATA_FACILITY_WAYPOINT)};
void list_msg(int t, const SIMCONNECT_RECV_FACILITIES_LIST *m, DWORD sz) {
  g_listLast = now_s();
  if (t != g_list) return;
  const size_t h = sizeof(SIMCONNECT_RECV_FACILITIES_LIST);
  DWORD n = m->dwArraySize;
  if (sz < h || (sz - h) / kRec[t] < n) n = sz < h ? 0 : (DWORD)((sz - h) / kRec[t]);
  if (m->dwEntryNumber == 0) {
    const size_t est = (size_t)m->dwOutOf * m->dwArraySize + 64;
    if (t == L_APT) { g_txt[T_APT].reserve(est * 56); g_apt.reserve(est); }
    else if (t == L_WPT) { g_txt[T_FIX].reserve(est * 50); g_wix.reserve(est); }
    else g_txt[T_NAV].reserve(g_txt[T_NAV].size() + est * 100);
  }
  Pend p; p.t = t; p.n = n; p.last = m->dwEntryNumber + 1 >= m->dwOutOf;
  p.raw.assign((const char *)m + h, n * kRec[t]);
  g_pend.push_back(std::move(p));
}
void list_work(double budget_ms) {
  const double t0 = now_ms();
  while (!g_pend.empty() && now_ms() - t0 < budget_ms) {
    Pend &p = g_pend.front();
    DWORD k = (std::min<DWORD>)(64, p.n - p.pos);
    const char *d = p.raw.data() + p.pos * kRec[p.t];
    if (p.t == L_APT) on_apts((const SIMCONNECT_DATA_FACILITY_AIRPORT *)d, k);
    else if (p.t == L_NDB) on_ndbs((const SIMCONNECT_DATA_FACILITY_NDB *)d, k);
    else if (p.t == L_VOR) on_vors((const SIMCONNECT_DATA_FACILITY_VOR *)d, k);
    else on_wpts((const SIMCONNECT_DATA_FACILITY_WAYPOINT *)d, k);
    p.pos += k; g_cnt[p.t] += (int)k;
    if (p.pos < p.n) continue;
    const int t = p.t; const bool last = p.last;
    g_pend.pop_front();
    if (last) {
      if (t + 1 < L_N) start_list(t + 1);
      else { g_list = L_N; finish_core(); return; }
    }
  }
}

struct FieldSend { DWORD send, def; std::string name; int leg; };
std::vector<FieldSend> g_fieldSend;
DWORD last_send() { DWORD sid = 0; SimConnect_GetLastSentPacketID(handle(), &sid); return sid; }
void add(DWORD def, const char *f, int leg = -1) {
  SimConnect_AddToFacilityDefinition(handle(), def, f);
  g_fieldSend.push_back({last_send(), def, f, leg});
}
const char *const kLegF[] = {"TYPE", "FIX_ICAO", "FIX_REGION", "FIX_TYPE", "FIX_LATITUDE", "FIX_LONGITUDE", "FLY_OVER", "DISTANCE_MINUTE",
                             "TRUE_DEGREE", "TURN_DIRECTION", "ORIGIN_ICAO", "ORIGIN_REGION", "ORIGIN_TYPE", "ORIGIN_LATITUDE",
                             "ORIGIN_LONGITUDE", "THETA", "RHO", "COURSE", "ROUTE_DISTANCE", "APPROACH_ALT_DESC", "ALTITUDE1", "ALTITUDE2",
                             "SPEED_LIMIT", "VERTICAL_ANGLE", "ARC_CENTER_FIX_ICAO", "ARC_CENTER_FIX_REGION", "ARC_CENTER_FIX_LATITUDE",
                             "ARC_CENTER_FIX_LONGITUDE", "RADIUS", "IS_IAF", "IS_IF", "IS_FAF", "IS_MAP", nullptr};
bool g_legNo[40] = {};
int g_legBytes = 0;
void legs(const char *child) {
  char b[64];
  snprintf(b, sizeof b, "OPEN %s", child); add(DEF_APT, b);
  for (int i = 0; kLegF[i]; i++) add(DEF_APT, kLegF[i], i);
  snprintf(b, sizeof b, "CLOSE %s", child); add(DEF_APT, b);
}
void define() {
  const DWORD s0 = last_send() + 1;
  add(DEF_WPTR, "OPEN WAYPOINT");
  add(DEF_WPTR, "LATITUDE"); add(DEF_WPTR, "LONGITUDE");
  add(DEF_WPTR, "N_ROUTES"); add(DEF_WPTR, "OPEN ROUTE");
  for (const char *f : {"NAME", "TYPE", "NEXT_ICAO", "NEXT_REGION", "NEXT_TYPE", "PREV_ICAO", "PREV_REGION", "PREV_TYPE"}) add(DEF_WPTR, f);
  add(DEF_WPTR, "CLOSE ROUTE"); add(DEF_WPTR, "CLOSE WAYPOINT");
  const DWORD s1 = last_send() + 1;
  add(DEF_WPT, "OPEN WAYPOINT");
  add(DEF_WPT, "LATITUDE"); add(DEF_WPT, "LONGITUDE");
  for (const char *f : {"N_ROUTES", "N_HOLDING_PATTERNS", "MAGVAR"}) add(DEF_WPT, f);
  add(DEF_WPT, "OPEN ROUTE");
  for (const char *f : {"NAME", "TYPE", "NEXT_ICAO", "NEXT_REGION", "NEXT_TYPE", "PREV_ICAO", "PREV_REGION", "PREV_TYPE"}) add(DEF_WPT, f);
  add(DEF_WPT, "CLOSE ROUTE");
  add(DEF_WPT, "OPEN HOLDING_PATTERN");
  for (const char *f : {"INBOUND_HOLDING_COURSE", "TURN_RIGHT", "LEG_LENGTH", "LEG_TIME", "MIN_ALTITUDE", "MAX_ALTITUDE", "HOLD_SPEED"}) add(DEF_WPT, f);
  add(DEF_WPT, "CLOSE HOLDING_PATTERN");
  add(DEF_WPT, "CLOSE WAYPOINT");
  for (const char *f : {"OPEN WAYPOINT", "LATITUDE", "LONGITUDE", "CLOSE WAYPOINT"}) add(DEF_POS, f);
  const DWORD s2 = last_send() + 1;
  add(DEF_APT, "OPEN AIRPORT");
  for (const char *f : {"LATITUDE", "LONGITUDE", "ALTITUDE", "MAGVAR", "N_RUNWAYS", "N_DEPARTURES", "N_ARRIVALS", "N_APPROACHES"}) add(DEF_APT, f);
  add(DEF_APT, "OPEN RUNWAY");
  for (const char *f : {"LATITUDE", "LONGITUDE", "ALTITUDE", "HEADING", "LENGTH", "PRIMARY_NUMBER", "PRIMARY_DESIGNATOR", "SECONDARY_NUMBER",
                        "SECONDARY_DESIGNATOR", "PRIMARY_ILS_ICAO", "SECONDARY_ILS_ICAO"})
    add(DEF_APT, f);
  add(DEF_APT, "OPEN PRIMARY_THRESHOLD"); add(DEF_APT, "LENGTH"); add(DEF_APT, "ENABLE"); add(DEF_APT, "CLOSE PRIMARY_THRESHOLD");
  add(DEF_APT, "OPEN SECONDARY_THRESHOLD"); add(DEF_APT, "LENGTH"); add(DEF_APT, "ENABLE"); add(DEF_APT, "CLOSE SECONDARY_THRESHOLD");
  add(DEF_APT, "CLOSE RUNWAY");
  for (const char *proc : {"DEPARTURE", "ARRIVAL"}) {
    char b[64];
    snprintf(b, sizeof b, "OPEN %s", proc); add(DEF_APT, b);
    for (const char *f : {"NAME", "N_RUNWAY_TRANSITIONS", "N_ENROUTE_TRANSITIONS", "N_APPROACH_LEGS"}) add(DEF_APT, f);
    legs("APPROACH_LEG");
    add(DEF_APT, "OPEN RUNWAY_TRANSITION");
    for (const char *f : {"RUNWAY_NUMBER", "RUNWAY_DESIGNATOR", "N_APPROACH_LEGS"}) add(DEF_APT, f);
    legs("APPROACH_LEG");
    add(DEF_APT, "CLOSE RUNWAY_TRANSITION");
    add(DEF_APT, "OPEN ENROUTE_TRANSITION");
    for (const char *f : {"NAME", "N_APPROACH_LEGS"}) add(DEF_APT, f);
    legs("APPROACH_LEG");
    add(DEF_APT, "CLOSE ENROUTE_TRANSITION");
    snprintf(b, sizeof b, "CLOSE %s", proc); add(DEF_APT, b);
  }
  add(DEF_APT, "OPEN APPROACH");
  for (const char *f : {"TYPE", "SUFFIX", "RUNWAY_NUMBER", "RUNWAY_DESIGNATOR", "N_TRANSITIONS", "N_FINAL_APPROACH_LEGS", "N_MISSED_APPROACH_LEGS"}) add(DEF_APT, f);
  legs("FINAL_APPROACH_LEG");
  legs("MISSED_APPROACH_LEG");
  add(DEF_APT, "OPEN APPROACH_TRANSITION");
  for (const char *f : {"TYPE", "IAF_ICAO", "IAF_REGION", "NAME", "N_APPROACH_LEGS"}) add(DEF_APT, f);
  legs("APPROACH_LEG");
  add(DEF_APT, "CLOSE APPROACH_TRANSITION");
  add(DEF_APT, "CLOSE APPROACH");
  add(DEF_APT, "CLOSE AIRPORT");
  log("native: facility definition sends: routes-only %lu-%lu, waypoint %lu-%lu, airport %lu-%lu", (unsigned long)s0, (unsigned long)s1 - 1,
      (unsigned long)s1, (unsigned long)s2 - 1, (unsigned long)s2, (unsigned long)last_send());
}

struct Leg {
  int type; std::string fix, freg; int ftype, flyover, distMin, trueDeg, turn; std::string orig, oreg; int otype;
  float theta, rho, course, dist; int altDesc; float alt1, alt2, spd, vang; std::string ctr, creg; float radius; int iaf, iff, faf, map;
  double flat = 0, flon = 0, olat = 0, olon = 0, clat = 0, clon = 0;
};
struct Cont { int kind; std::string name; int rwNum = 0, rwDes = 0, type = 0, suffix = 0; std::vector<Leg> legs, missed; std::string iaf; int want = 0, wantMissed = 0; };
struct Rwy { double lat, lon, alt; float hdg, len; int pn, pd, sn, sd; float pthr = 0, sthr = 0; int pen = 0, sen = 0; int pav = 0; };
struct AptData {
  bool have = false; double lat = 0, lon = 0, alt = 0; float magvar = 0;
  std::vector<Rwy> rwy;
  struct Proc { int kind; Cont main; std::deque<Cont> rwt, ent, apt; };
  std::deque<Proc> procs;
  std::vector<Cont *> open;
  Proc *cur = nullptr;
  void take_leg(const Leg &l) {
    for (size_t i = open.size(); i-- > 0;) if (open[i]->want > 0) { open[i]->legs.push_back(l); open[i]->want--; return; }
    if (cur) cur->main.legs.push_back(l);
  }
};
enum { CK_DEP, CK_ARR, CK_APP, CK_RWT, CK_ENT, CK_APT };
Leg read_leg(Rd &r) {
  Leg l;
  if (!g_legBytes) g_legBytes = (int)(r.e - r.p);
  int k = 0;
  auto has = [&]() { return !g_legNo[k++]; };
  auto I = [&](int &v) { v = has() ? r.i32() : 0; };
  auto F = [&](float &v) { v = has() ? r.f32() : 0.f; };
  auto D = [&](double &v) { v = has() ? r.f64() : 0.0; };
  auto S = [&](std::string &v) { if (has()) v = r.str(8); };
  I(l.type); S(l.fix); S(l.freg); I(l.ftype); D(l.flat); D(l.flon);
  I(l.flyover); I(l.distMin); I(l.trueDeg); I(l.turn);
  S(l.orig); S(l.oreg); I(l.otype); D(l.olat); D(l.olon);
  F(l.theta); F(l.rho); F(l.course); F(l.dist); I(l.altDesc);
  F(l.alt1); F(l.alt2); F(l.spd); F(l.vang); S(l.ctr); S(l.creg); D(l.clat); D(l.clon);
  l.radius = (has() && (r.e - r.p) >= 20) ? r.f32() : 0.f;
  I(l.iaf); I(l.iff); I(l.faf); I(l.map);
  return l;
}
void fill_apt(void *ctx, const SIMCONNECT_RECV_FACILITY_DATA *d, size_t n) {
  AptData *A = (AptData *)ctx;
  Rd r(&d->Data, n);
  switch (d->Type) {
    case SIMCONNECT_FACILITY_DATA_AIRPORT:
      A->have = true; A->lat = r.f64(); A->lon = r.f64(); A->alt = r.f64(); A->magvar = r.f32();
      break;
    case SIMCONNECT_FACILITY_DATA_RUNWAY: {
      Rwy w{};
      w.lat = r.f64(); w.lon = r.f64(); w.alt = r.f64(); w.hdg = r.f32(); w.len = r.f32(); w.pn = r.i32(); w.pd = r.i32(); w.sn = r.i32(); w.sd = r.i32();
      if (!r.bad) A->rwy.push_back(w);
      break;
    }
    case SIMCONNECT_FACILITY_DATA_PAVEMENT: {
      if (A->rwy.empty()) break;
      Rwy &w = A->rwy.back();
      float len = r.f32(); int en = r.i32();
      if (w.pav == 0) { w.pthr = len; w.pen = en; } else if (w.pav == 1) { w.sthr = len; w.sen = en; }
      w.pav++;
      break;
    }
    case SIMCONNECT_FACILITY_DATA_DEPARTURE: case SIMCONNECT_FACILITY_DATA_ARRIVAL: {
      AptData::Proc p; p.kind = d->Type == SIMCONNECT_FACILITY_DATA_DEPARTURE ? CK_DEP : CK_ARR; p.main.kind = p.kind; p.main.name = r.str(8);
      r.i32(); r.i32(); p.main.want = r.i32();
      A->procs.push_back(p); A->cur = &A->procs.back(); A->open.clear(); A->open.push_back(&A->cur->main);
      break;
    }
    case SIMCONNECT_FACILITY_DATA_APPROACH: {
      AptData::Proc p; p.kind = CK_APP; p.main.kind = CK_APP;
      p.main.type = r.i32(); p.main.suffix = r.i32(); p.main.rwNum = r.i32(); p.main.rwDes = r.i32();
      r.i32(); p.main.want = r.i32(); p.main.wantMissed = r.i32();
      A->procs.push_back(p); A->cur = &A->procs.back(); A->open.clear();
      break;
    }
    case SIMCONNECT_FACILITY_DATA_RUNWAY_TRANSITION: {
      if (!A->cur) break;
      Cont c; c.kind = CK_RWT; c.rwNum = r.i32(); c.rwDes = r.i32(); c.want = r.i32();
      A->cur->rwt.push_back(c); A->open.push_back(&A->cur->rwt.back());
      break;
    }
    case SIMCONNECT_FACILITY_DATA_ENROUTE_TRANSITION: {
      if (!A->cur) break;
      Cont c; c.kind = CK_ENT; c.name = r.str(8); c.want = r.i32();
      A->cur->ent.push_back(c); A->open.push_back(&A->cur->ent.back());
      break;
    }
    case SIMCONNECT_FACILITY_DATA_APPROACH_TRANSITION: {
      if (!A->cur) break;
      Cont c; c.kind = CK_APT; c.type = r.i32(); c.iaf = r.str(8); r.str(8); c.name = r.str(8); c.want = r.i32();
      A->cur->apt.push_back(c); A->open.push_back(&A->cur->apt.back());
      break;
    }
    case SIMCONNECT_FACILITY_DATA_FINAL_APPROACH_LEG:
      if (A->cur) { Leg l = read_leg(r); if (!r.bad) { A->cur->main.legs.push_back(l); if (A->cur->main.want > 0) A->cur->main.want--; } }
      break;
    case SIMCONNECT_FACILITY_DATA_APPROACH_LEG:
      { Leg l = read_leg(r); if (!r.bad) A->take_leg(l); }
      break;
    case SIMCONNECT_FACILITY_DATA_MISSED_APPROACH_LEG:
      if (A->cur) { Leg l = read_leg(r); if (!r.bad) A->cur->main.missed.push_back(l); }
      break;
    default: break;
  }
}
const char *PT[] = {"", "AF", "CA", "CD", "CF", "CI", "CR", "DF", "FA", "FC", "FD", "FM", "HA", "HF", "HM", "IF", "PI", "RF", "TF", "VA", "VD", "VI", "VM", "VR"};
std::string rw_name(int num, int des) {
  if (num < 1 || num > 36) return "";
  static const char D[] = {0, 'L', 'R', 'C', 'W', 'A', 'B'};
  char b[8];
  if (des > 0 && des < 7 && D[des]) snprintf(b, sizeof b, "RW%02d%c", num, D[des]); else snprintf(b, sizeof b, "RW%02d", num);
  return b;
}
char app_letter(int t) {
  switch (t) { case 1: return 'P'; case 2: return 'V'; case 3: return 'N'; case 4: return 'I'; case 5: return 'L'; case 6: return 'U'; case 7: return 'X';
    case 8: return 'D'; case 9: return 'Q'; case 10: return 'R'; case 11: return 'B'; }
  return 'R';
}
std::string num10(double v) { char b[16]; snprintf(b, sizeof b, "%04d", (int)lround(v * 10)); return b; }
std::string ft(double m) { char b[16]; snprintf(b, sizeof b, "%05d", (int)lround(m * M2FT)); return b; }
void leg_line(std::string &o, const char *sect, int seq, const char *rtype, const std::string &proc, const std::string &trans, const Leg &l,
              bool missedFirst, bool mapFlag, float aptMagvar) {
  std::vector<std::string> f(39);
  char b[32];
  snprintf(b, sizeof b, "%03d", seq); f[1] = b;
  f[2] = rtype; f[3] = proc; f[4] = trans.empty() ? " " : trans;
  std::string fix = l.fix;
  f[5] = fix.empty() ? " " : fix;
  f[6] = (l.freg.empty() || fix.empty()) ? " " : l.freg;
  bool rwy = l.ftype == 'R' || (fix.size() >= 4 && fix[0] == 'R' && fix[1] == 'W' && isdigit((unsigned char)fix[2]));
  f[7] = fix.empty() ? " " : rwy ? "P" : (l.ftype == 'V' || l.ftype == 'N') ? "D" : "P";
  f[8] = fix.empty() ? " " : rwy ? "G" : (l.ftype == 'N') ? "B" : (l.ftype == 'V') ? " " : "C";
  char desc[5] = "    ";
  if (!fix.empty()) desc[0] = rwy ? 'G' : l.ftype == 'V' ? 'V' : l.ftype == 'N' ? 'N' : 'E';
  if (l.flyover) desc[1] = 'Y';
  if (missedFirst) desc[2] = 'M';
  if (mapFlag || l.map) desc[3] = 'M'; else if (l.faf) desc[3] = 'F'; else if (l.iaf) desc[3] = 'A'; else if (l.iff) desc[3] = 'I';
  f[9] = desc;
  f[10] = l.turn == 1 ? "L" : l.turn == 2 ? "R" : l.turn == 3 ? "E" : " ";
  f[11] = "   ";
  f[12] = (l.type > 0 && l.type <= 23) ? PT[l.type] : "TF";
  f[13] = " ";
  f[14] = l.orig.empty() ? " " : l.orig; f[15] = l.oreg.empty() ? " " : l.oreg; f[16] = " "; f[17] = " ";
  bool isRF = l.type == 17;
  if (isRF && l.radius > 0) { snprintf(b, sizeof b, "%06d", (int)lround(l.radius * M2NM * 1000)); f[18] = b; } else f[18] = "      ";
  auto mag = [&](float v) { double m = l.trueDeg ? v + aptMagvar : v; while (m < 0) m += 360; while (m >= 360) m -= 360; return m; };
  bool hasOrig = !l.orig.empty();
  f[19] = hasOrig ? num10(mag(l.theta)) : "    ";
  f[20] = hasOrig ? num10(l.rho * M2NM) : "    ";
  bool needCrs = !(l.type == 15 || l.type == 18 || l.type == 7 || l.type == 17) || l.course != 0;
  f[21] = needCrs ? num10(mag(l.course)) : "    ";
  if (l.distMin) { snprintf(b, sizeof b, "T%03d", (int)lround(l.dist * 10)); f[22] = b; }
  else f[22] = l.dist > 0 ? num10(l.dist * M2NM) : "    ";
  const char *ad = " "; std::string a1 = "     ", a2 = "     ";
  switch (l.altDesc) {
    case 1: ad = " "; a1 = ft(l.alt1); break;
    case 2: ad = "+"; a1 = ft(l.alt1); break;
    case 3: ad = "-"; a1 = ft(l.alt1); break;
    case 4: ad = "B"; a1 = ft((std::max)(l.alt1, l.alt2)); a2 = ft((std::min)(l.alt1, l.alt2)); break;
    default: break;
  }
  f[23] = ad; f[24] = a1; f[25] = a2; f[26] = "     ";
  if (l.spd > 0) { f[27] = "-"; snprintf(b, sizeof b, "%03d", (int)lround(l.spd)); f[28] = b; } else { f[27] = " "; f[28] = "   "; }
  if (l.vang != 0) { snprintf(b, sizeof b, "%04d", (int)lround(l.vang * 100)); f[29] = b; } else f[29] = "    ";
  f[30] = "   ";
  f[31] = l.ctr.empty() ? " " : l.ctr; f[32] = l.creg.empty() ? " " : l.creg;
  for (int i = 33; i <= 38; i++) f[i] = " ";
  o += sect; o += ':';
  for (int i = 1; i <= 38; i++) { o += f[i]; o += i < 38 ? ',' : ';'; }
  o += '\n';
}
std::string dms(double v, bool lat) {
  char h = lat ? (v >= 0 ? 'N' : 'S') : (v >= 0 ? 'E' : 'W');
  v = std::fabs(v);
  int d = (int)v; double m = (v - d) * 60; int mi = (int)m; double s = (m - mi) * 60; int cs = (int)lround(s * 100);
  if (cs >= 6000) { cs -= 6000; mi++; } if (mi >= 60) { mi -= 60; d++; }
  char b[24];
  if (lat) snprintf(b, sizeof b, "%c%02d%02d%04d", h, d, mi, cs); else snprintf(b, sizeof b, "%c%03d%02d%04d", h, d, mi, cs);
  return b;
}
void dest(double lat, double lon, double brg, double dist_m, double *ola, double *olo) {
  double R = 6371008.8, d = dist_m / R, b = brg * M_PI / 180, p1 = lat * M_PI / 180, l1 = lon * M_PI / 180;
  double p2 = std::asin(std::sin(p1) * std::cos(d) + std::cos(p1) * std::sin(d) * std::cos(b));
  double l2 = l1 + std::atan2(std::sin(b) * std::sin(d) * std::cos(p1), std::cos(d) - std::sin(p1) * std::sin(p2));
  *ola = p2 * 180 / M_PI; *olo = std::remainder(l2 * 180 / M_PI, 360.0);
}
bool good_pos(double la, double lo) { return la >= -90 && la <= 90 && lo >= -180 && lo <= 180 && !(std::fabs(la) < 1e-6 && std::fabs(lo) < 1e-6); }
bool place_id(const std::string &id, int type) {
  return !(id.empty() || type == 'A' || type == 'R' || (id.size() >= 3 && id[0] == 'R' && id[1] == 'W' && isdigit((unsigned char)id[2])));
}
template <class Fn> void each_leg(const AptData &A, Fn fn) {
  auto legs = [&](const std::vector<Leg> &v) { for (const Leg &l : v) fn(l); };
  for (const AptData::Proc &p : A.procs) {
    legs(p.main.legs); legs(p.main.missed);
    for (const Cont &c : p.rwt) legs(c.legs);
    for (const Cont &c : p.ent) legs(c.legs);
    for (const Cont &c : p.apt) legs(c.legs);
  }
}
int proc_fixes_text(const AptData &A, std::string &o) {
  int n = 0;
  std::unordered_set<std::string> done;
  auto one = [&](const std::string &id, const std::string &reg, double la, double lo, int type) {
    if (!place_id(id, type) || !good_pos(la, lo)) return;
    if (!done.insert(key3(id.c_str(), la, lo)).second) return;
    appf(o, "FIXPOS:%s,%s,%.8f,%.8f;\n", id.c_str(), reg.c_str(), la, lo); n++;
  };
  each_leg(A, [&](const Leg &l) { one(l.fix, l.freg, l.flat, l.flon, l.ftype); one(l.orig, l.oreg, l.olat, l.olon, l.otype); one(l.ctr, l.creg, l.clat, l.clon, 0); });
  return n;
}
std::string cifp_text(const AptData &A) {
  std::string o;
  for (const Rwy &w : A.rwy) {
    for (int end = 0; end < 2; end++) {
      std::string id = end == 0 ? rw_name(w.pn, w.pd) : rw_name(w.sn, w.sd);
      if (id.empty()) continue;
      double h = end == 0 ? w.hdg : w.hdg + 180;
      double thr = end == 0 ? (w.pen ? w.pthr : 0) : (w.sen ? w.sthr : 0);
      double la, lo;
      dest(w.lat, w.lon, h + 180, w.len / 2 - thr, &la, &lo);
      appf(o, "RWY:%-5s,%+05d,      ,%05d, ,    , ,   ;%s,%s,0000;\n", id.c_str(), 0, (int)lround(w.alt * M2FT), dms(la, true).c_str(), dms(lo, false).c_str());
    }
  }
  for (const AptData::Proc &p : A.procs) {
    if (p.kind == CK_DEP || p.kind == CK_ARR) {
      const char *sect = p.kind == CK_DEP ? "SID" : "STAR";
      const std::string &name = p.main.name;
      if (name.empty()) continue;
      auto emit = [&](const Cont &c, const char *rt, const std::string &trans) {
        int seq = 10;
        for (const Leg &l : c.legs) { leg_line(o, sect, seq, rt, name, trans, l, false, false, A.magvar); seq += 10; }
      };
      if (p.kind == CK_DEP) {
        for (const Cont &c : p.rwt) { std::string rw = rw_name(c.rwNum, c.rwDes); emit(c, "5", rw.empty() ? "ALL" : rw); }
        emit(p.main, "6", "");
        for (const Cont &c : p.ent) emit(c, "4", c.name);
      } else {
        for (const Cont &c : p.ent) emit(c, "4", c.name);
        emit(p.main, "5", "");
        for (const Cont &c : p.rwt) { std::string rw = rw_name(c.rwNum, c.rwDes); emit(c, "6", rw.empty() ? "ALL" : rw); }
      }
    } else {
      const Cont &m = p.main;
      char L = app_letter(m.type);
      std::string rw = rw_name(m.rwNum, m.rwDes);
      std::string nm(1, L);
      char sfx = (m.suffix > 32 && m.suffix < 127) ? (char)m.suffix : 0;
      if (!rw.empty()) {
        nm += rw.substr(2);
        if (sfx) { if (rw.size() > 4) nm += sfx; else { nm += '-'; nm += sfx; } }
      } else { nm += "-"; nm += sfx ? sfx : 'A'; }
      std::string rt(1, L);
      for (const Cont &c : p.apt) {
        std::string tn = c.name.empty() ? c.iaf : c.name;
        if (tn.empty()) continue;
        int seq = 10;
        for (const Leg &l : c.legs) { leg_line(o, "APPCH", seq, "A", nm, tn, l, false, false, A.magvar); seq += 10; }
      }
      bool anyMap = false;
      for (const Leg &l : m.legs) if (l.map) anyMap = true;
      int seq = 10;
      for (size_t i = 0; i < m.legs.size(); i++) {
        leg_line(o, "APPCH", seq, rt.c_str(), nm, "", m.legs[i], false, !anyMap && i + 1 == m.legs.size(), A.magvar); seq += 10;
      }
      for (size_t i = 0; i < m.missed.size(); i++) {
        Leg l = m.missed[i]; l.map = 0;
        leg_line(o, "APPCH", seq, rt.c_str(), nm, "", l, i == 0, false, A.magvar); seq += 10;
      }
    }
  }
  return o;
}

struct Route { std::string name, nx, nreg, pv, preg; };
struct WptData { std::vector<Route> routes; std::vector<navdb::Hold> holds; std::string id, reg; int ti = 0, recs = 0, bad = 0, ends = 0;
                 bool has_pos = false; double lat = 0, lon = 0; };
static const char kWptTypes[3] = {'W', 'V', 'N'};
struct Try { DWORD def; char type; };
static const Try kTries[] = {{3, 'W'}, {5, 'W'}, {3, 'V'}, {3, 'N'}, {5, 0}};
static const int kNTries = 5;
void fill_wpt(void *ctx, const SIMCONNECT_RECV_FACILITY_DATA *d, size_t n) {
  WptData *o = (WptData *)ctx;
  o->recs++;
  Rd r(&d->Data, n);
  if (d->Type == SIMCONNECT_FACILITY_DATA_WAYPOINT) {
    const double la = r.f64(), lo = r.f64();
    if (!r.bad && good_pos(la, lo)) { o->has_pos = true; o->lat = la; o->lon = lo; }
    return;
  }
  if (d->Type == SIMCONNECT_FACILITY_DATA_ROUTE) {
    Route x;
    x.name = r.str(32); r.i32(); x.nx = r.str(8); x.nreg = r.str(8); r.i32(); x.pv = r.str(8); x.preg = r.str(8); r.i32();
    if (!r.bad && !x.name.empty()) o->routes.push_back(x); else o->bad++;
  }
#ifndef T154_MSFS2020
  else if (d->Type == SIMCONNECT_FACILITY_DATA_HOLDING_PATTERN) {
    float inbd = r.f32(); int right = r.i32(); float len = r.f32(), legMin = r.f32(), mina = r.f32(), maxa = r.f32(), spd = r.f32();
    if (r.bad) return;
    navdb::Hold h{};
    snprintf(h.id, sizeof h.id, "%s", o->id.c_str()); snprintf(h.region, sizeof h.region, "%s", o->reg.c_str()); snprintf(h.apt, sizeof h.apt, "ENRT");
    h.inbd = inbd; h.leg_min = legMin; h.leg_nm = len > 100 ? len * M2NM : len; h.turn = right ? 'R' : 'L';
    h.mina = lround(mina * M2FT); h.maxa = lround(maxa * M2FT); h.spd = lround(spd);
    o->holds.push_back(h);
  }
#endif
}
navdb::AwySeg seg(const std::string &a, const std::string &ra, const std::string &b, const std::string &rb) {
  navdb::AwySeg g{};
  snprintf(g.a, sizeof g.a, "%s", a.c_str()); snprintf(g.ra, sizeof g.ra, "%s", ra.c_str());
  snprintf(g.b, sizeof g.b, "%s", b.c_str()); snprintf(g.rb, sizeof g.rb, "%s", rb.c_str());
  g.dir = 'N';
  return g;
}
void post_fix(const WptData &W) {
  if (W.has_pos) navdb::add_proc_fix(W.id.c_str(), W.reg.c_str(), W.lat, W.lon);
  for (const Route &x : W.routes) {
    if (!x.nx.empty()) navdb::add_awy_seg(seg(W.id, W.reg, x.nx, x.nreg), x.name.c_str());
    if (!x.pv.empty()) navdb::add_awy_seg(seg(x.pv, x.preg, W.id, W.reg), x.name.c_str());
  }
  for (const navdb::Hold &h : W.holds) navdb::add_hold(h);
}
std::vector<std::string> regions_of(const std::string &id) {
  std::vector<std::string> out;
  Wix k{}; k.key = idkey(id.c_str(), id.size());
  auto lo = std::lower_bound(g_wix.begin(), g_wix.end(), k, [](const Wix &a, const Wix &b) { return a.key < b.key; });
  for (auto it = lo; it != g_wix.end() && out.size() < 8; ++it) {
    if (it->key != k.key) break;
    std::string r = cstr(it->reg, 3);
    if (std::find(out.begin(), out.end(), r) == out.end()) out.push_back(r);
  }
  return out;
}

enum JobKind { JK_CIFP, JK_FIX, JK_WALK };
int g_logFix = 0;
struct Job {
  int kind; std::string a, b, c;
  bool started = false;
  std::deque<std::pair<std::string, std::string>> q;
  std::unordered_set<std::string> seen;
  int nfix = 0, nseg = 0; double t0 = 0;
  bool guess = false;
  int js = 0; double jsT0 = 0;
  std::unique_ptr<AptData> apt; std::unique_ptr<WptData> wpt;
  struct Miss { std::string id, reg; char type; bool known, asked = false, replied = false, found = false; double lat = 0, lon = 0; };
  std::vector<Miss> miss; int stage = 0; size_t mi = 0; double stT0 = 0;
};
std::deque<std::unique_ptr<Job>> g_hi, g_lo;
std::unique_ptr<Job> g_job;
struct CifpSlot { int st = 0; std::string txt; };
std::unordered_map<std::string, CifpSlot> g_cifp;

int next_try(const Job &j, int ti) { int n = ti + 1; if (j.guess && n == kNTries - 1) n++; return n; }
std::vector<std::string> guess_regions(size_t max) {
  std::vector<std::string> out;
  const double la = t154::sim("sim/flightmodel/position/latitude"), lo = t154::sim("sim/flightmodel/position/longitude");
  std::vector<std::pair<float, int>> d;
  d.reserve(g_apt.size());
  const double cl = std::cos(la * M_PI / 180);
  for (size_t i = 0; i < g_apt.size(); i++) {
    double dl = std::remainder(g_apt[i].lon - lo, 360.0) * cl, da = g_apt[i].lat - la;
    d.push_back({(float)(da * da + dl * dl), (int)i});
  }
  std::sort(d.begin(), d.end());
  for (const auto &x : d) {
    std::string r = cstr(g_apt[x.second].reg, 3);
    if (r.size() != 2 || std::find(out.begin(), out.end(), r) != out.end()) continue;
    out.push_back(r);
    if (out.size() >= max) break;
  }
  return out;
}
long g_lastHr = 0; bool g_lastEnded = false;
const double kJsWait = 6.0;
std::unordered_map<std::string, std::string> g_jsReply;
int g_jsReplies = 0;
void js_reply(const char *buf, unsigned size, void *) {
  if (!buf || size < 3 || buf[0] != 'R' || buf[1] != '|') return;
  std::string s(buf, strnlen(buf, size));
  size_t e = s.find('\n');
  std::string id = s.substr(2, e == std::string::npos ? std::string::npos : e - 2);
  while (!id.empty() && (id.back() == ' ' || id.back() == '\r')) id.pop_back();
  if (id.empty() || id.size() > 7) return;
  if (g_jsReply.size() > 512) g_jsReply.clear();
  g_jsReply[id] = s; g_jsReplies++;
}
bool fetch_start(DWORD def, const char *ident, const char *region, char type, DataFn fn, void *ctx) {
  g_cId = g_nextId++; g_cEnded = false; g_cFn = fn; g_cCtx = ctx; g_cT0 = now_s(); g_lastReq = g_cT0; g_cSend = 0; g_min.clear(); g_cIdle = def == DEF_APT ? 10 : 4;
  HRESULT hr = type ? SimConnect_RequestFacilityData_EX1(handle(), def, g_cId, ident, region, type) : SimConnect_RequestFacilityData(handle(), def, g_cId, ident, region);
  g_lastHr = (long)hr;
  if (FAILED(hr)) { g_cId = 0; g_cFn = nullptr; return false; }
  DWORD sid = 0;
  if (SUCCEEDED(SimConnect_GetLastSentPacketID(handle(), &sid))) g_cSend = sid;
  return true;
}
bool fetch_done() { return !g_cId || g_cEnded || now_s() - g_cT0 > g_cIdle; }
void fetch_clear() { g_cId = 0; g_cFn = nullptr; g_cCtx = nullptr; }

double dist_nm(double la1, double lo1, double la2, double lo2) {
  const double k = M_PI / 180, a = std::sin(la1 * k) * std::sin(la2 * k) + std::cos(la1 * k) * std::cos(la2 * k) * std::cos((lo1 - lo2) * k);
  return std::acos((std::max)(-1.0, (std::min)(1.0, a))) / k * 60;
}
bool g_jsDead = false;
const double kNearApt = 300, kNearAptSc = 150;
void cifp_finish(Job &j) {
  CifpSlot &s = g_cifp[j.a];
  s.st = 1; s.txt = cifp_text(*j.apt);
  int nfp = proc_fixes_text(*j.apt, s.txt), left = 0; const Job::Miss *first = nullptr;
  for (const Job::Miss &m : j.miss) {
    if (m.found) { appf(s.txt, "FIXPOS:%s,%s,%.8f,%.8f;\n", m.id.c_str(), m.reg.c_str(), m.lat, m.lon); nfp++; }
    else if (!m.known) { left++; if (!first) first = &m; }
  }
  log("native: procedure fix positions: %d", nfp);
  if (!j.miss.empty()) log("native: procedures %s: %d idents still without a position%s%s", j.a.c_str(), left, first ? ", first " : "", first ? (first->id + "/" + first->reg).c_str() : "");
  log("native: airport procedures fetched on demand: %d runways, %d procedures, %.2f s", (int)j.apt->rwy.size(), (int)j.apt->procs.size(), now_s() - j.t0);
}
bool cifp_step(Job &j, bool hadReq) {
  if (j.stage == 0) {
    j.stage = 1; j.started = true; j.t0 = now_s(); j.apt.reset(new AptData);
    if (fetch_start(DEF_APT, j.a.c_str(), "", 0, fill_apt, j.apt.get())) return false;
    log("native: procedures %s: airport request failed (hr 0x%08lx)", j.a.c_str(), (unsigned long)g_lastHr);
    g_cifp[j.a].st = 2; return true;
  }
  const AptData &A = *j.apt;
  auto left = [&]() { int n = 0; for (const Job::Miss &m : j.miss) if (!m.found) n++; return n; };
  if (j.stage == 1) {
    if (!A.have) { g_cifp[j.a].st = 2; log("native: airport procedures: no such airport in the sim (%.2f s)", now_s() - j.t0); return true; }
    int nl = 0, np = 0;
    std::unordered_set<std::string> seen, placed;
    each_leg(A, [&](const Leg &l) { if (place_id(l.fix, l.ftype)) { nl++; if (good_pos(l.flat, l.flon)) { np++; placed.insert(l.fix + "|" + l.freg); } } });
    auto one = [&](const std::string &id, const std::string &reg, double la, double lo, int type) {
      if (!place_id(id, type) || good_pos(la, lo) || placed.count(id + "|" + reg) || !seen.insert(id + "|" + reg).second) return;
      Job::Miss m; m.id = id; m.reg = reg; m.type = (type == 'V' || type == 'N') ? (char)type : 'W'; m.known = false;
      const navdb::Rec *rec[32]; const int k = navdb::lookup(id.c_str(), rec, 32);
      for (int i = 0; i < k; i++) if (reg == rec[i]->region && dist_nm(rec[i]->lat, rec[i]->lon, A.lat, A.lon) < kNearApt) m.known = true;
      if (m.type != 'W' && m.known) return;
      j.miss.push_back(m);
    };
    each_leg(A, [&](const Leg &l) { one(l.fix, l.freg, l.flat, l.flon, l.ftype); });
    each_leg(A, [&](const Leg &l) { one(l.orig, l.oreg, l.olat, l.olon, l.otype); if (l.type == 17) one(l.ctr, l.creg, l.clat, l.clon, 0); });
    std::stable_sort(j.miss.begin(), j.miss.end(), [](const Job::Miss &a, const Job::Miss &b) { return !a.known && b.known; });
    int unk = 0; for (const Job::Miss &m : j.miss) if (!m.known) unk++;
    log("native: procedures %s: %d legs with a fix, %d with a position in the leg record (%d bytes); %d idents without, %d of them not in the lists%s%s; request %s",
        j.a.c_str(), nl, np, g_legBytes, (int)j.miss.size(), unk, unk ? ", first " : "", unk ? (j.miss[0].id + "/" + j.miss[0].reg).c_str() : "",
        g_lastEnded ? "ended" : "TIMED OUT (incomplete)");
    if (j.miss.empty()) { cifp_finish(j); return true; }
    j.stage = g_jsDead ? 3 : 2; j.stT0 = now_s();
  }
  if (j.stage == 2) {
    int sent = 0, open = 0, got = 0;
    for (Job::Miss &m : j.miss) {
      if (m.asked || sent >= 8) continue;
      m.asked = true; sent++;
      g_jsReply.erase(m.id);
      const std::string q = m.id + "|" + m.reg + "|" + j.a;
      fsCommBusCall("T154N_NAVQ", q.c_str(), (unsigned)q.size() + 1, FsCommBusBroadcast_JS);
    }
    for (Job::Miss &m : j.miss) {
      if (m.asked && !m.replied) {
        auto it = g_jsReply.find(m.id);
        if (it != g_jsReply.end()) {
          m.replied = true;
          navdb::SimHit h[16]; int nh = 0; char ident[8]; double best = kNearApt;
          navdb::apply_search_reply(it->second.c_str(), ident, h, 16, &nh);
          for (int i = 0; i < nh; i++) {
            if (!h[i].has_pos || m.reg != h[i].region) continue;
            const double d = dist_nm(h[i].lat, h[i].lon, A.lat, A.lon);
            if (d < best) { m.found = true; m.lat = h[i].lat; m.lon = h[i].lon; break; }
          }
        }
      }
      if (m.replied) got++; else open++;
    }
    if (open && now_s() - j.stT0 < 8) return false;
    if (!got) g_jsDead = true;
    log("native: procedures %s: cockpit search: %d of %d answered, %d positions, %.1f s", j.a.c_str(), got, (int)j.miss.size(), (int)j.miss.size() - left(), now_s() - j.stT0);
    if (!left()) { cifp_finish(j); return true; }
    j.stage = 3; j.stT0 = now_s(); j.mi = 0; hadReq = false;
  }
  if (hadReq && j.wpt && j.mi < j.miss.size()) {
    Job::Miss &m = j.miss[j.mi];
    if (j.wpt->has_pos && dist_nm(j.wpt->lat, j.wpt->lon, A.lat, A.lon) < kNearAptSc) { m.found = true; m.lat = j.wpt->lat; m.lon = j.wpt->lon; }
    double best = kNearAptSc; bool own = false;
    for (const MinHit &h : g_min) {
      if (h.id != m.id || !good_pos(h.lat, h.lon)) continue;
      const double d = dist_nm(h.lat, h.lon, A.lat, A.lon); const bool o = h.apt == j.a;
      if (d < kNearAptSc && ((o && !own) || (o == own && d < best))) { own = o; best = d; m.found = true; m.lat = h.lat; m.lon = h.lon; }
    }
    if (g_logFix++ < 200) log("native: procedures %s: waypoint request %s/%s: %s, %d records, %d candidates, position %s", j.a.c_str(), m.id.c_str(), m.reg.c_str(),
                              g_lastEnded ? "ended" : "timed out", j.wpt->recs, (int)g_min.size(), m.found ? "found" : j.wpt->has_pos ? "too far" : "none");
    j.mi++;
  }
  j.wpt.reset();
  while (j.mi < j.miss.size() && j.miss[j.mi].found) j.mi++;
  if (j.mi < j.miss.size() && now_s() - j.stT0 < 8) {
    const Job::Miss &m = j.miss[j.mi];
    j.wpt.reset(new WptData); j.wpt->id = m.id; j.wpt->reg = m.reg;
    if (!fetch_start(DEF_POS, m.id.c_str(), m.reg.c_str(), m.type, fill_wpt, j.wpt.get())) { j.wpt.reset(); j.mi++; }
    return false;
  }
  cifp_finish(j);
  return true;
}

bool pos_ends(const Job &j) {
#ifdef T154_MSFS2020
  return j.wpt->has_pos;
#else
  return j.wpt->has_pos && j.kind == JK_FIX && j.b.empty();
#endif
}
bool job_step(Job &j) {
  if (g_cId && !fetch_done()) return false;
  if (now_s() - g_lastReq < 0.020) return false;
  const bool hadReq = g_cId != 0;
  g_lastEnded = g_cEnded;
  fetch_clear();
  if (j.kind == JK_CIFP) return cifp_step(j, hadReq);
  if (j.js == 1) {
    auto it = g_jsReply.find(j.a);
    if (it == g_jsReply.end() && now_s() - j.jsT0 < kJsWait) return false;
    j.js = 2;
    if (it != g_jsReply.end()) {
      navdb::SimHit hits[16]; int nh = 0; char ident[8];
      const int added = navdb::apply_search_reply(it->second.c_str(), ident, hits, 16, &nh);
      g_jsReply.erase(it);
      for (int i = 0; i < nh; i++)
        if (hits[i].type != 'A' && j.seen.insert(j.a + "|" + hits[i].region).second) j.q.push_back({j.a, hits[i].region});
      log("native: fix %s: world-wide search %d matches, %d positions (%.2f s)", j.a.c_str(), nh, added, now_s() - j.jsT0);
#ifdef T154_MSFS2020
      if (nh == 0) navdb::fix_search_done(j.a.c_str());
#else
      if (!added) {
        j.q.clear(); j.seen.clear(); j.q.push_back({j.a, ""});
        for (const std::string &r : guess_regions(6)) j.q.push_back({j.a, r});
        for (auto &x : j.q) j.seen.insert(x.first + "|" + x.second);
        j.guess = true;
      }
#endif
    } else {
      log("native: fix %s: no world-wide search reply in %.0f s - region guess", j.a.c_str(), kJsWait);
      for (const std::string &r : guess_regions(10)) if (j.seen.insert(j.a + "|" + r).second) j.q.push_back({j.a, r});
      j.guess = !j.q.empty();
#ifdef T154_MSFS2020
      if (j.q.empty()) j.q.push_back({j.a, ""});
#else
      j.q.push_front({j.a, ""});
#endif
    }
  } else if (!j.started) {
    j.started = true; j.t0 = now_s();
    const std::string &id = j.kind == JK_FIX ? j.a : j.b, &rg = j.kind == JK_FIX ? j.b : j.c;
    if (!rg.empty()) j.q.push_back({id, rg}); else for (const std::string &r : regions_of(id)) j.q.push_back({id, r});
    if (j.q.empty()) j.q.push_back({id, ""});
    if (j.kind == JK_FIX && rg.empty() && j.q.size() == 1 && j.q.front().second.empty()) {
      g_jsReply.erase(id);
      j.q.clear(); j.js = 1; j.jsT0 = now_s();
      fsCommBusCall("T154N_NAVQ", id.c_str(), (unsigned)id.size() + 1, FsCommBusBroadcast_JS);
      if (g_logFix++ < 200) log("native: fix %s: world-wide search asked", id.c_str());
      return false;
    }
    for (auto &x : j.q) j.seen.insert(x.first + "|" + x.second);
    if (g_logFix++ < 200) log("native: %s %s %s/%s requested (%d candidates)", j.kind == JK_WALK ? "airway walk" : "fix routes", j.kind == JK_WALK ? j.a.c_str() : "", id.c_str(), rg.c_str(), (int)j.q.size());
  } else if (j.wpt && j.kind == JK_FIX && j.b.empty() && !g_min.empty() && !j.wpt->has_pos) {
    int n = 0;
    for (const MinHit &h : g_min) if (h.type == 'W' && h.id == j.a && good_pos(h.lat, h.lon)) { navdb::add_proc_fix(h.id.c_str(), h.reg.c_str(), h.lat, h.lon); n++; }
    log("native: fix %s: %d candidates from the simulator, %d waypoints with a position", j.a.c_str(), (int)g_min.size(), n);
    g_min.clear(); j.wpt.reset();
    if (n) j.q.clear();
    return false;
  } else if (j.wpt && j.wpt->routes.empty() && j.wpt->holds.empty() && !pos_ends(j) && next_try(j, j.wpt->ti) < kNTries) {
    if (g_logFix < 200 && (j.kind == JK_WALK ? j.nfix == 0 : true)) { g_logFix++; log("native: facility %s/%s attempt %d (def %lu type %c): %s, %d records", j.wpt->id.c_str(), j.wpt->reg.c_str(), j.wpt->ti, (unsigned long)kTries[j.wpt->ti].def, kTries[j.wpt->ti].type ? kTries[j.wpt->ti].type : '-', !hadReq ? "request failed" : g_lastEnded ? "ended" : "timed out", j.wpt->recs); }
    std::string id = j.wpt->id, rg = j.wpt->reg; int ti = next_try(j, j.wpt->ti);
    j.wpt.reset(new WptData); j.wpt->id = id; j.wpt->reg = rg; j.wpt->ti = ti;
    if (!fetch_start(kTries[ti].def, id.c_str(), rg.c_str(), kTries[ti].type, fill_wpt, j.wpt.get())) log("native: facility request %s/%s attempt %d failed (hr 0x%08lx)", id.c_str(), rg.c_str(), ti, (unsigned long)g_lastHr);
    return false;
  } else if (j.wpt) {
    if (g_logFix < 200 && (j.kind == JK_WALK ? j.nfix == 0 : true)) { g_logFix++; log("native: facility %s/%s attempt %d: %d records, %d routes, %d holds, %d unreadable", j.wpt->id.c_str(), j.wpt->reg.c_str(), j.wpt->ti, j.wpt->recs, (int)j.wpt->routes.size(), (int)j.wpt->holds.size(), j.wpt->bad); }
    if (!j.wpt->routes.empty() || !j.wpt->holds.empty() || j.wpt->has_pos) {
      if (j.guess && j.wpt->has_pos) { log("native: fix %s found in region %s (outside the fix list)", j.wpt->id.c_str(), j.wpt->reg.c_str()); j.q.clear(); }
      j.nfix++;
      post_fix(*j.wpt);
      if (j.kind == JK_WALK)
        for (const Route &x : j.wpt->routes) {
          if (x.name != j.a) continue;
          for (int k = 0; k < 2; k++) {
            const std::string &nid = k ? x.pv : x.nx, &nrg = k ? x.preg : x.nreg;
            if (nid.empty()) continue;
            j.nseg++;
            if (j.seen.insert(nid + "|" + nrg).second) j.q.push_back({nid, nrg});
          }
        }
    }
    j.wpt.reset();
  }
  if (j.q.empty() || j.nfix >= 600) {
    if (j.kind == JK_FIX && j.b.empty()) navdb::fix_search_done(j.a.c_str());
    if (j.kind == JK_WALK) { navdb::awy_busy(-1); log("native: airway fetched on demand: %d fixes, %d links, %.2f s", j.nfix, j.nseg, now_s() - j.t0); }
    return true;
  }
  auto cur = j.q.front(); j.q.pop_front();
  j.wpt.reset(new WptData); j.wpt->id = cur.first; j.wpt->reg = cur.second;
  if (!fetch_start(DEF_WPT, cur.first.c_str(), cur.second.c_str(), 'W', fill_wpt, j.wpt.get())) log("native: facility request %s/%s failed (hr 0x%08lx)", cur.first.c_str(), cur.second.c_str(), (unsigned long)g_lastHr);
  return false;
}

void prov_fix(const char *id, const char *region) {
  if (g_lo.size() >= 2000) return;
  std::unique_ptr<Job> j(new Job); j->kind = JK_FIX; j->a = id; j->b = region;
  g_lo.push_back(std::move(j));
}
void prov_walk(const char *name, const char *id, const char *region) {
  navdb::awy_busy(1);
  std::unique_ptr<Job> j(new Job); j->kind = JK_WALK; j->a = name; j->b = id; j->c = region;
  g_hi.push_back(std::move(j));
}
const navdb::Provider kProv = {prov_fix, prov_walk};
const char *const kEmptyAwy = "I\n1100 Version - airways are fetched from the simulator on demand\n\n99\n";
const char *const kEmptyHold = "I\n1140 Version - holds are fetched from the simulator on demand\n\n99\n";
bool g_init = false;
}

void nav_init() {
  if (g_init || !handle()) return;
  g_init = true;
  define();
  navdb::set_provider(&kProv);
  g_t0 = now_s();
  fsCommBusRegister("T154N_NAVR", js_reply, nullptr);
  start_list(L_APT);
  log("native: nav data: reading the simulator's facility lists");
}

bool nav_recv(const SIMCONNECT_RECV *r, DWORD sz) {
  switch (r->dwID) {
    case SIMCONNECT_RECV_ID_AIRPORT_LIST: case SIMCONNECT_RECV_ID_NDB_LIST: case SIMCONNECT_RECV_ID_VOR_LIST: case SIMCONNECT_RECV_ID_WAYPOINT_LIST: {
      auto *m = (const SIMCONNECT_RECV_FACILITIES_LIST *)r;
      int t = (int)m->dwRequestID - (int)REQ_LIST0;
      if (t >= 0 && t < L_N) list_msg(t, m, sz);
      return true;
    }
    case SIMCONNECT_RECV_ID_FACILITY_DATA: {
      auto *d = (const SIMCONNECT_RECV_FACILITY_DATA *)r;
      size_t n = sz > offsetof(SIMCONNECT_RECV_FACILITY_DATA, Data) ? sz - offsetof(SIMCONNECT_RECV_FACILITY_DATA, Data) : 0;
      if (g_cId && d->UserRequestId == g_cId && g_cFn) { g_cT0 = now_s(); g_cFn(g_cCtx, d, n); }
      return true;
    }
    case SIMCONNECT_RECV_ID_FACILITY_MINIMAL_LIST: {
      auto *m = (const SIMCONNECT_RECV_LIST_TEMPLATE *)r;
      const size_t h = sizeof(SIMCONNECT_RECV_LIST_TEMPLATE), rs = sizeof(SIMCONNECT_FACILITY_MINIMAL);
      if (sz < h || !g_cId || m->dwRequestID != g_cId) { static int no = 0; if (++no <= 5) log("native: minimal list for request %lu not expected", sz < h ? 0ul : (unsigned long)m->dwRequestID); return true; }
      const size_t n = (std::min)((size_t)m->dwArraySize, (sz - h) / rs);
      for (size_t i = 0; i < n && g_min.size() < 64; i++) {
        SIMCONNECT_FACILITY_MINIMAL f; memcpy(&f, (const char *)m + h + i * rs, rs);
        g_min.push_back({f.icao.Type, cstr(f.icao.Ident, sizeof f.icao.Ident), cstr(f.icao.Region, sizeof f.icao.Region), cstr(f.icao.Airport, sizeof f.icao.Airport), f.lla.Latitude, f.lla.Longitude});
      }
      g_cT0 = now_s();
      if (m->dwEntryNumber + 1 >= m->dwOutOf) g_cEnded = true;
      return true;
    }
    case SIMCONNECT_RECV_ID_FACILITY_DATA_END:
      if (g_cId && ((const SIMCONNECT_RECV_FACILITY_DATA_END *)r)->RequestId == g_cId) g_cEnded = true;
      return true;
    case SIMCONNECT_RECV_ID_EXCEPTION: {
      auto *e = (const SIMCONNECT_RECV_EXCEPTION *)r;
      if (g_cId && g_cSend && e->dwSendID == g_cSend) g_cEnded = true;
      for (const FieldSend &f : g_fieldSend) {
        if (f.send != e->dwSendID) continue;
        if (f.leg >= 0) g_legNo[f.leg] = true;
        static std::unordered_set<std::string> told;
        if (told.insert(std::to_string(f.def) + f.name).second) log("native: facility field %s refused (definition %lu, exception %lu, send %lu)", f.name.c_str(), (unsigned long)f.def, (unsigned long)e->dwException, (unsigned long)f.send);
        return true;
      }
      static int n = 0;
      if (++n <= 20) log("native: SimConnect exception %lu (send %lu)", (unsigned long)e->dwException, (unsigned long)e->dwSendID);
      return true;
    }
    default: return false;
  }
}

void nav_poll() {
  if (!g_init) return;
  if (!g_core && g_list >= 0 && g_list < L_N && !g_failed && now_s() - g_listLast > 60) {
    g_failed = true;
    log("native: nav data: facility list %d gave nothing for 60 s (%d records so far) - nav database stays empty", g_list, g_cnt[g_list]);
  }
  if (!g_core) { list_work(3.0); return; }
  const double t0 = now_ms();
  while (now_ms() - t0 < 2.0) {
    if (!g_job) {
      std::deque<std::unique_ptr<Job>> &q = !g_hi.empty() ? g_hi : g_lo;
      if (q.empty()) return;
      g_job = std::move(q.front()); q.pop_front();
    }
    if (job_step(*g_job)) { g_job.reset(); continue; }
    return;
  }
}

int nav_resolve(const std::string &rel, std::string *data) {
  data->clear();
  auto put = [&](const std::string &s) { *data = s; };
  const std::string cust = "nav/Custom Data/";
  if (rel.compare(0, cust.size(), cust) != 0) return 2;
  std::string name = rel.substr(cust.size());
  if (name == "earth_awy.dat") { put(kEmptyAwy); return 1; }
  if (name == "earth_hold.dat") { put(kEmptyHold); return 1; }
  if (name.compare(0, 5, "CIFP/") == 0) {
    if (!g_core) return g_failed ? 2 : 0;
    std::string icao = name.substr(5);
    size_t dot = icao.find('.');
    if (dot != std::string::npos) icao.resize(dot);
    if (icao.empty() || icao.size() > 8 || icao.find_first_of("/\\.") != std::string::npos) return 2;
    for (char &c : icao) c = (char)toupper((unsigned char)c);
    auto it = g_cifp.find(icao);
    if (it == g_cifp.end()) {
      g_cifp[icao] = CifpSlot{};
      std::unique_ptr<Job> j(new Job); j->kind = JK_CIFP; j->a = icao;
      g_hi.push_back(std::move(j));
      return 0;
    }
    if (it->second.st == 0) return 0;
    int st = it->second.st;
    if (st == 1) data->swap(it->second.txt);
    g_cifp.erase(it);
    return st;
  }
  int t = name == "earth_aptmeta.dat" ? T_APT : name == "earth_nav.dat" ? T_NAV : name == "earth_fix.dat" ? T_FIX : name == "cycle_info.txt" ? T_CYC : -1;
  if (t < 0) return 2;
  if (!g_core) return g_failed ? 2 : 0;
  if (t == T_CYC) { *data = g_txt[t]; return 1; }
  data->swap(g_txt[t]);
  std::string().swap(g_txt[t]);
  return 1;
}

}
}
#endif
