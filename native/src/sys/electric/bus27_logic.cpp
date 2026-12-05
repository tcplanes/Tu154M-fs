// Tu-154M native: port of xp154 Custom Module/electric_system/bus27_logic.lua.
// 27 V busses L / R: sources VU-1 / VU-2 / VU-res (rectifiers from 115 V), batteries 1+3 / 2+4, bus tie, APU start
// mode (busses tied, batteries split between starter and busses). Also the shared-cockpit "effective" gear deflection,
// reverser and burning-fuel values (xp154 put them here). The inverter sounds are exported in g_snd for the sound port.
#include "elec_util.h"
#include "elec_snd.h"

namespace t154 { namespace elec { namespace b27 {

static double invert_counter[3];
static double power_prev[3];
static double inv_gain[3];
static bool vu_overload[3];
static bool vu_work[3];
static double vu3_connR = 0;
static double source_L = 0, source_R = 0;

static const D kBurnHost[3] = {D_sc_burn_host_0, D_sc_burn_host_1, D_sc_burn_host_2};
static const D kBurnEff[3] = {D_sc_burn_eff_0, D_sc_burn_eff_1, D_sc_burn_eff_2};

static void init() {
  for (int i = 0; i < 3; i++) {
    invert_counter[i] = 0; power_prev[i] = 0; inv_gain[i] = 0; vu_overload[i] = false; vu_work[i] = false;
  }
  vu3_connR = 0;
  source_L = source_R = 0;
}

static void logic() {
  const bool MASTER = master();
  // shared cockpit: effective gear deflection / reversers / burning fuel (host value on a participant)
  double gdefl = sim("sim/flightmodel2/gear/tire_vertical_deflection_mtr", 1);
  if (MASTER) setf(D_sc_gear_defl_host, gdefl); else gdefl = get(D_sc_gear_defl_host);
  double gd0 = sim("sim/flightmodel2/gear/tire_vertical_deflection_mtr", 0);
  double gd2 = sim("sim/flightmodel2/gear/tire_vertical_deflection_mtr", 2);
  if (MASTER) { setf(D_sc_gear_defl_host_nose, gd0); setf(D_sc_gear_defl_host_right, gd2); }
  else { gd0 = get(D_sc_gear_defl_host_nose); gd2 = get(D_sc_gear_defl_host_right); }
  setf(D_sc_gear_defl_eff_0, gd0);
  setf(D_sc_gear_defl_eff_1, gdefl);
  setf(D_sc_gear_defl_eff_2, gd2);
  double rv0 = sim("sim/flightmodel2/engines/thrust_reverser_deploy_ratio", 0);
  double rv2 = sim("sim/flightmodel2/engines/thrust_reverser_deploy_ratio", 2);
  if (MASTER) { setf(D_sc_rev_host_0, rv0); setf(D_sc_rev_host_2, rv2); }
  else { rv0 = get(D_sc_rev_host_0); rv2 = get(D_sc_rev_host_2); }
  setf(D_sc_rev_eff_0, rv0);
  setf(D_sc_rev_eff_2, rv2);
  for (int n = 0; n < 3; n++) {
    double b;
    if (MASTER) { b = sim("sim/flightmodel2/engines/engine_is_burning_fuel", n); setf(kBurnHost[n], b); }
    else b = get(kBurnHost[n]);
    setf(kBurnEff[n], b);
  }

  const double vu1_sw = get(D_switchers_eng_bus27_vu1);
  const double vu2_sw = get(D_switchers_eng_bus27_vu2);
  double bus_volt_L = 0, bus_volt_R = 0;

  const double bw1 = get(D_switchers_eng_bat1_on) * (1 - get(D_failures_bat_1_kz)) * (1 - get(D_failures_bat_1_fail));
  const double bw2 = get(D_switchers_eng_bat2_on) * (1 - get(D_failures_bat_2_kz)) * (1 - get(D_failures_bat_2_fail));
  const double bw3 = get(D_switchers_eng_bat3_on) * (1 - get(D_failures_bat_3_kz)) * (1 - get(D_failures_bat_3_fail));
  const double bw4 = get(D_switchers_eng_bat4_on) * (1 - get(D_failures_bat_4_kz)) * (1 - get(D_failures_bat_4_fail));
  const double bv1 = get(D_elec_bat_volt_1), bv2 = get(D_elec_bat_volt_2), bv3 = get(D_elec_bat_volt_3), bv4 = get(D_elec_bat_volt_4);

  const double rabota_apd_vsu = get(D_elec_apu_apd_working) + get(D_elec_apu_start_seq);
  const double vu_res_test = get(D_simc_gauges_elec_vu_res_test);
  // can the VUs produce power
  vu_work[0] = get(D_elec_avto_L_volt) >= 100 && get(D_failures_vu1_fail) == 0 && !vu_overload[0] && vu1_sw == 1;
  vu_work[1] = get(D_elec_bus115_3_volt) >= 100 && get(D_failures_vu2_fail) == 0 && !vu_overload[1] && vu2_sw == 1;
  // VU res: not on the ground except via the test switch; powers only the left DC bus
  vu_work[2] = (get(D_elec_bus115_1_volt) >= 100 || get(D_elec_bus115_3_volt) >= 100) && get(D_failures_vu3_fail) == 0 &&
               !vu_overload[2] &&
               ((gdefl < 0.05 && (vu1_sw == -1 || vu2_sw == -1 || !vu_work[0] || !vu_work[1])) || vu_res_test != 0 ||
                (rabota_apd_vsu > 0 && (vu_work[0] || vu_work[1])));
  const bool vu1_work = vu_work[0], vu2_work = vu_work[1], vu3_work = vu_work[2];

  setf(D_elec_vu1_volt, (vu1_work && invert_counter[0] > 0.1) ? 28.5 : 0);
  setf(D_elec_vu2_volt, (vu2_work && invert_counter[1] > 0.1) ? 28.5 : 0);
  setf(D_elec_vu_res_volt, (vu3_work && invert_counter[2] > 0.1) ? 28.5 : 0);

  const double vu3 = b2i(vu3_work);
  double vu1_conn = 0, vu2_conn = 0, vu3_connL = 0;
  if (vu1_work && vu1_sw == 1 && invert_counter[0] > 0.1) vu1_conn = 1;
  if (vu2_work && vu2_sw == 1 && invert_counter[1] > 0.1) vu2_conn = 1;
  if (vu3_work && (((vu1_sw == -1 || !vu1_work) && gdefl < 0.05) || vu_res_test == -1) && invert_counter[2] > 0.1) vu3_connL = 1;
  vu3_connR = 0;
  if (vu3_work && (((vu2_sw == -1 || !vu2_work) && gdefl < 0.05) || vu_res_test == 1) && invert_counter[2] > 0.1) vu3_connR = 1;

  // VU overload flags
  if (get(D_elec_vu1_amp) > 450) vu_overload[0] = true;
  else if (vu1_sw < 1) vu_overload[0] = false;
  if (get(D_elec_vu2_amp) > 450) vu_overload[1] = true;
  else if (vu2_sw < 1) vu_overload[1] = false;
  if (get(D_elec_vu_res_amp) > 450) vu_overload[2] = true;
  else if (vu1_sw > -1 && vu2_sw > -1) vu_overload[2] = false;

  const double bus_amp_L = get(D_elec_bus27_amp_left);
  const double bus_amp_R = get(D_elec_bus27_amp_right);
  const double apu_amp = get(D_elec_apu_start_cc);
  double apu_volt = get(D_elec_apu_start_bus);
  const double g1 = get(D_elec_gen1_work), g2 = get(D_elec_gen2_work), g3 = get(D_elec_gen3_work);

  auto bat_src_all = [&]() {
    setf(D_elec_bat_is_source_1, bw1); setf(D_elec_bat_is_source_2, bw2);
    setf(D_elec_bat_is_source_3, bw3); setf(D_elec_bat_is_source_4, bw4);
  };

  if (get(D_elec_apu_start_seq) == 1) {   // APU starter running
    setf(D_elec_bus_connected, 1);
    if ((vu1_conn == 1 || vu2_conn == 1 || vu3_work) && (gdefl > 0.05 || g1 == 0 || g2 == 0 || g3 == 0)) {   // VU source
      const double n_sources = b2i(vu1_conn > 0) + b2i(vu2_conn > 0) + b2i(vu3_work) + b2i(bw1 > 0) + b2i(bw2 > 0);
      const double n_aux = b2i(bw3 > 0) + b2i(bw4 > 0);
      source_L = 1; source_R = 1;
      bus_volt_L = 28.5; bus_volt_R = 28.5; apu_volt = 28.5;
      bat_src_all();
      const double nconn = vu1_conn + vu2_conn + vu3;
      setf(D_elec_vu1_amp, (bus_amp_L + bus_amp_R) * vu1_conn / nconn + (apu_amp / n_sources + apu_amp * (1 - std::fmax(n_aux, 0.0)) / 20) * vu1_conn);
      setf(D_elec_vu2_amp, (bus_amp_L + bus_amp_R) * vu2_conn / nconn + (apu_amp / n_sources + apu_amp * (1 - std::fmax(n_aux, 0.0)) / 20) * vu2_conn);
      setf(D_elec_vu_res_amp, (bus_amp_L + bus_amp_R) * vu3 / nconn + (apu_amp / n_sources + apu_amp * (1 - std::fmax(n_aux, 0.0)) / 20) * vu3);
      setf(D_elec_bat_amp_1, apu_amp / n_sources * b2i(bw1 > 0));
      setf(D_elec_bat_amp_2, apu_amp / n_sources * b2i(bw2 > 0));
      setf(D_elec_bat_amp_3, apu_amp * (3 - n_aux) / 20 * b2i(bw3 > 0));
      setf(D_elec_bat_amp_4, apu_amp * (3 - n_aux) / 20 * b2i(bw4 > 0));
      if (vu3_work && invert_counter[2] > 0.1) vu3_connR = 1;
    } else if (gdefl > 0.05) {   // batteries start the APU on the ground
      if ((bw1 + bw3 + bw2 + bw4) > 0) {
        source_L = 3; source_R = 3;
        bus_volt_L = (bv1 * bw1 + bv3 * bw3 + bv2 * bw2 + bv4 * bw4) / (bw1 + bw3 + bw2 + bw4);
        bus_volt_R = bus_volt_L; apu_volt = bus_volt_L;
        bat_src_all();
        setf(D_elec_vu1_amp, 0); setf(D_elec_vu2_amp, 0); setf(D_elec_vu_res_amp, 0);
        const double sw = bw1 + bw3 + bw2 + bw4;
        setf(D_elec_bat_amp_1, (bus_amp_L + bus_amp_R + apu_amp) * bw1 / sw);
        setf(D_elec_bat_amp_2, (bus_amp_L + bus_amp_R + apu_amp) * bw2 / sw);
        setf(D_elec_bat_amp_3, (bus_amp_L + bus_amp_R + apu_amp) * bw3 / sw);
        setf(D_elec_bat_amp_4, (bus_amp_L + bus_amp_R + apu_amp) * bw4 / sw);
      } else {
        source_L = 0; source_R = 0;
        bus_volt_L = 0; bus_volt_R = 0; apu_volt = 0;
        bat_src_all();
      }
    } else if (g1 == 0 && g2 == 0 && g3 == 0 && gdefl < 0.05) {   // air start from batteries only
      source_L = 3; source_R = 3;
      if (bw3 + bw4 > 0) {   // bat 3 + 4 feed the busses, bat 1 + 2 the starter
        bus_volt_L = (bv3 * bw3 + bv4 * bw4) / (bw3 + bw4);
        bus_volt_R = bus_volt_L;
        setf(D_elec_bat_amp_3, (bus_amp_L + bus_amp_R) * bw3 / (bw3 + bw4));
        setf(D_elec_bat_amp_4, (bus_amp_L + bus_amp_R) * bw4 / (bw2 + bw4));
      } else {
        bus_volt_L = 0; bus_volt_R = 0;
        setf(D_elec_bat_amp_3, 0); setf(D_elec_bat_amp_4, 0);
      }
      bat_src_all();
      if (bw1 + bw2 > 0) {
        apu_volt = (bv1 * bw1 + bv2 * bw2) / (bw1 + bw2);
        setf(D_elec_bat_amp_1, (apu_amp * bw1 / (bw1 + bw2)));
        setf(D_elec_bat_amp_2, (apu_amp * bw2 / (bw1 + bw2)));
      } else {
        apu_volt = 0;
        setf(D_elec_bat_amp_1, 0); setf(D_elec_bat_amp_2, 0);
      }
    } else {   // batteries in flight for the APU start (xp154: "shouldn't be used anymore")
      source_L = 3; source_R = 3;
      if (bw2 + bw4 > 0) {
        bus_volt_L = (bv3 * bw3 + bv4 * bw4) / (bw3 + bw4);
        bus_volt_R = bus_volt_L;
        setf(D_elec_bat_amp_3, (bus_amp_L + bus_amp_R) * bw3 / (bw3 + bw4));
        setf(D_elec_bat_amp_4, (bus_amp_L + bus_amp_R) * bw4 / (bw2 + bw4));
      } else {
        bus_volt_L = 0; bus_volt_R = 0;
        setf(D_elec_vu1_amp, 0); setf(D_elec_vu2_amp, 0); setf(D_elec_vu_res_amp, 0);
        setf(D_elec_bat_amp_1, 0); setf(D_elec_bat_amp_2, 0);
      }
      bat_src_all();
      if (bw1 + bw2 > 0) {
        apu_volt = (bv1 * bw1 + bv2 * bw2) / (bw1 + bw2);
        setf(D_elec_bat_amp_1, (apu_amp * bw1 / (bw1 + bw2)));
        setf(D_elec_bat_amp_2, (apu_amp * bw2 / (bw1 + bw2)));
      } else {
        apu_volt = 0;
        setf(D_elec_bat_amp_1, 0); setf(D_elec_bat_amp_2, 0);
      }
    }
  } else if (get(D_switchers_eng_bus27_connect) == 1 || get(D_eng_apu_system_on) == 1) {   // busses tied
    setf(D_elec_bus_connected, 1);
    if ((vu1_work && vu1_conn == 1) || (vu2_work && vu2_conn == 1) || (vu3_work && vu3_connL + vu3_connR > 0)) {
      source_L = 1; source_R = 1;
      bus_volt_L = 28.5; bus_volt_R = 28.5; apu_volt = 28.5;
      setf(D_elec_bat_is_source_1, 0); setf(D_elec_bat_is_source_2, 0);
      setf(D_elec_bat_is_source_3, 0); setf(D_elec_bat_is_source_4, 0);
      const double c3 = vu3_connL + vu3_connR;
      const double tot = bus_amp_L + bus_amp_R;
      if (vu1_conn + vu2_conn == 2 && c3 == 0) {
        setf(D_elec_vu1_amp, bus_amp_L); setf(D_elec_vu2_amp, bus_amp_R); setf(D_elec_vu_res_amp, 0);
      } else if (vu1_conn == 1 && vu2_conn == 0 && c3 == 0) {
        setf(D_elec_vu1_amp, tot); setf(D_elec_vu2_amp, 0); setf(D_elec_vu_res_amp, 0);
      } else if (vu1_conn == 0 && vu2_conn == 1 && c3 == 0) {
        setf(D_elec_vu2_amp, tot); setf(D_elec_vu1_amp, 0); setf(D_elec_vu_res_amp, 0);
      } else if (vu1_conn + vu2_conn == 0 && c3 > 0) {
        setf(D_elec_vu_res_amp, tot); setf(D_elec_vu1_amp, 0); setf(D_elec_vu2_amp, 0);
      } else if (vu1_conn == 1 && vu2_conn == 0 && c3 > 0) {
        setf(D_elec_vu1_amp, tot / 2); setf(D_elec_vu2_amp, 0); setf(D_elec_vu_res_amp, tot / 2);
      } else if (vu1_conn == 0 && vu2_conn == 1 && c3 > 0) {
        setf(D_elec_vu2_amp, bus_amp_R); setf(D_elec_vu1_amp, 0); setf(D_elec_vu_res_amp, bus_amp_L);
      } else if (vu1_conn == 1 && vu2_conn == 1 && c3 > 0) {
        setf(D_elec_vu1_amp, tot / 3); setf(D_elec_vu2_amp, tot / 3); setf(D_elec_vu_res_amp, tot / 3);
      }
      setf(D_elec_bat_amp_1, 0); setf(D_elec_bat_amp_2, 0); setf(D_elec_bat_amp_3, 0); setf(D_elec_bat_amp_4, 0);
    } else {
      if ((bw1 + bw3 + bw2 + bw4) > 0) {
        source_L = 3; source_R = 3;
        bus_volt_L = (bv1 * bw1 + bv3 * bw3 + bv2 * bw2 + bv4 * bw4) / (bw1 + bw3 + bw2 + bw4);
        bus_volt_R = bus_volt_L; apu_volt = bus_volt_L;
        bat_src_all();
        setf(D_elec_vu1_amp, 0); setf(D_elec_vu2_amp, 0); setf(D_elec_vu_res_amp, 0);
        const double sw = bw1 + bw3 + bw2 + bw4;
        setf(D_elec_bat_amp_1, (bus_amp_L + bus_amp_R) * bw1 / sw);
        setf(D_elec_bat_amp_2, (bus_amp_L + bus_amp_R) * bw2 / sw);
        setf(D_elec_bat_amp_3, (bus_amp_L + bus_amp_R) * bw3 / sw);
        setf(D_elec_bat_amp_4, (bus_amp_L + bus_amp_R) * bw4 / sw);
      } else {
        source_L = 0; source_R = 0;
        bus_volt_L = 0; bus_volt_R = 0; apu_volt = 0;
        bat_src_all();
      }
    }
  } else {   // normal work, busses split
    setf(D_elec_bus_connected, 0);
    apu_volt = 0;
    // left bus
    if (vu1_work && vu1_sw == 1) {
      source_L = 1; bus_volt_L = 28.5;
      setf(D_elec_bat_is_source_1, 0); setf(D_elec_bat_is_source_3, 0);
      setf(D_elec_vu1_amp, bus_amp_L); setf(D_elec_vu_res_amp, 0);
      setf(D_elec_bat_amp_1, 0); setf(D_elec_bat_amp_3, 0);
    } else if (vu3_work && vu1_sw == -1) {
      source_L = 2; bus_volt_L = 28.5;
      setf(D_elec_bat_is_source_1, 0); setf(D_elec_bat_is_source_3, 0);
      setf(D_elec_vu1_amp, 0); setf(D_elec_vu_res_amp, bus_amp_L);
      setf(D_elec_bat_amp_1, 0); setf(D_elec_bat_amp_3, 0);
    } else if (bw1 + bw3 > 0) {
      bus_volt_L = (bv1 * bw1 + bv3 * bw3) / (bw1 + bw3);
      source_L = 3;
      setf(D_elec_bat_is_source_1, bw1); setf(D_elec_bat_is_source_3, bw3);
      setf(D_elec_vu1_amp, 0); setf(D_elec_vu_res_amp, 0);
      setf(D_elec_bat_amp_1, bus_amp_L * bw1 / (bw1 + bw3));
      setf(D_elec_bat_amp_3, bus_amp_L * bw3 / (bw1 + bw3));
    } else {
      source_L = 0; bus_volt_L = 0;
      setf(D_elec_bat_is_source_1, 0); setf(D_elec_bat_is_source_3, 0);
      setf(D_elec_vu1_amp, 0); setf(D_elec_vu_res_amp, 0);
      setf(D_elec_bat_amp_1, 0); setf(D_elec_bat_amp_3, 0);
    }
    // right bus
    if (vu2_work && vu2_sw == 1) {
      source_R = 1; bus_volt_R = 28.5;
      setf(D_elec_bat_is_source_2, 0); setf(D_elec_bat_is_source_4, 0);
      setf(D_elec_vu2_amp, bus_amp_R);
      setf(D_elec_bat_amp_2, 0); setf(D_elec_bat_amp_4, 0);
    } else if (vu3_work && vu2_sw == -1) {
      source_R = 2; bus_volt_R = 28.5;
      setf(D_elec_bat_is_source_2, 0); setf(D_elec_bat_is_source_4, 0);
      setf(D_elec_vu2_amp, 0);
      setf(D_elec_vu_res_amp, get(D_elec_vu_res_amp) + bus_amp_R);
      setf(D_elec_bat_amp_2, 0); setf(D_elec_bat_amp_4, 0);
    } else if (bw2 + bw4 > 0) {
      bus_volt_R = (bv2 * bw2 + bv4 * bw4) / (bw2 + bw4);
      source_R = 3;
      setf(D_elec_bat_is_source_2, bw2); setf(D_elec_bat_is_source_4, bw4);
      setf(D_elec_vu2_amp, 0);
      setf(D_elec_bat_amp_2, bus_amp_R * bw2 / (bw2 + bw4));
      setf(D_elec_bat_amp_4, bus_amp_R * bw4 / (bw2 + bw4));
    } else {
      source_R = 0; bus_volt_R = 0;
      setf(D_elec_bat_is_source_2, 0); setf(D_elec_bat_is_source_4, 0);
      setf(D_elec_vu2_amp, 0);
      setf(D_elec_bat_amp_2, 0); setf(D_elec_bat_amp_4, 0);
    }
  }

  setf(D_elec_bus27_volt_left, bus_volt_L);
  setf(D_elec_bus27_volt_right, bus_volt_R);
  setf(D_elec_bus27_source_left, source_L);
  setf(D_elec_bus27_source_right, source_R);
  setf(D_elec_vu_res_to_L, vu3_connL);
  setf(D_elec_vu_res_to_R, vu3_connR);
  setf(D_elec_apu_start_bus, apu_volt);
}

static void update() {
  if (dt() > 0) logic();
  const double passed = dt();

  // inverter spin-up counters (they gate the VU outputs above) + sound state
  for (int i = 0; i < 3; i++) {
    const double w = b2i(vu_work[i]);
    if (w - power_prev[i] == 1) g_snd.vu_start[i]++;
    power_prev[i] = w;
    if (vu_work[i]) invert_counter[i] = invert_counter[i] + passed;
    else invert_counter[i] = invert_counter[i] - passed;
    if (invert_counter[i] > 1) invert_counter[i] = 1;
    else if (invert_counter[i] < 0) invert_counter[i] = 0;
    if (invert_counter[i] == 1) {
      if (inv_gain[i] < 1) inv_gain[i] = inv_gain[i] + passed * 8;
      else inv_gain[i] = 1;
    } else {
      inv_gain[i] = 0;
    }
    g_snd.vu_work[i] = vu_work[i];
    g_snd.invert_counter[i] = invert_counter[i];
    g_snd.inv_gain[i] = inv_gain[i];
  }
  const double f1 = get(D_elec_bus115_1_freq);
  double p1 = 995 + (f1 - 400) * 2.5;
  if (f1 < 300) p1 = 995 + (get(D_elec_bus115_avt_l_freq) - 400) * 2.5;
  const double p2 = 1005 + (get(D_elec_bus115_3_freq) - 400) * 2.5;
  g_snd.inv_pitch[0] = p1;
  g_snd.inv_pitch[1] = p2;
  g_snd.inv_pitch[2] = vu3_connR == 1 ? p2 : p1 + 5;
}

}  // namespace b27
}  // namespace elec
}  // namespace t154

T154_SYSTEM(elec_bus27, 124, ::t154::elec::b27::init, ::t154::elec::b27::update)
