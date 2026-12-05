// Tu-154M native: port of xp154 Custom Module/controls/control_fails.lua (component 7 of `controls`).
// Random and overspeed-dependent failures of flaps, slats, stabilizer drives, surfaces, gear, trims; all cleared while
// failures are disabled. X-Plane sim/operation/failures/* are written through sim_set (local rows in MSFS).
#include "../../core/t154.h"
#include "af_util.h"

namespace t154 { namespace control_fails {
using namespace af;

static double fail_counter, check_time;
static double stabEng1, stabEng2, slat1, slat2;
static double slat_counter, slat_last, stab_counter, stab_last;
static double gear_last_1, gear_last_2, gear_last_3;

static const Pt flap_lim_tbl[] = {{-100, 1000000}, {0, 1000000}, {1, 600}, {15, 420}, {28, 360}, {36, 330}, {45, 300}, {100, 300}};

static const char *SLATS = "sim/flightmodel2/controls/slat1_deploy_ratio";
static const char *STAB = "sim/cockpit2/controls/elevator_trim";
static const char *GEAR = "sim/aircraft/parts/acf_gear_deploy";
static const char *F = "sim/operation/failures/";

static double sf(const char *n) { char b[96]; snprintf(b, sizeof b, "%s%s", F, n); return sim(b); }
static void sfs(const char *n, double v) { char b[96]; snprintf(b, sizeof b, "%s%s", F, n); sim_set(b, v); }

static void init() {
  fail_counter = 0;
  check_time = rng().range(15, 30);
  stabEng1 = b2i(get(D_failures_stab_eng_fail) >= 1);
  stabEng2 = b2i(get(D_failures_stab_eng_fail) == 2);
  slat1 = b2i(get(D_failures_slats_fail) >= 1);
  slat2 = b2i(get(D_failures_slats_fail) == 2);
  slat_counter = 1; slat_last = sim(SLATS);
  stab_counter = 1; stab_last = sim(STAB);
  gear_last_1 = sim(GEAR, 0); gear_last_2 = sim(GEAR, 1); gear_last_3 = sim(GEAR, 2);
}

static bool roll(double p) { return rng().next() < p; }

static void update() {
  const double passed = get(D_time_frame_time);
  if (get(D_tu154b2_crew_ismaster) != 1) {
    const double FAIL = fail_k(get(D_failures_failures_enabled));
    if (FAIL > 0) {
      fail_counter = fail_counter + passed;
      const double p = 0.00001 * FAIL * 0.3;
      if (fail_counter > check_time) {
        fail_counter = 0;
        check_time = rng().range(15, 30);
        if (get(D_failures_flap_fail_left) != 1) set(D_failures_flap_fail_left, b2i(roll(p)));
        if (get(D_failures_flap_fail_right) != 1) set(D_failures_flap_fail_right, b2i(roll(p)));
        stabEng1 = b2i(get(D_failures_stab_eng_fail) >= 1);
        stabEng2 = b2i(get(D_failures_stab_eng_fail) == 2);
        if (stabEng1 != 1) stabEng1 = b2i(roll(p * stab_counter));
        else if (stabEng2 != 1) stabEng2 = b2i(roll(p * stab_counter));
        set(D_failures_stab_eng_fail, stabEng1 + stabEng2);
        if (get(D_failures_stab_automatic_fail) != 1) set(D_failures_stab_automatic_fail, b2i(roll(p)));
        slat1 = b2i(get(D_failures_slats_fail) >= 1);
        slat2 = b2i(get(D_failures_slats_fail) == 2);
        if (slat1 != 1) slat1 = b2i(roll(p * slat_counter));
        else if (slat2 != 1) slat2 = b2i(roll(p * slat_counter));
        set(D_failures_slats_fail, slat1 + slat2);
        static const D one[] = {D_failures_ail_fail_left,      D_failures_ail_fail_right,     D_failures_fail_spoil_inn_left,
                                D_failures_fail_spoil_inn_right, D_failures_fail_spoil_mid_left, D_failures_fail_spoil_mid_right,
                                D_failures_fail_spoil_out_left, D_failures_fail_spoil_out_right, D_failures_rudder_fail,
                                D_failures_elev_fail_left,     D_failures_elev_fail_right};
        for (D d : one) if (get(d) != 1) set(d, b2i(roll(p)));
        static const char *const six[] = {"rel_lagear1", "rel_lagear2", "rel_lagear3", "rel_gear_act", "rel_trim_rud", "rel_trim_ail"};
        for (const char *n : six) if (sf(n) != 6) sfs(n, b2i(roll(p)) * 6);
        if (get(D_failures_ute_1_fail) != 1) set(D_failures_ute_1_fail, b2i(roll(p)));
        if (get(D_failures_ute_2_fail) != 1) set(D_failures_ute_2_fail, b2i(roll(p)));
        if (get(D_failures_trim_emerg_elv_fail) != 1) set(D_failures_trim_emerg_elv_fail, b2i(roll(p)));
      }
      // dependent failures
      const double airspeed = sim("sim/flightmodel/position/indicated_airspeed") * 1.852;
      const double q = 0.1 * FAIL * 0.3;
      if (airspeed > interpolate(flap_lim_tbl, sim("sim/flightmodel/controls/wing1l_fla1def")) + (3 - FAIL) * 20 && get(D_failures_flap_fail_left) != 1)
        set(D_failures_flap_fail_left, b2i(roll(q)));
      if (airspeed > interpolate(flap_lim_tbl, sim("sim/flightmodel/controls/wing1r_fla1def")) + (3 - FAIL) * 20 && get(D_failures_flap_fail_right) != 1)
        set(D_failures_flap_fail_right, b2i(roll(q)));
      if (airspeed > 430 + (3 - FAIL) * 20 && sim(SLATS) > 0.5 && slat1 != 1) slat1 = b2i(roll(q));
      if (airspeed > 430 + (3 - FAIL) * 20 && sim(SLATS) > 0.5 && slat2 != 1) slat2 = b2i(roll(q));
      slat_counter = slat_counter + (b2i(slat_last != sim(SLATS)) * FAIL * 0.5 - 0.7) * passed * 0.2;
      slat_last = sim(SLATS);
      if (slat_counter < 1) slat_counter = 1;
      stab_counter = stab_counter + (b2i(stab_last != sim(STAB)) * FAIL * 0.5 - 0.7) * passed * 0.2;
      stab_last = sim(STAB);
      if (stab_counter < 1) stab_counter = 1;
      if (airspeed > 450 + (3 - FAIL) * 20 && sim(GEAR, 0) < gear_last_1 && sf("rel_lagear1") != 6) sfs("rel_lagear1", b2i(roll(q)) * 6);
      if (airspeed > 460 + (3 - FAIL) * 20 && sim(GEAR, 1) < gear_last_2 && sf("rel_lagear2") != 6) sfs("rel_lagear2", b2i(roll(q)) * 6);
      if (airspeed > 460 + (3 - FAIL) * 20 && sim(GEAR, 2) < gear_last_3 && sf("rel_lagear3") != 6) sfs("rel_lagear3", b2i(roll(q)) * 6);
      gear_last_1 = sim(GEAR, 0); gear_last_2 = sim(GEAR, 1); gear_last_3 = sim(GEAR, 2);
    } else {
      fail_counter = 0;
      static const D zero[] = {D_failures_flap_fail_left,      D_failures_flap_fail_right,     D_failures_stab_eng_fail,
                               D_failures_stab_automatic_fail, D_failures_slats_fail,          D_failures_ail_fail_left,
                               D_failures_ail_fail_right,      D_failures_fail_spoil_inn_left, D_failures_fail_spoil_inn_right,
                               D_failures_fail_spoil_mid_left, D_failures_fail_spoil_mid_right, D_failures_fail_spoil_out_left,
                               D_failures_fail_spoil_out_right, D_failures_rudder_fail,        D_failures_elev_fail_left,
                               D_failures_elev_fail_right,     D_failures_ute_1_fail,          D_failures_ute_2_fail,
                               D_failures_trim_emerg_elv_fail};
      for (D d : zero) set(d, 0);
      slat_counter = 1;
      stab_counter = 1;
      static const char *const zs[] = {"rel_lagear1", "rel_lagear2", "rel_lagear3", "rel_gear_act", "rel_collapse1",
                                       "rel_collapse2", "rel_collapse3", "rel_trim_rud", "rel_trim_ail"};
      for (const char *n : zs) sfs(n, 0);
    }
    sfs("rel_trim_elv", get(D_failures_ute_1_fail) + get(D_failures_ute_2_fail) > 1 ? 6 : 0);
  }
  for (int i = 1; i <= 5; i++) { char n[16]; snprintf(n, sizeof n, "rel_tire%d", i); sfs(n, 0); }
}

}}  // namespace t154::control_fails

T154_SYSTEM(control_fails, 207, ::t154::control_fails::init, ::t154::control_fails::update)
