// Tu-154M native: port of xp154 Custom Module/electric_system/generators_logic.lua.
// Main generators 1..3 (GT40PCh6 on the engines) and the APU generator: frequency / voltage regulators, bus contactors,
// voltage / frequency protection, overload trips, sim generator switches. The PPO contactor sound is exported
// (g_snd.ppo[i]) for the sound port.
#include "elec_util.h"
#include "elec_snd.h"

namespace t154 { namespace elec { namespace gen {

static const D kVolt[4] = {D_elec_gen1_volt, D_elec_gen2_volt, D_elec_gen3_volt, D_elec_gen4_volt};
static const D kAmp[4] = {D_elec_gen1_amp, D_elec_gen2_amp, D_elec_gen3_amp, D_elec_gen4_amp};
static const D kOvl[4] = {D_elec_gen1_overload, D_elec_gen2_overload, D_elec_gen3_overload, D_elec_gen4_overload};
static const D kFreq[4] = {D_elec_gen_1_freq, D_elec_gen_2_freq, D_elec_gen_3_freq, D_elec_gen_4_freq};
static const D kWork[4] = {D_elec_gen1_work, D_elec_gen2_work, D_elec_gen3_work, D_elec_gen4_work};
static const D kRegFail[4] = {D_failures_gen_1_regulator_fail, D_failures_gen_2_regulator_fail,
                              D_failures_gen_3_regulator_fail, D_failures_gen_4_regulator_fail};
static const D kSw[3] = {D_switchers_eng_gen_1_on, D_switchers_eng_gen_2_on, D_switchers_eng_gen_3_on};
static const D kAuto[3] = {D_simc_elec_gen_1_bus_auto, D_simc_elec_gen_2_bus_auto, D_simc_elec_gen_3_bus_auto};
static const D kRpm[3] = {D_gauges_engine_rpm_high_1, D_gauges_engine_rpm_high_2, D_gauges_engine_rpm_high_3};
static const D kRun[3] = {D_elec_gen1_run, D_elec_gen2_run, D_elec_gen3_run};
static const char *const kSimFail[3] = {"sim/operation/failures/rel_genera0", "sim/operation/failures/rel_genera1",
                                        "sim/operation/failures/rel_genera2"};
static const double kFreqMul[3] = {400, 400.5, 399.5};
static const double kVoltTgt[4] = {118.5, 119.2, 118.8, 118.3};

static double counter[4];
static double on_last[3];
static double ovrld[4];
static double volt[4];
static double fail_timer[4];
static double amp_prev[4];
static double freq[4];
static int work[4];
static double sw_timer[3];

static void init() {
  counter[0] = counter[1] = counter[2] = 1;
  counter[3] = 0;
  for (int i = 0; i < 3; i++) { on_last[i] = get(kSw[i]); sw_timer[i] = 0; }
  for (int i = 0; i < 4; i++) {
    ovrld[i] = 0; volt[i] = 0; fail_timer[i] = 0; amp_prev[i] = 0; freq[i] = 400; work[i] = 0;
  }
}

static void update() {
  const double passed = dt();
  if (!(passed > 0) || !master()) return;

  for (int i = 0; i < 3; i++)
    if (sw_timer[i] > 0) sw_timer[i] = sw_timer[i] - passed;

  double rpm[4] = {get(kRpm[0]), get(kRpm[1]), get(kRpm[2]), get(D_eng_apu_n1)};
  double freq_tgt[4];
  for (int i = 0; i < 3; i++) freq_tgt[i] = kFreqMul[i] * std::fmin(1.0, rpm[i] / 40);
  freq_tgt[3] = 400 * rpm[3] / 99;
  const double gen4_volt_tgt = 118.3 * rpm[3] / 99;

  double amp[4];
  for (int i = 0; i < 4; i++) amp[i] = get(kAmp[i]);
  double avt[3];
  for (int i = 0; i < 3; i++) avt[i] = get(kAuto[i]);

  const double DC = b2i(get(D_elec_bus27_volt_left) > 13 || get(D_elec_bus27_volt_right) > 13);   // contactors need 27 V

  double gen_on[4];
  for (int i = 0; i < 3; i++) gen_on[i] = get(kSw[i]) * (1 - avt[i]);
  gen_on[3] = get(D_switchers_eng_apu_gen_on);
  for (int i = 0; i < 3; i++)
    if (gen_on[i] != on_last[i]) sw_timer[i] = 0.05;   // switch passes through 0
  for (int i = 0; i < 3; i++) on_last[i] = get(kSw[i]);

  int eng_work[4];
  for (int i = 0; i < 3; i++) eng_work[i] = rpm[i] > 48 ? 1 : 0;
  eng_work[3] = get(D_eng_apu_ready) > 0 ? 1 : 0;

  bool gfail[4];
  gfail[0] = sim(kSimFail[0]) == 6 || get(kOvl[0]) == 1 || fail_timer[0] >= 1;
  gfail[1] = sim(kSimFail[1]) == 6 || get(kOvl[1]) == 1;
  gfail[2] = sim(kSimFail[2]) == 6 || get(kOvl[2]) == 1;
  gfail[3] = get(kOvl[3]) == 1 || get(D_failures_apu_gen_fail) == 1;

  double on_bus[4];
  for (int i = 0; i < 3; i++) {
    int run = 0;
    if (std::fmax(std::fabs(gen_on[i]), avt[i]) * DC * eng_work[i] == 1 && !gfail[i]) run = 1;
    const double f = get(kRegFail[i]);
    freq[i] = freq[i] + (amp_prev[i] - amp[i]) / 20 * (1 + f * 5);   // load induced change
    if (run == 1) freq[i] = freq[i] - (freq[i] - freq_tgt[i]) * passed * 1.5 * (1 - f);   // frequency regulator
    else if (freq[i] > 0) freq[i] = freq[i] - passed * 40;
    volt[i] = volt[i] + (amp_prev[i] - amp[i]) / 30;
    volt[i] = (volt[i] - (volt[i] - kVoltTgt[i] * run) * passed * 3) * b2i(freq[i] > 100);   // voltage regulator
    // bus contactor
    if (freq[i] > 380 && volt[i] > 105 && fail_timer[i] < 1 && work[i] == 0 && (gen_on[i] != 0 || avt[i] == 1) &&
        sw_timer[i] <= 0) {
      work[i] = 1;
      if (freq[i] < 385) g_snd.ppo[i]++;   // PPO sound
    } else if (work[i] == 1 && (fail_timer[i] >= 1 || (gen_on[i] == 0 && avt[i] == 0) || sw_timer[i] > 0 || eng_work[i] == 0)) {
      work[i] = 0;
    }
    if (work[i] == 1) counter[i] = 1;
    else if (counter[i] > 0) counter[i] = 0;
    if (counter[i] > 1) counter[i] = 1;
    on_bus[i] = b2i(counter[i] == 1 && gen_on[i] == 1);
    // voltage / frequency protection
    if (volt[i] < 105 && gen_on[i] != 0 && counter[i] == 1) fail_timer[i] = fail_timer[i] + passed / 4;
    else if (volt[i] > 127 && gen_on[i] != 0 && counter[i] == 1) fail_timer[i] = fail_timer[i] + passed * 2;
    else if ((freq[i] < 375 || freq[i] > 420) && gen_on[i] != 0 && counter[i] == 1) fail_timer[i] = fail_timer[i] + passed / 10;
    else if (gen_on[i] == 0) fail_timer[i] = 0;
    amp_prev[i] = amp[i];
  }

  // APU generator
  {
    int run = 0;
    if (gen_on[3] * eng_work[3] * DC == 1 && !gfail[3]) run = 1;
    on_bus[3] = b2i(counter[3] == 1 && gen_on[3] == 1);
    const double f = get(kRegFail[3]);
    freq[3] = freq_tgt[3] * run;
    if (on_bus[3] == 1) {
      volt[3] = volt[3] + (amp_prev[3] - amp[3]) / 30;
      volt[3] = (volt[3] - (volt[3] - gen4_volt_tgt) * passed * 2) * (1 - f) * counter[3] * gen_on[3];
    } else {
      volt[3] = gen4_volt_tgt * (1 - f) * run;
    }
    if (freq[3] > 380 && volt[3] > 105 && fail_timer[3] < 1 && work[3] == 0 && gen_on[3] != 0) work[3] = 1;
    else if (work[3] == 1 && (fail_timer[3] >= 1 || gen_on[3] == 0 || eng_work[3] == 0)) work[3] = 0;
    if (work[3] == 1) counter[3] = counter[3] + passed * 40;   // small connection delay
    else if (counter[3] > 0) counter[3] = 0;
    if (counter[3] > 1) counter[3] = 1;
    if (volt[3] < 105 && gen_on[3] != 0 && counter[3] == 1) fail_timer[3] = fail_timer[3] + passed / 4;
    else if (volt[3] > 127 && gen_on[3] != 0 && counter[3] == 1) fail_timer[3] = fail_timer[3] + passed * 2;
    else if ((freq[3] < 375 || freq[3] > 420) && gen_on[3] != 0 && counter[3] == 1) fail_timer[3] = fail_timer[3] + passed / 10;
    else if (gen_on[3] == 0) fail_timer[3] = 0;
    amp_prev[3] = amp[3];
  }

  // overload trips
  for (int i = 0; i < 4; i++) {
    if (amp[i] > 170) ovrld[i] = 6;
    else if (amp[i] > 145) ovrld[i] = ovrld[i] + passed;
    else ovrld[i] = 0;
    if (ovrld[i] > 5) setf(kOvl[i], 1);
    else if (gen_on[i] == 0) setf(kOvl[i], 0);
  }

  // sim generator switches
  for (int i = 0; i < 3; i++) simsetf("sim/cockpit/electrical/generator_on", volt[i] * gen_on[i] > 0 ? 1 : 0, i);
  simsetf("sim/cockpit2/electrical/APU_generator_on", volt[3] * gen_on[3] > 0 ? 1 : 0);

  for (int i = 0; i < 4; i++) {
    setf(kVolt[i], volt[i]);
    setf(kFreq[i], freq[i]);
    setf(kWork[i], on_bus[i]);
  }
  for (int i = 0; i < 3; i++) setf(kRun[i], work[i]);
}

}  // namespace gen
}  // namespace elec
}  // namespace t154

T154_SYSTEM(elec_generators, 121, ::t154::elec::gen::init, ::t154::elec::gen::update)
