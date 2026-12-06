// Tu-154M native EFB: load and balance (efb_apps.lua LB = the TU-154M-CE load panel rules as xp154 uses them) and the
// LOAD NOW effect of panels_2d/load_panel.lua (load_fast_btn 0 -> 1: stations per item, CG slider, planned tanks into
// m_fuel; the tanks are re-split first when they do not match the fuel plan fc_full + RLE ballast).
// Real-CG rules (xp154 16/11): empty CG 45 % MAC at _cgZ 73.104 ft, % MAC = 45 + cg_offset_z / 0.052845.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include "efb.h"

namespace t154 {
namespace efb {

const char *const kZoneName[5] = {"I", "II", "IV", "V", "VI"};
const int kZoneSeats[5] = {18, 44, 48, 42, 14};
const char *const kZoneRef[5] = {"zone_1", "zone_2", "zone_4", "zone_5", "zone_6"};

static D z[5], c1, c2, kitch, various, crew, cabin, tk[6], fast_btn, slow_btn, pay_set, cg_set, nofuel, fc_full, cax_nf;
static SimH h_empty;
static int last_fast = 0;
static uint32_t rng = 0x2545F491u;
static int rnd(int a, int b) {
  rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
  return a + (int)(rng % (uint32_t)(b - a + 1));
}

void lb_distribute(double total, double o[6]) {
  // GitHub #5 (06/12): below 12 750 kg every request loaded 12 750 kg. The book split is continued down instead: tank 1
  // first (3300), then tanks 3 up to 1725 each, then tanks 2 and 3 together (the 12 750 point is unchanged).
  if (total < 12750) {
    auto r25 = [](double v) { return std::floor(std::fmax(0.0, v) / 25) * 25; };
    o[0] = r25(std::fmin(3300.0, total)); o[1] = 0;
    double rem = std::fmax(0.0, total - o[0]);
    if (rem <= 3450) { o[2] = o[3] = 0; o[4] = o[5] = r25(rem / 2); }
    else { double q = r25((rem - 3450) / 4); o[2] = o[3] = q; o[4] = o[5] = q + 1725; }
    return;
  }
  if (total > 39750) { o[0] = 3300; o[1] = 6595; o[2] = o[3] = 9500; o[4] = o[5] = 5405; return; }
  if (total < 21550) { double q = std::ceil(((total - 6750) / 4) / 25) * 25; o[0] = 3300; o[1] = 0; o[2] = o[3] = q; o[4] = o[5] = q + 1725; return; }
  if (total < 33150) { double q = std::ceil(((total - 14150) / 2) / 25) * 25; o[0] = 3300; o[1] = 0; o[2] = o[3] = q; o[4] = o[5] = 5405; return; }
  o[0] = 3300; o[1] = std::ceil((total - 33150) / 25) * 25; o[2] = o[3] = 9500; o[4] = o[5] = 5405;
}
double lb_ballast(double total) {
  if (total >= 33150) return 0;
  double comm = get(c1) + get(c2);
  for (int i = 0; i < 5; i++) comm += get(z[i]) * 75;
  double zfw = get(nofuel);
  double b = comm < 11500 ? 6600 : comm < 14000 ? 4000 : comm < 16000 ? 2000 : 0;
  b = std::fmin(std::fmin(b, 18000 - comm), std::fmin(74000 - zfw, 100000 - zfw - std::fmax(total, 12750)));
  return std::fmax(0, std::floor(b / 100) * 100);
}
double lb_set_fuel(double total) {
  double o[6];
  lb_distribute(total, o);
  if (total < 33150) o[1] = lb_ballast(total);
  double s = 0;
  for (int i = 0; i < 6; i++) { set(tk[i], o[i]); s += o[i]; }
  return s;
}
double lb_cg_pct(double z_m) { return 45.0 + z_m / 0.052845; }

// presets (Empty / 25 / 50 / 75 / 100 %): passengers per zone, cabin crew; holds + galleys by range (100 % pax only)
static const int PRE[5][5][2] = {{{0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}}, {{3, 6}, {8, 14}, {9, 15}, {7, 13}, {2, 6}},
                                 {{7, 11}, {19, 25}, {21, 27}, {18, 24}, {5, 9}}, {{12, 16}, {30, 36}, {33, 39}, {29, 35}, {8, 12}},
                                 {{18, 18}, {44, 44}, {48, 48}, {42, 42}, {14, 14}}};
static const int PRE_CABIN[5] = {0, 3, 4, 5, 6};
static const int CARGO_RNG[4][6] = {{0, 0, 0, 0, 0, 0}, {2500, 3500, 0, 600, 0, 200}, {2000, 3000, 500, 1500, 0, 200}, {1800, 2800, 1700, 2700, 0, 200}};
void lb_preset(int k) {
  if (k < 0 || k > 4) return;
  for (int i = 0; i < 5; i++) set(z[i], rnd(PRE[k][i][0], PRE[k][i][1]));
  set(cabin, PRE_CABIN[k]);
  if (k < 4) {
    auto r100 = [](int lo, int hi) { return std::ceil(rnd(lo, hi) * 0.01) * 100; };
    const int *c = CARGO_RNG[k];
    set(c1, r100(c[0], c[1])); set(c2, r100(c[2], c[3])); set(kitch, r100(c[4], c[5]));
  }
}

void lb_live(Live &o) {
  double st[9], t[6];
  for (int i = 0; i < 9; i++) st[i] = sim("sim/flightmodel/weight/m_stations", i);
  for (int i = 0; i < 6; i++) t[i] = sim("sim/flightmodel/weight/m_fuel", i);
  double empty = sim("sim/aircraft/weight/acf_m_empty");
  o.fuel = 0;
  for (int i = 0; i < 6; i++) o.fuel += t[i];
  double pay = 0;
  for (int i = 0; i < 9; i++) pay += st[i];
  o.zfw = empty + pay;
  o.tow = o.zfw + o.fuel;
  o.pax = (st[4] + st[5] + st[6] + st[7] + st[8]) / 75;
  o.cargo = st[0] + st[1];
  o.cg = lb_cg_pct(sim("sim/flightmodel2/misc/cg_offset_z"));
}

// slow load press (load_panel.lua, while load_slow_btn == 1): boarding target for XTLua zmisc2 = planned ZFW floored to
// 10 kg minus the empty weight, and the CG slider value of the planned ZFW CG
static void lb_slow_target() {
  double empty = sim(h_empty), pax = 0;
  for (int i = 0; i < 5; i++) pax += get(z[i]);
  double dry = empty + get(crew) * 80 + get(cabin) * 80 + get(kitch) + get(various);
  double zfw = std::floor((dry + pax * 75 + get(c1) + get(c2)) / 10) * 10;
  set(pay_set, zfw - empty);
  double zfw_cg = std::floor(get(cax_nf) * 100 + 0.5) / 100;
  if (!(zfw_cg > 1)) zfw_cg = 45.0;
  set(cg_set, (zfw_cg - 45.0) * 5.2845 / 100);
}

// station masses of the planned load (load_panel lb_station_masses) -> m_stations, CG slider, planned tanks -> m_fuel
void lb_load_now() {
  // GitHub #5 (06/12, "fuel/loading doesn't load the amount it tells you"): the planned tanks shown on the FUEL page are
  // loaded as they are. xp154 re-split the calculator's fc_full whenever the plan differed from it, so a preset (15 / 20 /
  // 25 t), the custom amount or a hand-edited tank was replaced by the calculator figure at LOAD NOW. The calculator
  // amount is used only when nothing is planned.
  double fc = get(fc_full);
  double planned = 0;
  for (int i = 0; i < 6; i++) planned += get(tk[i]);
  if (fc > 0 && planned < 100) lb_set_fuel(fc);
  double st[9] = {get(c1), get(c2), get(crew) * 80, get(cabin) * 80 + get(kitch) + get(various),
                  get(z[0]) * 75, get(z[1]) * 75, get(z[2]) * 75, get(z[3]) * 75, get(z[4]) * 75};
  for (int i = 0; i < 9; i++) sim_set("sim/flightmodel/weight/m_stations", st[i], i);
  double zfw_cg = std::floor(get(cax_nf) * 100 + 0.5) / 100;
  if (!(zfw_cg > 1)) zfw_cg = 45.0;
  sim_set("sim/flightmodel/misc/cgz_ref_to_default", (zfw_cg - 45.0) * 5.2845 / 100);
  // m_fuel index 0..5 = tanks 1, 4, 2R, 2L, 3R, 3L; tk[] = 1, 4, 2L, 2R, 3L, 3R
  sim_set("sim/flightmodel/weight/m_fuel", get(tk[0]), 0);
  sim_set("sim/flightmodel/weight/m_fuel", get(tk[1]), 1);
  sim_set("sim/flightmodel/weight/m_fuel", get(tk[3]), 2);
  sim_set("sim/flightmodel/weight/m_fuel", get(tk[2]), 3);
  sim_set("sim/flightmodel/weight/m_fuel", get(tk[5]), 4);
  sim_set("sim/flightmodel/weight/m_fuel", get(tk[4]), 5);
}

static void init() {
  char b[80];
  auto p = [&](const char *n) { snprintf(b, sizeof b, "tu154b2/custom/payload/%s", n); return dr(b); };
  for (int i = 0; i < 5; i++) z[i] = p(kZoneRef[i]);
  c1 = p("cargo_1"); c2 = p("cargo_2"); kitch = p("kitchens"); various = p("various"); crew = p("crew_num"); cabin = p("cabin_num");
  tk[0] = p("tank_1"); tk[1] = p("tank_4"); tk[2] = p("tank_2L"); tk[3] = p("tank_2R"); tk[4] = p("tank_3L"); tk[5] = p("tank_3R");
  fast_btn = p("load_fast_btn"); pay_set = p("paylod_set"); cg_set = p("cg_set");
  slow_btn = dr("sim/custom/payload/load_slow_btn_new");
  h_empty = sim_h("sim/aircraft/weight/acf_m_empty", -1);
  nofuel = dr("sim/custom/t154_efb/nofuel_weight"); fc_full = dr("sim/custom/t154_efb/fc_full"); cax_nf = dr("sim/custom/t154_efb/cax_nf");
}
// 04/12 user: "When started, the aircraft starts loaded with no fuel. Please make sure it has 15T of fuel." MSFS spawns
// the Tu-154M with empty tanks (no fuel default of its own). Once per flight (the exe restarts per flight): on the ground,
// with the tanks below 300 kg for 2 s after the sim data arrived, load 15 000 kg in the book split (tanks 1 -> 2 -> 3,
// no ballast) and make it the EFB fuel plan. A fuel load set in MSFS (>= 300 kg) is left alone.
static void default_fuel() {
  static bool done = false;
  static double since = -1;
  if (done) return;
  if (run_time() > 120) { done = true; return; }   // only at the start of a flight
  const bool gnd = sim("sim/flightmodel/failures/onground_any") > 0.5;
  double tot = 0;
  for (int i = 0; i < 6; i++) tot += sim("sim/flightmodel/weight/m_fuel", i);
  if (!gnd || run_time() < 5) { since = -1; return; }
  // 05/12 native: MSFS spreads a fuel load set in its own UI over ITS tank layout -> tank 1 (feed, m_fuel[0]) far below
  // the book amount -> FUEL 2500 lamp at power-up with 20 t aboard. The total is kept, the split becomes the book one.
  double TOTAL = 15000;
  if (tot >= 300) {
    double b[6]; lb_distribute(tot, b);
    if (std::fabs(sim("sim/flightmodel/weight/m_fuel", 0) - b[0]) < 200) { done = true; log("fuel: start load %.0f kg kept (book split)", tot); return; }
    TOTAL = tot;
  } else {
    if (since < 0) since = run_time();
    if (run_time() - since < 2) return;
  }
  done = true;
  double o[6];   // tk order: 1, 4, 2L, 2R, 3L, 3R
  lb_distribute(TOTAL, o);
  double s = 0;
  for (int i = 0; i < 6; i++) s += o[i];
  o[4] -= (s - TOTAL) / 2; o[5] -= (s - TOTAL) / 2;   // exact total, trimmed on the tank 3 pair
  for (int i = 0; i < 6; i++) set(tk[i], o[i]);
  set(fc_full, TOTAL);
  // m_fuel index 0..5 = tanks 1, 4, 2R, 2L, 3R, 3L
  sim_set("sim/flightmodel/weight/m_fuel", o[0], 0);
  sim_set("sim/flightmodel/weight/m_fuel", o[1], 1);
  sim_set("sim/flightmodel/weight/m_fuel", o[3], 2);
  sim_set("sim/flightmodel/weight/m_fuel", o[2], 3);
  sim_set("sim/flightmodel/weight/m_fuel", o[5], 4);
  sim_set("sim/flightmodel/weight/m_fuel", o[4], 5);
  log(tot >= 300 ? "fuel: MSFS start load %.0f kg redistributed (T1 %.0f, T2 %.0f/%.0f, T3 %.0f/%.0f, T4 %.0f)" : "fuel: tanks empty at start -> default load %.0f kg (T1 %.0f, T2 %.0f/%.0f, T3 %.0f/%.0f, T4 %.0f)", TOTAL, o[0], o[2], o[3], o[4], o[5], o[1]);
}
static void update() {
  default_fuel();
  int f = get(fast_btn) == 1 ? 1 : 0;
  if (f && !last_fast) lb_load_now();   // load_panel acts while the button is 1; one application per press is the same
  last_fast = f;
  if (get(slow_btn) == 1) lb_slow_target();
}

T154_SYSTEM(efb_lb, 281, init, update)

}  // namespace efb
}  // namespace t154
