// Tu-154M native, INST: port of xp154 main_panel/radio/vhf.lua update() (VHF-1 / VHF-2 power, knob wrap, display
// text for GFX in inst_display.h). Knob / switch sounds (rotary()) -> SND stream.
#include "inst.h"
#include "inst_display.h"
#include <cstdio>
#include <cstring>
namespace t154 { namespace misc { namespace radio_msfs { double com_name_unit(int unit, double real_khz); double com_real(double name_khz); void com_tuned(int unit, double name_khz); } } }
namespace t154 { namespace inst { namespace vhf {
struct Ids { SimRef frequency, com_power, com_power2; D vhf_left, vhf_right, vhf_on, bus27, vhf_cc; const char *fast_mode; };
static const Ids kIds[2] = {
  {"sim/cockpit2/radios/actuators/com1_frequency_hz_833", "sim/cockpit2/radios/actuators/com1_power", "sim/cockpit2/radios/actuators/com2_power",
   D_rotary_ovhd_vhf_1_left, D_rotary_ovhd_vhf_1_right, D_switchers_ovhd_vhf_1_on, D_elec_bus27_volt_left, D_radio_vhf1_cc,
   "sim/custom/radios/vhf1_100mode"},
  {"sim/cockpit2/radios/actuators/com2_frequency_hz_833", "sim/cockpit2/radios/actuators/com2_power", "sim/cockpit2/radios/actuators/com2_power",
   D_rotary_ovhd_vhf_2_left, D_rotary_ovhd_vhf_2_right, D_switchers_ovhd_vhf_2_on, D_elec_bus27_volt_right, D_radio_vhf2_cc,
   "sim/custom/radios/vhf2_100mode"},
};
static VhfDisplay disp[2];
static D kFast[2];
void init() {
  for (int i = 0; i < 2; i++) { disp[i].power = false; disp[i].freq_show[0] = 0; kFast[i] = (D)dyn(kIds[i].fast_mode, 'f'); }
}
static void upd(int n) {
  const Ids &I = kIds[n]; VhfDisplay &d = disp[n];
  double lk = around(G(I.vhf_left), -10, 26), rk = around(G(I.vhf_right), -10, 26);
  P(I.vhf_left, lk); P(I.vhf_right, rk);
  double freq = misc::radio_msfs::com_name_unit(n, sim(I.frequency));   // MSFS real 8.33 frequency -> channel name
  d.power = G(I.vhf_on) == 1 && G(I.bus27) > 13;
  double MHz = std::floor(freq / 1000), kHz = lmod(freq, 1000);
  MHz = around(MHz, 118, 136);
  kHz = limit(around(kHz, 0, 995, 1000), 0, 995);
  freq = MHz * 1000 + kHz;
  std::snprintf(d.freq_show, sizeof d.freq_show, "%.3f", freq / 1000);
  sim_set(I.com_power, b2i(d.power));
  sim_set(I.com_power2, b2i(d.power));
  P(I.vhf_cc, b2i(d.power) * 1.2);
}
void update_l() { upd(0); }
void update_r() { upd(1); }
}  // namespace vhf
const VhfDisplay &vhf_display(int num) { return vhf::disp[num ? 1 : 0]; }
}}
