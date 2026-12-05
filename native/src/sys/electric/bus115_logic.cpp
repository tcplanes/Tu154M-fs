// Tu-154M native: port of xp154 Custom Module/electric_system/bus115_logic.lua.
// 115/200 V busses 1 / 2 / 3 and the L / R essential ("avtonomnye") busses: which generator / APU gen / GPU feeds which
// bus, generator loads, bus frequencies, galley / anti-ice blocks, GPU frequency.
#include "elec_util.h"

namespace t154 { namespace elec { namespace b115 {

static double freq_5 = 400;
static double gpu_load_prev = 0;
static double gpu_freq_tgt = 400;

static void init() {
  freq_5 = 400;
  gpu_load_prev = 0;
  gpu_freq_tgt = 400 + rnd_int(-2, 2);
}

static void update() {
  const double passed = dt();
  if (!(passed > 0)) return;

  double bus1_volt = 0, bus2_volt = 0, bus3_volt = 0;
  double bus1_freq = 0, bus2_freq = 0, bus3_freq = 0, avt1_freq = 0, avt2_freq = 0;
  double gen1_load = 0, gen2_load = 0, gen3_load = 0, gen4_load = 0, gpu_load = 0;
  const double freq_1 = get(D_elec_gen_1_freq), freq_2 = get(D_elec_gen_2_freq), freq_3 = get(D_elec_gen_3_freq),
               freq_4 = get(D_elec_gen_4_freq);
  const double bus1_amp = get(D_elec_bus115_1_amp), bus2_amp = get(D_elec_bus115_2_amp), bus3_amp = get(D_elec_bus115_3_amp);
  const double avtL_amp = get(D_elec_avto_L_amp) + get(D_elec_vu1_amp) * 27 / 200 / 1.7 / 0.8;
  const double avtR_amp = get(D_elec_avto_R_amp);
  const double gen1_volt = get(D_elec_gen1_volt), gen2_volt = get(D_elec_gen2_volt), gen3_volt = get(D_elec_gen3_volt),
               gen4_volt = get(D_elec_gen4_volt), gpu_volt = get(D_elec_gpu_volt);
  const bool dist_ok = get(D_failures_gen_dist_fail) == 0;
  const bool gen1_work = get(D_elec_gen1_work) == 1 && dist_ok;
  const bool gen2_work = get(D_elec_gen2_work) == 1 && dist_ok;
  const bool gen3_work = get(D_elec_gen3_work) == 1 && dist_ok;
  const bool gen4_work = get(D_elec_gen4_work) == 1;
  const bool gpu_work = get(D_elec_gpu_work) == 1;
  double avtL_volt = 0, avtR_volt = 0;
  const double avt_1 = get(D_simc_elec_gen_1_bus_auto), avt_2 = get(D_simc_elec_gen_2_bus_auto), avt_3 = get(D_simc_elec_gen_3_bus_auto);
  const bool pos = get(D_antiice_ai_115_2_cc) > 0;
  double pos_block = 0;

  const bool g1 = gen1_work && avt_1 == 0, g2 = gen2_work && avt_2 == 0, g3 = gen3_work && avt_3 == 0;
#define BUS(v1, v2, v3, f1, f2, f3) do { bus1_volt = v1; bus2_volt = v2; bus3_volt = v3; bus1_freq = f1; bus2_freq = f2; bus3_freq = f3; } while (0)
#define LOAD(l1, l2, l3, l4, l5) do { gen1_load = l1; gen2_load = l2; gen3_load = l3; gen4_load = l4; gpu_load = l5; } while (0)
  if (g1 && g2 && g3) {   // all 3 gens
    BUS(gen1_volt, gen2_volt, gen3_volt, freq_1, freq_2, freq_3);
    LOAD(bus1_amp + avtL_amp, bus2_amp, bus3_amp + avtR_amp, 0, 0);
  } else if (g2 && g3 && pos) {
    BUS(gen3_volt, gen2_volt, gen3_volt, freq_3, freq_2, freq_3);
    LOAD(0, bus2_amp, bus3_amp + avtR_amp + bus1_amp + avtL_amp, 0, 0);
  } else if (g2 && g3) {
    BUS(gen2_volt, gen2_volt, gen3_volt, freq_2, freq_2, freq_3);
    LOAD(0, bus2_amp + bus1_amp + avtL_amp, bus3_amp + avtR_amp, 0, 0);
  } else if (g1 && g3 && gpu_work) {
    BUS(gen1_volt, gpu_volt, gen3_volt, freq_1, freq_5, freq_3);
    LOAD(bus1_amp + avtL_amp, 0, bus3_amp + avtR_amp, 0, bus2_amp);
  } else if (g1 && g3 && pos) {
    BUS(gen3_volt, gen1_volt, gen3_volt, freq_3, freq_1, freq_3);
    LOAD(bus2_amp, 0, bus3_amp + avtR_amp + bus1_amp + avtL_amp, 0, 0);
  } else if (g1 && g3) {
    BUS(gen1_volt, gen1_volt, gen3_volt, freq_1, freq_1, freq_3);
    LOAD(bus1_amp + bus2_amp + avtL_amp, 0, bus3_amp + avtR_amp, 0, 0);
  } else if (g1 && g2 && gpu_work) {
    BUS(gen1_volt, gen2_volt, gpu_volt, freq_1, freq_2, freq_5);
    LOAD(bus1_amp + avtL_amp, bus2_amp + avtR_amp, 0, 0, bus3_amp);
  } else if (g1 && g2 && pos) {
    BUS(gen1_volt, gen2_volt, gen1_volt, freq_1, freq_2, freq_1);
    LOAD(bus1_amp + avtL_amp + bus3_amp + avtR_amp, bus2_amp, 0, 0, 0);
  } else if (g1 && g2) {
    BUS(gen1_volt, gen2_volt, gen2_volt, freq_1, freq_2, freq_2);
    LOAD(bus1_amp + avtL_amp, bus2_amp + bus3_amp + avtR_amp, 0, 0, 0);
  } else if (g1 && gen4_work) {
    BUS(gen1_volt, gen4_volt, gen1_volt, freq_1, freq_4, freq_1);
    LOAD(bus1_amp + bus3_amp + avtL_amp + avtR_amp, 0, 0, bus2_amp, 0);
  } else if (g2 && gen4_work) {
    BUS(gen2_volt, gen4_volt, gen2_volt, freq_2, freq_4, freq_2);
    LOAD(0, bus1_amp + bus3_amp + avtL_amp + avtR_amp, 0, bus2_amp, 0);
  } else if (g3 && gen4_work) {
    BUS(gen3_volt, gen4_volt, gen3_volt, freq_3, freq_4, freq_3);
    LOAD(0, 0, bus1_amp + bus3_amp + avtL_amp + avtR_amp, bus2_amp, 0);
  } else if (g1 && gpu_work) {
    BUS(gen1_volt, gpu_volt, gpu_volt, freq_1, freq_5, freq_5);
    LOAD(bus1_amp + avtL_amp, 0, 0, 0, bus2_amp + bus3_amp + avtR_amp);
  } else if (g2 && gpu_work) {
    BUS(gpu_volt, gen2_volt, gpu_volt, freq_5, freq_2, freq_5);
    LOAD(0, bus2_amp, 0, 0, bus1_amp + bus3_amp + avtL_amp + avtR_amp);
  } else if (g3 && gpu_work) {
    BUS(gpu_volt, gpu_volt, gen3_volt, freq_5, freq_5, freq_3);
    LOAD(0, 0, bus3_amp + avtR_amp, 0, bus1_amp + bus2_amp + avtL_amp);
  } else if (g1) {
    BUS(gen1_volt, 0, gen1_volt, freq_1, 0, freq_1);
    LOAD(bus1_amp + bus3_amp + avtL_amp + avtR_amp, 0, 0, 0, 0);
    pos_block = 1;
  } else if (g2) {
    BUS(gen2_volt, 0, gen2_volt, freq_2, 0, freq_2);
    LOAD(0, bus1_amp + bus3_amp + avtL_amp + avtR_amp, 0, 0, 0);
    pos_block = 1;
  } else if (g3) {
    BUS(gen3_volt, 0, gen3_volt, freq_3, 0, freq_3);
    LOAD(0, 0, bus1_amp + bus3_amp + avtL_amp + avtR_amp, 0, 0);
    pos_block = 1;
  } else if (gen4_work && gpu_work) {
    BUS(gen4_volt, gen4_volt, gpu_volt, freq_4, freq_4, freq_5);
    LOAD(0, 0, 0, bus1_amp + bus2_amp + avtL_amp, bus3_amp + avtR_amp);
    pos_block = 1;
  } else if (gpu_work) {
    BUS(gpu_volt, gpu_volt, gpu_volt, freq_5, freq_5, freq_5);
    LOAD(0, 0, 0, 0, bus1_amp + bus2_amp + bus3_amp + avtL_amp + avtR_amp);
  } else if (gen4_work) {
    BUS(gen4_volt, gen4_volt, gen4_volt, freq_4, freq_4, freq_4);
    LOAD(0, 0, 0, bus1_amp + bus2_amp + bus3_amp + avtL_amp + avtR_amp, 0);
  } else {
    BUS(0, 0, 0, 0, 0, 0);
    LOAD(0, 0, 0, 0, 0);
  }
#undef BUS
#undef LOAD

  // L / R AC essential busses
  if (avt_1 > 0 && avt_2 == 0 && avt_3 == 0) {
    avtL_volt = gen1_volt; avtR_volt = bus3_volt; gen1_load = avtL_amp; avt1_freq = freq_1; avt2_freq = bus3_freq;
  } else if (avt_1 > 0 && avt_2 > 0 && avt_3 == 0) {
    if (gen1_volt > 100) {
      avtL_volt = gen1_volt; avtR_volt = gen2_volt; avt1_freq = freq_1; avt2_freq = freq_2; gen1_load = avtL_amp; gen2_load = avtR_amp;
    } else {
      avtL_volt = gen2_volt; avtR_volt = gen2_volt; avt1_freq = freq_2; avt2_freq = freq_2; gen2_load = avtL_amp + avtR_amp;
    }
  } else if (avt_1 == 0 && avt_2 == 0 && avt_3 == 1) {
    avtL_volt = bus1_volt; avtR_volt = gen3_volt; avt1_freq = bus1_freq; avt2_freq = freq_3; gen3_load = avtR_amp;
  } else if (avt_1 == 0 && avt_2 > 0 && avt_3 > 0) {
    if (gen3_volt > 100 && gen1_volt > 100) {
      avtL_volt = bus1_volt; avtR_volt = gen3_volt; avt1_freq = bus1_freq; avt2_freq = freq_3; gen3_load = avtR_amp;
    } else if (gen3_volt > 100 && gen1_volt < 100) {
      avtL_volt = gen2_volt; avtR_volt = gen3_volt; avt1_freq = freq_2; avt2_freq = freq_3; gen2_load = avtL_amp; gen3_load = avtR_amp;
    } else if (gen3_volt < 100 && gen1_volt > 100) {
      avtL_volt = bus1_volt; avtR_volt = gen2_volt; avt1_freq = bus1_freq; avt2_freq = freq_2; gen2_load = avtR_amp;
    } else if (gen3_volt < 100 && gen1_volt < 100) {
      avtL_volt = gen2_volt; avtR_volt = gen2_volt; avt1_freq = freq_2; avt2_freq = freq_2; gen2_load = avtL_amp + avtR_amp;
    }
  } else if (avt_1 == 1 && avt_2 == 0 && avt_3 == 1) {
    avtL_volt = gen1_volt; avtR_volt = gen3_volt; avt1_freq = freq_1; avt2_freq = freq_3; gen1_load = avtL_amp; gen3_load = avtR_amp;
  } else if (avt_1 + avt_2 + avt_3 > 2.5) {
    if (gen1_volt > 100 && gen2_volt > 100 && gen3_volt > 100) {
      avtL_volt = gen1_volt; gen1_load = avtL_amp; avtR_volt = gen3_volt; gen3_load = avtR_amp; avt1_freq = freq_1; avt2_freq = freq_3;
    } else if (gen1_volt < 100 && gen2_volt > 100 && gen3_volt > 100) {
      avtL_volt = gen2_volt; gen2_load = avtL_amp; avtR_volt = gen3_volt; gen3_load = avtR_amp; avt1_freq = freq_2; avt2_freq = freq_3;
    } else if (gen1_volt > 100 && gen2_volt > 100 && gen3_volt < 100) {
      avtL_volt = gen1_volt; gen1_load = avtL_amp; avtR_volt = gen2_volt; gen2_load = avtR_amp; avt1_freq = freq_1; avt2_freq = freq_2;
    } else if (gen1_volt < 100 && gen2_volt > 100 && gen3_volt < 100) {
      avtL_volt = gen2_volt; avtR_volt = gen2_volt; gen2_load = avtL_amp + avtR_amp; avt1_freq = freq_2; avt2_freq = freq_2;
    } else if (gen1_volt < 100 && gen2_volt < 100 && gen3_volt > 100) {
      avtL_volt = bus1_volt; avtR_volt = gen3_volt; gen3_load = avtR_amp; avt1_freq = 0; avt2_freq = freq_3;
    } else if (gen1_volt > 100 && gen2_volt < 100 && gen3_volt > 100) {
      avtL_volt = gen1_volt; avtR_volt = gen3_volt; gen1_load = avtL_amp; gen3_load = avtR_amp; avt1_freq = freq_1; avt2_freq = freq_3;
    } else if (gen1_volt > 100 && gen2_volt < 100 && gen3_volt < 100) {
      avtL_volt = gen1_volt; avtR_volt = bus3_volt; gen1_load = avtL_amp; avt1_freq = freq_1; avt2_freq = 0;
    }
  } else if (avt_1 == 0 && avt_2 == 1 && avt_3 == 0) {
    if (bus1_volt < 100 && bus3_volt < 100) {
      avtL_volt = gen2_volt; avtR_volt = gen2_volt; gen2_load = avtL_amp + avtR_amp; avt1_freq = freq_2; avt2_freq = freq_2;
    } else if (bus1_volt > 100 && bus3_volt < 100) {
      avtL_volt = bus1_volt; avtR_volt = gen2_volt; gen2_load = avtR_amp; avt1_freq = bus1_freq; avt2_freq = freq_2;
    } else if (bus1_volt < 100 && bus3_volt > 100) {
      avtL_volt = gen2_volt; avtR_volt = bus3_volt; gen2_load = avtL_amp; avt1_freq = freq_2; avt2_freq = bus3_freq;
    } else if (bus1_volt > 100 && bus3_volt > 100) {
      avtL_volt = bus1_volt; avtR_volt = bus3_volt; avt1_freq = bus1_freq; avt2_freq = bus3_freq;
    }
  } else {
    avtL_volt = bus1_volt; avtR_volt = bus3_volt; avt1_freq = bus1_freq; avt2_freq = bus3_freq;
  }

  double gal_block = 0;   // galley bus blocked with anti-ice on and fewer than 3 generators
  if (pos && b2i(gen1_work) + b2i(gen2_work) + b2i(gen3_work) + b2i(gen4_work) < 3) gal_block = 1;
  const double new_tech = b2i(get(D_simc_t154cfg_hide_def) == 0);
  const double fail_5 = get(D_failures_gpu_regulator_fail);
  freq_5 = freq_5 - (gpu_load - gpu_load_prev) / 20 * (1 + fail_5 * 5);
  freq_5 = freq_5 - (freq_5 - gpu_freq_tgt + fail_5 * 15) * passed * 0.7 * (1 + new_tech);
  gpu_load_prev = gpu_load;

  if (master()) {
    setf(D_elec_bus115_1_volt, bus1_volt);
    setf(D_elec_bus115_2_volt, bus2_volt);
    setf(D_elec_bus115_3_volt, bus3_volt);
    setf(D_elec_avto_L_volt, avtL_volt);
    setf(D_elec_avto_R_volt, avtR_volt);
    setf(D_elec_kitchen_block, gal_block);
    setf(D_elec_pos_block, pos_block);
    setf(D_elec_gen1_amp, gen1_load);
    setf(D_elec_gen2_amp, gen2_load);
    setf(D_elec_gen3_amp, gen3_load);
    setf(D_elec_gen4_amp, gen4_load);
    setf(D_elec_gpu_amp, gpu_load);
    setf(D_elec_gpu_freq, freq_5 * b2i(gpu_volt > 100));
    setf(D_elec_bus115_1_freq, bus1_freq);
    setf(D_elec_bus115_2_freq, bus2_freq);
    setf(D_elec_bus115_3_freq, bus3_freq);
    setf(D_elec_bus115_avt_l_freq, avt1_freq);
    setf(D_elec_bus115_avt_r_freq, avt2_freq);
  }
}

}  // namespace b115
}  // namespace elec
}  // namespace t154

T154_SYSTEM(elec_bus115, 125, ::t154::elec::b115::init, ::t154::elec::b115::update)
