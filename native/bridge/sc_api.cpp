// Tu-154M systems bridge, stream BR-SC: the MSFS wasm API the native module imports, implemented on SimLink
// (BRIDGE.md). Same symbol set as native/test/desk/msfs_mock.cpp (fsVars* A/E/L vars + units, fsEvents* key / H events,
// gauges.h named variables, aircraft_varget, execute_calculator_code, trigger/send_key_event) plus the key-event hooks
// (register_key_event_handler[_EX1], fsEventsRegisterKeyEventHandler) and the fsNetwork* HTTP API (on files_net.cpp).
//
// Variables: every (kind, name, unit, index) the module touches is subscribed once on the SimLink (it batches them into
// data definitions refreshed every sim frame); reads return the last received value. Writes are queued on the link (sent
// in flush()) and stay visible to the module's own reads until the sim echoes them or api_set_write_hold() frames pass
// (the wasm API made a write visible at once; the round trip through SimConnect takes a frame or two).
// Calculator code: constant-only code (numbers + K: / K:n: / B: / L: / A: writes, what the module generates every frame)
// takes a fast path without the RPN cache; everything else runs through test/desk/rpn.cpp (desk twin semantics).
#include <MSFS/MSFS.h>
#include <MSFS/MSFS_Vars.h>
#include <MSFS/MSFS_Events.h>
#include <MSFS/MSFS_Network.h>
#include <MSFS/Legacy/gauges.h>
#include <MSFS/Types/MSFS_EventsEnum.h>
#include "simlink.h"
#include "sc_bridge.h"
#include "../test/desk/rpn.h"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

namespace t154 { void hw_yoke_watch(bool on); }   // absu_servo.cpp
namespace t154 {
namespace bridge {
SimLink *link();   // host_main.cpp (CORE): the SimLink of the running exe (set_link)
namespace {

SimLink *g_link = nullptr;
bool g_explicit = false;   // api_attach() called: no host link() lookup

int g_hold = 3;
StrVarFn g_strsrc = nullptr;

void blog(const char *fmt, const char *a = "", const char *b = "") {
  static int n = 0;
  if (++n > 200) return;   // never flood the log from a per-frame path
  host_logf("SC", fmt, a, b);
}
std::string upper(std::string s) { for (char &c : s) c = (char)toupper((unsigned char)c); return s; }
std::string lower(std::string s) { for (char &c : s) c = (char)tolower((unsigned char)c); return s; }
std::string trim(const std::string &s) {
  size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
  return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

// ---- units ------------------------------------------------------------------------------------------------------
std::vector<std::string> &U() { static std::vector<std::string> v{"number"}; return v; }
std::unordered_map<std::string, int> &Uidx() { static std::unordered_map<std::string, int> m{{"number", 0}}; return m; }
int unit_of(const char *n) {
  std::string s = lower(trim(n && *n ? n : "number"));
  auto it = Uidx().find(s);
  if (it != Uidx().end()) return it->second;
  U().push_back(s);
  Uidx().emplace(s, (int)U().size() - 1);
  return (int)U().size() - 1;
}
const std::string &unit_name(int id) { return (id >= 0 && id < (int)U().size()) ? U()[id] : U()[0]; }

void sync_link();

// ---- variable entries (one per kind / name / unit / index) --------------------------------------------------------
struct Entry {
  VarDef def;
  int slot = -1;        // SimLink slot (-1 = not subscribed on the current link)
  double last = 0;      // last value seen (answers while detached)
  double shadow = 0;    // module write
  int hold = 0;         // frames the shadow still wins
};
std::vector<Entry> &E() { static std::vector<Entry> v; return v; }
std::vector<int> &Held() { static std::vector<int> v; return v; }
std::unordered_map<std::string, int> &Eidx() { static std::unordered_map<std::string, int> m; return m; }

int entry_of(VarKind k, const std::string &name, const std::string &unit, int index) {
  std::string key;
  key.reserve(name.size() + unit.size() + 8);
  key += (char)('0' + (int)k); key += '|'; key += name; key += '|'; key += unit; key += '|'; key += std::to_string(index);
  auto it = Eidx().find(key);
  if (it != Eidx().end()) return it->second;
  Entry e;
  e.def = VarDef{k, name, unit, index};
  E().push_back(e);
  int id = (int)E().size() - 1;
  Eidx().emplace(std::move(key), id);
  return id;
}
inline void ensure_slot(Entry &e) {
  sync_link();
  if (e.slot < 0 && g_link && g_link->connected()) {
    e.slot = g_link->subscribe(e.def);
    if (e.slot < 0) e.slot = -2;   // rejected: never ask again on this link
  }
}
double entry_get(int id) {
  if (id < 0 || id >= (int)E().size()) return 0;
  Entry &e = E()[id];
  if (e.hold > 0) return e.shadow;
  ensure_slot(e);
  if (e.slot >= 0 && g_link) e.last = g_link->value(e.slot);
  return e.last;
}
void entry_set(int id, double v) {
  if (id < 0 || id >= (int)E().size()) return;
  Entry &e = E()[id];
  if (e.hold <= 0) Held().push_back(id);
  e.shadow = v; e.last = v; e.hold = g_hold > 0 ? g_hold : 1;
  ensure_slot(e);   // L: / A: vars read back later need the subscription anyway
  if (g_link && g_link->connected()) g_link->set(e.def, v);
}
void held_frame() {   // once per frame: release shadows the sim has echoed (or that timed out)
  auto &h = Held();
  size_t w = 0;
  for (size_t i = 0; i < h.size(); i++) {
    Entry &e = E()[h[i]];
    if (e.hold <= 0) continue;
    bool echoed = e.slot >= 0 && g_link && g_link->value(e.slot) == e.shadow;
    if (echoed || --e.hold <= 0) { e.hold = 0; continue; }
    h[w++] = h[i];
  }
  h.resize(w);
}

// ---- A: / E: var names ("NAME:idx" in the name itself = index) ------------------------------------------------------
struct AName { VarKind k; std::string name; int index; };
std::vector<AName> &AN() { static std::vector<AName> v; return v; }
std::unordered_map<std::string, int> &ANidx() { static std::unordered_map<std::string, int> m; return m; }
int aname_of(VarKind k, const char *n) {
  std::string s = upper(trim(n ? n : ""));
  if (s.empty()) return -1;
  std::string key = (k == VarKind::E ? "E:" : "A:") + s;
  auto it = ANidx().find(key);
  if (it != ANidx().end()) return it->second;
  int idx = 0;
  size_t c = s.rfind(':');
  if (c != std::string::npos && c + 1 < s.size() && isdigit((unsigned char)s[c + 1])) { idx = atoi(s.c_str() + c + 1); s = trim(s.substr(0, c)); }
  AN().push_back({k, s, idx});
  ANidx().emplace(key, (int)AN().size() - 1);
  return (int)AN().size() - 1;
}
// (A-name id, unit id, index) -> entry
std::unordered_map<uint64_t, int> &AE() { static std::unordered_map<uint64_t, int> m; return m; }
int aentry(int an, int unit, int index) {
  if (an < 0 || an >= (int)AN().size()) return -1;
  uint64_t key = ((uint64_t)(uint32_t)an << 32) | ((uint64_t)(uint16_t)unit << 16) | (uint16_t)index;
  auto it = AE().find(key);
  if (it != AE().end()) return it->second;
  const AName &a = AN()[an];
  int id = entry_of(a.k, a.name, unit_name(unit), index ? index : a.index);
  AE().emplace(key, id);
  return id;
}
// a calculator-code A: var "NAME[:idx]" + unit
int aentry_code(const std::string &n, const std::string &u) {
  std::string s = trim(n);
  VarKind k = VarKind::A;
  if (s.size() > 2 && (s[0] == 'E' || s[0] == 'e') && s[1] == ':') { k = VarKind::E; s = s.substr(2); }
  return aentry(aname_of(k, s.c_str()), unit_of(u.c_str()), 0);
}

// ---- L: vars ------------------------------------------------------------------------------------------------------
struct LName { std::string name; int entry; };
std::vector<LName> &LN() { static std::vector<LName> v; return v; }
std::unordered_map<std::string, int> &LNidx() { static std::unordered_map<std::string, int> m; return m; }
int lvar_find(const char *n) {
  if (!n) return -1;
  auto it = LNidx().find(n);
  return it == LNidx().end() ? -1 : it->second;
}
int lvar_reg(const char *n) {
  if (!n || !*n) return -1;
  int i = lvar_find(n);
  if (i >= 0) return i;
  int e = entry_of(VarKind::L, n, "number", 0);
  LN().push_back({n, e});
  LNidx().emplace(n, (int)LN().size() - 1);
  ensure_slot(E()[e]);
  return (int)LN().size() - 1;
}
double lvar_get(int id) { return (id >= 0 && id < (int)LN().size()) ? entry_get(LN()[id].entry) : 0; }
void lvar_set(int id, double v) { if (id >= 0 && id < (int)LN().size()) entry_set(LN()[id].entry, v); }
int lvar_entry_by_name(const std::string &n) { int i = lvar_reg(n.c_str()); return i < 0 ? -1 : LN()[i].entry; }

// ---- key events -----------------------------------------------------------------------------------------------------
struct KeyName { int id; const char *name; };
const KeyName kKeys[] = {
#include "sc_keynames.inc"
};
std::unordered_map<int, const char *> &KeyById() {
  static std::unordered_map<int, const char *> m;
  if (m.empty()) for (const KeyName &k : kKeys) m.emplace(k.id, k.name);
  return m;
}
std::unordered_map<std::string, int> &KeyByName() {
  static std::unordered_map<std::string, int> m;
  if (m.empty()) for (const KeyName &k : kKeys) m.emplace(k.name, k.id);
  return m;
}
void send_key(const std::string &name, const int32_t p[5]) {
  if (name.empty()) return;
  if (g_link && g_link->connected()) g_link->key_event(name.c_str(), p);
}
void send_key_id(int id, const int32_t p[5]) {
  auto it = KeyById().find(id);
  if (it == KeyById().end()) { char b[24]; snprintf(b, sizeof b, "%d", id); blog("key event id %s has no SimConnect name (dropped)", b); return; }
  send_key(it->second, p);
}

struct H0 { GAUGE_KEY_EVENT_HANDLER f; PVOID ud; };
struct H1 { GAUGE_KEY_EVENT_HANDLER_EX1 f; PVOID ud; };
struct H2 { FsEventsKeyEventHandler f; void *ud; };
std::vector<H0> g_h0; std::vector<H1> g_h1; std::vector<H2> g_h2;
bool any_handler() { return !g_h0.empty() || !g_h1.empty() || !g_h2.empty(); }

// watched keys: KeyNote event_id -> KEY_* id
std::unordered_map<uint32_t, int> g_note2key;
bool g_watching = false;
bool ours(const SysState &s) {
  std::string p = lower(s.aircraft_path);
  return p.find("tu154m_2024") != std::string::npos || p.find("tu154m-fs") != std::string::npos || p.find("tu154m-2024") != std::string::npos;
}
void update_watch() {
  if (!g_link || !g_link->connected()) { if (g_watching) t154::hw_yoke_watch(false); g_watching = false; return; }
  bool want = any_handler() && ours(g_link->state());
  if (want == g_watching) return;
  g_watching = want;
  g_note2key.clear();
  if (!want) { g_link->watch_keys({}); t154::hw_yoke_watch(false); return; }   // never mask another aircraft's throttle
  int n = 0;
  const char *const *names = hw_key_names(&n);
  std::vector<std::string> v(names, names + n);
  g_link->watch_keys(v);
  t154::hw_yoke_watch(true);   // ABSU servo (absu_servo.cpp): the exe now owns the MSFS stick axes
  for (const std::string &s : v) {
    uint32_t nid = g_link->key_id(s.c_str());
    auto it = KeyByName().find(s);
    if (nid && it != KeyByName().end()) g_note2key[nid] = it->second;
  }
}
void dispatch_keys() {
  if (!g_link || !g_watching) return;
  for (const KeyNote &n : g_link->notes()) {
    auto it = g_note2key.find(n.event_id);
    if (it == g_note2key.end()) continue;
    ID32 id = (ID32)it->second;
    for (size_t i = 0; i < g_h0.size(); i++) g_h0[i].f(id, (UINT32)n.data[0], g_h0[i].ud);
    for (size_t i = 0; i < g_h1.size(); i++)
      g_h1[i].f(id, (UINT32)n.data[0], (UINT32)n.data[1], (UINT32)n.data[2], (UINT32)n.data[3], (UINT32)n.data[4], g_h1[i].ud);
    if (!g_h2.empty()) {
      FsVarParamVariant pv[5];
      for (int k = 0; k < 5; k++) { memset(&pv[k], 0, sizeof pv[k]); pv[k].type = FsVarParamTypeInteger; pv[k].intValue = (unsigned)n.data[k]; }
      FsVarParamArray pa; pa.size = 5; pa.array = pv;
      for (size_t i = 0; i < g_h2.size(); i++) g_h2[i].f((FsEventId)id, &pa, g_h2[i].ud);
    }
  }
}

// ---- calculator code ------------------------------------------------------------------------------------------------
// fast path: numbers and constant writes only. Returns false (nothing done) when the code has anything else.
struct FTok { int kind; double v; std::string a, b; int n; };   // 0 num, 1 K, 2 B, 3 L write, 4 A write
bool fast_parse(const char *code, std::vector<FTok> &out) {
  const char *p = code;
  while (*p) {
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    if (!*p) break;
    if (*p == '(') {
      const char *e = strchr(p, ')');
      if (!e || p[1] != '>' || !p[2] || p[3] != ':') return false;
      std::string body(p + 4, e);
      char cls = p[2];
      FTok t{0, 0, "", "", 1};
      if (cls == 'K') {
        t.kind = 1;
        if (body.size() > 2 && isdigit((unsigned char)body[0]) && body[1] == ':') { t.n = body[0] - '0'; body = body.substr(2); }
        t.a = trim(body);
      } else if (cls == 'B') { t.kind = 2; t.a = trim(body); }
      else if (cls == 'L' || cls == 'A') {
        t.kind = cls == 'L' ? 3 : 4;
        size_t c = body.find(',');
        t.a = trim(body.substr(0, c));
        t.b = c == std::string::npos ? "" : trim(body.substr(c + 1));
      } else return false;
      if (t.a.empty() || t.n < 1 || t.n > 5) return false;
      out.push_back(t);
      p = e + 1;
      continue;
    }
    char *e = nullptr;
    double v = strtod(p, &e);
    if (e == p || (*e && *e != ' ' && *e != '\t' && *e != '\r' && *e != '\n')) return false;
    out.push_back({0, v, "", "", 0});
    p = e;
  }
  return true;
}
bool fast_exec(const char *code, double *result) {
  std::vector<FTok> toks;
  if (!fast_parse(code, toks)) return false;
  std::vector<double> st;
  auto pop = [&]() { if (st.empty()) return 0.0; double v = st.back(); st.pop_back(); return v; };
  for (const FTok &t : toks) {
    switch (t.kind) {
      case 0: st.push_back(t.v); break;
      case 1: {   // (>K:n:NAME): top of stack = parameter 0 (Asobo: "value index (>K:2:LIGHT_POTENTIOMETER_SET)")
        int32_t p[5] = {0, 0, 0, 0, 0};
        for (int k = 0; k < t.n; k++) p[k] = (int32_t)(int64_t)pop();
        send_key(upper(t.a), p);
        break;
      }
      case 2: { double v = pop(); if (g_link && g_link->connected()) g_link->input_event(t.a.c_str(), v); break; }
      case 3: { double v = pop(); entry_set(lvar_entry_by_name(t.a), v); break; }
      case 4: { double v = pop(); entry_set(aentry_code(t.a, t.b), v); break; }
    }
  }
  if (result) *result = st.empty() ? 0 : st.back();
  return true;
}
// "(A:NAME, string)" alone -> string SimVar
bool string_code(const char *code, std::string *out) {
  std::string c = trim(code);
  if (c.size() < 6 || c.compare(0, 3, "(A:") != 0 || c.back() != ')') return false;
  std::string body = c.substr(3, c.size() - 4);
  size_t k = body.find(',');
  if (k == std::string::npos || lower(trim(body.substr(k + 1))) != "string") return false;
  out->clear();
  if (g_strsrc) g_strsrc(upper(trim(body.substr(0, k))).c_str(), out);
  return true;
}

struct BridgeEnv : desk::RpnEnv {
  double getL(const std::string &n) override { return entry_get(lvar_entry_by_name(n)); }
  void setL(const std::string &n, double v) override { entry_set(lvar_entry_by_name(n), v); }
  double getA(const std::string &n, const std::string &u) override { return entry_get(aentry_code(n, u)); }
  void setA(const std::string &n, const std::string &u, double v) override { entry_set(aentry_code(n, u), v); }
  void key(const std::string &n, double v, bool) override {
    std::string nm = trim(n);
    if (nm.size() > 2 && isdigit((unsigned char)nm[0]) && nm[1] == ':') {
      blog("calculator code: (>K:%s) with several parameters outside the fast path - only parameter 0 is sent", nm.c_str());
      nm = nm.substr(2);
    }
    int32_t p[5] = {(int32_t)(int64_t)v, 0, 0, 0, 0};
    send_key(upper(nm), p);
  }
};

// ---- HTTP (fsNetwork*) -------------------------------------------------------------------------------------------------
struct NetReq { HttpRequestCallback cb; void *ud; int state; HttpResult res; bool have; };
std::unordered_map<uint64_t, NetReq> &NR() { static std::unordered_map<uint64_t, NetReq> m; return m; }
void net_done(uint64_t id, const HttpResult &r, void *) {
  auto it = NR().find(id);
  if (it == NR().end()) return;
  NetReq &q = it->second;
  q.res = r; q.have = true;
  bool ok = r.transport_err == 0 && r.status >= 200 && r.status < 400;
  q.state = ok ? FS_NETWORK_HTTP_REQUEST_STATE_DATA_READY : FS_NETWORK_HTTP_REQUEST_STATE_FAILED;
  // errorCode: 0 = success (what the module's callbacks test), else the HTTP status or a negative transport error
  int err = ok ? 0 : (r.transport_err ? -std::abs(r.transport_err) : r.status);
  if (q.cb) q.cb((FsNetworkRequestId)id, err, q.ud);
  NR().erase(id);   // data only valid during the callback (as in MSFS: freed on the next update)
}
FsNetworkRequestId net_start(const char *method, const char *url, FsNetworkHttpRequestParam *prm, HttpRequestCallback cb, void *ud) {
  if (!url) return 0;
  std::string body, hdr;
  if (prm) {
    if (prm->postField) body = prm->postField;
    else if (prm->data && prm->dataSize) body.assign((const char *)prm->data, prm->dataSize);
    for (unsigned i = 0; prm->headerOptions && i < prm->headerOptionsSize; i++)
      if (prm->headerOptions[i]) { hdr += prm->headerOptions[i]; hdr += "\r\n"; }
  }
  uint64_t id = http_start(method, url, body, hdr, net_done, nullptr);
  if (!id) return 0;
  NR()[id] = NetReq{cb, ud, FS_NETWORK_HTTP_REQUEST_STATE_WAITING_FOR_DATA, HttpResult{}, false};
  return (FsNetworkRequestId)id;
}
char *dup_malloc(const std::string &s) {
  char *p = (char *)malloc(s.size() + 1);
  if (!p) return nullptr;
  memcpy(p, s.data(), s.size());
  p[s.size()] = 0;
  return p;
}

FsVarParamArray none_params() { FsVarParamArray a; a.size = 0; a.array = nullptr; return a; }
int param_index(const FsVarParamArray &p) {
  if (p.size == 0 || !p.array) return 0;
  if (p.array[0].type == FsVarParamTypeInteger) return (int)p.array[0].intValue;
  if (p.array[0].type == FsVarParamTypeDouble) return (int)p.array[0].doubleValue;
  return 0;
}
void params5(const FsVarParamArray &p, int32_t out[5]) {
  for (int k = 0; k < 5; k++) out[k] = 0;
  for (unsigned k = 0; p.array && k < p.size && k < 5; k++) {
    if (p.array[k].type == FsVarParamTypeInteger) out[k] = (int32_t)p.array[k].intValue;
    else if (p.array[k].type == FsVarParamTypeDouble) out[k] = (int32_t)(int64_t)p.array[k].doubleValue;
  }
}

}  // namespace

// ---- glue API (sc_bridge.h) -------------------------------------------------------------------------------------------
static void attach(SimLink *l);
namespace {
// the host (host_main.cpp) owns the SimLink and does not call api_attach(): follow its link() - a new link object or a
// re-opened connection gets fresh subscriptions
bool g_was_up = false;
void sync_link() {
  if (g_explicit) return;
  SimLink *h = link();
  bool up = h && h->connected();
  if (h != g_link || (up && !g_was_up)) attach(h);
  g_was_up = up;
}
}  // namespace
void api_attach(SimLink *l) { g_explicit = true; attach(l); }
static void attach(SimLink *l) {
  g_link = l;
  g_was_up = l && l->connected();
  for (Entry &e : E()) e.slot = -1;   // slots of a previous link are dead
  g_watching = false;
  g_note2key.clear();
  files_net_init();   // idempotent: work dir, package root, HTTP worker, AVX-8 provider (host_main does not call it)
  if (!l || !l->connected()) return;
  for (const LName &n : LN()) ensure_slot(E()[n.entry]);   // re-subscribe every L: var the module registered
  for (Entry &e : E()) ensure_slot(e);
}
void api_detach() { g_explicit = true; g_link = nullptr; g_watching = false; g_note2key.clear(); }
SimLink *api_link() { return g_link; }
bool key_name_known(const char *name) { return name && KeyByName().count(name) != 0; }
void api_set_write_hold(int frames) { g_hold = frames < 1 ? 1 : frames; }
void set_string_var_source(StrVarFn f) { g_strsrc = f; }
void api_frame() {
  sync_link();
  held_frame();
  update_watch();
  dispatch_keys();
  net_poll();
  files_poll();
}

}  // namespace bridge
}  // namespace t154

using namespace t154::bridge;

// =====================================================================================================================
// MSFS 2024 SDK functions (signatures of the SDK headers)
// =====================================================================================================================
extern "C" {
FsUnitId fsVarsGetUnitId(const char *unitName) { return unit_of(unitName); }
FsAVarId fsVarsGetAVarId(const char *n) { return aname_of(VarKind::A, n); }
FsVarError fsVarsAVarGet(FsAVarId id, FsUnitId unit, FsVarParamArray param, double *result, FsObjectId) {
  int e = aentry(id, unit, param_index(param));
  if (e < 0) return FS_VAR_ERROR_FAIL;
  if (result) *result = entry_get(e);
  return FS_VAR_ERROR_NONE;
}
FsVarError fsVarsAVarSet(FsAVarId id, FsUnitId unit, FsVarParamArray param, double value, FsObjectId) {
  int e = aentry(id, unit, param_index(param));
  if (e < 0) return FS_VAR_ERROR_FAIL;
  entry_set(e, value);
  return FS_VAR_ERROR_NONE;
}
FsVarError fsVarsAVarBufferGet(FsAVarId id, FsUnitId, FsVarParamArray, void *buffer, int size, FsObjectId) {
  if (!buffer || size <= 0) return FS_VAR_ERROR_FAIL;
  ((char *)buffer)[0] = 0;
  if (id < 0 || id >= (int)AN().size()) return FS_VAR_ERROR_FAIL;
  std::string s;
  if (g_strsrc && g_strsrc(AN()[id].name.c_str(), &s)) snprintf((char *)buffer, (size_t)size, "%s", s.c_str());
  return FS_VAR_ERROR_NONE;
}
FsEVarId fsVarsGetEVarId(const char *n) { return aname_of(VarKind::E, n); }
FsVarError fsVarsEVarGet(FsEVarId id, FsUnitId unit, double *v) {
  int e = aentry(id, unit, 0);
  if (e < 0) return FS_VAR_ERROR_FAIL;
  if (v) *v = entry_get(e);
  return FS_VAR_ERROR_NONE;
}
FsLVarId fsVarsGetLVarId(const char *n) { return lvar_find(n); }
FsLVarId fsVarsRegisterLVar(const char *n) { return lvar_reg(n); }
FsVarError fsVarsGetLVarName(FsLVarId id, char *buf, int size) {
  if (id < 0 || id >= (int)LN().size() || !buf || size <= 0) return FS_VAR_ERROR_FAIL;
  snprintf(buf, (size_t)size, "%s", LN()[id].name.c_str());
  return FS_VAR_ERROR_NONE;
}
FsVarError fsVarsLVarGet(FsLVarId id, FsUnitId, double *r) {
  if (id < 0 || id >= (int)LN().size()) return FS_VAR_ERROR_FAIL;
  if (r) *r = lvar_get(id);
  return FS_VAR_ERROR_NONE;
}
FsVarError fsVarsLVarSet(FsLVarId id, FsUnitId, double v) {
  if (id < 0 || id >= (int)LN().size()) return FS_VAR_ERROR_FAIL;
  lvar_set(id, v);
  return FS_VAR_ERROR_NONE;
}
void fsEventsTriggerKeyEvent(FsEventId id, FsVarParamArray p) { int32_t v[5]; params5(p, v); send_key_id(id, v); }
void fsEventsRegisterKeyEventHandler(FsEventsKeyEventHandler h, void *ud) { if (h) g_h2.push_back({h, ud}); }
void fsEventsUnregisterKeyEventHandler(FsEventsKeyEventHandler h, void *ud) {
  g_h2.erase(std::remove_if(g_h2.begin(), g_h2.end(), [&](const H2 &x) { return x.f == h && x.ud == ud; }), g_h2.end());
}
// H events have no SimConnect path (MSFS 2024 SimConnect cannot trigger H: events); recorded and dropped
static std::vector<std::string> &HN() { static std::vector<std::string> v; return v; }
FsHEventId fsEventsRegisterHEvent(const char *n) { HN().push_back(n ? n : ""); return (FsHEventId)HN().size() - 1; }
FsEventsError fsEventsHEventCall(FsHEventId id, FsVarParamArray) {
  if (id >= 0 && id < (int)HN().size()) blog("H event %s: no SimConnect path (dropped)", HN()[id].c_str());
  return FS_EVENTS_ERROR_NONE;
}

// network
FsNetworkRequestId fsNetworkHttpRequestGet(const char *url, FsNetworkHttpRequestParam *p, HttpRequestCallback cb, void *ud) { return net_start("GET", url, p, cb, ud); }
FsNetworkRequestId fsNetworkHttpRequestPost(const char *url, FsNetworkHttpRequestParam *p, HttpRequestCallback cb, void *ud) { return net_start("POST", url, p, cb, ud); }
FsNetworkRequestId fsNetworkHttpRequestPut(const char *url, FsNetworkHttpRequestParam *p, HttpRequestCallback cb, void *ud) { return net_start("PUT", url, p, cb, ud); }
FsNetworkHttpRequestState fsNetworkHttpRequestGetState(FsNetworkRequestId id) {
  auto it = NR().find((uint64_t)id);
  if (it == NR().end()) return FS_NETWORK_HTTP_REQUEST_STATE_INVALID;
  return (FsNetworkHttpRequestState)it->second.state;
}
int fsNetworkHttpRequestGetErrorCode(FsNetworkRequestId id) {
  auto it = NR().find((uint64_t)id);
  return (it == NR().end() || !it->second.have) ? 0 : (it->second.res.transport_err ? -std::abs(it->second.res.transport_err) : it->second.res.status);
}
char *fsNetworkHttpRequestGetHeaderSection(FsNetworkRequestId id, const char *section) {
  auto it = NR().find((uint64_t)id);
  if (it == NR().end() || !it->second.have) return nullptr;
  const std::string &h = it->second.res.headers;
  if (!section || !*section) return dup_malloc(h);
  std::string want = lower(section) + ":";
  size_t pos = 0;
  while (pos < h.size()) {
    size_t e = h.find("\r\n", pos);
    if (e == std::string::npos) e = h.size();
    std::string line = h.substr(pos, e - pos);
    if (lower(line).compare(0, want.size(), want) == 0) return dup_malloc(trim(line.substr(want.size())));
    pos = e + 2;
  }
  return nullptr;
}
unsigned char *fsNetworkHttpRequestGetData(FsNetworkRequestId id) {   // malloc'd copy: the caller frees it (MSFS contract)
  auto it = NR().find((uint64_t)id);
  if (it == NR().end() || !it->second.have) return nullptr;
  return (unsigned char *)dup_malloc(it->second.res.body);
}
unsigned long fsNetworkHttpRequestGetDataSize(FsNetworkRequestId id) {
  auto it = NR().find((uint64_t)id);
  return (it == NR().end() || !it->second.have) ? 0 : (unsigned long)it->second.res.body.size();
}
bool fsNetworkHttpCancelRequest(FsNetworkRequestId id) {
  auto it = NR().find((uint64_t)id);
  if (it == NR().end()) return false;
  NR().erase(it);
  return http_cancel((uint64_t)id);
}
}  // extern "C"

// ---- legacy gauge API (gauges.h, FSAPI) -----------------------------------------------------------------------------
ID FSAPI check_named_variable(PCSTRINGZ n) { return lvar_find(n); }
ID FSAPI register_named_variable(PCSTRINGZ n) { return lvar_reg(n); }
FLOAT64 FSAPI get_named_variable_value(ID id) { return lvar_get(id); }
FLOAT64 FSAPI get_named_variable_typed_value(ID id, ENUM) { return lvar_get(id); }
void FSAPI set_named_variable_value(ID id, FLOAT64 v) { lvar_set(id, v); }
void FSAPI set_named_variable_typed_value(ID id, FLOAT64 v, ENUM) { lvar_set(id, v); }
PCSTRINGZ FSAPI get_name_of_named_variable(ID id) { return (id >= 0 && id < (int)LN().size()) ? LN()[id].name.c_str() : ""; }
ENUM FSAPI get_units_enum(PCSTRINGZ n) { return (ENUM)unit_of(n); }
ENUM FSAPI get_aircraft_var_enum(PCSTRINGZ n) { return (ENUM)aname_of(VarKind::A, n); }
FLOAT64 FSAPI aircraft_varget(ENUM sv, ENUM units, SINT32 index) { return entry_get(aentry((int)sv, (int)units, index)); }
BOOL FSAPI execute_calculator_code(PCSTRINGZ code, FLOAT64 *f, SINT32 *i, PCSTRINGZ *s) {
  static std::string sres;
  double v = 0;
  bool ok = true;
  if (s) *s = "";
  if (!code) code = "";
  if (string_code(code, &sres)) {
    if (s) *s = sres.c_str();
  } else if (!fast_exec(code, &v)) {
    BridgeEnv e;
    desk::RpnResult r = desk::rpn_exec(code, e);
    if (!r.ok) blog("calculator code error: %s in: %s", r.err.c_str(), code);
    ok = r.ok;
    v = r.value;
  }
  if (f) *f = v;
  if (i) *i = (SINT32)v;
  return ok ? TRUE : FALSE;
}
ERR FSAPI trigger_key_event(ID32 id, UINT32 v) { int32_t p[5] = {(int32_t)v, 0, 0, 0, 0}; send_key_id((int)id, p); return 0; }
ERR FSAPI trigger_key_event_EX1(ID32 id, UINT32 v0, UINT32 v1, UINT32 v2, UINT32 v3, UINT32 v4) {
  int32_t p[5] = {(int32_t)v0, (int32_t)v1, (int32_t)v2, (int32_t)v3, (int32_t)v4};
  send_key_id((int)id, p);
  return 0;
}
void FSAPI send_key_event(ID32 id, UINT32 v) { int32_t p[5] = {(int32_t)v, 0, 0, 0, 0}; send_key_id((int)id, p); }
void FSAPI register_key_event_handler(GAUGE_KEY_EVENT_HANDLER h, PVOID ud) { if (h) g_h0.push_back({h, ud}); }
void FSAPI unregister_key_event_handler(GAUGE_KEY_EVENT_HANDLER h, PVOID ud) {
  g_h0.erase(std::remove_if(g_h0.begin(), g_h0.end(), [&](const H0 &x) { return x.f == h && x.ud == ud; }), g_h0.end());
}
void FSAPI register_key_event_handler_EX1(GAUGE_KEY_EVENT_HANDLER_EX1 h, PVOID ud) { if (h) g_h1.push_back({h, ud}); }
void FSAPI unregister_key_event_handler_EX1(GAUGE_KEY_EVENT_HANDLER_EX1 h, PVOID ud) {
  g_h1.erase(std::remove_if(g_h1.begin(), g_h1.end(), [&](const H1 &x) { return x.f == h && x.ud == ud; }), g_h1.end());
}
