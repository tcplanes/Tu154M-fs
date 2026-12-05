// TEST stream - scenario runner of the desktop twin (world.cpp): `t154n scen <scenario.lua>`.
#pragma once
#include <string>

struct lua_State;

namespace desk {

struct ScenOpts {
  std::string file;               // scenario script (native/test/scen/*.lua), the same file the Lua reference runs
  std::string trace;              // dataref trace (diff_state.lua format), dumped every SC.trace_every() core frames
  std::string marks;              // "frame<TAB>label" per SC.mark() (phase names for the ref diff report)
  std::string shots = "native/test/out/shots";   // SC.shot() PNG dir
  std::string results;            // "PASS|FAIL<TAB>id<TAB>info" per SC.check()
  std::string world = "host/tests/mock_msfs.lua";   // the MSFS world model (read only, shared with the Lua harness)
  double dt = 1.0 / 30.0;
};
int run_scen(const ScenOpts &o);

// ---- scenario API without the desk frame driver (BR-TEST: test/bridge/mock_scen.cpp runs scenarios inside
// Tu154M_Systems.exe on the SimLink mock, where the exe's host loop drives the frames)
struct ScenHost {
  // SC.frame(n): the desk runs n frames now; a host loop instead yields the scenario coroutine (return lua_yield(L, 1)
  // with n pushed) and resumes it n frames later
  virtual int frame(lua_State *L, int n) = 0;
  virtual long core_frames() = 0;
  virtual double sim_t() = 0;
  virtual bool shot(int gauge, const std::string &file, int x, int y, int w, int h, std::string &err) = 0;
  virtual ~ScenHost() {}
};
// world (o.world) + SC API in a new Lua state, g_world set; nullptr + err on failure
lua_State *scen_open(const ScenOpts &o, ScenHost *host, std::string &err);
void scen_world_step(double dt);        // one world step (before each frame)
// after the boot: lib/common.lua into the state, then the scenario as a coroutine (*co, not started)
bool scen_start(lua_State *L, lua_State **co, std::string &err);
void scen_summary(const char *side, long core_frames, double upd_avg, double upd_max);   // SCEN line + close files
void scen_close(lua_State *L);
int scen_fails();                       // failed SC.check() + scenario errors so far
// render.cpp: gauge 0 panel / 1 EFB -> PNG (crop x y w h, image px from the top left; w <= 0 = whole gauge)
bool render_png(int gauge, const std::string &file, double t, int x, int y, int w, int h, std::string &err);

}  // namespace desk
