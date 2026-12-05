// Tu-154M native: port of xp154 Custom Module/controls/flight_controls.lua (component 2 of `controls`).
// Booster-driven primary flight controls: ailerons + roll spoilers, middle / inner spoilers (auto deploy on landing),
// elevator (with the take-off loader, nose-down stop, stall table), rudder, the control loaders (control_force_pos*),
// stabilizer incidence law (STAB_INC, element_incidence_increase of wings 8/9), animations.
// Inputs: tu154b2/custom/SC/yoke_*_ratio (copied from the sim axes by the sc_controls port).
// MSFS (CORE decision AF-1, 02/12): MSFS flies the control surfaces; the native surface laws (aileron Mach correction,
// roll / middle / inner spoilers, elevator stop + stall table, rudder Mach / reverser limit) run for indication and
// logic only: surf() keeps the xp154 call sites but writes nothing to MSFS. The auto-deploy still moves the speedbrake
// lever (sim/cockpit2/controls/speedbrake_ratio, an input, not a surface). The
// ELEVLOG flight recorder (ELOG.on = false in xp154) is not ported.
#include "../../core/t154.h"
#include "af_util.h"

namespace t154 { namespace flight_controls {
using namespace af;

// xp154 surface write (wingNx_*def / hstab*_elv1def / vstab2_rud1def): no MSFS write (AF-1)
static inline void surf(const char *, double) {}

static double buster_1_ON, buster_2_ON, buster_3_ON;
static double roll_pos_act, pitch_pos_act, yaw_pos_act;
static double left_mid_sp_act, right_mid_sp_act, left_inn_sp_act, right_inn_sp_act;
static double yaw_add;
static double passed;
static double pitch_joy, pitch_joy_prev, joy_pitch2;
// 05/12 user (very sensitive in pitch and roll, especially at rotation): hardware yoke input through an expo curve - half the
// response around the centre, full deflection unchanged (desktop sticks have a fraction of the real yoke's travel)
static double yoke_expo(double x) { x = x > 1 ? 1 : x < -1 ? -1 : x; return 0.45 * x + 0.55 * x * x * x; }
static double elev_coef;
static double cockpit_yoke_pitch;   // xp154 global
static const double reduce = 1;

static const Pt elev_stall_tbl[] = {{-40, -25.5}, {-29, -26}, {-28, -25.5}, {-27, -25}, {-26, -24.5}, {-25, -24},
                                    {-24, -23.5}, {-22, -22}, {-20, -20},   {-10, -10}, {0, 0},       {40, 40}};

static const char *INC = "sim/flightmodel2/wing/elements/element_incidence_increase";
static const char *STAB = "sim/cockpit2/controls/elevator_trim";
static const char *DEFL = "sim/flightmodel2/gear/tire_vertical_deflection_mtr";
static bool stab_inc_ok = true;
static double stab_inc_t = 0;

static void init() {
  buster_1_ON = buster_2_ON = buster_3_ON = 0;
  roll_pos_act = pitch_pos_act = yaw_pos_act = 0;
  left_mid_sp_act = right_mid_sp_act = left_inn_sp_act = right_inn_sp_act = 0;
  yaw_add = 0;
  passed = get(D_time_frame_time);
  pitch_joy = pitch_joy_prev = joy_pitch2 = 0;
  elev_coef = get(D_controlls_elev_coeff);
  cockpit_yoke_pitch = 0;
  stab_inc_ok = true;
  stab_inc_t = 0;
}

// STAB_INC: mode 2 = own stabiliser law (hstab elements 80..99 incidence), 1 = hands off, 0 = pin to 0 every 0.5 s
static void stab_inc_pin(double dt) {
  if (!stab_inc_ok) return;
  const double md = get(D_tune_stab_inc_mode);
  if (md >= 1.5) {
    const double inc = get(D_tune_stab_inc_bias) - get(D_tune_stab_inc_k) * sim(STAB) * 5.5;
    for (int i = 0; i < 20; i++) sim_set(INC, inc, 80 + i);
    return;
  }
  if (md >= 0.5) return;
  stab_inc_t = stab_inc_t - dt;
  if (stab_inc_t > 0) return;
  stab_inc_t = 0.5;
  bool dirty = false;
  for (int i = 0; i < 20; i++) if (sim(INC, 80 + i) != 0) { dirty = true; break; }
  if (dirty) for (int i = 0; i < 20; i++) sim_set(INC, 0, 80 + i);
}

static double clamp1(double v) { return v > 1 ? 1 : (v < -1 ? -1 : v); }

static void update() {
  sim_set("sim/operation/override/override_control_surfaces", 1);
  const bool MASTER = get(D_tu154b2_crew_ismaster) != 1;
  if (MASTER) stab_inc_pin(get(D_time_frame_time));
  passed = get(D_time_frame_time);
  const double mach = sim("sim/flightmodel/misc/machno");

  const bool power_27_L = get(D_elec_bus27_volt_left) > 13;
  const bool power_27_R = get(D_elec_bus27_volt_right) > 13;
  if (power_27_L) { buster_1_ON = get(D_switchers_console_buster_on_1); buster_2_ON = get(D_switchers_console_buster_on_2); }
  if (power_27_R) buster_3_ON = get(D_switchers_console_buster_on_3);

  const double HS1 = mind(get(D_hydro_gs_press_1) / 63, 1);
  const double HS2 = mind(get(D_hydro_gs_press_2) / 63, 1);
  const double HS3 = mind(get(D_hydro_gs_press_3) / 63, 1);
  const bool any_hs = HS1 > 0.01 || HS2 > 0.01 || HS3 > 0.01;
  const double bst = maxd(maxd(HS1 * buster_1_ON, HS2 * buster_2_ON), HS3 * buster_3_ON);

  // ailerons and roll spoilers
  const double cockpit_yoke_roll = clamp1(yoke_expo(get(D_SC_yoke_roll_ratio)) + get(D_trimmers_int_roll_trim));
  const double roll_cmd = clamp1(cockpit_yoke_roll + get(D_absu_contr_roll));
  if (any_hs) roll_pos_act = roll_pos_act + (roll_cmd - roll_pos_act) * bst * passed * 7;
  const double ail_corr = 1 - 0.625 * mach;
  const double left_ail_pos = roll_pos_act * 20 * ail_corr;
  const double right_ail_pos = -roll_pos_act * 20 * ail_corr;
  double roll_sp_L = 0, roll_sp_R = 0;
  if (left_ail_pos <= -1.5) roll_sp_L = -((left_ail_pos + 1.5) / 18.5) * 45;
  if (right_ail_pos <= -1.5) roll_sp_R = -((right_ail_pos + 1.5) / 18.5) * 45;
  if (MASTER) {
    const double fl = 1 - get(D_failures_ail_fail_left), fr = 1 - get(D_failures_ail_fail_right);
    const double sl = 1 - get(D_failures_fail_spoil_out_left), sr = 1 - get(D_failures_fail_spoil_out_right);
    surf("sim/flightmodel/controls/wing3l_ail1def", left_ail_pos * fl);
    surf("sim/flightmodel/controls/wing3r_ail1def", right_ail_pos * fr);
    set(D_controlls_ail_L_phys, left_ail_pos * fl / ail_corr);
    set(D_controlls_ail_R_phys, right_ail_pos * fr / ail_corr);
    surf("sim/flightmodel/controls/wing2l_spo1def", roll_sp_L * sl);
    surf("sim/flightmodel/controls/wing2r_spo1def", roll_sp_R * sr);
    set(D_controlls_spoil_L_phys, roll_sp_L * sl / ail_corr);
    set(D_controlls_spoil_R_phys, roll_sp_R * sr / ail_corr);
  }

  // spoilers: one auto-deploy trigger for middle and inner
  const bool gears = sim(DEFL, 1) > 0.01 && sim(DEFL, 2) > 0.01;
  const bool ruds_iddle = get(D_controlls_throttle_1) < 0.1 && get(D_controlls_throttle_2) < 0.1 && get(D_controlls_throttle_3) < 0.1;
  const bool revers = get(D_controlls_revers_L) > 0.1 && get(D_controlls_revers_R) > 0.1;
  const bool IAS_lim = sim("sim/cockpit2/gauges/indicators/airspeed_kts_pilot") > 54 ||
                       sim("sim/cockpit2/gauges/indicators/airspeed_kts_copilot") > 54;
  const bool auto_deploy = power_27_L && gears && ((ruds_iddle && IAS_lim) || revers);

  if (auto_deploy && MASTER) sim_set("sim/cockpit2/controls/speedbrake_ratio", 1);
  const double spd_brk_cmd = sim("sim/cockpit2/controls/speedbrake_ratio");
  const double spd_brk = spd_brk_cmd * 45 * b2i(power_27_L);
  if (HS1 > 0.01) {
    left_mid_sp_act = left_mid_sp_act + (spd_brk - left_mid_sp_act) * HS1 * passed * 15;
    right_mid_sp_act = right_mid_sp_act + (spd_brk - right_mid_sp_act) * HS1 * passed * 15;
  }
  if (MASTER) {
    surf("sim/flightmodel/controls/wing2l_spo2def", left_mid_sp_act * (1 - get(D_failures_fail_spoil_mid_left)));
    surf("sim/flightmodel/controls/wing2r_spo2def", right_mid_sp_act * (1 - get(D_failures_fail_spoil_mid_right)));
  }
  const double spoilers_cmd = b2i(auto_deploy);
  const double spoil = spoilers_cmd * 50 * b2i(power_27_L);
  if (HS1 > 0.01) {
    const double rate = spoilers_cmd == 1 ? 10 : 1;
    left_inn_sp_act = left_inn_sp_act + (spoil - left_inn_sp_act) * HS1 * passed * rate;
    right_inn_sp_act = right_inn_sp_act + (spoil - right_inn_sp_act) * HS1 * passed * rate;
  }
  if (MASTER) {
    surf("sim/flightmodel/controls/wing1l_spo1def", left_inn_sp_act * (1 - get(D_failures_fail_spoil_inn_left)));
    surf("sim/flightmodel/controls/wing1r_spo1def", right_inn_sp_act * (1 - get(D_failures_fail_spoil_inn_right)));
  }

  // control loaders
  double force_pos = get(D_controls_control_force_pos);
  double force_pos_rud = get(D_controls_control_force_pos_rud);
  const double forcing_sw = get(D_controll_contr_force_set);
  if (MASTER) {
    if (power_27_L && power_27_R) {
      const double fL = sim("sim/flightmodel/controls/wing1l_fla1def"), fR = sim("sim/flightmodel/controls/wing1r_fla1def");
      auto cc = [](double v) { set(D_control_ctr_27_L_cc, v); set(D_control_ctr_27_R_cc, v); };
      if ((forcing_sw == 0 && fL < 7 && fR < 7) || forcing_sw == -1) {
        force_pos = force_pos + passed * 0.04;
        cc(force_pos < 0.99 ? 5 : 0);
      } else {
        force_pos = force_pos - passed * 0.04;
        cc(force_pos > 0.01 ? 5 : 0);
      }
      if ((forcing_sw == 0 && ((fL < 7 && fR < 7) && (sim(DEFL, 1) < 0.01 && sim(DEFL, 2) < 0.01))) || forcing_sw == -1) {
        force_pos_rud = force_pos_rud + passed * 0.08;
        cc(force_pos_rud < 0.99 ? 5 : 0);
      } else {
        force_pos_rud = force_pos_rud - passed * 0.08;
        cc(force_pos_rud > 0.01 ? 5 : 0);
      }
    }
    if (force_pos > 1) force_pos = 1; else if (force_pos < 0) force_pos = 0;
    if (force_pos_rud > 1) force_pos_rud = 1; else if (force_pos_rud < 0) force_pos_rud = 0;
    set(D_controls_control_force_pos, force_pos);
    set(D_controls_control_force_pos_rud, force_pos_rud);
  }

  // elevator
  cockpit_yoke_pitch = pitch_joy + get(D_trimmers_int_pitch_trim);
  if (cockpit_yoke_pitch < -0.5517) cockpit_yoke_pitch = -0.5517;
  if (force_pos > 0 && cockpit_yoke_pitch > 0.314 && joy_pitch2 - pitch_joy_prev > 0)
    pitch_joy = pitch_joy + (joy_pitch2 - pitch_joy_prev) * passed * 2.5 / force_pos * maxd(10 * ((0.414 - cockpit_yoke_pitch) / 0.1), 5);
  else
    pitch_joy = joy_pitch2;
  pitch_joy_prev = pitch_joy;
  (void)reduce;   // both xp154 branches (nosewheel selector 10 deg / 63 deg) are identical
  joy_pitch2 = yoke_expo(get(D_SC_yoke_pitch_ratio)) + get(D_controlls_yoke_offset);

  cockpit_yoke_pitch = clamp1(cockpit_yoke_pitch);
  const double ek = get(D_tune_elev_k);
  const double pitch_cmd = clamp1(cockpit_yoke_pitch + get(D_absu_contr_pitch) * 0.6 / maxd(0.3, ek));
  const double ias_L = sim("sim/cockpit2/gauges/indicators/airspeed_kts_pilot");
  const double ias_R = sim("sim/cockpit2/gauges/indicators/airspeed_kts_copilot");
  if (any_hs) pitch_pos_act = pitch_pos_act + (pitch_cmd - pitch_pos_act) * bst * passed * (7 - ((ias_L + ias_R) / 2) * 0.002);
  const double stab_pos = sim(STAB);
  elev_coef = maxd(0.3, ek);
  double elev_left = -pitch_pos_act * 29;
  double elev_right = -pitch_pos_act * 29;
  const double elev_nd_stop = 16 - stab_pos * 1.5;
  if (elev_left > elev_nd_stop) elev_left = elev_nd_stop;
  if (elev_right > elev_nd_stop) elev_right = elev_nd_stop;
  const double elev_left_aero = elev_left < -22 ? interpolate(elev_stall_tbl, elev_left) : elev_left;
  const double elev_right_aero = elev_right < -22 ? interpolate(elev_stall_tbl, elev_right) : elev_right;
  if (MASTER) {
    const double efl = 1 - get(D_failures_elev_fail_left), efr = 1 - get(D_failures_elev_fail_right);
    set(D_controlls_elev_L_phys, elev_left * efl);
    set(D_controlls_elev_R_phys, elev_right * efr);
    double elvL = elev_left_aero * elev_coef * efl;
    double elvR = elev_right_aero * elev_coef * efr;
    if (!std::isfinite(elvL)) elvL = 0;
    if (!std::isfinite(elvR)) elvR = 0;
    if (elvL < -30) elvL = -30; else if (elvL > 20) elvL = 20;
    if (elvR < -30) elvR = -30; else if (elvR > 20) elvR = 20;
    surf("sim/flightmodel/controls/hstab1_elv1def", elvL);
    surf("sim/flightmodel/controls/hstab2_elv1def", elvR);
  }

  // rudder
  const double yaw_joy = get(D_SC_yoke_heading_ratio);
  double cockpit_yoke_yaw = yaw_joy + get(D_trimmers_int_yaw_trim);
  const double ylim = 1 - force_pos_rud * 0.6;
  if (cockpit_yoke_yaw > ylim) cockpit_yoke_yaw = ylim;
  else if (cockpit_yoke_yaw < -ylim) cockpit_yoke_yaw = -ylim;
  if (yaw_joy > 0.9 && yaw_add < 2) yaw_add = yaw_add + passed * 0.3;
  else if (yaw_joy < -0.9 && yaw_add > -2) yaw_add = yaw_add - passed * 0.3;
  else if (std::fabs(yaw_joy) < 0.9) yaw_add = 0;
  cockpit_yoke_yaw = clamp1(cockpit_yoke_yaw + yaw_add);
  const double rud_cmd = clamp1(-cockpit_yoke_yaw - get(D_absu_contr_yaw));
  if (any_hs) yaw_pos_act = yaw_pos_act + (rud_cmd - yaw_pos_act) * bst * passed * 10;
  const double rudder_mach = 1 - 0.625 * mach;
  const double rudder_pos = yaw_pos_act * 25 * rudder_mach;
  const double rudder_L = 1 - maxd(sim("sim/flightmodel2/engines/thrust_reverser_deploy_ratio", 0) - 0.5, 0) * get(D_gauges_engine_rpm_high_1) * 0.015;
  const double rudder_R = 1 - maxd(sim("sim/flightmodel2/engines/thrust_reverser_deploy_ratio", 2) - 0.5, 0) * get(D_gauges_engine_rpm_high_3) * 0.015;
  if (MASTER) {
    set(D_controlls_rudder_coeff, rudder_mach);
    surf("sim/flightmodel/controls/vstab2_rud1def", rudder_pos * (rudder_L + rudder_R) * (1 - get(D_failures_rudder_fail)) / 2);
    set(D_anim_spd_brk_inn_left, left_inn_sp_act * (1 - get(D_failures_fail_spoil_inn_left)));
    set(D_anim_spd_brk_inn_right, right_inn_sp_act * (1 - get(D_failures_fail_spoil_inn_right)));
    set(D_controlls_yoke_pitch, cockpit_yoke_pitch);
    set(D_controlls_yoke_roll, cockpit_yoke_roll);
    set(D_controlls_pedals, cockpit_yoke_yaw);
    set(D_controlls_spoilers_lever, spd_brk_cmd);
    set(D_controlls_elev_coeff, elev_coef);
  }
}

}}  // namespace t154::flight_controls

T154_SYSTEM(flight_controls, 202, ::t154::flight_controls::init, ::t154::flight_controls::update)
