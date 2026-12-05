// Tu-154M systems bridge (BRIDGE.md, CORE): Tu154M_Systems.exe main loop.
//   Tu154M_Systems.exe                    started by MSFS exe.xml: waits for the sim, runs while the Tu154M-fs aircraft is loaded
//   Tu154M_Systems.exe --mock [scen.lua]  offline: the mock SimLink (test/bridge) instead of SimConnect
//        [--screen-hz N] screen rate in the sim (default 30, env T154_SCREEN_HZ; env T154_DESK_IMMEDIATE=1 = old path)
//        [--async-draw] the sim screen path (render thread, T154_SCREEN_HZ) instead of both screens every frame
//        [--frames N]  stop after N sim frames     [--port P]  view port (47155)     [--no-view]  no WebSocket server
// The module runs exactly as in the wasm: the host calls its gauge exports (tu154_panel_gauge_update / _draw ...),
// the MSFS API it imports is bridge/sc_api.cpp on the SimLink, the screens are drawn by the GFX software renderer
// (src/gfx/desk_render.cpp) and sent to the HTML gauges by the view stream (bridge/view_*.cpp).
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <timeapi.h>
#include <io.h>
#include <dbghelp.h>
#include <MSFS/MSFS.h>
#include <MSFS/MSFS_Core.h>
#include <MSFS/MSFS_GaugeContext.h>
#include "gfx/desk_render.h"
#include "gfx/gfx.h"
#include "simlink.h"
#include "sc_bridge.h"
#include "share.h"
#include "view.h"
#include "logcore.h"
#include "keybinds.h"
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <cctype>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

extern "C" {
bool tu154_panel_gauge_init(FsContext, sGaugeInstallData *);
bool tu154_panel_gauge_update(FsContext, float);
bool tu154_panel_gauge_draw(FsContext, sGaugeDrawData *);
bool tu154_panel_gauge_kill(FsContext);
void tu154_panel_mouse_callback(FsContext, float, float, unsigned int);
bool tu154_efb_gauge_init(FsContext, sGaugeInstallData *);
bool tu154_efb_gauge_update(FsContext, float);
bool tu154_efb_gauge_draw(FsContext, sGaugeDrawData *);
bool tu154_efb_gauge_kill(FsContext);
void tu154_efb_mouse_callback(FsContext, float, float, unsigned int);
}

namespace {
std::string g_home, g_work, g_logs;
FILE *g_log = nullptr;
CRITICAL_SECTION g_lk;
bool g_lk_ok = false;

// crash trail: the last CR_N module/host steps in memory, written to the log + crash_<time>.txt if the exe crashes
const int CR_N = 256, CR_W = 120;
char g_cr[CR_N][CR_W];
volatile LONG g_crseq = 0;   // systems + render thread
}  // namespace

namespace t154 {
namespace bridge {
// every log line of the exe (host, module, SimLink, view) -> the structured log (logcore.cpp): logssystems.log with
// level + category, the log window / console. Never blocks: a queue push; the writer thread does the I/O.
void host_log(const char *tag, const char *msg) {
  int lv, cat;
  log_classify(tag, msg, &lv, &cat);
  log_push(lv, cat, tag, msg);
}
// t154::logx (src/core/logx.cpp): explicit level + category
void host_logx(int level, const char *cat, const char *msg) {
  int c = log_cat_find(cat), lv0;
  if (c < 0) log_classify("T154N", msg, &lv0, &c);
  log_push(level, c, "T154N", msg);
}
void host_log_context(const char *system_name) { log_set_context(system_name); }
void host_logf(const char *tag, const char *fmt, ...) {
  char b[1024];
  va_list a;
  va_start(a, fmt);
  vsnprintf(b, sizeof b, fmt, a);
  va_end(a);
  host_log(tag, b);
}
void host_crumb(const char *msg) {
  unsigned s = (unsigned)InterlockedIncrement(&g_crseq) - 1;
  snprintf(g_cr[s % CR_N], CR_W, "%08u %s", s, msg);
}
}  // namespace bridge
}  // namespace t154

namespace {
using t154::bridge::host_crumb;
void hlog(const char *fmt, ...) {
  char b[1024];
  va_list a;
  va_start(a, fmt);
  vsnprintf(b, sizeof b, fmt, a);
  va_end(a);
  t154::bridge::host_log("host", b);
}

// unhandled crash: log it, the crash trail, a minidump (logs\crash_<time>.dmp) - then let Windows end the process
LONG WINAPI on_crash(EXCEPTION_POINTERS *ep) {
  static volatile LONG once = 0;
  if (InterlockedExchange(&once, 1)) return EXCEPTION_CONTINUE_SEARCH;
  SYSTEMTIME t;
  GetLocalTime(&t);
  char stamp[32];
  snprintf(stamp, sizeof stamp, "%02d%02d_%02d%02d%02d", t.wDay, t.wMonth, t.wHour, t.wMinute, t.wSecond);
  hlog("CRASH: exception 0x%08lX at %p - crash trail follows (oldest first), dump logs\\crash_%s.dmp",
       ep->ExceptionRecord->ExceptionCode, ep->ExceptionRecord->ExceptionAddress, stamp);
  unsigned seq = (unsigned)g_crseq, n = seq < (unsigned)CR_N ? seq : CR_N;
  for (unsigned i = seq - n; i < seq; i++) t154::bridge::host_log("trail", g_cr[i % CR_N]);
  t154::bridge::log_crash_flush();                                       // trail on disk before the (slow) dump
  HMODULE dh = LoadLibraryA("dbghelp.dll");
  typedef BOOL(WINAPI * MDW)(HANDLE, DWORD, HANDLE, int, void *, void *, void *);
  MDW mdw = dh ? (MDW)GetProcAddress(dh, "MiniDumpWriteDump") : nullptr;
  if (mdw) {
    std::string p = g_logs + "\\crash_" + stamp + ".dmp";
    HANDLE f = CreateFileA(p.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f != INVALID_HANDLE_VALUE) {
      MINIDUMP_EXCEPTION_INFORMATION mei{};                               // dbghelp.h layout (pack 4) - BR-TEST-2
      mei.ThreadId = GetCurrentThreadId();
      mei.ExceptionPointers = ep;
      mei.ClientPointers = FALSE;
      mdw(GetCurrentProcess(), GetCurrentProcessId(), f, MiniDumpWithDataSegs | MiniDumpWithHandleData, &mei, nullptr, nullptr);
      CloseHandle(f);
    }
  }
  t154::bridge::log_crash_flush();
  if (g_log) fflush(g_log);
  return EXCEPTION_EXECUTE_HANDLER;
}

std::string env_or(const char *n, const char *d) { const char *v = getenv(n); return v && *v ? v : d; }

void dirs(const std::string &log_dir) {
  g_home = env_or("T154_BRIDGE_HOME", (env_or("LOCALAPPDATA", ".") + "\\Tu154M_Systems").c_str());
  g_work = g_home + "\\work";
  g_logs = log_dir.empty() ? g_home + "\\logs" : log_dir;
  CreateDirectoryA(g_home.c_str(), nullptr);
  CreateDirectoryA(g_work.c_str(), nullptr);
  CreateDirectoryA(g_logs.c_str(), nullptr);
  // keep the last 5 logs: systems.log -> systems.1.log -> ... -> systems.4.log
  for (int i = 4; i >= 1; i--) {
    std::string a = g_logs + "\\systems" + (i == 1 ? std::string() : "." + std::to_string(i - 1)) + ".log";
    std::string b = g_logs + "\\systems." + std::to_string(i) + ".log";
    MoveFileExA(a.c_str(), b.c_str(), MOVEFILE_REPLACE_EXISTING);
  }
  g_log = ::fopen((g_logs + "\\systems.log").c_str(), "wb");
}

bool lower_contains(std::string s, const char *t) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)tolower(c); });
  return s.find(t) != std::string::npos;
}

// ---- rendering (PERF 03/12) ------------------------------------------------------------------------------------------
// The gauge draw on the systems thread only RECORDS the frame (gfx -> NanoVG -> fsRender* -> a desk_render job, ~5 ms for
// the panel). The render thread rasterises the job in parallel bands (desk_raster: unchanged bands are skipped) and
// streams it (view_frame_rows: only re-rastered tile rows are hashed). One job slot: the systems thread records the next
// screen while the render thread draws the previous one and never waits for pixels (before: one 20-40 ms panel draw per
// systems frame on the systems thread = 20 frames/s, screens 10 fps each). Tests (mock, --draw-every, linger) run the
// same jobs synchronously on the systems thread (deterministic frames).
struct GaugeView { int w, h; double last; FsContext ctx; };
GaugeView g_gv[2] = {{4096, 3096, -1e9, (FsContext)1}, {1536, 1536, -1e9, (FsContext)2}};
double qpc_ms() {
  static LARGE_INTEGER f = [] { LARGE_INTEGER q; QueryPerformanceFrequency(&q); return q; }();
  LARGE_INTEGER c;
  QueryPerformanceCounter(&c);
  return c.QuadPart * 1000.0 / f.QuadPart;
}
struct RenderStats {
  double raster_ms = 0, view_ms = 0, max_ms = 0;
  long jobs = 0, bands = 0, drawn = 0;
  void add(const RenderStats &o) { raster_ms += o.raster_ms; view_ms += o.view_ms; max_ms = std::max(max_ms, o.max_ms); jobs += o.jobs; bands += o.bands; drawn += o.drawn; }
};
DeskJob *record_gauge(int g, double t) {
  GaugeView &v = g_gv[g];
  desk_record_begin(g, v.w, v.h, 0, 0, 0, 0);
  sGaugeDrawData d{};
  d.t = t;
  d.dt = 1.0 / 30.0;
  d.winWidth = d.fbWidth = v.w;
  d.winHeight = d.fbHeight = v.h;
  if (g) tu154_efb_gauge_draw(v.ctx, &d); else tu154_panel_gauge_draw(v.ctx, &d);
  return desk_record_end();
}
// raster + stream one recorded frame (render thread, or the systems thread in the synchronous test modes)
void finish_gauge(int g, DeskJob *J, RenderStats *rs) {
  const GaugeView &v = g_gv[g];
  double a = qpc_ms();
  DeskJobStats st;
  desk_raster(J, &st);
  double b = qpc_ms();
  t154::bridge::view_frame_rows(g, stub_fb_premul(), v.w, v.h, v.w * 4, st.dirty.data(), (int)st.dirty.size());
  double c = qpc_ms();
  desk_job_free(J);
  rs->raster_ms += b - a; rs->view_ms += c - b; rs->max_ms = std::max(rs->max_ms, c - a);
  rs->jobs++; rs->bands += st.bands; rs->drawn += st.bands_drawn;
}
struct RenderSlot {
  std::mutex m;
  std::condition_variable cv, idle;
  DeskJob *job[2] = {nullptr, nullptr};   // one waiting job per gauge
  double since[2] = {0, 0};
  bool busy = false, quit = false, started = false;
  RenderStats st[2];
  std::thread th;
} g_rs;
void render_main() {
  for (;;) {
    DeskJob *J;
    int g;
    {
      std::unique_lock<std::mutex> l(g_rs.m);
      g_rs.cv.wait(l, [] { return g_rs.quit || g_rs.job[0] || g_rs.job[1]; });
      if (!g_rs.job[0] && !g_rs.job[1]) return;
      g = !g_rs.job[0] ? 1 : !g_rs.job[1] ? 0 : g_rs.since[0] <= g_rs.since[1] ? 0 : 1;   // oldest first
      J = g_rs.job[g]; g_rs.job[g] = nullptr; g_rs.busy = true;
    }
    RenderStats loc;
    finish_gauge(g, J, &loc);
    {
      std::lock_guard<std::mutex> l(g_rs.m);
      g_rs.st[g].add(loc);
      g_rs.busy = false;
    }
    g_rs.idle.notify_all();
  }
}
void render_start() {
  if (g_rs.started) return;
  g_rs.started = true;
  g_rs.th = std::thread(render_main);
  // normal priority (03/12): above-normal render/raster threads could take time from MSFS's own threads
}
bool render_slot_free(int g) { std::lock_guard<std::mutex> l(g_rs.m); return !g_rs.job[g]; }
void render_submit(int g, DeskJob *J) {
  { std::lock_guard<std::mutex> l(g_rs.m); g_rs.job[g] = J; g_rs.since[g] = qpc_ms(); }
  g_rs.cv.notify_one();
}
void render_drain() {   // wait until the render thread has nothing queued or running
  if (!g_rs.started) return;
  std::unique_lock<std::mutex> l(g_rs.m);
  g_rs.idle.wait(l, [] { return !g_rs.job[0] && !g_rs.job[1] && !g_rs.busy; });
}
RenderStats render_take(int g) { std::lock_guard<std::mutex> l(g_rs.m); RenderStats s = g_rs.st[g]; g_rs.st[g] = RenderStats(); return s; }
RenderStats g_sync_st[2];   // synchronous modes
bool g_imm = false;          // T154_DESK_IMMEDIATE=1: the pre-03/12 path (draw + raster + stream on the systems thread)
// synchronous draw (tests, linger): record + raster + stream now
bool draw_gauge(int g, double t) {
  render_drain();
  g_gv[g].last = qpc_ms();
  if (g_imm) {
    GaugeView &v = g_gv[g];
    double a = qpc_ms();
    stub_set_size(v.w, v.h);
    stub_clear(0, 0, 0, 0);
    sGaugeDrawData d{};
    d.t = t; d.dt = 1.0 / 30.0; d.winWidth = d.fbWidth = v.w; d.winHeight = d.fbHeight = v.h;
    if (g) tu154_efb_gauge_draw(v.ctx, &d); else tu154_panel_gauge_draw(v.ctx, &d);
    double b = qpc_ms();
    t154::bridge::view_frame(g, stub_fb_premul(), v.w, v.h, v.w * 4);
    RenderStats &r = g_sync_st[g];
    r.raster_ms += b - a; r.view_ms += qpc_ms() - b; r.jobs++;
    return true;
  }
  finish_gauge(g, record_gauge(g, t), &g_sync_st[g]);
  return true;
}

// a fresh module state for a new flight: the simplest correct reset is a new process (external-app style apps do the same)
void restart_self() {
  hlog("restarting");
  char exe[MAX_PATH];
  GetModuleFileNameA(nullptr, exe, MAX_PATH);
  STARTUPINFOA si{}; si.cb = sizeof si;
  PROCESS_INFORMATION pi{};
  std::string cmd = std::string("\"") + exe + "\" --restarted";
  if (CreateProcessA(exe, cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
    CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
  }
}
}  // namespace

namespace t154 {
namespace bridge {
static SimLink *g_link = nullptr;
// stderr of any code that still prints there (SDK, libraries, fprintf(stderr) in streams) -> host_log("stderr")
static void stderr_pump() {
  HANDLE r, w;
  if (!CreatePipe(&r, &w, nullptr, 0)) return;
  int fd = _open_osfhandle((intptr_t)w, 0);
  if (fd < 0 || _dup2(fd, 2) != 0) return;
  setvbuf(stderr, nullptr, _IONBF, 0);
  CreateThread(nullptr, 0, [](LPVOID p) -> DWORD {
    HANDLE r = (HANDLE)p;
    char b[4096]; std::string line; DWORD n;
    while (ReadFile(r, b, sizeof b, &n, nullptr) && n) {
      for (DWORD i = 0; i < n; i++) {
        if (b[i] == '\n') { if (!line.empty() && line.back() == '\r') line.pop_back(); host_log("stderr", line.c_str()); line.clear(); }
        else line += b[i];
      }
    }
    return 0;
  }, r, 0, nullptr);
}
void set_link(SimLink *l) { g_link = l; }
SimLink *link() { return g_link; }
}  // namespace bridge
}  // namespace t154

// the very first thing the exe does, before options / mutex / logs: one line in <home>\logs\launch.log (who started it,
// with which arguments, from where). Diagnoses exe.xml launches that otherwise leave no trace (02/12 19:00: none).
static void launch_trace(int argc, char **argv, const char *what) {
  std::string home = env_or("T154_BRIDGE_HOME", (env_or("LOCALAPPDATA", ".") + "\\Tu154M_Systems").c_str());
  CreateDirectoryA(home.c_str(), nullptr);
  CreateDirectoryA((home + "\\logs").c_str(), nullptr);
  FILE *f = ::fopen((home + "\\logs\\launch.log").c_str(), "ab");
  if (!f) return;
  SYSTEMTIME t;
  GetLocalTime(&t);
  char cwd[MAX_PATH] = "";
  GetCurrentDirectoryA(MAX_PATH, cwd);
  fprintf(f, "%02d/%02d %02d:%02d:%02d pid %lu %s, cwd %s, args:", t.wDay, t.wMonth, t.wHour, t.wMinute, t.wSecond,
          GetCurrentProcessId(), what, cwd);
  for (int i = 1; i < argc; i++) fprintf(f, " [%s]", argv[i]);
  fprintf(f, "\r\n");
  fclose(f);
}

// one-time import of the settings the WASM builds kept in MSFS's WASM work folder (UNS/KLN choice, saved state, EFB,
// menu, looks): native names first, then the old Lua-host "vfs_" names. Marker work\imported_wasm.txt = done.
static void import_wasm_work() {
  std::string marker = g_work + "\\imported_wasm.txt";
  if (GetFileAttributesA(marker.c_str()) != INVALID_FILE_ATTRIBUTES) return;
  const std::string roots[] = {
      env_or("APPDATA", "") + "\\Microsoft Flight Simulator 2024\\WASM\\MSFS2024\\tu154m-2024\\work",
      env_or("LOCALAPPDATA", "") + "\\Packages\\Microsoft.Limitless_8wekyb3d8bbwe\\LocalState\\WASM\\MSFS2024\\tu154m-2024\\work"};
  const char *names[] = {"avionics_type.txt", "saved_state.ini", "looks.txt", "efb_win.txt", "t154m_menu.txt",
                         "efb_startup.txt", "uns1_save.txt", "uns1_save2.txt", "uns1_state.txt", "uns_cdu_look.txt",
                         "loading_screen.txt"};
  std::string done;
  for (const std::string &r : roots) {
    if (GetFileAttributesA(r.c_str()) == INVALID_FILE_ATTRIBUTES) continue;
    for (const char *n : names) {
      for (const char *pre : {"", "vfs_"}) {
        std::string src = r + "\\" + pre + n;
        if (GetFileAttributesA(src.c_str()) == INVALID_FILE_ATTRIBUTES) continue;
        if (CopyFileA(src.c_str(), (g_work + "\\" + n).c_str(), FALSE)) done += std::string(" ") + pre + n;
        break;
      }
    }
    hlog("settings imported from the WASM work folder %s:%s", r.c_str(), done.empty() ? " (nothing found)" : done.c_str());
    break;
  }
  FILE *f = ::fopen(marker.c_str(), "wb");
  if (f) { fprintf(f, "%s\n", done.c_str()); fclose(f); }
}

int main(int argc, char **argv) {
  using namespace t154::bridge;
  launch_trace(argc, argv, "start");
  bool mock = false, view = true, restarted = false, fast = false, async_draw = false, opt_console = false, opt_window = false;
  std::string mock_opts, stats_path, log_dir, bad_opts;
  long max_frames = -1, draw_every = 0;
  double screen_hz_opt = 0;
  int port = 47155;
  double linger = 0;
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i];
    auto val = [&](const char *what) -> std::string {
      if (i + 1 >= argc) { fprintf(stderr, "%s needs a value\n", what); exit(2); }
      return argv[++i];
    };
    if (a == "--mock") { mock = true; if (i + 1 < argc && argv[i + 1][0] != '-') mock_opts = argv[++i]; }
    else if (a == "--frames") max_frames = atol(val("--frames").c_str());
    else if (a == "--port" || a == "--view-port") { port = atoi(val("--view-port").c_str()); if (port == 0) view = false; }
    else if (a == "--no-view") view = false;
    else if (a == "--fast") fast = true;
    else if (a == "--linger") linger = atof(val("--linger").c_str());
    else if (a == "--stats") stats_path = val("--stats");
    else if (a == "--log-dir") log_dir = val("--log-dir");
    else if (a == "--draw-every") draw_every = atol(val("--draw-every").c_str());
    else if (a == "--restarted") restarted = true;
    else if (a == "--screen-hz") screen_hz_opt = atof(val("--screen-hz").c_str());
    else if (a == "--console") opt_console = true;   // old text console instead of the log window
    else if (a == "--window") opt_window = true;     // log window also in the mock
    else if (a == "--async-draw") async_draw = true;   // test: the sim draw path (render thread, paced) in the mock
    else if (a == "auto" || a == "-auto") {}   // exe.xml style arguments
    else if (a.rfind("--sc-", 0) == 0) { if (a != "--sc-host" && a != "--sc-take" && i + 1 < argc) i++; }   // share_link.cpp
    else bad_opts += " " + a;                                             // logged below; never a silent exit
  }
#ifndef T154_BRIDGE_MOCK
  if (mock) { fprintf(stderr, "--mock needs Tu154M_Systems_mock.exe (native\\build\\build_bridge.cmd --mock)\n"); return 2; }
#endif
  if (!mock) {                                                            // one systems app per user session
    HANDLE one = CreateMutexA(nullptr, TRUE, "Local\\Tu154M_Systems");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
      if (!restarted) { launch_trace(argc, argv, "exit: already running"); printf("Tu154M_Systems is already running - this window closes.\n"); Sleep(3000); return 0; }
      WaitForSingleObject(one, 10000);                                    // the old process is exiting
    }
  } else if (log_dir.empty()) {                                           // mock: logs next to the mock outputs
    size_t p = mock_opts.find("out=");
    if (p != std::string::npos) { log_dir = mock_opts.substr(p + 4); log_dir = log_dir.substr(0, log_dir.find(';')); }
  }
  InitializeCriticalSection(&g_lk);
  g_lk_ok = true;
  SetUnhandledExceptionFilter(on_crash);
  // LOG 03/12: the sim exe shows the log window (logwin.cpp); --console (and the mock, unless --window) = the text console
  const bool ui = mock ? opt_window && !opt_console : !opt_console;
  if (!ui && !GetConsoleWindow() && AllocConsole()) {                     // started detached (exe.xml NewConsole False):
    FILE *f;                                                              // own log window anyway
    freopen_s(&f, "CONOUT$", "w", stdout);
    freopen_s(&f, "CONOUT$", "w", stderr);
  }
  if (GetConsoleWindow()) { SetConsoleTitleA(mock ? "Tu-154M Systems (mock)" : "Tu-154M Systems"); SetConsoleOutputCP(CP_UTF8); }
  if (mock && !log_dir.empty() && !getenv("T154_BRIDGE_HOME"))           // mock: home (work\ = save files) inside the test
    _putenv(("T154_BRIDGE_HOME=" + log_dir).c_str());                     // output, never the user's real Tu154M_Systems folder
  dirs(log_dir);
  log_start(g_log, !ui);   // writer thread: file + stdout (console / redirected stdout) unless the log window is up
  if (ui) logwin_start(mock ? "Tu-154M Systems (mock)" : "Tu-154M Systems", g_logs.c_str());
  if (ui && GetConsoleWindow()) FreeConsole();   // Windows Terminal hosts consoles: SW_HIDE leaves its tab, FreeConsole closes it   // 03/12 user: only the tray icon, no other windows
  stderr_pump();
  hlog("Tu154M_Systems start (%s%s), home %s", mock ? "mock" : "SimConnect", restarted ? ", restarted" : "", g_home.c_str());
  hlog("log file %s\\systems.log (previous runs: systems.1..4.log)", g_logs.c_str());
  if (!bad_opts.empty()) hlog("ignored unknown options:%s", bad_opts.c_str());
  if (!mock) import_wasm_work();
  _putenv("T154_SAVE_STATE=1");                                           // looks / save_state / prefs persist (work dir)
  _putenv(("T154_DESK_WORK=" + g_work).c_str());                         // test/desk/compat.h: module "\work\x" -> <home>\work\x
  _putenv(("T154_WORK_DIR=" + g_work).c_str());                          // SND-4: misc/work_file.h save files
  keybinds_start(g_work.c_str());                                        // KEYS: controller bindings (work\keybinds.json)

#ifdef T154_BRIDGE_MOCK
  SimLink *L = make_mock_link(mock_opts.empty() ? nullptr : mock_opts.c_str());   // test/bridge/mock_link.cpp
  mock = true;
#else
  SimLink *L = make_sc_link();
#endif
  if (!L) { hlog("ERROR: no SimLink"); return 1; }
  L = share_wrap(L, argc, argv);                                         // shared cockpit (share_link.cpp): pass-through solo
  set_link(L);
  if (view && !view_start(port)) hlog("view: port %d busy - screens fail (another Tu154M_Systems?)", port);
  FILE *stats = stats_path.empty() ? nullptr : ::fopen(stats_path.c_str(), "wb");
  if (stats) fprintf(stats, "frame\tcore_ms\tdraw_ms_panel\tdraw_ms_efb\tview_ms\ttiles\tbytes\n");
  else if (!stats_path.empty()) hlog("ERROR: cannot write stats %s", stats_path.c_str());
  LARGE_INTEGER qf;
  QueryPerformanceFrequency(&qf);
  auto now_ms = [&]() { LARGE_INTEGER c; QueryPerformanceCounter(&c); return c.QuadPart * 1000.0 / qf.QuadPart; };

  // PERF 03/12: screens are recorded jobs; the sim runs them on the render thread, tests synchronously
  g_imm = atoi(env_or("T154_DESK_IMMEDIATE", "0").c_str()) != 0;
  const bool test_draw = (mock || draw_every > 0) && !async_draw;   // deterministic: both gauges, synchronously
  const bool sync_draw = test_draw || g_imm;
  if (!g_imm) desk_set_deferred(true, !sync_draw);
  double screen_hz = screen_hz_opt > 0 ? screen_hz_opt : atof(env_or("T154_SCREEN_HZ", "30").c_str());
  if (screen_hz < 5 || screen_hz > 120) screen_hz = 30;
  const double period_ms = 1000.0 / screen_hz;
  if (view && !sync_draw) render_start();
  hlog("screens: %s, up to %.0f fps each", g_imm ? "IMMEDIATE (T154_DESK_IMMEDIATE, old path)" : sync_draw ? "synchronous (test)" : "render thread + parallel bands", screen_hz);
  tu154_panel_gauge_init((FsContext)1, nullptr);
  tu154_efb_gauge_init((FsContext)2, nullptr);
  bool active = false, ever_active = false;
  double last_t = -1, st = 0;
  long frames = 0;
  // status line every 10 s: connection, aircraft, sim frames/s, drawn frames/s per screen, view clients, mouse events
  DWORD st_tick = GetTickCount();
  long st_frames = 0, st_draw[2] = {0, 0}, st_mouse = 0, st_tries = 0;
  double st_rec[2] = {0, 0}, st_core = 0, st_core_max = 0;
  bool was_paused = false, was_running = false;
  int rc = 0;
  const long crash_at = atol(env_or("T154_BRIDGE_CRASHTEST", "0").c_str());   // test only: crash after N frames
  timeBeginPeriod(1);
  for (;;) {
    if (ui) {
      logwin_set_connected(L->connected());
      if (logwin_quit_requested()) {                                     // tray icon > Quit (confirmed when connected)
        hlog("quit from the tray icon - systems stop, the cockpit goes dark");
        break;
      }
    }
    if (!L->connected()) {
      if (ever_active && !mock) { hlog("sim connection lost - exit"); break; }
      if (!L->open("Tu154M Systems")) {
        if (mock) { hlog("ERROR: mock open failed"); rc = 1; break; }
        if (st_tries++ % 15 == 0) hlog("waiting for MSFS (SimConnect not available yet)");
        if (restarted && st_tries > 30) { hlog("restarted, but no sim within 60 s - exit"); break; }
        Sleep(2000);
        continue;
      }
      hlog("connected to the sim");
    }
    if (GetTickCount() - st_tick >= 10000) {
      double sec = (GetTickCount() - st_tick) / 1000.0;
      const SysState &s0 = L->state();
      char stl[512];
      snprintf(stl, sizeof stl, "status: %s, sim %s%s, %.0f frames/s, screens %.0f/%.0f fps, clients %d/%d, mouse %ld, aircraft %s",
           active ? "ACTIVE" : "idle", s0.sim_running ? "running" : "menu", s0.paused ? " (paused)" : "",
           st_frames / sec, st_draw[0] / sec, st_draw[1] / sec, view ? view_clients(0) : 0, view ? view_clients(1) : 0,
           st_mouse, s0.aircraft_path.empty() ? "-" : s0.aircraft_path.c_str());
      hlog("%s", stl);
      log_set_status(stl + 8);
      for (int g = 0; g < 2; g++) {   // PERF: where the screen time goes (record on this thread, raster + stream on the render thread)
        RenderStats r = sync_draw ? g_sync_st[g] : render_take(g);
        if (sync_draw) g_sync_st[g] = RenderStats();
        if (st_draw[g] || r.jobs)
          hlog("perf %s: %.0f fps, record %.1f ms, raster %.1f ms, stream %.1f ms (max %.0f), bands drawn %.0f%%", g ? "efb" : "panel",
               r.jobs / sec, st_draw[g] ? st_rec[g] / st_draw[g] : 0, r.jobs ? r.raster_ms / r.jobs : 0, r.jobs ? r.view_ms / r.jobs : 0, r.max_ms,
               r.bands ? 100.0 * r.drawn / r.bands : 0);
      }
      if (st_frames) hlog("perf systems: %.2f ms avg per frame, max %.1f ms", st_core / st_frames, st_core_max);
      st_tick = GetTickCount(); st_frames = st_draw[0] = st_draw[1] = st_mouse = 0;
      st_rec[0] = st_rec[1] = st_core = st_core_max = 0;
    }
    if (L->quit_requested()) { hlog(mock ? "mock: run complete (%ld frames)" : "sim quit (%ld frames)", frames); break; }
    bool frame = L->pump(&st);
    if (view) view_poll();
    const SysState &s = L->state();
    bool ours = mock || lower_contains(s.aircraft_path, "tu154m_2024");
    if (active && !ours && s.aircraft_path.empty()) {                    // sim shutting down / menu: no aircraft at all
      Sleep(1);                                                           // (quit or a dropped connection ends the loop)
      continue;
    }
    if (active && !ours) {                                               // another aircraft loaded: start clean next time
      hlog("Tu-154M unloaded (%s) - restarting for a fresh state", s.aircraft_path.c_str());
      render_drain();
      tu154_panel_gauge_kill((FsContext)1); tu154_efb_gauge_kill((FsContext)2);
      L->close();
      restart_self();
      break;
    }
    // 03/12 sim: MSFS "Restart flight" (and a new flight with the same aircraft) = sim stop + sim start with the L:vars
    // wiped; the core kept its old state (switches read back as 0, HOST_READY 0 -> stock GSE on the runway). Start fresh:
    // the new process takes the engines-running / cold load path like any other load.
    if (active && ours && s.sim_running && !was_running) {
      hlog("sim restarted with the Tu-154M loaded (flight restart / new flight) - restarting for a fresh state");
      render_drain();
      tu154_panel_gauge_kill((FsContext)1); tu154_efb_gauge_kill((FsContext)2);
      L->close();
      restart_self();
      break;
    }
    // 04/12: the user picked the package folder in the "package not found" message (files_net.cpp): the files layer
    // resolved its paths at start, so a new process picks the folder up from work\package_path.txt
    if (files_restart_wanted()) {
      hlog("package folder chosen - restarting");
      render_drain();
      tu154_panel_gauge_kill((FsContext)1); tu154_efb_gauge_kill((FsContext)2);
      L->close();
      restart_self();
      break;
    }
    if (s.sim_running != was_running) { was_running = s.sim_running; hlog("sim %s", s.sim_running ? "running (flight loaded)" : "stopped (menu)"); }
    if (s.paused != was_paused) { was_paused = s.paused; hlog("sim %s", s.paused ? "paused" : "resumed"); }
    if (!active && ours && s.sim_running) { active = ever_active = true; hlog("Tu-154M loaded: %s - systems running", s.aircraft_path.empty() ? "(mock)" : s.aircraft_path.c_str()); }
    if (!frame) {
      if (mock && L->quit_requested()) continue;
      if (mock) { hlog("ERROR: mock pump gave no frame"); rc = 1; break; }
#ifndef T154_BRIDGE_MOCK
      link_wait(L, 5);                                                    // BR-SC: wakes on SimConnect's event handle
#else
      Sleep(1);
#endif
      continue;
    }
    if (!active) { if (!fast) Sleep(0); continue; }
    st_frames++;
    if (frames < 3 || frames % 600 == 0) { char cb[48]; snprintf(cb, sizeof cb, "frame %ld t %.2f", frames, st); host_crumb(cb); }
    // dt = sim time delta (deterministic in the mock: exactly its step); first frame 1/30 as in the desk host
    double dt = last_t < 0 ? 1.0 / 30.0 : st - last_t;
    last_t = st;
    if (dt < 0 || dt > 0.25) dt = 1.0 / 30.0;
    if (s.paused) dt = 0;
    double t0 = now_ms();
    keybinds_frame();                                                    // KEYS: bound controller buttons -> cockpit L:vars / commands
    tu154_panel_gauge_update((FsContext)1, (float)dt);
    tu154_efb_gauge_update((FsContext)2, (float)dt);
    ViewMouse m;
    while (view && view_mouse(&m)) {
      st_mouse++;
      char cb[96];
      snprintf(cb, sizeof cb, "mouse g%d %.0f,%.0f f%u", m.gauge, m.x, m.y, m.flags);
      host_crumb(cb);
      if (!share_mouse_local(m.gauge, m.x, m.y, m.flags)) continue;     // shared cockpit slave: goes to the host
      if (m.gauge) tu154_efb_mouse_callback((FsContext)2, m.x, m.y, m.flags);
      else tu154_panel_mouse_callback((FsContext)1, m.x, m.y, m.flags);
    }
    { int g; float x, y; unsigned f;                                     // shared cockpit: the crew's EFB / panel mouse
      while (share_mouse_remote(&g, &x, &y, &f)) { if (g) tu154_efb_mouse_callback((FsContext)2, x, y, f); else tu154_panel_mouse_callback((FsContext)1, x, y, f); } }
    double t1 = now_ms(), dms[2] = {0, 0};
    if (view && test_draw) for (int g = 0; g < 2; g++) {   // tests: deterministic, both gauges
      if (view_clients(g) <= 0) continue;
      bool due = draw_every > 0 ? frames % draw_every == 0 : true;
      double a = now_ms();
      if (due && draw_gauge(g, st)) st_draw[g]++;
      dms[g] = now_ms() - a;
      if (due) st_rec[g] += dms[g];
    } else if (view) {
      // sim: every screen that is due (each up to T154_SCREEN_HZ on the wall clock, also while paused) and whose render
      // slot is free is recorded now; the render thread rasterises + streams it while the systems keep running.
      // T154_DESK_IMMEDIATE (old path): at most one screen per systems frame, drawn here.
      double now = qpc_ms();
      int order[2] = {0, 1};
      if (now - g_gv[1].last > now - g_gv[0].last) { order[0] = 1; order[1] = 0; }   // the one waiting longest first
      for (int g : order) {
        if (view_clients(g) <= 0) continue;
        GaugeView &v = g_gv[g];
        double age = now - v.last;
        if (age < period_ms - 3.0 || (!g_imm && !render_slot_free(g))) continue;
        v.last = age < 2 * period_ms ? v.last + period_ms : now;   // steady cadence, no catch-up bursts
        double a = now_ms();
        if (g_imm) draw_gauge(g, st); else render_submit(g, record_gauge(g, st));
        st_draw[g]++;
        dms[g] = now_ms() - a;
        st_rec[g] += dms[g];
        if (g_imm) break;
      }
    }
    double t2 = now_ms();
    L->flush();
    frames++;
    { double cf = now_ms() - t0; st_core += cf; if (cf > st_core_max) st_core_max = cf; }
    if (stats) { int tl = 0; long long by = 0; if (view) view_take_stats(&tl, &by);
      fprintf(stats, "%ld\t%.3f\t%.3f\t%.3f\t%.3f\t%d\t%lld\n", frames, t1 - t0, dms[0], dms[1], now_ms() - t2, tl, by); }
    if (max_frames > 0 && frames >= max_frames) { hlog("%ld frames done", frames); break; }
    if (crash_at > 0 && frames == crash_at) { hlog("T154_BRIDGE_CRASHTEST: forced access violation"); *(volatile int *)nullptr = 1; }
  }
  render_drain();
  if (linger > 0 && view) {                                               // test: final frames stay fetchable
    hlog("linger %.1f s", linger);
    for (int g = 0; g < 2; g++) if (view_clients(g) > 0) {               // BR-TEST-3: redraw the same instant until
      int i = 0;                                                          // every lazily loaded asset is resident
      for (; i < 300; i++) {
        files_poll();
        draw_gauge(g, st);
        if (t154::g::images_loading() == 0) break;
        view_poll();
        Sleep(2);
      }
      hlog("linger: %s steady after %d draws", g ? "efb" : "panel", i + 1);
    }
    DWORD end = GetTickCount() + (DWORD)(linger * 1000);
    while ((long)(end - GetTickCount()) > 0) { view_poll(); Sleep(5); }
  }
  timeEndPeriod(1);
  if (stats) fclose(stats);
  if (view) view_stop();
  L->close();
  hlog("exit (%s)", rc ? "error" : "ok");
  // BR-TEST-2: the stderr pump thread / CRT teardown may still log - detach the file under the lock, then close it
  FILE *lf = log_detach_file();                                          // queue drained, file detached
  g_log = nullptr;
  if (lf) fclose(lf);
  // everything is flushed and closed: end here. CRT teardown with the stderr pump thread still blocked on the pipe ends in
  // a ucrt fail-fast (0xC0000409, BR-TEST gate 02/12 17:58) - a clean exit code matters (WER, the gate, MSFS logs).
  fflush(stdout);
  keybinds_stop();
  logwin_stop();   // no ghost tray icon
  TerminateProcess(GetCurrentProcess(), (UINT)rc);
  return rc;
}
