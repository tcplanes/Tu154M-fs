// Tu-154M native, AVX: port of xp154 Custom Module/uns_logic.lua (UNS1 / UNS2 power from the GPS toggle kln_on +
// bus36/115, gps_power, UNS night texture level, copilot GPS power, v1 lighting mirror, KLN hide flag).
// The kontur_fp_transfer plugin guard (X-Plane plugin list) has no MSFS counterpart and is left out.
#include "avx.h"

namespace t154 {
namespace avx {
namespace uns_logic {

static D d_kln_power_force;
static const SimRef s_avionics{"sim/cockpit2/switches/avionics_power_on", -1};
static const SimRef s_gps_power{"sim/cockpit2/radios/actuators/gps_power", -1};
static const SimRef s_gps2_power{"sim/cockpit2/radios/actuators/gps2_power", -1};
static const SimRef s_knob{"sim/cockpit2/switches/instrument_brightness_ratio", 16};   // globalPropertyfae(.., 17)
static const SimRef s_override{"sim/operation/override/override_gps", -1};

static void set_if_changed(D id, double v) { if (get(id) != v) set(id, v); }
static void sim_if_changed(const SimRef &r, double v) { if (r.get() != v) r.set(v); }

static void init() { d_kln_power_force = (D)dyn("custom/KLN90/kln_power", 'i'); }

static void update() {
  if (get(D_b2_kontur_on) == 1) set_if_changed(D_lights_mid_left_panel_int_set, get(D_lights_ovhd_panel_int_set));
  bool avionics = s_avionics.get() == 1;
  bool uns_sw = get(D_switchers_ovhd_kln_on) == 1;
  bool uns1_power = uns_sw && get(D_elec_bus36_volt_pts250_2) > 30 && get(D_elec_bus115_1_volt) > 100;
  set_if_changed(D_uns1_on, uns1_power ? 1 : 0);
  set_if_changed(D_uns2_on, uns1_power ? 1 : 0);
  sim_if_changed(s_gps_power, (get(D_uns1_on) > 0 || get(D_uns2_on) > 0) ? 1 : 0);
  if (get(D_switchers_ovhd_kln_on) == 1 && avionics) {
    double knob = s_knob.get();
    if (knob < 0) knob = 0; else if (knob > 1) knob = 1;
    set_if_changed(D_lights_uns_lit, knob);
  } else set_if_changed(D_lights_uns_lit, 0);
  sim_if_changed(s_gps2_power, avionics ? 1 : 0);
  if (get(D_b2_kontur_on) == 1) sim_if_changed(s_override, 0);
  if (get(D_b2_kontur_on) == 0 && get(D_anim_show_gns) == 1) set_if_changed(D_anim_kln_hide_v2only, 1);
  else set_if_changed(D_anim_kln_hide_v2only, 0);
  if (get(D_anim_kln_hide_v2only) == 0) set_if_changed(d_kln_power_force, 1);
}

}  // namespace uns_logic
}  // namespace avx
}  // namespace t154

T154_SYSTEM(uns_logic, ::t154::avx::ORD_UNS_LOGIC, ::t154::avx::uns_logic::init, ::t154::avx::uns_logic::update)
