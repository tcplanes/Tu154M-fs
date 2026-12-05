// TEST stream - desktop twin world store (split from msfs_mock.cpp for the bridge, BR-TEST): L:vars, A:/E: vars,
// scenario steps, recorded module events / log. No SDK symbols, so it links both into t154n (behind msfs_mock.cpp, the
// SDK functions) and into Tu154M_Systems.exe offline (behind test/bridge/mock_link.cpp, the SimLink mock).
#include "mock.h"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <unordered_map>

namespace desk {

long g_frame = 0;
World *g_world = nullptr;
static bool g_echo = false;
void set_log_echo(bool on) { g_echo = on; }

// ---- L:vars -----------------------------------------------------------------------------------------------------
struct LV { std::string name; double v; long modWrites; };
static std::vector<LV> &L() { static std::vector<LV> v; return v; }
static std::unordered_map<std::string, int> &Lidx() { static std::unordered_map<std::string, int> m; return m; }
int lv_find(const std::string &n) { auto it = Lidx().find(n); return it == Lidx().end() ? -1 : it->second; }
int lv_get_or_create(const std::string &n) {
  int i = lv_find(n);
  if (i >= 0) return i;
  L().push_back({n, 0, 0});
  i = (int)L().size() - 1;
  Lidx().emplace(n, i);
  return i;
}
int lv_count() { return (int)L().size(); }
const std::string &lv_name(int id) { return L()[id].name; }
double lv_val(int id) { return (id >= 0 && id < lv_count()) ? L()[id].v : 0; }
long lv_mod_writes(int id) { return (id >= 0 && id < lv_count()) ? L()[id].modWrites : 0; }
void lv_cockpit_set(const std::string &n, double v) { L()[lv_get_or_create(n)].v = v; }
double lv_get(const std::string &n) { int i = lv_find(n); return i < 0 ? 0 : L()[i].v; }
void lv_mod_set(int id, double v) { if (id >= 0 && id < lv_count()) { L()[id].v = v; L()[id].modWrites++; } }

// ---- units ------------------------------------------------------------------------------------------------------
static std::vector<std::string> &U() { static std::vector<std::string> v{"number"}; return v; }
int unit_of(const char *n) {
  std::string s = n ? n : "number";
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)tolower(c); });
  for (size_t i = 0; i < U().size(); i++) if (U()[i] == s) return (int)i;
  U().push_back(s);
  return (int)U().size() - 1;
}
const std::string &unit_name(int id) { static std::string none; return (id >= 0 && id < (int)U().size()) ? U()[id] : none; }

// ---- A:vars -----------------------------------------------------------------------------------------------------
std::string upper(std::string s) { std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)toupper(c); }); return s; }
std::string trim(const std::string &s) {
  size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
  return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}
static std::unordered_map<std::string, double> &AV() { static std::unordered_map<std::string, double> m; return m; }
static std::vector<std::string> &Anames() { static std::vector<std::string> v; return v; }
std::vector<std::string> &avar_names_used() { return Anames(); }
void av_put(const std::string &key, double v) { AV()[upper(trim(key))] = v; }
double av_value(const std::string &name, int index, const std::string &unit) {
  std::string n = upper(trim(name));
  // "NAME:3" in the name itself (calculator code)
  size_t c = n.rfind(':');
  if (index == 0 && c != std::string::npos && c + 1 < n.size() && isdigit((unsigned char)n[c + 1])) { index = atoi(n.c_str() + c + 1); n.resize(c); }
  if (g_world) return n.rfind("E:", 0) == 0 ? g_world->getE(n.substr(2), unit) : g_world->getA(n, unit, index);
  std::string k = index ? n + ":" + std::to_string(index) : n;
  auto &m = AV();
  auto it = m.find(k + "|" + upper(unit));
  if (it != m.end()) return it->second;
  it = m.find(k);
  if (it != m.end()) return it->second;
  it = m.find(n);
  if (it != m.end()) return it->second;
  return 0;
}
int avar_id_of(const char *name) {
  std::string n = upper(trim(name ? name : ""));
  auto &v = Anames();
  for (size_t i = 0; i < v.size(); i++) if (v[i] == n) return (int)i;
  v.push_back(n);
  return (int)v.size() - 1;
}

// scenario: "<t>; <NAME[:idx]>[|unit]; <value>" per line, '#' comments
struct Step { double t; std::string key; double v; bool done; };
static std::vector<Step> &Steps() { static std::vector<Step> v; return v; }
bool scen_load(const std::string &path, std::string &err) {
  std::ifstream f(path);
  if (!f) { err = "cannot open " + path; return false; }
  std::string line;
  int ln = 0;
  while (std::getline(f, line)) {
    ln++;
    line = trim(line);
    if (line.empty() || line[0] == '#') continue;
    size_t a = line.find(';'), b = line.rfind(';');
    if (a == std::string::npos || a == b) { err = path + ":" + std::to_string(ln) + ": expected <t>; <name>; <value>"; return false; }
    Steps().push_back({atof(line.substr(0, a).c_str()), trim(line.substr(a + 1, b - a - 1)), atof(line.substr(b + 1).c_str()), false});
  }
  std::stable_sort(Steps().begin(), Steps().end(), [](const Step &x, const Step &y) { return x.t < y.t; });
  return true;
}
void scen_apply(double t) {
  for (auto &s : Steps()) {
    if (s.t > t) break;
    if (!s.done) { s.done = true; av_put(s.key, s.v); }
  }
}
void av_defaults() {
  av_put("CAMERA STATE", 2);
  av_put("SIM ON GROUND", 1);
  av_put("SIMULATION RATE", 1);
}

// ---- events / log -------------------------------------------------------------------------------------------------
std::vector<Ev> &events() { static std::vector<Ev> v; return v; }
std::vector<std::string> &log_lines() { static std::vector<std::string> v; return v; }

// module -> sim events as "<core frame> TAB <kind> TAB <name> TAB <value>" lines (core frame = gauge frame - frame_offset), the format the
// bridge gate compares (desk clicks_events.tsv vs exe bridge_events.tsv)
bool events_dump(const std::string &file, long frame_offset) {
  FILE *f = fopen(file.c_str(), "wb");
  if (!f) return false;
  fprintf(f, "# core_frame\tkind\tname\tvalue  (module -> sim: A var set, K key event, H event, B input event)\n");
  char v[40];
  for (auto &e : events()) { snprintf(v, sizeof v, "%.17g", e.v); fprintf(f, "%ld\t%c\t%s\t%s\n", e.frame - frame_offset, e.kind, e.name.c_str(), v); }
  fclose(f);
  return true;
}

}  // namespace desk
