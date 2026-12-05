// Tu-154M native, CLICKS: startup positions table (init_values.gen.cpp, native/tools/click_gen_init.js).
#pragma once

namespace t154 {
namespace clicks {

struct InitGroup {
  const char *file, *fn;   // xp154 module + reset function ("(load)" for group 0)
  double delay;            // s after start (group 0: -1 = at init)
  int ncond;
  const char *cond[3];     // every value < lim (dataref or sim dataref "name[i]"); none = unconditional
  double lim;
};
struct InitVal {
  const char *name;
  double v;
  int group;
  const char *xp154;         // file:line
};
extern const InitGroup kInitGroups[];
extern const int kInitGroupN;
extern const InitVal kInitVals[];
extern const int kInitValN;

}  // namespace clicks
}  // namespace t154
