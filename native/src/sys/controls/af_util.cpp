// Tu-154M native, stream AIRFRAME: shared helpers (see af_util.h). No system registered here.
#include "../../core/t154.h"
#include "../sounds/snd.h"
#include "af_util.h"

namespace t154 { namespace af {

void pan_gain(int hL, int hR, double src_x, double src_z, double mult) {
  const double z_pos = sim("sim/aircraft/view/acf_peZ") - 0.6142;
  const double x_pos = sim("sim/aircraft/view/acf_peX");
  const double hdg = sim("sim/graphics/view/pilots_head_psi");
  double gL, gR;
  inn_balance(src_x, src_z, x_pos, z_pos, hdg, gL, gR);
  gL *= mult;
  gR *= mult;
  double dist = 1;
  if (z_pos - src_z != 0)
    dist = mind(1, 1 / std::sqrt((z_pos - src_z) * (z_pos - src_z) + (x_pos - src_x) * (x_pos - src_x)) / 5);
  snd::gain(hL, gL * dist);
  snd::gain(hR, gR * dist);
}

void pan_play(int hL, int hR, double src_x, double src_z, double mult) {
  pan_gain(hL, hR, src_x, src_z, mult);
  snd::play(hL);
  snd::play(hR);
}

bool view_external() { return sim("sim/graphics/view/view_is_external") != 0; }

}}  // namespace t154::af
