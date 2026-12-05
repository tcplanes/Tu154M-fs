// Tu-154M native, stream ENV: the random failure pattern shared by xp154 antiice_fails.lua and kskv_fails.lua.
// Every check_time = random(15, 30) s (while failures are enabled): each not-yet-failed item fails with probability
// 0.00001 * FAIL * 0.3, FAIL = enabled * 0.05 * 4^(enabled * 0.5). Failures disabled: listed items are reset.
#pragma once
#include <cmath>
#include "env_util.h"

namespace t154 { namespace env {

struct FailItem {
  D id;              // custom dataref, or D_COUNT when `simname` is used
  const char *simname;
  double failed;     // 6 for X-Plane failures, 1 for custom ones
  bool reset;        // reset when failures are disabled (xp154 leaves a few out)
};

struct RandomFails {
  Rng rng;
  double fail_counter = 0, check_time = 0;
  void init(const char *module) { rng.seed(module); fail_counter = 0; check_time = rng.rnd(15, 30); }
  static double val(const FailItem &f) { return f.simname ? sim(f.simname) : get(f.id); }
  static void wr(const FailItem &f, double v) { if (f.simname) sim_puti(f.simname, v); else put(f.id, v); }
  template <int N> void update(const FailItem (&items)[N]) {
    if (get(D_tu154b2_crew_ismaster) == 1) return;
    const double passed = get(D_time_frame_time);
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
      for (const FailItem &f : items) if (f.reset) wr(f, 0);
    }
  }
};

}}  // namespace t154::env
