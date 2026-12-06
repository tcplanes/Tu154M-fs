// Tu-154M native (wasm only, tu154m-fs-native package): what Tu154M_Systems.exe did over its own SimConnect link, done
// from inside the gauge module with ONE in-sim SimConnect connection, driven from the update callback (no threads):
//  - hardware keys: every event of hw_keys.inc (throttle / reverser / gear / brakes / park / stick axes / trims) is mapped
//    into one MASKABLE notification group at HIGHEST_MASKABLE priority, exactly like the exe (sc_link.cpp apply_watch): the
//    core sees the hardware first and MSFS does not act on it. hw_yoke_watch(true) then hands the stick axes to the ABSU
//    servo (absu_servo.cpp), which drives the surfaces itself.
//  - the module's own writes of those events (calculator code "<v> (>K:AXIS_ELEVATOR_SET)" from absu_servo / fns.cpp) are
//    transmitted at DEFAULT priority (below the masking group, as the exe did), so the group never eats them.
//  - pause (Pause_EX1) -> dt 0 in msfs.cpp; SimStart / SimStop logged.
//  - TCAS traffic: every aircraft within 40 nm once a second -> t154::tcas_traffic (was msfs_io.cpp, own connection).
//  - HTTP for the UNS datalink (Hoppie / SimBrief OFP through avx::http_request) on fsNetwork.
//  - nav database: facility messages go to nav_wasm.cpp.
#ifdef _MSFS_WASM
#include <MSFS/MSFS.h>
#include <MSFS/MSFS_Network.h>
#ifndef T154_MSFS2020
#include <MSFS/MSFS_Events.h>
#endif
#include <MSFS/Legacy/gauges.h>
#include <MSFS/MSFS_WindowsTypes.h>
#include <MSFS/Types/MSFS_EventsEnum.h>
#include <SimConnect.h>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <vector>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unordered_map>
#include "core_int.h"
#include "sc_wasm.h"
#include "../sys/avx/avx.h"
#include "hw_keys.inc"

namespace t154 {
void hw_yoke_watch(bool on);   // absu_servo.cpp
namespace {
struct KeyName { int id; const char *name; };
const KeyName kAllKeys[] = {
#include "../../bridge/sc_keynames.inc"
};
const int kNk = (int)(sizeof kNames / sizeof kNames[0]);
// One client event id per sim event: 05/12 the extra transmit mapping (EV_TX0 + i, same name) took over the key
// notifications -> hardware arrived under ids nobody handled ("keys 0 in") while the group still masked it: no yoke,
// throttle or rudder. Own writes now go out on the watched id at DEFAULT priority (below the HIGHEST_MASKABLE group).
enum : DWORD { EV_PAUSE = 10, EV_SIMSTART = 11, EV_SIMSTOP = 12, EV_WATCH0 = 100 };
long g_unknownEv = 0, g_apiKeys = 0;
enum : DWORD { GRP_KEYS = 1, GRP_SPY = 2, EV_SPY0 = 700 };
// 05/12 starter diagnosis: who keeps engaging a starter? Watched without masking (lowest priority), logged with value.
const char *const kSpy[] = {"STARTER1_SET", "STARTER2_SET", "STARTER3_SET", "SET_STARTER1_HELD", "SET_STARTER2_HELD",
                            "SET_STARTER3_HELD", "TOGGLE_STARTER1", "TOGGLE_STARTER2", "TOGGLE_STARTER3"};
const int kSpyN = (int)(sizeof kSpy / sizeof kSpy[0]);
int g_spyN = 0;
enum : DWORD { DEF_TRAFFIC = 1, REQ_TRAFFIC = 1 };
HANDLE g_h = 0;
bool g_tried = false, g_paused = false;
int g_kid[256];                                // KEY_* id of kNames[i]
std::unordered_map<std::string, int> g_kidx;   // watched event name -> index in kNames
double g_trReq = -1e9;
Traffic g_trn[20];
int g_trc = 0;
long g_keysIn = 0, g_keysTx = 0;

// Event API probe (05/12): counts raised key events that the module watches (logged with the minute stats)
#ifndef T154_MSFS2020   // MSFS 2024 event API probe (no fsEvents in 2020)
void api_key(FsEventId id, FsVarParamArray *, void *) {
  for (int i = 0; i < kNk; i++) if (g_kid[i] == (int)id) { g_apiKeys++; return; }
}
#endif
bool open_sc() {
  if (g_tried) return g_h != 0;
  g_tried = true;
  if (FAILED(SimConnect_Open(&g_h, "T154N", nullptr, 0, 0, 0))) { g_h = 0; log("native: SimConnect open failed - no hardware keys, TCAS or nav data"); return false; }
  int unknown = 0;
  for (int i = 0; i < kNk && i < 256; i++) {
    g_kid[i] = -1;
    for (const KeyName &k : kAllKeys) if (!strcmp(k.name, kNames[i])) { g_kid[i] = k.id; break; }
    if (g_kid[i] < 0) unknown++;
    g_kidx[kNames[i]] = i;
    SimConnect_MapClientEventToSimEvent(g_h, EV_WATCH0 + i, kNames[i]);
    SimConnect_AddClientEventToNotificationGroup(g_h, GRP_KEYS, EV_WATCH0 + i, TRUE);
  }
  SimConnect_SetNotificationGroupPriority(g_h, GRP_KEYS, SIMCONNECT_GROUP_PRIORITY_HIGHEST_MASKABLE);
  for (int i = 0; i < kSpyN; i++) {
    SimConnect_MapClientEventToSimEvent(g_h, EV_SPY0 + i, kSpy[i]);
    SimConnect_AddClientEventToNotificationGroup(g_h, GRP_SPY, EV_SPY0 + i, FALSE);
  }
  SimConnect_SetNotificationGroupPriority(g_h, GRP_SPY, SIMCONNECT_GROUP_PRIORITY_LOWEST);
  SimConnect_SubscribeToSystemEvent(g_h, EV_PAUSE, "Pause_EX1");
  SimConnect_SubscribeToSystemEvent(g_h, EV_SIMSTART, "SimStart");
  SimConnect_SubscribeToSystemEvent(g_h, EV_SIMSTOP, "SimStop");
  SimConnect_AddToDataDefinition(g_h, DEF_TRAFFIC, "PLANE LATITUDE", "degrees", SIMCONNECT_DATATYPE_FLOAT64);
  SimConnect_AddToDataDefinition(g_h, DEF_TRAFFIC, "PLANE LONGITUDE", "degrees", SIMCONNECT_DATATYPE_FLOAT64);
  SimConnect_AddToDataDefinition(g_h, DEF_TRAFFIC, "PLANE ALTITUDE", "meters", SIMCONNECT_DATATYPE_FLOAT64);
  SimConnect_AddToDataDefinition(g_h, DEF_TRAFFIC, "VERTICAL SPEED", "feet per minute", SIMCONNECT_DATATYPE_FLOAT64);
#ifndef T154_MSFS2020
  fsEventsRegisterKeyEventHandler(api_key, nullptr);
#endif
    // diagnosis only: does MSFS raise the hardware key events at all?
  hw_yoke_watch(true);   // the module owns the MSFS stick axes from now on (ABSU servo)
  log("native: SimConnect open - %d hardware key events watched and masked (%d without an SDK id), TCAS, nav data", kNk, unknown);
  if (!plat::flag("nonav")) wsc::nav_init(); else log("native: nav data OFF (bisect flag)");
  return true;
}

void on_key(DWORD id, const int32_t d[5]) {
  if (id < EV_WATCH0 || id >= EV_WATCH0 + (DWORD)kNk) return;
  int i = (int)(id - EV_WATCH0);
  if (g_kid[i] < 0) return;
  g_keysIn++;
  hw_key((ID32)g_kid[i], (UINT32)d[0], (UINT32)d[1], (UINT32)d[2], (UINT32)d[3], (UINT32)d[4], nullptr);
}

void dispatch() {
  SIMCONNECT_RECV *p = nullptr;
  DWORD cb = 0;
  const double t0 = wsc::now_ms();
  for (int guard = 0; guard < 4000 && SUCCEEDED(SimConnect_GetNextDispatch(g_h, &p, &cb)) && p; guard++) {
    { static unsigned nm = 0; if (++nm <= 400) crumb("sc msg %lu size %lu", (unsigned long)p->dwID, (unsigned long)cb); }
    switch (p->dwID) {
      case SIMCONNECT_RECV_ID_EVENT: {
        auto *e = (SIMCONNECT_RECV_EVENT *)p;
        if (e->uEventID == EV_PAUSE) {
          bool ps = e->dwData != 0;
          if (ps != g_paused) log("native: sim %s (pause flags %lu)", ps ? "paused" : "resumed", (unsigned long)e->dwData);
          g_paused = ps;
        } else if (e->uEventID == EV_SIMSTART) log("native: sim start");
        else if (e->uEventID == EV_SIMSTOP) log("native: sim stop");
        else if (e->uEventID >= EV_SPY0 && e->uEventID < EV_SPY0 + (DWORD)kSpyN) {
          if (++g_spyN <= 40 || g_spyN % 100 == 0) log("native: starter event %s %ld (group %lu, #%d)", kSpy[e->uEventID - EV_SPY0], (long)(int32_t)e->dwData, (unsigned long)e->uGroupID, g_spyN);
        }
        else { if (e->uEventID < EV_WATCH0 || e->uEventID >= EV_WATCH0 + (DWORD)kNk) { if (++g_unknownEv <= 10) log("native: event with an unhandled id %lu (data %ld)", (unsigned long)e->uEventID, (long)(int32_t)e->dwData); }
               int32_t d[5] = {(int32_t)e->dwData, 0, 0, 0, 0}; on_key(e->uEventID, d); }
        break;
      }
      case SIMCONNECT_RECV_ID_EVENT_EX1: {
        auto *e = (SIMCONNECT_RECV_EVENT_EX1 *)p;
        if (e->uEventID >= EV_SPY0 && e->uEventID < EV_SPY0 + (DWORD)kSpyN) {
          if (++g_spyN <= 40 || g_spyN % 100 == 0) log("native: starter event %s %ld (group %lu, #%d)", kSpy[e->uEventID - EV_SPY0], (long)(int32_t)e->dwData0, (unsigned long)e->uGroupID, g_spyN);
          break;
        }
        int32_t d[5] = {(int32_t)e->dwData0, (int32_t)e->dwData1, (int32_t)e->dwData2, (int32_t)e->dwData3, (int32_t)e->dwData4};
        if (e->uEventID < EV_WATCH0 || e->uEventID >= EV_WATCH0 + (DWORD)kNk) { if (++g_unknownEv <= 10) log("native: EX1 event with an unhandled id %lu (data %ld)", (unsigned long)e->uEventID, (long)d[0]); }
        on_key(e->uEventID, d);
        break;
      }
      case SIMCONNECT_RECV_ID_SIMOBJECT_DATA_BYTYPE: {
        auto *d = (SIMCONNECT_RECV_SIMOBJECT_DATA_BYTYPE *)p;
        if (d->dwRequestID != REQ_TRAFFIC || cb < sizeof(SIMCONNECT_RECV_SIMOBJECT_DATA_BYTYPE) - sizeof(DWORD) + sizeof(Traffic)) break;
        if (d->dwentrynumber <= 1) g_trc = 0;
        if (g_trc < 20) memcpy(&g_trn[g_trc++], &d->dwData, sizeof(Traffic));
        if (d->dwentrynumber >= d->dwoutof) tcas_traffic(g_trn, g_trc);
        break;
      }
      case SIMCONNECT_RECV_ID_QUIT: log("native: SimConnect quit"); break;
      default: wsc::nav_recv(p, cb); break;   // facility lists / data / exceptions
    }
    p = nullptr;
    if (wsc::now_ms() - t0 > 6.0) break;   // never hold the sim frame: the rest comes next update
  }
}

// ---- HTTP (avx::http_request, GET) on fsNetwork -------------------------------------------------------------------
struct HttpCtx { avx::HttpDone done; void *ud; };
void http_cb(FsNetworkRequestId id, int err, void *ud) {
  HttpCtx *c = (HttpCtx *)ud;
  unsigned char *data = fsNetworkHttpRequestGetData(id);
  unsigned long n = data ? fsNetworkHttpRequestGetDataSize(id) : 0;
  int code = fsNetworkHttpRequestGetErrorCode(id);
  bool ok = err == 0 && code < 400 && data;
  char e[64] = "";
  if (!ok) snprintf(e, sizeof e, err ? "network error %d" : "HTTP %d", err ? err : code);
  std::string body(data ? (const char *)data : "", (size_t)n);
  if (data) free(data);
  c->done(ok, body.c_str(), (unsigned)body.size(), ok ? nullptr : e, c->ud);
  delete c;
}
bool http_get(const char *url, const char *post, avx::HttpDone done, void *ud) {
  if (!url || !done) return false;
  HttpCtx *c = new HttpCtx{done, ud};
  FsNetworkHttpRequestParam prm;
  memset(&prm, 0, sizeof prm);
  FsNetworkRequestId rq;
  if (post) {
    prm.postField = (char *)post;   // form-urlencoded body
    rq = fsNetworkHttpRequestPost(url, &prm, http_cb, c);
  } else rq = fsNetworkHttpRequestGet(url, &prm, http_cb, c);
  if (!rq) { delete c; return false; }
  return true;
}
}  // namespace

namespace wsc {
HANDLE handle() { return g_h; }
double now_ms() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
bool paused() { return g_paused; }
// "<number> (>K:NAME)" with NAME watched -> transmitted at DEFAULT priority on our connection (true = done here)
// plat::calc goes through execute_calculator_code; a K: event the module itself watches (GRP_KEYS, HIGHEST_MASKABLE)
// would then be caught - and MASKED - by its own notification group. So a code made only of plain "<num> (>K:NAME)"
// writes is split here: watched events are transmitted directly (DEFAULT priority, past the mask), the others run one by
// one through the calculator. 05/12: the starter watchdog's "0 (>K:SET_STARTER1_HELD) 0 (>K:STARTER1_SET)" chain fell
// through the old single-write check, was masked, and the starter was "released" every second for ever.
bool calc_intercept(const char *code) {
  if (!g_h || !code) return false;
  struct W { double v; std::string name; };
  W ws[16]; int n = 0;
  const char *p = code;
  for (;;) {
    while (*p == 32) p++;
    if (!*p) break;
    if (n >= 16) return false;
    char *e = nullptr;
    double v = strtod(p, &e);
    if (e == p) return false;
    p = e;
    while (*p == 32) p++;
    if (strncmp(p, "(>K:", 4)) return false;
    p += 4;
    const char *q = strchr(p, 41);
    if (!q || q - p > 63) return false;
    ws[n].v = v; ws[n].name.assign(p, q - p); n++;
    p = q + 1;
  }
  bool any = false;
  for (int i = 0; i < n; i++) if (g_kidx.count(ws[i].name)) any = true;
  if (!any) return false;   // nothing watched: the calculator runs the whole code as before
  for (int i = 0; i < n; i++) {
    auto it = g_kidx.find(ws[i].name);
    if (it != g_kidx.end()) {
      g_keysTx++;
      SimConnect_TransmitClientEvent_EX1(g_h, SIMCONNECT_OBJECT_ID_USER, EV_WATCH0 + it->second, SIMCONNECT_GROUP_PRIORITY_DEFAULT,
                                         SIMCONNECT_EVENT_FLAG_GROUPID_IS_PRIORITY, (DWORD)(int32_t)std::lround(ws[i].v), 0, 0, 0, 0);
    } else {
      char c[96];
      snprintf(c, sizeof c, "%.17g (>K:%s)", ws[i].v, ws[i].name.c_str());
      FLOAT64 f = 0; SINT32 iv = 0; PCSTRINGZ sv = nullptr;
      execute_calculator_code(c, &f, &iv, &sv);
    }
  }
  return true;
}
}  // namespace wsc

namespace plat {
void files_poll();   // msfs_io.cpp
void io_init() {
  static bool done = false;
  if (done) return;
  done = true;
  avx::set_http(http_get);
  if (!flag("nosc")) open_sc(); else log("native: SimConnect OFF (bisect flag)");
}
// ---- test channel (06/12, in-sim tests while the Coherent inspector is unavailable): \work\native_cmd.txt lines, read
// once a second and emptied. Nobody but a tester writes this file.
//   set <dref> [idx] <v>     dataref write (sim/* through the map, others to the cockpit store)
//   cmd <command> [secs]     command held for secs (default 0.3)
//   get <dref[:idx]> ...     log values            calc <rpn code>   run calculator code, log the result
//   watch <dref[:idx]> ...   log those values every second ("watch" alone stops)
struct TestCmd { std::string name; double end; };
std::vector<TestCmd> g_tcmd;
std::vector<std::string> g_watch;
double g_tlast = -1, g_wlast = -1;
double tread(const std::string &spec) {
  std::string n = spec; int idx = -1;
  size_t c = n.find(':'); if (c != std::string::npos) { idx = atoi(n.c_str() + c + 1); n = n.substr(0, c); }
  if (n.compare(0, 4, "sim/") == 0) return sim(n.c_str(), idx);
  return *slot_of(n.c_str(), idx);
}
std::vector<std::string> words(const std::string &line) {
  std::vector<std::string> w; size_t p = 0;
  while (p < line.size()) {
    size_t b = line.find_first_not_of(" \t", p); if (b == std::string::npos) break;
    size_t e = line.find_first_of(" \t", b); if (e == std::string::npos) e = line.size();
    w.push_back(line.substr(b, e - b)); p = e;
  }
  return w;
}
void test_poll(double now) {
  for (size_t i = 0; i < g_tcmd.size();) {
    if (now >= g_tcmd[i].end) { cmd_run_name(g_tcmd[i].name.c_str(), END); g_tcmd.erase(g_tcmd.begin() + i); } else i++;
  }
  if (!g_watch.empty() && now - g_wlast >= 1) {
    g_wlast = now; std::string o = "test watch:"; char b[96];
    for (auto &w : g_watch) { snprintf(b, sizeof b, " %s=%.5g", w.c_str(), tread(w)); o += b; }
    log("%s", o.c_str());
  }
  if (now - g_tlast < 1) return;
  g_tlast = now;
  FILE *f = fopen("\\work\\native_cmd.txt", "rb");
  if (!f) return;
  std::string all; char buf[1024]; size_t n;
  while ((n = fread(buf, 1, sizeof buf, f)) > 0) all.append(buf, n);
  fclose(f);
  if (all.empty()) return;
  f = fopen("\\work\\native_cmd.txt", "wb"); if (f) fclose(f);
  size_t pos = 0;
  while (pos < all.size()) {
    size_t e = all.find_first_of("\r\n", pos); if (e == std::string::npos) e = all.size();
    std::string line = all.substr(pos, e - pos); pos = e + 1;
    std::vector<std::string> w = words(line);
    if (w.empty()) continue;
    const std::string &op = w[0];
    if (op == "set" && w.size() >= 3) {
      int idx = -1; double v = atof(w[2].c_str()); if (w.size() >= 4) { idx = atoi(w[2].c_str()); v = atof(w[3].c_str()); }
      if (!w[1].compare(0, 4, "sim/")) sim_set(w[1].c_str(), v, idx); else *slot_of(w[1].c_str(), idx) = v;
      log("test set %s[%d] = %g", w[1].c_str(), idx, v);
    } else if (op == "cmd" && w.size() >= 2) {
      if (!cmd_known(w[1].c_str())) { log("test cmd %s: unknown", w[1].c_str()); continue; }
      cmd_run_name(w[1].c_str(), BEGIN); g_tcmd.push_back({w[1], now + (w.size() >= 3 ? atof(w[2].c_str()) : 0.3)});
      log("test cmd %s", w[1].c_str());
    } else if (op == "get") {
      std::string o = "test get:"; char b[160];
      for (size_t i = 1; i < w.size(); i++) { snprintf(b, sizeof b, " %s=%.6g", w[i].c_str(), tread(w[i])); o += b; }
      log("%s", o.c_str());
    } else if (op == "watch") {
      g_watch.assign(w.begin() + 1, w.end());
      log("test watch %d values", (int)g_watch.size());
    } else if (op == "calc" && line.size() > 5) {
      std::string code = line.substr(line.find("calc") + 5); FLOAT64 fv = 0; SINT32 iv = 0; PCSTRINGZ sv = nullptr;
      execute_calculator_code(code.c_str(), &fv, &iv, &sv);
      log("test calc %s -> %.8g", code.c_str(), (double)fv);
    } else log("test: bad line '%s'", line.c_str());
  }
}

void io_poll() {
  test_poll(wsc::now_ms() / 1000);
  static unsigned ic = 0; const bool cr = ++ic <= 600;
  if (cr) crumb("io files");
  files_poll();
  if (!g_h) return;
  if (cr) crumb("io dispatch");
  dispatch();
  double now = run_time();
  static const bool notcas = flag("notcas");
  if (!notcas && now - g_trReq >= 1.0) {
    g_trReq = now;
    crumb("io traffic request");
    SimConnect_RequestDataOnSimObjectType(g_h, REQ_TRAFFIC, DEF_TRAFFIC, 74080, SIMCONNECT_SIMOBJECT_TYPE_AIRCRAFT);
  }
  if (cr) crumb("io nav");
  wsc::nav_poll();
  if (cr) crumb("io end");
  static double lastEng = 0;   // 05/12 diagnosis: what MSFS itself holds for the three engines (engine 2 "running" at load)
  if (now - lastEng >= 10 && now < 600) {
    lastEng = now;
    auto av = [](const char *v, int i) { char c[96]; snprintf(c, sizeof c, "(A:%s:%d, number)", v, i); FLOAT64 f = 0; SINT32 n = 0; PCSTRINGZ s = nullptr; execute_calculator_code(c, &f, &n, &s); return f; };
    log("native: MSFS engines thr %.2f/%.2f/%.2f mix %.2f/%.2f/%.2f starter %.0f/%.0f/%.0f comb %.0f/%.0f/%.0f n2 %.1f/%.1f/%.1f",
        av("GENERAL ENG THROTTLE LEVER POSITION", 1) / 100, av("GENERAL ENG THROTTLE LEVER POSITION", 2) / 100, av("GENERAL ENG THROTTLE LEVER POSITION", 3) / 100,
        av("GENERAL ENG MIXTURE LEVER POSITION", 1) / 100, av("GENERAL ENG MIXTURE LEVER POSITION", 2) / 100, av("GENERAL ENG MIXTURE LEVER POSITION", 3) / 100,
        av("GENERAL ENG STARTER", 1), av("GENERAL ENG STARTER", 2), av("GENERAL ENG STARTER", 3),
        av("GENERAL ENG COMBUSTION", 1), av("GENERAL ENG COMBUSTION", 2), av("GENERAL ENG COMBUSTION", 3),
        av("TURB ENG N2", 1) * 100, av("TURB ENG N2", 2) * 100, av("TURB ENG N2", 3) * 100);
    // 06/12 user (MSFS 2020 native: "cannot tune frequencies, nav displays blank"): what MSFS holds for the radios
    auto au = [](const char *v, int i, const char *u) { char c[96]; snprintf(c, sizeof c, "(A:%s:%d, %s)", v, i, u); FLOAT64 f = 0; SINT32 n = 0; PCSTRINGZ s = nullptr; execute_calculator_code(c, &f, &n, &s); return f; };
    log("native: MSFS radios com %.3f/%.3f avail %.0f/%.0f status %.0f/%.0f spacing %.0f/%.0f nav %.2f/%.2f avail %.0f/%.0f dme %.1f/%.1f bus %.1f V avionics %.0f",
        au("COM ACTIVE FREQUENCY", 1, "MHz"), au("COM ACTIVE FREQUENCY", 2, "MHz"), au("COM AVAILABLE", 1, "bool"), au("COM AVAILABLE", 2, "bool"),
        au("COM STATUS", 1, "enum"), au("COM STATUS", 2, "enum"), au("COM SPACING MODE", 1, "enum"), au("COM SPACING MODE", 2, "enum"),
        au("NAV ACTIVE FREQUENCY", 1, "MHz"), au("NAV ACTIVE FREQUENCY", 2, "MHz"), au("NAV AVAILABLE", 1, "bool"), au("NAV AVAILABLE", 2, "bool"),
        au("NAV DME", 1, "nautical miles"), au("NAV DME", 2, "nautical miles"), au("ELECTRICAL MAIN BUS VOLTAGE", 1, "volts"), au("AVIONICS MASTER SWITCH", 1, "bool"));
    { // 06/12: COM1 through the module's own A:var path in each unit spelling (unit id < 0 = name unknown to the sim)
      static const char *const kU[] = {"kHz", "KHz", "kilohertz", "MHz", "megahertz", "enum", "Enum"};
      const int av = plat::avar_id("COM ACTIVE FREQUENCY"), sp = plat::avar_id("COM SPACING MODE");
      char b[400]; int o = 0;
      for (const char *u : kU) { const int id = plat::unit_id(u); o += snprintf(b + o, sizeof b - o, " %s=%d:%.3f", u, id, plat::avar_get(u[0] == 'e' || u[0] == 'E' ? sp : av, id, 1)); }
      log("native: unit probe (COM1 freq / spacing)%s", b);
    }
    log("native: module radios com %.0f/%.0f kHz nav %.0f/%.0f (10 kHz) power com %g/%g nav %g/%g",
        sim("sim/cockpit2/radios/actuators/com1_frequency_hz_833"), sim("sim/cockpit2/radios/actuators/com2_frequency_hz_833"),
        sim("sim/cockpit2/radios/actuators/nav1_frequency_hz"), sim("sim/cockpit2/radios/actuators/nav2_frequency_hz"),
        sim("sim/cockpit2/radios/actuators/com1_power"), sim("sim/cockpit2/radios/actuators/com2_power"),
        sim("sim/cockpit2/radios/actuators/nav1_power"), sim("sim/cockpit2/radios/actuators/nav2_power"));
    auto tk = [](const char *v) { char c[96]; snprintf(c, sizeof c, "(A:FUEL TANK %s QUANTITY, gallons)", v); FLOAT64 f = 0; SINT32 n = 0; PCSTRINGZ s = nullptr; execute_calculator_code(c, &f, &n, &s); return f * 6.7 * 0.45359237; };
    log("native: MSFS tanks kg C %.0f C2 %.0f RM %.0f LM %.0f RA %.0f LA %.0f",
        tk("CENTER"), tk("CENTER2"), tk("RIGHT MAIN"), tk("LEFT MAIN"), tk("RIGHT AUX"), tk("LEFT AUX"));
  }
  static double lastStat = 0;
  if (now - lastStat >= 60) { lastStat = now; log("native: keys %ld in, %ld own transmits, %ld watched keys raised (Event API), %ld unhandled-id events (last minute)", g_keysIn, g_keysTx, g_apiKeys, g_unknownEv); g_keysIn = g_keysTx = g_apiKeys = 0; }
}
}  // namespace plat
}  // namespace t154
#endif
