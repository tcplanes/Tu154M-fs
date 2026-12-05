// Tu-154M systems bridge - structured log (03/12, PERF/LOG session). Every log line of the exe (host_log, the module's
// t154::log / t154::logx, SimConnect, view, stderr) becomes an entry {time, level, category, tag, text}:
//   - log_push() never blocks the caller for more than a vector push under a short mutex (systems thread safe)
//   - a writer thread drains the queue into logs\systems.log (level + category columns), the console (--console or an
//     attached terminal) and the viewer store (bounded, newest LOG_KEEP entries) read by the log window (logwin.cpp)
// Categories = Tu-154 systems (electrics, hydro, ... UNS-1, TCAS ...) + bridge parts (SimConnect, host, view); the
// category of an untagged module line comes from its text prefix ("APU: ...", "UNS-1: ...") or the system that is
// running when it is logged (t154::log_context, set by the core around each system update).
#pragma once
#include <cstdint>
#include <cstdio>
#include <deque>
#include <mutex>
#include <string>

namespace t154 {
namespace bridge {

enum { LV_ERROR = 1, LV_WARN = 2, LV_INFO = 3, LV_DEBUG = 4, LV_TRACE = 5, LV_N = 6 };
const char *lv_name(int lv);        // "ERROR", "WARN", "INFO", "DEBUG", "TRACE"

struct LogCat { const char *id, *label; int group; };
int log_ncat();
const LogCat &log_cat(int i);
int log_cat_find(const char *id);   // by id or label, case-insensitive; -1 = none
int log_ngroup();
const char *log_group(int g);
int log_cat_other();                // "core / other"

struct LogEntry {
  uint64_t seq = 0;
  uint32_t ms = 0;                  // ms of the local day
  uint8_t lv = LV_INFO, cat = 0;
  std::string tag, text;
};
constexpr size_t LOG_KEEP = 60000;  // viewer store size

// writer: f = the log file (may be null), console = also print to stdout
void log_start(FILE *f, bool console);
void log_push(int lv, int cat, const char *tag, const char *msg);
void log_classify(const char *tag, const char *msg, int *lv, int *cat);   // level + category of an untyped line
void log_set_context(const char *system_name);   // this thread's running system (module lines without a prefix)
const char *log_context();
void log_flush();                   // drain the queue now (blocking; exit)
void log_crash_flush();             // crash handler: best effort, never waits long
FILE *log_detach_file();            // stop writing the file (exit); returns it for fclose
void log_set_console(bool on);

// viewer store (only the writer thread appends; readers lock m briefly)
struct LogStore {
  std::mutex m;
  std::deque<LogEntry> e;           // e[i].seq == first + i
  uint64_t first = 1, next = 1;     // seq range [first, next)
  uint64_t gen = 0;                 // bumped on every change (append / clear)
  uint32_t count[64][LV_N] = {};    // per category and level since start / clear
  std::string status;               // the host's latest status line (top of the window)
};
LogStore &log_store();
void log_store_clear();
void log_set_status(const char *s);

}  // namespace bridge
}  // namespace t154

namespace t154 {
namespace bridge {
// log window (logwin.cpp): own UI thread, USER32 + GDI only; settings in <logs_dir>\logwin.ini
void logwin_start(const char *title, const char *logs_dir);
void logwin_set_connected(bool c);   // for the quit warning
bool logwin_quit_requested();        // tray icon right-click > Quit (confirmed)
void logwin_stop();                  // removes the tray icon (call before the process ends)
}  // namespace bridge
}  // namespace t154
