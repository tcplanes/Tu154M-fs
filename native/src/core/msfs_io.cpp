#ifdef _MSFS_WASM
#include <MSFS/MSFS.h>
#ifndef T154_MSFS2020
#include <MSFS/MSFS_IO.h>
#else
typedef int FsIOFile;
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

#if defined(T154_NATIVE_PKG) && !defined(T154_INSTR_DIR)
#define T154_INSTR_DIR "TU154N"
#endif
#ifndef T154_INSTR_DIR
#define T154_INSTR_DIR "TU154M"
#endif

namespace t154 {
namespace {
struct FileReq { std::string rel; FileDone done; void *ud; };
std::deque<FileReq> g_fq;
enum FPhase { F_IDLE, F_OPENING, F_OPEN_FAIL, F_READING, F_READ_OK, F_READ_FAIL };
FPhase g_fph = F_IDLE;
unsigned g_ftok = 0;
int g_ftry = 0;
FsIOFile g_fh = 0;
char *g_fbuf = nullptr;
size_t g_fsize = 0;
const char *PRE[] = {"./", "", "/", ".\\", "\\"};
const int NPRE = 5;
const char *BASE = "html_ui/Pages/VCockpit/Instruments/" T154_INSTR_DIR "/SASL/";
const char *SBASE = "html_ui/" T154_INSTR_DIR "/";
std::string short_rel(const std::string &r) {
  static const char *const CM = "xp/Aircraft/tu154m/plugins/sasl/data/modules/Custom Module/", *const XP = "xp/Aircraft/tu154m/";
  if (r.compare(0, strlen(CM), CM) == 0) return "c/" + r.substr(strlen(CM));
  if (r.compare(0, strlen(XP), XP) == 0) return "x/" + r.substr(strlen(XP));
  return r;
}
std::string try_path(int k, const std::string &rel) {
  return k < NPRE ? std::string(PRE[k]) + SBASE + short_rel(rel) : std::string(PRE[k - NPRE]) + BASE + rel;
}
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
  g_fph = F_READING;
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
  r.done(r.rel.c_str(), ok ? buf : nullptr, ok ? len : 0, r.ud);
  free(buf);
}
bool f_step() {
  if (g_fq.empty()) return false;
  switch (g_fph) {
  case F_IDLE: {
    if (g_ftry >= 2 * NPRE) { f_done(false); return true; }
    std::string p = try_path(g_ftry, g_fq.front().rel);
    g_ftok++;
#ifdef T154_MSFS2020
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
    g_fph = F_OPENING;
    FsIOFile h = fsIOOpen(p.c_str(), FsIOOpenFlag_RDONLY, f_open, (void *)(uintptr_t)g_ftok);
    if (h == FS_IO_ERROR_FILE && g_fph == F_OPENING) { g_fph = F_IDLE; g_ftry++; }
    return true;
#endif
  }
  case F_OPEN_FAIL: g_fph = F_IDLE; g_ftry++; return true;
  case F_READ_OK: f_done(true); return true;
  case F_READ_FAIL: free(g_fbuf); g_fbuf = nullptr; g_fsize = 0; f_close(); f_done(false); return true;
  default: return false;
  }
}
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
      ready.push_back(r); ok.push_back(st == 1); data.push_back(std::move(d));
    }
    g_navwait.swap(still);
    for (size_t i = 0; i < ready.size(); i++) deliver(ready[i], ok[i] ? data[i].c_str() : nullptr, ok[i] ? data[i].size() : 0);
  }
}
}

namespace plat {
void files_poll() {
  static const bool nofiles = flag("nofiles");
  mem_poll();
  if (!nofiles) for (int guard = 0; guard < 64 && f_step(); guard++) {}
}
}

void read_file(const char *rel, FileDone done, void *ud) {
  if (!rel || !done) return;
  std::string r(rel);
  if (r.compare(0, 4, "/XP/") == 0) r = "xp/" + r.substr(4);
  for (char &c : r) if (c == 92) c = '/';
  if (r.compare(0, 4, "nav/") == 0) { g_navwait.push_back({r, done, ud}); return; }
  if (r.compare(0, 5, "work/") == 0) { g_workq.push_back({r, done, ud}); return; }
  g_fq.push_back({r, done, ud});
}
}
#endif
