// Tu-154M native: port of xp154 Custom Module/hydro_system/hydro_logic.lua (component 2 of `hydro_system`).
// Hydraulic systems 1..3 + emergency brake accumulator (4): engine / electric pumps, cross-feed, accumulator charge,
// internal + failure leaks, consumers (brakes, nose wheel steering, flaps, boosters, ABSU actuators, gear).
// MSFS: Tug plugin does not exist (bp/connected = 0). CockpitSync ismaster stays 0 (MASTER path).
#include "../../core/t154.h"
#include "../controls/af_util.h"

namespace t154 { namespace hydro_logic {
using namespace af;

static const Pt electric_pumps_t[] = {{-10000, 0.35}, {0, 0.35}, {2.5, 0.35}, {3.8, 0.35}, {4.15, 0.2}, {4.21, 0}, {1000, 0}};

static bool notLoaded;
static double cold_seq_seen, sim_start_timer;
static double brakes_L_last, brakes_R_last, nws_last;
static double brakes_EM_L_last, brakes_EM_R_last, brakes_EM_last;
static double flap_L_last, flap_R_last;
static double ail_L_last, ail_R_last;
static double spd_brk_inn_L_last, spd_brk_inn_R_last, spd_brk_mid_L_last, spd_brk_mid_R_last;
static double elev_L_last, elev_R_last, rudder_last;
static double buster_1_ON, buster_2_ON, buster_3_ON;
static double gear_pos_1_last, gear_pos_2_last, gear_pos_3_last;
static double elec_pump_2_start, elec_pump_2_prev, elec_pump_3_start, elec_pump_3_prev;
static double elevon_L_last, elevon_R_last;
static double elec_pump_2_start_timer, elec_pump_3_start_timer;
static const double base_feed = 0.06;

static const char *GEAR = "sim/aircraft/parts/acf_gear_deploy";

static void init() {
  // module load (xp154: set initial values)
  set(D_hydro_gs_qty_1, 58);
  set(D_hydro_gs_qty_2, 58);
  set(D_hydro_gs_qty_3, 45);
  set(D_hydro_gs_press_1, 210);
  set(D_hydro_gs_press_2, 210);
  set(D_hydro_gs_press_3, 210);
  set(D_hydro_gs_press_4, 210);

  notLoaded = true;
  cold_seq_seen = get(D_startup_cold_seq);
  sim_start_timer = 0;
  // "last" values read at module load as xp154 does: raw sim values (update() keeps scaled ones; 1:1 quirk)
  brakes_L_last = get(D_brakes_int_brakes_L);
  brakes_R_last = get(D_brakes_int_brakes_R);
  nws_last = sim("sim/flightmodel/parts/tire_steer_act", 0);
  brakes_EM_L_last = get(D_controlls_brake_emerg_L);
  brakes_EM_R_last = get(D_controlls_brake_emerg_R);
  brakes_EM_last = get(D_controlls_brake_emerg);
  flap_L_last = sim("sim/flightmodel/controls/wing1l_fla1def");
  flap_R_last = sim("sim/flightmodel/controls/wing1r_fla1def");
  ail_L_last = sim("sim/flightmodel/controls/wing3l_ail1def");
  ail_R_last = sim("sim/flightmodel/controls/wing3r_ail1def");
  spd_brk_inn_L_last = sim("sim/flightmodel/controls/wing1l_spo1def");
  spd_brk_inn_R_last = sim("sim/flightmodel/controls/wing1r_spo1def");
  spd_brk_mid_L_last = sim("sim/flightmodel/controls/wing2l_spo2def");
  spd_brk_mid_R_last = sim("sim/flightmodel/controls/wing2r_spo2def");
  elev_L_last = sim("sim/flightmodel/controls/hstab1_elv1def");
  elev_R_last = sim("sim/flightmodel/controls/hstab2_elv1def");
  rudder_last = sim("sim/flightmodel/controls/vstab2_rud1def");
  buster_1_ON = buster_2_ON = buster_3_ON = 0;
  gear_pos_1_last = sim(GEAR, 0);
  gear_pos_2_last = sim(GEAR, 1);
  gear_pos_3_last = sim(GEAR, 2);
  elec_pump_2_start = elec_pump_2_prev = elec_pump_3_start = elec_pump_3_prev = 0;
  elevon_L_last = sim("sim/flightmodel/controls/wing2l_spo1def");
  elevon_R_last = sim("sim/flightmodel/controls/wing2r_spo1def");
  elec_pump_2_start_timer = elec_pump_3_start_timer = 0;
}

static void reset_switchers() {
  if (sim("sim/flightmodel/engine/ENGN_N1_", 0) < 5 && sim("sim/flightmodel/engine/ENGN_N1_", 1) < 5 &&
      sim("sim/flightmodel/engine/ENGN_N1_", 2) < 5) {
    set(D_hydro_gs_press_1, 0);
    set(D_hydro_gs_press_2, 0);
    set(D_hydro_gs_press_3, 0);
    set(D_hydro_gs_press_4, 0);
  }
  notLoaded = false;
}

static double eng_pump(double k, double acc, double c, double fail) {
  return maxd((-3.3 / (1 + std::exp(-k * (acc - 4.2))) + 1.64) * c * (1 - fail), 0);
}

static void update() {
  const double passed = get(D_time_frame_time);
  if (get(D_tu154b2_crew_ismaster) == 1) return;   // CockpitSync slave (never in MSFS)

  if (get(D_startup_cold_seq) != cold_seq_seen) {
    cold_seq_seen = get(D_startup_cold_seq);
    set(D_hydro_gs_press_1, 0); set(D_hydro_gs_press_2, 0); set(D_hydro_gs_press_3, 0); set(D_hydro_gs_press_4, 0);
  }
  sim_start_timer = sim_start_timer + passed;
  if (sim_start_timer > 0.3 && notLoaded) reset_switchers();

  const double sys_qty_1 = get(D_hydro_gs_qty_1);
  const double sys_qty_2 = get(D_hydro_gs_qty_2);
  const double sys_qty_3 = get(D_hydro_gs_qty_3);

  double acc_1 = get(D_hydro_gs_press_1) * 0.02;
  double acc_2 = get(D_hydro_gs_press_2) * 0.02;
  double acc_3 = get(D_hydro_gs_press_3) * 0.02;
  double acc_4 = get(D_hydro_gs_press_4) * 0.02;

  double hs1_qty = sys_qty_1 - 34 - acc_1 - acc_4 / 2;
  double hs2_qty = sys_qty_2 - 34 - acc_2 - acc_4 / 2;
  double hs3_qty = sys_qty_3 - 21 - acc_3;
  if (hs1_qty < 0) hs1_qty = 0;
  if (hs2_qty < 0) hs2_qty = 0;
  if (hs3_qty < 0) hs3_qty = 0;

  if ((hs1_qty > 12 || hs2_qty > 12) && std::fabs(hs1_qty - hs2_qty) > 0.001) {
    const double flow = (hs2_qty - hs1_qty) * passed * 5;
    hs1_qty = hs1_qty + flow;
    hs2_qty = hs2_qty - flow;
  }

  const bool power27L = get(D_elec_bus27_volt_left) > 13;
  const bool power27R = get(D_elec_bus27_volt_right) > 13;
  const bool power115_1 = get(D_elec_bus115_1_volt) > 110;
  const bool power115_3 = get(D_elec_bus115_3_volt) > 110;

  const double RPM_1 = get(D_gauges_engine_rpm_high_1);
  const double RPM_2 = get(D_gauges_engine_rpm_high_2);
  const double RPM_3 = get(D_gauges_engine_rpm_high_3);
  const double c_eng1 = 7.777777777778315e-05 * RPM_1 * RPM_1 + 0.004111111111111 * RPM_1 * 1.2;
  const double c_eng2 = 7.777777777778315e-05 * RPM_2 * RPM_2 + 0.004111111111111 * RPM_2 * 1.2;
  const double c_eng3 = 7.777777777778315e-05 * RPM_3 * RPM_3 + 0.004111111111111 * RPM_3 * 1.2;
  const double eng_k1 = mind(7, 9.235209235209163e-04 * RPM_1 * RPM_1 - 0.005339105339105 * RPM_1);
  const double eng_k2 = mind(7, 9.235209235209163e-04 * RPM_2 * RPM_2 - 0.005339105339105 * RPM_2);
  const double eng_k3 = mind(7, 9.235209235209163e-04 * RPM_3 * RPM_3 - 0.005339105339105 * RPM_3);
  const double eng_pump_1_1 = eng_pump(eng_k1, acc_1, c_eng1, get(D_failures_hydro_pump_fail_11));
  const double eng_pump_1_2 = eng_pump(eng_k2, acc_1, c_eng2, get(D_failures_hydro_pump_fail_12));
  const double eng_pump_2 = eng_pump(eng_k2, acc_2, c_eng2, get(D_failures_hydro_pump_fail_2));
  const double eng_pump_3 = eng_pump(eng_k3, acc_3, c_eng3, get(D_failures_hydro_pump_fail_3));

  if (hs1_qty > 0) { const double flow = (eng_pump_1_1 + eng_pump_1_2) * passed; acc_1 += flow; hs1_qty -= flow; }
  if (hs2_qty > 0) { const double flow = eng_pump_2 * passed; acc_2 += flow; hs2_qty -= flow; }
  if (hs3_qty > 0) { const double flow = eng_pump_3 * passed; acc_3 += flow; hs3_qty -= flow; }

  const double elec_pump_2 = b2i(power115_1 && power27L && get(D_switchers_hydro_pump_2) == 1 && get(D_failures_hydro_elec_fail_2) == 0);
  const double elec_pump_3 = b2i(power115_3 && power27R && get(D_switchers_hydro_pump_3) == 1 && get(D_failures_hydro_elec_fail_3) == 0);

  if (hs2_qty > 0) {
    const double flow = elec_pump_2 * interpolate(electric_pumps_t, acc_2) * passed * 1.3 * elec_pump_2_start_timer;
    acc_2 += flow; hs2_qty -= flow;
  }
  if (hs3_qty > 0) {
    const double flow = elec_pump_3 * interpolate(electric_pumps_t, acc_3) * passed * 1.25 * elec_pump_3_start_timer;
    acc_3 += flow; hs3_qty -= flow;
  }
  const double pump2_current = elec_pump_2 * (32 + interpolate(electric_pumps_t, acc_2) * 0.15);
  const double pump3_current = elec_pump_3 * (32 + interpolate(electric_pumps_t, acc_3) * 0.15);

  double accum_charging = 0;
  if (get(D_buttons_hydro_accum_fill) == 1 && acc_4 < acc_1 && power27L) {
    double flow = acc_1 - acc_4;
    if (flow > 2) flow = 2;
    acc_1 -= flow * passed;
    acc_4 += flow * passed;
    accum_charging = 1;
  }
  double xfeed_2to1 = 0;
  if (get(D_switchers_hydro_connect2to1) == 1 && power27L && acc_2 > acc_1) {
    double flow = acc_2 - acc_1;
    if (flow > 2) flow = 2;
    acc_1 += flow * passed;
    acc_2 -= flow * passed;
    xfeed_2to1 = 1;
  }

  // internal leak
  if (acc_1 > 0.1) { const double flow = passed * acc_1 * 0.00008; acc_1 -= flow; hs1_qty += flow; }
  if (acc_2 > 0.1) { const double flow = passed * acc_2 * 0.000074; acc_2 -= flow; hs2_qty += flow; }
  if (acc_3 > 0.1) { const double flow = passed * acc_3 * 0.000014; acc_3 -= flow; hs3_qty += flow; }
  if (acc_4 > 0.1) { const double flow = passed * acc_4 * 0.000014; acc_4 -= flow; hs1_qty += flow; }

  acc_1 = acc_1 - get(D_failures_hydro_leak_1) * acc_1 * passed * 0.05;
  acc_2 = acc_2 - get(D_failures_hydro_leak_2) * acc_2 * passed * 0.05;
  acc_3 = acc_3 - get(D_failures_hydro_leak_3) * acc_3 * passed * 0.05;
  acc_4 = acc_4 - get(D_failures_hydro_leak_4) * acc_4 * passed * 0.05;

  // brakes
  const double brakes_L = get(D_brakes_int_brakes_L);
  const double brakes_R = get(D_brakes_int_brakes_R);
  const double main_brakes_feed = (maxd(brakes_L - brakes_L_last, 0) + maxd(brakes_R - brakes_R_last, 0)) * 0.04;
  const double push = 0;   // bp/connected (Tug plugin: none in MSFS)
  const double nws = sim("sim/flightmodel/parts/tire_steer_act", 0);
  const double nws_feed = std::fabs(nws - nws_last) * 0.004 * (1 - push);
  nws_last = nws;
  brakes_L_last = brakes_L;
  brakes_R_last = brakes_R;
  if (acc_1 > 0 && main_brakes_feed > 0) { acc_1 -= main_brakes_feed; hs1_qty += main_brakes_feed; }
  if (acc_2 > 0 && nws_feed > 0) { acc_2 -= nws_feed; hs2_qty += nws_feed; }

  const double brakes_EM_L = get(D_controlls_brake_emerg_L);
  const double brakes_EM_R = get(D_controlls_brake_emerg_R);
  const double brakes_EM = get(D_controlls_brake_emerg);
  const double EM_brakes_feed = (brakes_EM - brakes_EM_last) * 0.04;
  brakes_EM_L_last = brakes_EM_L;
  brakes_EM_R_last = brakes_EM_R;
  brakes_EM_last = brakes_EM;
  if (acc_4 > 0 && EM_brakes_feed > 0) { acc_4 -= EM_brakes_feed; hs1_qty += EM_brakes_feed; }

  // flaps
  const double flap_L_now = sim("sim/flightmodel/controls/wing1l_fla1def");
  const double flap_R_now = sim("sim/flightmodel/controls/wing1r_fla1def");
  const double flaps_feed = std::fabs(flap_L_now - flap_L_last + flap_R_now - flap_R_last) * 0.01;
  flap_L_last = flap_L_now;
  flap_R_last = flap_R_now;

  // flight controls
  if (power27L) { buster_1_ON = get(D_switchers_console_buster_on_1); buster_2_ON = get(D_switchers_console_buster_on_2); }
  if (power27R) buster_3_ON = get(D_switchers_console_buster_on_3);

  const double ail_L_now = sim("sim/flightmodel/controls/wing3l_ail1def") / 20;
  const double ail_R_now = sim("sim/flightmodel/controls/wing3r_ail1def") / 20;
  const double spd_brk_inn_L_now = sim("sim/flightmodel/controls/wing1l_spo1def") / 50;
  const double spd_brk_inn_R_now = sim("sim/flightmodel/controls/wing1r_spo1def") / 50;
  const double spd_brk_mid_L_now = sim("sim/flightmodel/controls/wing2l_spo2def") / 45;
  const double spd_brk_mid_R_now = sim("sim/flightmodel/controls/wing2r_spo2def") / 45;
  const double elevon_L_now = sim("sim/flightmodel/controls/wing2l_spo1def") / 45;
  const double elevon_R_now = sim("sim/flightmodel/controls/wing2r_spo1def") / 45;
  const double elev_L_now = sim("sim/flightmodel/controls/hstab1_elv1def") / get(D_controlls_elev_coeff) / 22.5;
  const double elev_R_now = sim("sim/flightmodel/controls/hstab2_elv1def") / get(D_controlls_elev_coeff) / 22.5;
  const double rudder_now = sim("sim/flightmodel/controls/vstab2_rud1def") / 25;

  const double ailerons_feed = (std::fabs(ail_L_now - ail_L_last) + std::fabs(ail_R_now - ail_R_last)) * base_feed * 0.49;
  const double elev_feed = (std::fabs(elev_L_now - elev_L_last) + std::fabs(elev_R_now - elev_R_last)) * base_feed;
  const double rudder_feed = std::fabs(rudder_now - rudder_last) * base_feed;
  const double d_inn = spd_brk_inn_L_now - spd_brk_inn_L_last + spd_brk_inn_R_now - spd_brk_inn_R_last;
  double sbd_brk_inn_feed = std::fabs(d_inn) * base_feed * 2;
  if (d_inn < 0) sbd_brk_inn_feed = std::fabs(d_inn) * base_feed * 1.5;
  const double d_mid = spd_brk_mid_L_now - spd_brk_mid_L_last + spd_brk_mid_R_now - spd_brk_mid_R_last;
  double sbd_brk_mid_feed = std::fabs(d_mid) * base_feed * 5.6 * 2;
  if (d_mid < 0) sbd_brk_mid_feed = std::fabs(d_mid) * base_feed * 3.9 * 2;
  const double d_elevon = elevon_L_now - elevon_L_last + elevon_R_now - elevon_R_last;
  double elevon_feed = std::fabs(d_elevon) * base_feed * 0.87 * 2;
  if (d_elevon < 0) elevon_feed = std::fabs(d_elevon) * base_feed * 0.52 * 2;

  ail_L_last = ail_L_now;
  ail_R_last = ail_R_now;
  elev_L_last = elev_L_now;
  elev_R_last = elev_R_now;
  rudder_last = rudder_now;
  spd_brk_inn_L_last = spd_brk_inn_L_now;
  spd_brk_inn_R_last = spd_brk_inn_R_now;
  spd_brk_mid_L_last = spd_brk_mid_L_now;
  spd_brk_mid_R_last = spd_brk_mid_R_now;
  elevon_L_last = elevon_L_now;
  elevon_R_last = elevon_R_now;

  const double surf = ailerons_feed + elev_feed + rudder_feed + elevon_feed;
  if (acc_1 > 0) { const double flow = surf * buster_1_ON + sbd_brk_inn_feed + sbd_brk_mid_feed + flaps_feed; acc_1 -= flow; hs1_qty += flow; }
  if (acc_2 > 0) { const double flow = surf * buster_2_ON + flaps_feed; acc_2 -= flow; hs2_qty += flow; }
  if (acc_3 > 0) { const double flow = surf * buster_3_ON; acc_3 -= flow; hs3_qty += flow; }

  // ABSU
  if (acc_1 > 0) {
    const double flow = std::fabs(get(D_absu_d_ra1_p)) * 0.0025 + std::fabs(get(D_absu_d_ra1_r)) * 0.0025 + std::fabs(get(D_absu_d_ra1_y)) * 0.0025;
    acc_1 -= flow; hs1_qty += flow;
  }
  if (acc_2 > 0) {
    const double flow = std::fabs(get(D_absu_d_ra2_p)) * 0.0025 + std::fabs(get(D_absu_d_ra2_r)) * 0.0025 + std::fabs(get(D_absu_d_ra2_y)) * 0.0025;
    acc_2 -= flow; hs2_qty += flow;
  }
  if (acc_3 > 0) {
    const double flow = std::fabs(get(D_absu_d_ra3_p)) * 0.0025 + std::fabs(get(D_absu_d_ra3_r)) * 0.0025 + std::fabs(get(D_absu_d_ra3_y)) * 0.0025;
    acc_3 -= flow; hs3_qty += flow;
  }

  // gears
  const double g1 = sim(GEAR, 0), g2 = sim(GEAR, 1), g3 = sim(GEAR, 2);
  double gear_feed_1 = std::fabs(g1 - gear_pos_1_last) * 8 / 3;
  double gear_feed_2 = std::fabs(g2 - gear_pos_2_last) * 17 / 3;
  double gear_feed_3 = std::fabs(g3 - gear_pos_3_last) * 17 / 3;
  if (g1 - gear_pos_1_last > 0) gear_feed_1 = std::fabs(g1 - gear_pos_1_last) * 8 / 4;
  if (g2 - gear_pos_2_last > 0) gear_feed_2 = std::fabs(g2 - gear_pos_2_last) * 17 / 4;
  if (g3 - gear_pos_3_last > 0) gear_feed_3 = std::fabs(g3 - gear_pos_3_last) * 17 / 4;
  // COORD 02/12: MSFS reports gear 0 until the aircraft data arrives -> a 0->1 jump drained system 1 at load; a leg
  // cannot move 30 % in one frame, so such a step is not hydraulic flow.
  if (std::fabs(g1 - gear_pos_1_last) > 0.3) gear_feed_1 = 0;
  if (std::fabs(g2 - gear_pos_2_last) > 0.3) gear_feed_2 = 0;
  if (std::fabs(g3 - gear_pos_3_last) > 0.3) gear_feed_3 = 0;
  gear_pos_1_last = g1;
  gear_pos_2_last = g2;
  gear_pos_3_last = g3;
  const double gf = gear_feed_1 + gear_feed_2 + gear_feed_3;
  const double ext3 = get(D_switchers_gears_ext_3GS), emerg = get(D_controll_emerg_gear_ext);
  if (acc_1 > 0 && ext3 == 0 && emerg == 0) { acc_1 -= gf; hs1_qty += gf; }
  if (acc_2 > 0 && emerg == 1) { acc_2 -= gf; hs2_qty += gf; }
  if (acc_3 > 0 && ext3 == 1 && emerg == 0) { acc_3 -= gf; hs3_qty += gf; }

  // COORD 02/12 clamp: a consumer larger than the remaining volume drove acc below 0 (live: press_1 = -315 ->
  // negative brake pressure, parking brake dead); the consumers skip while acc <= 0, so it never recovered.
  acc_1 = std::fmax(acc_1, 0); acc_2 = std::fmax(acc_2, 0); acc_3 = std::fmax(acc_3, 0); acc_4 = std::fmax(acc_4, 0);
  set(D_hydro_gs_press_1, acc_1 * 50);
  set(D_hydro_gs_press_2, acc_2 * 50);
  set(D_hydro_gs_press_3, acc_3 * 50);
  set(D_hydro_gs_press_4, acc_4 * 50);
  set(D_hydro_gs_bak_qty_1, hs1_qty);
  set(D_hydro_gs_bak_qty_2, hs2_qty);
  set(D_hydro_gs_bak_qty_3, hs3_qty);
  set(D_hydro_gs_qty_1, hs1_qty + 34 + acc_1 + acc_4 / 2);
  set(D_hydro_gs_qty_2, hs2_qty + 34 + acc_2 + acc_4 / 2);
  set(D_hydro_gs_qty_3, hs3_qty + 21 + acc_3);
  set(D_hydro_gs_qty_12_show, hs1_qty + hs2_qty);
  set(D_hydro_gs_qty_3_show, hs3_qty);

  set(D_hydro_eng_pump_11, eng_pump_1_1);
  set(D_hydro_eng_pump_12, eng_pump_1_2);
  set(D_hydro_eng_pump_2, eng_pump_2);
  set(D_hydro_eng_pump_3, eng_pump_3);
  set(D_hydro_elec_pump_2_work, elec_pump_2);
  set(D_hydro_elec_pump_3_work, elec_pump_3);
  set(D_hydro_booster_1, buster_1_ON);
  set(D_hydro_booster_2, buster_2_ON);
  set(D_hydro_booster_3, buster_3_ON);
  set(D_hydro_connect_2to1, xfeed_2to1);
  set(D_hydro_accum_charge, accum_charging);

  if (elec_pump_2 != elec_pump_2_prev) elec_pump_2_start = 1.4 * elec_pump_2;
  elec_pump_2_prev = elec_pump_2;
  if (elec_pump_2_start > 1) elec_pump_2_start = elec_pump_2_start - passed * 0.6;
  else if (elec_pump_2_start < 1) elec_pump_2_start = 1;

  if (elec_pump_3 != elec_pump_3_prev) elec_pump_3_start = 1.4 * elec_pump_3;
  elec_pump_3_prev = elec_pump_3;
  if (elec_pump_3_start > 1) elec_pump_3_start = elec_pump_3_start - passed * 0.6;
  else if (elec_pump_3_start < 1) elec_pump_3_start = 1;

  if (elec_pump_2 == 1) {
    if (elec_pump_2_start_timer < 1) elec_pump_2_start_timer = elec_pump_2_start_timer + passed / 2;
    else if (elec_pump_2_start_timer > 1) elec_pump_2_start_timer = 1;
  } else if (elec_pump_2_start_timer > 0 && elec_pump_2 == 0) {
    elec_pump_2_start_timer = elec_pump_2_start_timer - passed;
  }
  if (elec_pump_3 == 1) {
    if (elec_pump_3_start_timer < 1) elec_pump_3_start_timer = elec_pump_3_start_timer + passed / 2;
    else if (elec_pump_3_start_timer > 1) elec_pump_3_start_timer = 1;
  } else if (elec_pump_3_start_timer > 0 && elec_pump_3 == 0) {
    elec_pump_3_start_timer = elec_pump_3_start_timer - passed;
  }
  set(D_hydro_gs_pump_2_cc, pump2_current * elec_pump_2_start);
  set(D_hydro_gs_pump_3_cc, pump3_current * elec_pump_3_start);
}

}}  // namespace t154::hydro_logic

T154_SYSTEM(hydro_logic, 172, ::t154::hydro_logic::init, ::t154::hydro_logic::update)
