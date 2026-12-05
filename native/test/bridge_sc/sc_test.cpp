// BR-SC offline test: sc_api.cpp / sc_keys.cpp / sc_tcas.cpp / files_net.cpp against a trivial in-memory SimLink
// (no MSFS). Build + run: native\bridge\test\build_sc_test.cmd
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <windows.h>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <thread>
#include <vector>
#include "../../bridge/simlink.h"
#include "../../bridge/sc_bridge.h"
#include "../../bridge/sc_confirm.h"

#pragma comment(lib, "ws2_32.lib")

// ---- SDK calls (sc_test_sdk.cpp includes the real MSFS headers) ----
namespace sdk {
int unit(const char *n); int avar(const char *n); double aget(int id, int u, int i); void aset(int id, int u, int i, double v);
double av_legacy(const char *n, const char *u, int i);
int evar(const char *n); double eget(int id, int u);
int lreg(const char *n); int lfind(const char *n); double lget(int id); void lset(int id, double v);
int named_reg(const char *n); double named_get(int id);
bool calc(const char *code, double *r, std::string *s);
void key_by_id_select1(); unsigned key_throttle_set();
typedef void (*KH)(unsigned ev, unsigned d0, void *ud); void key_handler(KH f, void *ud);
typedef void (*NetCb)(long long id, int err, void *ud); long long http_get(const char *url, NetCb cb, void *ud);
std::string http_data(long long id); std::string http_header(long long id, const char *section);
}

using namespace t154::bridge;

// ---- core / avx stubs (what the bridge calls into the module) --------------------------------------------------------
namespace t154 {
double g_thr[4] = {-1, -1, -1, -1};
int g_gear = 0, g_tcas_n = -1;
void hw_throttle(int eng, double v) { g_thr[eng + 1] = v; }
void hw_throttle_step(int, double) {}
void hw_gear(int r) { g_gear = r; }
struct Traffic { double lat, lon, alt_m, vs_fpm; };
void tcas_traffic(const Traffic *, int n) { g_tcas_n = n; }
namespace plat { void io_init(); void io_poll(); }
namespace avx {
typedef void (*HttpDone)(bool ok, const char *body, unsigned len, const char *err, void *ud);
typedef bool (*HttpFn)(const char *url, const char *post, HttpDone done, void *ud);
HttpFn g_http = nullptr;
void set_http(HttpFn f) { g_http = f; }
}  // namespace avx
typedef void (*FileDone)(const char *rel, const char *data, size_t len, void *ud);
void read_file(const char *rel, FileDone done, void *ud);
}  // namespace t154
namespace t154 { namespace bridge {
int tcas_step(double now);
SimLink *g_host = nullptr;
void host_log(const char *tag, const char *msg) { printf("[%s] %s\n", tag, msg); }
void host_logf(const char *tag, const char *fmt, ...) { char b[1024]; va_list ap; va_start(ap, fmt); vsnprintf(b, sizeof b, fmt, ap); va_end(ap); host_log(tag, b); }
void host_crumb(const char *) {}
SimLink *link() { return g_host; }   // host_main.cpp: the exe's SimLink (sc_api follows it)
} }

// ---- in-memory SimLink -------------------------------------------------------------------------------------------
struct MemLink : SimLink {
  bool up = false;
  SysState st;
  struct S { VarDef d; double v; };
  std::vector<S> slots;
  std::map<std::string, int> idx;
  std::vector<std::pair<std::string, double>> sets, sent;   // queued / flushed
  struct K { std::string n; int32_t p[5]; };
  std::vector<K> keys;
  std::vector<std::pair<std::string, double>> inputs;
  std::vector<std::string> watched;
  std::vector<KeyNote> nts, pending;
  std::vector<Traffic> tr;
  static std::string key(const VarDef &d) { return std::to_string((int)d.kind) + d.name + "|" + d.unit + "|" + std::to_string(d.index); }
  bool open(const char *) override { up = true; return true; }
  void close() override { up = false; slots.clear(); idx.clear(); }
  bool connected() const override { return up; }
  bool quit_requested() const override { return false; }
  bool pump(double *t) override { nts.swap(pending); pending.clear(); if (t) *t = 0; return true; }
  const SysState &state() const override { return st; }
  int subscribe(const VarDef &d) override {
    auto it = idx.find(key(d));
    if (it != idx.end()) return it->second;
    slots.push_back({d, 0});
    idx[key(d)] = (int)slots.size() - 1;
    return (int)slots.size() - 1;
  }
  double value(int s) const override { return s >= 0 && s < (int)slots.size() ? slots[s].v : 0; }
  void set(const VarDef &d, double v) override { subscribe(d); sets.push_back({key(d), v}); }
  void key_event(const char *n, const int32_t p[5]) override { K k; k.n = n; memcpy(k.p, p, sizeof k.p); keys.push_back(k); }
  void input_event(const char *n, double v) override { inputs.push_back({n, v}); }
  void watch_keys(const std::vector<std::string> &n) override { watched = n; }
  uint32_t key_id(const char *n) override { for (size_t i = 0; i < watched.size(); i++) if (watched[i] == n) return 500 + (uint32_t)i; return 0; }
  const std::vector<KeyNote> &notes() const override { return nts; }
  const std::vector<Traffic> &traffic(double) override { return tr; }
  void flush() override { for (auto &s : sets) { sent.push_back(s); auto it = idx.find(s.first); if (it != idx.end()) slots[it->second].v = s.second; } sets.clear(); }
  // sim side
  void sim_set(VarKind k, const std::string &n, const std::string &u, int i, double v) { slots[subscribe(VarDef{k, n, u, i})].v = v; }
  void press(const char *name, int32_t d0) { KeyNote n{key_id(name), {d0, 0, 0, 0, 0}}; pending.push_back(n); }
};

static int g_fail = 0, g_pass = 0;
#define CHECK(c, msg) do { if (c) g_pass++; else { g_fail++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, msg); } } while (0)
static bool near_(double a, double b) { return a - b < 1e-9 && b - a < 1e-9; }

static void frame(MemLink &l) { double t; l.pump(&t); api_frame(); }

// one-shot HTTP server on 127.0.0.1
static int serve_once(const char *reply, std::thread &th) {
  WSADATA w; WSAStartup(MAKEWORD(2, 2), &w);
  SOCKET s = socket(AF_INET, SOCK_STREAM, 0);
  sockaddr_in a{}; a.sin_family = AF_INET; a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); a.sin_port = 0;
  bind(s, (sockaddr *)&a, sizeof a); listen(s, 1);
  int len = sizeof a; getsockname(s, (sockaddr *)&a, &len);
  std::string rep = reply;
  th = std::thread([s, rep] {
    SOCKET c = accept(s, nullptr, nullptr);
    char buf[4096]; recv(c, buf, sizeof buf, 0);
    send(c, rep.data(), (int)rep.size(), 0);
    shutdown(c, SD_SEND); closesocket(c); closesocket(s);
  });
  return ntohs(a.sin_port);
}
static std::string g_net_body; static int g_net_err = 99, g_net_calls = 0; static std::string g_net_hdr;
static void net_cb(long long id, int err, void *) { g_net_calls++; g_net_err = err; g_net_body = sdk::http_data(id); g_net_hdr = sdk::http_header(id, "x-test"); }
static std::string g_file; static int g_file_calls = 0; static bool g_file_null = false;
static void file_cb(const char *, const char *data, size_t len, void *) { g_file_calls++; g_file_null = !data; g_file = data ? std::string(data, len) : ""; }
static unsigned g_kev = 0, g_kd0 = 0;
static void kh(unsigned ev, unsigned d0, void *) { g_kev = ev; g_kd0 = d0; }

// ---- write confirmation (sc_confirm.h = sc_link.cpp): sim applies sets 2 frames late, snapshots stale meanwhile ----
struct DelaySim {            // one var; pending sets land 2 frames after they were sent
  double val = 0; struct P { int due; double v; }; std::vector<P> q; int f = 0;
  void send(double v) { q.push_back({f + 2, v}); }
  double step() { f++; for (size_t i = 0; i < q.size();) { if (q[i].due <= f) { val = q[i].v; q.erase(q.begin() + i); } else i++; } return val; }
};
static void test_confirm() {
  using t154::bridge::Confirm;
  // 1. own write never bounces: core adopt loop (x != last -> adopt) sees no change
  { DelaySim sim; Confirm c; double t = 0; c.take(sim.step()); double last = c.v; int adopts = 0;
    if (c.write(1, t)) sim.send(1); last = 1;
    for (int i = 0; i < 10; i++) { t += 0.016; c.take(sim.step()); c.timeout(t); if (!near_(c.v, last)) { adopts++; last = c.v; } }
    CHECK(adopts == 0 && near_(c.v, 1) && !c.pend, "confirm: delayed own write no bounce, confirmed"); }
  // 2. two writes in flight (1 then 2): the late echo of 1 is stale
  { DelaySim sim; Confirm c; double t = 0; c.take(sim.step()); int adopts = 0; double last = 0;
    c.write(1, t); sim.send(1); c.take(sim.step()); c.write(2, t); sim.send(2); last = 2;
    for (int i = 0; i < 10; i++) { t += 0.016; c.take(sim.step()); c.timeout(t); if (!near_(c.v, last)) { adopts++; last = c.v; } }
    CHECK(adopts == 0 && near_(c.v, 2), "confirm: older write echo ignored"); }
  // 3. genuine sim-side change while pending wins
  { DelaySim sim; Confirm c; double t = 0; c.take(sim.step()); c.write(1, t); sim.send(1);
    sim.val = 5; sim.q.clear(); Confirm::Take k = c.take(sim.step());
    CHECK(k == Confirm::GENUINE && near_(c.v, 5) && !c.pend, "confirm: click during pending write wins"); }
  // 4. lost write: 0.5 s timeout releases to the sim value
  { DelaySim sim; Confirm c; double t = 0; c.take(sim.step()); c.write(1, t); /* never sent */
    for (int i = 0; i < 20; i++) { t += 0.016; c.take(sim.step()); c.timeout(t); }
    CHECK(near_(c.v, 1) && c.pend, "confirm: holds 0.32 s");
    for (int i = 0; i < 20; i++) { t += 0.016; c.take(sim.step()); c.timeout(t); }
    CHECK(near_(c.v, 0) && !c.pend, "confirm: lost write released after 0.5 s"); }
  // 5. plain sim changes, no write: adopted, counted genuine
  { Confirm c; c.take(0); CHECK(c.take(0) == Confirm::PLAIN && c.take(3) == Confirm::GENUINE && near_(c.v, 3), "confirm: sim change"); }
  // 6. writing what the sim has = no pending
  { Confirm c; c.take(4); CHECK(!c.write(4, 0) && !c.pend, "confirm: no-op write"); }
}

int main() {
  test_confirm();
  // temp package + work dir before files_net_init
  char tmp[MAX_PATH]; GetTempPathA(MAX_PATH, tmp);
  std::string root = std::string(tmp) + "t154_sc_test";
  CreateDirectoryA(root.c_str(), nullptr);
  CreateDirectoryA((root + "\\xp").c_str(), nullptr);
  FILE *f = fopen((root + "\\xp\\rsbn.dat").c_str(), "wb"); fputs("RSBN-OK", f); fclose(f);
  SetEnvironmentVariableA("T154_PKG_SASL", root.c_str());
  files_net_init();
  CHECK(t154::avx::g_http != nullptr, "AVX-8 http provider registered");
  CHECK(getenv("T154_WORK_DIR") && std::string(getenv("T154_WORK_DIR")) == work_dir(), "T154_WORK_DIR exported");

  MemLink l;
  l.open("t");
  t154::bridge::g_host = &l;   // the API follows the host link (no api_attach)

  // ---- L: vars ----
  int lv = sdk::lreg("T154C_BAT1");
  CHECK(lv >= 0 && sdk::lfind("T154C_BAT1") == lv && sdk::lfind("NOPE") < 0, "L var ids");
  CHECK(l.slots.size() == 1 && l.slots[0].d.kind == VarKind::L && l.slots[0].d.name == "T154C_BAT1", "L var subscribed at register");
  l.sim_set(VarKind::L, "T154C_BAT1", "number", 0, 1);
  double v = 0; v = sdk::lget(lv); CHECK(near_(v, 1), "L read from sim");
  sdk::lset(lv, 7);
  v = sdk::lget(lv); CHECK(near_(v, 7), "L read-after-write before flush");
  l.flush(); frame(l);
  v = sdk::lget(lv); CHECK(near_(v, 7), "L echoed");
  l.sim_set(VarKind::L, "T154C_BAT1", "number", 0, 3);   // cockpit click after the echo
  frame(l);
  v = sdk::lget(lv); CHECK(near_(v, 3), "L cockpit write visible after echo release");
  // write that the sim never echoes -> released after the hold
  sdk::lset(lv, 9); l.sets.clear(); l.slots[0].v = 3;
  frame(l); v = sdk::lget(lv); CHECK(near_(v, 9), "L hold frame 1");
  frame(l); frame(l); frame(l); v = sdk::lget(lv); CHECK(near_(v, 3), "L hold expired -> sim value");

  // ---- A: / E: vars ----
  int u_kts = sdk::unit("Knots"), u_pct = sdk::unit("percent");
  CHECK(u_kts == sdk::unit("knots"), "units case-insensitive");
  int a = sdk::avar("GENERAL ENG N1");
  v = sdk::aget(a, u_pct, 0);
  int n_before = (int)l.slots.size();
  l.sim_set(VarKind::A, "GENERAL ENG N1", "percent", 0, 55.5);
  v = sdk::aget(a, u_pct, 0); CHECK(near_(v, 55.5), "A read");
  CHECK((int)l.slots.size() == n_before, "A var subscribed once");
  int a2 = sdk::avar("TURB ENG N1:2");
  l.sim_set(VarKind::A, "TURB ENG N1", "percent", 2, 61);
  v = sdk::aget(a2, u_pct, 0); CHECK(near_(v, 61), "A NAME:idx form");
  sdk::aset(a, u_pct, 0, 70);
  CHECK(!l.sets.empty() && l.sets.back().second == 70, "A write queued");
  int e = sdk::evar("ZULU TIME");
  l.sim_set(VarKind::E, "ZULU TIME", "seconds", 0, 3600);
  v = sdk::eget(e, sdk::unit("seconds")); CHECK(near_(v, 3600), "E var");
  (void)u_kts;

  CHECK(near_(sdk::av_legacy("GENERAL ENG N1", "Percent", 0), 70), "aircraft_varget = same entry as fsVars");
  CHECK(sdk::named_reg("T154C_BAT1") == lv && near_(sdk::named_get(lv), sdk::lget(lv)), "named variables = L vars");

  // ---- calculator code ----
  l.keys.clear();
  double r = 0; std::string rs;
  sdk::calc("5 (>K:GEAR_DOWN)", &r, &rs);
  CHECK(l.keys.size() == 1 && l.keys[0].n == "GEAR_DOWN" && l.keys[0].p[0] == 5, "K event fast path");
  sdk::calc("1 2 (>K:2:TAXI_LIGHTS_SET)", &r, &rs);
  CHECK(l.keys.size() == 2 && l.keys[1].n == "TAXI_LIGHTS_SET" && l.keys[1].p[0] == 2 && l.keys[1].p[1] == 1, "K:2 top of stack = param 0");
  sdk::calc("(>K:PARKING_BRAKES)", &r, &rs);
  CHECK(l.keys.size() == 3 && l.keys[2].p[0] == 0, "K event without value");
  sdk::calc("3 (>B:FUEL_Pump_1)", &r, &rs);
  CHECK(l.inputs.size() == 1 && l.inputs[0].first == "FUEL_Pump_1" && l.inputs[0].second == 3, "B: -> input event");
  sdk::calc("4 (>L:T154C_BAT1)", &r, &rs);
  v = sdk::lget(lv); CHECK(near_(v, 4), "L write in calculator code = same var as fsVars");
  bool ok = sdk::calc("(L:T154C_BAT1) 2 * (>L:T154C_X) (L:T154C_X)", &r, &rs);
  CHECK(ok && near_(r, 8), "RPN fallback (L read, math, L write, read back)");
  sdk::calc("(A:GENERAL ENG N1, percent) 2 /", &r, &rs);
  CHECK(near_(r, 35), "RPN A read sees the module's own write");
  set_string_var_source([](const char *n, std::string *o) { if (std::string(n) == "LIVERY NAME") { *o = "Aeroflot"; return true; } return false; });
  sdk::calc("(A:LIVERY NAME, string)", &r, &rs);
  CHECK(rs == "Aeroflot", "string SimVar via provider");
  sdk::calc("(A:ATC ID, string)", &r, &rs);
  CHECK(rs.empty(), "unknown string -> empty");
  set_string_var_source(nullptr);
  sdk::key_by_id_select1();
  CHECK(l.keys.back().n == "SELECT_1", "numeric key id -> SimConnect name");

  // ---- hardware keys ----
  t154::plat::io_init();
  sdk::key_handler(kh, nullptr);
  frame(l);
  CHECK(l.watched.empty(), "no key watch while another aircraft is loaded");
  l.st.aircraft_path = "SimObjects\\Airplanes\\tu154m_2024\\aircraft.cfg";
  frame(l);
  CHECK(!l.watched.empty(), "key watch on for the Tu-154M");
  l.press("THROTTLE1_SET", 16383);
  l.press("GEAR_UP", 0);
  l.press("AXIS_THROTTLE_SET", 0);
  frame(l);
  CHECK(near_(t154::g_thr[1], 1.0), "THROTTLE1_SET -> hw_throttle(0, 1)");
  CHECK(t154::g_gear == 1, "GEAR_UP -> hw_gear(1)");
  CHECK(near_(t154::g_thr[0], 0.5), "AXIS_THROTTLE_SET 0 -> 0.5 all");
  CHECK(g_kev != 0, "EX1 handler fed");
  l.st.aircraft_path = "SimObjects\\Airplanes\\Asobo_A320\\aircraft.cfg";
  frame(l);
  CHECK(l.watched.empty(), "watch released when another aircraft loads");
  sdk::key_handler(nullptr, nullptr);

  // ---- TCAS ----
  l.tr.push_back({52.0, 21.0, 1000, 0});
  l.tr.push_back({52.1, 21.1, 2000, 500});
  CHECK(t154::bridge::tcas_step(1000.0) == 2 && t154::g_tcas_n == 2, "traffic -> tcas_traffic");
  CHECK(t154::bridge::tcas_step(1000.5) == -1, "traffic at most once per second");

  // ---- files ----
  t154::read_file("xp/rsbn.dat", file_cb, nullptr);
  CHECK(g_file_calls == 0, "read_file never completes synchronously");
  for (int i = 0; i < 200 && !g_file_calls; i++) { Sleep(5); files_poll(); }
  CHECK(g_file_calls == 1 && g_file == "RSBN-OK", "package file read");
  t154::read_file("/XP/missing.dat", file_cb, nullptr);
  for (int i = 0; i < 200 && g_file_calls < 2; i++) { Sleep(5); files_poll(); }
  CHECK(g_file_calls == 2 && g_file_null, "missing file -> nullptr");
  {
    FILE *w = fopen((work_dir() + "\\sc_test.txt").c_str(), "wb"); fputs("WORK", w); fclose(w);
    t154::read_file("work/sc_test.txt", file_cb, nullptr);
    for (int i = 0; i < 200 && g_file_calls < 3; i++) { Sleep(5); files_poll(); }
    CHECK(g_file_calls == 3 && g_file == "WORK", "work/ file");
    DeleteFileA((work_dir() + "\\sc_test.txt").c_str());
    FILE *w2 = fopen("work/sc_test2.txt", "wb");   // cwd = %LOCALAPPDATA%\Tu154M_Systems -> modules' "work/x" fopen
    CHECK(w2 != nullptr, "cwd work/ fallback writable");
    if (w2) { fclose(w2); DeleteFileA((work_dir() + "\\sc_test2.txt").c_str()); }
  }

  // ---- HTTP ----
  std::thread th;
  int port = serve_once("HTTP/1.1 200 OK\r\nContent-Length: 5\r\nX-Test: yes\r\nConnection: close\r\n\r\nhello", th);
  char url[128]; snprintf(url, sizeof url, "http://127.0.0.1:%d/api?x=1", port);
  long long id = sdk::http_get(url, net_cb, nullptr);
  CHECK(id != 0, "http request started");
  for (int i = 0; i < 400 && !g_net_calls; i++) { Sleep(10); net_poll(); }
  th.join();
  CHECK(g_net_calls == 1 && g_net_err == 0 && g_net_body == "hello" && g_net_hdr == "yes", "http GET 200 body + header");
  CHECK(sdk::http_get("ftp://x", net_cb, nullptr) == 0, "bad url rejected");
  port = serve_once("HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n", th);
  snprintf(url, sizeof url, "http://127.0.0.1:%d/none", port);
  g_net_calls = 0;
  sdk::http_get(url, net_cb, nullptr);
  for (int i = 0; i < 400 && !g_net_calls; i++) { Sleep(10); net_poll(); }
  th.join();
  CHECK(g_net_calls == 1 && g_net_err == 404, "http 404 -> errorCode 404");

  // ---- reconnect: slots re-subscribed on the new link ----
  l.close(); frame(l); l.open("t"); frame(l);
  CHECK(l.slots.size() >= 4, "re-subscribed after reconnect");
  l.sim_set(VarKind::L, "T154C_BAT1", "number", 0, 11);
  frame(l); frame(l); frame(l); frame(l);
  v = sdk::lget(lv); CHECK(near_(v, 11), "L after reconnect");

  files_net_shutdown();
  printf("sc_test: %d passed, %d failed\n", g_pass, g_fail);
  return g_fail ? 1 : 0;
}
