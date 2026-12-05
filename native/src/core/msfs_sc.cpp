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
#include <MSFS/MSFS_Events.h>
#include <MSFS/Legacy/gauges.h>
#include <MSFS/MSFS_WindowsTypes.h>
#include <MSFS/Types/MSFS_EventsEnum.h>
#include <SimConnect.h>
#include <chrono>
#include <cmath>
#include <cstdint>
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
void api_key(FsEventId id, FsVarParamArray *, void *) {
  for (int i = 0; i < kNk; i++) if (g_kid[i] == (int)id) { g_apiKeys++; return; }
}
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
  fsEventsRegisterKeyEventHandler(api_key, nullptr);   // diagnosis only: does MSFS raise the hardware key events at all?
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
void io_poll() {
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
    log("native: MSFS engines thr %.2f/%.2f/%.2f mix %.2f/%.2f/%.2f starter %.0f/%.0f/%.0f comb %.0f/%.0f/%.0f n2 %.0f/%.0f/%.0f",
        av("GENERAL ENG THROTTLE LEVER POSITION", 1) / 100, av("GENERAL ENG THROTTLE LEVER POSITION", 2) / 100, av("GENERAL ENG THROTTLE LEVER POSITION", 3) / 100,
        av("GENERAL ENG MIXTURE LEVER POSITION", 1) / 100, av("GENERAL ENG MIXTURE LEVER POSITION", 2) / 100, av("GENERAL ENG MIXTURE LEVER POSITION", 3) / 100,
        av("GENERAL ENG STARTER", 1), av("GENERAL ENG STARTER", 2), av("GENERAL ENG STARTER", 3),
        av("GENERAL ENG COMBUSTION", 1), av("GENERAL ENG COMBUSTION", 2), av("GENERAL ENG COMBUSTION", 3),
        av("TURB ENG N2", 1), av("TURB ENG N2", 2), av("TURB ENG N2", 3));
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
