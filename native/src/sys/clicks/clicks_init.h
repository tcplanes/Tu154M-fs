#pragma once

namespace t154 {
namespace clicks {

struct InitGroup {
  const char *file, *fn;
  double delay;
  int ncond;
  const char *cond[3];
  double lim;
};
struct InitVal {
  const char *name;
  double v;
  int group;
  const char *xp154;
};
extern const InitGroup kInitGroups[];
extern const int kInitGroupN;
extern const InitVal kInitVals[];
extern const int kInitValN;

}
}
