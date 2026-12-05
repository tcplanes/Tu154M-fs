// Tu-154M native: port of xp154 Custom Module/electric_system/electric_panel.lua.
// Electric panel gauges (115 V volt / freq / amp, 36 V volt, 27 V volt + 2 amp needles with the xp154 needle dynamics),
// panel lamps, sim avionics master. reset_switchers() and caps_check()'s guard writes are done by the CLICKS stream
// (sys/clicks init_values.gen.cpp + sw_panels.cpp, same 0.3 s / N1 < 5 rule); the switch / cap sounds are exported
// as event counters in g_snd.
#include "elec_util.h"
#include "elec_snd.h"

namespace t154 { namespace elec { namespace panel {

static const double k1 = 25;    // needle acceleration
static const double k2 = 300;   // needle friction
static const double vlim = 28;  // needle speed limit

static const double volt115_table[][2] = {{-5000, -120}, {0, -120}, {50, -95}, {100, 0}, {120, 20}, {150, 120}, {1000, 120}};
static const double amp115_table[][2] = {{-5000, -120}, {0, -120}, {40, -100}, {50, -90}, {100, -20},
                                         {110, 0},      {145, 97}, {150, 120}, {1000, 120}};
static const double volt36_table[][2] = {{-5000, -120}, {0, -120}, {15, -90}, {30, -10}, {40, 60}, {45, 120}, {1000, 120}};
static const double volt27_table[][2] = {{-5000, -120}, {0, -120}, {30, 120}, {1000, 120}};
static const double amp27_table[][2] = {{-5000, -120}, {-40, -120}, {0, -99}, {400, 120}, {1000, 120}};

static double passed = 0;

struct Needle {
  double actual, v;
  void step(double angle) {
    const double a = (angle - actual) * k1;
    v = v + a * passed;
    v = v - sgn(v) * std::fmin(k2 * passed, std::fabs(v) * 0.5);   // friction
    if (v > vlim) v = vlim;
    else if (v < -vlim) v = -vlim;
    if (passed == 0) v = 0;
    actual = actual + v;
  }
};

// 115 V voltmeter + frequency meter
static Needle volt115, freq115, amp115, volt36, volt27, amp27_1, amp27_2;
static double volt115_timer, freq115_timer, phase_corr, ampphase_corr;
static double v115_sw_last, phaseSel_115_last;
static double ampSel_115_last, ampPhaseSel_115_last, amp115_timer;
static double volSel_36_last, volt36_timer;
static double volSel_27_last, ampSel_27_1_last, ampSel_27_2_last, volt27_timer, amp27_1_timer, amp27_2_timer;

static void voltmetr115() {
  const double v115_sw = get(D_switchers_eng_bus115_volt_sel);
  const double phaseSel = get(D_switchers_eng_bus115_volt_phase_sel);
  volt115_timer = volt115_timer + passed;
  if (v115_sw != v115_sw_last) {
    volt115_timer = 0;
    freq115_timer = 0;
    g_snd.panel_rotary++;
  }
  if (phaseSel != phaseSel_115_last) {
    if (get(D_gauges_eng_bus115_volt) > -120) phase_corr = rnd_int(2, 4);
    g_snd.panel_rotary++;
  }
  v115_sw_last = v115_sw;
  phaseSel_115_last = phaseSel;

  double angle = -120;
  if (volt115_timer < 0.05) angle = -120;   // switching effect
  else if (v115_sw == 0) angle = interp(volt115_table, get(D_elec_gen1_volt) - phase_corr);
  else if (v115_sw == 1) angle = interp(volt115_table, get(D_elec_gen2_volt) - phase_corr);
  else if (v115_sw == 2) angle = interp(volt115_table, get(D_elec_gen3_volt) - phase_corr);
  else if (v115_sw == 3) angle = interp(volt115_table, get(D_elec_gen4_volt) - phase_corr);
  else if (v115_sw == 4) angle = interp(volt115_table, get(D_elec_gpu_volt) - phase_corr);
  else if (v115_sw == 5) angle = interp(volt115_table, get(D_elec_avto_L_volt) - phase_corr);
  else if (v115_sw == 6) angle = interp(volt115_table, get(D_elec_avto_R_volt) - phase_corr);
  else if (v115_sw == 7) angle = interp(volt115_table, get(D_elec_bus115_1_volt) - phase_corr);
  else if (v115_sw == 8) angle = interp(volt115_table, get(D_elec_bus115_2_volt) - phase_corr);
  else if (v115_sw == 9) angle = interp(volt115_table, get(D_elec_bus115_3_volt) - phase_corr);
  if (phase_corr > 0) phase_corr = phase_corr - passed * 10;
  volt115.step(angle);
  setf(D_gauges_eng_bus115_volt, volt115.actual);

  // frequency meter
  double f = 0;
  const double fs = get(D_switchers_eng_bus115_volt_sel);
  static const D kF[10] = {D_elec_gen_1_freq, D_elec_gen_2_freq, D_elec_gen_3_freq, D_elec_gen_4_freq, D_elec_gpu_freq,
                           D_elec_bus115_avt_l_freq, D_elec_bus115_avt_r_freq, D_elec_bus115_1_freq, D_elec_bus115_2_freq,
                           D_elec_bus115_3_freq};
  for (int i = 0; i < 10; i++)
    if (fs == i) { f = 2.4 * std::fmax(350.0, get(kF[i])) - 960; break; }
  const double fangle = freq115_timer > 0.08 ? f : -120;
  freq115_timer = freq115_timer + passed;
  freq115.step(fangle);
  setf(D_gauges_eng_bus115_freq, freq115.actual);
}

static void ampermeter115() {
  const double sel = get(D_switchers_eng_bus115_amp_sel);
  const double phase = get(D_switchers_eng_bus115_amp_phase_sel);
  if (sel != ampSel_115_last) {
    amp115_timer = 0;
    g_snd.panel_rotary++;
  } else if (phase != ampPhaseSel_115_last) {
    if (get(D_gauges_eng_bus115_amp) > -110) ampphase_corr = rnd_int(2, 4);
    g_snd.panel_rotary++;
  }
  ampSel_115_last = sel;
  ampPhaseSel_115_last = phase;
  amp115_timer = amp115_timer + passed;
  double angle = -120;
  if (amp115_timer < 0.05) angle = -120;
  else if (sel == 0) angle = interp(amp115_table, get(D_elec_gpu_amp) - ampphase_corr);
  else if (sel == 1) angle = interp(amp115_table, get(D_elec_gen1_amp) - ampphase_corr);
  else if (sel == 2) angle = interp(amp115_table, get(D_elec_gen2_amp) - ampphase_corr);
  else if (sel == 3) angle = interp(amp115_table, get(D_elec_gen3_amp) - ampphase_corr);
  else if (sel == 4) angle = interp(amp115_table, get(D_elec_gen4_amp) - ampphase_corr);
  if (ampphase_corr > 0) ampphase_corr = ampphase_corr - passed * 10;
  amp115.step(angle);
  setf(D_gauges_eng_bus115_amp, amp115.actual);
}

static void voltmeter36() {
  const double sel = get(D_switchers_eng_bus36_volt_sel);
  volt36_timer = volt36_timer + passed;
  if (sel != volSel_36_last) {
    volt36_timer = 0;
    g_snd.panel_rotary++;
  }
  double angle = -120;
  if (volt36_timer < 0.05) angle = -120;
  else if (sel < 3) angle = interp(volt36_table, get(D_elec_bus36_volt_left));
  else if (sel < 6) angle = interp(volt36_table, get(D_elec_bus36_volt_right));
  else if (get(D_switchers_eng_pts250_sel) == 0) angle = interp(volt36_table, get(D_elec_bus36_volt_pts250_1));
  else angle = interp(volt36_table, get(D_elec_bus36_volt_pts250_2));
  volt36.step(angle);
  setf(D_gauges_eng_bus36_volt, volt36.actual);
  volSel_36_last = sel;
}

static void bus27_gaug() {
  const double vs = get(D_switchers_eng_bus27_volt_sel);
  const double a1 = get(D_switchers_eng_bus27_amp1_sel);
  const double a2 = get(D_switchers_eng_bus27_amp2_sel);
  volt27_timer = volt27_timer + passed;
  amp27_1_timer = amp27_1_timer + passed;
  amp27_2_timer = amp27_2_timer + passed;
  if (vs != volSel_27_last) { volt27_timer = 0; g_snd.panel_rotary++; }
  if (a1 != ampSel_27_1_last) { amp27_1_timer = 0; g_snd.panel_rotary++; }
  if (a2 != ampSel_27_2_last) { amp27_2_timer = 0; g_snd.panel_rotary++; }
  volSel_27_last = vs;
  ampSel_27_1_last = a1;
  ampSel_27_2_last = a2;

  double va = -120;
  if (volt27_timer < 0.05) va = -120;
  else if (vs == 0) va = interp(volt27_table, get(D_elec_bat_volt_1));
  else if (vs == 4) va = interp(volt27_table, get(D_elec_bat_volt_2));
  else if (vs == 1) va = interp(volt27_table, get(D_elec_bat_volt_3));
  else if (vs == 5) va = interp(volt27_table, get(D_elec_bat_volt_4));
  else if (vs == 2) va = interp(volt27_table, get(D_elec_bus27_volt_left));
  else if (vs == 3) va = interp(volt27_table, get(D_elec_bus27_volt_right));

  double aa1 = -99;
  if (amp27_1_timer < 0.05) aa1 = -99;
  else if (a1 == 0) aa1 = interp(amp27_table, get(D_elec_bat_amp_1) - get(D_elec_bat_cc_1));
  else if (a1 == 1) aa1 = interp(amp27_table, get(D_elec_bat_amp_3) - get(D_elec_bat_cc_3));
  else if (a1 == 2) aa1 = interp(amp27_table, get(D_elec_vu1_amp));
  else if (a1 == 3) aa1 = interp(amp27_table, get(D_elec_vu_res_amp));

  double aa2 = -99;
  if (amp27_2_timer < 0.05) aa2 = -99;
  else if (a2 == 0) aa2 = interp(amp27_table, get(D_elec_bat_amp_2) - get(D_elec_bat_cc_2));
  else if (a2 == 1) aa2 = interp(amp27_table, get(D_elec_bat_amp_4) - get(D_elec_bat_cc_4));
  else if (a2 == 2) aa2 = interp(amp27_table, get(D_elec_vu2_amp));
  else if (a2 == 3) aa2 = interp(amp27_table, get(D_elec_vu_res_amp));

  volt27.step(va);
  amp27_1.step(aa1);
  amp27_2.step(aa2);
  setf(D_gauges_eng_bus27_volt, volt27.actual);
  setf(D_gauges_eng_bus27_amp1, amp27_1.actual);
  setf(D_gauges_eng_bus27_amp2, amp27_2.actual);
}

// switch / cap sounds (xp154 swichers_check / caps_check; the cap guards themselves are in sys/clicks)
static const D kSw[] = {D_switchers_eng_gpu_on, D_switchers_eng_apu_gen_on, D_switchers_eng_gen_1_on, D_switchers_eng_gen_2_on,
                        D_switchers_eng_gen_3_on, D_switchers_eng_pts250_sel, D_switchers_eng_bus36_tr_left_to_right,
                        D_switchers_eng_bus36_tr_right_to_left, D_switchers_eng_pts250_on, D_switchers_eng_pts250_mode,
                        D_switchers_eng_bus27_vu1, D_switchers_eng_bus27_vu2, D_switchers_eng_bat1_on, D_switchers_eng_bat2_on,
                        D_switchers_eng_bat3_on, D_switchers_eng_bat4_on, D_switchers_eng_emerg_inv115, D_switchers_eng_bus27_connect};
static const int NSW = sizeof(kSw) / sizeof(kSw[0]);
static double sw_last[NSW];
static double apu_rap_last, vu_test_last;
static const D kCap[] = {D_switchers_eng_emerg_inv115_cap, D_switchers_eng_pts250_on_cap, D_switchers_eng_pts250_mode_cap,
                         D_switchers_eng_bus27_connect_cap, D_simc_gauges_elec_vu_res_test_cap};
static const int NCAP = sizeof(kCap) / sizeof(kCap[0]);
static double cap_last[NCAP];

static void swichers_check() {
  double ch = 0;
  for (int i = 0; i < NSW; i++) { const double v = get(kSw[i]); ch = ch + v - sw_last[i]; }
  const double apu_rap = get(D_simc_gauges_elec_apu_rap_sel);
  ch = ch + b2i(apu_rap - apu_rap_last > 1);
  const double vu_test = get(D_simc_gauges_elec_vu_res_test);
  if (ch != 0) g_snd.panel_switch++;
  if (vu_test - vu_test_last != 0) g_snd.panel_switch2++;
  const double bat3 = get(D_switchers_eng_bat3_on), bat4 = get(D_switchers_eng_bat4_on);
  const double bat3_last = sw_last[14], bat4_last = sw_last[15];
  // xp154: "power27" is 0 or 1 and Lua treats both as true
  if (bat3 > bat3_last) g_snd.bat_conn++;
  else if (bat3 < bat3_last) g_snd.bat_disc++;
  if (bat4 > bat4_last) g_snd.bat_conn++;
  else if (bat4 < bat4_last) g_snd.bat_disc++;
  for (int i = 0; i < NSW; i++) sw_last[i] = get(kSw[i]);
  apu_rap_last = apu_rap;
  vu_test_last = vu_test;
}

static void caps_check() {
  double ch = 0;
  for (int i = 0; i < NCAP; i++) ch = ch + get(kCap[i]) - cap_last[i];
  if (ch != 0) g_snd.panel_cap++;
  for (int i = 0; i < NCAP; i++) cap_last[i] = get(kCap[i]);
}

// lamps
static double gen_on[3];
static void lamps() {
  const double v27L = get(D_elec_bus27_volt_left), v27R = get(D_elec_bus27_volt_right);
  const double lamps_brt = std::fmax((std::fmax(v27R, v27L) - 10) / 18.5, 0.0);
  const double test_btn = get(D_buttons_lamp_test_apu) * std::fmax(v27R - 10 / 18.5, 0.0);   // (sic, xp154)

  const double gpu_brt = std::fmax(get(D_elec_gpu_work) * lamps_brt, test_btn);
  double npk_brt = 0;
  if (get(D_elec_bus115_1_volt) < 110 && get(D_elec_bus115_3_volt) < 110) npk_brt = 1;
  npk_brt = std::fmax(npk_brt * lamps_brt, test_btn);
  const double emerg115_brt = std::fmax(get(D_switchers_eng_emerg_inv115) * (1 - get(D_failures_inv115_fail)), test_btn) * lamps_brt;

  static const D kFreq[3] = {D_elec_gen_1_freq, D_elec_gen_2_freq, D_elec_gen_3_freq};
  static const D kVolt[3] = {D_elec_gen1_volt, D_elec_gen2_volt, D_elec_gen3_volt};
  static const D kRun[3] = {D_elec_gen1_run, D_elec_gen2_run, D_elec_gen3_run};
  static const D kLamp[3] = {D_lights_small_gen_fail_1, D_lights_small_gen_fail_2, D_lights_small_gen_fail_3};
  double gen_brt[3];
  for (int i = 0; i < 3; i++) {
    if (get(kFreq[i]) > 380 && gen_on[i] == 1) gen_on[i] = 0;
    if (get(kVolt[i]) < 100 && gen_on[i] == 0) gen_on[i] = 1;
    gen_brt[i] = std::fmax(std::fmax(gen_on[i], (1 - get(kRun[i]))) * lamps_brt, test_btn);
  }
  const double bus_con_brt = std::fmax(get(D_elec_bus_connected) * lamps_brt, test_btn);
  double left_bat = 0;
  if (get(D_elec_bus27_source_left) > 2) left_bat = std::fmax(get(D_switchers_eng_bat1_on), get(D_switchers_eng_bat3_on));
  left_bat = std::fmax(left_bat * lamps_brt, test_btn);
  double right_bat = 0;
  if (get(D_elec_bus27_source_right) > 2) right_bat = std::fmax(get(D_switchers_eng_bat2_on), get(D_switchers_eng_bat4_on));
  right_bat = std::fmax(right_bat * lamps_brt, test_btn);
  static const D kTherm[4] = {D_elec_bat_therm_1, D_elec_bat_therm_2, D_elec_bat_therm_3, D_elec_bat_therm_4};
  double bat_brt[4];
  for (int i = 0; i < 4; i++) bat_brt[i] = std::fmax((get(kTherm[i]) > 100 ? 1 : 0) * lamps_brt, test_btn);
  const double left_VU = std::fmax(get(D_elec_vu_res_to_L) * lamps_brt * b2i(get(D_elec_bus115_1_volt) > 100), test_btn);
  const double right_VU = std::fmax(get(D_elec_vu_res_to_R) * lamps_brt * b2i(get(D_elec_bus115_3_volt) > 100), test_btn);
  const double L_R = std::fmax(get(D_elec_bus36_src_L) * lamps_brt, test_btn);
  const double R_L = std::fmax(get(D_elec_bus36_src_R) * lamps_brt, test_btn);
  const double pts_1 = std::fmax((1 - get(D_elec_bus36_pts1_work)) * lamps_brt, test_btn);
  const double pts_2 = std::fmax(get(D_elec_bus36_pts2_work) * lamps_brt, test_btn);

  setf(D_lights_small_apu_gen_on, gpu_brt);
  setf(D_lights_small_bus_npk_1, npk_brt);
  setf(D_lights_small_bus_npk_2, npk_brt);
  setf(D_lights_small_emerg_inv_115, emerg115_brt);
  for (int i = 0; i < 3; i++) setf(kLamp[i], gen_brt[i]);
  setf(D_lights_small_bus_connected, bus_con_brt);
  setf(D_lights_small_left_bus_use_bat, left_bat);
  setf(D_lights_small_right_bus_use_bat, right_bat);
  setf(D_lights_small_turn_off_bat_1, bat_brt[0]);
  setf(D_lights_small_turn_off_bat_2, bat_brt[1]);
  setf(D_lights_small_turn_off_bat_3, bat_brt[2]);
  setf(D_lights_small_turn_off_bat_4, bat_brt[3]);
  setf(D_lights_small_vu_on_1, left_VU);
  setf(D_lights_small_vu_on_2, right_VU);
  setf(D_lights_small_left_bus_on_tr2, L_R);
  setf(D_lights_small_right_bus_on_tr1, R_L);
  setf(D_lights_small_pts250_n1, pts_1);
  setf(D_lights_small_pts250_n2, pts_2);
}

static double sim_start_timer = 0;

static void init() {
  passed = 0;
  volt115 = {-120, 0}; freq115 = {-120, 0}; amp115 = {-120, 0}; volt36 = {-120, 0};
  volt27 = {-120, 0}; amp27_1 = {-99, 0}; amp27_2 = {-99, 0};
  volt115_timer = freq115_timer = phase_corr = ampphase_corr = 0;
  v115_sw_last = get(D_switchers_eng_bus115_volt_sel);
  phaseSel_115_last = get(D_switchers_eng_bus115_volt_phase_sel);
  ampSel_115_last = get(D_switchers_eng_bus115_amp_sel);
  ampPhaseSel_115_last = get(D_switchers_eng_bus115_amp_phase_sel);
  amp115_timer = 0;
  volSel_36_last = get(D_switchers_eng_bus36_volt_sel);
  volt36_timer = 0;
  volSel_27_last = get(D_switchers_eng_bus27_volt_sel);
  ampSel_27_1_last = get(D_switchers_eng_bus27_amp1_sel);
  ampSel_27_2_last = get(D_switchers_eng_bus27_amp2_sel);
  volt27_timer = amp27_1_timer = amp27_2_timer = 0;
  for (int i = 0; i < NSW; i++) sw_last[i] = get(kSw[i]);
  apu_rap_last = get(D_simc_gauges_elec_apu_rap_sel);
  vu_test_last = get(D_simc_gauges_elec_vu_res_test);
  for (int i = 0; i < NCAP; i++) cap_last[i] = get(kCap[i]);
  gen_on[0] = gen_on[1] = gen_on[2] = 0;
  sim_start_timer = 0;
}

static void update() {
  passed = dt();
  sim_start_timer = sim_start_timer + passed;
  if (sim_start_timer > 0.3) {
    swichers_check();
    caps_check();
  }
  voltmetr115();
  ampermeter115();
  voltmeter36();
  bus27_gaug();
  // shared cockpit: lamps on the host only (participant gets them synced)
  if (get(D_tu154b2_crew_ismaster) != 1) lamps();
  simsetf("sim/cockpit2/switches/avionics_power_on",
          (get(D_elec_bus27_volt_left) > 13 || get(D_elec_bus27_volt_right) > 13) ? 1 : 0);
}

}  // namespace panel
}  // namespace elec
}  // namespace t154

T154_SYSTEM(elec_panel, 128, ::t154::elec::panel::init, ::t154::elec::panel::update)
