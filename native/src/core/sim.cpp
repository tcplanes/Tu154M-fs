// Tu-154M native - X-Plane sim/... datarefs over MSFS SimVars (contract/sim_dref_map.json via gen_core.js) (CORE stream).
// Entry kinds: r (SimVar read, xp = simvar * k + o), w (SimVar write), wk (K: event write), c (constant),
// fn (computed by a native function, src/sim, registered with sim_fn), none of these = local value (X-Plane would keep
// what the aircraft wrote; the sim map's "local" class). lo = 1: once written, the native value stays authoritative.
// Lookups never allocate after the first call of a site: sim("literal") is cached by the string's address (+ index);
// sim_h() gives a handle for init-time binding (ELEC-1 / AF-5 / ENG-7 / ENV-2 / SND-3 / AVX-6).
#include <cstdlib>
#include "core_int.h"
#include <cstring>
#include <cstdio>
#include <string>
#include <unordered_map>
#include <vector>

namespace t154 {

struct FnPair { SimGet get; SimSet set; };
static std::unordered_map<std::string, FnPair> &fns() { static std::unordered_map<std::string, FnPair> m; return m; }
void sim_fn(const char *name, SimGet g, SimSet st) { fns()[name] = {g, st}; }   // used by src/sim/*.cpp

struct Res {
  const SimRow *row = nullptr;
  int av = -2, au = -1, wv = -2, wu = -1;
  int index = 0, idx = -1;
  double *local = nullptr;
  SimGet fn = nullptr;
  SimSet fset = nullptr;
  bool hasfn = false, written = false;
  long stamp = -1;
  double val = 0;
  double lastw = NAN;   // last value sent to MSFS (writes are change-only: no K: event spam)
  long lastws = -100000;   // frame of that send: an unchanged value is re-sent after ~2 s (05/12 native: MSFS changed
                          // engine 2 stop lever / RUD on its own after load and the change-only cache never corrected it)
  std::string kev;      // K: event name with the index substituted
  std::string name;
};
static long gStamp = 0;
// containers built on first use (static constructors of stream modules may bind handles before these globals exist)
static std::unordered_map<std::string, const SimRow *> &rowsM() { static std::unordered_map<std::string, const SimRow *> m; return m; }
static std::unordered_map<std::string, Res> &resM() { static std::unordered_map<std::string, Res> m; return m; }
#define gRows rowsM()
#define gRes resM()
struct Res;
// 06/12 user (native 2020 + 2024 radios dead, log: MSFS COM 124.850, module 0): 32 contract rows name a FIXED index in the
// simvar ("COM ACTIVE FREQUENCY:1"). SimConnect (exe) parses that suffix; the wasm var APIs do not - 2024 rejected the name,
// 2020 read index 0 (= 0). A literal ":<n>" suffix is split off into the var index here.
static void literal_index(std::string &v, int &index) {
  size_t p = v.rfind(':');
  if (p == std::string::npos || p + 1 >= v.size()) return;
  for (size_t k = p + 1; k < v.size(); k++) if (v[k] < '0' || v[k] > '9') return;
  index = atoi(v.c_str() + p + 1);
  v.resize(p);
}
static Res &resolve_slow(const char *name, int idx);
struct PKey { const char *p; int i; bool operator==(const PKey &o) const { return p == o.p && i == o.i; } };
struct PHash { size_t operator()(const PKey &k) const { return std::hash<const void *>()(k.p) ^ ((size_t)k.i * 0x9E3779B97F4A7C15ull); } };
static std::unordered_map<PKey, Res *, PHash> &ptrM() { static std::unordered_map<PKey, Res *, PHash> m; return m; }
#define gPtr ptrM()
// handles resolve lazily on first use: no MSFS call may happen before the load gate (01/12 freeze), even from sim_h at init
struct HRec { std::string name; int idx; Res *r; };
static std::vector<HRec> &hM() { static std::vector<HRec> v; return v; }
static Res &hres(SimH h) { HRec &x = hM()[h]; if (!x.r) x.r = &resolve_slow(x.name.c_str(), x.idx); return *x.r; }

static void rows_init() { if (gRows.empty()) for (int i = 0; i < kSimN; i++) gRows.emplace(kSim[i].name, &kSim[i]); }
void sim_frame_begin() { gStamp++; rows_init(); }

static std::string subst(const char *s, int i) {   // "{i}" -> number
  std::string r(s);
  size_t p = r.find("{i}");
  if (p != std::string::npos) r.replace(p, 3, std::to_string(i));
  return r;
}

static Res &resolve_slow(const char *name, int idx) {
  rows_init();
  std::string key = std::string(name) + "#" + std::to_string(idx);
  auto it = gRes.find(key);
  if (it != gRes.end()) return it->second;
  Res r;
  r.idx = idx;
  r.name = name;
  auto rw = gRows.find(name);
  r.row = rw == gRows.end() ? nullptr : rw->second;
  int ii = idx < 0 ? 0 : idx;
  if (r.row) {
    const SimRow &s = *r.row;
    int sidx = ii + s.ib;
    if (s.rvar) {
      std::string v = s.rvar;
      size_t p = v.find(":{i}");
      if (p != std::string::npos) { v.resize(p); r.index = sidx; }
      else if (v.find("{i}") != std::string::npos) v = subst(s.rvar, sidx);
      else literal_index(v, r.index);
      r.av = plat::avar_id(v.c_str());
      r.au = plat::unit_id(s.runit);
    }
    if (s.wvar) {
      std::string v = s.wvar;
      size_t p = v.find(":{i}");
      if (p != std::string::npos) { v.resize(p); r.index = sidx; }
      else if (v.find("{i}") != std::string::npos) v = subst(s.wvar, sidx);
      else literal_index(v, r.index);
      r.wv = plat::avar_id(v.c_str());
      r.wu = plat::unit_id(s.wunit);
    }
    if (s.kev) r.kev = subst(s.kev, sidx);
    if (s.fn) { auto f = fns().find(s.fn); if (f != fns().end()) { r.fn = f->second.get; r.fset = f->second.set; } r.hasfn = true; }
  }
  r.local = slot_of(("sim:" + std::string(name)).c_str(), idx < 0 ? -1 : idx);
  return gRes.emplace(key, r).first->second;
}
static Res &resolve(const char *name, int idx) {
  PKey k{name, idx};
  auto it = gPtr.find(k);
  // a pointer hit is verified by name (a caller may pass a reused buffer); a mismatch rebinds the pointer
  if (it != gPtr.end() && !strcmp(it->second->name.c_str(), name)) return *it->second;
  Res &r = resolve_slow(name, idx);
  gPtr[k] = &r;
  return r;
}

// a handle bound before its sim_fn was registered (system init order) re-tries the lookup until the fn exists;
// without this the row read *r.local (0) forever (03/12: ABSU saw flaps 0 -> glideslope never captured)
static void fn_retry(Res &r) {
  if (!r.hasfn || r.fn || r.fset || !r.row || !r.row->fn) return;
  auto f = fns().find(r.row->fn);
  if (f != fns().end()) { r.fn = f->second.get; r.fset = f->second.set; log("sim: late fn bind %s (%s)", r.name.c_str(), r.row->fn); }
}
static double rd(Res &r) {
  if (r.stamp == gStamp) return r.val;
  fn_retry(r);
  double v;
  const SimRow *s = r.row;
  if (s && s->c == s->c) v = s->c;
  else if (s && s->lo && r.written) v = *r.local;
  else if (r.fn) v = r.fn(r.idx < 0 ? 0 : r.idx);
  else if (s && r.av >= 0) v = plat::avar_get(r.av, r.au, r.index) * s->rk + s->ro;
  else v = *r.local;
  if (v != v) v = 0;
  r.stamp = gStamp;
  r.val = v;
  return v;
}
static void wr(Res &r, double v) {
  fn_retry(r);
  const SimRow *s = r.row;
  *r.local = v;
  r.written = true;
  r.val = v; r.stamp = gStamp;   // visible to readers for the rest of this frame (X-Plane write semantics)
  if (r.fset) { r.fset(r.idx < 0 ? 0 : r.idx, v); return; }   // fn rows own their MSFS writes (change-only themselves)
  if (!s || r.hasfn) return;
  if (v == r.lastw && (r.wv < 0 || gStamp - r.lastws < 120)) return;   // A:var rows re-assert; K: rows stay change-only
  r.lastw = v; r.lastws = gStamp;
  if (r.wv >= 0) { plat::avar_set(r.wv, r.wu, r.index, v * s->wk + s->wo); return; }
  if (!r.kev.empty()) {
    char code[200];
    double kv = v * s->kk + s->ko;
    // COORD 03/12: XPNDR_SET takes BCD16 (0x7421 = squawk 7421); a decimal value arrived as garbage (7421 -> 1475)
    if (r.kev == "XPNDR_SET") { int d = (int)(kv + 0.5), b = 0; for (int sh = 0; sh < 16; sh += 4) { b |= (d % 10) << sh; d /= 10; } kv = b; }
    // GitHub #9 (06/12): ADF_COMPLETE_SET / ADF2_COMPLETE_SET take Frequency BCD32 encoded Hz (345 kHz = 0x00345000)
    if (r.kev == "ADF_COMPLETE_SET" || r.kev == "ADF2_COMPLETE_SET") {
      long long d = (long long)(kv * 1000 + 0.5), b = 0;
      for (int sh = 0; sh < 32 && d > 0; sh += 4) { b |= (d % 10) << sh; d /= 10; }
      kv = (double)b;
    }
    if (s->kidx > 0) snprintf(code, sizeof code, "%.9g %d (>K:2:%s)", kv, s->kidx, r.kev.c_str());
    else snprintf(code, sizeof code, "%.9g (>K:%s)", kv, r.kev.c_str());
    plat::calc(code);
  }
}

double sim(const char *name, int idx) { return rd(resolve(name, idx)); }
// 05/12 user (repair all must reset all failures): every bound sim dref whose name starts with prefix -> 0; returns the count reset
int sim_reset_prefix(const char *prefix) {
  for (size_t h = 0; h < hM().size(); h++) if (!strncmp(hM()[h].name.c_str(), prefix, strlen(prefix))) hres((SimH)h);
  int n = 0;
  for (auto &kv : gRes) {
    Res &r = kv.second;
    if (strncmp(r.name.c_str(), prefix, strlen(prefix))) continue;
    if (rd(r) != 0) { wr(r, 0); n++; }
  }
  return n;
}
void sim_set(const char *name, double v, int idx) { wr(resolve(name, idx), v); }
SimH sim_h(const char *name, int idx) { hM().push_back({name ? name : "", idx, nullptr}); return (SimH)hM().size() - 1; }
double sim(SimH h) { return (h >= 0 && h < (SimH)hM().size()) ? rd(hres(h)) : 0; }
void sim_set(SimH h, double v) { if (h >= 0 && h < (SimH)hM().size()) wr(hres(h), v); }

}  // namespace t154
