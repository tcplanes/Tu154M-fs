// Tu-154M native - package files for the wasm gauge (CORE stream, wasm only; the exe reads files in bridge/files_net.cpp).
// Hardware keys, pause, TCAS and the simulator nav data live in msfs_sc.cpp / nav_wasm.cpp (one in-sim SimConnect link).
// read_file(): "nav/..." = the simulator's navigation database (nav_wasm.cpp, delivered when ready); "work/..." = the
// module's writable \work\ folder; everything else = the package's SASL tree through the asynchronous MSFS file API.
#ifdef _MSFS_WASM
#include <MSFS/MSFS.h>
#ifndef T154_MSFS2020
#include <MSFS/MSFS_IO.h>
#else
typedef int FsIOFile;   // MSFS 2020: no fsIO API - package files are read with stdio (synchronous, see f_step)
#endif
#include <cstring>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <string>
#include <vector>
#include "core_int.h"
#include "sc_wasm.h"

// package folder of the gauge files below html_ui/Pages/VCockpit/Instruments/ (tu154m-fs-native: TU154N, so both packages
// can be installed side by side without their html_ui files overriding each other)
#if defined(T154_NATIVE_PKG) && !defined(T154_INSTR_DIR)
#define T154_INSTR_DIR "TU154N"
#endif
#ifndef T154_INSTR_DIR
#define T154_INSTR_DIR "TU154M"
#endif

namespace t154 {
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
const char *BASE = "html_ui/Pages/VCockpit/Instruments/" T154_INSTR_DIR "/SASL/";
inline unsigned tok_of(void *ud) { return (unsigned)(uintptr_t)ud; }
#ifdef T154_MSFS2020
void f_close() { g_fh = 0; }
#else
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
#endif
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
#ifdef T154_MSFS2020
    // 06/12 MSFS 2020 native: stdio on the package VFS, whole file at once (the files are small data / image files)
    FILE *f = fopen(p.c_str(), "rb");
    if (!f) { g_ftry++; return true; }
    fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET);
    g_fsize = sz > 0 ? (size_t)sz : 0;
    g_fbuf = (char *)malloc(g_fsize + 1);
    if (!g_fbuf) { fclose(f); g_fph = F_READ_FAIL; return true; }
    g_fbuf[g_fsize] = 0;
    g_fph = fread(g_fbuf, 1, g_fsize, f) == g_fsize ? F_READ_OK : F_READ_FAIL;
    fclose(f);
    return true;
#else
    g_fph = F_OPENING;   // set BEFORE fsIOOpen: its callback may run inside the call
    FsIOFile h = fsIOOpen(p.c_str(), FsIOOpenFlag_RDONLY, f_open, (void *)(uintptr_t)g_ftok);
    if (h == FS_IO_ERROR_FILE && g_fph == F_OPENING) { g_fph = F_IDLE; g_ftry++; }
    return true;
#endif
  }
  case F_OPEN_FAIL: g_fph = F_IDLE; g_ftry++; return true;
  case F_READ_OK: f_done(true); return true;
  case F_READ_FAIL: free(g_fbuf); g_fbuf = nullptr; g_fsize = 0; f_close(); f_done(false); return true;
  default: return false;   // F_OPENING / F_READING: wait for the callback
  }
}
// nav/ (simulator database) and work/ requests: delivered from files_poll() too, never inside read_file()
struct MemReq { std::string rel; FileDone done; void *ud; };
std::vector<MemReq> g_navwait, g_workq;
void deliver(const MemReq &r, const char *data, size_t len) { r.done(r.rel.c_str(), data, data ? len : 0, r.ud); }
void mem_poll() {
  if (!g_workq.empty()) {
    std::vector<MemReq> q; q.swap(g_workq);
    for (const MemReq &r : q) {
      std::string p = "\\work\\" + r.rel.substr(5);
      FILE *f = fopen(p.c_str(), "rb");
      if (!f) { p = "work/" + r.rel.substr(5); f = fopen(p.c_str(), "rb"); }
      if (!f) { deliver(r, nullptr, 0); continue; }
      std::string s; char b[8192]; size_t n;
      while ((n = fread(b, 1, sizeof b, f)) > 0) s.append(b, n);
      fclose(f);
      deliver(r, s.c_str(), s.size());
    }
  }
  if (!g_navwait.empty()) {
    std::vector<MemReq> still, ready;
    std::vector<std::string> data;
    std::vector<int> ok;
    for (MemReq &r : g_navwait) {
      std::string d;
      int st = wsc::nav_resolve(r.rel, &d);
      if (!st) { still.push_back(r); continue; }
      ready.push_back(r); ok.push_back(st == 1); data.push_back(std::move(d));   // std::string: NUL-terminated, no copy
    }
    g_navwait.swap(still);
    for (size_t i = 0; i < ready.size(); i++) deliver(ready[i], ok[i] ? data[i].c_str() : nullptr, ok[i] ? data[i].size() : 0);
  }
}
}  // namespace

namespace plat {
void files_poll() {
  static const bool nofiles = flag("nofiles");
  mem_poll();
  if (!nofiles) for (int guard = 0; guard < 64 && f_step(); guard++) {}
}
}  // namespace plat

void read_file(const char *rel, FileDone done, void *ud) {
  if (!rel || !done) return;
  std::string r(rel);
  if (r.compare(0, 4, "/XP/") == 0) r = "xp/" + r.substr(4);   // X-Plane absolute paths of the packaged xp tree
  for (char &c : r) if (c == 92) c = '/';
  if (r.compare(0, 4, "nav/") == 0) { g_navwait.push_back({r, done, ud}); return; }
  if (r.compare(0, 5, "work/") == 0) { g_workq.push_back({r, done, ud}); return; }
  g_fq.push_back({r, done, ud});   // started by files_poll() from the update callback
}
}  // namespace t154
#endif  // _MSFS_WASM
