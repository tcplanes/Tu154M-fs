#include "xt.h"

namespace t154 {
namespace xt {
namespace {

enum Filt : unsigned char { SL, SA, SA2, FA };
struct Row { D tgt, src; Filt f; };
const Row ROWS[] = {
#include "t154_zsmooth_lights.tbl.h"
};
const double RATE[] = {11, 8.5, 5, 17.5};

double filt(double target, double cur, double rate, double passed) {
  const double k = std::fmin(1.0, rate * passed);
  if (target >= 1 - 0.001 && cur >= 1 - 0.01) return 1;
  if (target <= 0 + 0.001 && cur <= 0 + 0.01) return 0;
  return cur + (target - cur) * k;
}

void new_lights() {
  const double passed = xg(D_time_frame_time);
  for (const Row &r : ROWS) {
    const double target = r.src == D_COUNT ? 0.0 : xg(r.src);
    xs(r.tgt, filt(target, xg(r.tgt), RATE[r.f], passed));
  }
}

}
T154_XT_SCRIPT(zsmooth_lights, "T154.zsmooth_lights", P_ZSMOOTH_LIGHTS, nullptr, nullptr, nullptr, new_lights)
}
}
