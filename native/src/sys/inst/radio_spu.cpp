// Tu-154M native, INST: port of xp154 main_panel/radio/spu.lua update() (SPU intercom source -> sim audio selection,
// SD-75 DME on from the SD-67 volume knobs on the non-70th panel). Morse / NDB / RSBN tone playback -> SND.
#include "inst.h"
namespace t154 { namespace inst { namespace spu {
static const SimRef c1 = XP("sim/cockpit2/radios/actuators/audio_selection_com1"), c2 = XP("sim/cockpit2/radios/actuators/audio_selection_com2"),
  n1 = XP("sim/cockpit2/radios/actuators/audio_selection_nav1"), n2 = XP("sim/cockpit2/radios/actuators/audio_selection_nav2"),
  a1 = XP("sim/cockpit2/radios/actuators/audio_selection_adf1"), a2 = XP("sim/cockpit2/radios/actuators/audio_selection_adf2"),
  d1 = XP("sim/cockpit2/radios/actuators/audio_selection_dme1"), d2 = XP("sim/cockpit2/radios/actuators/audio_selection_dme2"),
  panel = XP("sim/cockpit/switches/audio_panel_out");
static D kRes1, kPanel80;
void init() { kRes1 = (D)dyn("sim/custom/b2/sd67_1_dme_reserv", 'i'); kPanel80 = (D)dyn("sim/custom/b2/kontur_70th", 'i'); }
static void sel(double vc1, double vc2, double vn1, double vn2, double va1, double va2, double vd1, double vd2) {
  c1.put(vc1); c2.put(vc2); n1.put(vn1); n2.put(vn2); a1.put(va1); a2.put(va2); d1.put(vd1); d2.put(vd2);
}
void update() {
  double mode = G(D_switchers_spu_1_source);
  bool power = G(D_switchers_spu_1_power) == 1 && G(D_elec_bus27_volt_left) > 13;
  if (G(kPanel80) == 0) {
    PB(D_switchers_ovhd_sd75_1_on, G(D_switchers_SD67_1_vol) > 0);
    PB(D_switchers_ovhd_sd75_2_on, G(D_switchers_SD67_2_vol) > 0);
  }
  double bL = G(D_elec_bus27_volt_left), bR = G(D_elec_bus27_volt_right);
  if (mode == 0 && power) {   // COM 1 (xp154 order: com1, audio_panel, then the rest)
    c1.put(b2i(bL > 20 && G(D_switchers_ovhd_vhf_1_on) == 1)); panel.put(6);
    c2.put(0); n1.put(0); n2.put(0); a1.put(0); a2.put(0); d1.put(0); d2.put(0);
  } else if (mode == 1 && power) {   // COM 2
    c1.put(0); c2.put(b2i(bR > 20 && G(D_switchers_ovhd_vhf_2_on) == 1)); panel.put(7);
    n1.put(0); n2.put(0); a1.put(0); a2.put(0); d1.put(0); d2.put(0);
  } else if (mode == 3 && power) {   // RSBN (tone only)
    sel(0, 0, 0, 0, 0, 0, 0, 0);
  } else if (mode == 4 && power) {   // NAV 1 / ADF 1
    if (G(D_switchers_ovhd_ushdb_mode_1) == 0) {
      if (G(D_switchers_ovhd_ark_1_mode) > 1) sel(0, 0, 0, 0, 1, 0, 0, 0); else sel(0, 0, 0, 0, 0, 0, 0, 0);
    } else sel(0, 0, 1, 0, 0, 0, b2i(bL > 20 && G(D_switchers_ovhd_sd75_1_on) == 1 && G(kRes1) == 0), 0);
  } else if (mode == 5 && power) {   // NAV 2 / ADF 2 (xp154 reads sd67_1_dme_reserv for both sides)
    if (G(D_switchers_ovhd_ushdb_mode_2) == 0) {
      if (G(D_switchers_ovhd_ark_2_mode) > 1) sel(0, 0, 0, 0, 0, 1, 0, 0); else sel(0, 0, 0, 0, 0, 0, 0, 0);
    } else sel(0, 0, 0, 1, 0, 0, 0, b2i(bR > 20 && G(D_switchers_ovhd_sd75_2_on) == 1 && G(kRes1) == 0));
  } else sel(0, 0, 0, 0, 0, 0, 0, 0);
}
}}}
