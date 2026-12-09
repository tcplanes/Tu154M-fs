#include "../../core/t154.h"
#include <cmath>

namespace t154 { namespace sc_airdata {

struct Pair { const char *sim; int host, eff; };
static Pair P[3] = {{"sim/flightmodel/position/vh_ind", -1, -1},
                    {"sim/flightmodel/position/hpath", -1, -1},
                    {"sim/flightmodel/misc/machno", -1, -1}};

static void init() {
  static const char *const names[3][2] = {{"tu154b2/custom/sc/vh_host", "tu154b2/custom/sc/vh_eff"},
                                          {"tu154b2/custom/sc/hpath_host", "tu154b2/custom/sc/hpath_eff"},
                                          {"tu154b2/custom/sc/mach_host", "tu154b2/custom/sc/mach_eff"}};
  for (int i = 0; i < 3; i++) {
    P[i].host = dyn(names[i][0], 'f');
    P[i].eff = dyn(names[i][1], 'f');
  }
}

static void update() {
  const bool guest = get(D_tu154b2_crew_ismaster) == 1 && get(D_tu154sc_active) == 1;
  set(D_sc_guest, guest ? 1 : 0);
  if (guest) {
    const double x = sim("sim/flightmodel/position/local_vx"), z = sim("sim/flightmodel/position/local_vz");
    set(D_sc_gs_eff, std::sqrt(x * x + z * z));
  } else {
    set(D_sc_gs_eff, sim("sim/flightmodel2/position/groundspeed"));
  }
  for (auto &p : P) {
    double v;
    if (guest) {
      v = get((D)p.host);
    } else {
      v = sim(p.sim);
      set((D)p.host, v);
    }
    set((D)p.eff, v);
  }
}

}}

T154_SYSTEM(sc_airdata, 20, ::t154::sc_airdata::init, ::t154::sc_airdata::update)
