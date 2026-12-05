// Tu-154M native, CLICKS: cockpit commands created by the xp154 XTLua scripts (create_command handlers), 1:1.
//   T154.radio (t154/vhf/*, t154/nav/*), T154.zmisc (notes only: commands + ITV clock moved to src/sys/xt),
//   T154.egpws (egpws/dis_rppz, srpbz/onoff), T154.vbe_cm (vbe/*), T154.tcasCAS67 (tcas2000/*),
//   T154.zzgnd_tech (t154gnd/call_stremyanka), T154.ipad (t154_efb/vol_up|dn).
// XTLua writes to a dataref are immediate (same as set()); handler locals live in clicks_state.h.
#include "clicks.h"
#include "clicks_state.h"
#include <cmath>

namespace t154 {
namespace clicks {

static TcasState TC;
static ItvState ITV;
static VhfState VHF;
static GndState GND;
static VbeState VBE;
TcasState &tcas_state() { return TC; }
ItvState &itv_state() { return ITV; }
VhfState &vhf_state() { return VHF; }
GndState &gnd_state() { return GND; }
VbeState &vbe_state() { return VBE; }

#define HND(name) static void name(Phase phase, double duration, void *ud)
#define UNUSED (void)duration; (void)ud

// ================================================ T154.radio ==========================================================
static D r_bus27l, r_bus27r, r_vhf1, r_vhf2, r_vhf1_100, r_vhf2_100, r_vhf_rot, r_vhf2_rot, r_vhf_l_rot, r_vhf2_l_rot,
    r_kontur_on, r_vhfnew_2_mhz, r_vhfnew_2_khz, r_vhf2new_left_rot, r_vhf2new_right_rot;
// X-Plane com*_frequency_khz = the kHz part (0..999) of the active frequency; the MSFS map returns the full kHz, so the
// 100 kHz fast-tune snaps work on the full 8.33 kHz value instead (radio fix 03/12: they used to tune COM to 0 Hz)
static const char *COM1_KHZ = "sim/cockpit2/radios/actuators/com1_frequency_hz_833";
static const char *COM2_KHZ = "sim/cockpit2/radios/actuators/com2_frequency_hz_833";
// 05/12 user: the fast-spin 100 kHz mode (snap + last two digits blanked) is removed: it rounded the REAL 8.33 frequency
// while the 8.33 channel step (misc/radio_msfs.cpp) was still in flight -> odd values / increments on both VHF sets.
static void fast_click_vhf1() { if (VHF.vhf1_fast < 1) VHF.vhf1_fast = VHF.vhf1_fast + 0.15; }
static void fast_click_vhf2() { if (VHF.vhf2_fast < 1) VHF.vhf2_fast = VHF.vhf2_fast + 0.15; }

HND(com1_actv_dial_up) {
  UNUSED;
  if (phase == 0) {
    if (get(r_bus27l) > 5 && get(r_vhf1) > 0) {
      sim_once("sim/radios/actv_com1_fine_up_833");
      fast_click_vhf1();
    }
    set(r_vhf_rot, get(r_vhf_rot) + 1);
  }
}
HND(com1_actv_dial_dn) {
  UNUSED;
  if (phase == 0) {
    if (get(r_bus27l) > 5 && get(r_vhf1) > 0) {
      sim_once("sim/radios/actv_com1_fine_down_833");
      fast_click_vhf1();
    }
    set(r_vhf_rot, get(r_vhf_rot) - 1);
  }
}
HND(com1_actv_c_dial_up) {
  UNUSED;
  if (phase == 0) {
    if (get(r_kontur_on) == 0) {
      sim_once("sim/radios/actv_com1_coarse_up");
      set(r_vhf_l_rot, get(r_vhf_l_rot) + 1);
    } else {
      if (get(r_bus27l) > 5 && get(r_vhf1) > 0) sim_once("sim/radios/actv_com1_coarse_up_833");
      set(r_vhf_l_rot, get(r_vhf_l_rot) + 1);
    }
  }
}
HND(com1_actv_c_dial_dn) {
  UNUSED;
  if (phase == 0) {
    if (get(r_kontur_on) == 0) {
      sim_once("sim/radios/actv_com1_coarse_down");
      set(r_vhf_l_rot, get(r_vhf_l_rot) - 1);
    } else {
      if (get(r_bus27l) > 5 && get(r_vhf1) > 0) sim_once("sim/radios/actv_com1_coarse_down_833");
      set(r_vhf_l_rot, get(r_vhf_l_rot) - 1);
    }
  }
}
HND(com2_actv_dial_up) {
  UNUSED;
  if (phase == 0) {
    if (get(r_bus27r) > 5 && get(r_vhf2) > 0) {
      sim_once("sim/radios/actv_com2_fine_up_833");
      fast_click_vhf2();
    }
    set(r_vhf2_rot, get(r_vhf2_rot) + 1);
  }
}
HND(com2_actv_dial_dn) {
  UNUSED;
  if (phase == 0) {
    if (get(r_bus27r) > 5 && get(r_vhf2) > 0) {
      sim_once("sim/radios/actv_com2_fine_down_833");
      fast_click_vhf2();
    }
    set(r_vhf2_rot, get(r_vhf2_rot) - 1);
  }
}
// xp154: the coarse COM2 knob with Kontur checks the LEFT bus / VHF1 switch and uses the non-8.33 command (kept 1:1)
HND(com2_actv_c_dial_up) {
  UNUSED;
  if (phase == 0) {
    if (get(r_kontur_on) == 0) {
      sim_once("sim/radios/actv_com2_coarse_up");
      set(r_vhf2_l_rot, get(r_vhf2_l_rot) + 1);
    } else {
      if (get(r_bus27l) > 5 && get(r_vhf1) > 0) sim_once("sim/radios/actv_com2_coarse_up");
      set(r_vhf2_l_rot, get(r_vhf2_l_rot) + 1);
    }
  }
}
HND(com2_actv_c_dial_dn) {
  UNUSED;
  if (phase == 0) {
    if (get(r_kontur_on) == 0) {
      sim_once("sim/radios/actv_com2_coarse_down");
      set(r_vhf2_l_rot, get(r_vhf2_l_rot) - 1);
    } else {
      if (get(r_bus27l) > 5 && get(r_vhf1) > 0) sim_once("sim/radios/actv_com2_coarse_down");
      set(r_vhf2_l_rot, get(r_vhf2_l_rot) - 1);
    }
  }
}
HND(vhf2_mhz_up) {
  UNUSED;
  if (phase == 0) {
    if (get(r_vhfnew_2_mhz) < 136) set(r_vhfnew_2_mhz, get(r_vhfnew_2_mhz) + 1);
    else set(r_vhfnew_2_mhz, 118);
    set(r_vhf2new_left_rot, get(r_vhf2new_left_rot) + 1);
  }
}
HND(vhf2_mhz_dn) {
  UNUSED;
  if (phase == 0) {
    if (get(r_vhfnew_2_mhz) > 118) set(r_vhfnew_2_mhz, get(r_vhfnew_2_mhz) - 1);
    else set(r_vhfnew_2_mhz, 136);
    set(r_vhf2new_left_rot, get(r_vhf2new_left_rot) - 1);
  }
}
HND(nav1_fine_up) { UNUSED; if (phase == 0) sim_once("sim/radios/actv_nav1_fine_up"); }
HND(nav1_fine_dn) { UNUSED; if (phase == 0) sim_once("sim/radios/actv_nav1_fine_down"); }
HND(nav2_fine_up) { UNUSED; if (phase == 0) sim_once("sim/radios/actv_nav2_fine_up"); }
HND(nav2_fine_dn) { UNUSED; if (phase == 0) sim_once("sim/radios/actv_nav2_fine_down"); }

// T154.radio vhf() (after_physics, fast counter decay -> 100 kHz mode): XTLUA sys/xt/t154_radio.cpp

static void radio_init() {
  r_bus27l = dref("tu154b2/custom/elec/bus27_volt_left");
  r_bus27r = dref("tu154b2/custom/elec/bus27_volt_right");
  r_vhf1 = dref("tu154b2/custom/switchers/ovhd/vhf_1_on");
  r_vhf2 = dref("tu154b2/custom/switchers/ovhd/vhf_2_on");
  r_vhf1_100 = dref("sim/custom/radios/vhf1_100mode");
  r_vhf2_100 = dref("sim/custom/radios/vhf2_100mode");
  r_vhf_rot = dref("tu154b2/custom/rotary/ovhd/vhf_1_right");
  r_vhf2_rot = dref("tu154b2/custom/rotary/ovhd/vhf_2_right");
  r_vhf_l_rot = dref("tu154b2/custom/rotary/ovhd/vhf_1_left");
  r_vhf2_l_rot = dref("tu154b2/custom/rotary/ovhd/vhf_2_left");
  r_kontur_on = dref("tu154b2/custom/b2/kontur_on");
  r_vhfnew_2_mhz = dref("sim/custom/radios/vhfnew_2_mhz");
  r_vhfnew_2_khz = dref("sim/custom/radios/vhfnew_2_khz");
  r_vhf2new_left_rot = dref("sim/custom/vhf2_left_rot");
  r_vhf2new_right_rot = dref("sim/custom/vhf2_right_rot");
  VHF = {0, 0};
  struct { const char *n; Handler h; const char *xp154; } T[] = {
      {"t154/vhf/com1_fine_up", com1_actv_dial_up, "xtlua/T154.radio/T154.radio.lua:165"},
      {"t154/vhf/com1_fine_dn", com1_actv_dial_dn, "xtlua/T154.radio/T154.radio.lua:182"},
      {"t154/vhf/com1_coarse_up", com1_actv_c_dial_up, "xtlua/T154.radio/T154.radio.lua:197"},
      {"t154/vhf/com1_coarse_dn", com1_actv_c_dial_dn, "xtlua/T154.radio/T154.radio.lua:211"},
      {"t154/vhf/com2_fine_up", com2_actv_dial_up, "xtlua/T154.radio/T154.radio.lua:229"},
      {"t154/vhf/com2_fine_dn", com2_actv_dial_dn, "xtlua/T154.radio/T154.radio.lua:246"},
      {"t154/vhf/com2_coarse_up", com2_actv_c_dial_up, "xtlua/T154.radio/T154.radio.lua:261"},
      {"t154/vhf/com2_coarse_dn", com2_actv_c_dial_dn, "xtlua/T154.radio/T154.radio.lua:275"},
      {"t154/vhf/vhf2_mhz_up", vhf2_mhz_up, "xtlua/T154.radio/T154.radio.lua:290"},
      {"t154/vhf/vhf2_mhz_dn", vhf2_mhz_dn, "xtlua/T154.radio/T154.radio.lua:302"},
      {"t154/nav/nav1_fine_up", nav1_fine_up, "xtlua/T154.radio/T154.radio.lua:421"},
      {"t154/nav/nav1_fine_dn", nav1_fine_dn, "xtlua/T154.radio/T154.radio.lua:427"},
      {"t154/nav/nav2_fine_up", nav2_fine_up, "xtlua/T154.radio/T154.radio.lua:433"},
      {"t154/nav/nav2_fine_dn", nav2_fine_dn, "xtlua/T154.radio/T154.radio.lua:439"},
  };
  for (auto &t : T) { cmd(t.n, t.h); note(t.n, "cmd", t.xp154); }
}
CLICKS_PART(cmd_radio, 210, radio_init, nullptr)

// ================================================ T154.zmisc: ITV / SIV-1 ============================================
// The commands and the ITV clock are in src/sys/xt/t154_zmisc.cpp (XTLua order); the ITV state stays here
// (clicks_state.h ItvState) for the click tests.
static void zmisc_init() {
  ITV = {};
  note("t154/itv_h_m", "cmd", "xtlua/T154.zmisc/T154.zmisc.lua:543");
  note("t154/itv_h_p", "cmd", "xtlua/T154.zmisc/T154.zmisc.lua:560");
  note("t154/itv_m_m", "cmd", "xtlua/T154.zmisc/T154.zmisc.lua:576");
  note("t154/itv_m_p", "cmd", "xtlua/T154.zmisc/T154.zmisc.lua:586");
  note("t154/siv1", "cmd", "xtlua/T154.zmisc/T154.zmisc.lua:596");
}
CLICKS_PART(cmd_zmisc, 220, zmisc_init, nullptr)

// ================================================ T154.egpws ==========================================================
static D e_dis_rppz, e_srpbz, e_but_sound;
HND(dis_rppz) {
  UNUSED;
  if (phase == 0) {
    set(e_dis_rppz, (get(e_dis_rppz) == 0 && get(e_srpbz) > 0) ? 1 : 0);
    set(e_but_sound, 1);
  } else if (phase == 2) set(e_but_sound, 0);
}
HND(srpbz_onoff) {
  UNUSED;
  if (phase == 0) set(e_srpbz, get(e_srpbz) > 0 ? 0 : 1);
}
static void egpws_init() {
  e_dis_rppz = dref("tu154b2/custom/egpws/dis_rppz");
  e_srpbz = dref("tu154b2/custom/kontur/srpbz");
  e_but_sound = dref("tu154b2/custom/taws/taws_button");
  cmd("egpws/dis_rppz", dis_rppz); note("egpws/dis_rppz", "cmd", "xtlua/T154.egpws/T154.egpws.lua:128");
  cmd("srpbz/onoff", srpbz_onoff); note("srpbz/onoff", "cmd", "xtlua/T154.egpws/T154.egpws.lua:154");
}
CLICKS_PART(cmd_egpws, 230, egpws_init, nullptr)

// ================================================ T154.vbe_cm =========================================================
static D v_bus27l, v_bus27r, v_on_l, v_on_r, v_press_l, v_press_r, v_fl_l, v_fl_r, v_mode_l, v_mode_r, v_lp_rot, v_lh_rot,
    v_rp_rot, v_rh_rot;
struct VbeSide { D *bus, *on, *press, *fl, *mode, *p_rot, *h_rot; };
static const VbeSide VL = {&v_bus27l, &v_on_l, &v_press_l, &v_fl_l, &v_mode_l, &v_lp_rot, &v_lh_rot};
static const VbeSide VR = {&v_bus27r, &v_on_r, &v_press_r, &v_fl_r, &v_mode_r, &v_rp_rot, &v_rh_rot};
// P knob (baro): +-1 per click, repeat every ~10 frames 0.1..3 s, then every frame
static void vbe_p(const VbeSide &s, double dir, Phase phase, double duration, bool right) {
  if (phase == 0) {
    if (get(*s.bus) > 0 && get(*s.on) > 0) set(*s.press, get(*s.press) + dir);
    set(*s.p_rot, 25 * dir);
    VBE.vbe_press_timer = 0;
  }
  if (phase == 1) {
    if (duration > 0.1 && duration < 3) {
      VBE.vbe_press_timer = VBE.vbe_press_timer + 0.1;
      if (VBE.vbe_press_timer > 1) { set(*s.press, get(*s.press) + dir); VBE.vbe_press_timer = 0; }
    } else if (duration > 3) {
      // xp154: the right knob checks the LEFT bus / VBE 1 and turns the LEFT knob to 45 (kept 1:1)
      if (get(v_bus27l) > 0 && get(v_on_l) > 0) set(*s.press, get(*s.press) + dir);
      set(right ? v_lp_rot : *s.p_rot, 45 * dir);
    }
  }
  if (phase == 2) {
    VBE.vbe_press_timer = 0;
    set(*s.p_rot, 0);
  }
}
// H knob (level): 30.48 m (mode 1, ft) or 100 m per click; held > 0.7 s: 60.96 / 100 every frame
static void vbe_h(const VbeSide &s, double dir, Phase phase, double duration) {
  if (phase == 0) {
    if (get(*s.bus) > 0 && get(*s.on) > 0) set(*s.fl, get(*s.fl) + dir * (get(*s.mode) == 1 ? 30.48 : 100));
    set(*s.h_rot, 25 * dir);
  }
  if (phase == 1 && duration > 0.7) {
    if (get(*s.bus) > 0 && get(*s.on) > 0) set(*s.fl, get(*s.fl) + dir * (get(*s.mode) == 1 ? 60.96 : 100));
    set(*s.h_rot, 45 * dir);
  }
  if (phase == 2) set(*s.h_rot, 0);
}
HND(vbe_l_p_plus) { (void)ud; vbe_p(VL, 1, phase, duration, false); }
HND(vbe_l_p_minus) { (void)ud; vbe_p(VL, -1, phase, duration, false); }
HND(vbe_r_p_plus) { (void)ud; vbe_p(VR, 1, phase, duration, true); }
HND(vbe_r_p_minus) { (void)ud; vbe_p(VR, -1, phase, duration, true); }
HND(vbe_l_h_plus) { (void)ud; vbe_h(VL, 1, phase, duration); }
HND(vbe_l_h_minus) { (void)ud; vbe_h(VL, -1, phase, duration); }
HND(vbe_r_h_plus) { (void)ud; vbe_h(VR, 1, phase, duration); }
HND(vbe_r_h_minus) { (void)ud; vbe_h(VR, -1, phase, duration); }
static void vbe_init() {
  v_bus27l = dref("tu154b2/custom/elec/bus27_volt_left");
  v_bus27r = dref("tu154b2/custom/elec/bus27_volt_right");
  v_on_l = dref("tu154b2/custom/switchers/ovhd/vbe_1_on");
  v_on_r = dref("tu154b2/custom/switchers/ovhd/vbe_2_on");
  v_press_l = dref("tu154b2/custom/gauges/alt/vbe_press_left");
  v_press_r = dref("tu154b2/custom/gauges/alt/vbe_press_right");
  v_fl_l = dref("tu154b2/custom/gauges/alt/vbe_flightlevel_left");
  v_fl_r = dref("tu154b2/custom/gauges/alt/vbe_flightlevel_right");
  v_mode_l = dref("tu154b2/custom/gauges/alt/vbe_mode_left");
  v_mode_r = dref("tu154b2/custom/gauges/alt/vbe_mode_right");
  v_lp_rot = dref("sim/custom/gauges/alt/vbe_left_p_rot");
  v_lh_rot = dref("sim/custom/gauges/alt/vbe_left_h_rot");
  v_rp_rot = dref("sim/custom/gauges/alt/vbe_right_p_rot");
  v_rh_rot = dref("sim/custom/gauges/alt/vbe_right_h_rot");
  VBE = {0};
  struct { const char *n; Handler h; const char *xp154; } T[] = {
      {"vbe/vbe_l_h_plus", vbe_l_h_plus, "xtlua/T154.vbe_cm/T154.vbe_cm.lua:148"},
      {"vbe/vbe_l_h_minus", vbe_l_h_minus, "xtlua/T154.vbe_cm/T154.vbe_cm.lua:177"},
      {"vbe/vbe_r_h_plus", vbe_r_h_plus, "xtlua/T154.vbe_cm/T154.vbe_cm.lua:264"},
      {"vbe/vbe_r_h_minus", vbe_r_h_minus, "xtlua/T154.vbe_cm/T154.vbe_cm.lua:293"},
      {"vbe/vbe_l_p_plus", vbe_l_p_plus, "xtlua/T154.vbe_cm/T154.vbe_cm.lua:87"},
      {"vbe/vbe_l_p_minus", vbe_l_p_minus, "xtlua/T154.vbe_cm/T154.vbe_cm.lua:116"},
      {"vbe/vbe_r_p_plus", vbe_r_p_plus, "xtlua/T154.vbe_cm/T154.vbe_cm.lua:207"},
      {"vbe/vbe_r_p_minus", vbe_r_p_minus, "xtlua/T154.vbe_cm/T154.vbe_cm.lua:235"},
  };
  for (auto &t : T) { cmd(t.n, t.h); note(t.n, "cmd", t.xp154); }
}
CLICKS_PART(cmd_vbe, 240, vbe_init, nullptr)

// ================================================ T154.tcasCAS67 ======================================================
static D t_disp_mod, t_rng_mode, t_lvl_mode, t_fl_mode, t_mode, t_l1, t_l2, t_r1, t_r2, t_atcfid, t_sel12, t_pwr,
    t_screen_test, t_tra67, t_but_sound, t_code, t_bus27l, t_bus27r, t_flt[8];
static void knob36(D id, int dir) {   // the knob picture: 10 detents of 36 deg
  double v = get(id);
  if (dir > 0) set(id, v > 0 ? v - 36 : 324);
  else set(id, v < 324 ? v + 36 : 0);
}
HND(tcas_l1_up) {
  UNUSED;
  if (phase == 0) {
    if (get(t_disp_mod) < 100 && get(t_rng_mode) < 4) set(t_rng_mode, get(t_rng_mode) + 1);
    knob36(t_l1, 1);
  }
}
HND(tcas_l1_dn) {
  UNUSED;
  if (phase == 0) {
    if (get(t_rng_mode) < 100 && get(t_rng_mode) > 0) set(t_rng_mode, get(t_rng_mode) - 1);   // xp154 tests rng_mode < 100
    knob36(t_l1, -1);
  }
}
HND(tcas_l2_up) {
  UNUSED;
  if (phase == 0) {
    if (get(t_disp_mod) < 100 && get(t_lvl_mode) > -1) set(t_lvl_mode, get(t_lvl_mode) - 1);
    knob36(t_l2, 1);
  }
}
HND(tcas_l2_dn) {
  UNUSED;
  if (phase == 0) {
    if (get(t_disp_mod) < 100 && get(t_lvl_mode) < 1) set(t_lvl_mode, get(t_lvl_mode) + 1);
    knob36(t_l2, -1);
  }
}
HND(tcas_r1_up) {
  UNUSED;
  if (phase == 0) {
    if (get(t_disp_mod) < 100 && get(t_screen_test) == 0 && get(t_atcfid) == 0 && get(t_mode) < 5) set(t_mode, get(t_mode) + 1);
    knob36(t_r1, 1);
  }
}
HND(tcas_r1_dn) {
  UNUSED;
  if (phase == 0) {
    if (get(t_disp_mod) < 100 && get(t_screen_test) == 0 && get(t_atcfid) == 0 && get(t_mode) > -1) set(t_mode, get(t_mode) - 1);
    knob36(t_r1, -1);
  }
}
static double *sqwk(int u) {
  switch (u) { case 1: return &TC.sqwk_1000; case 2: return &TC.sqwk_0100; case 3: return &TC.sqwk_0010; case 4: return &TC.sqwk_0001; }
  return nullptr;
}
HND(tcas_r2_up) {
  UNUSED;
  if (phase == 0) {
    int u = (int)TC.unit_sel;
    if (get(t_atcfid) == 0) {
      if (double *q = sqwk(u)) *q = *q < 7 ? *q + 1 : 0;
    } else if (u >= 1 && u <= 8) {
      D f = t_flt[u - 1];
      set(f, get(f) < 37 ? get(f) + 1 : 1);
    }
    TC.unit_sel_timeout = 50;
    knob36(t_r2, 1);
  }
}
HND(tcas_r2_dn) {
  UNUSED;
  if (phase == 0) {
    int u = (int)TC.unit_sel;
    if (get(t_atcfid) == 0) {
      if (double *q = sqwk(u)) *q = *q > 0 ? *q - 1 : 7;
    } else if (u >= 1 && u <= 8) {
      // xp154: characters 1-3 wrap below 2 (> 1), 4-8 below 1 (> 0)
      D f = t_flt[u - 1];
      double lim = u <= 3 ? 1 : 0;
      set(f, get(f) > lim ? get(f) - 1 : 37);
    }
    TC.unit_sel_timeout = 50;
    knob36(t_r2, -1);
  }
}
HND(tcas_fidbtn) {
  UNUSED;
  if (phase == 0) {
    if (get(t_disp_mod) < 5 && get(t_disp_mod) > -1) {
      set(t_atcfid, get(t_atcfid) < 1 ? 1 : 0);
      TC.unit_sel = 0;
    }
    set(t_but_sound, 1);
  } else if (phase == 2) set(t_but_sound, 0);
}
HND(tcas_12btn) {
  UNUSED;
  if (phase == 0) {
    if (get(t_disp_mod) < 5 && get(t_disp_mod) > -1) set(t_sel12, get(t_sel12) < 1 ? 1 : 0);
    set(t_but_sound, 1);
  } else if (phase == 2) set(t_but_sound, 0);
}
HND(tcas_lpush) {
  UNUSED;
  if (phase == 0) {
    // TCAS script local bus27: the value its last update stored (XTLUA t154_tcas.cpp)
    if (TC.bus27 > 0 && get(t_tra67) > 0) {
      if (get(t_pwr) > 0) { set(t_pwr, 0); set(t_atcfid, 0); }
      else set(t_pwr, 1);
    }
    set(t_but_sound, 1);
  } else if (phase == 2) set(t_but_sound, 0);
}
HND(tcas_rpush) {
  (void)ud;
  if (phase == 0) {
    if (get(t_disp_mod) < 5 && get(t_disp_mod) > -1 && get(t_atcfid) == 0) {
      TC.unit_sel = TC.unit_sel < 4 ? TC.unit_sel + 1 : 0;
      TC.unit_sel_timeout = 50;
    } else if (get(t_atcfid) == 1) {
      TC.unit_sel = TC.unit_sel < 8 ? TC.unit_sel + 1 : 0;
      TC.unit_sel_timeout = 50;
    }
    set(t_but_sound, 1);
  } else if (phase == 1) {
    if (duration > 4) { set(t_fl_mode, 1); TC.unit_sel = 0; }
  } else if (phase == 2) set(t_but_sound, 0);
}
static void tcas_init() {
  t_disp_mod = dref("tu154b2/custom/tcas/screen_mode");
  t_rng_mode = dref("tu154b2/custom/tcas/range_set");
  t_lvl_mode = dref("tu154b2/custom/tcas/level_mode");
  t_fl_mode = dref("tu154b2/custom/tcas/fl_mode");
  t_mode = dref("sim/custom/tcas2000/mode");
  t_l1 = dref("sim/custom/tcas2000/l1");
  t_l2 = dref("sim/custom/tcas2000/l2");
  t_r1 = dref("sim/custom/tcas2000/r1");
  t_r2 = dref("sim/custom/tcas2000/r2");
  t_atcfid = dref("sim/custom/tcas2000/atcfid");
  t_sel12 = dref("sim/custom/tcas2000/sel12");
  t_pwr = dref("sim/custom/tcas2000/tcas_pwr");
  t_screen_test = dref("sim/custom/tcas2000/cas67_screen_test");
  t_tra67 = dref("tu154b2/custom/switchers/ovhd/tra_67_on");
  t_but_sound = dref("tu154b2/custom/tcas/tcas_button");
  t_code = dref("sim/custom/tcas2000/code");
  t_bus27l = dref("tu154b2/custom/elec/bus27_volt_left");
  t_bus27r = dref("tu154b2/custom/elec/bus27_volt_right");
  static char fn[8][40];
  for (int i = 0; i < 8; i++) {
    const char *b = "tu154b2/custom/tcas2000/flt_no_";
    int k = 0;
    while (b[k]) { fn[i][k] = b[k]; k++; }
    fn[i][k++] = (char)('1' + i);
    fn[i][k] = 0;
    t_flt[i] = dref(fn[i]);
  }
  // script-load locals (T154.tcasCAS67.lua:83)
  double code = get(t_code);
  TC.sqwk_1000 = std::floor(code * 0.001);
  TC.sqwk_0100 = std::floor(code * 0.01) - TC.sqwk_1000 * 10;
  TC.sqwk_0010 = std::floor(code * 0.1) - TC.sqwk_1000 * 100 - TC.sqwk_0100 * 10;
  TC.sqwk_0001 = code - TC.sqwk_1000 * 1000 - TC.sqwk_0100 * 100 - TC.sqwk_0010 * 10;
  TC.unit_sel = 0;
  TC.unit_sel_timeout = 0;
  TC.bus27 = 0;
  struct { const char *n; Handler h; const char *xp154; } T[] = {
      {"tcas2000/l1_up", tcas_l1_up, "xtlua/T154.tcasCAS67/T154.tcasCAS67.lua:151"},
      {"tcas2000/l1_dn", tcas_l1_dn, "xtlua/T154.tcasCAS67/T154.tcasCAS67.lua:165"},
      {"tcas2000/l2_up", tcas_l2_up, "xtlua/T154.tcasCAS67/T154.tcasCAS67.lua:180"},
      {"tcas2000/l2_dn", tcas_l2_dn, "xtlua/T154.tcasCAS67/T154.tcasCAS67.lua:194"},
      {"tcas2000/r1_up", tcas_r1_up, "xtlua/T154.tcasCAS67/T154.tcasCAS67.lua:209"},
      {"tcas2000/r1_dn", tcas_r1_dn, "xtlua/T154.tcasCAS67/T154.tcasCAS67.lua:223"},
      {"tcas2000/r2_up", tcas_r2_up, "xtlua/T154.tcasCAS67/T154.tcasCAS67.lua:238"},
      {"tcas2000/r2_dn", tcas_r2_dn, "xtlua/T154.tcasCAS67/T154.tcasCAS67.lua:336"},
      {"tcas2000/fidbtn", tcas_fidbtn, "xtlua/T154.tcasCAS67/T154.tcasCAS67.lua:437"},
      {"tcas2000/12btn", tcas_12btn, "xtlua/T154.tcasCAS67/T154.tcasCAS67.lua:454"},
      {"tcas2000/lpush", tcas_lpush, "xtlua/T154.tcasCAS67/T154.tcasCAS67.lua:469"},
      {"tcas2000/rpush", tcas_rpush, "xtlua/T154.tcasCAS67/T154.tcasCAS67.lua:485"},
  };
  for (auto &t : T) { cmd(t.n, t.h); note(t.n, "cmd", t.xp154); }
}
CLICKS_PART(cmd_tcas, 250, tcas_init, nullptr)

// ================================================ T154.zzgnd_tech =====================================================
static D g_ladd1_def, g_ladd2_def, g_door1, g_door2, g_popup6, g_popup7, g_stremya1, g_stremya1_call, g_ladd1_call,
    g_stremya2, g_stremya2_call, g_ladd2_call, g_autoladd_call;
HND(stremyanka_call) {
  UNUSED;
  double head_z = sim("sim/graphics/view/pilots_head_z");
  if (phase == 0) {
    if (get(g_popup6) > 0) {
      if (get(g_stremya1_call) < 1) { set(g_ladd1_def, 0); set(g_ladd1_call, 0); GND.will_change = 1; }
      else set(g_stremya1_call, 0);
    } else if (get(g_popup7) > 0) {
      if (get(g_stremya2_call) < 1) { set(g_ladd2_def, 0); set(g_ladd2_call, 0); set(g_autoladd_call, 0); GND.will_change = 1; }
      else set(g_stremya2_call, 0);
    } else if (head_z > -17.604584) {
      if (get(g_door1) > 0.8) {
        if (get(g_stremya1_call) < 1) { set(g_ladd1_def, 0); set(g_ladd1_call, 0); set(g_stremya2_call, 0); GND.will_change = 1; }
        else { set(g_stremya1_call, 0); set(g_stremya2_call, 0); set(g_stremya1, 0); set(g_stremya2, 0); }
      }
      if (get(g_door2) > 0.8 && get(g_door1) == 0) {
        if (get(g_stremya2_call) < 1) {
          set(g_ladd2_def, 0); set(g_ladd2_call, 0); set(g_stremya1_call, 0); set(g_autoladd_call, 0); GND.will_change = 1;
        } else { set(g_stremya1_call, 0); set(g_stremya2_call, 0); set(g_stremya1, 0); set(g_stremya2, 0); }
      }
    }
  } else if (phase == 2) {
    if (get(g_popup6) > 0) {
      if (get(g_ladd1_def) + get(g_ladd1_call) < 1 && GND.will_change > 0) { set(g_stremya1_call, 1); GND.will_change = 0; }
    } else if (get(g_popup7) > 0) {
      if (get(g_ladd2_def) + get(g_ladd2_call) + get(g_autoladd_call) < 1 && GND.will_change > 0) {
        set(g_stremya2_call, 1);
        GND.will_change = 0;
      }
    } else if (head_z > -17.604584) {
      if (get(g_ladd1_def) + get(g_ladd1_call) < 1 && GND.will_change > 0) {
        if (get(g_door1) < get(g_door2)) { set(g_stremya2_call, 1); set(g_stremya2, 20); }
        else { set(g_stremya1_call, 1); set(g_stremya1, 20); }
        GND.will_change = 0;
      }
    }
  }
}
static void gnd_init() {
  g_ladd1_def = dref("tu154b2/custom/anim/ladder_1_call");
  g_ladd2_def = dref("tu154b2/custom/anim/ladder_2_call");
  g_door1 = dref("tu154b2/custom/anim/pax_door_1");
  g_door2 = dref("tu154b2/custom/anim/pax_door_2");
  g_popup6 = dref("sim/custom/t154_efb/popup_6");
  g_popup7 = dref("sim/custom/t154_efb/popup_7");
  g_stremya1 = dref("sim/custom/t154gnd/stremya1");
  g_stremya1_call = dref("sim/custom/t154gnd/stremya1_call");
  g_ladd1_call = dref("sim/custom/t154gnd/ladd1_call");
  g_stremya2 = dref("sim/custom/t154gnd/stremya2");
  g_stremya2_call = dref("sim/custom/t154gnd/stremya2_call");
  g_ladd2_call = dref("sim/custom/t154gnd/ladd2_call");
  g_autoladd_call = dref("sim/custom/t154gnd/autoladd_call");
  GND = {0};
  cmd("t154gnd/call_stremyanka", stremyanka_call);
  note("t154gnd/call_stremyanka", "cmd", "xtlua/T154.zzgnd_tech/T154.zzgnd_tech.lua:206");
}
CLICKS_PART(cmd_gnd, 260, gnd_init, nullptr)

// ================================================ T154.ipad: EFB volume ===============================================
static D i_volume;
HND(vol_up) {
  (void)ud;
  if (phase == 0 && get(i_volume) < 1000) set(i_volume, get(i_volume) + 50);
  if (phase == 1 && duration > 0.3 && get(i_volume) < 1000) set(i_volume, get(i_volume) + 50);
  if (phase == 2 && get(i_volume) > 1000) set(i_volume, 1000);
}
HND(vol_dn) {
  (void)ud;
  if (phase == 0 && get(i_volume) > 0) set(i_volume, get(i_volume) - 50);
  if (phase == 1 && duration > 0.3 && get(i_volume) > 0) set(i_volume, get(i_volume) - 50);
  if (phase == 2 && get(i_volume) < 0) set(i_volume, 0);
}
static void ipad_init() {
  i_volume = dref("tu154b2/custom/sounds_voulme");
  cmd("t154_efb/vol_up", vol_up); note("t154_efb/vol_up", "cmd", "xtlua/T154.ipad/T154.ipad.lua:1256");
  cmd("t154_efb/vol_dn", vol_dn); note("t154_efb/vol_dn", "cmd", "xtlua/T154.ipad/T154.ipad.lua:1276");
}
CLICKS_PART(cmd_ipad, 270, ipad_init, nullptr)

}  // namespace clicks
}  // namespace t154
