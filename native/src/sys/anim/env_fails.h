#pragma once
#include <cmath>
#include "env_util.h"

namespace t154 { namespace env {

struct FailItem {
  D id;
  const char *simname;
  double failed;
  bool reset;
};

struct RandomFails {
  Rng rng;
  double fail_counter = 0, check_time = 0, off_last = -1;
  void init(const char *module) { rng.seed(module); fail_counter = 0; check_time = rng.rnd(15, 30); }
  static double val(const FailItem &f) { return f.simname ? sim(f.simname) : get(f.id); }
  static void wr(const FailItem &f, double v) { if (f.simname) sim_puti(f.simname, v); else put(f.id, v); }
  template <int N> void update(const FailItem (&items)[N]) {
    if (get(D_tu154b2_crew_ismaster) == 1) return;
    const double passed = get(D_time_frame_time);
    const bool clr = fail_off_edge(off_last, get(D_failures_failures_enabled));
    double FAIL = get(D_failures_failures_enabled);
    FAIL = FAIL * 0.05 * std::pow(4.0, FAIL * 0.5);
    if (FAIL > 0) {
      fail_counter = fail_counter + passed;
      if (fail_counter > check_time) {
        fail_counter = 0;
        check_time = rng.rnd(15, 30);
        for (const FailItem &f : items)
          if (val(f) != f.failed) wr(f, bool2int(rng.rnd() < 0.00001 * FAIL * 0.3) * f.failed);
      }
    } else {
      fail_counter = 0;
      if (clr) for (const FailItem &f : items) if (f.reset) wr(f, 0);
    }
  }
};

}}
