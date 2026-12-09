#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace t154 {
namespace bridge {

enum class VarKind : uint8_t { A, E, L };
struct VarDef { VarKind kind; std::string name; std::string unit; int index; };

struct SysState {
  bool sim_running = false;
  bool paused = false;
  std::string aircraft_path;
};

struct KeyNote { uint32_t event_id; int32_t data[5]; };

class SimLink {
 public:
  virtual ~SimLink() {}
  virtual bool open(const char *client_name) = 0;
  virtual void close() = 0;
  virtual bool connected() const = 0;
  virtual bool quit_requested() const = 0;
  virtual bool pump(double *sim_time_s) = 0;
  virtual const SysState &state() const = 0;

  virtual int subscribe(const VarDef &d) = 0;
  virtual double value(int slot) const = 0;
  virtual void set(const VarDef &d, double v) = 0;
  virtual void key_event(const char *name, const int32_t p[5]) = 0;
  virtual void input_event(const char *name, double v) = 0;
  virtual void watch_keys(const std::vector<std::string> &names) = 0;
  virtual uint32_t key_id(const char *name) = 0;
  virtual const std::vector<KeyNote> &notes() const = 0;
  struct Traffic { double lat, lon, alt_m, vs_fpm; };
  virtual const std::vector<Traffic> &traffic(double radius_m) = 0;
  virtual bool eyepoint(double xyz[3]) { (void)xyz; return false; }
  virtual bool eye_offset(double xyz[3]) { (void)xyz; return false; }
  virtual bool eye_angle(double xyz[3]) { (void)xyz; return false; }
  virtual void flush() = 0;
};

void host_log(const char *tag, const char *msg);
void host_logf(const char *tag, const char *fmt, ...);
void host_crumb(const char *msg);

void set_link(SimLink *l);
SimLink *link();

SimLink *make_sc_link();
SimLink *make_mock_link(const char *scenario);

}
}
