// xp154 xtlua/init/scripts/T154.zmisc2: smooth boarding / cargo / catering and refuelling from the EFB load sheet
// (refueling), the ground refuel panel (rp_refueling), fuel buzzer under its cap, cabin crew call, pump lamp test,
// door icing, fuel pressure gauges (m_misc).
// Left out because they change nothing: the tank1..tank4 / payload_loc / vvi_*_ms locals (written, never read), and
// `m_fuel3 = m_fuel[2]` / `m_fuel2 = m_fuel[1]` (the legacy per-tank datarefs are the same tanks, so the guarded copy
// writes the value they already have).
// The m_fuel tanks are read once per function into T[] and written through (Lua reads its own writes back).
#include "xt.h"

namespace t154 {
namespace xt {
namespace {

// script locals
double rp_refuel_ready, rp_test_push_count, fueling_cpmlt_23, refueler_set, refuel_refueler, refuel_refueler_set,
    fuel_was_set, start_refueling;
double tank1_req, tank2_l_req, tank2_r_req, tank3_l_req, tank3_r_req, tank4_req;
double tank1_cmplt, tank2_r_cmplt, tank2_l_cmplt, tank3_r_cmplt, tank3_l_cmplt, tank4_cmplt;
double cargo1_cmplt, cargo2_cmplt, kitchen_cmplt, pax_cmplt, pax1_cmplt, pax2_cmplt, pax3_cmplt, pax4_cmplt, pax5_cmplt,
    loading_cmplt;
double bus27, bus36, pump_test, fuel_press_1_corr, fuel_press_2_corr, fuel_press_3_corr, vyzov_bp_timer;
// script globals (plain Lua numbers, not datarefs)
double g_cargo1, g_cargo2, g_kitchen_load, g_pax1, g_pax2, g_pax3, g_pax4, g_pax5;

const char *const M_FUEL = "sim/flightmodel/weight/m_fuel";
const char *const SLIDER = "sim/cockpit2/switches/custom_slider_on";
enum { S_CARGO1 = 2, S_CARGO2 = 3, S_DOOR1 = 4, S_DOOR2 = 5, S_KITCHEN = 6, S_BP = 7 };
double T[6];
void load_tanks() { for (int i = 0; i < 6; i++) T[i] = sim(M_FUEL, i); }
void set_tank(int i, double v) { T[i] = v; sim_set(M_FUEL, v, i); }
void add_tank(int i, double d) { set_tank(i, T[i] + d); }
double slider(int k) { return sim(SLIDER, k); }
void set_slider(int k, double v) { sim_set(SLIDER, v, k); }

double pos0(double v) { return v > 0 ? v : 0; }   // math.max(0, v)
void board_write_stations() {
  const char *ST = "sim/flightmodel/weight/m_stations";
  sim_set(ST, pos0(g_cargo1), 0);
  sim_set(ST, pos0(g_cargo2), 1);
  sim_set(ST, xg(D_payload_crew_num) * 80, 2);
  sim_set(ST, xg(D_payload_cabin_num) * 80 + pos0(g_kitchen_load) + xg(D_payload_various), 3);
  sim_set(ST, pos0(g_pax1), 4);
  sim_set(ST, pos0(g_pax2), 5);
  sim_set(ST, pos0(g_pax3), 6);
  sim_set(ST, pos0(g_pax4), 7);
  sim_set(ST, pos0(g_pax5), 8);
}
void reset_tank_cmplt() { tank1_cmplt = tank2_r_cmplt = tank2_l_cmplt = tank3_r_cmplt = tank3_l_cmplt = tank4_cmplt = 0; }

// one refuelling step of the tanker (refueling) or of the refuel panel (rp_refueling); `count` adds to fuel_load_total
void fill_step(double passed, bool count, bool rp) {
  const D FLT = D_simc_fuel_load_total;
  auto add = [&](int i, double d) { add_tank(i, d); if (count) xs(FLT, xg(FLT) + d); };
  if (T[0] < tank1_req) { add(0, 13.333 * passed); return; }
  if (T[5] < 1725 && T[4] < 1725 && T[5] < tank3_l_req && T[4] < tank3_r_req) {
    if (T[5] < tank3_l_req) add(5, (T[4] < 1725 ? 6.6665 : 13.333) * passed);
    if (T[4] < tank3_r_req) add(4, (T[5] < 1725 ? 6.6665 : 13.333) * passed);
  } else {
    const double r = 13.33325 / (4 - fueling_cpmlt_23) * passed;
    if (T[5] < tank3_l_req) add(5, r);
    if (T[4] < tank3_r_req && (!rp || xg(D_simc_t154gnd_rp_azs_tank3R) > 0)) add(4, r);
    if (T[2] < tank2_r_req) add(2, r);
    if (T[3] < tank2_l_req) add(3, r);
  }
  const bool all23 = rp ? (T[2] > tank2_r_req && T[3] > tank2_l_req && T[4] > tank3_r_req && T[5] > tank3_l_req)
                        : (tank2_r_cmplt > 0 && tank2_l_cmplt > 0 && tank3_r_cmplt > 0 && tank3_l_cmplt > 0);
  if (all23 && T[1] < tank4_req) add(1, 13.33325 * passed);
}

void refueling() {
  const double passed = sim("sim/operation/misc/frame_rate_period");
  load_tanks();
  const D CR = D_simc_cargo_req, CL = D_simc_cargo_load, PR = D_simc_pax_req, PL = D_simc_pax_load,
          SLD = D_simc_start_smooth_loading, FLT = D_simc_fuel_load_total, TANKER = D_anim_fuel_tanker_call,
          CATER = D_anim_catering_call;
  const double rp_main_sw = xg(D_simc_t154gnd_rp_main_sw);
  if (sim("sim/flightmodel/failures/onground_all") > 0) {
    const double pc1 = xg(D_payload_cargo_1), pc2 = xg(D_payload_cargo_2), pc3 = xg(D_payload_kitchens);
    const double pp1 = xg(D_payload_zone_1) * 75, pp2 = xg(D_payload_zone_2) * 75, pp3 = xg(D_payload_zone_4) * 75,
                 pp4 = xg(D_payload_zone_5) * 75, pp5 = xg(D_payload_zone_6) * 75;
    if (xg(D_simc_payload_load_slow_btn_new) > 0) {
      fuel_was_set = 1;
      if (rp_main_sw < 1) {
        tank1_req = xg(D_payload_tank_1); tank2_r_req = xg(D_payload_tank_2R); tank2_l_req = xg(D_payload_tank_2L);
        tank3_r_req = xg(D_payload_tank_3R); tank3_l_req = xg(D_payload_tank_3L); tank4_req = xg(D_payload_tank_4);
      }
    }
    if (fuel_was_set > 0) {
      g_pax1 = g_pax2 = g_pax3 = g_pax4 = g_pax5 = 0;   // simDR_paxN = payload * 75 * 0
      g_cargo1 = g_cargo2 = g_kitchen_load = 0;
      if (pc1 + pc2 + pc3 - xg(CL) > 0) xs(CR, pc1 + pc2 + pc3 - xg(CL));
      else { xs(CL, pc1 + pc2 + pc3); xs(CR, 0); }
      const double pax = pp1 + pp2 + pp3 + pp4 + pp5;
      if (pax - xg(PL) > 0) xs(PR, pax - xg(PL));
      else { xs(PL, pax); xs(PR, 0); }
      if (T[0] > tank1_req) set_tank(0, tank1_req);
      if (T[2] > tank2_r_req) set_tank(2, tank2_r_req);
      if (T[3] > tank2_l_req) set_tank(3, tank2_l_req);
      if (T[4] > tank3_r_req) set_tank(4, tank3_r_req);
      if (T[5] > tank3_l_req) set_tank(5, tank3_l_req);
      if (T[1] > tank4_req) set_tank(1, tank4_req);
      if (xg(CR) > 0) {
        if (pc1 > 0) set_slider(S_CARGO1, 1);
        if (pc2 > 0) set_slider(S_CARGO2, 1);
      }
      if (pc3 - g_kitchen_load > 5) { xs(CATER, 1); set_slider(S_KITCHEN, 1); }
      if (xg(PR) > 0 && slider(S_DOOR2) == 0) set_slider(S_DOOR2, 1);
      xs(FLT, 0);
      fuel_was_set = 0;
      if (rp_main_sw < 1) start_refueling = 1;
      xs(SLD, 1);
      sim_set("sim/flightmodel/misc/cgz_ref_to_default", (xg(D_simc_t154_efb_cax_nf) - 45.0) * 5.2845 / 100);
      board_write_stations();
      reset_tank_cmplt();
      refueler_set = 0;
    }
    const double c23 = tank2_r_cmplt + tank2_l_cmplt + tank3_r_cmplt + tank3_l_cmplt;
    fueling_cpmlt_23 = c23 < 4 ? c23 : 3;
    xs(D_simc_fueling_cpmlt, tank1_cmplt + c23 + tank4_cmplt);
    loading_cmplt = cargo1_cmplt + cargo2_cmplt + kitchen_cmplt + pax1_cmplt + pax2_cmplt + pax3_cmplt + pax4_cmplt + pax5_cmplt;
    const double req_total = tank1_req + tank4_req + tank2_l_req + tank3_l_req + tank2_r_req + tank3_r_req;
    const double fuel_total = sim("sim/flightmodel/weight/m_fuel_total");
    if (std::fabs(req_total - fuel_total) < 300) xs(D_simc_fueling_cpmlt, 6);
    if (xg(SLD) > 0) xs(D_simc_fuel_req, rp_main_sw < 1 ? std::fabs(req_total - fuel_total) : 0);
    if (loading_cmplt == 8) { xs(SLD, 0); xs(CR, 0); xs(PR, 0); xs(PL, 0); xs(CL, 0); }
    if (rp_main_sw > 0) { start_refueling = 0; reset_tank_cmplt(); }
    if (xg(D_simc_fueling_cpmlt) == 6 && start_refueling > 0) {
      start_refueling = 0;
      if (xg(TANKER) > 0) xs(TANKER, 0);
      reset_tank_cmplt();
    }
    if (refueler_set > 0 && xg(TANKER) < 1 && start_refueling > 0) { start_refueling = 0; reset_tank_cmplt(); }
    if (xg(SLD) > 0) {
      board_write_stations();
      if (xg(D_anim_gear_blocks) < 1) xs(D_anim_gear_blocks, 1);
      if (pc1 > g_cargo1) g_cargo1 = g_cargo1 + 6 * passed;
      else { if (slider(S_CARGO1) > 0) set_slider(S_CARGO1, 0); cargo1_cmplt = 1; }
      if (pc2 > g_cargo2) g_cargo2 = g_cargo2 + 6 * passed;
      else { if (slider(S_CARGO2) > 0) set_slider(S_CARGO2, 0); cargo2_cmplt = 1; }
      if (pc3 > g_kitchen_load) g_kitchen_load = g_kitchen_load + 0.4 * passed;
      else {
        if (slider(S_KITCHEN) > 0) set_slider(S_KITCHEN, 0);
        kitchen_cmplt = 1;
        xs(CATER, 0);
        set_slider(S_KITCHEN, 0);
      }
      if (xg(CR) > 0) {
        xs(CL, g_cargo1 + g_cargo2 + g_kitchen_load);
        xs(CR, pc1 + pc2 + pc3 - xg(CL));
      }
      if (start_refueling < 1) {
        const double door1 = slider(S_DOOR1);
        if (pp1 > g_pax1) g_pax1 = g_pax1 + (3.5 + door1) * passed;
        else pax1_cmplt = 1;
        if (pp2 > g_pax2) g_pax2 = g_pax2 + (3.5 + door1) * passed;
        else {
          if (slider(S_DOOR1) > 0 && pax1_cmplt > 0) set_slider(S_DOOR1, 0);
          pax2_cmplt = 1;
        }
        if (pp3 > g_pax3) g_pax3 = g_pax3 + 3.5 * passed;
        else pax3_cmplt = 1;
        if (pp4 > g_pax4) { if (pax1_cmplt > 0 && pax2_cmplt > 0) g_pax4 = g_pax4 + 3.5 * passed; }
        else pax4_cmplt = 1;
        if (pp5 > g_pax5) { if (pax1_cmplt > 0 && pax2_cmplt > 0) g_pax5 = g_pax5 + 3.5 * passed; }
        else pax5_cmplt = 1;
        if (slider(S_DOOR2) > 0 && pax2_cmplt > 0 && pax3_cmplt > 0 && pax4_cmplt > 0 && pax5_cmplt > 0) set_slider(S_DOOR2, 0);
        xs(PL, g_pax1 + g_pax2 + g_pax3 + g_pax4 + g_pax5);
        board_write_stations();
        if (xg(PR) > 0) {
          xs(PL, g_pax1 + g_pax2 + g_pax3 + g_pax4 + g_pax5);
          xs(PR, pp1 + pp2 + pp3 + pp4 + pp5 - xg(PL));
        } else if (pax_cmplt < 1) {
          if (xg(CATER) > 0) xs(CATER, 0);
          if (slider(S_KITCHEN) > 0) set_slider(S_KITCHEN, 0);
          if (xg(D_anim_ladder_1_call) > 0) xs(D_anim_ladder_1_call, 0);
          if (xg(D_anim_ladder_2_call) > 0) xs(D_anim_ladder_2_call, 0);
          if (slider(S_DOOR1) > 0) set_slider(S_DOOR1, 0);
          if (slider(S_DOOR2) > 0) set_slider(S_DOOR2, 0);
          pax_cmplt = 1;
        }
      }
    } else {
      cargo1_cmplt = cargo2_cmplt = kitchen_cmplt = pax1_cmplt = pax2_cmplt = pax3_cmplt = pax4_cmplt = pax5_cmplt = 0;
      pax_cmplt = 0;
    }
    if (start_refueling > 0) {
      if (T[0] > tank1_req - 1 && tank1_cmplt < 1) tank1_cmplt = 1;
      if (T[1] > tank4_req - 1 && tank2_r_cmplt > 0 && tank2_l_cmplt > 0 && tank3_r_cmplt > 0 && tank3_l_cmplt > 0) tank4_cmplt = 1;
      if (T[2] > tank2_r_req - 1 && tank2_r_cmplt < 1) tank2_r_cmplt = 1;
      if (T[3] > tank2_l_req - 1 && tank2_l_cmplt < 1) tank2_l_cmplt = 1;
      if (T[4] > tank3_r_req - 1 && tank3_r_cmplt < 1) tank3_r_cmplt = 1;
      if (T[5] > tank3_l_req - 1 && tank3_l_cmplt < 1) tank3_l_cmplt = 1;
      if (xg(D_anim_gear_blocks) < 1) xs(D_anim_gear_blocks, 1);
      if (xg(D_anim_fuel_tanker) == 0 && xg(FLT) < 17600) {
        fill_step(passed, true, false);
      } else {
        if (xg(FLT) > 17600) {
          refueler_set = 0;
          xs(TANKER, 0);
          if (refuel_refueler_set < 1) { refuel_refueler = 50; refuel_refueler_set = 1; }
          if (refuel_refueler_set > 0 && refuel_refueler < 5) xs(FLT, 0);
        } else {
          refuel_refueler_set = 0;
          refuel_refueler = 0;
          if (refueler_set < 1) { xs(TANKER, 1); refueler_set = 1; }
        }
        if (refuel_refueler > 0) refuel_refueler = refuel_refueler - 1 * passed;
      }
    }
  }
  if (xg(D_payload_load_fast_btn) > 0) { xs(SLD, 0); start_refueling = 0; xs(PL, 0); xs(CL, 0); }
  if (sim("sim/flightmodel/position/groundspeed") > 2) {
    if (start_refueling > 0) start_refueling = 0;
    if (xg(SLD) > 0) xs(SLD, 0);
    if (xg(CR) > 0) xs(CR, 0);
    if (xg(PR) > 0) xs(PR, 0);
  }
}

void lamp_step(D lamp, bool up) {   // rp lamps: +-10/s, no clamp (the `< 1` / `> 0` guards only)
  const double v = xg(lamp);
  if (up) { if (v < 1) xs(lamp, v + 10 * sp()); }
  else if (v > 0) xs(lamp, v - 10 * sp());
}
void rp_refueling() {
  load_tanks();
  const double passed = sim("sim/operation/misc/frame_rate_period");
  const D CAP = D_simc_t154gnd_refuel_panel_cap;
  if (sim("sim/flightmodel/position/groundspeed") > 30) { if (xg(CAP) > 0.03) xs(CAP, 0.03); }
  else if (xg(CAP) == 0.03) xs(CAP, 1);
  const double main_sw = xg(D_simc_t154gnd_rp_main_sw);
  const double a1 = xg(D_simc_t154gnd_rp_azs_tank1), a4 = xg(D_simc_t154gnd_rp_azs_tank4),
               a2l = xg(D_simc_t154gnd_rp_azs_tank2L), a2r = xg(D_simc_t154gnd_rp_azs_tank2R),
               a3l = xg(D_simc_t154gnd_rp_azs_tank3L), a3r = xg(D_simc_t154gnd_rp_azs_tank3R);
  if (main_sw > 0) {
    static const double T2[4] = {2060, 3310, 5420, 9500}, T3[4] = {3785, 5035, 5405, 5405};
    const double mode = xg(D_simc_t154gnd_rp_main_mode);
    for (int m = 0; m < 4; m++) {
      if (mode != m) continue;
      tank1_req = 3300 * a1;
      tank2_r_req = T2[m] * a2r; tank2_l_req = T2[m] * a2l;
      tank3_r_req = T3[m] * a3r; tank3_l_req = T3[m] * a3l;
      if (m < 3) tank4_req = 0;
      else {
        const double m4 = xg(D_simc_t154gnd_rp_4t_mode);
        if (m4 == 0) tank4_req = 2000 * a4;
        else if (m4 == 1) tank4_req = 4000 * a4;
        else if (m4 == 2) tank4_req = 6595 * a4;
      }
    }
    xs(D_payload_tank_1, tank1_req); xs(D_payload_tank_2R, tank2_r_req); xs(D_payload_tank_2L, tank2_l_req);
    xs(D_payload_tank_3R, tank3_r_req); xs(D_payload_tank_3L, tank3_l_req); xs(D_payload_tank_4, tank4_req);
  }
  if (xg(D_simc_t154_efb_page) == 11 && main_sw > 0) xs(D_simc_t154_efb_page, 12);
  const double v36 = xg(D_elec_bus36_volt_left) + xg(D_elec_bus36_volt_right);
  rp_refuel_ready = (v36 > 5 && xg(D_anim_fuel_tanker) == 0 && main_sw > 0) ? 1 : 0;
  xs(D_simc_t154gnd_rp_lit, bus27 > 0 && xg(D_simc_t154gnd_rp_lit_sw) > 0 ? 1 : 0);
  const D L2R = D_simc_t154gnd_rp_tank2R_lamp, L2L = D_simc_t154gnd_rp_tank2L_lamp, L3R = D_simc_t154gnd_rp_tank3R_lamp,
          L3L = D_simc_t154gnd_rp_tank3L_lamp, L4 = D_simc_t154gnd_rp_tank4_lamp, L1 = D_simc_t154gnd_rp_tank1_lamp,
          LAZS = D_simc_t154gnd_rp_to_azs_lamp;
  if (v36 > 5 && main_sw > 0) {
    lamp_step(LAZS, a1 + a4 + a2l + a2r + a3l + a3r > 0);
    if (xg(D_simc_t154gnd_rp_test_push) < 1) {
      rp_test_push_count = 0;
      lamp_step(L2R, T[2] < tank2_r_req);
      lamp_step(L2L, T[3] < tank2_l_req);
      lamp_step(L3R, T[4] < tank3_r_req);
      lamp_step(L3L, T[5] < tank3_l_req);
      lamp_step(L4, T[1] < tank4_req);
      lamp_step(L1, T[0] < tank1_req);
    } else {
      if (rp_test_push_count < 6) rp_test_push_count = rp_test_push_count + 3 * sp();
      if (rp_test_push_count < 2) {
        lamp_step(L2R, false); lamp_step(L2L, false); lamp_step(L3R, false);
        lamp_step(L3L, false); lamp_step(L1, false); lamp_step(L4, false);
      } else {
        if (T[2] >= tank2_r_req) lamp_step(L2R, true);
        if (T[3] >= tank2_l_req) lamp_step(L2L, true);
        if (T[4] >= tank3_r_req) lamp_step(L3R, true);
        if (T[5] >= tank3_l_req) lamp_step(L3L, true);
        if (T[1] >= tank4_req) lamp_step(L4, true);
        if (T[0] >= tank1_req) lamp_step(L1, true);
      }
    }
  } else {
    xs(L4, 0); xs(L1, 0); xs(L2L, 0); xs(L3L, 0); xs(L2R, 0); xs(L3R, 0); xs(LAZS, 0);
  }
  if (rp_refuel_ready > 0) fill_step(passed, false, true);
}

void fuel_press(D raw, D rpm_hi, D rpm_lo, D out, double &corr) {
  const double hi = xg(rpm_hi);
  if (hi > 40) {
    if (hi - xg(rpm_lo) < 8.3) { if (corr > 0.1) corr = corr - 0.01; }
    else if (corr < 1) corr = corr + 0.01;
    else corr = 1;
  } else corr = 1;
  xs(out, xg(raw) * corr);
}

void m_misc() {
  if (xg(D_switchers_eng_fuel_buzzer_cap) < 1) xs(D_switchers_eng_fuel_buzzer, 1);
  if (xg(D_simc_vyzov_bp_button1) + xg(D_simc_vyzov_bp_button2) > 0 && bus27 > 0) vyzov_bp_timer = 60;
  if (vyzov_bp_timer > 0) {
    vyzov_bp_timer = vyzov_bp_timer - 1 * sp();
    if (vyzov_bp_timer < 5 && vyzov_bp_timer > 3) { xs(D_vyzov_bp_ready, 1); set_slider(S_BP, 1); }
    else xs(D_vyzov_bp_ready, 0);
  } else xs(D_vyzov_bp_ready, 0);
  if (vyzov_bp_timer > 0 && bus27 > 0) xs(D_lights_stuard_call, 1);
  if (xg(D_simc_b2_kontur_90th) < 1) { xs(D_switchers_ovhd_var_left, 0); xs(D_switchers_ovhd_var_right, 0); }
  if (xg(D_buttons_lamp_test_hydro) > 0 && bus27 > 0) {
    static const struct { D lamp; double t; } P[] = {
        {D_lights_small_fuel_pump_1, 0.8}, {D_lights_small_fuel_pump_2, 8.0}, {D_lights_small_fuel_pump_3, 1.6},
        {D_lights_small_fuel_pump_4, 1.4}, {D_lights_small_fuel_pump_10, 1.2}, {D_lights_small_fuel_pump_11, 1.0},
        {D_lights_small_fuel_pump_left_5, 2.9}, {D_lights_small_fuel_pump_left_6, 2.7},
        {D_lights_small_fuel_pump_left_7, 2.5}, {D_lights_small_fuel_pump_left_8, 2.3},
        {D_lights_small_fuel_pump_left_9, 2.1}, {D_lights_small_fuel_pump_right_5, 1.9},
        {D_lights_small_fuel_pump_right_6, 1.7}, {D_lights_small_fuel_pump_right_7, 1.5},
        {D_lights_small_fuel_pump_right_8, 1.3}, {D_lights_small_fuel_pump_right_8, 1.1},
        {D_lights_small_fuel_pump_right_9, 0.9}, {D_lights_small_fuel_tank2_left_fail, 0.7},
        {D_lights_small_fuel_tank2_right_fail, 0.5}, {D_lights_small_fuel_tank3_left_fail, 0.3},
        {D_lights_small_fuel_tank3_right_fail, 0.1}};
    for (auto &p : P) if (pump_test > p.t) xs(p.lamp, 0);
    pump_test = pump_test > 0 ? pump_test - 0.45 : 0;
  } else pump_test = 3;
  bus27 = (xg(D_elec_bus27_volt_left) > 5 || xg(D_elec_bus27_volt_right) > 5) ? 1 : 0;
  bus36 = (xg(D_elec_bus36_volt_left) > 5 || xg(D_elec_bus36_volt_right) > 5) ? 1 : 0;
  if (xg(D_simc_t154cfg_door_icing) > 0) {
    const char *ICE = "sim/flightmodel/failures/window_ice_unheated";
    if (xg(D_bleed_door_heat_tube_t) > 50) sim_set(ICE, sim(ICE) - 0.004 * sim("sim/operation/misc/frame_rate_period"));
    if (sim(ICE) > 0.3) {
      if (xg(D_anim_pax_door_1) > 0.2) xs(D_anim_pax_door_1, 0.2);
      if (xg(D_anim_pax_door_2) > 0.2) xs(D_anim_pax_door_2, 0.2);
      if (xg(D_anim_pax_door_3) > 0.2) xs(D_anim_pax_door_3, 0.2);
    }
  }
  fuel_press(D_gauges_eng_fuel_press_1, D_gauges_engine_rpm_high_1, D_gauges_engine_rpm_low_1, D_simc_gauges_eng_fuel_press_1_new, fuel_press_1_corr);
  fuel_press(D_gauges_eng_fuel_press_2, D_gauges_engine_rpm_high_2, D_gauges_engine_rpm_low_2, D_simc_gauges_eng_fuel_press_2_new, fuel_press_2_corr);
  fuel_press(D_gauges_eng_fuel_press_3, D_gauges_engine_rpm_high_3, D_gauges_engine_rpm_low_3, D_simc_gauges_eng_fuel_press_3_new, fuel_press_3_corr);
}

void after_physics() {
  m_misc();
  if (sim("sim/flightmodel/failures/onground_all") < 1 && sim("sim/flightmodel/position/y_agl") > 5) {
    if (xg(D_simc_start_smooth_loading) > 0) xs(D_simc_start_smooth_loading, 0);
    if (start_refueling > 0) start_refueling = 0;
    return;
  }
  refueling();
  rp_refueling();
}

void chunk() {
  rp_refuel_ready = rp_test_push_count = fueling_cpmlt_23 = refueler_set = refuel_refueler = refuel_refueler_set = 0;
  fuel_was_set = start_refueling = 0;
  tank1_req = tank2_l_req = tank2_r_req = tank3_l_req = tank3_r_req = tank4_req = 0;
  reset_tank_cmplt();
  cargo1_cmplt = cargo2_cmplt = kitchen_cmplt = pax_cmplt = pax1_cmplt = pax2_cmplt = pax3_cmplt = pax4_cmplt = pax5_cmplt = 0;
  loading_cmplt = bus27 = bus36 = pump_test = vyzov_bp_timer = 0;
  fuel_press_1_corr = fuel_press_2_corr = fuel_press_3_corr = 0;
  g_cargo1 = g_cargo2 = g_kitchen_load = g_pax1 = g_pax2 = g_pax3 = g_pax4 = g_pax5 = 0;
}

}  // namespace
T154_XT_SCRIPT(zmisc2, "T154.zmisc2", P_ZMISC2, chunk, nullptr, nullptr, after_physics)
}  // namespace xt
}  // namespace t154
