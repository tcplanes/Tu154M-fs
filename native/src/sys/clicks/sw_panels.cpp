// Tu-154M native, CLICKS: switch logic of the xp154 SASL panel modules that reacts to clicked datarefs -
// guards (cap closed -> switch forced to its safe position), knob wraps, press timers, gang switches.
// Sounds of these functions are the SOUNDS stream's (not here); lamps / gauges are the system streams'.
#include "clicks.h"
#include <cmath>

namespace t154 {
namespace clicks {

// sasl panel modules run their switch checks only after their own start timer passed 0.3 s
// (electric / controls / kskv / fuel / fire / engines panels: `if sim_start_timer > 0.3 then ... end`)
static double t_start = 0;

// ---- guard table: cap == 0 -> switch = forced -----------------------------------------------------------------------
struct Guard { const char *cap, *sw; double forced; const char *xp154; bool afterStart; D c, s; };
static Guard G[] = {
  // overhead.lua caps() (every frame)
  {"tu154b2/custom/switchers/ovhd/bkk_contr_cap", "tu154b2/custom/switchers/ovhd/bkk_contr", 0, "sasl/overhead/overhead.lua:451", false},
  {"tu154b2/custom/switchers/ovhd/bkk_on_cap", "tu154b2/custom/switchers/ovhd/bkk_on", 1, "sasl/overhead/overhead.lua:452", false},
  {"tu154b2/custom/switchers/ovhd/sau_stu_cap", "tu154b2/custom/switchers/ovhd/sau_stu_on", 1, "sasl/overhead/overhead.lua:453", false},
  {"tu154b2/custom/switchers/ovhd/pkp_left_cap", "tu154b2/custom/switchers/ovhd/pkp_left_on", 1, "sasl/overhead/overhead.lua:454", false},
  {"tu154b2/custom/switchers/ovhd/pkp_right_cap", "tu154b2/custom/switchers/ovhd/pkp_right_on", 1, "sasl/overhead/overhead.lua:455", false},
  {"tu154b2/custom/switchers/ovhd/mgv_contr_cap", "tu154b2/custom/switchers/ovhd/mgv_contr", 1, "sasl/overhead/overhead.lua:456", false},
  {"tu154b2/custom/switchers/ovhd/emerg_light_cap", "tu154b2/custom/switchers/ovhd/emerg_light_on", 0, "sasl/overhead/overhead.lua:457", false},
  // electric_panel.lua caps_check() (after 0.3 s)
  {"tu154b2/custom/switchers/eng/emerg_inv115_cap", "tu154b2/custom/switchers/eng/emerg_inv115", 0, "sasl/electric_system/electric_panel.lua:876", true},
  {"tu154b2/custom/switchers/eng/pts250_on_cap", "tu154b2/custom/switchers/eng/pts250_on", 0, "sasl/electric_system/electric_panel.lua:877", true},
  {"tu154b2/custom/switchers/eng/pts250_mode_cap", "tu154b2/custom/switchers/eng/pts250_mode", 0, "sasl/electric_system/electric_panel.lua:878", true},
  // light_panel.lua update() (every frame)
  {"tu154b2/custom/lights/landing_light_off_cap", "tu154b2/custom/lights/landing_light_off", 0, "sasl/lights_system/light_panel.lua:325", false},
  // engines_panel.lua check_controls() (after 0.3 s)
  {"tu154b2/custom/switchers/eng/gauges_on_1_cap", "tu154b2/custom/switchers/eng/gauges_on_1", 1, "sasl/engines_system/engines_panel.lua:844", true},
  {"tu154b2/custom/switchers/eng/gauges_on_2_cap", "tu154b2/custom/switchers/eng/gauges_on_2", 1, "sasl/engines_system/engines_panel.lua:845", true},
  {"tu154b2/custom/switchers/eng/gauges_on_3_cap", "tu154b2/custom/switchers/eng/gauges_on_3", 1, "sasl/engines_system/engines_panel.lua:846", true},
  // fuel_panel.lua caps_check() (after 0.3 s)
  {"tu154b2/custom/switchers/fuel/fuel_porc_cap", "tu154b2/custom/switchers/fuel/fuel_porc", 0, "sasl/fuel_system/fuel_panel.lua:614", true},
  // hydro_panel.lua check_switchers() (every frame)
  {"tu154b2/custom/switchers/hydro/connect2to1_cap", "tu154b2/custom/switchers/hydro/connect2to1", 0, "sasl/hydro_system/hydro_panel.lua:250", false},
  // kskv_panel.lua caps_check() (after 0.3 s)
  {"tu154b2/custom/switchers/airbleed/dubler_on_cap", "tu154b2/custom/switchers/airbleed/dubler_on", 0, "sasl/kskv/kskv_panel.lua:743", true},
  {"tu154b2/custom/switchers/airbleed/emerg_decompress_cap", "tu154b2/custom/switchers/airbleed/emerg_decompress", 0, "sasl/kskv/kskv_panel.lua:744", true},
  {"tu154b2/custom/switchers/eng/sard_disable_cap", "tu154b2/custom/switchers/eng/sard_disable", 0, "sasl/kskv/kskv_panel.lua:746", true},
  // controls_panel.lua caps_check() (after 0.3 s)
  {"tu154b2/custom/switchers/nosewheel_turn_cap", "tu154b2/custom/switchers/nosewheel_turn_sel", 0, "sasl/controls/controls_panel.lua:759", true},
  {"tu154b2/custom/controll/contr_force_cap", "tu154b2/custom/controll/contr_force_set", 0, "sasl/controls/controls_panel.lua:760", true},
  {"tu154b2/custom/switchers/gears_retr_lock_cap", "tu154b2/custom/switchers/gears_retr_lock", 0, "sasl/controls/controls_panel.lua:761", true},
  {"tu154b2/custom/switchers/flaps_sel_cap", "tu154b2/custom/switchers/flaps_sel", 0, "sasl/controls/controls_panel.lua:762", true},
  {"tu154b2/custom/switchers/gears_ext_3GS_cap", "tu154b2/custom/switchers/gears_ext_3GS", 0, "sasl/controls/controls_panel.lua:763", true},
  // fire_panel.lua swichers_check() (after 0.3 s)
  {"tu154b2/custom/switchers/eng/fire_buzzer_cap", "tu154b2/custom/switchers/eng/fire_buzzer", 1, "sasl/fire_system/fire_panel.lua:323", true},
  // absu_panel.lua caps() (every frame)
  {"tu154b2/custom/switchers/eng/hydro_circuit_auto_man_cap", "tu154b2/custom/switchers/eng/hydro_circuit_auto_man", 0, "sasl/main_panel/absu/absu_panel.lua:761", false},
  {"tu154b2/custom/switchers/eng/hydro_long_control_cap", "tu154b2/custom/switchers/eng/hydro_long_control", 1, "sasl/main_panel/absu/absu_panel.lua:762", false},
  // absu_ppn.lua update(): cap closed -> SVK test and ABSU test off (`get(cap)==0 and get(sw)>0`, same result)
  {"sim/custom/t154/ppn13_cap", "sim/custom/t154/ppn13_sbk_test", 0, "sasl/main_panel/absu/absu_ppn.lua:112", false},
  {"sim/custom/t154/ppn13_cap", "sim/custom/t154/ppn13_absu_test", 0, "sasl/main_panel/absu/absu_ppn.lua:115", false},
  // T154.zmisc2 m_misc(): fuel buzzer under its cap is on (`if cap < 1 then sw = 1`)
  {"tu154b2/custom/switchers/eng/fuel_buzzer_cap", "tu154b2/custom/switchers/eng/fuel_buzzer", 1, "xtlua/T154.zmisc2/T154.zmisc2.lua:1110", false},
};
static const int NG = sizeof(G) / sizeof(G[0]);
static void guards_init() {
  for (int i = 0; i < NG; i++) {
    G[i].c = dref(G[i].cap);
    G[i].s = dref(G[i].sw);
    note(G[i].sw, "guard", G[i].xp154);
    note(G[i].cap, "guard-cap", G[i].xp154);
  }
}
// xp154: `if cap == 0 then set(sw, v) end` - the fuel buzzer uses `cap < 1`
static void guard_run(const Guard &g) {
  double c = get(g.c);
  bool closed = g.xp154[0] == 'x' ? c < 1 : c == 0;   // zmisc2: simDR_fuel_buzzer_cap < 1
  if (closed && get(g.s) != g.forced) set(g.s, g.forced);
}
static void guards_range(const char *file, bool started) {
  for (int i = 0; i < NG; i++) {
    const Guard &g = G[i];
    // module match by xp154 path prefix
    const char *a = g.xp154, *b = file;
    while (*b && *a == *b) { a++; b++; }
    if (*b) continue;
    if (g.afterStart && !started) continue;
    guard_run(g);
  }
}

// ---- controls_panel.lua caps_check(): BUSTERS cap opens by itself when a booster is off ------------------------------
static D d_busters_cap, d_buster[3], d_busters_cap_new;
// ---- kskv_panel.lua check_switchers(): AIR VALVE both lever drives left / right ---------------------------------------
static D d_av_both, d_av_l, d_av_r;
static double av_both_last = 0;
// ---- kskv_cond.lua update(): hold a mode switch in HOT (2) 5 s -> gang (cabin 1 -> cabin 2; B VVR switch -> all) ------
static D d_cockpit_mode, d_cabin1_mode, d_cabin2_mode, d_left_sys_mode, d_right_sys_mode, d_vvr1, d_vvr2;
static D d_bus27l, d_bus27r;
static double vvr_hold_timer = 0, cabin_hold_timer = 0;
// ---- absu_panel.lua switchers(): pitch wheel turns while its rocker is held; turn handle detent ----------------------
static D d_pitch_wheel, d_pitch_wheel_dir, d_turn_handle;
// ---- absu_ppn.lua update(): PPN-13 test buttons held 1 s -> POL / SEARCH --------------------------------------------
static D d_ppn_t1, d_ppn_t2, d_ppn_t3, d_ppn_start, d_ppn_pol, d_ppn_search, d_ppn_search_go;
static double pol_timer = 0, search_timer = 0, search_run = 0;
// ---- msrp_panel.lua check_controls(): date / route digit wheels wrap 0..9 -------------------------------------------
static const char *MSRP[] = {"msrp_date_ten", "msrp_date_one", "msrp_month_ten", "msrp_month_one", "msrp_year_ten",
                             "msrp_year_one", "msrp_route_hun", "msrp_route_ten", "msrp_route_one"};
static D d_msrp[9];
// ---- pnp.lua (x2: captain _L, copilot _R from main_panel.lua): course knob -> course, helper course wrap ----------------
struct Pnp {
  const char *side;
  const char *bus36_n, *tks_n, *fail_xp;   // per instance (pnp.lua:84 / main_panel.lua:128 overrides)
  D obs, knob, helper, bus27, bus36, tks_on;
  double knob_last;
};
static Pnp PNP[2] = {
    {"L", "tu154b2/custom/elec/bus36_volt_pts250_2", "tu154b2/custom/switchers/ovhd/tks_on_1", "sim/operation/failures/rel_ss_dgy"},
    {"R", "tu154b2/custom/elec/bus36_volt_right", "tu154b2/custom/switchers/ovhd/tks_on_2", "sim/operation/failures/rel_cop_dgy"}};
// ---- course_mp.lua (x2, radio.lua): KURS-MP frequency knobs wrap -10..26 ----------------------------------------------
static D d_nav_knob[2][2];
// ---- nvu_panel.lua update(): map angle 0..360 ----------------------------------------------------------------------
static D d_map_angle;
// ---- ark15.lua (x2, radio.lua): frequency disks -> ADF frequency -------------------------------------------------------
struct Ark {
  int n;
  const char *xp_left, *xp_right;
  D hundr[2], tens[2], ones[2];
  bool disks_set;
  bool master_last;
};
static Ark ARK[2] = {{1, "sim/cockpit2/radios/actuators/adf1_left_frequency_hz", "sim/cockpit2/radios/actuators/adf1_right_frequency_hz"},
                     {2, "sim/cockpit2/radios/actuators/adf2_left_frequency_hz", "sim/cockpit2/radios/actuators/adf2_right_frequency_hz"}};

static char nbuf[64][96];
static int nb = 0;
static const char *fmt(const char *a, const char *b, const char *c = "") {
  char *o = nbuf[nb++ & 63];
  int k = 0;
  for (const char *p = a; *p && k < 95; p++) o[k++] = *p;
  for (const char *p = b; *p && k < 95; p++) o[k++] = *p;
  for (const char *p = c; *p && k < 95; p++) o[k++] = *p;
  o[k] = 0;
  return o;
}
// names must outlive note(): keep the built ones in a static pool
static char pool[8192];
static int poolN = 0;
static const char *keep(const char *s) {
  int n = 0;
  while (s[n]) n++;
  if (poolN + n + 1 > (int)sizeof(pool)) return "?";
  char *o = pool + poolN;
  for (int i = 0; i <= n; i++) o[i] = s[i];
  poolN += n + 1;
  return o;
}

static void init() {
  t_start = 0;
  guards_init();
  d_busters_cap = dref("tu154b2/custom/switchers/console/busters_cap");
  d_busters_cap_new = dref("sim/custom/switchers/console/busters_cap_new");
  d_buster[0] = dref("tu154b2/custom/switchers/console/buster_on_1");
  d_buster[1] = dref("tu154b2/custom/switchers/console/buster_on_2");
  d_buster[2] = dref("tu154b2/custom/switchers/console/buster_on_3");
  note("tu154b2/custom/switchers/console/busters_cap", "guard-auto-open", "sasl/controls/controls_panel.lua:633");
  note("sim/custom/switchers/console/busters_cap_new", "guard-auto-open(anim)", "xtlua/T154.zmisc/T154.zmisc.lua:1095");

  d_av_both = dref("tu154b2/custom/switchers/airbleed/air_valve_both");
  d_av_l = dref("tu154b2/custom/switchers/airbleed/air_valve_left");
  d_av_r = dref("tu154b2/custom/switchers/airbleed/air_valve_right");
  av_both_last = get(d_av_both);
  note("tu154b2/custom/switchers/airbleed/air_valve_both", "gang", "sasl/kskv/kskv_panel.lua:681");
  note("tu154b2/custom/switchers/airbleed/air_valve_left", "gang", "sasl/kskv/kskv_panel.lua:685");
  note("tu154b2/custom/switchers/airbleed/air_valve_right", "gang", "sasl/kskv/kskv_panel.lua:686");

  d_cockpit_mode = dref("tu154b2/custom/switchers/airbleed/cockpit_mode_set");
  d_cabin1_mode = dref("tu154b2/custom/switchers/airbleed/cabin1_mode_set");
  d_cabin2_mode = dref("tu154b2/custom/switchers/airbleed/cabin2_mode_set");
  d_left_sys_mode = dref("tu154b2/custom/switchers/airbleed/left_sys_mode_set");
  d_right_sys_mode = dref("tu154b2/custom/switchers/airbleed/right_sys_mode_set");
  d_vvr1 = dref("sim/custom/b2/vvr_1");
  d_vvr2 = dref("sim/custom/b2/vvr_2");
  d_bus27l = dref("tu154b2/custom/elec/bus27_volt_left");
  d_bus27r = dref("tu154b2/custom/elec/bus27_volt_right");
  vvr_hold_timer = cabin_hold_timer = 0;
  {
    static const char *const KS[] = {"tu154b2/custom/switchers/airbleed/cockpit_mode_set", "tu154b2/custom/switchers/airbleed/cabin1_mode_set",
                        "tu154b2/custom/switchers/airbleed/cabin2_mode_set", "tu154b2/custom/switchers/airbleed/left_sys_mode_set",
                        "tu154b2/custom/switchers/airbleed/right_sys_mode_set"};
    for (const char *n : KS) note(n, "hold-gang", "sasl/kskv/kskv_cond.lua:311");
  }

  d_pitch_wheel = dref("tu154b2/custom/switchers/console/absu_pitch_wheel");
  d_pitch_wheel_dir = dref("tu154b2/custom/switchers/console/absu_pitch_wheel_dir");
  d_turn_handle = dref("tu154b2/custom/switchers/console/absu_turn_handle");
  note("tu154b2/custom/switchers/console/absu_pitch_wheel_dir", "rocker->wheel", "sasl/main_panel/absu/absu_panel.lua:675");
  note("tu154b2/custom/switchers/console/absu_turn_handle", "detent", "sasl/main_panel/absu/absu_panel.lua:685");

  d_ppn_t1 = dref("sim/custom/t154/ppn13_t1");
  d_ppn_t2 = dref("sim/custom/t154/ppn13_t2");
  d_ppn_t3 = dref("sim/custom/t154/ppn13_t3");
  d_ppn_start = dref("sim/custom/t154/ppn13_pusk");
  d_ppn_pol = dref("sim/custom/t154/ppn13_pol");
  d_ppn_search = dref("sim/custom/t154/ppn13_search");
  d_ppn_search_go = dref("tu154b2/custom/absu/ppn_search_delay");
  pol_timer = search_timer = search_run = 0;
  {
    static const char *const PS[] = {"sim/custom/t154/ppn13_t1", "sim/custom/t154/ppn13_t2", "sim/custom/t154/ppn13_t3", "sim/custom/t154/ppn13_pusk",
                        "sim/custom/t154/ppn13_pol", "sim/custom/t154/ppn13_search"};
    for (const char *n : PS) note(n, "press-timer", "sasl/main_panel/absu/absu_ppn.lua:80");
  }

  for (int i = 0; i < 9; i++) {
    const char *n = keep(fmt("tu154b2/custom/switchers/eng/", MSRP[i]));
    d_msrp[i] = dref(n);
    note(n, "wrap0..9", "sasl/msrp/msrp_panel.lua:343");
  }

  for (int s = 0; s < 2; s++) {
    Pnp &p = PNP[s];
    p.obs = dref(keep(fmt("tu154b2/custom/gauges/compas/pkp_obs_set_", p.side)));
    const char *kn = keep(fmt("tu154b2/custom/gauges/compas/pkp_obs_knob_", p.side));
    const char *hc = keep(fmt("tu154b2/custom/gauges/compas/pkp_helper_course_", p.side));
    p.knob = dref(kn);
    p.helper = dref(hc);
    p.knob_last = 0;   // pnp.lua: local obs_knob_last = 0
    note(kn, "knob->course(wrap360)", "sasl/main_panel/pnp.lua:478");
    note(hc, "wrap360", "sasl/main_panel/pnp.lua:520");
  }
  // pnp.lua:171 power: bus27 > 13, bus36 > 30, tks_on == 1, fail_ga < 6
  for (int s = 0; s < 2; s++) {
    PNP[s].bus27 = dref("tu154b2/custom/elec/bus27_volt_left");
    PNP[s].bus36 = dref(PNP[s].bus36_n);
    PNP[s].tks_on = dref(PNP[s].tks_n);
  }

  for (int s = 0; s < 2; s++) {
    const char *l = keep(fmt("tu154b2/custom/rotary/ovhd/nav_", s == 0 ? "1" : "2", "_left"));
    const char *r = keep(fmt("tu154b2/custom/rotary/ovhd/nav_", s == 0 ? "1" : "2", "_right"));
    d_nav_knob[s][0] = dref(l);
    d_nav_knob[s][1] = dref(r);
    note(l, "wrap-10..26", "sasl/main_panel/radio/course_mp.lua:226");
    note(r, "wrap-10..26", "sasl/main_panel/radio/course_mp.lua:226");
  }
  d_map_angle = dref("tu154b2/custom/gauges/console/map_angle");
  note("tu154b2/custom/gauges/console/map_angle", "wrap0..360", "sasl/main_panel/nvu/nvu_panel.lua:664");

  for (int a = 0; a < 2; a++) {
    Ark &k = ARK[a];
    const char *n = a == 0 ? "1" : "2";
    const char *side[2] = {"_left", "_right"};
    for (int s = 0; s < 2; s++) {
      const char *h = keep(fmt("tu154b2/custom/switchers/ovhd/ark_", n, s == 0 ? "_hundr_left" : "_hundr_right"));
      const char *t = keep(fmt("tu154b2/custom/switchers/ovhd/ark_", n, s == 0 ? "_tens_left" : "_tens_right"));
      const char *o = keep(fmt("tu154b2/custom/switchers/ovhd/ark_", n, s == 0 ? "_ones_left" : "_ones_right"));
      (void)side;
      k.hundr[s] = dref(h);
      k.tens[s] = dref(t);
      k.ones[s] = dref(o);
      note(h, "wrap1..17->adf", "sasl/main_panel/radio/ark15.lua:400");
      note(t, "disk->adf", "sasl/main_panel/radio/ark15.lua:412");
      note(o, "wrap0..9->adf", "sasl/main_panel/radio/ark15.lua:416");
    }
    k.disks_set = false;
    k.master_last = true;
  }
}

static void ark_update(Ark &k) {
  const bool MASTER = !participant();
  // limit frequencies (ark15.lua:345)
  double fr[2] = {sim(k.xp_left), sim(k.xp_right)};
  const char *xp[2] = {k.xp_left, k.xp_right};
  for (int s = 0; s < 2; s++) {
    if (fr[s] > 1799) { sim_set(xp[s], 1799); fr[s] = 1799; }
    if (fr[s] < 100) { sim_set(xp[s], 100); fr[s] = 100; }
  }
  if (!k.disks_set || k.master_last != MASTER) {
    for (int s = 0; s < 2; s++) {
      double h = std::floor(fr[s] / 100);
      double d = std::floor(fr[s] / 10) - h * 10;
      double o = fr[s] - h * 100 - d * 10;
      if (d == 0) d = 10;
      set(k.hundr[s], h);
      set(k.tens[s], d);
      set(k.ones[s], o);
    }
    k.disks_set = true;
  }
  k.master_last = MASTER;
  for (int s = 0; s < 2; s++) {
    double f100 = get(k.hundr[s]);
    while (f100 > 17) { f100 -= 17; set(k.hundr[s], f100); }
    while (f100 < 1) { f100 += 17; set(k.hundr[s], f100); }
    double f10 = get(k.tens[s]);
    if (f10 == 10) f10 = 0;
    double f1 = get(k.ones[s]);
    while (f1 > 9) { f1 -= 10; set(k.ones[s], f1); }
    while (f1 < 0) { f1 += 10; set(k.ones[s], f1); }
    if (MASTER) sim_set(xp[s], f100 * 100 + f10 * 10 + f1);
  }
}

static void pnp_update(Pnp &p) {
  bool power = get(p.bus27) > 13 && get(p.bus36) > 30 && get(p.tks_on) == 1 && sim(p.fail_xp) < 6;
  double kn = get(p.knob);
  while (kn > 360) kn -= 360;
  while (kn < 0) kn += 360;
  double diff = kn - p.knob_last;
  p.knob_last = kn;
  double obs_now = get(p.obs);
  if (std::fabs(diff) < 50) obs_now += diff;
  while (obs_now > 360) obs_now -= 360;
  while (obs_now < 0) obs_now += 360;
  if (!participant()) {
    double zk = get(p.helper);
    while (zk > 360) zk -= 360;
    while (zk < 0) zk += 360;
    if (power) set(p.helper, zk);
    set(p.obs, std::floor(obs_now + 0.4));
    set(p.knob, kn);
  }
}

static void update(double dt) {
  t_start += dt;
  const bool started = t_start > 0.3;

  // ---- main_panel: absu_panel switchers() + caps(), absu_ppn, pnp x2, nvu_panel, radio (course_mp x2, ark15 x2)
  {
    double wheel = get(d_pitch_wheel) + get(d_pitch_wheel_dir) * dt * 10;
    while (wheel > 20) wheel -= 20;
    while (wheel < -20) wheel += 20;
    set(d_pitch_wheel, wheel);
    if (std::fabs(get(d_turn_handle)) <= 1) set(d_turn_handle, 0);
  }
  guards_range("sasl/main_panel/absu/absu_panel.lua", started);
  {
    bool isvr = sim("sim/graphics/VR/enabled") != 0;
    double t = get(d_ppn_t1) + get(d_ppn_t2) + get(d_ppn_t3);
    if (t > 0 && !isvr) pol_timer += dt;
    else if (t == 0 && pol_timer > 0) { pol_timer = 0; set(d_ppn_pol, 0); }
    if (get(d_ppn_start) > 0 && !isvr) search_timer += dt;
    else if (get(d_ppn_start) == 0 && search_timer > 0) { search_timer = 0; set(d_ppn_search, 0); }
    if (pol_timer > 1) set(d_ppn_pol, 1);
    if (search_timer > 1) set(d_ppn_search, 1);
    if (get(d_ppn_search) > 0) {
      if (search_run < 0.05) search_run += dt;
      else { search_run = 1; set(d_ppn_search_go, 1); }
    } else {
      if (get(d_ppn_search_go) > 0) set(d_ppn_search_go, 0);
      search_run = 0;
    }
  }
  guards_range("sasl/main_panel/absu/absu_ppn.lua", started);
  // COORD 03/12: pnp knob->course is owned by sys/inst/pnp.cpp (port of pnp.lua); running it here too applied every
  // course-knob step twice (HSI course -15 -> -30)
  (void)pnp_update;
  {
    double a = get(d_map_angle);
    while (a > 360) a -= 360;
    while (a < 0) a += 360;
    set(d_map_angle, a);
  }
  for (int s = 0; s < 2; s++)
    for (int k = 0; k < 2; k++) {
      double v = get(d_nav_knob[s][k]);
      while (v > 26) v -= 36;
      while (v < -10) v += 36;
      set(d_nav_knob[s][k], v);
    }
  ark_update(ARK[0]);
  ark_update(ARK[1]);

  // ---- overhead caps(), electric caps_check(), lights, engines, fuel, hydro
  guards_range("sasl/overhead/overhead.lua", started);
  guards_range("sasl/electric_system/electric_panel.lua", started);
  guards_range("sasl/lights_system/light_panel.lua", started);
  guards_range("sasl/engines_system/engines_panel.lua", started);
  guards_range("sasl/fuel_system/fuel_panel.lua", started);
  guards_range("sasl/hydro_system/hydro_panel.lua", started);

  // ---- kskv: kskv_cond hold-gang, kskv_panel check_switchers (air valve both) + caps_check
  {
    bool power_L = get(d_bus27l) > 13, power_R = get(d_bus27r) > 13;
    bool isvr = sim("sim/graphics/VR/enabled") != 0;
    if (power_L) {
      if (get(d_vvr1) == 2) vvr_hold_timer += dt;
      else {
        if (vvr_hold_timer > 5) {
          set(d_left_sys_mode, 0);
          set(d_right_sys_mode, 0);
          set(d_vvr2, 0);
          if (!isvr) { set(d_cockpit_mode, 0); set(d_cabin1_mode, 0); set(d_cabin2_mode, 0); }
        }
        vvr_hold_timer = 0;
      }
    }
    if (power_R) {
      if (vvr_hold_timer > 5) {
        set(d_left_sys_mode, 2);
        set(d_right_sys_mode, 2);
        set(d_vvr2, 2);
        if (!isvr) { set(d_cockpit_mode, 2); set(d_cabin1_mode, 2); set(d_cabin2_mode, 2); }
      }
      if (cabin_hold_timer > 5) set(d_cabin2_mode, 2);
    }
    if (get(d_cabin1_mode) == 2) cabin_hold_timer += dt;
    else {
      if (cabin_hold_timer > 5) set(d_cabin2_mode, 0);
      cabin_hold_timer = 0;
    }
  }
  if (started) {
    double b = get(d_av_both);
    if (b == 1) { set(d_av_l, 1); set(d_av_r, 1); }
    else if (b == -1) { set(d_av_l, -1); set(d_av_r, -1); }
    else if (av_both_last != b && b == 0) { set(d_av_l, 0); set(d_av_r, 0); }
    av_both_last = b;
  }
  guards_range("sasl/kskv/kskv_panel.lua", started);

  // ---- controls caps_check(), fire, msrp
  if (started && get(d_busters_cap) == 0 && get(d_buster[0]) * get(d_buster[1]) * get(d_buster[2]) == 0) set(d_busters_cap, 1);
  guards_range("sasl/controls/controls_panel.lua", started);
  guards_range("sasl/fire_system/fire_panel.lua", started);
  for (int i = 0; i < 9; i++) {
    double v = get(d_msrp[i]);
    while (v > 9) v -= 10;
    while (v < 0) v += 10;
    set(d_msrp[i], v);
  }

  // XTLua zmisc misc() BUSTERS cap and zmisc2 m_misc() fuel buzzer: src/sys/xt (XTLua order); the zmisc2 guard row
  // above stays for its notes only
}

CLICKS_PART(sw_panels, 20, init, update)

}  // namespace clicks
}  // namespace t154
