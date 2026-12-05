// TEST stream - desktop twin frame driver: calls the module's gauge exports exactly like MSFS (init once, update per
// sim frame); the module's own load gate (A:CAMERA STATE) boots the core. Records update time per frame.
#pragma once
#include <cstdio>
#include <string>
#include <vector>

namespace desk {

struct Twin {
  double dt = 1.0 / 30.0;
  double t = 0;
  long coreFrames = 0;            // update calls that ran a core frame (after the boot)
  bool booted = false;
  std::vector<double> updMs;      // update time per core frame
  FILE *trace = nullptr;          // optional: every dataref value per frame, changed only (diff_state.lua format)
  std::vector<std::string> traceLast;

  bool boot(int maxGateFrames, std::string &err);
  void frame();
  void frames(int n) { for (int i = 0; i < n; i++) frame(); }
  void dumpTrace(const char *tag);
};

// all datarefs: name + value text ("%.17g", arrays "{a,b}") in kD / kDA order
void state_names(std::vector<std::string> &names);
void state_values(std::vector<std::string> &vals);
std::string fmt17(double v);

}  // namespace desk
