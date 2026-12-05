// BR-TEST - scenario driver interface between the SimLink mock (mock_link.cpp) and the desk scenario runner
// (mock_scen.cpp, which registers the factory when it is linked into the mock exe).
#pragma once
#include <map>
#include <string>

namespace t154 {
namespace bridge {

struct MockScen {
  virtual bool booted(std::string &err) = 0;      // once, after the load gate: start the scenario coroutine
  virtual int before_frame(double dt) = 0;        // before each core frame: 1 = run the frame, 0 = scenario finished, -1 = error
  virtual long fails() = 0;
  virtual void finish(long core_frames) = 0;      // summary line + close files
  virtual ~MockScen() {}
};
// opts: scen, results, marks, shots, world, trace; core / t: the mock's core frame counter and sim time (read only)
extern MockScen *(*g_mock_scen_factory)(const std::map<std::string, std::string> &opts, const long *core, const double *t, std::string &err);

}  // namespace bridge
}  // namespace t154
