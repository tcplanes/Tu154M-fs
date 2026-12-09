#include "../../core/t154.h"

namespace t154 {
namespace misc {
namespace vhf_hold {

struct Knob { const char *name; C cmd; int lv; double t0, next; bool held; };
static Knob K[] = {
  {"T154R_t154_vhf_com1_fine_up", C_t154_vhf_com1_fine_up}, {"T154R_t154_vhf_com1_fine_dn", C_t154_vhf_com1_fine_dn},
  {"T154R_t154_vhf_com1_coarse_up", C_t154_vhf_com1_coarse_up}, {"T154R_t154_vhf_com1_coarse_dn", C_t154_vhf_com1_coarse_dn},
  {"T154R_t154_vhf_com2_fine_up", C_t154_vhf_com2_fine_up}, {"T154R_t154_vhf_com2_fine_dn", C_t154_vhf_com2_fine_dn},
  {"T154R_t154_vhf_com2_coarse_up", C_t154_vhf_com2_coarse_up}, {"T154R_t154_vhf_com2_coarse_dn", C_t154_vhf_com2_coarse_dn},
  {"T154R_t154_vhf_vhf2_mhz_up", C_t154_vhf_vhf2_mhz_up}, {"T154R_t154_vhf_vhf2_mhz_dn", C_t154_vhf_vhf2_mhz_dn},
};

static void init() {
  for (Knob &k : K) { k.lv = lvar_id(k.name); k.held = false; k.t0 = k.next = 0; }
}

static void update() {
  const double t = run_time();
  for (Knob &k : K) {
    const bool h = lvar_get(k.lv) > 0.5;
    if (h && !k.held) { k.t0 = t; k.next = t + 0.45; }
    k.held = h;
    if (!h || t < k.next) continue;
    if (t - k.t0 > 20) { lvar_set(k.lv, 0); k.held = false; continue; }
    run_command(k.cmd, BEGIN);
    run_command(k.cmd, END);
    k.next = t + (t - k.t0 > 1.5 ? 0.06 : 0.15);
  }
}

}
}
}

static void vhf_hold_init() { t154::misc::vhf_hold::init(); }
static void vhf_hold_update() { t154::misc::vhf_hold::update(); }
T154_SYSTEM(vhf_hold, 985, vhf_hold_init, vhf_hold_update)
