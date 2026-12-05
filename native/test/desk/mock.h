// TEST stream - desktop twin: mock MSFS (replaces fsVars* / fsEvents* / legacy gauge API for the desktop build of
// native/src). The module under test calls the real SDK signatures (msfs_mock.cpp); the runners use this API.
#pragma once
#include <string>
#include <unordered_map>
#include <vector>

namespace desk {

extern long g_frame;                    // gauge update calls so far (set by the frame driver)

// ---- L:vars -----------------------------------------------------------------------------------------------------
int lv_find(const std::string &name);  // -1 = not registered
int lv_get_or_create(const std::string &name);
int lv_count();
const std::string &lv_name(int id);
double lv_val(int id);
long lv_mod_writes(int id);             // module writes (SDK calls) so far
void lv_cockpit_set(const std::string &name, double v);   // a cockpit (model / RPN) write: not counted as module write
double lv_get(const std::string &name); // 0 when missing
void lv_mod_set(int id, double v);      // a module write (counted)

// ---- store helpers shared by the SDK mock (msfs_mock.cpp) and the bridge SimLink mock (test/bridge/mock_link.cpp)
int unit_of(const char *unit);          // unit id (lower case name)
const std::string &unit_name(int id);
int avar_id_of(const char *name);       // id of an upper-case A: name ("E:<name>" for E: vars), registered on first use
std::vector<std::string> &avar_names_used();
std::string upper(std::string s);
std::string trim(const std::string &s);

// ---- A:vars / E:vars (scripted flight) ----------------------------------------------------------------------------
// key: upper-case name, optional ":index" (e.g. "GENERAL ENG N1:1"); unit ignored except an explicit "NAME|unit" key
void av_put(const std::string &key, double v);
double av_value(const std::string &name, int index, const std::string &unit);
bool scen_load(const std::string &path, std::string &err);   // scenario file (see native/test/desk/scen/*.txt)
void scen_apply(double t);              // apply every step with time <= t (once)
void av_defaults();                     // a cold & dark aircraft parked on the ground, camera in the cockpit

// ---- scripted world (t154n scen): when set, every A:/E: var read and write and every K: event of the module goes to it
// instead of the static store above (world.cpp: host/tests/mock_msfs.lua run in embedded Lua, the same world the Lua
// reference runs in)
struct World {
  virtual double getA(const std::string &name, const std::string &unit, int idx) = 0;
  virtual void setA(const std::string &name, const std::string &unit, int idx, double v) = 0;
  virtual double getE(const std::string &name, const std::string &unit) = 0;
  virtual void key(const std::string &name, double v, double v2) = 0;
  virtual ~World() {}
};
extern World *g_world;

// ---- events (module -> sim) ---------------------------------------------------------------------------------------
struct Ev { long frame; char kind; std::string name; double v; };   // kind 'K' key event, 'A' A:var set, 'H' H event
std::vector<Ev> &events();
bool events_dump(const std::string &file, long frame_offset);   // "<core frame> TAB <kind> TAB <name> TAB <value>" lines
std::vector<std::string> &avar_names_used();
std::vector<std::string> &log_lines();
void set_log_echo(bool on);             // module log lines to stderr too

// ---- cockpit clicks (RPN of the model's MouseRect CallbackCode, M:Event = ev) ---------------------------------------
struct CockpitWrite { char kind; std::string name; double v; };   // 'L' L:var, 'K' key event
// run the click code; dry = capture the writes without applying them
std::vector<CockpitWrite> cockpit_click(const std::string &code, const std::string &ev, double relx, double rely, bool dry,
                                        std::string *err = nullptr,
                                        std::unordered_map<std::string, double> *shadow = nullptr);   // dry: in/out L:var overlay

}  // namespace desk
