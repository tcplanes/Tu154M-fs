// Tu-154M systems bridge (BRIDGE.md) - the ONLY SimConnect boundary of Tu154M_Systems.exe. CORE owns this header.
// Real implementation: bridge/sc_link.cpp (BR-SC, SimConnect SDK static lib). Mock: test/bridge/mock_link.cpp (BR-TEST).
// Everything above it (sc_api.cpp = the MSFS wasm API the module imports) is written against SimLink only, so the whole
// exe runs offline against the mock (desk world / scenarios) with the same code paths as in the sim.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace t154 {
namespace bridge {

enum class VarKind : uint8_t { A, E, L };          // A: SimVar (user aircraft), E: environment, L: local var
struct VarDef { VarKind kind; std::string name; std::string unit; int index; };   // index 0 = none (A: "NAME:idx")

struct SysState {                                   // SimConnect system state / system events
  bool sim_running = false;                         // "Sim" (flight loaded and running, not in menus)
  bool paused = false;
  std::string aircraft_path;                        // "AircraftLoaded" (lower case compare: contains "tu154m_2024")
};

struct KeyNote { uint32_t event_id; int32_t data[5]; }; // intercepted key events (hardware throttle / gear), see watch_keys

class SimLink {
 public:
  virtual ~SimLink() {}
  // connection
  virtual bool open(const char *client_name) = 0;  // false = sim not running (caller retries)
  virtual void close() = 0;
  virtual bool connected() const = 0;
  virtual bool quit_requested() const = 0;         // SIMCONNECT_RECV_ID_QUIT seen
  // pump: dispatch all pending messages; returns true once per new sim frame (frame event since the last call)
  virtual bool pump(double *sim_time_s) = 0;
  virtual const SysState &state() const = 0;

  // variables. subscribe(): the returned slot is valid until close(); values are refreshed every sim frame.
  // Subscriptions may be added at any time (the implementation batches them into data definitions).
  virtual int subscribe(const VarDef &d) = 0;      // < 0 = rejected (unknown var / bad unit)
  virtual double value(int slot) const = 0;        // last received value (0 before the first frame)
  virtual void set(const VarDef &d, double v) = 0; // queued, sent in flush() (A: writable SimVars and L: vars)
  // events: K:<name> with up to 5 parameters (TransmitClientEvent_EX1); input events / B: vars by hash or name
  virtual void key_event(const char *name, const int32_t p[5]) = 0;
  virtual void input_event(const char *name, double v) = 0;
  // hardware keys: names to intercept (maskable group, highest priority) -> notes() since the last pump
  virtual void watch_keys(const std::vector<std::string> &names) = 0;
  virtual uint32_t key_id(const char *name) = 0;   // the event_id a KeyNote carries for that name (0 = not watched)
  virtual const std::vector<KeyNote> &notes() const = 0;
  // traffic for TCAS: aircraft within radius (m), refreshed about once per second
  struct Traffic { double lat, lon, alt_m, vs_fpm; };
  virtual const std::vector<Traffic> &traffic(double radius_m) = 0;
  // 04/12 shared cockpit: the camera eye point (ft from the datum: x right, y up, z forward); false = unknown
  virtual bool eyepoint(double xyz[3]) { (void)xyz; return false; }
  // 05/12: STRUCT EYEPOINT DYNAMIC OFFSET (ft from EYEPOINT POSITION, same axes) and ANGLE (rad: x pitch, y heading, z bank;
  // 0,0,0 = straight ahead) - where the pilot's camera really is and looks; false = unknown
  virtual bool eye_offset(double xyz[3]) { (void)xyz; return false; }
  virtual bool eye_angle(double xyz[3]) { (void)xyz; return false; }
  // send everything queued this frame (sets, events) - called once after core_frame
  virtual void flush() = 0;
};

// logging (host_main.cpp): ALL exe output goes through these - console window + logs\systems.log, timestamped.
// tag = short source name ("SC", "view", "tcas"...). Lines containing error/fail/MISSING/lost show red.
// host_crumb: cheap in-memory crash trail (last 256 steps, written to the log only if the exe crashes).
void host_log(const char *tag, const char *msg);
void host_logf(const char *tag, const char *fmt, ...);
void host_crumb(const char *msg);

// the link the whole process uses (set by host_main.cpp before the module runs; sc_api.cpp reads it)
void set_link(SimLink *l);
SimLink *link();

SimLink *make_sc_link();                             // bridge/sc_link.cpp
SimLink *make_mock_link(const char *scenario);       // test/bridge/mock_link.cpp (nullptr scenario = desk defaults)

}  // namespace bridge
}  // namespace t154
