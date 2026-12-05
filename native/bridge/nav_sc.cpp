// Tu-154M systems bridge: navigation data from the simulator (see nav_sc.h).
// One worker thread with its own SimConnect connection ("Tu154M_NavData"), so the main SimLink loop is untouched.
// Everything is read live from the sim and kept in memory only - nothing is written to disk, nothing is cached across runs:
//   * SimConnect_RequestAllFacilities lists (airports / waypoints / NDB / VOR+ILS, about 0.1 s) -> X-Plane-format text for
//     navdb.cpp (cycle_info, earth_fix, earth_nav, earth_aptmeta). No detail requests for these.
//   * on demand, ONE request at a time (a request flood froze the user's sim on 03/12):
//       - an airport's runways + SIDs / STARs / approaches (RequestFacilityData) -> CIFP text, when the UNS opens it
//       - a fix's ROUTE + HOLDING_PATTERN records (airways through it, published holds), for flight plan fixes
//       - an airway walk (follow NEXT / PREV of the named route fix by fix), when the pilot enters an airway
// PRIVACY: nav data contents (idents, coordinates, procedures) are never logged - only counts, times and states.
#include "nav_sc.h"
#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdarg>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "sc_bridge.h"
#include "simlink.h"

#ifdef T154_BRIDGE_MOCK
namespace t154 { namespace bridge { namespace navsc {
bool enabled() { return false; }
int resolve(const std::string &, std::vector<char> *) { return 2; }
void poll() {}
void shutdown() {}
const char *status() { return ""; }
void remote_mode(bool) {}
bool remote_take(std::string *) { return false; }
void remote_put(const std::string &, int, const std::string &) {}
int host_fetch(const std::string &, std::string *) { return 2; }
void host_awy(int, const std::string &) {}
bool host_awy_take(int *, std::string *) { return false; }
void remote_awy(const std::string &) {}
}}}
#else

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <SimConnect.h>
#include "sys/avx/navdb.h"

namespace t154 {
namespace bridge {
namespace navsc {
static bool remote_on();                          // shared cockpit guest: nav data from the host (below)
static void remote_ask(const std::string &req);
namespace {

namespace navdb = t154::avx::navdb;
const double M2FT = 3.28083989501312;
const double M2NM = 1.0 / 1852.0;
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

// ------------------------------------------------------------------ small utils
std::wstring widen(const std::string &s) {
  if (s.empty()) return L"";
  int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
  std::wstring w(n, 0);
  MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
  return w;
}
void appf(std::string &s, const char *fmt, ...) {
  char b[1024];
  va_list a; va_start(a, fmt);
  int n = vsnprintf(b, sizeof b, fmt, a);
  va_end(a);
  if (n > 0) s.append(b, n < (int)sizeof b ? n : (int)sizeof b - 1);
}
std::string cstr(const char *p, size_t n) { size_t k = 0; while (k < n && p[k]) k++; std::string s(p, k); while (!s.empty() && s.back() == ' ') s.pop_back(); return s; }
std::string nospace(std::string s) { for (char &c : s) if (c == ' ' || c == '\t' || c == ',' || c == ';' || (unsigned char)c < 32) c = '_'; return s; }
double now_s() { return GetTickCount64() / 1000.0; }
double norm360(double v) { while (v < 0) v += 360; while (v >= 360) v -= 360; return v; }

// sequential reader over one facility data record (the fields come packed in definition order)
struct Rd {
  const uint8_t *p, *e; bool bad = false;
  Rd(const void *d, size_t n) : p((const uint8_t *)d), e((const uint8_t *)d + n) {}
  bool need(size_t n) { if (p + n > e) { bad = true; return false; } return true; }
  int32_t i32() { int32_t v = 0; if (need(4)) { memcpy(&v, p, 4); p += 4; } return v; }
  float f32() { float v = 0; if (need(4)) { memcpy(&v, p, 4); p += 4; } return v; }
  double f64() { double v = 0; if (need(8)) { memcpy(&v, p, 8); p += 8; } return v; }
  std::string str(size_t n) { std::string s; if (need(n)) { s = cstr((const char *)p, n); p += n; } return s; }
};

// ------------------------------------------------------------------ shared state (main thread <-> worker), all under g_m
typedef std::shared_ptr<const std::string> Text;
std::mutex g_m;
std::atomic<bool> g_stop{false};
std::thread g_thr;
bool g_started = false, g_enabled = false, g_checked = false;
std::unordered_map<std::string, Text> g_core;       // "earth_fix.dat" ... once the facility lists are in (memory only)
std::string g_community;                            // Community folder (parent of our package), "" = unknown
struct CifpSlot { int st = 0; Text txt; };          // 0 fetching, 1 ready, 2 none
std::unordered_map<std::string, CifpSlot> g_cifp;   // dropped once handed over (navdb keeps the parsed data)
enum JobKind { JK_CIFP, JK_FIX, JK_WALK };
struct Job { int kind; std::string a, b, c; int tag = 0; };   // tag: shared cockpit crew member (0 = this PC)
std::deque<Job> g_hi, g_lo;                         // hi: airport procedures + airway walks (pilot waiting), lo: plan fixes
enum ResKind { RK_SEG, RK_HOLD, RK_WALK_DONE };
struct Res { int kind; navdb::AwySeg seg; std::string name; navdb::Hold hold; int tag = 0; };
int g_curTag = 0;   // worker: the job being run (results carry it)
std::deque<Res> g_res;                              // applied to navdb on the main thread (poll)
char g_status[160] = "";

void set_status(const char *fmt, ...) {
  char b[160];
  va_list a; va_start(a, fmt);
  vsnprintf(b, sizeof b, fmt, a);
  va_end(a);
  { std::lock_guard<std::mutex> lk(g_m); snprintf(g_status, sizeof g_status, "%s", b); }
  host_logf("NAV", "%s", b);
}

// ------------------------------------------------------------------ facility lists (typed lists, MSFS 2024)
struct Fac {
  char type; char id[9], reg[3]; double lat, lon, alt; float magvar = 0; uint32_t freq = 0, flags = 0; float loc = 0, gs = 0;
  double glat = 0, glon = 0, galt = 0;
};
enum { L_APT, L_WPT, L_NDB, L_VOR, L_N };
// 05/12 user (database empty in MSFS 2020): the MSFS 2020 SimConnect lists carry a 6-character ident (9 in MSFS 2024), so
// every record is 3 bytes shorter - parsed with these 2020 layouts (SimConnect.h of the 2020 SDK, pack 1)
#pragma pack(push, 1)
struct F20Apt { char Ident[6]; char Region[3]; double Latitude, Longitude, Altitude; };
struct F20Wpt : F20Apt { float fMagVar; };
struct F20Ndb : F20Wpt { DWORD fFrequency; };
struct F20Vor : F20Ndb { DWORD Flags; float fLocalizer; double GlideLat, GlideLon, GlideAlt; float fGlideSlopeAngle; };
#pragma pack(pop)
template <class V> void extra_vor(Fac &x, const V &d) {
  x.magvar = d.fMagVar; x.freq = d.fFrequency; x.flags = d.Flags; x.loc = d.fLocalizer;
  x.glat = d.GlideLat; x.glon = d.GlideLon; x.galt = d.GlideAlt; x.gs = d.fGlideSlopeAngle;
}
void extra(Fac &, const F20Apt &) {}
void extra(Fac &x, const F20Wpt &d) { x.magvar = d.fMagVar; }
void extra(Fac &x, const F20Ndb &d) { x.magvar = d.fMagVar; x.freq = d.fFrequency; }
void extra(Fac &x, const F20Vor &d) { extra_vor(x, d); }
void extra(Fac &, const SIMCONNECT_DATA_FACILITY_AIRPORT &) {}
void extra(Fac &x, const SIMCONNECT_DATA_FACILITY_WAYPOINT &d) { x.magvar = d.fMagVar; }
void extra(Fac &x, const SIMCONNECT_DATA_FACILITY_NDB &d) { x.magvar = d.fMagVar; x.freq = d.fFrequency; }
void extra(Fac &x, const SIMCONNECT_DATA_FACILITY_VOR &d) {
  x.magvar = d.fMagVar; x.freq = d.fFrequency; x.flags = d.Flags; x.loc = d.fLocalizer;
  x.glat = d.GlideLat; x.glon = d.GlideLon; x.galt = d.GlideAlt; x.gs = d.fGlideSlopeAngle;
}

// ------------------------------------------------------------------ SimConnect worker
enum : DWORD { DEF_WPT = 3, DEF_APT = 4 };
enum : DWORD { REQ_LIST0 = 1, REQ_ONE0 = 1000 };

typedef void (*DataFn)(void *ctx, const SIMCONNECT_RECV_FACILITY_DATA *d, size_t n);

class Worker {
 public:
  HANDLE h = nullptr, ev = nullptr;
  bool alive = false;
  std::vector<Fac> L[L_N];
  bool listDone[L_N] = {};
  std::vector<int> wptSorted;                    // waypoint list indices sorted by ident (fix lookup without a region)
  std::unordered_map<DWORD, DWORD> sendToReq;    // send id -> request id (exceptions)
  double lastMsg = 0, lastReq = 0;
  DWORD cId = 0; bool cEnded = false; DataFn cFn = nullptr; void *cCtx = nullptr;   // the ONE request in flight
  DWORD nextId = REQ_ONE0;
  DWORD simMajor = 0;                            // 11 = MSFS 2020, 12 = MSFS 2024 (SIMCONNECT_RECV_OPEN)

  bool open() {
    if (!ev) ev = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (FAILED(SimConnect_Open(&h, "Tu154M_NavData", nullptr, 0, ev, 0))) { h = nullptr; return false; }
    alive = true; lastMsg = now_s();
    define();
    return true;
  }
  void close() { if (h) SimConnect_Close(h); h = nullptr; alive = false; sendToReq.clear(); }

  void add(DWORD def, const char *f) { SimConnect_AddToFacilityDefinition(h, def, f); }
  void define() {
    add(DEF_WPT, "OPEN WAYPOINT");
    for (const char *f : {"N_ROUTES", "N_HOLDING_PATTERNS", "MAGVAR"}) add(DEF_WPT, f);
    add(DEF_WPT, "OPEN ROUTE");
    for (const char *f : {"NAME", "TYPE", "NEXT_ICAO", "NEXT_REGION", "NEXT_TYPE", "PREV_ICAO", "PREV_REGION", "PREV_TYPE"}) add(DEF_WPT, f);
    add(DEF_WPT, "CLOSE ROUTE");
    add(DEF_WPT, "OPEN HOLDING_PATTERN");
    for (const char *f : {"INBOUND_HOLDING_COURSE", "TURN_RIGHT", "LEG_LENGTH", "LEG_TIME", "MIN_ALTITUDE", "MAX_ALTITUDE", "HOLD_SPEED"}) add(DEF_WPT, f);
    add(DEF_WPT, "CLOSE HOLDING_PATTERN");
    add(DEF_WPT, "CLOSE WAYPOINT");
    define_airport();
  }
  static const char *const *leg_fields() {
    static const char *const F[] = {"TYPE", "FIX_ICAO", "FIX_REGION", "FIX_TYPE", "FLY_OVER", "DISTANCE_MINUTE", "TRUE_DEGREE", "TURN_DIRECTION",
                                    "ORIGIN_ICAO", "ORIGIN_REGION", "ORIGIN_TYPE", "THETA", "RHO", "COURSE", "ROUTE_DISTANCE", "APPROACH_ALT_DESC",
                                    "ALTITUDE1", "ALTITUDE2", "SPEED_LIMIT", "VERTICAL_ANGLE", "ARC_CENTER_FIX_ICAO", "ARC_CENTER_FIX_REGION",
                                    "RADIUS", "IS_IAF", "IS_IF", "IS_FAF", "IS_MAP", nullptr};
    return F;
  }
  void legs(const char *child) {
    char b[64];
    snprintf(b, sizeof b, "OPEN %s", child); add(DEF_APT, b);
    for (const char *const *f = leg_fields(); *f; f++) add(DEF_APT, *f);
    snprintf(b, sizeof b, "CLOSE %s", child); add(DEF_APT, b);
  }
  // legs are defined FIRST in every container, so a leg record always belongs to the last container record received
  void define_airport() {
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
  }

  template <class T>
  void on_typed_list(int t, const SIMCONNECT_RECV_FACILITIES_LIST *m, char type) {
    const T *d = (const T *)((const uint8_t *)m + sizeof(SIMCONNECT_RECV_FACILITIES_LIST));
    for (DWORD i = 0; i < m->dwArraySize; i++) {
      Fac x{};
      x.type = type;
      memcpy(x.id, d[i].Ident, std::min<size_t>(8, sizeof d[i].Ident)); memcpy(x.reg, d[i].Region, 2);
      x.lat = d[i].Latitude; x.lon = d[i].Longitude; x.alt = d[i].Altitude;
      extra(x, d[i]);
      L[t].push_back(x);
    }
    if (m->dwEntryNumber + 1 >= m->dwOutOf) listDone[t] = true;
  }
  void req_end(DWORD id) { if (cId && id == cId) cEnded = true; }
  // dispatch everything waiting; wait up to ms for the next message
  void pump(int ms) {
    if (!h) return;
    if (ms > 0) WaitForSingleObject(ev, ms);
    SIMCONNECT_RECV *r; DWORD sz;
    int k = 0;
    while (k++ < 20000 && SUCCEEDED(SimConnect_GetNextDispatch(h, &r, &sz))) {
      lastMsg = now_s();
      switch (r->dwID) {
        case SIMCONNECT_RECV_ID_AIRPORT_LIST: { auto *m = (SIMCONNECT_RECV_FACILITIES_LIST *)r; if ((int)m->dwRequestID - REQ_LIST0 == L_APT) { if (simMajor == 11) on_typed_list<F20Apt>(L_APT, m, 'A'); else on_typed_list<SIMCONNECT_DATA_FACILITY_AIRPORT>(L_APT, m, 'A'); } break; }
        case SIMCONNECT_RECV_ID_WAYPOINT_LIST: { auto *m = (SIMCONNECT_RECV_FACILITIES_LIST *)r; if ((int)m->dwRequestID - REQ_LIST0 == L_WPT) { if (simMajor == 11) on_typed_list<F20Wpt>(L_WPT, m, 'W'); else on_typed_list<SIMCONNECT_DATA_FACILITY_WAYPOINT>(L_WPT, m, 'W'); } break; }
        case SIMCONNECT_RECV_ID_NDB_LIST: { auto *m = (SIMCONNECT_RECV_FACILITIES_LIST *)r; if ((int)m->dwRequestID - REQ_LIST0 == L_NDB) { if (simMajor == 11) on_typed_list<F20Ndb>(L_NDB, m, 'N'); else on_typed_list<SIMCONNECT_DATA_FACILITY_NDB>(L_NDB, m, 'N'); } break; }
        case SIMCONNECT_RECV_ID_VOR_LIST: { auto *m = (SIMCONNECT_RECV_FACILITIES_LIST *)r; if ((int)m->dwRequestID - REQ_LIST0 == L_VOR) { if (simMajor == 11) on_typed_list<F20Vor>(L_VOR, m, 'V'); else on_typed_list<SIMCONNECT_DATA_FACILITY_VOR>(L_VOR, m, 'V'); } break; }
        case SIMCONNECT_RECV_ID_FACILITY_DATA: {
          auto *d = (SIMCONNECT_RECV_FACILITY_DATA *)r;
          size_t n = sz > offsetof(SIMCONNECT_RECV_FACILITY_DATA, Data) ? sz - offsetof(SIMCONNECT_RECV_FACILITY_DATA, Data) : 0;
          if (cId && d->UserRequestId == cId && cFn) cFn(cCtx, d, n);
          break;
        }
        case SIMCONNECT_RECV_ID_FACILITY_DATA_END: req_end(((SIMCONNECT_RECV_FACILITY_DATA_END *)r)->RequestId); break;
        case SIMCONNECT_RECV_ID_EXCEPTION: {
          auto *e = (SIMCONNECT_RECV_EXCEPTION *)r;
          auto it = sendToReq.find(e->dwSendID);
          if (it != sendToReq.end()) { req_end(it->second); sendToReq.erase(it); }
          break;
        }
        case SIMCONNECT_RECV_ID_QUIT: alive = false; break;
        case SIMCONNECT_RECV_ID_OPEN: simMajor = ((SIMCONNECT_RECV_OPEN *)r)->dwApplicationVersionMajor; break;
        default: break;
      }
    }
  }
  // ONE facility request, waited for (type V / N / W for EX1, 0 = airport via the plain call). Requests are spaced by
  // at least 20 ms, so the sim never sees more than ~50 per second from us.
  bool fetch(DWORD def, const char *ident, const char *region, char type, DataFn fn, void *ctx) {
    double gap = 0.020 - (now_s() - lastReq);
    if (gap > 0) Sleep((DWORD)(gap * 1000) + 1);
    lastReq = now_s();
    cId = nextId++; cEnded = false; cFn = fn; cCtx = ctx;
    HRESULT hr = type ? SimConnect_RequestFacilityData_EX1(h, def, cId, ident, region, type) : SimConnect_RequestFacilityData(h, def, cId, ident, region);
    bool ok = SUCCEEDED(hr);
    if (ok) {
      DWORD sid = 0;
      if (SUCCEEDED(SimConnect_GetLastSentPacketID(h, &sid))) { sendToReq[sid] = cId; if (sendToReq.size() > 256) sendToReq.clear(); }
      double t0 = now_s();
      while (alive && !g_stop && !cEnded && now_s() - t0 < 10) pump(20);
      ok = cEnded;
    }
    cFn = nullptr; cId = 0;
    return ok;
  }

  bool lists() {
    for (int t = 0; t < L_N; t++) { L[t].clear(); listDone[t] = false; }
    static const SIMCONNECT_FACILITY_LIST_TYPE T[L_N] = {SIMCONNECT_FACILITY_LIST_TYPE_AIRPORT, SIMCONNECT_FACILITY_LIST_TYPE_WAYPOINT,
                                                          SIMCONNECT_FACILITY_LIST_TYPE_NDB, SIMCONNECT_FACILITY_LIST_TYPE_VOR};
    { double tw = now_s(); while (alive && !simMajor && now_s() - tw < 3) pump(50); }   // OPEN tells which simulator
    if (simMajor == 11) set_status("nav data: MSFS 2020 - reading the facility lists (RequestFacilitiesList)");
    for (int t = 0; t < L_N; t++) {
      if (simMajor == 11) SimConnect_RequestFacilitiesList(h, T[t], REQ_LIST0 + t);   // MSFS 2020 has no RequestAllFacilities
      else SimConnect_RequestAllFacilities(h, T[t], REQ_LIST0 + t);
    }
    double t0 = now_s();
    while (alive && !g_stop) {
      pump(50);
      bool all = true;
      for (int t = 0; t < L_N; t++) all = all && listDone[t];
      if (all) {
        wptSorted.resize(L[L_WPT].size());
        for (size_t i = 0; i < wptSorted.size(); i++) wptSorted[i] = (int)i;
        std::sort(wptSorted.begin(), wptSorted.end(), [this](int a, int b) { return strncmp(L[L_WPT][a].id, L[L_WPT][b].id, 9) < 0; });
        return true;
      }
      if (now_s() - lastMsg > 60 || now_s() - t0 > 600) return false;
    }
    return false;
  }
  // regions of the waypoint records with this ident (fix given without a region)
  std::vector<std::string> regions_of(const std::string &id) {
    std::vector<std::string> out;
    auto lo = std::lower_bound(wptSorted.begin(), wptSorted.end(), id, [this](int a, const std::string &k) { return strncmp(L[L_WPT][a].id, k.c_str(), 9) < 0; });
    for (auto it = lo; it != wptSorted.end() && out.size() < 8; ++it) {
      const Fac &f = L[L_WPT][*it];
      if (strncmp(f.id, id.c_str(), 9) != 0) break;
      std::string r = cstr(f.reg, 3);
      if (std::find(out.begin(), out.end(), r) == out.end()) out.push_back(r);
    }
    return out;
  }
};

// ------------------------------------------------------------------ core text (from the lists alone)
// The typed lists carry no names / ranges / DME bias, so: navaid name = ident, range VOR 130 / NDB 50 / ILS 18 nm.
struct AptGrid {
  const std::vector<Fac> *apts; std::unordered_map<int, std::vector<int>> cell;   // 1-degree cells of the airport list
  explicit AptGrid(const std::vector<Fac> &a) : apts(&a) {
    for (int i = 0; i < (int)a.size(); i++) cell[(int)std::floor(a[i].lat) * 1000 + (int)std::floor(a[i].lon)].push_back(i);
  }
  std::string nearest(double lat, double lon) const {   // ILS / LOC airport: nearest airport within 8 nm
    int best = -1; double bd = 1e9;
    for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) {
      auto it = cell.find(((int)std::floor(lat) + dy) * 1000 + (int)std::floor(lon) + dx);
      if (it == cell.end()) continue;
      for (int i : it->second) {
        const Fac &a = (*apts)[i];
        double dl = (a.lon - lon) * std::cos(lat * M_PI / 180), da = a.lat - lat, d = (da * da + dl * dl) * 3600;
        if (d < bd) { bd = d; best = i; }
      }
    }
    return (best >= 0 && bd < 64) ? cstr((*apts)[best].id, 9) : std::string("ENRT");
  }
};
const char *reg_or(const Fac &f) { return f.reg[0] ? f.reg : "--"; }

std::string nav_text(const Worker &w, int *nN, int *nV, int *nD, int *nI) {
  std::string o = "I\n1150 Version - generated by Tu154M_Systems from the simulator's navigation database\n\n";
  for (const Fac &f : w.L[L_NDB]) {
    std::string id = cstr(f.id, 9);
    if (id.empty()) continue;
    appf(o, " 2 %13.9f %14.9f %6d %8u %5d %10.3f %5s ENRT %s %s\n", f.lat, f.lon, (int)lround(f.alt * M2FT), (unsigned)lround(f.freq / 1000.0), 50, 0.0,
         id.c_str(), reg_or(f), id.c_str());
    (*nN)++;
  }
  AptGrid grid(w.L[L_APT]);
  for (const Fac &f : w.L[L_VOR]) {
    std::string id = cstr(f.id, 9);
    if (id.empty()) continue;
    int f10k = (int)lround(f.freq / 10000.0);
    double decl = -f.magvar;   // MSFS MAGVAR: degrees, positive = west -> east-positive declination
    if (decl > 180) decl -= 360; else if (decl < -180) decl += 360;
    bool nav = f.flags & 1, loc = f.flags & 2, gs = f.flags & 4, dme = f.flags & 8;
    if (loc) {
      // MSFS localizer course is MAGNETIC (03/12, detail record: EPKK KRW 252 / EPPO POZ 282 = X-Plane's magnetic part)
      double mag = norm360(f.loc), tru = norm360(f.loc + decl);
      std::string apt = grid.nearest(f.lat, f.lon);
      appf(o, "%2d %13.9f %14.9f %6d %8d %5d %10.3f %5s %s %s -- %s\n", gs ? 4 : 5, f.lat, f.lon, (int)lround(f.alt * M2FT), f10k, 18,
           std::floor(mag + 0.5) * 360.0 + tru, id.c_str(), apt.c_str(), reg_or(f), gs ? "ILS" : "LOC");
      if (gs) appf(o, " 6 %13.9f %14.9f %6d %8d %5d %10.3f %5s %s %s -- GS\n", f.glat, f.glon, (int)lround(f.galt * M2FT), f10k, 10,
                   std::floor(f.gs * 100 + 0.5) * 1000.0 + tru, id.c_str(), apt.c_str(), reg_or(f));
      if (dme) appf(o, "12 %13.9f %14.9f %6d %8d %5d %10.3f %5s %s %s -- DME-ILS\n", f.lat, f.lon, (int)lround(f.alt * M2FT), f10k, 18, 0.0,
                    id.c_str(), apt.c_str(), reg_or(f));
      (*nI)++;
      continue;
    }
    if (nav || !dme) {
      appf(o, " 3 %13.9f %14.9f %6d %8d %5d %10.3f %5s ENRT %s %s\n", f.lat, f.lon, (int)lround(f.alt * M2FT), f10k, 130, decl, id.c_str(), reg_or(f),
           id.c_str());
      (*nV)++;
    }
    if (dme) {
      appf(o, "%2d %13.9f %14.9f %6d %8d %5d %10.3f %5s ENRT %s %s\n", (nav || !dme) ? 12 : 13, f.lat, f.lon, (int)lround(f.alt * M2FT), f10k, 130, 0.0,
           id.c_str(), reg_or(f), id.c_str());
      if (!nav) (*nD)++;
    }
  }
  return o + "99\n";
}
std::string fix_text(const Worker &w, int *nf) {
  // waypoints that duplicate a VOR / NDB at the same place are left out, as in X-Plane's earth_fix.dat
  std::unordered_set<std::string> navAt;
  auto key = [](const Fac &f) { char b[48]; snprintf(b, sizeof b, "%s|%d|%d", cstr(f.id, 9).c_str(), (int)lround(f.lat * 100), (int)lround(f.lon * 100)); return std::string(b); };
  for (int t : {L_NDB, L_VOR}) for (const Fac &f : w.L[t]) navAt.insert(key(f));
  std::string o = "I\n1101 Version - generated by Tu154M_Systems from the simulator's navigation database\n\n";
  for (const Fac &f : w.L[L_WPT]) {
    std::string id = cstr(f.id, 9);
    if (id.empty() || navAt.count(key(f))) continue;
    appf(o, "%13.9f %14.9f %s ENRT %s 11 0\n", f.lat, f.lon, id.c_str(), reg_or(f));
    (*nf)++;
  }
  return o + "99\n";
}
std::string apt_text(const Worker &w) {
  std::string o = "I\n1210 Version - generated by Tu154M_Systems from the simulator's navigation database\n\n";
  for (const Fac &f : w.L[L_APT]) {
    std::string id = cstr(f.id, 9);
    if (!id.empty()) appf(o, "%s %s %13.9f %14.9f %6d P 0 0 0 0\n", id.c_str(), reg_or(f), f.lat, f.lon, (int)lround(f.alt * M2FT));
  }
  return o + "99\n";
}

// AIRAC label for the UNS: a nav data package in Community (e.g. Navigraph's manifest title "AIRAC Cycle 2609 rev.1",
// package metadata only - the data itself is read through SimConnect like the built-in data). None = built-in data.
std::string cycle_info_text() {
  std::string cyc, title;
  if (!g_community.empty()) {
    WIN32_FIND_DATAW fd;
    HANDLE f = FindFirstFileW(widen(g_community + "\\*").c_str(), &fd);
    if (f != INVALID_HANDLE_VALUE) {
      do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] == L'.') continue;
        std::wstring mp = widen(g_community) + L"\\" + fd.cFileName + L"\\manifest.json";
        FILE *mf = _wfopen(mp.c_str(), L"rb");
        if (!mf) continue;
        char b[4096];
        size_t n = fread(b, 1, sizeof b - 1, mf);
        fclose(mf);
        b[n] = 0;
        if (!strstr(b, "CUSTOM_NAVDATA")) continue;
        const char *t = strstr(b, "\"title\"");
        if (!t) continue;
        t = strchr(t + 7, '"');
        if (!t) continue;
        const char *e = strchr(t + 1, '"');
        if (!e) continue;
        std::string tt(t + 1, e - t - 1);
        size_t p = tt.find("Cycle ");
        if (p == std::string::npos || p + 10 > tt.size()) continue;
        std::string c = tt.substr(p + 6, 4);
        bool dig = true;
        for (char ch : c) dig = dig && isdigit((unsigned char)ch);
        if (dig && c > cyc) { cyc = c; title = tt; }
      } while (FindNextFileW(f, &fd));
      FindClose(f);
    }
  }
  std::string o;
  if (!cyc.empty()) appf(o, "AIRAC cycle    : %s\nVersion        : 1\nValid (from/to): %s (simulator)\n", cyc.c_str(), nospace(title).c_str());
  else o = "AIRAC cycle    : ----\nVersion        : 1\nValid (from/to): MSFS built-in navigation data\n";
  return o;
}

// ------------------------------------------------------------------ CIFP (one airport)
struct Leg {
  int type; std::string fix, freg; int ftype, flyover, distMin, trueDeg, turn; std::string orig, oreg; int otype;
  float theta, rho, course, dist; int altDesc; float alt1, alt2, spd, vang; std::string ctr, creg; float radius; int iaf, iff, faf, map;
};
struct Cont { int kind; std::string name; int rwNum = 0, rwDes = 0, type = 0, suffix = 0; std::vector<Leg> legs, missed; std::string iaf; int want = 0, wantMissed = 0; };
struct Rwy { double lat, lon, alt; float hdg, len; int pn, pd, sn, sd; float pthr = 0, sthr = 0; int pen = 0, sen = 0; int pav = 0; };
struct AptData {
  bool have = false; double lat = 0, lon = 0, alt = 0; float magvar = 0;
  std::vector<Rwy> rwy;
  // procedures: DEPARTURE / ARRIVAL with their transitions, APPROACH with transitions
  // deques: element addresses stay valid while records are appended (open[] points into them)
  struct Proc { int kind; Cont main; std::deque<Cont> rwt, ent, apt; };
  std::deque<Proc> procs;
  std::vector<Cont *> open;   // containers in arrival order; a leg goes to the newest one still expecting legs
  Proc *cur = nullptr;
  void take_leg(const Leg &l) {
    for (size_t i = open.size(); i-- > 0;) if (open[i]->want > 0) { open[i]->legs.push_back(l); open[i]->want--; return; }
    if (cur) cur->main.legs.push_back(l);   // counts not as expected: keep the leg with the procedure
  }
};
enum { CK_DEP, CK_ARR, CK_APP, CK_RWT, CK_ENT, CK_APT };
Leg read_leg(Rd &r) {
  Leg l;
  l.type = r.i32(); l.fix = r.str(8); l.freg = r.str(8); l.ftype = r.i32(); l.flyover = r.i32(); l.distMin = r.i32(); l.trueDeg = r.i32(); l.turn = r.i32();
  l.orig = r.str(8); l.oreg = r.str(8); l.otype = r.i32(); l.theta = r.f32(); l.rho = r.f32(); l.course = r.f32(); l.dist = r.f32(); l.altDesc = r.i32();
  l.alt1 = r.f32(); l.alt2 = r.f32(); l.spd = r.f32(); l.vang = r.f32(); l.ctr = r.str(8); l.creg = r.str(8);
  // 05/12 user (no SID/STAR in MSFS 2020): MSFS 2020 legs have no RADIUS field (the definition skips it), so the record is 4 bytes
  // shorter - read it only when the 5 trailing fields are all there, otherwise every leg came out short and was dropped
  l.radius = (r.e - r.p) >= 20 ? r.f32() : 0.f;
  l.iaf = r.i32(); l.iff = r.i32(); l.faf = r.i32(); l.map = r.i32();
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
      A->procs.push_back(p); A->cur = &A->procs.back(); A->open.clear();   // approach legs (transitions) never go to the final segment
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
// one X-Plane CIFP line (fields as navdb.cpp cifp_parse reads them)
void leg_line(std::string &o, const char *sect, int seq, const char *rtype, const std::string &proc, const std::string &trans, const Leg &l,
              bool missedFirst, bool mapFlag, float aptMagvar, const std::string &icao) {
  std::vector<std::string> f(39);
  char b[32];
  snprintf(b, sizeof b, "%03d", seq); f[1] = b;
  f[2] = rtype; f[3] = proc; f[4] = trans.empty() ? " " : trans;
  std::string fix = l.fix;
  // runway fixes: MSFS gives the runway as ident (RWxx) with type 'R' (or the airport ICAO + number)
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
  // magnetic courses: MSFS TRUE_DEGREE = true north (convert with the airport's variation, MSFS positive = west)
  auto mag = [&](float v) { double m = l.trueDeg ? v + aptMagvar : v; while (m < 0) m += 360; while (m >= 360) m -= 360; return m; };
  bool hasOrig = !l.orig.empty();
  f[19] = hasOrig ? num10(mag(l.theta)) : "    ";
  f[20] = hasOrig ? num10(l.rho * M2NM) : "    ";
  bool needCrs = !(l.type == 15 || l.type == 18 || l.type == 7 || l.type == 17) || l.course != 0;   // IF / TF / DF / RF: none unless given
  f[21] = needCrs ? num10(mag(l.course)) : "    ";
  if (l.distMin) { snprintf(b, sizeof b, "T%03d", (int)lround(l.dist * 10)); f[22] = b; }
  else f[22] = l.dist > 0 ? num10(l.dist * M2NM) : "    ";
  // altitude restriction
  const char *ad = " "; std::string a1 = "     ", a2 = "     ";
  switch (l.altDesc) {
    case 1: ad = " "; a1 = ft(l.alt1); break;
    case 2: ad = "+"; a1 = ft(l.alt1); break;
    case 3: ad = "-"; a1 = ft(l.alt1); break;
    case 4: ad = "B"; a1 = ft(std::max(l.alt1, l.alt2)); a2 = ft(std::min(l.alt1, l.alt2)); break;
    default: break;
  }
  f[23] = ad; f[24] = a1; f[25] = a2; f[26] = "     ";
  if (l.spd > 0) { f[27] = "-"; snprintf(b, sizeof b, "%03d", (int)lround(l.spd)); f[28] = b; } else { f[27] = " "; f[28] = "   "; }
  if (l.vang != 0) { snprintf(b, sizeof b, "%04d", (int)lround(l.vang * 100)); f[29] = b; } else f[29] = "    ";
  f[30] = "   ";
  f[31] = l.ctr.empty() ? " " : l.ctr; f[32] = l.creg.empty() ? " " : l.creg;
  for (int i = 33; i <= 38; i++) f[i] = " ";
  (void)icao;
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
std::string cifp_text(const AptData &A, const std::string &icao) {
  std::string o;
  // runways: both ends, threshold position (displaced thresholds moved in)
  for (const Rwy &w : A.rwy) {
    for (int end = 0; end < 2; end++) {
      std::string id = end == 0 ? rw_name(w.pn, w.pd) : rw_name(w.sn, w.sd);
      if (id.empty()) continue;
      double h = end == 0 ? w.hdg : w.hdg + 180;   // landing direction of this end
      double thr = end == 0 ? (w.pen ? w.pthr : 0) : (w.sen ? w.sthr : 0);
      double la, lo;
      dest(w.lat, w.lon, h + 180, w.len / 2 - thr, &la, &lo);
      double hm = h + A.magvar; while (hm < 0) hm += 360; while (hm >= 360) hm -= 360;
      appf(o, "RWY:%-5s,%+05d,      ,%05d, ,    , ,   ;%s,%s,0000;\n", id.c_str(), 0, (int)lround(w.alt * M2FT), dms(la, true).c_str(), dms(lo, false).c_str());
      (void)hm;
    }
  }
  for (const AptData::Proc &p : A.procs) {
    if (p.kind == CK_DEP || p.kind == CK_ARR) {
      const char *sect = p.kind == CK_DEP ? "SID" : "STAR";
      const std::string &name = p.main.name;
      if (name.empty()) continue;
      auto emit = [&](const Cont &c, const char *rt, const std::string &trans) {
        int seq = 10;
        for (const Leg &l : c.legs) { leg_line(o, sect, seq, rt, name, trans, l, false, false, A.magvar, icao); seq += 10; }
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
        for (const Leg &l : c.legs) { leg_line(o, "APPCH", seq, "A", nm, tn, l, false, false, A.magvar, icao); seq += 10; }
      }
      // final legs; MAP = flagged leg, else the last final leg (the runway / MAP fix)
      bool anyMap = false;
      for (const Leg &l : m.legs) if (l.map) anyMap = true;
      int seq = 10;
      for (size_t i = 0; i < m.legs.size(); i++) {
        leg_line(o, "APPCH", seq, rt.c_str(), nm, "", m.legs[i], false, !anyMap && i + 1 == m.legs.size(), A.magvar, icao); seq += 10;
      }
      for (size_t i = 0; i < m.missed.size(); i++) {
        Leg l = m.missed[i]; l.map = 0;
        leg_line(o, "APPCH", seq, rt.c_str(), nm, "", l, i == 0, false, A.magvar, icao); seq += 10;
      }
    }
  }
  return o;
}

// ------------------------------------------------------------------ one fix: ROUTE + HOLDING_PATTERN records
struct Route { std::string name, nx, nreg, pv, preg; };
struct WptData { std::vector<Route> routes; std::vector<navdb::Hold> holds; std::string id, reg; };
void fill_wpt(void *ctx, const SIMCONNECT_RECV_FACILITY_DATA *d, size_t n) {
  WptData *o = (WptData *)ctx;
  Rd r(&d->Data, n);
  if (d->Type == SIMCONNECT_FACILITY_DATA_ROUTE) {
    Route x;
    x.name = r.str(32); r.i32(); x.nx = r.str(8); x.nreg = r.str(8); r.i32(); x.pv = r.str(8); x.preg = r.str(8); r.i32();
    if (!r.bad && !x.name.empty()) o->routes.push_back(x);
  } else if (d->Type == SIMCONNECT_FACILITY_DATA_HOLDING_PATTERN) {
    float inbd = r.f32(); int right = r.i32(); float len = r.f32(), legMin = r.f32(), mina = r.f32(), maxa = r.f32(), spd = r.f32();
    if (r.bad) return;
    navdb::Hold h{};
    snprintf(h.id, sizeof h.id, "%s", o->id.c_str()); snprintf(h.region, sizeof h.region, "%s", o->reg.c_str()); snprintf(h.apt, sizeof h.apt, "ENRT");
    h.inbd = inbd; h.leg_min = legMin; h.leg_nm = len > 100 ? len * M2NM : len; h.turn = right ? 'R' : 'L';
    h.mina = lround(mina * M2FT); h.maxa = lround(maxa * M2FT); h.spd = lround(spd);
    o->holds.push_back(h);
  }
}
navdb::AwySeg seg(const std::string &a, const std::string &ra, const std::string &b, const std::string &rb) {
  navdb::AwySeg g{};
  snprintf(g.a, sizeof g.a, "%s", a.c_str()); snprintf(g.ra, sizeof g.ra, "%s", ra.c_str());
  snprintf(g.b, sizeof g.b, "%s", b.c_str()); snprintf(g.rb, sizeof g.rb, "%s", rb.c_str());
  g.dir = 'N';
  return g;
}
// results go to the main thread (navdb is not thread-safe); only = "" posts every route of the fix
void post_fix(const WptData &W, const std::string &only) {
  std::lock_guard<std::mutex> lk(g_m);
  for (const Route &x : W.routes) {
    if (!only.empty() && x.name != only) continue;
    if (!x.nx.empty()) g_res.push_back(Res{RK_SEG, seg(W.id, W.reg, x.nx, x.nreg), x.name, {}, g_curTag});
    if (!x.pv.empty()) g_res.push_back(Res{RK_SEG, seg(x.pv, x.preg, W.id, W.reg), x.name, {}, g_curTag});
  }
  for (const navdb::Hold &h : W.holds) g_res.push_back(Res{RK_HOLD, {}, "", h, g_curTag});
}
bool fetch_fix(Worker &w, const std::string &id, const std::string &reg, WptData *W) {
  W->id = id; W->reg = reg;
  return w.fetch(DEF_WPT, id.c_str(), reg.c_str(), 'W', fill_wpt, W);
}
void job_fix(Worker &w, const Job &j) {
  std::vector<std::string> regs;
  if (!j.b.empty()) regs.push_back(j.b); else regs = w.regions_of(j.a);
  for (const std::string &rg : regs) {
    WptData W;
    if (fetch_fix(w, j.a, rg, &W)) post_fix(W, "");
  }
}
// airway walk: from the entry fix both ways along the named route (each fix's record names its NEXT and PREV fix)
void job_walk(Worker &w, const Job &j) {
  double t0 = now_s();
  std::deque<std::pair<std::string, std::string>> q;
  std::unordered_set<std::string> seen;
  if (!j.c.empty()) q.push_back({j.b, j.c}); else for (const std::string &rg : w.regions_of(j.b)) q.push_back({j.b, rg});
  for (auto &x : q) seen.insert(x.first + "|" + x.second);
  int nfix = 0, nseg = 0;
  while (!q.empty() && nfix < 600 && w.alive && !g_stop) {
    auto cur = q.front(); q.pop_front();
    WptData W;
    if (!fetch_fix(w, cur.first, cur.second, &W)) continue;
    nfix++;
    post_fix(W, "");
    for (const Route &x : W.routes) {
      if (x.name != j.a) continue;
      for (int k = 0; k < 2; k++) {
        const std::string &nid = k ? x.pv : x.nx, &nrg = k ? x.preg : x.nreg;
        if (nid.empty()) continue;
        nseg++;
        if (seen.insert(nid + "|" + nrg).second) q.push_back({nid, nrg});
      }
    }
  }
  host_logf("NAV", "airway fetched on demand: %d fixes, %d links, %.2f s", nfix, nseg, now_s() - t0);
}
void job_cifp(Worker &w, const Job &j) {
  AptData A;
  double t0 = now_s();
  w.fetch(DEF_APT, j.a.c_str(), "", 0, fill_apt, &A);
  CifpSlot s;
  if (A.have) {
    s.st = 1; s.txt = std::make_shared<const std::string>(cifp_text(A, j.a));
    host_logf("NAV", "airport procedures fetched on demand: %d runways, %d procedures, %.2f s", (int)A.rwy.size(), (int)A.procs.size(), now_s() - t0);
  } else {
    s.st = 2;
    host_logf("NAV", "airport procedures: no such airport in the sim (%.2f s)", now_s() - t0);
  }
  std::lock_guard<std::mutex> lk(g_m);
  auto it = g_cifp.find(j.a);
  if (it != g_cifp.end()) it->second = s;
}

void worker_main() {
  Worker w;
  bool firstFail = true;
  while (!g_stop) {
    if (!w.open()) {
      if (firstFail) { set_status("nav data: waiting for the simulator"); firstFail = false; }
      for (int i = 0; i < 20 && !g_stop; i++) Sleep(100);
      continue;
    }
    set_status("nav data: reading the simulator's facility lists");
    double t0 = now_s();
    if (!w.lists()) { set_status("nav data: facility lists failed, retrying"); w.close(); Sleep(3000); continue; }
    bool have;
    { std::lock_guard<std::mutex> lk(g_m); have = !g_core.empty(); }
    if (!have) {   // once per run: navdb reads these files once
      int nf = 0, nN = 0, nV = 0, nD = 0, nI = 0;
      Text fix = std::make_shared<const std::string>(fix_text(w, &nf));
      Text nav = std::make_shared<const std::string>(nav_text(w, &nN, &nV, &nD, &nI));
      Text apt = std::make_shared<const std::string>(apt_text(w));
      Text cyc = std::make_shared<const std::string>(cycle_info_text());
      { std::lock_guard<std::mutex> lk(g_m); g_core["earth_fix.dat"] = fix; g_core["earth_nav.dat"] = nav; g_core["earth_aptmeta.dat"] = apt; g_core["cycle_info.txt"] = cyc; }
      set_status("nav data: simulator database ready - %d airports, %d fixes, %d NDB, %d VOR, %d DME, %d ILS/LOC (%.1f s); procedures and airways on demand",
                 (int)w.L[L_APT].size(), nf, nN, nV, nD, nI, now_s() - t0);
    } else set_status("nav data: simulator connection back (%.1f s)", now_s() - t0);
    while (w.alive && !g_stop) {
      Job j;
      bool any = false;
      {
        std::lock_guard<std::mutex> lk(g_m);
        std::deque<Job> &q = !g_hi.empty() ? g_hi : g_lo;
        if (!q.empty()) { j = q.front(); q.pop_front(); any = true; }
      }
      if (!any) { w.pump(50); continue; }
      g_curTag = j.tag;
      if (j.kind == JK_CIFP) job_cifp(w, j);
      else if (j.kind == JK_FIX) job_fix(w, j);
      else {
        job_walk(w, j);
        std::lock_guard<std::mutex> lk(g_m);
        g_res.push_back(Res{RK_WALK_DONE, {}, "", {}, j.tag});
      }
    }
    w.close();
    if (!g_stop) set_status("nav data: simulator connection closed");
  }
  w.close();
}

// provider callbacks (main thread, from navdb)
void prov_fix(const char *id, const char *region) {
  if (remote_on()) { remote_ask(std::string("AWYF\t") + id + "\t" + region); return; }
  std::lock_guard<std::mutex> lk(g_m);
  if (g_lo.size() < 2000) g_lo.push_back(Job{JK_FIX, id, region, ""});
}
void prov_walk(const char *name, const char *id, const char *region) {
  navdb::awy_busy(1);   // until RK_WALK_DONE: the UNS shows AIRWAYS LOADING meanwhile
  if (remote_on()) { remote_ask(std::string("AWYW\t") + name + "\t" + id + "\t" + region); return; }
  std::lock_guard<std::mutex> lk(g_m);
  g_hi.push_back(Job{JK_WALK, name, id, region});
}
const navdb::Provider kProv = {prov_fix, prov_walk};

void ensure_started() {
  if (g_started) return;
  g_started = true;
  {
    const std::string &pk = package_root();
    size_t c = pk.find_last_of("\\/");
    if (c != std::string::npos) g_community = pk.substr(0, c);
  }
  navdb::set_provider(&kProv);
  g_stop = false;
  g_thr = std::thread(worker_main);
}

const char *const kEmptyAwy = "I\n1100 Version - generated by Tu154M_Systems (airways are fetched from the simulator on demand)\n\n99\n";
const char *const kEmptyHold = "I\n1140 Version - generated by Tu154M_Systems (holds are fetched from the simulator on demand)\n\n99\n";
void put(std::vector<char> *data, const std::string &s) { data->assign(s.begin(), s.end()); }

}  // namespace

bool enabled() {
  if (!g_checked) {
    g_checked = true;
    char b[32] = "";
    DWORD k = GetEnvironmentVariableA("T154_NAV_SOURCE", b, sizeof b);
    g_enabled = !(k && k < sizeof b && _stricmp(b, "package") == 0);
    if (!g_enabled) host_logf("NAV", "T154_NAV_SOURCE=package: nav files from the package");
  }
  if (g_enabled) ensure_started();
  return g_enabled;
}

// ---- shared cockpit: procedures from the host (remote mode, guest side) -----------------------------------------------
std::mutex g_rm;
bool g_remote = false, g_drop = false;
struct RemSlot { bool asked = false; int st = 0; std::string data; };
std::unordered_map<std::string, RemSlot> g_rem;
std::deque<std::string> g_remq;
void remote_mode(bool on) {
  std::lock_guard<std::mutex> lk(g_rm);
  if (on == g_remote) return;
  g_remote = on; g_drop = true; g_rem.clear(); g_remq.clear();
  host_logf("NAV", on ? "shared cockpit: SIDs / STARs / approaches from the host's simulator" : "shared cockpit ended: procedures from this simulator again");
}
bool remote_take(std::string *name) {
  std::lock_guard<std::mutex> lk(g_rm);
  if (g_remq.empty()) return false;
  *name = g_remq.front(); g_remq.pop_front();
  return true;
}
void remote_put(const std::string &name, int st, const std::string &data) {
  std::lock_guard<std::mutex> lk(g_rm);
  if (!g_remote) return;
  RemSlot &r = g_rem[name]; r.asked = true; r.st = st == 1 ? 1 : 2; r.data = data;
}
int host_fetch(const std::string &name, std::string *data) {
  std::vector<char> v;
  int st = resolve("nav/Custom Data/" + name, &v);
  if (st == 1) data->assign(v.begin(), v.end());
  return st;
}
static int remote_resolve(const std::string &name, std::vector<char> *data) {
  std::lock_guard<std::mutex> lk(g_rm);
  RemSlot &r = g_rem[name];
  if (r.st) {
    int st = r.st;
    if (st == 1) data->assign(r.data.begin(), r.data.end());
    g_rem.erase(name);   // handed over: navdb keeps the parsed procedures
    return st;
  }
  if (!r.asked) { r.asked = true; g_remq.push_back(name); }
  return 0;
}
static bool remote_on() { std::lock_guard<std::mutex> lk(g_rm); return g_remote; }
static void remote_ask(const std::string &req) { std::lock_guard<std::mutex> lk(g_rm); g_remq.push_back(req); }
static bool is_core(const std::string &n) { return n == "earth_fix.dat" || n == "earth_nav.dat" || n == "earth_aptmeta.dat" || n == "cycle_info.txt"; }
// host: airway / hold jobs for a crew member; results leave through host_awy_take
std::deque<std::pair<int, std::string>> g_awyOut;
void host_awy(int tag, const std::string &req) {
  std::vector<std::string> f;
  size_t p = 0;
  for (;;) { size_t q = req.find('\t', p); f.push_back(req.substr(p, q == std::string::npos ? q : q - p)); if (q == std::string::npos) break; p = q + 1; }
  std::lock_guard<std::mutex> lk(g_m);
  if (f[0] == "AWYF" && f.size() >= 3) { if (g_lo.size() < 4000) { Job j{JK_FIX, f[1], f[2], ""}; j.tag = tag; g_lo.push_back(j); } }
  else if (f[0] == "AWYW" && f.size() >= 4) { Job j{JK_WALK, f[1], f[2], f[3]}; j.tag = tag; g_hi.push_back(j); }
}
bool host_awy_take(int *tag, std::string *rec) {
  std::lock_guard<std::mutex> lk(g_rm);
  if (g_awyOut.empty()) return false;
  *tag = g_awyOut.front().first; *rec = g_awyOut.front().second; g_awyOut.pop_front();
  return true;
}
// record: u8 kind ('S' seg + name, 'H' hold, 'E' walk done), then the plain struct bytes (same build on every PC)
void remote_awy(const std::string &rec) {
  if (rec.empty()) return;
  Res r{RK_WALK_DONE, {}, "", {}};
  if (rec[0] == 'S' && rec.size() > 1 + sizeof(navdb::AwySeg)) { r.kind = RK_SEG; memcpy(&r.seg, rec.data() + 1, sizeof r.seg); r.name = rec.substr(1 + sizeof r.seg); }
  else if (rec[0] == 'H' && rec.size() == 1 + sizeof(navdb::Hold)) { r.kind = RK_HOLD; memcpy(&r.hold, rec.data() + 1, sizeof r.hold); }
  else if (rec[0] != 'E') return;
  std::lock_guard<std::mutex> lk(g_m);
  g_res.push_back(r);
}

int resolve(const std::string &rel, std::vector<char> *data) {
  data->clear();
  if (!enabled()) return 2;
  const std::string cust = "nav/Custom Data/";
  if (rel.compare(0, cust.size(), cust) != 0) return 2;   // default data and anything else: none (the sim provides it all)
  std::string name = rel.substr(cust.size());
  if (name == "earth_awy.dat") { put(data, kEmptyAwy); return 1; }
  if (name == "earth_hold.dat") { put(data, kEmptyHold); return 1; }
  if ((name.compare(0, 5, "CIFP/") == 0 || is_core(name)) && remote_on()) return remote_resolve(name, data);
  std::lock_guard<std::mutex> lk(g_m);
  if (name.compare(0, 5, "CIFP/") == 0) {
    std::string icao = name.substr(5);
    size_t dot = icao.find('.');
    if (dot != std::string::npos) icao.resize(dot);
    if (icao.empty() || icao.size() > 8 || icao.find_first_of("/\\.") != std::string::npos) return 2;
    for (char &c : icao) c = (char)toupper((unsigned char)c);
    auto it = g_cifp.find(icao);
    if (it == g_cifp.end()) { g_cifp[icao] = CifpSlot{}; g_hi.push_back(Job{JK_CIFP, icao, "", ""}); return 0; }
    if (it->second.st == 0) return 0;
    int st = it->second.st;
    if (st == 1) put(data, *it->second.txt);
    g_cifp.erase(it);   // handed over: navdb keeps the parsed procedures, nothing stays here
    return st == 1 ? 1 : 2;
  }
  auto it = g_core.find(name);
  if (it != g_core.end()) { put(data, *it->second); return 1; }
  if (name == "earth_fix.dat" || name == "earth_nav.dat" || name == "earth_aptmeta.dat" || name == "cycle_info.txt") return 0;   // lists not in yet
  return 2;   // earth_mora / earth_msa / cycle.json ...: not provided
}

void poll() {
  { std::lock_guard<std::mutex> lk(g_rm); if (g_drop) { g_drop = false; navdb::reload(); } }
  if (!g_started) return;
  std::deque<Res> rs;
  {
    std::lock_guard<std::mutex> lk(g_m);
    rs.swap(g_res);
  }
  for (const Res &r : rs) {
    if (r.tag) {   // a shared cockpit crew member's request: the results go to them
      std::string rec;
      if (r.kind == RK_SEG) { rec = "S"; rec.append((const char *)&r.seg, sizeof r.seg); rec += r.name; }
      else if (r.kind == RK_HOLD) { rec = "H"; rec.append((const char *)&r.hold, sizeof r.hold); }
      else rec = "E";
      std::lock_guard<std::mutex> lk(g_rm);
      if (g_awyOut.size() < 200000) g_awyOut.push_back({r.tag, rec});
      continue;
    }
    if (r.kind == RK_SEG) navdb::add_awy_seg(r.seg, r.name.c_str());
    else if (r.kind == RK_HOLD) navdb::add_hold(r.hold);
    else navdb::awy_busy(-1);
  }
}

void shutdown() {
  if (!g_started) return;
  g_stop = true;
  if (g_thr.joinable()) g_thr.join();
  g_started = false;
  navdb::set_provider(nullptr);
}

const char *status() {
  static char b[160];
  std::lock_guard<std::mutex> lk(g_m);
  snprintf(b, sizeof b, "%s", g_status);
  return b;
}

}  // namespace navsc
}  // namespace bridge
}  // namespace t154
#endif
