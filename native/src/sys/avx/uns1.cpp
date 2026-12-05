// Tu-154M native, AVX: port of the logic of xp154 main_panel/uns1/uns1.lua - the UNS-1 system: page registration,
// key routing (clicks::uns_key_queue -> fms_press), power / sensors per FMS, the frame (LNAV / VNAV / perf /
// datalink / persistence), FMS2 (Tu-154M) frame + pair state, navigation source lamps and the CDU views for GFX.
// Not here (other owners / no MSFS counterpart): key press animation, popup toggles and the NAV SOURCE guard (CLICKS
// cmd_avionics.cpp), popups / bezels / screen caches / LCD+glass drawing (GFX), the X-Plane aircraft menu and CDU look
// file (the look is the dataref D_uns_cdu_black), Cockpit Sync / CrewSC (no shared cockpit in MSFS).
// uns_fms/uns_core.lua (cockpit v1 X-Plane-FMS face) has no object in xp154: its key commands (tu154/uns/key/<K>) are
// routed onto the UNS-1 keys (unit 1 / 2) so a binding to them still works.
#include "uns_pg.h"
#include "avx_screens.h"
#include "../clicks/clicks_state.h"
namespace t154 { namespace misc { namespace radio_msfs { double com_name_unit(int unit, double real_khz); double com_real(double name_khz); void com_tuned(int unit, double name_khz); } } }

namespace t154 {
namespace avx {
namespace uns {

Settings SETTINGS;
Radio RADIO;
Ap AP;
double SIM_RUN_TIME = 0;
double os_clock() { return SIM_RUN_TIME; }

void pages_register_1(); void pages_register_2(); void pages_register_3();
void pages2_register_a(); void pages2_register_b(); void tune_register(); void pilot_register(); void sw_register();
void fms2_register(); void sw1002_register_a(); void sw1002_register_b();
void build_cdu_view(View &v);
bool msg_flashing(); bool msg_blink_on();
void mfd_update(double dt); void mfd_off(); void mfd_init();   // uns_mfd.cpp

// ---------------------------------------------------------------- sensors / power
static const SimRef s_lat{"sim/flightmodel/position/latitude", -1}, s_lon{"sim/flightmodel/position/longitude", -1};
static const SimRef s_alt{"sim/cockpit2/gauges/indicators/altitude_ft_pilot", -1}, s_alt_c{"sim/cockpit2/gauges/indicators/altitude_ft_copilot", -1};
static const SimRef s_baro_p{"sim/cockpit2/gauges/actuators/barometer_setting_in_hg_pilot", -1}, s_baro_c{"sim/cockpit2/gauges/actuators/barometer_setting_in_hg_copilot", -1};
static const SimRef s_palt{"sim/flightmodel2/position/pressure_altitude", -1};
static const SimRef s_gs{"sim/flightmodel/position/groundspeed", -1}, s_hpath{"sim/flightmodel/position/hpath", -1};
static const SimRef s_tpsi{"sim/flightmodel/position/true_psi", -1}, s_mpsi{"sim/flightmodel/position/mag_psi", -1};
static const SimRef s_tas{"sim/flightmodel/position/true_airspeed", -1}, s_mach{"sim/flightmodel/misc/machno", -1};
static const SimRef s_gnd{"sim/flightmodel/failures/onground_any", -1};
static const SimRef s_wdir{"sim/cockpit2/gauges/indicators/wind_heading_deg_mag", -1}, s_wspd{"sim/cockpit2/gauges/indicators/wind_speed_kts", -1};
static const SimRef s_sat{"sim/cockpit2/temperature/outside_air_temp_degc", -1}, s_fob{"sim/flightmodel/weight/m_fuel_total", -1};
static const SimRef s_ff[3] = {{"sim/cockpit2/engine/indicators/fuel_flow_kg_sec", 0}, {"sim/cockpit2/engine/indicators/fuel_flow_kg_sec", 1}, {"sim/cockpit2/engine/indicators/fuel_flow_kg_sec", 2}};
static const SimRef s_gw{"sim/flightmodel/weight/m_total", -1}, s_zulu{"sim/time/zulu_time_sec", -1};
static const SimRef s_runt{"sim/time/total_running_time_sec", -1};
static const SimRef r_nav1{"sim/cockpit2/radios/actuators/nav1_frequency_hz", -1}, r_nav2{"sim/cockpit2/radios/actuators/nav2_frequency_hz", -1};
static const SimRef r_adf1{"sim/cockpit2/radios/actuators/adf1_frequency_hz", -1}, r_adf2{"sim/cockpit2/radios/actuators/adf2_frequency_hz", -1};
static const SimRef r_com1{"sim/cockpit2/radios/actuators/com1_frequency_hz_833", -1}, r_com2{"sim/cockpit2/radios/actuators/com2_frequency_hz_833", -1};
static const SimRef r_xpdr{"sim/cockpit2/radios/actuators/transponder_code", -1};

// the Tu-154's own altimeters do not set X-Plane's pilot barometer: barometric altitude from the first instrument with
// a sane setting, else the pressure altitude
static double baro_alt() {
  double bp = s_baro_p.get(); if (bp > 25 && bp < 33) return s_alt.get();
  double bc = s_baro_c.get(); if (bc > 25 && bc < 33) return s_alt_c.get();
  return s_palt.get();
}
static void read_sensors() {
  POS.lat = s_lat.get(); POS.lon = s_lon.get();
  POS.alt = baro_alt();
  POS.gs = s_gs.get() * 1.943844;
  POS.trk = s_hpath.get();
  double tp = s_tpsi.get(), mp = s_mpsi.get();
  POS.magvar = norm180(tp - mp);
  POS.magvar_auto = POS.magvar;
  if (has(SETTINGS.man_var)) POS.magvar = SETTINGS.man_var;   // DATA 4/4 manual variation
  POS.hdg_mag = norm360(mp);
  if (has(SETTINGS.man_hdg)) POS.hdg_mag = SETTINGS.man_hdg;  // DATA 4/4 manual heading
  if (POS.gs < 5) POS.trk = tp;
  POS.trk_mag = norm360(POS.trk - POS.magvar);
  POS.tas = s_tas.get() * 1.943844;
  POS.mach = s_mach.get();
  POS.on_ground = s_gnd.get() == 1;
  POS.wind_dir = norm360(s_wdir.get() + POS.magvar);   // true
  POS.wind_spd = s_wspd.get();
  POS.sat = s_sat.get();
  POS.fob = s_fob.get();
  double tot = 0;
  for (int e = 0; e < 3; e++) {
    double v = s_ff[e].get() * 3600;
    POS.ffs[e] = v;
    if (has(FUELD.ff_man[e])) v = FUELD.ff_man[e];
    POS.ffe[e] = v; tot += v;
  }
  POS.ff = tot;
  POS.gw = s_gw.get();
  POS.zulu = s_zulu.get();
  POS.valid = PWR.on && PWR.boot_t >= 3;
  RADIO.nav1 = r_nav1.get(); RADIO.nav2 = r_nav2.get(); RADIO.adf1 = r_adf1.get(); RADIO.adf2 = r_adf2.get();
  RADIO.com1 = misc::radio_msfs::com_name_unit(0, r_com1.get()); RADIO.com2 = misc::radio_msfs::com_name_unit(1, r_com2.get()); RADIO.xpdr = r_xpdr.get();
  AP.sns = get(D_switchers_nav_select) == 1;
  AP.roll_mode = get(D_absu_roll_sub_mode);
}
// FMS1 on the right 27 V bus, FMS2 (Tu-154M) on the left one; both through the SNS switch
static void power_update(double dt) {
  PWR.has_power = get(D_switchers_ovhd_kln_on) == 1 && get(FMS_ID == 2 ? D_elec_bus27_volt_left : D_elec_bus27_volt_right) > 13;
  bool was = PWR.on;
  PWR.on = PWR.has_power && !PWR.user_off;
  if (PWR.on && !was) {
    // the CDU comes up before the FMC: ~5.5 s CDU DATA BUS FAIL, then the power-up self test (user 2026-11-10)
    PWR.boot_t = -FMC_BUS_DELAY; PWR.state = "BOOT";
    UI.sub = 1; UI.cur = ""; UI.buf = ""; UI.nstack = 0;
    double z = s_zulu.get();
    double off = has(PWR.off_z) ? lua_mod(z - PWR.off_z, 86400) : NIL;
    if (has(off) && off < 8 * 3600 && FPL.n > 0 && PWR.accepted) {
      // resume: STANDBY RESUME after OFF/STBY, POWER FAIL after a power interruption
      PWR.resume_kind = PWR.off_reason == "STBY" ? "STBY" : "POWER"; PWR.off_time = off;
      UI.page = "STBY";
    } else { PWR.accepted = false; UI.page = "INIT"; }
    dlog(1, "FMS power on (%s)", UI.page.c());
  } else if (!PWR.on && was) {
    PWR.off_z = s_zulu.get(); PWR.off_reason = PWR.user_off ? "STBY" : "POWER";
    PWR.state = "OFF"; dlog(1, "FMS power off (%s)", PWR.user_off ? "standby" : "no power");
    if (!PWR.has_power) PWR.user_off = false;
  }
  if (PWR.on) { PWR.boot_t += dt; if (PWR.boot_t >= 3) PWR.state = "ON"; }
  set(CUR->u_power, PWR.on ? 1 : 0);
  dbg_set(24, POS.valid ? 1 : 0); dbg_set(25, PWR.on ? 1 : 0);
}

// ---------------------------------------------------------------- frame
static bool loaded = false, was_active = false;
static void late_init() {
  loaded = true;
  load_saved();
  VN.tgt_vs = -SETTINGS.def_vs; VN.fpa = SETTINGS.def_fpa;
  dl_init();
  dlog(1, "UNS-1 module started; show_gns=%d", (int)get(D_anim_show_gns));
}
static void frame(double dt) {
  if (!loaded) late_init();
  bool f1 = FMS_ID != 2;   // FMS2 runs this same frame in its own context: no MFD / datalink / save
  dbg_set(15, navdb::idx_ready() ? 1 : 0);
  bool active = get(D_anim_show_gns) == 4;
  if (!f1) { if (!active) { set(CUR->u_power, 0); PWR.on = false; return; } }
  else if (active != was_active) {
    dlog(1, "UNS-1 %s", active ? "installed (show_gns 4)" : "not installed");
    was_active = active;
    if (!active) { set(CUR->u_power, 0); PWR.on = false; mfd_off(); }
  }
  if (!active) return;
  power_update(dt);
  read_sensors();
  pos_bias_apply();   // manual FMS position update (DEFINE POS)
  if (f1) { FmsWith w(mfd_src_id()); mfd_update(dt); }
  fms_inst_tick(dt);
  if (POS.valid && !LN.to_it && !LN.dr && LN.mode != "HDG" && FPL.n > 1 && PWR.accepted) {
    LN.relink_t += dt;
    if (LN.relink_t > 2) { LN.relink_t = 0; lnav_autolink("periodic"); }
  }
  lnav_update(dt);
  appr_update();
  vnav_update(dt);
  perf_update(dt);
  if (f1) dl_update(dt);
  if (!UI.err.empty()) { UI.err_t -= dt; if (UI.err_t <= 0) UI.err = ""; }
  // panel MSG lamp: flashes slowly while a message is unread
  bool mn = msg_new_count() > 0;
  set(CUR->u_msg, (mn && (!msg_flashing() || msg_blink_on())) ? 1 : 0);
  if (f1) { save_tick(dt); fms2_save_tick(dt); }
}

// ---------------------------------------------------------------- keys (clicks::uns_key_queue)
// uns_core.lua v1 key names -> UNS-1 key names
static const char *v1_key(const char *k) {
  static const char *const MAP[][2] = {{"DATA", "data"}, {"NAV", "nav"}, {"VNAV", "vnav"}, {"DTO", "dto"}, {"LIST", "list"}, {"PREV", "prev"},
    {"FPL", "fpl"}, {"PERF", "perf"}, {"TUNE", "tune"}, {"MENU", "menu"}, {"NEXT", "next"}, {"BACK", "back"}, {"DOT", "dot"},
    {"SLASH", "slash"}, {"ENTER", "enter"}};
  for (auto &m : MAP) if (streq(k, m[0])) return m[1];
  static char b[12];
  if (k[0] && !k[1] && ((k[0] >= 'A' && k[0] <= 'Z') || (k[0] >= '0' && k[0] <= '9'))) { std::snprintf(b, sizeof b, "key_%c", k[0]); return b; }
  if ((k[0] == 'L' || k[0] == 'R') && k[1] >= '1' && k[1] <= '5' && !k[2]) { std::snprintf(b, sizeof b, "lsk_%c%c", k[0] == 'L' ? 'l' : 'r', k[1]); return b; }
  return nullptr;   // HOLD, DEL, L6 / R6: no UNS-1 key
}
static int g_key_dirty[2] = {0, 0};
static void keys_process() {
  const clicks::UnsKey *q = nullptr;
  int n = clicks::uns_key_queue(&q);
  if (n <= 0) return;
  bool on = get(D_anim_show_gns) == 4;
  for (int i = 0; i < n; i++) {
    int unit = q[i].unit == 2 ? 2 : 1;
    if (!on || (unit == 2 && !FMS2_ON)) continue;
    const char *name = q[i].v1 ? v1_key(q[i].name) : q[i].name;
    if (!name) continue;
    char nm[12]; std::snprintf(nm, sizeof nm, "%s", name);
    fms_press(unit, nm);
    g_key_dirty[unit - 1] = 1;
  }
  clicks::uns_key_consume(n);
}

// ---------------------------------------------------------------- CDU views for GFX
static View g_view[2];
static int g_serial[2] = {0, 0};
static double g_view_t[2] = {-1, -1};
static const double VIEW_HZ = 15;   // xp154 screen cache: CDUs re-rendered at 15 Hz
static void views_update() {
  bool on = get(D_anim_show_gns) == 4;
  for (int u = 1; u <= (FMS2_ON ? 2 : 1); u++) {
    double t = SIM_RUN_TIME;
    if (!g_key_dirty[u - 1] && g_view_t[u - 1] >= 0 && t - g_view_t[u - 1] < 1 / VIEW_HZ && t >= g_view_t[u - 1]) continue;
    g_view_t[u - 1] = t; g_key_dirty[u - 1] = 0;
    FmsWith w(u);
    if (on) build_cdu_view(g_view[u - 1]); else g_view[u - 1].clear();
    g_serial[u - 1]++;
  }
}

// ---------------------------------------------------------------- system
static void init() {
  pages_register_1(); pages_register_2(); pages_register_3();
  pages2_register_a(); pages2_register_b();
  tune_register(); pilot_register(); sw_register(); fms2_register();
  sw1002_register_a(); sw1002_register_b();
  mfd_init();
  g_view[0].clear(); g_view[1].clear();
}
static void update() {
  double dt = get(D_time_frame_time);
  if (!(dt > 0)) dt = 0;
  SIM_RUN_TIME = s_runt.get();
  keys_process();
  { FmsWith w(1);
    bool had_load = PWR.swl;
    frame(dt);
    sw_tick(dt);
    fms_sw_check(had_load);
  }
  if (FMS2_ON) {
    { FmsWith w(2);
      bool had2 = PWR.swl;
      frame(dt);
      sw_tick(dt);
      fms_sw_check(had2);
      fms_page_check();
      bool mn = msg_new_count() > 0;
      set(CUR->u_msg, (PWR.on && mn && (!msg_flashing() || msg_blink_on())) ? 1 : 0);
    }
    fms_pair_tick(dt);
    if (get(D_anim_show_gns) == 4) { FmsWith w(fms_nav_id()); fms_nav_outputs_off(); }
    // green lamps next to the NAV SOURCE selector (27 V left): the selected one blinks at 1 Hz while an uplink is unread
    double ns = get(D_uns_nav_src);
    double pw = get(D_elec_bus27_volt_left) > 13 ? 1 : 0;
    if (pw == 1) for (int i = 0; i < DL.ninbox; i++) if (DL.inbox[i].new_ && DL.inbox[i].dir != "DN") { if (lua_mod(SIM_RUN_TIME, 1.0) >= 0.5) pw = 0; break; }
    seta(DA_uns_nav_src_lamp, 0, ns == 0 ? pw : 0);
    seta(DA_uns_nav_src_lamp, 1, ns == 1 ? pw : 0);
  }
  dbg_flush();
  views_update();
}

}  // namespace uns

const uns::View &uns_cdu_view(int unit) { return uns::g_view[unit == 2 ? 1 : 0]; }
int uns_cdu_serial(int unit) { return uns::g_serial[unit == 2 ? 1 : 0]; }

}  // namespace avx
}  // namespace t154

T154_SYSTEM(uns1, ::t154::avx::ORD_UNS1, ::t154::avx::uns::init, ::t154::avx::uns::update)
