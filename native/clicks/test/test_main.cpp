// Tu-154M native, CLICKS desktop tests. Every writable row of contract/ckpt_drefs.csv gets a test:
//  - dataref rows without tu154 click logic: generic adopt test (click -> value kept by the systems after a frame)
//  - dataref rows with tu154 click logic (guards, wraps, gangs, timers ...): the specific tests below (cover())
//  - command rows: the specific tests below (each asserts the tu154 result of a press / release sequence)
//  - sim rows: adopt through sim_set (CORE TEST-1 does it in the real core; here the stub)
// A row that is neither covered nor plain FAILS ("no test"). Run: native\clicks\test\build.cmd && out\clicks_test.exe
#include "stub_core.h"
#include "../../src/sys/clicks/clicks.h"
#include "../../src/sys/clicks/clicks_init.h"
#include "../../src/sys/clicks/clicks_state.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace t154;
using namespace t154::clicks;
using stub::val;
using stub::put;

static int nPass = 0, nFail = 0;
static std::vector<std::string> failMsgs;
static std::string curTest;
static void check(bool ok, const char *file, int line, const std::string &what) {
  if (ok) { nPass++; return; }
  nFail++;
  char b[64];
  snprintf(b, sizeof b, ":%d", line);
  failMsgs.push_back(curTest + ": " + what + " (" + std::string(strrchr(file, '\\') ? strrchr(file, '\\') + 1 : file) + b + ")");
}
#define CHECK(c) check((c), __FILE__, __LINE__, #c)
static bool near(double a, double b, double e = 1e-6) { return std::fabs(a - b) <= e; }
#define CHECK_EQ(a, b) check(near((a), (b)), __FILE__, __LINE__, std::string(#a " == " #b " (got ") + std::to_string((double)(a)) + ", want " + std::to_string((double)(b)) + ")")

// ---- contract ---------------------------------------------------------------------------------------------------------
struct Row { std::string name, kind, lvar, rw, mode; int idx; double mn, mx; };
static std::vector<Row> rows;
static double num(const std::string &s) { return s.empty() ? NAN : atof(s.c_str()); }
static std::vector<std::string> csv_split(const std::string &l) {
  std::vector<std::string> o;
  std::string cur;
  bool q = false;
  for (char c : l) {
    if (c == '"') q = !q;
    else if (c == ',' && !q) { o.push_back(cur); cur.clear(); }
    else cur += c;
  }
  o.push_back(cur);
  return o;
}
static bool load_contract() {
  const char *cand[] = {"../../../contract/ckpt_drefs.csv", "contract/ckpt_drefs.csv", "../../contract/ckpt_drefs.csv"};
  for (const char *p : cand) {
    std::ifstream f(p);
    if (!f) continue;
    std::string l;
    std::getline(f, l);
    while (std::getline(f, l)) {
      if (!l.empty() && l.back() == '\r') l.pop_back();
      auto c = csv_split(l);
      if (c.size() < 8) continue;
      Row r{c[0], c[1], c[3], c[4], c[7], c[2].empty() ? -1 : atoi(c[2].c_str()), num(c[5]), num(c[6])};
      rows.push_back(r);
    }
    return true;
  }
  return false;
}
static const Row *row(const std::string &n, int idx = -1) {
  for (auto &r : rows) if (r.name == n && r.idx == idx) return &r;
  return nullptr;
}

// ---- coverage ----------------------------------------------------------------------------------------------------------
static std::set<std::string> covered;
static void cover(const std::string &n) { covered.insert(n); }
static void click(const char *n, double v) {   // cockpit click on a dataref row (contract clamp)
  const Row *r = row(n);
  stub::click(n, v, r ? r->mn : NAN, r ? r->mx : NAN);
}
static const char *P(const std::string &s) { static std::string b[8]; static int i = 0; b[i & 7] = s; return b[i++ & 7].c_str(); }

// ================================================ startup values =====================================================
static void test_startup() {
  curTest = "startup";
  // expected: group order of application (load at init; resets in group index order, ground_panel after 3 s)
  std::map<std::string, double> want;
  for (int pass = 0; pass < 2; pass++)
    for (int g = 0; g < kInitGroupN; g++) {
      bool late = kInitGroups[g].delay > 1;
      if ((pass == 0) == late) continue;
      for (int i = 0; i < kInitValN; i++) if (kInitVals[i].group == g) want[kInitVals[i].name] = kInitVals[i].v;
    }
  for (auto &w : want) {
    check(near(val(w.first.c_str()), w.second), __FILE__, __LINE__,
          "startup " + w.first + " = " + std::to_string(val(w.first.c_str())) + ", tu154 " + std::to_string(w.second));
  }
}

// ================================================ guards =============================================================
struct GuardT { const char *cap, *sw; double forced; double closed; };
// tu154: overhead caps(), electric/engines/fuel/kskv/controls/fire caps_check(), lights, hydro, absu, absu_ppn, zmisc2
static const GuardT GT[] = {
    {"tu154b2/custom/switchers/ovhd/bkk_contr_cap", "tu154b2/custom/switchers/ovhd/bkk_contr", 0, 0},
    {"tu154b2/custom/switchers/ovhd/bkk_on_cap", "tu154b2/custom/switchers/ovhd/bkk_on", 1, 0},
    {"tu154b2/custom/switchers/ovhd/sau_stu_cap", "tu154b2/custom/switchers/ovhd/sau_stu_on", 1, 0},
    {"tu154b2/custom/switchers/ovhd/pkp_left_cap", "tu154b2/custom/switchers/ovhd/pkp_left_on", 1, 0},
    {"tu154b2/custom/switchers/ovhd/pkp_right_cap", "tu154b2/custom/switchers/ovhd/pkp_right_on", 1, 0},
    {"tu154b2/custom/switchers/ovhd/mgv_contr_cap", "tu154b2/custom/switchers/ovhd/mgv_contr", 1, 0},
    {"tu154b2/custom/switchers/ovhd/emerg_light_cap", "tu154b2/custom/switchers/ovhd/emerg_light_on", 0, 0},
    {"tu154b2/custom/switchers/eng/emerg_inv115_cap", "tu154b2/custom/switchers/eng/emerg_inv115", 0, 0},
    {"tu154b2/custom/switchers/eng/pts250_on_cap", "tu154b2/custom/switchers/eng/pts250_on", 0, 0},
    {"tu154b2/custom/switchers/eng/pts250_mode_cap", "tu154b2/custom/switchers/eng/pts250_mode", 0, 0},
    {"tu154b2/custom/lights/landing_light_off_cap", "tu154b2/custom/lights/landing_light_off", 0, 0},
    {"tu154b2/custom/switchers/eng/gauges_on_1_cap", "tu154b2/custom/switchers/eng/gauges_on_1", 1, 0},
    {"tu154b2/custom/switchers/eng/gauges_on_2_cap", "tu154b2/custom/switchers/eng/gauges_on_2", 1, 0},
    {"tu154b2/custom/switchers/eng/gauges_on_3_cap", "tu154b2/custom/switchers/eng/gauges_on_3", 1, 0},
    {"tu154b2/custom/switchers/fuel/fuel_porc_cap", "tu154b2/custom/switchers/fuel/fuel_porc", 0, 0},
    {"tu154b2/custom/switchers/hydro/connect2to1_cap", "tu154b2/custom/switchers/hydro/connect2to1", 0, 0},
    {"tu154b2/custom/switchers/airbleed/dubler_on_cap", "tu154b2/custom/switchers/airbleed/dubler_on", 0, 0},
    {"tu154b2/custom/switchers/airbleed/emerg_decompress_cap", "tu154b2/custom/switchers/airbleed/emerg_decompress", 0, 0},
    {"tu154b2/custom/switchers/eng/sard_disable_cap", "tu154b2/custom/switchers/eng/sard_disable", 0, 0},
    {"tu154b2/custom/switchers/nosewheel_turn_cap", "tu154b2/custom/switchers/nosewheel_turn_sel", 0, 0},
    {"tu154b2/custom/controll/contr_force_cap", "tu154b2/custom/controll/contr_force_set", 0, 0},
    {"tu154b2/custom/switchers/gears_retr_lock_cap", "tu154b2/custom/switchers/gears_retr_lock", 0, 0},
    {"tu154b2/custom/switchers/flaps_sel_cap", "tu154b2/custom/switchers/flaps_sel", 0, 0},
    {"tu154b2/custom/switchers/gears_ext_3GS_cap", "tu154b2/custom/switchers/gears_ext_3GS", 0, 0},
    {"tu154b2/custom/switchers/eng/fire_buzzer_cap", "tu154b2/custom/switchers/eng/fire_buzzer", 1, 0},
    {"tu154b2/custom/switchers/eng/hydro_circuit_auto_man_cap", "tu154b2/custom/switchers/eng/hydro_circuit_auto_man", 0, 0},
    {"tu154b2/custom/switchers/eng/hydro_long_control_cap", "tu154b2/custom/switchers/eng/hydro_long_control", 1, 0},
    {"sim/custom/t154/ppn13_cap", "sim/custom/t154/ppn13_sbk_test", 0, 0},
    {"sim/custom/t154/ppn13_cap", "sim/custom/t154/ppn13_absu_test", 0, 0},
    {"tu154b2/custom/switchers/eng/fuel_buzzer_cap", "tu154b2/custom/switchers/eng/fuel_buzzer", 1, 0},
    // XT ports: T154.btwo fire_system() / misc(), T154.zmisc3 misc()
    {"tu154b2/custom/switchers/airbleed/heat_close_cap", "tu154b2/custom/buttons/eng/neutral_gas", 0, 0},
    {"tu154b2/custom/switchers/eng/srd_buzzer_cap", "tu154b2/custom/switchers/eng/srd_buzzer", 1, 0},
    {"tu154b2/custom/switchers/console/absu_smooth_on_cap", "tu154b2/custom/switchers/console/absu_smooth_on", 0, 0},
};
static void test_guards() {
  for (auto &g : GT) {
    curTest = std::string("guard ") + g.sw;
    double other = g.forced == 0 ? 1 : 0;
    const Row *r = row(g.sw);
    if (r && r->mn == r->mn && other < r->mn) other = r->mn;
    click(g.cap, g.closed);
    stub::frame();
    click(g.sw, other);
    stub::frame();
    check(near(val(g.sw), g.forced), __FILE__, __LINE__, std::string("cap closed: ") + g.sw + " forced to " + std::to_string(g.forced));
    click(g.cap, 1);
    stub::frame();
    click(g.sw, other);
    stub::frame();
    check(near(val(g.sw), other), __FILE__, __LINE__, std::string("cap open: ") + g.sw + " takes the click");
    click(g.sw, g.forced);
    stub::frame();
    cover(g.sw);
  }
  // fuel buzzer cap uses `< 1` (zmisc2): a half-open cap still forces
  curTest = "guard fuel_buzzer cap < 1";
  click("tu154b2/custom/switchers/eng/fuel_buzzer_cap", 1);
  stub::frame();
  click("tu154b2/custom/switchers/eng/fuel_buzzer", 0);
  stub::frame();
  CHECK_EQ(val("tu154b2/custom/switchers/eng/fuel_buzzer"), 0);
  put("tu154b2/custom/switchers/eng/fuel_buzzer_cap", 0.5);
  stub::frame();
  CHECK_EQ(val("tu154b2/custom/switchers/eng/fuel_buzzer"), 1);
  click("tu154b2/custom/switchers/eng/fuel_buzzer_cap", 0);
  stub::frame();
  // engineer seat arm (T154.zmisc3 seats_move): with the seat home and the table stowed, the arm start follows the arm
  curTest = "guard rise_chair_arm_eng_start";
  click("sim/custom/anim/rise_chair_arm_eng_start", 1);
  stub::frame();
  CHECK_EQ(val("sim/custom/anim/rise_chair_arm_eng_start"), 0);
  put("sim/custom/other/eng_seat_move", 1);
  click("sim/custom/anim/rise_chair_arm_eng_start", 1);
  stub::frame();
  CHECK_EQ(val("sim/custom/anim/rise_chair_arm_eng_start"), 1);
  click("sim/custom/anim/rise_chair_arm_eng_start", 0);
  put("sim/custom/other/eng_seat_move", 0);
  stub::frame();
  cover("sim/custom/anim/rise_chair_arm_eng_start");
  // UNS nav source: cap 0 undoes a change of the lever (uns1.lua:428)
  curTest = "guard uns nav_src";
  click("tu154b2/custom/uns/nav_src_cap", 1);
  stub::frame();
  click("tu154b2/custom/uns/nav_src", 1);
  stub::frame();
  CHECK_EQ(val("tu154b2/custom/uns/nav_src"), 1);
  click("tu154b2/custom/uns/nav_src_cap", 0);
  stub::frame();
  click("tu154b2/custom/uns/nav_src", 0);
  stub::frame();
  CHECK_EQ(val("tu154b2/custom/uns/nav_src"), 1);
  click("tu154b2/custom/uns/nav_src_cap", 1);
  stub::frame();
  click("tu154b2/custom/uns/nav_src", 0);
  stub::frame();
  CHECK_EQ(val("tu154b2/custom/uns/nav_src"), 0);
  cover("tu154b2/custom/uns/nav_src");
}

// ================================================ panel logic ========================================================
static void test_busters() {
  curTest = "busters cap";
  const char *B[] = {"tu154b2/custom/switchers/console/buster_on_1", "tu154b2/custom/switchers/console/buster_on_2",
                     "tu154b2/custom/switchers/console/buster_on_3"};
  for (auto b : B) put(b, 1);
  click("sim/custom/switchers/console/busters_cap_new", 0);
  stub::frame();
  CHECK_EQ(val("sim/custom/switchers/console/busters_cap_new"), 0);
  CHECK_EQ(val("tu154b2/custom/switchers/console/busters_cap"), 0);   // zmisc mirror
  click("sim/custom/switchers/console/busters_cap_new", 1);
  stub::frame();
  CHECK_EQ(val("tu154b2/custom/switchers/console/busters_cap"), 1);
  click("sim/custom/switchers/console/busters_cap_new", 0);
  stub::frame();
  put(B[1], 0);   // a booster off: the cap swings open (0.5, +0.02 per frame to 1)
  stub::frame();
  CHECK_EQ(val("sim/custom/switchers/console/busters_cap_new"), 0.5);
  stub::frame();
  CHECK_EQ(val("sim/custom/switchers/console/busters_cap_new"), 0.52);
  stub::frames(40);
  CHECK_EQ(val("sim/custom/switchers/console/busters_cap_new"), 1);
  CHECK_EQ(val("tu154b2/custom/switchers/console/busters_cap"), 1);
  put(B[1], 1);
  cover("sim/custom/switchers/console/busters_cap_new");
  cover("tu154b2/custom/switchers/console/busters_cap");
}
static void test_air_valve() {
  curTest = "kskv air valve both";
  const char *BO = "tu154b2/custom/switchers/airbleed/air_valve_both", *L = "tu154b2/custom/switchers/airbleed/air_valve_left",
             *R = "tu154b2/custom/switchers/airbleed/air_valve_right";
  click(BO, 1); stub::frame();
  CHECK_EQ(val(L), 1); CHECK_EQ(val(R), 1);
  click(BO, -1); stub::frame();
  CHECK_EQ(val(L), -1); CHECK_EQ(val(R), -1);
  click(BO, 0); stub::frame();
  CHECK_EQ(val(L), 0); CHECK_EQ(val(R), 0);
  click(L, 1); stub::frame();   // both lever in the middle: each valve on its own
  CHECK_EQ(val(L), 1); CHECK_EQ(val(R), 0);
  click(R, -1); stub::frame();
  CHECK_EQ(val(R), -1);
  click(L, 0); click(R, 0); stub::frame();
  cover(BO); cover(L); cover(R);
}
static void test_kskv_gang() {
  curTest = "kskv hold-gang";
  const char *base = "tu154b2/custom/switchers/airbleed/";
  put("tu154b2/custom/elec/bus27_volt_left", 27);
  put("tu154b2/custom/elec/bus27_volt_right", 27);
  stub::sim_put("sim/graphics/VR/enabled", 0);
  // cabin 1 held in HOT 5 s -> cabin 2 HOT; back -> cabin 2 off
  click(P(std::string(base) + "cabin1_mode_set"), 2);
  stub::frames(200);   // 4 s
  CHECK_EQ(val(P(std::string(base) + "cabin2_mode_set")), 0);
  stub::frames(60);    // 5.2 s
  CHECK_EQ(val(P(std::string(base) + "cabin2_mode_set")), 2);
  click(P(std::string(base) + "cabin1_mode_set"), 1);
  stub::frame();
  CHECK_EQ(val(P(std::string(base) + "cabin2_mode_set")), 0);
  // VVR 1 switch held in 2 for 5 s -> every system to 2; released -> every system 0
  click("sim/custom/b2/vvr_1", 2);
  stub::frames(260);
  for (const char *n : {"left_sys_mode_set", "right_sys_mode_set", "cockpit_mode_set", "cabin1_mode_set", "cabin2_mode_set"})
    check(near(val(P(std::string(base) + n)), 2), __FILE__, __LINE__, std::string("vvr hold: ") + n + " = 2");
  CHECK_EQ(val("sim/custom/b2/vvr_2"), 2);
  click("sim/custom/b2/vvr_1", 1);
  stub::frame();
  for (const char *n : {"left_sys_mode_set", "right_sys_mode_set", "cockpit_mode_set", "cabin1_mode_set", "cabin2_mode_set"})
    check(near(val(P(std::string(base) + n)), 0), __FILE__, __LINE__, std::string("vvr release: ") + n + " = 0");
  CHECK_EQ(val("sim/custom/b2/vvr_2"), 0);
  click("sim/custom/b2/vvr_1", 0);
  stub::frame();
  for (const char *n : {"left_sys_mode_set", "right_sys_mode_set", "cockpit_mode_set", "cabin1_mode_set", "cabin2_mode_set"})
    cover(std::string(base) + n);
  cover("sim/custom/b2/vvr_1");
  cover("sim/custom/b2/vvr_2");
  put("tu154b2/custom/elec/bus27_volt_left", 0);
  put("tu154b2/custom/elec/bus27_volt_right", 0);
}
static void test_absu_console() {
  curTest = "absu pitch wheel / turn handle";
  const char *W = "tu154b2/custom/switchers/console/absu_pitch_wheel", *DIR = "tu154b2/custom/switchers/console/absu_pitch_wheel_dir",
             *TH = "tu154b2/custom/switchers/console/absu_turn_handle";
  put(W, 0);
  click(DIR, 1);
  stub::frames(10);   // 10 x 0.02 x 10 = +2
  CHECK_EQ(val(W), 2);
  click(DIR, -1);
  stub::frames(15);   // -3
  CHECK_EQ(val(W), -1);
  stub::frames(100);  // -20 more: wraps at -20 -> -21 + 20
  CHECK_EQ(val(W), -1);
  click(DIR, 0);
  stub::frame();
  CHECK_EQ(val(W), -1);
  click(TH, 0.8);
  stub::frame();
  CHECK_EQ(val(TH), 0);   // detent: |x| <= 1 -> 0
  click(TH, 20);
  stub::frame();
  CHECK_EQ(val(TH), 20);
  click(TH, 0);
  stub::frame();
  cover(DIR); cover(TH);
}
static void test_ppn13() {
  curTest = "ppn13 press timers";
  stub::sim_put("sim/graphics/VR/enabled", 0);
  click("sim/custom/t154/ppn13_cap", 1);
  for (const char *t : {"sim/custom/t154/ppn13_t1", "sim/custom/t154/ppn13_t2", "sim/custom/t154/ppn13_t3"}) {
    click(t, 1);
    stub::frames(45);   // 0.9 s
    CHECK_EQ(val("sim/custom/t154/ppn13_pol"), 0);
    stub::frames(10);   // 1.1 s
    CHECK_EQ(val("sim/custom/t154/ppn13_pol"), 1);
    click(t, 0);
    stub::frame();
    CHECK_EQ(val("sim/custom/t154/ppn13_pol"), 0);
    cover(t);
  }
  click("sim/custom/t154/ppn13_pusk", 1);
  stub::frames(55);
  CHECK_EQ(val("sim/custom/t154/ppn13_search"), 1);
  stub::frames(5);
  CHECK_EQ(val("tu154b2/custom/absu/ppn_search_delay"), 1);
  click("sim/custom/t154/ppn13_pusk", 0);
  stub::frame();
  CHECK_EQ(val("sim/custom/t154/ppn13_search"), 0);
  stub::frame();
  CHECK_EQ(val("tu154b2/custom/absu/ppn_search_delay"), 0);
  // the lamps themselves (pol / search) are also clickable rows: a click is taken, then the timer logic owns them
  click("sim/custom/t154/ppn13_pol", 1);
  stub::frame();
  CHECK_EQ(val("sim/custom/t154/ppn13_pol"), 1);
  click("sim/custom/t154/ppn13_pol", 0);
  click("sim/custom/t154/ppn13_search", 1);
  stub::frame();
  CHECK_EQ(val("sim/custom/t154/ppn13_search"), 1);
  click("sim/custom/t154/ppn13_search", 0);
  stub::frames(2);
  cover("sim/custom/t154/ppn13_pusk"); cover("sim/custom/t154/ppn13_pol"); cover("sim/custom/t154/ppn13_search");
}
static void test_msrp_wheels() {
  curTest = "msrp digit wheels";
  for (const char *n : {"msrp_date_ten", "msrp_date_one", "msrp_month_ten", "msrp_month_one", "msrp_year_ten", "msrp_year_one",
                        "msrp_route_hun", "msrp_route_ten", "msrp_route_one"}) {
    std::string f = std::string("tu154b2/custom/switchers/eng/") + n;
    click(f.c_str(), 10); stub::frame();
    check(near(val(f.c_str()), 0), __FILE__, __LINE__, f + " 10 -> 0");
    click(f.c_str(), -1); stub::frame();
    check(near(val(f.c_str()), 9), __FILE__, __LINE__, f + " -1 -> 9");
    click(f.c_str(), 5); stub::frame();
    check(near(val(f.c_str()), 5), __FILE__, __LINE__, f + " 5 kept");
    cover(f);
  }
}
static void test_pnp() {
  for (const char *s : {"L", "R"}) {
    curTest = std::string("pnp ") + s;
    std::string obs = std::string("tu154b2/custom/gauges/compas/pkp_obs_set_") + s;
    std::string knob = std::string("tu154b2/custom/gauges/compas/pkp_obs_knob_") + s;
    std::string help = std::string("tu154b2/custom/gauges/compas/pkp_helper_course_") + s;
    put(obs.c_str(), 100);
    double k0 = val(knob.c_str());
    click(knob.c_str(), k0 + 10);
    stub::frame();
    CHECK_EQ(val(obs.c_str()), 110);
    click(knob.c_str(), k0 + 10 + 60);   // a jump >= 50: knob taken, course unchanged
    stub::frame();
    CHECK_EQ(val(obs.c_str()), 110);
    click(knob.c_str(), 365);
    stub::frame();
    CHECK_EQ(val(knob.c_str()), 5);      // knob wraps 0..360
    // helper course wraps only with the PNP powered
    put("tu154b2/custom/elec/bus27_volt_left", 27);
    put(s[0] == 'L' ? "tu154b2/custom/elec/bus36_volt_pts250_2" : "tu154b2/custom/elec/bus36_volt_right", 36);
    put(s[0] == 'L' ? "tu154b2/custom/switchers/ovhd/tks_on_1" : "tu154b2/custom/switchers/ovhd/tks_on_2", 1);
    click(help.c_str(), 370);
    stub::frame();
    CHECK_EQ(val(help.c_str()), 10);
    put("tu154b2/custom/elec/bus27_volt_left", 0);
    click(help.c_str(), 400);
    stub::frame();
    CHECK_EQ(val(help.c_str()), 400);
    click(help.c_str(), 0);
    stub::frame();
    cover(knob); cover(help);
  }
}
static void test_course_mp_map() {
  curTest = "course_mp knobs / nvu map angle";
  for (const char *n : {"tu154b2/custom/rotary/ovhd/nav_1_left", "tu154b2/custom/rotary/ovhd/nav_2_left"}) {
    click(n, 27); stub::frame();
    check(near(val(n), -9), __FILE__, __LINE__, std::string(n) + " 27 -> -9");
    click(n, -11); stub::frame();
    check(near(val(n), 25), __FILE__, __LINE__, std::string(n) + " -11 -> 25");
    click(n, 3); stub::frame();
    check(near(val(n), 3), __FILE__, __LINE__, std::string(n) + " 3 kept");
    cover(n);
  }
  const char *M = "tu154b2/custom/gauges/console/map_angle";
  click(M, 370); stub::frame(); CHECK_EQ(val(M), 10);
  click(M, -30); stub::frame(); CHECK_EQ(val(M), 330);
  cover(M);
}
static void test_ark() {
  for (int a = 1; a <= 2; a++) {
    curTest = "ark15 " + std::to_string(a);
    std::string p = "tu154b2/custom/switchers/ovhd/ark_" + std::to_string(a) + "_";
    std::string xl = "sim/cockpit2/radios/actuators/adf" + std::to_string(a) + "_left_frequency_hz";
    click(P(p + "hundr_left"), 5); click(P(p + "tens_left"), 3); click(P(p + "ones_left"), 7);
    stub::frame();
    CHECK_EQ(stub::sim_get(xl.c_str()), 537);
    click(P(p + "hundr_left"), 18); stub::frame();
    CHECK_EQ(val(P(p + "hundr_left")), 1);
    CHECK_EQ(stub::sim_get(xl.c_str()), 137);
    click(P(p + "hundr_left"), 0); stub::frame();
    CHECK_EQ(val(P(p + "hundr_left")), 17);
    click(P(p + "ones_left"), 10); stub::frame();
    CHECK_EQ(val(P(p + "ones_left")), 0);
    click(P(p + "ones_left"), -1); stub::frame();
    CHECK_EQ(val(P(p + "ones_left")), 9);
    click(P(p + "tens_left"), 10); stub::frame();   // disk position 10 = digit 0
    CHECK_EQ(stub::sim_get(xl.c_str()), 1709);
    std::string xr = "sim/cockpit2/radios/actuators/adf" + std::to_string(a) + "_right_frequency_hz";
    click(P(p + "hundr_right"), 2); click(P(p + "tens_right"), 1); click(P(p + "ones_right"), 5);
    stub::frame();
    CHECK_EQ(stub::sim_get(xr.c_str()), 215);
    click(P(p + "hundr_right"), 19); click(P(p + "ones_right"), 12); stub::frame();
    CHECK_EQ(val(P(p + "hundr_right")), 2); CHECK_EQ(val(P(p + "ones_right")), 2);
    for (const char *s : {"hundr_left", "tens_left", "ones_left", "hundr_right", "tens_right", "ones_right"}) cover(p + s);
  }
}

// ================================================ commands ===========================================================
static void hold(const char *c, int frames) { stub::press(c); stub::frames(frames); stub::release(c); stub::frame(); }
static void test_uns_keys() {
  put("tu154b2/custom/anim/show_gns", 4);
  const UnsKey *q;
  for (int unit = 1; unit <= 2; unit++) {
    std::string pfx = unit == 1 ? "tu154b2/custom/uns/" : "tu154b2/custom/uns2/";
    DA anim = clicks::darr(unit == 1 ? "tu154b2/custom/uns/key_anim" : "tu154b2/custom/uns2/key_anim");
    int idx = 0;
    for (auto &r : rows) {
      if (r.kind != "cmd" || r.name.compare(0, pfx.size(), pfx) != 0) continue;
      std::string key = r.name.substr(pfx.size());
      if (key == "popup_toggle") continue;
      curTest = "uns key " + r.name;
      int n0 = clicks::uns_key_queue(&q);
      stub::press(r.name.c_str());
      stub::frames(3);
      int n = clicks::uns_key_queue(&q);
      CHECK(n == n0 + 1);
      if (n == n0 + 1) { CHECK(q[n - 1].unit == unit); CHECK(key == q[n - 1].name); CHECK(q[n - 1].v1 == 0); }
      // key cap animation goes down while held
      bool down = false;
      for (int i = 0; i < 63; i++) if (geta(anim, i) > 0.5) down = true;
      CHECK(down);
      stub::release(r.name.c_str());
      stub::frames(10);
      bool up = true;
      for (int i = 0; i < 63; i++) if (geta(anim, i) > 0) up = false;
      CHECK(up);
      clicks::uns_key_consume(n);
      cover(r.name);
      idx++;
    }
    curTest = "uns popup " + std::to_string(unit);
    std::string pop = pfx + "popup";
    double p0 = val(pop.c_str());
    stub::once(P(pfx + "popup_toggle"));
    CHECK_EQ(val(pop.c_str()), 1 - p0);
    stub::once(P(pfx + "popup_toggle"));
    CHECK_EQ(val(pop.c_str()), p0);
    cover(pfx + "popup_toggle");
  }
  // keys do nothing outside UNS mode (show_gns != 4)
  curTest = "uns key gate";
  put("tu154b2/custom/anim/show_gns", 2);
  int n0 = clicks::uns_key_queue(&q);
  hold("tu154b2/custom/uns/key_A", 2);
  CHECK(clicks::uns_key_queue(&q) == n0);
  put("tu154b2/custom/anim/show_gns", 4);
  // cockpit v1 UNS: tu154/uns/key/DOT (ON/OFF DIM) -> core.key("DOT", 1)
  curTest = "uns v1 DOT";
  n0 = clicks::uns_key_queue(&q);
  hold("tu154/uns/key/DOT", 2);
  int n = clicks::uns_key_queue(&q);
  CHECK(n == n0 + 1);
  if (n == n0 + 1) { CHECK(q[n - 1].unit == 1); CHECK(!strcmp(q[n - 1].name, "DOT")); CHECK(q[n - 1].v1 == 1); }
  clicks::uns_key_consume(n);
  cover("tu154/uns/key/DOT");
}

static void mfd(const char *k) { stub::once(P(std::string("tu154b2/custom/mfd/") + k)); cover(std::string("tu154b2/custom/mfd/") + k); }
static int plan_steps[8], nsteps = 0, plan_resets = 0;
static void hook_step(int d) { if (nsteps < 8) plan_steps[nsteps++] = d; }
static void hook_reset() { plan_resets++; }
static void test_mfd() {
  curTest = "mfd";
  MfdState &M = clicks::mfd_state();
  M.step_plan = hook_step;
  M.plan_reset = hook_reset;
  put("tu154b2/custom/anim/show_gns", 4);
  put("tu154b2/custom/elec/bus27_volt_right", 27);
  put("tu154b2/custom/switchers/ovhd/kln_on", 1);
  put("tu154b2/custom/mfd/brt", 0.5);
  stub::frame();
  CHECK(M.on);
  mfd("dim");
  CHECK_EQ(val("tu154b2/custom/mfd/brt"), 0.42);
  mfd("bright");
  CHECK_EQ(val("tu154b2/custom/mfd/brt"), 0.5);
  mfd("menu");   // self test running: nothing
  CHECK(!M.menu);
  stub::frames(950);   // 19 s > BOOT_END 18.9 s
  CHECK_EQ(val("tu154b2/custom/mfd/power"), 0);   // waits on PRESS ANY KEY
  mfd("menu");          // any key: acknowledge only
  CHECK(M.boot_ack);
  CHECK(!M.menu);
  stub::frame();
  CHECK_EQ(val("tu154b2/custom/mfd/power"), 1);
  mfd("test");
  CHECK_EQ(M.test_t, 6);
  mfd("menu");
  CHECK(M.menu); CHECK(M.test_t == 0); CHECK(M.cur == 1);
  mfd("up");
  CHECK(M.cur == 16);
  mfd("down");
  CHECK(M.cur == 1);
  mfd("down");
  CHECK(M.cur == 2);
  mfd("sel");   // TERRAIN BRIGHT: 1 + 0.1 > 1.001 -> 0.2
  CHECK_EQ(M.terr_brt, 0.2);
  for (int i = 0; i < 9; i++) mfd("down");   // row 11 TRAFFIC ALT
  CHECK(M.cur == 11);
  mfd("sel");
  CHECK(M.tfc == 1);
  mfd("down"); mfd("down");   // 13 DATA FIELDS
  mfd("sel");
  CHECK(M.dfmenu); CHECK(M.dfcur == 1);
  mfd("sel");   // edit slot 1 (UTC)
  CHECK(M.dfedit);
  mfd("down");  // -> ETA
  CHECK(M.df[0] == 1);
  mfd("up"); mfd("up");   // UTC -> wraps to OFF (24th)
  CHECK(M.df[0] == 23);
  mfd("sel");
  CHECK(!M.dfedit);
  for (int i = 0; i < 8; i++) mfd("down");   // row 9 RESET DEFAULTS
  mfd("sel");
  CHECK(M.df[0] == 0);
  mfd("down");  // row 10 BACK
  mfd("sel");
  CHECK(!M.dfmenu); CHECK(M.menu);
  mfd("menu");
  CHECK(!M.menu);
  // MAP page keys
  CHECK(M.page == MFD_MAP);
  put("tu154b2/custom/mfd/wx", 0); put("tu154b2/custom/mfd/terr", 0); put("tu154b2/custom/mfd/traf", 0);
  mfd("wx");
  CHECK_EQ(val("tu154b2/custom/mfd/wx"), 1);
  mfd("terr");
  CHECK_EQ(val("tu154b2/custom/mfd/terr"), 1); CHECK_EQ(val("tu154b2/custom/mfd/wx"), 0);
  mfd("wx");
  CHECK_EQ(val("tu154b2/custom/mfd/terr"), 0);
  put("tu154b2/custom/anim/kav_mode", 1);
  put("tu154b2/custom/wxr/range", 2);
  mfd("up");    // WX on: radar range
  CHECK_EQ(val("tu154b2/custom/wxr/range"), 3);
  mfd("down");
  CHECK_EQ(val("tu154b2/custom/wxr/range"), 2);
  mfd("wx");
  put("tu154b2/custom/mfd/range", 3);
  mfd("up");
  CHECK_EQ(val("tu154b2/custom/mfd/range"), 4);
  mfd("down"); mfd("down"); mfd("down"); mfd("down"); mfd("down");
  CHECK_EQ(val("tu154b2/custom/mfd/range"), 0);
  mfd("traf");
  CHECK_EQ(val("tu154b2/custom/mfd/traf"), 1);
  mfd("nav");
  CHECK(!M.apt && !M.vor && !M.ndb);
  mfd("left_3");
  CHECK(M.apt && M.vor && M.ndb);
  double arc = val("tu154b2/custom/mfd/arc");
  mfd("arc_360");
  CHECK_EQ(val("tu154b2/custom/mfd/arc"), 1 - arc);
  mfd("left_1");
  CHECK(M.inset);
  mfd("left_2");
  CHECK(M.src == 2); CHECK(plan_resets == 1);
  mfd("left_2");
  CHECK(M.src == 1);
  nsteps = 0;
  mfd("left_4");
  CHECK(M.page == MFD_PLAN); CHECK(nsteps == 1 && plan_steps[0] == 0);
  mfd("left_3"); mfd("left_4");
  CHECK(nsteps == 3 && plan_steps[1] == -1 && plan_steps[2] == 1);
  mfd("sel");
  CHECK(nsteps == 4);
  mfd("left_2");
  CHECK(M.page == MFD_FPL);
  M.fpl_top = 3;
  mfd("up");
  CHECK(M.fpl_top == 2); CHECK(!M.fpl_auto);
  mfd("sel");
  CHECK(M.fpl_auto);
  mfd("ext");
  CHECK(M.page == MFD_MAP);
  mfd("ext");
  CHECK(M.page == MFD_PLAN);
  mfd("ext");
  CHECK(M.page == MFD_FPL); CHECK(M.fpl_auto);
  mfd("left_1");
  CHECK(M.page == MFD_MAP);
  mfd("nav");   // on MAP: navaids toggle; on other pages: back to MAP
  CHECK(!M.apt);
  mfd("nav");
  // key animation: held key goes down, comes up
  curTest = "mfd key anim";
  const char *ka = "tu154b2/custom/mfd/key_anim";
  stub::press("tu154b2/custom/mfd/menu");
  stub::frames(5);
  CHECK(clicks::arr_get(ka, 10) > 0.9);
  stub::release("tu154b2/custom/mfd/menu");
  stub::frames(10);
  CHECK_EQ(clicks::arr_get(ka, 10), 0);
  mfd("menu");
  curTest = "mfd popup";
  double p0 = val("tu154b2/custom/mfd/popup");
  stub::once("tu154b2/custom/mfd/popup_toggle");
  CHECK_EQ(val("tu154b2/custom/mfd/popup"), 1 - p0);
  stub::once("tu154b2/custom/mfd/popup_toggle");
  cover("tu154b2/custom/mfd/popup_toggle");
  M.step_plan = nullptr;
  M.plan_reset = nullptr;
}

static void kav(const char *k) { stub::once(P(std::string("tu154b2/custom/kav/") + k)); cover(std::string("tu154b2/custom/kav/") + k); }
static void test_kav() {
  curTest = "kav";
  const double H = 33.8639;
  put("tu154b2/custom/anim/show_gns", 3);
  put("tu154b2/custom/elec/bus27_volt_left", 27);
  put("tu154b2/custom/b2/kontur_on", 0);
  put("sim/custom/switchers/ovhd/groza_1", 1);
  stub::frame();
  CHECK_EQ(val("tu154b2/custom/anim/kav_mode"), 1);
  CHECK_EQ(val("tu154b2/custom/kav/baro_unit"), 1);
  CHECK_EQ(val("tu154b2/custom/kav/baro_inhg"), 1013 / H);
  kav("baro_outer_up");
  CHECK_EQ(val("tu154b2/custom/kav/baro_inhg"), 1023 / H);
  CHECK_EQ(val("tu154b2/custom/kav/baro_outer_rot"), 15);
  kav("baro_outer_dn");
  kav("baro_outer_dn");
  CHECK_EQ(val("tu154b2/custom/kav/baro_inhg"), 1003 / H);
  CHECK_EQ(val("tu154b2/custom/kav/baro_outer_rot"), 345);
  kav("baro_inner_up");
  CHECK_EQ(val("tu154b2/custom/kav/baro_inhg"), 1004 / H);
  kav("baro_inner_dn");
  CHECK_EQ(val("tu154b2/custom/kav/baro_inhg"), 1003 / H);
  put("tu154b2/custom/kav/baro_inhg", 1100 / H);
  kav("baro_outer_up");
  CHECK_EQ(val("tu154b2/custom/kav/baro_inhg"), 1100 / H);   // 1100 hPa limit
  kav("unit");
  CHECK_EQ(val("tu154b2/custom/kav/baro_unit"), 0);
  CHECK_EQ(val("tu154b2/custom/kav/baro_inhg"), 32.48);
  kav("baro_outer_up");
  CHECK_EQ(val("tu154b2/custom/kav/baro_inhg"), 32.5);
  kav("baro_inner_dn");
  CHECK_EQ(val("tu154b2/custom/kav/baro_inhg"), 32.49);
  kav("unit");
  CHECK_EQ(val("tu154b2/custom/kav/baro_unit"), 1);
  CHECK_EQ(val("tu154b2/custom/kav/baro_inhg"), 1100 / H);
  // STD: single push, 0.6 s later
  kav("unit");   // inHg
  put("tu154b2/custom/kav/baro_inhg", 30.12);
  kav("baro_push");
  stub::frames(20);
  CHECK_EQ(val("tu154b2/custom/kav/baro_inhg"), 30.12);
  stub::frames(15);
  CHECK_EQ(val("tu154b2/custom/kav/baro_inhg"), 29.92);
  CHECK(clicks::kav_state().std_on);
  kav("baro_push");
  stub::frames(35);
  CHECK_EQ(val("tu154b2/custom/kav/baro_inhg"), 30.12);
  // double push: density altitude for 5 s, no STD
  kav("baro_push");
  stub::frames(5);
  kav("baro_push");
  CHECK_EQ(clicks::kav_state().da_timer, 5);
  stub::frames(40);
  CHECK_EQ(val("tu154b2/custom/kav/baro_inhg"), 30.12);
  // select knobs
  put("tu154b2/custom/kav/sel_alt", 5000);
  kav("sel_outer_up");
  CHECK_EQ(val("tu154b2/custom/kav/sel_alt"), 6000);
  kav("sel_inner_dn");
  CHECK_EQ(val("tu154b2/custom/kav/sel_alt"), 5900);
  kav("sel_outer_dn");
  kav("sel_inner_up");
  CHECK_EQ(val("tu154b2/custom/kav/sel_alt"), 5000);
  CHECK_EQ(val("tu154b2/custom/kav/sel_outer_rot"), 0);
  put("tu154b2/custom/kav/vs_bug_on", 0);
  put("tu154b2/custom/kav/sel_vs", 0);
  kav("sel_pull");
  CHECK(clicks::kav_state().vs_select);
  CHECK_EQ(val("tu154b2/custom/kav/vs_bug_on"), 1);
  kav("sel_outer_up");
  kav("sel_outer_up");
  kav("sel_outer_up");
  kav("sel_outer_up");
  CHECK_EQ(val("tu154b2/custom/kav/sel_vs"), 3500);   // limit
  CHECK_EQ(val("tu154b2/custom/kav/sel_alt"), 5000);
  stub::frames(510);   // 10 s without a turn: back to ALT
  CHECK(!clicks::kav_state().vs_select);
  kav("vs_key");
  CHECK_EQ(val("tu154b2/custom/kav/vs_bug_on"), 0);
  double a0 = val("tu154b2/custom/kav/alt_armed");
  kav("alt_key");
  CHECK_EQ(val("tu154b2/custom/kav/alt_armed"), 1 - a0);
  CHECK(clicks::kav_state().outside_1000);
  // gate: show_gns < 3 -> the commands do nothing
  put("tu154b2/custom/anim/show_gns", 1);
  put("tu154b2/custom/kav/sel_alt", 5000);
  stub::once("tu154b2/custom/kav/sel_outer_up");
  CHECK_EQ(val("tu154b2/custom/kav/sel_alt"), 5000);
  put("tu154b2/custom/anim/show_gns", 3);
}
static void wx(const char *k) { stub::once(P(std::string("tu154b2/custom/wxr/") + k)); cover(std::string("tu154b2/custom/wxr/") + k); }
static void test_wxr() {
  curTest = "wxr";
  put("tu154b2/custom/anim/show_gns", 3);
  stub::frame();   // kav update: kav_mode 1
  put("tu154b2/custom/wxr/mode", 4); wx("mode_up"); wx("mode_up");
  CHECK_EQ(val("tu154b2/custom/wxr/mode"), 5);
  put("tu154b2/custom/wxr/mode", 1); wx("mode_dn"); wx("mode_dn");
  CHECK_EQ(val("tu154b2/custom/wxr/mode"), 0);
  put("tu154b2/custom/wxr/range", 4); wx("range_up"); wx("range_up");
  CHECK_EQ(val("tu154b2/custom/wxr/range"), 5);
  put("tu154b2/custom/wxr/range", 1); wx("range_dn"); wx("range_dn");
  CHECK_EQ(val("tu154b2/custom/wxr/range"), 0);
  put("tu154b2/custom/wxr/tilt", 14.5); wx("tilt_up"); wx("tilt_up");
  CHECK_EQ(val("tu154b2/custom/wxr/tilt"), 15);
  put("tu154b2/custom/wxr/tilt", -14.5); wx("tilt_dn"); wx("tilt_dn");
  CHECK_EQ(val("tu154b2/custom/wxr/tilt"), -15);
  put("tu154b2/custom/wxr/gain", 1.95); wx("gain_up");
  CHECK_EQ(val("tu154b2/custom/wxr/gain"), 2);
  put("tu154b2/custom/wxr/gain", 0.5); wx("gain_dn");
  CHECK_EQ(val("tu154b2/custom/wxr/gain"), 0.4);
  put("tu154b2/custom/wxr/brt", 0.5); wx("brt_up");
  CHECK_EQ(val("tu154b2/custom/wxr/brt"), 0.55);
  put("tu154b2/custom/wxr/brt", 0.12); wx("brt_dn");
  CHECK_EQ(val("tu154b2/custom/wxr/brt"), 0.1);
  put("tu154b2/custom/anim/show_gns", 2);
  stub::frame();   // kav_mode 0: knobs dead
  put("tu154b2/custom/wxr/range", 2);
  stub::once("tu154b2/custom/wxr/range_up");
  CHECK_EQ(val("tu154b2/custom/wxr/range"), 2);
}
static void test_efb_win() {
  curTest = "efb_win";
  const char *SH = "tu154b2/custom/efb_win/shown", *IP = "sim/custom/t154_efb/enabled", *PW = "tu154b2/custom/efb_win/power",
             *OR = "tu154b2/custom/efb_win/orient";
  CHECK_EQ(val(SH), 1);   // created shown
  put(IP, 0);
  stub::once("tu154b2/custom/efb_win/holder_toggle");
  CHECK_EQ(val(SH), 0);
  stub::once("tu154b2/custom/efb_win/holder_toggle");   // both stowed: the laptop (PREF.tablet 1) comes out
  CHECK_EQ(val(SH), 1);
  put(SH, 0); put(IP, 1);
  stub::once("tu154b2/custom/efb_win/holder_toggle");   // iPad out -> stowed
  CHECK_EQ(val(IP), 0); CHECK_EQ(val(SH), 0);
  cover("tu154b2/custom/efb_win/holder_toggle");
  put(PW, 0);
  stub::once("tu154b2/custom/efb_win/power"); CHECK_EQ(val(PW), 1);
  stub::once("tu154b2/custom/efb_win/power"); CHECK_EQ(val(PW), 2);
  stub::once("tu154b2/custom/efb_win/power"); CHECK_EQ(val(PW), 1);
  cover("tu154b2/custom/efb_win/power");
  double o = val(OR);
  stub::once("tu154b2/custom/efb_win/rotate"); CHECK_EQ(val(OR), 1 - o);
  cover("tu154b2/custom/efb_win/rotate");
}

static void test_radio() {
  curTest = "radio vhf";
  const char *K1 = "sim/cockpit2/radios/actuators/com1_frequency_khz";
  put("tu154b2/custom/elec/bus27_volt_left", 27);
  put("tu154b2/custom/elec/bus27_volt_right", 27);
  put("tu154b2/custom/switchers/ovhd/vhf_1_on", 1);
  put("tu154b2/custom/switchers/ovhd/vhf_2_on", 1);
  put("tu154b2/custom/b2/kontur_on", 0);
  stub::sim_put("sim/operation/misc/frame_rate_period", 0.02);
  stub::frames(100);   // fast counters back to 0
  stub::logs_clear();
  double r0 = val("tu154b2/custom/rotary/ovhd/vhf_1_right");
  stub::once("t154/vhf/com1_fine_up");
  CHECK(stub::simcmd_count("sim/radios/actv_com1_fine_up_833", 0) == 1);
  CHECK(stub::simcmd_count("sim/radios/actv_com1_fine_up_833", 2) == 1);
  CHECK_EQ(val("tu154b2/custom/rotary/ovhd/vhf_1_right"), r0 + 1);
  CHECK_EQ(val("sim/custom/radios/vhf1_100mode"), 0);
  for (int i = 0; i < 7; i++) stub::once("t154/vhf/com1_fine_up");   // fast turning: > 1 -> 100 kHz steps
  stub::frame();
  CHECK_EQ(val("sim/custom/radios/vhf1_100mode"), 1);
  stub::sim_put(K1, 125);
  stub::once("t154/vhf/com1_fine_up");
  CHECK_EQ(stub::sim_get(K1), 200);
  stub::sim_put(K1, 950);
  stub::once("t154/vhf/com1_fine_up");
  CHECK_EQ(stub::sim_get(K1), 0);
  stub::sim_put(K1, 175);
  stub::once("t154/vhf/com1_fine_dn");
  CHECK_EQ(stub::sim_get(K1), 100);
  stub::frames(100);
  CHECK_EQ(val("sim/custom/radios/vhf1_100mode"), 0);
  stub::logs_clear();
  stub::once("t154/vhf/com1_fine_dn");
  CHECK(stub::simcmd_count("sim/radios/actv_com1_fine_down_833", 0) == 1);
  double l0 = val("tu154b2/custom/rotary/ovhd/vhf_1_left");
  stub::once("t154/vhf/com1_coarse_up");
  CHECK(stub::simcmd_count("sim/radios/actv_com1_coarse_up", 0) == 1);
  stub::once("t154/vhf/com1_coarse_dn");
  CHECK(stub::simcmd_count("sim/radios/actv_com1_coarse_down", 0) == 1);
  CHECK_EQ(val("tu154b2/custom/rotary/ovhd/vhf_1_left"), l0);
  put("tu154b2/custom/b2/kontur_on", 1);
  stub::once("t154/vhf/com1_coarse_up");
  CHECK(stub::simcmd_count("sim/radios/actv_com1_coarse_up_833", 0) == 1);
  stub::once("t154/vhf/com1_coarse_dn");
  CHECK(stub::simcmd_count("sim/radios/actv_com1_coarse_down_833", 0) == 1);
  // COM2: fine on the right bus / VHF 2; coarse with Kontur on the LEFT bus / VHF 1, non-8.33 command (tu154)
  stub::once("t154/vhf/com2_fine_up");
  CHECK(stub::simcmd_count("sim/radios/actv_com2_fine_up_833", 0) == 1);
  stub::once("t154/vhf/com2_fine_dn");
  CHECK(stub::simcmd_count("sim/radios/actv_com2_fine_down_833", 0) == 1);
  put("tu154b2/custom/switchers/ovhd/vhf_2_on", 0);
  stub::once("t154/vhf/com2_coarse_up");
  CHECK(stub::simcmd_count("sim/radios/actv_com2_coarse_up", 0) == 1);
  put("tu154b2/custom/switchers/ovhd/vhf_1_on", 0);
  stub::once("t154/vhf/com2_coarse_dn");
  CHECK(stub::simcmd_count("sim/radios/actv_com2_coarse_down", 0) == 0);
  CHECK(stub::simcmd_count("sim/radios/actv_com2_fine_up_833", 0) == 1);
  put("tu154b2/custom/b2/kontur_on", 0);
  stub::once("t154/vhf/com2_coarse_dn");
  CHECK(stub::simcmd_count("sim/radios/actv_com2_coarse_down", 0) == 1);
  put("sim/custom/radios/vhfnew_2_mhz", 136);
  stub::once("t154/vhf/vhf2_mhz_up");
  CHECK_EQ(val("sim/custom/radios/vhfnew_2_mhz"), 118);
  stub::once("t154/vhf/vhf2_mhz_dn");
  CHECK_EQ(val("sim/custom/radios/vhfnew_2_mhz"), 136);
  CHECK_EQ(val("sim/custom/vhf2_left_rot"), 0);
  for (const char *c : {"t154/nav/nav1_fine_up", "t154/nav/nav1_fine_dn", "t154/nav/nav2_fine_up", "t154/nav/nav2_fine_dn"}) stub::once(c);
  CHECK(stub::simcmd_count("sim/radios/actv_nav1_fine_up", 0) == 1);
  CHECK(stub::simcmd_count("sim/radios/actv_nav1_fine_down", 0) == 1);
  CHECK(stub::simcmd_count("sim/radios/actv_nav2_fine_up", 0) == 1);
  CHECK(stub::simcmd_count("sim/radios/actv_nav2_fine_down", 0) == 1);
  for (const char *c : {"com1_fine_up", "com1_fine_dn", "com1_coarse_up", "com1_coarse_dn", "com2_fine_up", "com2_fine_dn", "com2_coarse_up",
                        "com2_coarse_dn", "vhf2_mhz_up", "vhf2_mhz_dn"})
    cover(std::string("t154/vhf/") + c);
  for (const char *c : {"nav1_fine_up", "nav1_fine_dn", "nav2_fine_up", "nav2_fine_dn"}) cover(std::string("t154/nav/") + c);
  put("tu154b2/custom/switchers/ovhd/vhf_1_on", 0);
}
static void test_itv_siv() {
  curTest = "itv clock";
  const char *H = "sim/custom/misc/itv_hour", *M = "sim/custom/misc/itv_min";
  put("tu154b2/custom/msrp/msrp_power", 1);
  stub::sim_put("sim/time/total_running_time_sec", 1000);
  stub::frame();
  CHECK_EQ(val(H), 0); CHECK_EQ(val(M), 0);
  stub::press("t154/itv_h_p");
  stub::frame();
  CHECK_EQ(val(H), 1);
  CHECK_EQ(clicks::itv_state().min_while_change, 1);
  stub::release("t154/itv_h_p");
  stub::frame();
  CHECK_EQ(clicks::itv_state().min_while_change, 0);
  CHECK_EQ(val(M), 0);
  stub::once("t154/itv_m_p"); stub::frame();
  CHECK_EQ(val(M), 1);
  stub::once("t154/itv_m_m"); stub::frame();   // tens of minutes 0 < 5: +10 min
  CHECK_EQ(val(M), 11);
  stub::once("t154/itv_h_m"); stub::frame();   // tens of hours 0 < 2: +10 h
  CHECK_EQ(val(H), 11);
  stub::once("t154/itv_h_m"); stub::frame();   // 11 h: tens 1, ones 1 (not > 3): +10 h
  CHECK_EQ(val(H), 21);
  stub::once("t154/itv_h_p"); stub::once("t154/itv_h_p"); stub::frame();   // 23
  CHECK_EQ(val(H), 23);
  stub::once("t154/itv_h_p"); stub::frame();   // 23 -> 0 (-10800 + ... tu154: itv_1 2, itv_2 3)
  CHECK_EQ(val(H), 20);
  stub::sim_put("sim/time/total_running_time_sec", 1060);
  stub::frame();
  CHECK_EQ(val(M), 12);
  put("tu154b2/custom/msrp/msrp_power", 0);
  stub::frame();
  CHECK_EQ(val(H), 0);
  for (const char *c : {"t154/itv_h_m", "t154/itv_h_p", "t154/itv_m_m", "t154/itv_m_p"}) cover(c);

  curTest = "siv1";
  put("sim/custom/misc/siv1", 0);
  put("tu154b2/custom/lights/tech_light_set", 0);
  put("tu154b2/custom/switchers/spu_4_source", 1);
  stub::press("t154/siv1");
  CHECK_EQ(val("sim/custom/misc/siv1"), 1);
  CHECK_EQ(val("tu154b2/custom/lights/tech_light_set"), -1);
  stub::release("t154/siv1");
  CHECK_EQ(val("tu154b2/custom/switchers/spu_4_source"), 0);
  stub::once("t154/siv1");
  CHECK_EQ(val("sim/custom/misc/siv1"), 0);
  CHECK_EQ(val("tu154b2/custom/lights/tech_light_set"), 0);
  cover("t154/siv1");
}
static void test_egpws() {
  curTest = "egpws";
  put("tu154b2/custom/kontur/srpbz", 1);
  put("tu154b2/custom/egpws/dis_rppz", 0);
  stub::press("egpws/dis_rppz");
  CHECK_EQ(val("tu154b2/custom/egpws/dis_rppz"), 1);
  CHECK_EQ(val("tu154b2/custom/taws/taws_button"), 1);
  stub::release("egpws/dis_rppz");
  CHECK_EQ(val("tu154b2/custom/taws/taws_button"), 0);
  stub::once("egpws/dis_rppz");
  CHECK_EQ(val("tu154b2/custom/egpws/dis_rppz"), 0);
  put("tu154b2/custom/kontur/srpbz", 0);
  stub::once("egpws/dis_rppz");
  CHECK_EQ(val("tu154b2/custom/egpws/dis_rppz"), 0);
  stub::once("srpbz/onoff");
  CHECK_EQ(val("tu154b2/custom/kontur/srpbz"), 1);
  stub::once("srpbz/onoff");
  CHECK_EQ(val("tu154b2/custom/kontur/srpbz"), 0);
  cover("egpws/dis_rppz"); cover("srpbz/onoff");
}
static void test_vbe() {
  curTest = "vbe";
  put("tu154b2/custom/elec/bus27_volt_left", 27);
  put("tu154b2/custom/elec/bus27_volt_right", 27);
  put("tu154b2/custom/switchers/ovhd/vbe_1_on", 1);
  put("tu154b2/custom/switchers/ovhd/vbe_2_on", 1);
  const char *PL = "tu154b2/custom/gauges/alt/vbe_press_left", *PR = "tu154b2/custom/gauges/alt/vbe_press_right";
  const char *FL = "tu154b2/custom/gauges/alt/vbe_flightlevel_left", *FR = "tu154b2/custom/gauges/alt/vbe_flightlevel_right";
  put("tu154b2/custom/gauges/alt/vbe_mode_left", 0);
  put("tu154b2/custom/gauges/alt/vbe_mode_right", 1);
  stub::frame();   // XTLUA T154.vbe_cm rounds the flight level once on a mode change (feet: 3000 m -> 2987.04)
  put(PL, 760); put(PR, 760); put(FL, 3000); put(FR, 3000);
  stub::press("vbe/vbe_l_p_plus");
  CHECK_EQ(val(PL), 761);
  CHECK_EQ(val("sim/custom/gauges/alt/vbe_left_p_rot"), 25);
  stub::release("vbe/vbe_l_p_plus");
  CHECK_EQ(val("sim/custom/gauges/alt/vbe_left_p_rot"), 0);
  stub::once("vbe/vbe_l_p_minus");
  CHECK_EQ(val(PL), 760);
  // held: +1 every 10 frames between 0.1 and 3 s
  stub::press("vbe/vbe_l_p_plus");
  stub::frames(50);   // 1 s
  double p1 = val(PL);
  CHECK(p1 > 761 && p1 < 770);
  stub::release("vbe/vbe_l_p_plus");
  put(PL, 760);
  stub::once("vbe/vbe_r_p_plus");
  CHECK_EQ(val(PR), 761);
  stub::once("vbe/vbe_r_p_minus");
  CHECK_EQ(val(PR), 760);
  stub::once("vbe/vbe_l_h_plus");
  CHECK_EQ(val(FL), 3100);
  stub::once("vbe/vbe_l_h_minus");
  CHECK_EQ(val(FL), 3000);
  stub::once("vbe/vbe_r_h_plus");
  CHECK_EQ(val(FR), 3030.48);
  stub::once("vbe/vbe_r_h_minus");
  CHECK_EQ(val(FR), 3000);
  // held H > 0.7 s: every frame 100 m (mode 0)
  stub::press("vbe/vbe_l_h_plus");
  stub::frames(40);   // 0.8 s: frames past 0.7 s step each
  CHECK(val(FL) > 3100);
  CHECK_EQ(val("sim/custom/gauges/alt/vbe_left_h_rot"), 45);
  stub::release("vbe/vbe_l_h_plus");
  CHECK_EQ(val("sim/custom/gauges/alt/vbe_left_h_rot"), 0);
  // right P knob held > 3 s: the LEFT knob picture turns (tu154)
  stub::press("vbe/vbe_r_p_plus");
  stub::frames(160);
  CHECK_EQ(val("sim/custom/gauges/alt/vbe_left_p_rot"), 45);
  stub::release("vbe/vbe_r_p_plus");
  // no power: the setting stays, the knob still turns
  put("tu154b2/custom/switchers/ovhd/vbe_1_on", 0);
  put(FL, 3000);
  stub::press("vbe/vbe_l_h_plus");
  CHECK_EQ(val(FL), 3000);
  CHECK_EQ(val("sim/custom/gauges/alt/vbe_left_h_rot"), 25);
  stub::release("vbe/vbe_l_h_plus");
  for (const char *c : {"vbe_l_h_plus", "vbe_l_h_minus", "vbe_r_h_plus", "vbe_r_h_minus", "vbe_l_p_plus", "vbe_l_p_minus", "vbe_r_p_plus",
                        "vbe_r_p_minus"})
    cover(std::string("vbe/") + c);
}
static void test_tcas() {
  curTest = "tcas2000";
  put("tu154b2/custom/tcas/screen_mode", 0);
  put("tu154b2/custom/tcas/range_set", 3);
  put("sim/custom/tcas2000/l1", 0);
  stub::once("tcas2000/l1_up");
  CHECK_EQ(val("tu154b2/custom/tcas/range_set"), 4);
  CHECK_EQ(val("sim/custom/tcas2000/l1"), 324);
  stub::once("tcas2000/l1_up");
  CHECK_EQ(val("tu154b2/custom/tcas/range_set"), 4);
  stub::once("tcas2000/l1_dn");
  CHECK_EQ(val("tu154b2/custom/tcas/range_set"), 3);
  CHECK_EQ(val("sim/custom/tcas2000/l1"), 324);   // 288 + 36
  put("tu154b2/custom/tcas/level_mode", 0);
  stub::once("tcas2000/l2_up");
  CHECK_EQ(val("tu154b2/custom/tcas/level_mode"), -1);
  stub::once("tcas2000/l2_up");
  CHECK_EQ(val("tu154b2/custom/tcas/level_mode"), -1);
  stub::once("tcas2000/l2_dn"); stub::once("tcas2000/l2_dn"); stub::once("tcas2000/l2_dn");
  CHECK_EQ(val("tu154b2/custom/tcas/level_mode"), 1);
  put("sim/custom/tcas2000/mode", 0);
  put("sim/custom/tcas2000/atcfid", 0);
  put("sim/custom/tcas2000/cas67_screen_test", 0);
  stub::once("tcas2000/r1_up");
  CHECK_EQ(val("sim/custom/tcas2000/mode"), 1);
  stub::once("tcas2000/r1_dn"); stub::once("tcas2000/r1_dn");
  CHECK_EQ(val("sim/custom/tcas2000/mode"), -1);
  // squawk: RPUSH selects the digit, R2 turns it (0..7)
  TcasState &T = clicks::tcas_state();
  T.unit_sel = 0; T.sqwk_1000 = 7;
  stub::once("tcas2000/rpush");
  CHECK_EQ(T.unit_sel, 1);
  stub::once("tcas2000/r2_up");
  CHECK_EQ(T.sqwk_1000, 0);
  stub::once("tcas2000/r2_dn");
  CHECK_EQ(T.sqwk_1000, 7);
  for (int i = 0; i < 4; i++) stub::once("tcas2000/rpush");
  CHECK_EQ(T.unit_sel, 0);
  // flight id mode
  stub::once("tcas2000/fidbtn");
  CHECK_EQ(val("sim/custom/tcas2000/atcfid"), 1);
  stub::once("tcas2000/rpush");   // unit 1 (flight id char 1)
  put("tu154b2/custom/tcas2000/flt_no_1", 37);
  stub::once("tcas2000/r2_up");
  CHECK_EQ(val("tu154b2/custom/tcas2000/flt_no_1"), 1);
  stub::once("tcas2000/r2_dn");
  CHECK_EQ(val("tu154b2/custom/tcas2000/flt_no_1"), 37);
  stub::once("tcas2000/fidbtn");
  CHECK_EQ(val("sim/custom/tcas2000/atcfid"), 0);
  CHECK_EQ(T.unit_sel, 0);
  double s12 = val("sim/custom/tcas2000/sel12");
  stub::press("tcas2000/12btn");
  CHECK_EQ(val("sim/custom/tcas2000/sel12"), 1 - s12);
  CHECK_EQ(val("tu154b2/custom/tcas/tcas_button"), 1);
  stub::release("tcas2000/12btn");
  CHECK_EQ(val("tu154b2/custom/tcas/tcas_button"), 0);
  // power: needs 27 V and the TCAS switch
  put("tu154b2/custom/elec/bus27_volt_left", 27);
  put("tu154b2/custom/switchers/ovhd/tra_67_on", 1);
  put("sim/custom/tcas2000/tcas_pwr", 0);
  stub::once("tcas2000/lpush");
  CHECK_EQ(val("sim/custom/tcas2000/tcas_pwr"), 1);
  stub::once("tcas2000/lpush");
  CHECK_EQ(val("sim/custom/tcas2000/tcas_pwr"), 0);
  put("tu154b2/custom/switchers/ovhd/tra_67_on", 0);
  stub::once("tcas2000/lpush");
  CHECK_EQ(val("sim/custom/tcas2000/tcas_pwr"), 0);
  // RPUSH held > 4 s: flight level mode
  put("tu154b2/custom/tcas/fl_mode", 0);
  stub::press("tcas2000/rpush");
  stub::frames(210);
  CHECK_EQ(val("tu154b2/custom/tcas/fl_mode"), 1);
  CHECK_EQ(T.unit_sel, 0);
  stub::release("tcas2000/rpush");
  for (const char *c : {"l1_up", "l1_dn", "l2_up", "l2_dn", "r1_up", "r1_dn", "r2_up", "r2_dn", "fidbtn", "12btn", "lpush", "rpush"})
    cover(std::string("tcas2000/") + c);
}
static void test_stremyanka() {
  curTest = "stremyanka";
  put("sim/custom/t154_efb/popup_6", 1);
  put("sim/custom/t154gnd/stremya1_call", 0);
  put("tu154b2/custom/anim/ladder_1_call", 1);
  stub::press("t154gnd/call_stremyanka");
  CHECK_EQ(val("tu154b2/custom/anim/ladder_1_call"), 0);
  stub::release("t154gnd/call_stremyanka");
  CHECK_EQ(val("sim/custom/t154gnd/stremya1_call"), 1);
  stub::once("t154gnd/call_stremyanka");   // called: send it away
  CHECK_EQ(val("sim/custom/t154gnd/stremya1_call"), 0);
  put("sim/custom/t154_efb/popup_6", 0);
  // from the cockpit (head forward of the door): door 1 open -> ladder 1, placed at 20
  stub::sim_put("sim/graphics/view/pilots_head_z", -10);
  put("tu154b2/custom/anim/pax_door_1", 1);
  put("tu154b2/custom/anim/pax_door_2", 0);
  stub::once("t154gnd/call_stremyanka");
  CHECK_EQ(val("sim/custom/t154gnd/stremya1_call"), 1);
  CHECK_EQ(val("sim/custom/t154gnd/stremya1"), 20);
  stub::once("t154gnd/call_stremyanka");
  CHECK_EQ(val("sim/custom/t154gnd/stremya1_call"), 0);
  CHECK_EQ(val("sim/custom/t154gnd/stremya1"), 0);
  cover("t154gnd/call_stremyanka");
}
// tu154 tu154_cockpit.obj: "toggle button 0 0 sim/custom/t154_efb/popup_8" (contract min = max = 0), shown only while
// popup_8 != 0 (hide 0..0 popup_8): the iPad popup close button. The model click writes 0 (faithful); nothing else in tu154.
static void test_efb_popup_close() {
  curTest = "efb popup_8 close";
  const char *N = "sim/custom/t154_efb/popup_8";
  put(N, 1);
  click(N, 0);
  CHECK_EQ(val(N), 0);
  stub::frames(3);
  CHECK_EQ(val(N), 0);
  cover(N);
}
static void test_efb_volume() {
  curTest = "efb volume";
  const char *V = "tu154b2/custom/sounds_voulme";
  put(V, 500);
  stub::once("t154_efb/vol_up");
  CHECK_EQ(val(V), 550);
  stub::press("t154_efb/vol_up");
  stub::frames(14);   // 0.28 s: no repeat yet
  CHECK_EQ(val(V), 600);
  stub::frames(5);
  CHECK(val(V) > 600);
  stub::frames(30);
  stub::release("t154_efb/vol_up");
  CHECK(val(V) <= 1000);
  CHECK(val(V) >= 1000 - 1e-9);
  put(V, 30);
  stub::once("t154_efb/vol_dn");
  CHECK_EQ(val(V), 0);   // tu154: BEGIN steps while > 0 (-20), END clamps to 0 (once = BEGIN + END in one go)
  put(V, 30);
  stub::press("t154_efb/vol_dn");
  CHECK_EQ(val(V), -20);
  stub::release("t154_efb/vol_dn");
  CHECK_EQ(val(V), 0);
  cover("t154_efb/vol_up"); cover("t154_efb/vol_dn");
}
static void test_sim_cmds() {
  curTest = "sim commands";
  const char *const *pn;
  const Phase *pp;
  clicks::pass_log_clear();
  put("tu154b2/custom/absu/toga_comm", 0);
  stub::press("sim/engines/TOGA_power");
  CHECK_EQ(val("tu154b2/custom/absu/toga_comm"), 0);   // SASL phase 0: cleared
  stub::frame();                                       // phase 1 (continue): TOGA
  CHECK_EQ(val("tu154b2/custom/absu/toga_comm"), 1);
  CHECK(clicks::absu_cmd_state().TOGA_mode);
  CHECK(clicks::absu_cmd_state().TOGA_button);
  stub::release("sim/engines/TOGA_power");
  CHECK_EQ(val("tu154b2/custom/absu/toga_comm"), 0);
  CHECK(!clicks::absu_cmd_state().TOGA_button);
  int n = clicks::pass_log(&pn, &pp);
  CHECK(n >= 3);
  if (n >= 1) CHECK(!strcmp(pn[0], "sim/engines/TOGA_power"));
  put("tu154b2/custom/absu/roll_main_mode", 2);
  put("tu154b2/custom/absu/pitch_main_mode", 2);
  stub::press("sim/autopilot/fdir_toggle");
  CHECK_EQ(val("tu154b2/custom/absu/roll_main_mode"), 1);
  CHECK_EQ(val("tu154b2/custom/absu/pitch_main_mode"), 1);
  CHECK(clicks::absu_cmd_state().AP_button);
  stub::frame();
  CHECK(clicks::absu_cmd_state().AP_button);
  stub::release("sim/autopilot/fdir_toggle");
  CHECK(!clicks::absu_cmd_state().AP_button);
  n = clicks::pass_log(&pn, &pp);
  bool fd = false;
  for (int i = 0; i < n; i++) if (!strcmp(pn[i], "sim/autopilot/fdir_toggle")) fd = true;
  CHECK(fd);
  put("tu154b2/custom/lights/landing_mode_set_L", -1);
  stub::once("sim/lights/landing_lights_on");
  CHECK_EQ(val("tu154b2/custom/lights/landing_mode_set_L"), 0);
  CHECK_EQ(val("tu154b2/custom/lights/landing_mode_set_R"), 0);
  stub::once("sim/lights/landing_lights_on");
  stub::once("sim/lights/landing_lights_on");
  CHECK_EQ(val("tu154b2/custom/lights/landing_mode_set_R"), 1);
  stub::once("sim/lights/landing_lights_off");
  stub::once("sim/lights/landing_lights_off");
  stub::once("sim/lights/landing_lights_off");
  CHECK_EQ(val("tu154b2/custom/lights/landing_mode_set_L"), -1);
  CHECK(stub::simcmd_count("sim/lights/landing_lights_on") == 0);   // consumed (tu154 returns 0)
  // no tu154 handler: the X-Plane command goes on to the sim (core sim map)
  stub::logs_clear();
  for (const char *c : {"sim/FMS/CDU_popup", "sim/radios/obs1_up", "sim/radios/obs1_down", "sim/radios/obs2_up", "sim/radios/obs2_down",
                        "sim/view/flashlight_wht"}) {
    hold(c, 2);
    check(stub::simcmd_count(c, 0) == 1 && stub::simcmd_count(c, 2) == 1, __FILE__, __LINE__, std::string(c) + " forwarded");
    cover(c);
  }
  for (const char *c : {"sim/engines/TOGA_power", "sim/autopilot/fdir_toggle", "sim/lights/landing_lights_on", "sim/lights/landing_lights_off"})
    cover(c);
}

// ================================================ contract sweep ====================================================
// tu154 click logic kinds (notes) that need a specific test; the others are adopt / startup / bookkeeping
static bool reaction_kind(const char *how) {
  static const char *plain[] = {"init", "reset", "guard-cap", "cmd", "simcmd", "simpass", "anim", "timer"};
  for (const char *p : plain) if (!strcmp(how, p)) return false;
  return true;
}
static void test_contract() {
  const clicks::Note *N;
  int nn = clicks::notes(&N);
  std::set<std::string> react;
  for (int i = 0; i < nn; i++) if (reaction_kind(N[i].how)) react.insert(N[i].what);
  int plainOk = 0, simOk = 0, devices = 0;
  for (auto &r : rows) {
    bool writable = r.rw.find('w') != std::string::npos;
    if (!writable && r.kind != "cmd") continue;
    curTest = "contract " + r.kind + " " + r.name + (r.idx >= 0 ? "[" + std::to_string(r.idx) + "]" : "");
    if (r.kind == "cmd") {
      bool h = stub::cmd_handled(r.name.c_str()) || (r.name.compare(0, 4, "sim/") == 0 && covered.count(r.name));
      check(h, __FILE__, __LINE__, "command has a handler or a pass-through");
      check(covered.count(r.name) > 0, __FILE__, __LINE__, "command has a test");
      continue;
    }
    if (r.kind == "device") { devices++; continue; }   // EFB screen touch (AVI): see CLICKS.md
    if (r.kind == "sim") {
      // cockpit write of an X-Plane dataref: adopted through sim_set (no tu154 click logic; X-Plane / MSFS own it)
      double v = (r.mx == r.mx) ? r.mx : 1;
      std::string base = r.name;
      sim_set(base.c_str(), v, r.idx);
      check(near(stub::sim_get(base.c_str(), r.idx), v), __FILE__, __LINE__, "sim row adopted");
      sim_set(base.c_str(), r.mn == r.mn ? r.mn : 0, r.idx);
      simOk++;
      continue;
    }
    if (r.kind != "dref") continue;
    if (react.count(r.name)) {
      check(covered.count(r.name) > 0, __FILE__, __LINE__, "tu154 click logic has a specific test");
      continue;
    }
    // plain adopt: the click value stays after the systems ran
    double old = val(r.name.c_str(), r.idx);
    double v = 1;
    bool inr = !(r.mn == r.mn && v < r.mn) && !(r.mx == r.mx && v > r.mx);
    if (!inr || old == 1) v = (r.mn == r.mn && old != r.mn) ? r.mn : (r.mx == r.mx ? r.mx : 0);
    if (old == v) v = (r.mx == r.mx && r.mx != old) ? r.mx : old + 1;
    stub::click(r.name.c_str(), v, r.mn, r.mx, r.idx);
    double want = val(r.name.c_str(), r.idx);   // after clamp
    stub::frame();
    double got = val(r.name.c_str(), r.idx);
    bool ok = near(got, want);
    if (!ok && covered.count(r.name)) ok = true;   // value owned by tested click logic
    check(ok, __FILE__, __LINE__, "click adopted (" + std::to_string(want) + " -> " + std::to_string(got) + ")");
    stub::click(r.name.c_str(), old, NAN, NAN, r.idx);
    stub::frame();
    if (ok) plainOk++;
  }
  printf("contract sweep: %d plain dataref rows adopted, %d sim rows, %d device rows (AVI)\n", plainOk, simOk, devices);
}

// ================================================ notes dump ========================================================
static void dump_notes(const char *path) {
  FILE *f = fopen(path, "w");
  if (!f) return;
  const clicks::Note *N;
  int nn = clicks::notes(&N);
  fprintf(f, "what\thow\thso\n");
  for (int i = 0; i < nn; i++) fprintf(f, "%s\t%s\t%s\n", N[i].what, N[i].how, N[i].tu154);
  fclose(f);
  FILE *c = fopen("out/covered.txt", "w");
  if (c) { for (auto &s : covered) fprintf(c, "%s\n", s.c_str()); fclose(c); }
}

int main(int argc, char **argv) {
  bool verbose = argc > 1 && !strcmp(argv[1], "-v");
  stub::verbose(verbose);
  if (!load_contract()) { printf("contract/ckpt_drefs.csv not found\n"); return 2; }
  stub::boot();
  stub::frames(200);   // 4 s: load values, the 0.3 s panel resets and the 3 s ground panel reset have run
  test_startup();
  test_guards();
  test_busters();
  test_air_valve();
  test_kskv_gang();
  test_absu_console();
  test_ppn13();
  test_msrp_wheels();
  test_pnp();
  test_course_mp_map();
  test_ark();
  test_uns_keys();
  test_mfd();
  test_kav();
  test_wxr();
  test_efb_win();
  test_radio();
  test_itv_siv();
  test_egpws();
  test_vbe();
  test_tcas();
  test_stremyanka();
  test_efb_volume();
  test_efb_popup_close();
  test_sim_cmds();
  test_contract();
  dump_notes("out/handlers.txt");
  for (auto &m : failMsgs) printf("FAIL %s\n", m.c_str());
  printf("CLICKS tests: %d checks, %d PASS, %d FAIL\n", nPass + nFail, nPass, nFail);
  return nFail ? 1 : 0;
}
