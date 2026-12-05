// Tu-154M native: port of xp154 Custom Module/electric_system/battery_logic.lua (4 instances, electric_system.lua).
// Battery capacity / voltage / charge current / temperature. Also defines the shared elec helpers (rnd, g_snd).
#include "elec_util.h"
#include "elec_snd.h"

namespace t154 { namespace elec {

ElecSound g_snd;

static uint64_t g_rs = 0x9E3779B97F4A7C15ull;
double rnd() {
  g_rs ^= g_rs >> 12; g_rs ^= g_rs << 25; g_rs ^= g_rs >> 27;
  const uint64_t r = g_rs * 2685821657736338717ull;
  return (double)(r >> 11) * (1.0 / 9007199254740992.0);
}
int rnd_int(int lo, int hi) {
  if (hi < lo) return lo;
  int v = lo + (int)(rnd() * (double)(hi - lo + 1));
  return v > hi ? hi : v;
}

namespace bat {

static const double current_table[][2] = {{-5000, 0}, {0, 0}, {600, 100}, {1200, 500}, {1800, 1000}, {20000, 1000}};
static const double BAT_CURRENT_COEF = 2;   // A charge current per A*h missing
static const double KzTimer = 1;

struct Bat {
  D on, src, amp, cc, volt, bus, fail, kz, therm, tot;
  int simidx;
  double cap, kz_timer, thermo;
};
static Bat B[4] = {
  {D_switchers_eng_bat1_on, D_elec_bat_is_source_1, D_elec_bat_amp_1, D_elec_bat_cc_1, D_elec_bat_volt_1,
   D_elec_bus27_volt_left, D_failures_bat_1_fail, D_failures_bat_1_kz, D_elec_bat_therm_1, D_elec_bat_amp_tot_1, 0, 0, 0, 20},
  {D_switchers_eng_bat2_on, D_elec_bat_is_source_2, D_elec_bat_amp_2, D_elec_bat_cc_2, D_elec_bat_volt_2,
   D_elec_bus27_volt_right, D_failures_bat_2_fail, D_failures_bat_2_kz, D_elec_bat_therm_2, D_elec_bat_amp_tot_2, 1, 0, 0, 20},
  {D_switchers_eng_bat3_on, D_elec_bat_is_source_3, D_elec_bat_amp_3, D_elec_bat_cc_3, D_elec_bat_volt_3,
   D_elec_bus27_volt_left, D_failures_bat_3_fail, D_failures_bat_3_kz, D_elec_bat_therm_3, D_elec_bat_amp_tot_3, 2, 0, 0, 20},
  {D_switchers_eng_bat4_on, D_elec_bat_is_source_4, D_elec_bat_amp_4, D_elec_bat_cc_4, D_elec_bat_volt_4,
   D_elec_bus27_volt_right, D_failures_bat_4_fail, D_failures_bat_4_kz, D_elec_bat_therm_4, D_elec_bat_amp_tot_4, 3, 0, 0, 20},
};

static void init() {
  for (Bat &b : B) {
    b.cap = 25 - rnd() * 1.5;   // A*h, session random like xp154
    b.kz_timer = 0;
    b.thermo = 20;
  }
}

static void one(Bat &b, bool MASTER, double passed) {
  double MAXCAP = 45 + get(D_thermo_cockpit_temp);   // capacity drops below -20 C
  if (MAXCAP > 25) MAXCAP = 25;
  else if (MAXCAP < 0) MAXCAP = 0;
  if (b.cap > MAXCAP) b.cap = MAXCAP;

  const double bat_on = get(b.on);
  const double bat_amp = get(b.amp);
  const bool fail = get(b.fail) == 1;
  const bool kz = get(b.kz) == 1;
  simsetf("sim/cockpit2/electrical/battery_on", bat_on, b.simidx);
  if (!MASTER || !(passed > 0)) return;

  double bat_volt = 17 + ((b.cap - b.kz_timer) / 2.5) - 1.5 * bat_amp / 100;
  double tot_amp = 0;
  if (bat_on == 1) {
    if (get(b.src) == 1) {
      b.cap = b.cap - bat_amp * passed / 3600;
      bat_volt = 17 + ((b.cap - b.kz_timer) / 2.5) - 1.5 * bat_amp / 100;   // 2 V per 100 A
      if (b.cap < 2) bat_volt = 3;
      tot_amp = bat_amp;
      setf(b.cc, 0);
    } else {
      if (fail) { b.cap = 0; bat_volt = 3; MAXCAP = 0; }
      if (get(b.bus) > bat_volt && get(D_elec_apu_start_seq) == 0) bat_volt = get(b.bus);
      b.cap = b.cap + passed * 0.01;
      const double chrg = ((MAXCAP - b.cap) * BAT_CURRENT_COEF + interp(current_table, b.kz_timer)) * 3;
      setf(b.cc, chrg);
      tot_amp = -chrg;
    }
    if (kz && b.kz_timer < 1800) b.kz_timer = b.kz_timer + passed * KzTimer;   // thermal runaway
    MAXCAP = MAXCAP - b.kz_timer;
    setf(b.volt, bat_volt);
    if (b.cap < 0) b.cap = 0;
    if (b.cap > MAXCAP) b.cap = MAXCAP;
    b.thermo = 20 + get(b.cc) * 0.3;
    setf(b.therm, b.thermo);
    setf(b.tot, tot_amp);
  } else {
    if (fail) { b.cap = 0; bat_volt = 3; MAXCAP = 0; }
    setf(b.tot, tot_amp);
    setf(b.cc, 0);
    setf(b.volt, bat_volt);
    if (b.thermo > 20) b.thermo = b.thermo - passed * 0.5;
    setf(b.therm, b.thermo);
  }
}

static void update() {
  const bool MASTER = master();
  const double passed = dt();
  for (Bat &b : B) one(b, MASTER, passed);
}

}  // namespace bat
}  // namespace elec
}  // namespace t154

T154_SYSTEM(elec_battery, 120, ::t154::elec::bat::init, ::t154::elec::bat::update)
