// Tu-154M systems bridge, BR-SC: write confirmation for one SimConnect variable (header-only, no SimConnect, so the
// offline test runs the same code as sc_link.cpp).
// The wasm API made a write visible at once. Over SimConnect the per-frame snapshot can still carry the OLD value for a
// few frames after a write (the set lands after flush) - the core's adopt logic (lvars.cpp lv_pull: x != last -> adopt)
// then re-adopts the stale value and writes again (02/12 19:19 live: 5373 L:var flips / 10 s, APU start dead).
// Rule: after a write of v the var answers v until the sim shows v (confirmed); snapshots carrying the pre-write value or
// an older write of ours are stale and ignored; a value that is neither is a genuine sim-side change (a click) and wins;
// without either for 0.5 s after the latest write the sim's latest value wins (write lost).
#pragma once

namespace t154 {
namespace bridge {

struct Confirm {
  double v = 0;                      // what the module reads
  double simv = 0;                   // last value the sim sent
  bool seen = false;                 // the sim sent at least one value
  bool pend = false, pre_known = false;
  double pre = 0, pend_t = 0;
  double recent[4] = {0, 0, 0, 0};
  int nrecent = 0;

  static bool same(double a, double b) {
    double d = a - b; if (d < 0) d = -d;
    double m = b < 0 ? -b : b;
    return d <= 1e-9 + 1e-5 * (m > 1 ? m : 1);
  }
  // module write at time t; returns true when a pending confirmation started (false = the sim already has v)
  bool write(double x, double t) {
    if (!pend) {
      if (seen && same(simv, x) && same(v, x)) return false;
      pend = true; pre = simv; pre_known = seen; nrecent = 0;
    }
    if (nrecent < 4) recent[nrecent++] = x;
    else { for (int k = 0; k < 3; k++) recent[k] = recent[k + 1]; recent[3] = x; }
    v = x;
    pend_t = t;
    return true;
  }
  enum Take { PLAIN, CONFIRMED, STALE, GENUINE };
  // a value from the sim
  Take take(double x) {
    bool first = !seen;
    seen = true;
    simv = x;
    if (pend) {
      if (same(x, v)) { pend = false; return CONFIRMED; }
      bool stale = !pre_known || same(x, pre);
      for (int k = 0; k < nrecent && !stale; k++) stale = same(x, recent[k]);
      if (stale) return STALE;
      pend = false;
      v = x;
      return GENUINE;
    }
    if (first || same(x, v)) { v = x; return PLAIN; }
    v = x;
    return GENUINE;
  }
  // call regularly; true = a write expired unconfirmed and the sim's value replaced it
  bool timeout(double t, double limit = 0.5) {
    if (!pend || t - pend_t <= limit) return false;
    pend = false;
    if (seen && !same(v, simv)) { v = simv; return true; }
    return false;
  }
};

}  // namespace bridge
}  // namespace t154
