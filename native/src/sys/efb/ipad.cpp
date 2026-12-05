// Tu-154M native EFB: XTLua T154.ipad.lua (iPad EFB logic + the laptop EFB's t154_efb/x/* commands), after_physics order
// efb_config, efb_land_calc, efb_qfe_calc, efb_to_calc, efb_fuel_calc, efb_payload, efb_pwr, efb_battery, efb_misc.
// The volume buttons t154_efb/vol_up|dn are in src/sys/clicks (cmd_xtlua.cpp). Tablet datarefs do not exist in MSFS
// (no Tablet): eftab/* writes are dropped. calc_fork / wxr_req / efb_key_* have nil handlers in xp154 (no-ops here too).
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include "efb.h"

namespace t154 {
namespace efb {

// ---- datarefs (bound in init) ----------------------------------------------------------------------------------------
static D cargo1, cargo2, cargo3, cargo4, pax1, pax2, pax3, pax4, pax5, crew, cabin;
static D tank1, tank2l, tank2r, tank3l, tank3r, tank4;
static D nav_res, taxi, dist_osn, fl_osn, dist_alt, fl_alt;
static D fork_res, pass_count, pass_weight, cargo_weight, commerc_weight, empty_weight, nofuel_weight, fuel_weight, takeoff_weight, landing_weight;
static D cax_to, cax_nf, cax_ld, cax_now, cax_cr;
static D page, pwr, pwr_lit, timer_start, pwr_btn, enabled;
static D dist_osn_nm, fl_osn_m, dist_alt_nm, fl_alt_m, wind_corr, wind_corr_kts, wind_corr_alt, wind_corr_alt_kts;
static D fc_full, fc_main, fc_alt, ete_h, ete_m;
static D len_razb_28, len_razb_15, clean_speed, vapp[5], probeg[5];
static D remove_all, veh_type, batt_q, cable, charging_d, popup[9], popup_folder, popup_browser, power_mode, year_d;
static D des_md, des_mkr, des_notify, qfe_elev, qfe_elev_m, qfe_qnh, qfe_mmhg, qfe_hpa, qfe_inhg, kbd_popup, kbd_select;
static D vr15, vr28, v215, weight_act, bus36l, bus36r, ladder1, ladder2, sensor_caps, gear_blocks, engine_caps, gpu, fuel_tanker, catering;
static D hid_mil, hid_civ, hid_def, failures, x_fuel_req, icao[12];

// local state (XTLua script locals)
static int pg_folder = 0, pg_folder_set = 0, pg_browser = 0, pg_browser_set = 0, page_was = 0, page_was_set = 0;
static int bus36 = 0, pwr_btn_psh = 0, pwr_loc = 0;
static double fuel_for_load = 0, tyag_vor = 0;
static int step1 = 0, step2 = 0, step3 = 0, step4 = 0;
static double dist_crz = 0, crz_gnd_spd = 0;
static double btn_t0[6];
// X-Plane sim values read at 5 Hz (sim() resolves by name)
static double s_slider[7], s_cg_z = 0, s_tick = -1;

static uint32_t rng = 0x9e3779b9u;
static int rnd(int a, int b) {   // math.random(a, b), inclusive
  rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
  return a + (int)(rng % (uint32_t)(b - a + 1));
}

// ---- efb_qfe_calc / efb_config -----------------------------------------------------------------------------------------
static void qfe_calc() {
  set(qfe_elev_m, get(qfe_elev) * 0.3048);
  double hpa = get(qfe_qnh) - get(qfe_elev) / 27;
  set(qfe_hpa, hpa);
  set(qfe_inhg, hpa * 0.02953);
  set(qfe_mmhg, hpa * 0.75006);
}
static void config() {
  double m = get(hid_mil), c = get(hid_civ), d = get(hid_def);
  if (m == 1 && c == 1 && d == 0) set(veh_type, 0);
  if (m == 1 && c == 0 && d == 1) set(veh_type, 1);
  if (m == 0 && c == 1 && d == 1) set(veh_type, 2);
  double g = 0;
  for (int i = 0; i < 7; i++) g += s_slider[i];
  g += get(ladder1) + get(ladder2) + get(sensor_caps) + get(gear_blocks) + get(engine_caps) + get(gpu) + get(fuel_tanker) + get(catering);
  set(remove_all, g > 0 ? 1 : 0);
}

// ---- efb_land_calc / efb_to_calc -----------------------------------------------------------------------------------------
struct VT { double t, v; };
static double vtab(const VT *t, int n, double w) {
  if (w <= t[0].t) return t[0].v;
  for (int i = 1; i < n; i++)
    if (w <= t[i].t) return t[i - 1].v + (t[i].v - t[i - 1].v) * (w - t[i - 1].t) / (t[i].t - t[i - 1].t);
  return t[n - 1].v;
}
static const VT V0[] = {{60, 305}, {65, 318}, {70, 330}, {75, 345}, {80, 360}, {85, 374}, {90, 388}, {120, 388}};
static const VT V15[] = {{60, 263}, {65, 272}, {70, 280}, {75, 290}, {80, 300}, {85, 310}, {90, 320}, {120, 320}};
static const VT V28[] = {{60, 250}, {65, 260}, {70, 270}, {75, 278}, {80, 285}, {85, 295}, {90, 305}, {120, 305}};
static const VT V36[] = {{60, 245}, {65, 254}, {70, 263}, {75, 272}, {80, 280}, {85, 289}, {90, 298}, {120, 298}};
static const VT V45[] = {{60, 240}, {65, 248}, {70, 257}, {75, 266}, {80, 275}, {85, 283}, {90, 292}, {120, 292}};
static double run_len(double v, double g) {
  double ms = v * 0.277778;
  return std::ceil((ms * ms) / (2 * g * ((tyag_vor / 6.673 * 0.00000000001) + 0.02)) * 0.01) * 10;
}
static void land_calc() {
  double w_t = std::floor(get(weight_act) / 100) / 10;
  double v[5];
  if (w_t >= 60) {
    v[0] = std::floor(vtab(V0, 8, w_t)); v[1] = std::floor(vtab(V15, 8, w_t)); v[2] = std::floor(vtab(V28, 8, w_t));
    v[3] = std::floor(vtab(V36, 8, w_t)); v[4] = std::floor(vtab(V45, 8, w_t));
  } else { v[0] = 318; v[1] = 251; v[2] = 236; v[3] = 232; v[4] = 230; }
  for (int i = 0; i < 5; i++) { set(vapp[i], v[i]); set(probeg[i], run_len(v[i], 11.8)); }
}
static void to_calc() {
  set(clean_speed, get(v215) * 1.32);
  double w = get(weight_act);
  tyag_vor = w != 0 ? 31500 / (w * 9.80665) : 0;
  set(len_razb_15, run_len(get(vr15), 9.8));
  set(len_razb_28, run_len(get(vr28), 9.8));
}

// ---- efb_ballast / efb_fuel_calc -----------------------------------------------------------------------------------------
double ipad_ballast(double fuel_total) {
  if (fuel_total >= 33150) return 0;
  double comm = get(commerc_weight), zfw = get(nofuel_weight);
  double b = comm < 11500 ? 6600 : comm < 14000 ? 4000 : comm < 16000 ? 2000 : 0;
  b = std::fmin(std::fmin(b, 18000 - comm), std::fmin(74000 - zfw, 100000 - zfw - std::fmax(fuel_total, 12750)));
  return std::fmax(0, std::floor(b / 100) * 100);
}

static const double FLS[6] = {9600, 10100, 10600, 11100, 11600, 12100};
static const double BK_F[6][10] = {
  {4600, 7400, 10300, 13250, 16200, 19250, 22050, 24700, 27300, 29900}, {4600, 7300, 10100, 12900, 15800, 18750, 21550, 24150, 26650, 29150},
  {4600, 7200, 9900, 12650, 15500, 18350, 21050, 23600, 26050, 28450}, {4600, 7150, 9750, 12450, 15200, 18000, 20700, 23150, 25550, 27900},
  {4550, 7050, 9650, 12250, 14950, 17700, 20450, 22800, 25150, 27500}, {4550, 7000, 9550, 12100, 14750, 17500, 20200, 22550, 24850, 27050}};
static const double BK_W[6][10] = {
  {50, 150, 250, 400, 500, 600, 600, 700, 750, 850}, {50, 150, 250, 350, 450, 600, 600, 700, 750, 850}, {50, 150, 250, 350, 450, 550, 600, 650, 750, 800},
  {50, 150, 250, 350, 450, 550, 550, 650, 700, 750}, {50, 150, 250, 350, 450, 550, 600, 600, 700, 750}, {50, 150, 250, 300, 400, 550, 550, 600, 650, 700}};
static const double BK_K[6][10] = {
  {150, 200, 300, 400, 500, 600, 650, 750, 800, 900}, {150, 200, 300, 400, 450, 550, 650, 750, 800, 900}, {150, 200, 300, 400, 450, 550, 650, 700, 800, 850},
  {150, 200, 300, 350, 450, 550, 600, 700, 750, 850}, {150, 200, 300, 350, 450, 550, 600, 700, 750, 800}, {150, 200, 300, 350, 450, 500, 600, 700, 750, 800}};
static const double BK_T[6][10] = {
  {0.89, 1.46, 2.03, 2.60, 3.17, 3.74, 4.31, 4.88, 5.46, 6.04}, {0.89, 1.47, 2.04, 2.61, 3.18, 3.75, 4.32, 4.89, 5.46, 6.03},
  {0.89, 1.47, 2.04, 2.62, 3.19, 3.76, 4.33, 4.91, 5.48, 6.06}, {0.89, 1.47, 2.04, 2.61, 3.19, 3.76, 4.33, 4.90, 5.48, 6.06},
  {0.90, 1.47, 2.04, 2.61, 3.18, 3.75, 4.32, 4.89, 5.46, 6.04}, {0.90, 1.47, 2.04, 2.61, 3.18, 3.75, 4.32, 4.89, 5.46, 6.03}};
static const double RZT_D[16] = {100, 150, 200, 300, 400, 500, 600, 700, 800, 900, 1000, 1100, 1200, 1300, 1400, 1500};
static const double RZT[3][16] = {
  {3850, 4050, 4300, 4700, 5150, 5550, 5950, 6400, 6800, 7250, 7650, 8050, 8450, 8850, 9300, 9700},
  {4000, 4250, 4450, 4900, 5350, 5800, 6250, 6650, 7100, 7550, 7950, 8400, 8800, 9250, 9700, 10100},
  {4200, 4450, 4650, 5100, 5500, 6000, 6500, 6950, 7400, 7850, 8350, 8750, 9200, 9700, 10100, 10550}};
// Lua tables are 1-based: tbl[i] with i = floor(d / 500) in 1..9 -> C index i - 1
static double by_dist(const double *t, double d, double zero) {
  if (d <= 500) return zero + (t[0] - zero) * std::fmax(d, 0) / 500;
  int i = (int)std::fmin(std::floor(d / 500), 9);
  double x = (d - i * 500) / 500;
  return t[i - 1] + (t[i] - t[i - 1]) * x;
}
static double book_at(const double (*tbl)[10], double fl_m, double d, double zero) {
  if (fl_m <= FLS[0]) return by_dist(tbl[0], d, zero);
  if (fl_m >= FLS[5]) return by_dist(tbl[5], d, zero);
  for (int i = 0; i < 5; i++)
    if (fl_m <= FLS[i + 1]) {
      double a = by_dist(tbl[i], d, zero), b = by_dist(tbl[i + 1], d, zero);
      return a + (b - a) * (fl_m - FLS[i]) / (FLS[i + 1] - FLS[i]);
    }
  return 0;
}
static double interp(const double *xs, const double *ys, int n, double x) {
  if (x <= xs[0]) return ys[0];
  for (int i = 0; i < n - 1; i++)
    if (x <= xs[i + 1]) return ys[i] + (ys[i + 1] - ys[i]) * (x - xs[i]) / (xs[i + 1] - xs[i]);
  return ys[n - 1] + (ys[n - 1] - ys[n - 2]) * (x - xs[n - 1]) / (xs[n - 1] - xs[n - 2]);
}
static double fl10(double v) { return std::floor(v * 0.1) * 10; }

static void fuel_calc() {
  if (fuel_for_load > 0) {
    double req = fuel_for_load;
    double t1 = 0, t4 = 0, t3l = 0, t3r = 0, t2l = 0, t2r = 0;
    set(tank1, 0); set(tank4, 0); set(tank3l, 0); set(tank3r, 0); set(tank2l, 0); set(tank2r, 0);
    if (fuel_for_load > 3300) { t1 = 3300; fuel_for_load -= 3300; step1 = 1; }
    else { t1 = fuel_for_load; fuel_for_load = 0; step1 = step2 = step3 = step4 = 0; }
    if (fuel_for_load > 3450 && step1 > 0) { t3l = t3r = 1725; fuel_for_load -= 3450; step2 = 1; }
    else if (step1 > 0) { t3l = t3r = fl10(fuel_for_load / 2); fuel_for_load = 0; step1 = step2 = step3 = step4 = 0; }
    if (fuel_for_load > 14800 && step2 > 0) { t3l = t3r = 5405; t2l = t2r = 3700; fuel_for_load -= 14800; step3 = 1; }
    else if (step2 > 0) {
      t3l = t3r = 1725 + fl10(fuel_for_load / 4); t2l = t2r = fl10(fuel_for_load / 4);
      fuel_for_load = 0; step1 = step2 = step3 = step4 = 0;
    }
    if (fuel_for_load > 11600 && step3 > 0) { t2l = t2r = 9500; fuel_for_load -= 11600; step4 = 1; }
    else if (step3 > 0) { t2l = t2r = 3700 + fl10(fuel_for_load / 2); fuel_for_load = 0; step1 = step2 = step3 = step4 = 0; }
    if (fuel_for_load > 0 && step4 > 0) { t4 = fuel_for_load; fuel_for_load = 0; step1 = step2 = step3 = step4 = 0; }
    set(tank1, t1); set(tank4, t4); set(tank3l, t3l); set(tank3r, t3r); set(tank2l, t2l); set(tank2r, t2r);
    if (req < 33150) set(tank4, ipad_ballast(req));
  }
  double flo = get(fl_osn), fla = get(fl_alt), wc = get(wind_corr), wca = get(wind_corr_alt), nf = get(nofuel_weight);
  double dosn = get(dist_osn), dalt = get(dist_alt), navr = get(nav_res), tx = get(taxi);
  // the B-donor formula (kept: its intermediate values feed the NM / m conversions; results are overwritten below)
  set(dist_osn_nm, std::floor(dosn * 0.539957 * 0.1) * 10);
  set(dist_alt_nm, std::floor(dalt * 0.539957 * 0.1) * 10);
  set(fl_osn_m, std::floor(flo * 100 * 0.3048 * 0.1) * 10);
  set(fl_alt_m, std::floor(fla * 100 * 0.3048 * 0.1) * 10);
  set(wind_corr_kts, std::floor(wc * 0.539957 * 0.1) * 10);
  set(wind_corr_alt_kts, std::floor(wca * 0.539957 * 0.1) * 10);
  double tow_loc = nf + get(fc_full);
  double dist_clb = (flo * 0.45) - (flo != 0 ? 390 / flo * 20 : 0) + (80000 - tow_loc) / 400;
  double dist_des = flo / 1.7;
  crz_gnd_spd = (flo * 3.5 < 870) ? flo * 3.5 + wc : 870 + wc;
  dist_crz = dosn - dist_clb - dist_des;
  // RLE Tu-154M book planning (3.1.4 / 7.5): overwrites fc_main, fc_alt, fc_full, ete and landing weight
  double dist = std::fmax(dosn, 0), fl_m = flo * 100 * 0.3048, wind = wc, trip, kzt, hours;
  if (fl_m >= 9600 - 1) {
    trip = book_at(BK_F, fl_m, dist, 1200) - (wind / 30) * book_at(BK_W, fl_m, dist, 0);
    kzt = book_at(BK_K, fl_m, dist, 0);
    hours = book_at(BK_T, fl_m, dist, 0);
    double tas = hours > 0.2 ? dist / hours : 800;
    hours = hours * tas / std::fmax(tas + wind, 200);
  } else {
    double gs = std::fmax(std::fmin(flo * 3, 900) + wind, 200);
    hours = dist / gs + 0.2;
    trip = 1200 + 5250 * dist / gs;
    kzt = 0;
  }
  kzt = std::fmax(std::fmax(kzt, trip * 0.03), navr);
  double lm = (nf + 6000) / 1000;
  double w = std::fmax(0, std::fmin(2, (lm - 70) / 5));
  int i0 = (int)std::fmin(std::floor(w), 1);
  double ra = interp(RZT_D, RZT[i0], 16, dalt), rb = interp(RZT_D, RZT[i0 + 1], 16, dalt);
  double rzt = ra + (rb - ra) * (w - i0);
  rzt = rzt - (wca / 30) * 0.17 * dalt;
  if (rzt + kzt < 5000) kzt = 5000 - rzt;
  double fmain = std::ceil(trip * 0.01) * 100, falt = std::ceil(rzt * 0.01) * 100;
  double total = fmain + falt + std::ceil(kzt * 0.01) * 100 + tx;
  double fc = std::fmax(12750, std::fmin(39750, total));
  set(fc_main, fmain); set(fc_alt, falt); set(fc_full, fc);
  double h = std::floor(hours);
  set(ete_h, h); set(ete_m, std::floor((hours - h) * 60));
  set(landing_weight, nf + fc - fmain - tx + ipad_ballast(fc));
}

// ---- efb_payload ------------------------------------------------------------------------------------------------------
static double arm(double z_ft) { return (z_ft - 73.104) * 0.3048; }
static void payload() {
  double crew_w = get(crew) * 80, cabin_w = get(cabin) * 80, kitch_w = get(cargo3), various_w = get(cargo4);
  double z1 = get(pax1), z2 = get(pax2), z4 = get(pax3), z5 = get(pax4), z6 = get(pax5), c1 = get(cargo1), c2 = get(cargo2);
  static const double A_Z1 = arm(19.9), A_Z2 = arm(33.0), A_Z4 = arm(62.2), A_Z5 = arm(80.9), A_Z6 = arm(92.5);
  static const double A_H1 = arm(36.06), A_H2 = arm(79.0), A_CREW = arm(10.5), A_GAL = arm(43.0);
  static const double A_T1 = arm(67.22), A_T4 = arm(60.99), A_T2 = arm(66.73), A_T3 = arm(80.84);
  auto ce_cg = [&](double t1, double t4, double t2l, double t2r, double t3l, double t3r) {
    double moment = z1 * 75 * A_Z1 + z2 * 75 * A_Z2 + z4 * 75 * A_Z4 + z5 * 75 * A_Z5 + z6 * 75 * A_Z6 + c1 * A_H1 + c2 * A_H2 +
                    crew_w * A_CREW + (cabin_w + kitch_w + various_w) * A_GAL + t1 * A_T1 + t4 * A_T4 + (t2l + t2r) * A_T2 + (t3l + t3r) * A_T3;
    double total = (z1 + z2 + z4 + z5 + z6) * 75 + c1 + c2 + crew_w + cabin_w + kitch_w + various_w + t1 + t4 + t2l + t2r + t3l + t3r + 54865;
    return 45.0 + (moment / total) / 5.2845 * 100;
  };
  double T1 = get(tank1), T4 = get(tank4), T2L = get(tank2l), T2R = get(tank2r), T3L = get(tank3l), T3R = get(tank3r);
  set(cax_nf, ce_cg(0, 0, 0, 0, 0, 0));
  set(cax_to, ce_cg(T1, T4, T2L, T2R, T3L, T3R));
  auto land = [&](double trip, double &a1, double &a4, double &a2, double &a3) {
    double t2 = T2L + T2R, t3 = T3L + T3R;
    a2 = t2 - trip; a3 = t3; a4 = T4; a1 = T1;
    if (a2 < 100) {
      a2 = 100; a3 = t3 - (trip - t2);
      if (a3 < 100) {
        a3 = 100; a4 = T4 - (trip - (t2 + t3));
        if (a4 < 50) { a4 = 50; a1 = T1 - (trip - (t2 + t3 + a4)); if (a1 < 50) a1 = 50; }
      }
    }
  };
  double main = get(fc_main), tot = T1 + T4 + T2L + T2R + T3L + T3R, trip;
  if (main > 0) trip = main + get(nav_res);
  else { trip = main; if (trip <= 0 || trip >= tot) trip = std::fmax(0, tot - 6000); }
  double a1, a4, a2, a3;
  land(trip, a1, a4, a2, a3); set(cax_ld, ce_cg(a1, a4, a2 / 2, a2 / 2, a3 / 2, a3 / 2));
  land(trip / 2, a1, a4, a2, a3); set(cax_cr, ce_cg(a1, a4, a2 / 2, a2 / 2, a3 / 2, a3 / 2));
  set(cax_now, 45.0 + s_cg_z / 0.052845);
  double pc = z1 + z2 + z4 + z5 + z6;
  set(pass_count, pc); set(pass_weight, pc * 75); set(cargo_weight, c1 + c2);
  set(commerc_weight, pc * 75 + c1 + c2);
  double ew = 54865 + crew_w + cabin_w + kitch_w + various_w;
  set(empty_weight, ew); set(nofuel_weight, ew + pc * 75 + c1 + c2);
  set(fuel_weight, tot); set(takeoff_weight, ew + pc * 75 + c1 + c2 + tot);
}

// ---- efb_pwr / efb_misc / efb_battery ---------------------------------------------------------------------------------------
static void popups_off(bool with5) {
  for (int i = 0; i < 9; i++) if (i != 5 && i != 6 && (with5 || i != 4)) set(popup[i], 0);
  set(power_mode, 2);
  pg_folder_set = pg_folder = pg_browser_set = pg_browser = 0;
}
static void pwr_logic() {
  bus36 = (get(bus36l) > 5 || get(bus36r) > 5) ? 1 : 0;
  if (get(pwr_btn) > 0) {
    if (pwr_loc < 1 && pwr_btn_psh < 1) { pwr_btn_psh = 1; pwr_loc = 1; }
    if (pwr_loc > 0 && pwr_btn_psh < 1) { pwr_btn_psh = 1; set(pwr, 0); pwr_loc = 0; popups_off(false); }
  } else pwr_btn_psh = 0;
  if (pwr_loc < 1) { set(page, 0); set(timer_start, 0); }
}
static void misc_logic() {
  int pg = (int)get(page);
  if (!(pg == 60 || pg == 23)) { set(kbd_popup, 0); set(kbd_select, 0); }
  if (get(popup_folder) > 0 && get(page) < 100) set(page, 100);
  if (get(popup[7]) > 0) { set(popup_folder, 0); set(popup_browser, 0); }
  if (get(popup_browser) > 0 && get(page) < 60) set(page, 60);
  if (get(popup_folder) > 0) {
    if (pg_folder_set < 1) { pg_folder_set = 1; if (get(popup_browser) > 0) set(popup_browser, 0); set(page, 100); }
  } else {
    if (pg_folder_set > 0) { set(page, pg_folder); pg_folder_set = 0; }
    else if (get(page) < 60) pg_folder = (int)get(page);
  }
  if (get(popup_browser) > 0) {
    if (pg_browser_set < 1) { pg_browser_set = 1; if (get(popup_folder) > 0) set(popup_folder, 0); set(page, 60); }
  } else {
    if (pg_browser_set > 0) { set(page, pg_browser); pg_browser_set = 0; }
    else if (get(page) < 60) pg_browser = (int)get(page);
  }
  if (get(enabled) == 0) { set(page, -1); page_was_set = 1; }
  else {
    if (page_was_set > 0) { set(page, page_was > 0 ? page_was : 0); page_was_set = 0; }
    if (page_was_set == 0) page_was = (int)get(page);
  }
  set(pwr_lit, get(timer_start) > 0 ? 1 : 0);
  if (pwr_loc > 0 && get(timer_start) == 0) set(timer_start, get(batt_q) > 1 ? 21.5 : 30);
  if (get(timer_start) > 2) set(timer_start, get(timer_start) - 0.015);
  double ts = get(timer_start);
  if (ts > 22 && ts < 25) { set(pwr, 0); pwr_loc = 0; popups_off(true); }
  if (get(batt_q) < 1 && get(pwr) > 0) { set(pwr, 0); pwr_loc = 0; set(timer_start, 0); }
  ts = get(timer_start);
  if (ts > 2 && ts < 3 && get(pwr) < 1) set(pwr, 1);
}
static double last_brt = -1;
static void battery_logic(double dt) {
  double brt = get(power_mode) == 2 ? 1 : 0.6;
  if (brt != last_brt) { last_brt = brt; sim_set("sim/cockpit2/switches/instrument_brightness_ratio", brt, 19); }
  if (get(enabled) < 1) set(cable, 0);
  set(charging_d, (get(cable) > 0 && bus36 > 0) ? 1 : 0);
  double q = get(batt_q), pm = get(power_mode);
  if (get(charging_d) < 1) {
    if (q > 0) q -= (get(pwr) < 1 ? 0.00011574074 : 0.006944444444) * pm * dt;
  } else if (q < 100) q += 0.006944444444 * dt;
  set(batt_q, q);
}

// ---- buttons -------------------------------------------------------------------------------------------------------------
static void zero_ground() {
  set(remove_all, 0);
  for (int i = 0; i < 7; i++) { sim_set("sim/cockpit2/switches/custom_slider_on", 0, i); s_slider[i] = 0; }
  set(ladder1, 0); set(ladder2, 0); set(popup[5], 0); set(popup[6], 0);
  set(sensor_caps, 0); set(gear_blocks, 0); set(engine_caps, 0); set(gpu, 0); set(fuel_tanker, 0); set(catering, 0);
}
static void des_calc() {
  double agl = sim("sim/flightmodel/position/y_agl");
  if (agl > 3000) {
    double gs = sim("sim/flightmodel/position/groundspeed"), tas = sim("sim/flightmodel/position/true_airspeed");
    double ft = agl * 3.28084;
    double a_mach = ft - 31700 > 0 ? ft - 31700 : 0, a_slow = ft - 10000 > 0 ? 10000 : ft, a_norm = ft - a_mach - a_slow;
    double wvc = (tas - gs) * 15.5844;
    double mp = (a_mach / (ft / 100)) * 0.01, np = (a_norm / (ft / 100)) * 0.01, sp = (a_slow / (ft / 100)) * 0.01;
    double vs = 3000 * mp + 2200 * np + 1600 * sp + wvc;
    double ds = (445 * sp + 495 * (np + mp)) + ((gs * 3.6) - (445 * sp + 495 * (np + mp))) / 2;
    set(des_md, ds * ((ft / vs) / 60) + 10);
    double vsk = 4800 * mp + 3000 * np + 1600 * sp + wvc;
    double dk = (445 * sp + 570 * (np + mp)) + ((gs * 3.6) - (445 * sp + 570 * (np + mp))) / 2;
    set(des_mkr, dk * ((ft / vsk) / 60) + 18);
  } else set(des_notify, 1);
}
static void set_pax(int a1, int b1, int a2, int b2, int a3, int b3, int a4, int b4, int a5, int b5) {
  set(pax1, rnd(a1, b1)); set(pax2, rnd(a2, b2)); set(pax3, rnd(a3, b3)); set(pax4, rnd(a4, b4)); set(pax5, rnd(a5, b5));
}
static double c100(int a, int b) { return std::ceil(rnd(a, b) * 0.01) * 100; }

static void btn(int pg, int n, int phase, double dur) {
  if (n == 1) {
    if (phase == 0) {
      if (pg == 1) { set(pax1, 0); set(pax2, 0); set(pax3, 0); set(pax4, 0); set(pax5, 0); set(cargo1, 0); set(cargo2, 0); set(cargo3, 0); set(cargo4, 0); }
      if (pg == 11) fuel_for_load = 15000;
      if (pg == 2) { fuel_for_load = get(fc_full); set(page, 11); }
      if (pg == 4) zero_ground();
      if (pg == 21) des_calc();
      if (pg == 22 && get(qfe_elev) > -1000) set(qfe_elev, get(qfe_elev) - 5);
    }
    if (phase == 1 && dur > 0.3 && pg == 22 && get(qfe_elev) > -1000) set(qfe_elev, get(qfe_elev) - 15);
    if (phase == 2 && pg == 22 && get(qfe_elev) < -1000) set(qfe_elev, -1000);
  } else if (n == 2) {
    if (phase == 0) {
      if (pg == 1) {
        set_pax(3, 6, 8, 14, 9, 15, 7, 13, 2, 6);
        set(cargo1, c100(2500, 3500)); set(cargo2, c100(0, 600)); set(cargo3, c100(0, 200)); set(cargo4, 370);
      }
      if (pg == 11) fuel_for_load = 20000;
      if (pg == 5) set(failures, get(failures) < 3 ? get(failures) + 1 : 0);
      if (pg == 22 && get(qfe_elev) < 3000) set(qfe_elev, get(qfe_elev) + 5);
    }
    if (phase == 1 && pg == 22 && dur > 0.3 && get(qfe_elev) < 3000) set(qfe_elev, get(qfe_elev) + 15);
    if (phase == 2 && pg == 22 && get(qfe_elev) > 3000) set(qfe_elev, 3000);
  } else if (n == 3) {
    if (phase == 0) {
      if (pg == 1) {
        set_pax(7, 11, 19, 25, 21, 27, 18, 24, 5, 9);
        set(cargo1, c100(2000, 3000)); set(cargo2, c100(500, 1500)); set(cargo3, c100(0, 200)); set(cargo4, 370);
      }
      if (pg == 11) fuel_for_load = 25000;
      if (pg == 22 && get(qfe_qnh) > 900) set(qfe_qnh, get(qfe_qnh) - 1);
    }
    if (phase == 1 && pg == 22 && dur > 0.3 && get(qfe_qnh) > 900) set(qfe_qnh, get(qfe_qnh) - 1);
    if (phase == 2 && pg == 22 && get(qfe_qnh) < 900) set(qfe_qnh, 900);
  } else if (n == 4) {
    if (phase == 0) {
      if (pg == 1) {
        set_pax(12, 16, 30, 36, 33, 39, 29, 35, 8, 12);
        set(cargo1, c100(1800, 2800)); set(cargo2, c100(1700, 2700)); set(cargo3, c100(0, 200)); set(cargo4, 370);
      }
      if (pg == 11) fuel_for_load = 39705;
      if (pg == 22 && get(qfe_qnh) < 1100) set(qfe_qnh, get(qfe_qnh) + 1);
    }
    if (phase == 1 && pg == 22 && dur > 0.3 && get(qfe_qnh) < 1100) set(qfe_qnh, get(qfe_qnh) + 1);
    if (phase == 2 && pg == 22 && get(qfe_qnh) > 1100) set(qfe_qnh, 1100);
  } else if (n == 5) {
    if (phase == 0) {
      if (pg == 1) { set(pax1, 18); set(pax2, 44); set(pax3, 48); set(pax4, 42); set(pax5, 14); }
      if (pg == 11) {
        set(tank1, sim("sim/flightmodel/weight/m_fuel", 0)); set(tank2r, sim("sim/flightmodel/weight/m_fuel", 2));
        set(tank2l, sim("sim/flightmodel/weight/m_fuel", 3)); set(tank3r, sim("sim/flightmodel/weight/m_fuel", 4));
        set(tank3l, sim("sim/flightmodel/weight/m_fuel", 5)); set(tank4, sim("sim/flightmodel/weight/m_fuel", 1));
      }
    }
  }
}
void ipad_btn(int pg, int n, Phase ph) {
  if (n < 1 || n > 5) return;
  if (ph == BEGIN) btn_t0[n] = run_time();
  double was = get(page);
  set(page, pg);
  btn(pg, n, (int)ph, run_time() - btn_t0[n]);
  set(page, was);   // x_page_call restores the page at once (btn1 on page 2 sets 11: restored too)
}
static void on_btn(Phase ph, void *ud) {
  int n = (int)(intptr_t)ud;
  if (ph == BEGIN) btn_t0[n] = run_time();
  btn((int)get(page), n, (int)ph, run_time() - btn_t0[n]);
}
void ipad_fuel_amount(double req) {
  double kg = std::floor(std::fmax(0, std::fmin(39750, req)) / 10) * 10;
  if (kg > 0) fuel_for_load = kg;
}
struct XCmd { const char *name; int page, btn; };
static const XCmd kX[] = {
  {"t154_efb/x/pax_empty", 1, 1}, {"t154_efb/x/pax_25", 1, 2}, {"t154_efb/x/pax_50", 1, 3}, {"t154_efb/x/pax_75", 1, 4},
  {"t154_efb/x/pax_full", 1, 5}, {"t154_efb/x/fuel_15t", 11, 1}, {"t154_efb/x/fuel_20t", 11, 2}, {"t154_efb/x/fuel_25t", 11, 3},
  {"t154_efb/x/fuel_full", 11, 4}, {"t154_efb/x/fuel_current", 11, 5}, {"t154_efb/x/fuel_calc_load", 2, 1},
  {"t154_efb/x/gnd_remove_all", 4, 1}, {"t154_efb/x/descent_calc", 21, 1}, {"t154_efb/x/failures_cycle", 5, 2},
};
static void on_x(Phase ph, void *ud) { const XCmd *x = (const XCmd *)ud; ipad_btn(x->page, x->btn, ph); }

// ---- system ----------------------------------------------------------------------------------------------------------------
static void init() {
  const char *P = "tu154b2/custom/payload/", *E = "sim/custom/t154_efb/";
  char b[96];
  auto p = [&](const char *n) { snprintf(b, sizeof b, "%s%s", P, n); return dr(b); };
  auto e = [&](const char *n) { snprintf(b, sizeof b, "%s%s", E, n); return dr(b); };
  cargo1 = p("cargo_1"); cargo2 = p("cargo_2"); cargo3 = p("kitchens"); cargo4 = p("various");
  pax1 = p("zone_1"); pax2 = p("zone_2"); pax3 = p("zone_4"); pax4 = p("zone_5"); pax5 = p("zone_6");
  crew = p("crew_num"); cabin = p("cabin_num");
  tank1 = p("tank_1"); tank2l = p("tank_2L"); tank2r = p("tank_2R"); tank3l = p("tank_3L"); tank3r = p("tank_3R"); tank4 = p("tank_4");
  nav_res = p("nav_fuel"); taxi = p("taxi_fuel"); dist_osn = p("main_dist"); fl_osn = p("main_fl"); dist_alt = p("alt_dist"); fl_alt = p("alt_fl");
  fork_res = e("fork_result");
  pass_count = e("pass_count"); pass_weight = e("pass_weight"); cargo_weight = e("cargo_weight"); commerc_weight = e("commerc_weight");
  empty_weight = e("empty_weight"); nofuel_weight = e("nofuel_weight"); fuel_weight = e("fuel_weight"); takeoff_weight = e("takeoff_weight");
  landing_weight = e("landing_weight");
  cax_to = e("cax_to"); cax_nf = e("cax_nf"); cax_ld = e("cax_ld"); cax_now = e("cax_now"); cax_cr = e("cax_cr");
  page = e("page"); pwr = e("power"); pwr_lit = e("power_lit"); timer_start = e("timer_start"); pwr_btn = e("power_btn"); enabled = e("enabled");
  dist_osn_nm = dr("sim/custom/payload/main_dist_nm"); fl_osn_m = dr("sim/custom/payload/main_fl_meters");
  dist_alt_nm = dr("sim/custom/payload/alt_dist_nm"); fl_alt_m = dr("sim/custom/payload/alt_fl_meters");
  wind_corr = e("fc_wind_corr"); wind_corr_kts = e("fc_wind_corr_kts"); wind_corr_alt = e("fc_wind_corr_alt"); wind_corr_alt_kts = e("fc_wind_corr_alt_kts");
  fc_full = e("fc_full"); fc_main = e("fc_main"); fc_alt = e("fc_alt"); ete_h = e("fc_ete_h"); ete_m = e("fc_ete_m");
  len_razb_28 = e("length_razb_28"); len_razb_15 = e("length_razb_15"); clean_speed = e("clean_speed");
  static const char *VN[5] = {"0", "15", "28", "36", "45"};
  for (int i = 0; i < 5; i++) {
    char n[32];
    snprintf(n, sizeof n, "vapp_%s", VN[i]); vapp[i] = e(n);
    snprintf(n, sizeof n, "probeg_%s", VN[i]); probeg[i] = e(n);
  }
  remove_all = dr("sim/custom/payload/remove_all_gnd"); veh_type = e("ground_veh_type");
  batt_q = e("battery_q"); cable = e("cable_connect"); charging_d = e("charging");
  for (int i = 0; i < 9; i++) { char n[16]; snprintf(n, sizeof n, "popup_%d", i + 1); popup[i] = e(n); }
  popup_folder = e("popup_folder"); popup_browser = e("popup_browser"); power_mode = e("efb_power_mode"); year_d = e("year");
  des_md = e("des_distance_md"); des_mkr = e("des_distance_mkr"); des_notify = e("show_des_calc_notify");
  qfe_elev = e("qfe_elev"); qfe_elev_m = e("qfe_elev_m"); qfe_qnh = e("qfe_qnh"); qfe_mmhg = e("qfe_mmhg"); qfe_hpa = e("qfe_hpa"); qfe_inhg = e("qfe_inhg");
  kbd_popup = e("kbp_popup"); kbd_select = e("kbp_select");
  vr15 = dr("tu154b2/custom/speeds/vr_15"); vr28 = dr("tu154b2/custom/speeds/vr_28"); v215 = dr("tu154b2/custom/speeds/v2_15");
  weight_act = dr("tu154b2/custom/misc/weight_actual");
  bus36l = dr("tu154b2/custom/elec/bus36_volt_left"); bus36r = dr("tu154b2/custom/elec/bus36_volt_right");
  ladder1 = dr("tu154b2/custom/anim/ladder_1_call"); ladder2 = dr("tu154b2/custom/anim/ladder_2_call");
  sensor_caps = dr("tu154b2/custom/anim/sensors_caps"); gear_blocks = dr("tu154b2/custom/anim/gear_blocks");
  engine_caps = dr("tu154b2/custom/anim/engine_caps"); gpu = dr("tu154b2/custom/anim/gpu_present");
  fuel_tanker = dr("tu154b2/custom/anim/fuel_tanker_call"); catering = dr("tu154b2/custom/anim/catering_call");
  hid_mil = dr("sim/custom/t154cfg/hide_mil"); hid_civ = dr("sim/custom/t154cfg/hide_civ"); hid_def = dr("sim/custom/t154cfg/hide_def");
  failures = dr("tu154b2/custom/failures/failures_enabled");
  x_fuel_req = e("x_fuel_req");
  static const char *IC[12] = {"fork_dep1", "fork_dep2", "fork_dep3", "fork_dep4", "fork_arr1", "fork_arr2", "fork_arr3", "fork_arr4", "wx_icao1", "wx_icao2", "wx_icao3", "wx_icao4"};
  for (int i = 0; i < 12; i++) { icao[i] = e(IC[i]); set(icao[i], 1); }
  // script-load values (T154.ipad.lua top level)
  set(taxi, 500); set(nav_res, 2000);
  rng ^= (uint32_t)(run_time() * 1000) + 0x1234567u;
  set(batt_q, rnd(30, 100)); set(power_mode, 2); set(qfe_qnh, 1013); set(qfe_elev, 0);
  on_command(C_t154_efb_btn1, on_btn, (void *)(intptr_t)1);
  on_command(C_t154_efb_btn2, on_btn, (void *)(intptr_t)2);
  on_command(C_t154_efb_btn3, on_btn, (void *)(intptr_t)3);
  on_command(C_t154_efb_btn4, on_btn, (void *)(intptr_t)4);
  on_command(C_t154_efb_btn5, on_btn, (void *)(intptr_t)5);
  for (const XCmd &x : kX) on_command_name(x.name, on_x, (void *)&x);
  on_command(C_t154_efb_x_fuel_amount, [](Phase ph, void *) { if (ph == BEGIN) ipad_fuel_amount(get(x_fuel_req)); });
}

static void update() {
  double t = run_time();
  if (t - s_tick >= 0.2 || s_tick < 0) {   // X-Plane sim reads (name-resolved) at 5 Hz
    s_tick = t;
    for (int i = 0; i < 7; i++) s_slider[i] = sim("sim/cockpit2/switches/custom_slider_on", i);
    s_cg_z = sim("sim/flightmodel2/misc/cg_offset_z");
  }
  if (get(year_d) == 0) { time_t now = time(nullptr); struct tm *lt = localtime(&now); set(year_d, lt ? lt->tm_year + 1900 : 2026); }
  config();
  land_calc();
  qfe_calc();
  to_calc();
  fuel_calc();
  payload();
  pwr_logic();
  battery_logic(frame_dt());
  misc_logic();
}

T154_SYSTEM(efb_ipad, 540, init, update)

}  // namespace efb
}  // namespace t154
