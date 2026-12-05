// Tu-154M native, INST: port of xp154 main_panel/misc_lamps.lua. Front panel warning lamps: DH, T/O NOT READY,
// FUEL < 2500, SPEED HIGH (+ speaker), MSG/WPT, damper, NO RESERVE C/G, SSO, steward call.
// The GTN750 ETA comes from the TDS GTNXi plugin dataref (sasl.findDataRef) in xp154. No TDS exists in MSFS, so that
// lookup always fails and eta = 0, exactly as in xp154 when the plugin is absent.
#include "inst.h"
#include <algorithm>
namespace t154 { namespace inst { namespace misc_lamps {

static const SimRef spd_brk_L = XPI("sim/flightmodel2/wing/speedbrake1_deg", 0), spd_brk_R = XPI("sim/flightmodel2/wing/speedbrake1_deg", 1),
                    slats = XP("sim/flightmodel2/controls/slat1_deploy_ratio"),
                    gear1_def = XPI("sim/flightmodel2/gear/tire_vertical_deflection_mtr", 0),
                    gear2_def = XPI("sim/flightmodel2/gear/tire_vertical_deflection_mtr", 1),
                    gear3_def = XPI("sim/flightmodel2/gear/tire_vertical_deflection_mtr", 2),
                    tank1_w = XPI("sim/flightmodel/weight/m_fuel", 0),
                    msl_alt = XP("sim/flightmodel2/position/pressure_altitude"),
                    gns_ind = XP("sim/cockpit/gps/destination_index"), gns_wp_time = XP("sim/cockpit/radios/gps_dme_time_secs");
static D D_kln_wpt, D_kln_msg;   // KLN90B plugin datarefs (custom/KLN90/*), not in the registry

static double to_nr_cnt, to_nr_lit, f2500_cnt, f2500_lit, wpt_cnt, wpt_lit, msg_cnt, msg_lit, to_act;

void init() {
  D_kln_wpt = (D)dyn("custom/KLN90/WPT", 'i');
  D_kln_msg = (D)dyn("custom/KLN90/MSG", 'f');
  to_nr_cnt = to_nr_lit = f2500_cnt = f2500_lit = wpt_cnt = wpt_lit = msg_cnt = msg_lit = to_act = 0;
}
static void blink(bool on, double &cnt, double &lit, double passed) {
  if (on) { cnt += passed; if (cnt > 0.3) { lit = 1 - lit; cnt = 0; } }
  else { cnt = 0; lit = 0; }
}
void update() {
  const double passed = dt();
  const double v27L = G(D_elec_bus27_volt_left), v27R = G(D_elec_bus27_volt_right);
  const double test_btn = G(D_buttons_lamp_test_front) * std::max((v27R - 10) / 18.5, 0.0);
  const double day_night = 1 - G(D_lights_day_night_set) * 0.25;
  const double lamps_brt = std::max((std::max(v27L, v27R) - 10) / 18.5, 0.0) * day_night;
  const double DH = std::max(G(D_misc_rv5_dh_signal_left), G(D_misc_rv5_dh_signal_right));
  P(D_lights_decision_height, std::max(DH * lamps_brt, test_btn));
  const bool sc_participant = G(D_tu154b2_crew_ismaster) == 1;
  bool TO_ready = (G(D_hydro_nosewheel_turn_power) == 1 || gear1_def() < 0.05) && G(D_switchers_nosewheel_turn_sel) == 0 &&
                  G(D_switchers_console_busters_cap) == 0;
  // xp154 sums pax_door_2 twice
  TO_ready = TO_ready && G(D_anim_cargo_1) + G(D_anim_cargo_2) + G(D_anim_pax_door_1) + G(D_anim_pax_door_2) + G(D_anim_pax_door_2) +
                         G(D_anim_pax_door_3) == 0;
  TO_ready = TO_ready && spd_brk_L() + spd_brk_R() < 1 &&
             (slats() > 0.9 || (G(D_controlls_throttle_1) < 0.7 || G(D_controlls_throttle_2) < 0.7 || G(D_controlls_throttle_3) < 0.7));
  TO_ready = TO_ready || (gear2_def() < 0.05 || gear3_def() < 0.05);
  if (!TO_ready) {
    to_nr_cnt += passed;
    if (to_nr_cnt > 0.3) { to_nr_lit = 1 - to_nr_lit; to_nr_cnt = 0; }
    if (!sc_participant) P(D_checklist_to_ready, 1);
  } else {
    to_nr_cnt = 0; to_nr_lit = 0;
    if (!sc_participant) P(D_checklist_to_ready, 0);
  }
  to_act = to_act + (to_nr_lit - to_act) * passed * 10;
  if (!sc_participant) P(D_lights_to_not_ready, std::max(to_act * lamps_brt, test_btn));
  blink(tank1_w() < 2500, f2500_cnt, f2500_lit, passed);
  P(D_lights_fuel_less_2500, std::max(f2500_lit * lamps_brt, test_btn));
  const double alt_std_mtr = msl_alt() / 3.28083;
  const double ias = G(D_gauges_speed_ias_left) * 2.5 + 125;
  const double mach = G(D_gauges_speed_mach_right);
  const bool over_spd = (alt_std_mtr < 7000 && ias > 600) || (alt_std_mtr >= 7000 && alt_std_mtr < 10300 && ias > 575) ||
                        (alt_std_mtr >= 10300 && mach > 0.88);
  if (!sc_participant) {
    P(D_alarm_speaker_speed, b2i(over_spd));
    P(D_lights_speed_high, std::max(b2i(over_spd) * lamps_brt, test_btn));
  }
  const double has_gns = G(D_anim_show_gns);
  blink(G(D_kln_msg) > 0 && has_gns == 0, msg_cnt, msg_lit, passed);
  P(D_lights_msg_lamp, std::max(msg_lit * lamps_brt, test_btn));
  double WP_alert;
  if (has_gns == 1) {
    const double t = gns_wp_time();
    WP_alert = b2i(gns_ind() != -1 && t < 0.3 && t != 0);
  } else if (has_gns == 4) {
    WP_alert = b2i(G(D_SC_GTN750_flag) == 0 && G(D_uns_wpt_alert) == 1);
  } else if (has_gns >= 2) {
    const double eta = 0;   // TDS gps_time_min_eta: no TDS plugin in MSFS
    WP_alert = b2i(G(D_SC_GTN750_flag) == 0 && eta > 0 && eta < 0.3);
  } else {
    WP_alert = G(D_kln_wpt);
  }
  blink(WP_alert == 1, wpt_cnt, wpt_lit, passed);
  P(D_lights_wpt_lamp, std::max(wpt_lit * lamps_brt, test_btn));
  P(D_lights_damper_course, std::max(G(D_absu_damp_yaw_lamp) * lamps_brt, test_btn));
  P(D_lights_damper_roll, std::max(G(D_absu_damp_roll_lamp) * lamps_brt, test_btn));
  P(D_lights_damper_pitch, std::max(G(D_absu_damp_pitch_lamp) * lamps_brt, test_btn));
  const bool absu_power = G(D_absu_power_27) > 0;
  const bool land = G(D_switchers_console_absu_landing_on) == 1;
  P(D_lights_no_reserve_c, std::max(b2i(land && absu_power && G(D_radio_nav1_cs_flag) == 0 && G(D_radio_nav2_cs_flag) == 1) * lamps_brt, test_btn));
  P(D_lights_no_reserve_g, std::max(b2i(land && absu_power && G(D_radio_nav1_gs_flag) == 0 && G(D_radio_nav2_gs_flag) == 1) * lamps_brt, test_btn));
  P(D_lights_sso_danger, std::max(0 * lamps_brt, test_btn));
  P(D_lights_sso_connect, std::max(0 * lamps_brt, test_btn));
  P(D_lights_stuard_call, std::max(0 * lamps_brt, test_btn));
}
}}}
