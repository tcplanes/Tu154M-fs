// BR-TEST - desk scenarios (native/test/scen/*.lua, the same scripts the desk twin and the Lua reference run) inside
// Tu154M_Systems.exe on the SimLink mock. The scenario runs as a Lua coroutine: SC.frame(n) yields, the mock resumes it
// n core frames later, and the exe's own host loop (pump -> core_frame -> draw -> view -> flush) runs every frame in
// between. World (host/tests/mock_msfs.lua) and SC API come from the desk (test/desk/world.cpp, scen_open).
// Link into the mock exe with: test/desk/world.cpp, twin.cpp, render.cpp, avx_probe.cpp, store.cpp + host/src/core/lua51.
#include "mock_scen.h"
#include "../desk/mock.h"
#include "../desk/scen.h"
#include <cstdio>
extern "C" {
#include "../../../host/src/core/lua51/lua.h"
}

namespace t154 {
namespace bridge {
namespace {

struct LuaScen : MockScen, desk::ScenHost {
  lua_State *L = nullptr, *co = nullptr;
  const long *core = nullptr;
  const double *t = nullptr;
  long wait = 0;
  bool started = false, finished = false;

  // ScenHost: SC.frame(n) inside the coroutine -> yield n
  int frame(lua_State *Ls, int n) override { lua_pushinteger(Ls, n < 0 ? 0 : n); return lua_yield(Ls, 1); }
  long core_frames() override { return *core; }
  double sim_t() override { return *t; }
  bool shot(int, const std::string &, int, int, int, int, std::string &err) override {
    err = "SC.shot: no desk render inside the exe (use the view stream / view_client.js)";
    return false;
  }

  bool booted(std::string &err) override {
    if (!desk::scen_start(L, &co, err)) return false;
    started = true;
    return true;
  }
  int resume() {   // run the scenario until its next SC.frame (or its end)
    int st = lua_resume(co, 0);
    if (st == LUA_YIELD) { wait = (long)lua_tointeger(co, -1); lua_settop(co, 0); return 1; }
    if (st == 0) { finished = true; return 0; }
    const char *m = lua_tostring(co, -1);
    printf("FAIL  %-28s scenario error: %s\n", "scenario", m ? m : "?");
    finished = true;
    return -1;
  }
  int before_frame(double dt) override {
    if (!started || finished) return 0;
    while (wait <= 0) {   // SC.frame(0) or code between frames: resume until frames are asked for
      int r = resume();
      if (r <= 0) return r;
    }
    desk::scen_world_step(dt);
    wait--;
    return 1;
  }
  long fails() override { return desk::scen_fails(); }
  void finish(long core_frames) override {
    if (!L) return;
    desk::scen_summary("exe", core_frames, 0, 0);
    desk::scen_close(L);
    L = co = nullptr;
  }
  ~LuaScen() override { finish(*core); }
};

MockScen *make(const std::map<std::string, std::string> &o, const long *core, const double *t, std::string &err) {
  auto g = [&](const char *k) { auto it = o.find(k); return it == o.end() ? std::string() : it->second; };
  desk::ScenOpts so;
  so.file = g("scen");
  so.results = g("results");
  so.marks = g("marks");
  so.trace = g("trace");
  if (!g("shots").empty()) so.shots = g("shots");
  if (!g("world").empty()) so.world = g("world");
  auto *s = new LuaScen();
  s->core = core;
  s->t = t;
  s->L = desk::scen_open(so, s, err);
  if (!s->L) { delete s; return nullptr; }
  return s;
}
struct Reg { Reg() { g_mock_scen_factory = make; } } reg;

}  // namespace
}  // namespace bridge
}  // namespace t154
