// Tu-154M native - MSFS inputs that are not variables (CORE stream, wasm only; the desk twin has no MSFS key events):
//  - hardware throttle / gear key events (register_key_event_handler_EX1): the core writes the throttle lever SimVar every
//    frame, so a hardware axis is only visible as its key event (02/12 lesson) -> t154::hw_throttle / hw_gear (src/sim).
//  - TCAS traffic: one SimConnect client asks once per second for every aircraft within 40 nm -> t154::tcas_traffic.
// T154_BRIDGE (Tu154M_Systems.exe, BRIDGE.md): only the key hook is compiled; TCAS + package files come from bridge/*.
#ifdef _MSFS_WASM   // exe: bridge/sc_keys.cpp + sc_tcas.cpp (BR-SC) provide io_init / io_poll
#include <MSFS/MSFS.h>
#include <MSFS/Legacy/gauges.h>
#include <MSFS/MSFS_WindowsTypes.h>
#include <MSFS/Types/MSFS_EventsEnum.h>
#ifdef _MSFS_WASM
#include <MSFS/MSFS_IO.h>
#include <SimConnect.h>
#endif
#include <cstring>
#include <cstdint>
#include <cstdlib>
#include <deque>
#include <string>
#include "core_int.h"

namespace {
void hw_key(ID32 ev, UINT32 d0, UINT32, UINT32, UINT32, UINT32, PVOID) {
  const double sv = (double)(int32_t)d0;
  const double ax = (sv + 16384.0) / 32768.0;   // -16384..16384 axis
  const double ab = sv / 16383.0;               // 0..16383 absolute
  using t154::hw_throttle; using t154::hw_throttle_step; using t154::hw_throttle_key;
  switch (ev) {
  case KEY_THROTTLE_SET: hw_throttle_key(-1, ab); break;
  case KEY_THROTTLE1_SET: hw_throttle_key(0, ab); break;
  case KEY_THROTTLE2_SET: hw_throttle_key(1, ab); break;
  case KEY_THROTTLE3_SET: hw_throttle_key(2, ab); break;
  case KEY_AXIS_THROTTLE_SET: case KEY_THROTTLE_AXIS_SET_EX1: hw_throttle(-1, ax); break;
  case KEY_AXIS_THROTTLE1_SET: case KEY_THROTTLE1_AXIS_SET_EX1: hw_throttle(0, ax); break;
  case KEY_AXIS_THROTTLE2_SET: case KEY_THROTTLE2_AXIS_SET_EX1: hw_throttle(1, ax); break;
  case KEY_AXIS_THROTTLE3_SET: case KEY_THROTTLE3_AXIS_SET_EX1: hw_throttle(2, ax); break;
  case KEY_THROTTLE_FULL: hw_throttle_key(-1, 1); break;
  case KEY_THROTTLE_CUT: t154::hw_throttle_cut(); break;
  case KEY_THROTTLE_REVERSE_THRUST_TOGGLE: t154::hw_reverse(-1); break;
  case KEY_THROTTLE_REVERSE_THRUST_HOLD: t154::hw_reverse(sv != 0 ? 2 : 0); break;
  case KEY_SET_THROTTLE_REVERSE_THRUST_ON: case KEY_SET_THROTTLE1_REVERSE_THRUST_ON: case KEY_SET_THROTTLE3_REVERSE_THRUST_ON: t154::hw_reverse(1); break;
  case KEY_SET_THROTTLE_REVERSE_THRUST_OFF: case KEY_SET_THROTTLE1_REVERSE_THRUST_OFF: case KEY_SET_THROTTLE3_REVERSE_THRUST_OFF: t154::hw_reverse(0); break;
  case KEY_TOGGLE_THROTTLE1_REVERSE_THRUST: case KEY_TOGGLE_THROTTLE3_REVERSE_THRUST: t154::hw_reverse(-1); break;
  case KEY_THROTTLE_INCR: case KEY_INCREASE_THROTTLE: hw_throttle_step(-1, 0.05); break;
  case KEY_THROTTLE_DECR: case KEY_DECREASE_THROTTLE: hw_throttle_step(-1, -0.05); break;
  case KEY_THROTTLE_INCR_SMALL: hw_throttle_step(-1, 0.01); break;
  case KEY_THROTTLE_DECR_SMALL: hw_throttle_step(-1, -0.01); break;
  case KEY_THROTTLE1_FULL: hw_throttle_key(0, 1); break; case KEY_THROTTLE2_FULL: hw_throttle_key(1, 1); break; case KEY_THROTTLE3_FULL: hw_throttle_key(2, 1); break;
  case KEY_THROTTLE1_CUT: hw_throttle_key(0, 0); break; case KEY_THROTTLE2_CUT: hw_throttle_key(1, 0); break; case KEY_THROTTLE3_CUT: hw_throttle_key(2, 0); break;
  case KEY_THROTTLE1_INCR: hw_throttle_step(0, 0.05); break; case KEY_THROTTLE2_INCR: hw_throttle_step(1, 0.05); break; case KEY_THROTTLE3_INCR: hw_throttle_step(2, 0.05); break;
  case KEY_THROTTLE1_DECR: hw_throttle_step(0, -0.05); break; case KEY_THROTTLE2_DECR: hw_throttle_step(1, -0.05); break; case KEY_THROTTLE3_DECR: hw_throttle_step(2, -0.05); break;
  case KEY_AXIS_LEFT_BRAKE_SET: t154::hw_brake(0, ax); break;
  case KEY_AXIS_RIGHT_BRAKE_SET: t154::hw_brake(1, ax); break;
  case KEY_BRAKES: t154::hw_brake_key(-1); break;
  case KEY_BRAKES_LEFT: t154::hw_brake_key(0); break;
  case KEY_BRAKES_RIGHT: t154::hw_brake_key(1); break;
  case KEY_PARKING_BRAKES: t154::hw_park(-1); break;
  case KEY_PARKING_BRAKE_SET: t154::hw_park(sv != 0 ? 1 : 0); break;
  case KEY_GEAR_UP: t154::hw_gear(1); break;
  case KEY_GEAR_DOWN: t154::hw_gear(2); break;
  case KEY_GEAR_TOGGLE: t154::hw_gear(3); break;
  default:
    if (ev >= KEY_THROTTLE_10 && ev <= KEY_THROTTLE_90) hw_throttle_key(-1, (ev - KEY_THROTTLE_10 + 1) / 10.0);
  }
}

#ifdef _MSFS_WASM
HANDLE g_tr = 0;
bool g_tr_tried = false;
double g_tr_req = -10;
t154::Traffic g_trn[20];
int g_trc = 0;
#endif
}  // namespace

namespace t154 {
namespace plat {
void io_init() {
  static bool done = false;
  if (done) return;
  done = true;
  register_key_event_handler_EX1((GAUGE_KEY_EVENT_HANDLER_EX1)hw_key, nullptr);
}
#ifdef _MSFS_WASM
void files_poll();
void io_poll() {
  files_poll();
  if (!g_tr_tried) {
    g_tr_tried = true;
    if (FAILED(SimConnect_Open(&g_tr, "T154N_TCAS", nullptr, 0, 0, 0))) { g_tr = 0; log("native: TCAS SimConnect open failed"); return; }
    SimConnect_AddToDataDefinition(g_tr, 1, "PLANE LATITUDE", "degrees", SIMCONNECT_DATATYPE_FLOAT64);
    SimConnect_AddToDataDefinition(g_tr, 1, "PLANE LONGITUDE", "degrees", SIMCONNECT_DATATYPE_FLOAT64);
    SimConnect_AddToDataDefinition(g_tr, 1, "PLANE ALTITUDE", "meters", SIMCONNECT_DATATYPE_FLOAT64);
    SimConnect_AddToDataDefinition(g_tr, 1, "VERTICAL SPEED", "feet per minute", SIMCONNECT_DATATYPE_FLOAT64);
  }
  if (!g_tr) return;
  double now = run_time();
  if (now - g_tr_req >= 1.0) { g_tr_req = now; SimConnect_RequestDataOnSimObjectType(g_tr, 1, 1, 74080, SIMCONNECT_SIMOBJECT_TYPE_AIRCRAFT); }
  SIMCONNECT_RECV *p = nullptr;
  DWORD cb = 0;
  for (int guard = 0; guard < 80 && SUCCEEDED(SimConnect_GetNextDispatch(g_tr, &p, &cb)) && p; guard++) {
    if (p->dwID == SIMCONNECT_RECV_ID_SIMOBJECT_DATA_BYTYPE &&
        cb >= sizeof(SIMCONNECT_RECV_SIMOBJECT_DATA_BYTYPE) - sizeof(DWORD) + sizeof(Traffic)) {
      auto *d = (SIMCONNECT_RECV_SIMOBJECT_DATA_BYTYPE *)p;
      if (d->dwentrynumber <= 1) g_trc = 0;
      if (g_trc < 20) memcpy(&g_trn[g_trc++], &d->dwData, sizeof(Traffic));
      if (d->dwentrynumber >= d->dwoutof) tcas_traffic(g_trn, g_trc);
    }
    p = nullptr;
  }
}
}  // namespace plat

// ---- package files: asynchronous MSFS file API, one request at a time (the 01/12 freeze came from synchronous reads) ---
// 02/12 17:30 sim crash (0xc000001d right after a burst of failed opens, all in one millisecond): MSFS may run the open /
// read callbacks SYNCHRONOUSLY inside fsIOOpen / fsIORead. The old queue recursed from those callbacks (next prefix, next
// request, done()) and lost its place -> front()/pop_front() on an empty deque -> call through a garbage pointer.
// Now: a state machine. Callbacks only record their result (checked against a token, stale ones ignored); read_file()
// only enqueues (it may be called from draw); every open, retry and done() runs from io_poll() in the update callback.
namespace {
struct FileReq { std::string rel; FileDone done; void *ud; };
std::deque<FileReq> g_fq;
enum FPhase { F_IDLE, F_OPENING, F_OPEN_FAIL, F_READING, F_READ_OK, F_READ_FAIL };
FPhase g_fph = F_IDLE;
unsigned g_ftok = 0;     // token of the attempt in flight (callbacks of older attempts are ignored)
int g_ftry = 0;          // prefix index
FsIOFile g_fh = 0;
char *g_fbuf = nullptr;
size_t g_fsize = 0;
const char *PRE[] = {"./", "", "/", ".\\", "\\"};   // "./" = package root (the vfs form MSFS accepts), the rest as before
const int NPRE = 5;
const char *BASE = "html_ui/Pages/VCockpit/Instruments/TU154M/SASL/";
inline unsigned tok_of(void *ud) { return (unsigned)(uintptr_t)ud; }
void f_close() { if (g_fh) { fsIOClose(g_fh); g_fh = 0; } }
void f_read(FsIOFile f, char *, int, int n, void *ud) {
  if (tok_of(ud) != g_ftok || g_fph != F_READING) return;
  g_fph = (n == (int)g_fsize && !fsIOHasError(f)) ? F_READ_OK : F_READ_FAIL;
}
void f_open(FsIOFile f, void *ud) {
  if (tok_of(ud) != g_ftok || g_fph != F_OPENING) { if (f) fsIOClose(f); return; }
  if (!f || fsIOHasError(f) || !fsIOIsOpened(f)) { if (f) fsIOClose(f); g_fh = 0; g_fph = F_OPEN_FAIL; return; }
  g_fh = f;
  g_fsize = (size_t)fsIOGetFileSize(f);
  g_fbuf = (char *)malloc(g_fsize + 1);
  if (!g_fbuf) { g_fph = F_READ_FAIL; return; }
  g_fbuf[g_fsize] = 0;
  if (g_fsize == 0) { g_fph = F_READ_OK; return; }
  g_fph = F_READING;   // set BEFORE fsIORead: its callback may run inside the call
  if (fsIORead(f, g_fbuf, 0, (int)g_fsize, f_read, ud) != FsIOErr_Success && g_fph == F_READING) g_fph = F_READ_FAIL;
}
void f_done(bool ok) {
  f_close();
  FileReq r = g_fq.front();
  g_fq.pop_front();
  char *buf = g_fbuf; size_t len = g_fsize;
  g_fbuf = nullptr; g_fsize = 0; g_fph = F_IDLE; g_ftry = 0; g_ftok++;
  crumb("file %s %.90s", ok ? "ok" : "MISSING", r.rel.c_str());
  r.done(r.rel.c_str(), ok ? buf : nullptr, ok ? len : 0, r.ud);   // may call read_file (enqueue only)
  free(buf);
}
// one step of the machine; returns false when it has to wait for a callback (or has nothing to do)
bool f_step() {
  if (g_fq.empty()) return false;
  switch (g_fph) {
  case F_IDLE: {
    if (g_ftry >= NPRE) { f_done(false); return true; }
    std::string p = std::string(PRE[g_ftry]) + BASE + g_fq.front().rel;
    g_ftok++;
    g_fph = F_OPENING;   // set BEFORE fsIOOpen: its callback may run inside the call
    FsIOFile h = fsIOOpen(p.c_str(), FsIOOpenFlag_RDONLY, f_open, (void *)(uintptr_t)g_ftok);
    if (h == FS_IO_ERROR_FILE && g_fph == F_OPENING) { g_fph = F_IDLE; g_ftry++; }
    return true;
  }
  case F_OPEN_FAIL: g_fph = F_IDLE; g_ftry++; return true;
  case F_READ_OK: f_done(true); return true;
  case F_READ_FAIL: free(g_fbuf); g_fbuf = nullptr; g_fsize = 0; f_close(); f_done(false); return true;
  default: return false;   // F_OPENING / F_READING: wait for the callback
  }
}
}  // namespace

namespace plat {
void files_poll() { for (int guard = 0; guard < 64 && f_step(); guard++) {} }
}  // namespace plat

void read_file(const char *rel, FileDone done, void *ud) {
  if (!rel || !done) return;
  std::string r(rel);
  if (r.compare(0, 4, "/XP/") == 0) r = "xp/" + r.substr(4);   // X-Plane absolute paths of the packaged xp tree
  for (char &c : r) if (c == '\\') c = '/';
  g_fq.push_back({r, done, ud});   // started by files_poll() from the update callback
}
}  // namespace t154
#else
void io_poll() {}   // bridge: TCAS (bridge/sc_tcas.cpp) and files (bridge/files_net.cpp) run in the host
}  // namespace plat
}  // namespace t154
#endif  // _MSFS_WASM
#endif
