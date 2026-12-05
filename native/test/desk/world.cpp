// TEST stream - desktop twin: scripted MSFS world + scenario runner (`t154n scen <scenario.lua>`).
//
// The world is host/tests/mock_msfs.lua (read only), the same SimVar store / K: event effects / engine + APU spool /
// gear / flaps model the Lua reference harness (host/tests/run_boot.lua) runs tu154-M against. It runs here in embedded
// PUC Lua 5.1 (the host's patched sources, compiled as C by build_desk.js). With g_world set, every A:/E: var the
// native module reads or writes and every K: event it sends goes to that world (msfs_mock.cpp), and the world's own
// L:var writes (gauge.cpp hardware-throttle emulation in mock key()) land in the desk L:var store. So sim-driven values
// see the same inputs on both sides.
//
// A scenario is a Lua script written against the SC API, run unchanged by both sides (Lua side: native/test/ref/scen_lua.lua):
//   SC.frame(n)              n frames: world step(dt), then the module update (Lua: MSFS.step + T154_HOST_UPDATE)
//   SC.set(dref, v [,idx])   dataref write (custom: core state; sim/...: through the sim map, like the Lua host)
//   SC.get(dref [,idx])      dataref read
//   SC.cmd(name, phase)      command phase 0 begin / 1 continue / 2 end (custom: on_command handlers; sim/...: sim map)
//   SC.key(name, v [,v2])    K: event into the world;  SC.putA(name, unit, v) / SC.getA(name, unit [,idx]) world SimVars
//   SC.W                     the world state table (engines, apu, ...);  SC.side "native" | "lua"
//   SC.check(id, ok, info)   result line;  SC.mark(label) phase marker;  SC.trace_every(n) trace period (both sides)
//   SC.shot("panel"|"efb", file.png [,x,y,w,h])  native only: render the gauge to PNG (Lua side: no-op)
//   SC.frames()              core frames so far;  SC.getenv(name);  SC.dofile(path relative to the scenario dir)
// native/test/scen/lib/common.lua (loaded first on both sides) adds wait / press / profile helpers.
#include "scen.h"
#include "mock.h"
#include "twin.h"
#include "t154.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <set>
#include <string>
#include <vector>

extern "C" {
#include "../../../host/src/core/lua51/lua.h"
#include "../../../host/src/core/lua51/lauxlib.h"
#include "../../../host/src/core/lua51/lualib.h"
// hooks the patched Lua core calls (wasm side: host runtime; desktop: host/build/host/desk_stubs.c)
void (*host_crumb_fn)(int);
void host_msfs_log(const char *level, const char *msg) { fprintf(stderr, "[lua %s] %s\n", level, msg); }
}

int sc_avx(lua_State *L);   // avx_probe.cpp: AVX screens / FMS state (native only, global namespace)

namespace desk {

namespace {

struct LuaWorld : World {
  lua_State *L = nullptr;
  int refS = LUA_NOREF;
  std::string err;
  bool fn(const char *f) {
    lua_rawgeti(L, LUA_REGISTRYINDEX, refS);
    lua_getfield(L, -1, f);
    lua_remove(L, -2);
    return lua_isfunction(L, -1);
  }
  bool call(int nargs, int nres) {
    if (lua_pcall(L, nargs, nres, 0) == 0) return true;
    if (err.empty()) err = lua_tostring(L, -1) ? lua_tostring(L, -1) : "?";
    fprintf(stderr, "world: %s\n", lua_tostring(L, -1));
    lua_pop(L, 1);
    for (int i = 0; i < nres; i++) lua_pushnil(L);
    return false;
  }
  double num() { double v = lua_tonumber(L, -1); lua_pop(L, 1); return v; }
  double getA(const std::string &name, const std::string &unit, int idx) override {
    fn("getA");
    lua_pushstring(L, name.c_str());
    lua_pushstring(L, unit.c_str());
    if (idx > 0) lua_pushinteger(L, idx); else lua_pushnil(L);
    call(3, 1);
    return num();
  }
  void setA(const std::string &name, const std::string &unit, int idx, double v) override {
    fn("setA");
    lua_pushstring(L, name.c_str());
    lua_pushstring(L, unit.c_str());
    lua_pushnumber(L, v);
    if (idx > 0) lua_pushinteger(L, idx); else lua_pushnil(L);
    call(4, 0);
  }
  double getE(const std::string &name, const std::string &unit) override {
    fn("getE");
    lua_pushstring(L, name.c_str());
    lua_pushstring(L, unit.c_str());
    call(2, 1);
    return num();
  }
  void key(const std::string &name, double v, double v2) override {
    fn("key");
    lua_pushstring(L, name.c_str());
    lua_pushnumber(L, v);
    lua_pushnumber(L, v2);
    call(3, 0);
  }
  void step(double dt) {
    fn("step");
    lua_pushnumber(L, dt);
    call(1, 0);
  }
};

struct Ctx {
  ScenHost *host = nullptr;
  LuaWorld w;
  FILE *trace = nullptr, *marks = nullptr, *results = nullptr;
  int every = 1, checks = 0, fails = 0;
  std::string dir, shots, file;
  std::set<std::string> scal, arr;   // core state names: scalars, arrays
};
Ctx *C = nullptr;

// core sim() / sim_set() cache by the NAME ADDRESS (t154.h): Lua strings move / get collected, so every name passed
// to core goes through this stable store first (node-based set: pointers never move)
const char *stable(const char *n) { static std::set<std::string> S; return S.insert(n).first->c_str(); }

bool is_sim(const std::string &n) { return n.rfind("sim/", 0) == 0 && !C->scal.count(n) && !C->arr.count(n); }

int core_id(const char *n, int idx) {   // core state id for a custom dataref (arrays: element idx)
  std::string s = n;
  if (idx >= 0 && (C->arr.count(s) || !C->scal.count(s))) s += "[" + std::to_string(idx) + "]";
  return t154::dyn(s.c_str(), 'f');
}

int sc_frame(lua_State *L) { return C->host->frame(L, (int)luaL_optinteger(L, 1, 1)); }
int sc_set(lua_State *L) {
  const char *n = luaL_checkstring(L, 1);
  double v = luaL_checknumber(L, 2);
  int idx = lua_isnumber(L, 3) ? (int)lua_tointeger(L, 3) : -1;
  if (is_sim(n)) t154::sim_set(stable(n), v, idx);
  else { int id = core_id(n, idx); if (id >= 0) t154::set((t154::D)id, v); }
  return 0;
}
int sc_get(lua_State *L) {
  const char *n = luaL_checkstring(L, 1);
  int idx = lua_isnumber(L, 2) ? (int)lua_tointeger(L, 2) : -1;
  if (is_sim(n)) lua_pushnumber(L, t154::sim(stable(n), idx));
  else { int id = core_id(n, idx); lua_pushnumber(L, id >= 0 ? t154::get((t154::D)id) : 0); }
  return 1;
}
int sc_cmd(lua_State *L) {
  const char *n = luaL_checkstring(L, 1);
  int ph = (int)luaL_optinteger(L, 2, 0);
  if (ph < 0 || ph > 2) ph = 0;
  if (strncmp(n, "sim/", 4) == 0) t154::run_sim_command(n, (t154::Phase)ph);
  else t154::run_command_name(n, (t154::Phase)ph);
  return 0;
}
int sc_check(lua_State *L) {
  const char *id = luaL_checkstring(L, 1);
  bool ok = lua_toboolean(L, 2) != 0;
  const char *info = lua_isstring(L, 3) ? lua_tostring(L, 3) : "";
  C->checks++;
  if (!ok) C->fails++;
  printf("%s  %-28s %s\n", ok ? "PASS" : "FAIL", id, info);
  if (C->results) fprintf(C->results, "%s\t%s\t%s\n", ok ? "PASS" : "FAIL", id, info);
  return 0;
}
int sc_mark(lua_State *L) {
  const char *s = luaL_checkstring(L, 1);
  printf("MARK %ld %s\n", C->host->core_frames(), s);
  if (C->marks) fprintf(C->marks, "%ld\t%s\n", C->host->core_frames(), s);
  return 0;
}
int sc_shot(lua_State *L) {
  const char *gn = luaL_checkstring(L, 1);
  int gauge = (strcmp(gn, "efb") == 0 || strcmp(gn, "1") == 0) ? 1 : 0;
  std::string f = C->shots + "/" + luaL_checkstring(L, 2);
  int x = (int)luaL_optinteger(L, 3, 0), y = (int)luaL_optinteger(L, 4, 0), w = (int)luaL_optinteger(L, 5, 0), h = (int)luaL_optinteger(L, 6, 0);
  std::string err;
  bool ok = C->host->shot(gauge, f, x, y, w, h, err);
  printf("SHOT %s %s%s%s\n", ok ? "ok" : "FAIL", f.c_str(), err.empty() ? "" : " - ", err.c_str());
  lua_pushboolean(L, ok);
  return 1;
}
int sc_every(lua_State *L) { C->every = std::max(1, (int)luaL_checkinteger(L, 1)); return 0; }
int sc_frames(lua_State *L) { lua_pushinteger(L, C->host->core_frames()); return 1; }
int sc_getenv(lua_State *L) { const char *v = getenv(luaL_checkstring(L, 1)); if (v) lua_pushstring(L, v); else lua_pushnil(L); return 1; }
int sc_log(lua_State *L) { printf("%s\n", luaL_checkstring(L, 1)); return 0; }
int sc_dofile(lua_State *L) {
  std::string p = C->dir + luaL_checkstring(L, 1);
  if (luaL_loadfile(L, p.c_str()) != 0) return lua_error(L);
  int base = lua_gettop(L) - 1;
  lua_call(L, 0, LUA_MULTRET);
  return lua_gettop(L) - base;
}
int l_get(lua_State *L) {   // world L:var proxy -> desk L:var store
  const char *n = lua_tostring(L, 2);
  if (!n || lv_find(n) < 0) lua_pushnil(L); else lua_pushnumber(L, lv_get(n));
  return 1;
}
int l_set(lua_State *L) {
  const char *n = lua_tostring(L, 2);
  if (n) lv_cockpit_set(n, lua_tonumber(L, 3));
  return 0;
}

const char *kPrelude = R"LUA(
local S = MSFS
setmetatable(S.L, { __index = SC_LGET, __newindex = SC_LSET })   -- world L:var writes go to the desk L:var store
SC.key = function(n, v, v2) return S.key(n, v, v2) end
SC.putA = function(n, u, v) return S.put(n, u, v) end
SC.getA = function(n, u, idx) return S.getA(n, u, idx) end
SC.W = S.W
SC.side = "native"
)LUA";

// the desk twin: SC.frame(n) runs n frames right away (world step, module update, trace)
struct DeskHost : ScenHost {
  Twin tw;
  double dt = 1.0 / 30.0;
  int frame(lua_State *, int n) override {
    for (int i = 0; i < n; i++) {
      scen_world_step(dt);
      tw.frame();
      if (C->trace && tw.coreFrames % C->every == 0) {
        tw.trace = C->trace;
        tw.dumpTrace(std::to_string(tw.coreFrames).c_str());
        tw.trace = nullptr;
      }
    }
    return 0;
  }
  long core_frames() override { return tw.coreFrames; }
  double sim_t() override { return tw.t; }
  bool shot(int gauge, const std::string &f, int x, int y, int w, int h, std::string &err) override { return render_png(gauge, f, tw.t, x, y, w, h, err); }
};

}  // namespace

lua_State *scen_open(const ScenOpts &o, ScenHost *host, std::string &err) {
  static Ctx ctx;
  ctx = Ctx();
  C = &ctx;
  ctx.host = host;
  ctx.shots = o.shots;
  ctx.file = o.file;
  { std::error_code ec; std::filesystem::create_directories(o.shots, ec); }
  size_t sl = o.file.find_last_of("/\\");
  ctx.dir = sl == std::string::npos ? "" : o.file.substr(0, sl + 1);
  {
    std::vector<std::string> names;
    state_names(names);
    for (int i = 0; i < (int)names.size(); i++) (i < t154::D_COUNT ? ctx.scal : ctx.arr).insert(names[i]);
  }
  lua_State *L = luaL_newstate();
  luaL_openlibs(L);
  ctx.w.L = L;
  // world: MSFS = require-free dofile of host/tests/mock_msfs.lua, then .new{}
  if (luaL_dofile(L, o.world.c_str()) != 0) { err = "world " + o.world + ": " + lua_tostring(L, -1); lua_close(L); return nullptr; }
  lua_getfield(L, -1, "new");
  lua_newtable(L);
  if (lua_pcall(L, 1, 1, 0) != 0) { err = std::string("world new: ") + lua_tostring(L, -1); lua_close(L); return nullptr; }
  lua_pushvalue(L, -1);
  lua_setglobal(L, "MSFS");
  ctx.w.refS = luaL_ref(L, LUA_REGISTRYINDEX);
  lua_settop(L, 0);
  static const luaL_Reg sc[] = {{"frame", sc_frame}, {"set", sc_set}, {"get", sc_get}, {"cmd", sc_cmd}, {"check", sc_check},
                                {"mark", sc_mark}, {"trace_every", sc_every}, {"frames", sc_frames}, {"getenv", sc_getenv},
                                {"log", sc_log}, {"dofile", sc_dofile}, {"shot", sc_shot}, {"avx", ::sc_avx}, {nullptr, nullptr}};
  luaL_register(L, "SC", sc);
  lua_pop(L, 1);
  lua_pushcfunction(L, l_get); lua_setglobal(L, "SC_LGET");
  lua_pushcfunction(L, l_set); lua_setglobal(L, "SC_LSET");
  if (luaL_dostring(L, kPrelude) != 0) { err = std::string("prelude: ") + lua_tostring(L, -1); lua_close(L); return nullptr; }
  // MSFS defaults the module's load gate needs (the Lua host has no gate): camera in the cockpit, sim rate 1
  luaL_dostring(L, "MSFS.put('CAMERA STATE', '', 2); MSFS.put('SIMULATION RATE', '', 1)");
  g_world = &ctx.w;
  if (!o.trace.empty()) ctx.trace = fopen(o.trace.c_str(), "wb");
  if (!o.marks.empty()) ctx.marks = fopen(o.marks.c_str(), "wb");
  if (!o.results.empty()) ctx.results = fopen(o.results.c_str(), "wb");
  return L;
}

void scen_world_step(double dt) { if (C) C->w.step(dt); }

bool scen_start(lua_State *L, lua_State **co, std::string &err) {
  std::string common = C->dir + "lib/common.lua";
  if (FILE *f = fopen(common.c_str(), "rb")) {
    fclose(f);
    if (luaL_dofile(L, common.c_str()) != 0) { err = std::string("lib/common.lua: ") + lua_tostring(L, -1); C->fails++; return false; }
  }
  lua_State *T = lua_newthread(L);
  lua_setfield(L, LUA_REGISTRYINDEX, "t154_scen_thread");   // keep the coroutine alive
  if (luaL_loadfile(T, C->file.c_str()) != 0) { err = std::string("scenario error: ") + lua_tostring(T, -1); C->fails++; return false; }
  *co = T;
  return true;
}

int scen_fails() { return C ? C->fails : 0; }

void scen_summary(const char *side, long core_frames, double upd_avg, double upd_max) {
  if (!C) return;
  if (!C->w.err.empty()) printf("NOTE world error: %s\n", C->w.err.c_str());
  size_t sl = C->file.find_last_of("/\\");
  std::string name = C->file.substr(sl == std::string::npos ? 0 : sl + 1);
  printf("SCEN %s %s: %d checks, %d failed, %ld core frames, update ms avg %.3f max %.3f\n", name.c_str(), side, C->checks, C->fails,
         core_frames, upd_avg, upd_max);
  if (C->trace) fclose(C->trace);
  if (C->marks) fclose(C->marks);
  if (C->results) fclose(C->results);
  C->trace = C->marks = C->results = nullptr;
}

void scen_close(lua_State *L) {
  g_world = nullptr;
  if (L) lua_close(L);
  C = nullptr;
}

int run_scen(const ScenOpts &o) {
  DeskHost host;
  host.dt = o.dt;
  host.tw.dt = o.dt;
  std::string err;
  lua_State *L = scen_open(o, &host, err);
  if (!L) { fprintf(stderr, "%s\n", err.c_str()); return 2; }
  host.tw.trace = C->trace;   // "F boot" dump at the boot frame (the world does not step during the load gate, like the Lua boot)
  if (!host.tw.boot(600, err)) { printf("SCEN BOOT FAIL: %s\n", err.c_str()); return 1; }
  host.tw.trace = nullptr;
  int rc = 0;
  lua_State *co = nullptr;
  if (!scen_start(L, &co, err)) {
    printf("FAIL  %-28s %s\n", "scenario", err.c_str());
    if (C->results) fprintf(C->results, "FAIL\tscenario\t%s\n", err.c_str());
    rc = 1;
  } else if (lua_pcall(co, 0, 0, 0) != 0) {   // the desk runs the scenario straight through (SC.frame does not yield)
    const char *m = lua_tostring(co, -1);
    printf("FAIL  %-28s scenario error: %s\n", "scenario", m ? m : "?");
    if (C->results) fprintf(C->results, "FAIL\tscenario\tscenario error: %s\n", m ? m : "?");
    C->fails++;
    rc = 1;
  }
  double tot = 0, mx = 0;
  for (double v : host.tw.updMs) { tot += v; mx = std::max(mx, v); }
  int fails = C->fails;
  scen_summary("native", host.tw.coreFrames, host.tw.updMs.empty() ? 0 : tot / host.tw.updMs.size(), mx);
  scen_close(L);
  return rc || fails ? 1 : 0;
}

}  // namespace desk
