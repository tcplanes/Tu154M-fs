// Tu-154M systems bridge - structured log core (logcore.h).
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "logcore.h"
#include <atomic>
#include <cctype>
#include <condition_variable>
#include <cstring>
#include <thread>
#include <vector>

namespace t154 {
namespace bridge {

namespace {
const char *const LV[LV_N] = {"?", "ERROR", "WARN", "INFO", "DEBUG", "TRACE"};
const char *const GROUPS[] = {"Aircraft systems", "Avionics", "Cockpit", "Bridge"};
const LogCat CATS[] = {
    {"electrics", "Electrics", 0},      {"hydro", "Hydraulics", 0},        {"fuel", "Fuel", 0},
    {"engines", "Engines", 0},          {"apu", "APU", 0},                 {"start", "Engine start", 0},
    {"fire", "Fire protection", 0},     {"aircond", "Air cond / press", 0}, {"antiice", "Anti-ice", 0},
    {"lights", "Lights", 0},            {"controls", "Flight controls", 0}, {"gear", "Landing gear", 0},
    {"brakes", "Brakes", 0},            {"msrp", "MSRP recorder", 0},
    {"absu", "ABSU autopilot", 1},      {"tks", "TKS heading", 1},         {"instruments", "Instruments", 1},
    {"uns1", "UNS-1 FMS", 1},           {"nvu", "NVU / PA-3", 1},          {"radios", "Radios / nav", 1},
    {"tcas", "TCAS / XPDR", 1},         {"taws", "TAWS", 1},               {"radar", "Weather radar", 1},
    {"efb", "EFB", 2},                  {"sounds", "Sounds", 2},           {"screens", "Screens (gfx)", 2},
    {"cockpit", "Cockpit / clicks", 2}, {"xtlua", "XTLua scripts", 2},     {"core", "Core / other", 2},
    {"simconnect", "SimConnect", 3},    {"host", "Host", 3},               {"view", "View stream", 3},
    {"mock", "Mock (tests)", 3},
};
constexpr int NCAT = (int)(sizeof CATS / sizeof CATS[0]);
static_assert(NCAT <= 64, "LogStore::count");

// prefix -> category; used for the start of a module line (lower case) and for running system names
struct Rule { const char *pre; const char *cat; };
const Rule MSG_RULES[] = {
    {"uns", "uns1"}, {"fms", "uns1"}, {"cdu", "uns1"}, {"absu", "absu"}, {"apu", "apu"}, {"gfx", "screens"},
    {"pa-3", "nvu"}, {"pa3", "nvu"}, {"nvu", "nvu"}, {"efb", "efb"}, {"snd", "sounds"}, {"sound", "sounds"},
    {"rud", "engines"}, {"hw throttle", "engines"}, {"eng", "engines"}, {"hw park", "brakes"}, {"brake", "brakes"},
    {"switch_anim", "cockpit"}, {"clicks", "cockpit"}, {"cockpit", "cockpit"}, {"start", "start"}, {"tcas", "tcas"},
    {"xpdr", "tcas"}, {"taws", "taws"}, {"radar", "radar"}, {"wxr", "radar"}, {"elec", "electrics"},
    {"fuel", "fuel"}, {"hydro", "hydro"}, {"gear", "gear"}, {"radio", "radios"}, {"vhf", "radios"}, {"adf", "radios"},
    {"kln", "radios"}, {"gns", "radios"}, {"gtn", "radios"}, {"kav", "radar"}, {"tks", "tks"}, {"gik", "tks"},
    {"fire", "fire"}, {"skv", "aircond"}, {"kskv", "aircond"}, {"anti", "antiice"}, {"light", "lights"},
    {"flap", "controls"}, {"trim", "controls"}, {"msrp", "msrp"}, {"xt", "xtlua"}, {"native", "core"},
    {"gauge", "core"}, {"save_state", "core"}, {"loading", "core"}, {"reg_plate", "cockpit"},
    {"flight_card", "cockpit"},
};
const Rule SYS_RULES[] = {   // T154_SYSTEM names (src/sys/**)
    {"elec", "electrics"}, {"hydro", "hydro"}, {"fuel", "fuel"}, {"engine", "engines"}, {"eng_", "engines"},
    {"rud_", "engines"}, {"rt12", "engines"}, {"vibration", "engines"}, {"apu", "apu"}, {"start", "start"},
    {"fire", "fire"}, {"kskv", "aircond"}, {"vent", "aircond"}, {"antiice", "antiice"}, {"lights", "lights"},
    {"spill", "lights"}, {"absu", "absu"}, {"control", "controls"}, {"flaps", "controls"}, {"flight_controls", "controls"},
    {"trimmers", "controls"}, {"flap_aero", "controls"}, {"landing_gear", "gear"}, {"nosewheel", "gear"},
    {"brake", "brakes"}, {"msrp", "msrp"}, {"main_panel", "instruments"}, {"sc_airdata", "instruments"},
    {"uns", "uns1"}, {"navdb", "uns1"}, {"nvu", "nvu"}, {"radio", "radios"}, {"gns430", "radios"},
    {"gtn750", "radios"}, {"kav485", "radar"}, {"radar", "radar"}, {"wxr", "radar"}, {"tcas", "tcas"},
    {"taws", "taws"}, {"efb", "efb"}, {"snd", "sounds"}, {"sounds", "sounds"}, {"clicks", "cockpit"},
    {"switch_anim", "cockpit"}, {"ext_anim", "cockpit"}, {"rain_mask", "cockpit"}, {"cockpit_look", "cockpit"},
    {"obs_drums", "cockpit"}, {"flight_card", "cockpit"}, {"loading_screen", "cockpit"}, {"xt_", "xtlua"},
};

bool starts_ci(const char *s, const char *p) {
  for (; *p; s++, p++) if (tolower((unsigned char)*s) != *p) return false;
  return true;
}
int rule_cat(const Rule *r, size_t n, const char *s) {
  if (!s) return -1;
  while (*s == ' ' || *s == '[') s++;
  for (size_t i = 0; i < n; i++) if (starts_ci(s, r[i].pre)) return log_cat_find(r[i].cat);
  return -1;
}
bool has(const char *s, const char *t) { return strstr(s, t) != nullptr; }

thread_local const char *tl_ctx = nullptr;

struct Pending { int lv, cat; uint32_t ms; std::string tag, text; };
std::mutex g_qm;                    // queue: systems / any thread push, writer swaps
std::vector<Pending> g_q, g_q2;
std::condition_variable g_qcv;
std::atomic<bool> g_started{false}, g_quit{false};
std::mutex g_fm;                    // file + console (writer / flush / crash)
FILE *g_file = nullptr;
bool g_console = false;
std::thread g_writer;
LogStore g_store;
std::atomic<uint64_t> g_drop{0};

void out_one(const Pending &p) {   // under g_fm
  char ts[16];
  snprintf(ts, sizeof ts, "%02u:%02u:%02u.%03u", p.ms / 3600000u, p.ms / 60000u % 60u, p.ms / 1000u % 60u, p.ms % 1000u);
  const char *cat = p.cat >= 0 && p.cat < NCAT ? CATS[p.cat].id : "?";
  if (g_file) fprintf(g_file, "%s %-5s %-11s [%s] %s\n", ts, LV[p.lv], cat, p.tag.c_str(), p.text.c_str());
  if (g_console) {
    HANDLE con = GetStdHandle(STD_OUTPUT_HANDLE);
    WORD col = p.lv == LV_ERROR ? (FOREGROUND_RED | FOREGROUND_INTENSITY) : p.lv == LV_WARN ? (FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_INTENSITY)
             : p.lv >= LV_DEBUG ? (FOREGROUND_BLUE | FOREGROUND_GREEN) : (FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE);
    if (col != (FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE)) SetConsoleTextAttribute(con, col);
    printf("%s %-5s %-11s [%s] %s\n", ts, LV[p.lv], cat, p.tag.c_str(), p.text.c_str());
    if (col != (FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE)) SetConsoleTextAttribute(con, FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE);
  }
}
void drain(std::vector<Pending> &v) {   // writer side: file/console, then the store
  if (v.empty()) return;
  {
    std::lock_guard<std::mutex> l(g_fm);
    for (const Pending &p : v) out_one(p);
    if (g_file) fflush(g_file);
    if (g_console) fflush(stdout);
  }
  std::lock_guard<std::mutex> l(g_store.m);
  for (Pending &p : v) {
    LogEntry e;
    e.seq = g_store.next++;
    e.ms = p.ms; e.lv = (uint8_t)p.lv; e.cat = (uint8_t)p.cat;
    e.tag = std::move(p.tag); e.text = std::move(p.text);
    if (p.cat >= 0 && p.cat < 64) g_store.count[p.cat][p.lv]++;
    g_store.e.push_back(std::move(e));
  }
  while (g_store.e.size() > LOG_KEEP) { g_store.e.pop_front(); g_store.first++; }
  g_store.gen++;
  v.clear();
}
void writer_main() {
  for (;;) {
    {
      std::unique_lock<std::mutex> l(g_qm);
      g_qcv.wait_for(l, std::chrono::milliseconds(100), [] { return g_quit.load() || !g_q.empty(); });
      g_q2.swap(g_q);
    }
    drain(g_q2);
    if (g_quit) return;
  }
}
}  // namespace

const char *lv_name(int lv) { return lv > 0 && lv < LV_N ? LV[lv] : "?"; }
int log_ncat() { return NCAT; }
const LogCat &log_cat(int i) { return CATS[i < 0 || i >= NCAT ? NCAT - 1 : i]; }
int log_ngroup() { return (int)(sizeof GROUPS / sizeof GROUPS[0]); }
const char *log_group(int g) { return g >= 0 && g < log_ngroup() ? GROUPS[g] : "?"; }
int log_cat_find(const char *id) {
  if (!id) return -1;
  for (int i = 0; i < NCAT; i++) if (!_stricmp(CATS[i].id, id) || !_stricmp(CATS[i].label, id)) return i;
  return -1;
}
int log_cat_other() { static int c = log_cat_find("core"); return c; }
LogStore &log_store() { return g_store; }
void log_set_context(const char *s) { tl_ctx = s; }
const char *log_context() { return tl_ctx; }
void log_set_status(const char *s) { std::lock_guard<std::mutex> l(g_store.m); g_store.status = s ? s : ""; g_store.gen++; }
void log_store_clear() {
  std::lock_guard<std::mutex> l(g_store.m);
  g_store.first = g_store.next;
  g_store.e.clear();
  memset(g_store.count, 0, sizeof g_store.count);
  g_store.gen++;
}

void log_classify(const char *tag, const char *msg, int *lv, int *cat) {
  const char *m = msg ? msg : "";
  int l = LV_INFO;
  if (has(m, "ERROR") || has(m, "error") || has(m, "CRASH") || has(m, "FAILED")) l = LV_ERROR;
  else if (has(m, "fail") || has(m, "MISSING") || has(m, "missing") || has(m, "lost") || has(m, "WARN") ||
           has(m, "warning") || has(m, "rejected") || has(m, "timeout")) l = LV_WARN;
  int c = -1;
  const char *t = tag ? tag : "";
  if (!_stricmp(t, "SC") || !_stricmp(t, "simconnect")) c = log_cat_find("simconnect");
  else if (!_stricmp(t, "view")) c = log_cat_find("view");
  else if (!_stricmp(t, "mock")) c = log_cat_find("mock");
  else if (!_stricmp(t, "host") || !_stricmp(t, "trail") || !_stricmp(t, "stderr") || !_stricmp(t, "files")) c = log_cat_find("host");
  else {   // module lines (T154N) and others: text prefix, then the running system, then core
    c = rule_cat(MSG_RULES, sizeof MSG_RULES / sizeof MSG_RULES[0], m);
    if (c < 0) c = rule_cat(SYS_RULES, sizeof SYS_RULES / sizeof SYS_RULES[0], tl_ctx);
    if (c < 0) c = log_cat_find(t);
  }
  if (c < 0) c = log_cat_other();
  if (lv) *lv = l;
  if (cat) *cat = c;
}

void log_push(int lv, int cat, const char *tag, const char *msg) {
  if (lv < LV_ERROR || lv >= LV_N) lv = LV_INFO;
  if (cat < 0 || cat >= NCAT) cat = log_cat_other();
  SYSTEMTIME t;
  GetLocalTime(&t);
  Pending p;
  p.lv = lv; p.cat = cat;
  p.ms = ((t.wHour * 60u + t.wMinute) * 60u + t.wSecond) * 1000u + t.wMilliseconds;
  p.tag = tag ? tag : "";
  p.text = msg ? msg : "";
  if (!g_started) {   // before log_start (very early lines): write through
    std::vector<Pending> v;
    v.push_back(std::move(p));
    drain(v);
    return;
  }
  bool wake;
  {
    std::lock_guard<std::mutex> l(g_qm);
    if (g_q.size() > 200000) { g_drop++; return; }   // runaway logging: never grow without bound
    g_q.push_back(std::move(p));
    wake = lv <= LV_WARN;
  }
  if (wake) g_qcv.notify_one();
}

void log_start(FILE *f, bool console) {
  { std::lock_guard<std::mutex> l(g_fm); g_file = f; g_console = console; }
  if (g_started.exchange(true)) return;
  g_writer = std::thread(writer_main);
  SetThreadPriority(g_writer.native_handle(), THREAD_PRIORITY_BELOW_NORMAL);
}
void log_set_console(bool on) { std::lock_guard<std::mutex> l(g_fm); g_console = on; }
void log_flush() {
  std::vector<Pending> v;
  { std::lock_guard<std::mutex> l(g_qm); v.swap(g_q); }
  drain(v);
}
void log_crash_flush() {   // the writer may be mid-drain or the crashing thread may hold a lock: try, never block long
  for (int i = 0; i < 50; i++) {
    std::unique_lock<std::mutex> q(g_qm, std::try_to_lock);
    if (!q.owns_lock()) { Sleep(2); continue; }
    std::vector<Pending> v;
    v.swap(g_q);
    q.unlock();
    std::unique_lock<std::mutex> f(g_fm, std::try_to_lock);
    for (int k = 0; k < 50 && !f.owns_lock(); k++) { Sleep(2); f.try_lock(); }
    if (!f.owns_lock()) return;
    for (const Pending &p : v) out_one(p);
    if (g_file) fflush(g_file);
    return;
  }
}
FILE *log_detach_file() {
  log_flush();
  std::lock_guard<std::mutex> l(g_fm);
  FILE *f = g_file;
  g_file = nullptr;
  return f;
}

}  // namespace bridge
}  // namespace t154
