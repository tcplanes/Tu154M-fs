// Tu-154M native, stream ENV: port of xp154 Custom Module/msrp/msrp_logic.lua (component 2 of msrp) - MSRP-64 flight
// data recorder. Once per second while recording (IAS > 80 km/h or an MLP switch on, and powered) one row is appended
// to black_box/<dd_mm_yy_rrr>.bbox (same tab separated format as xp154: header rows 0..4, data rows "9"; numbers like
// LuaJIT tostring, %.14g). MSFS: the module's work folder (\work\black_box\, created on first use; \work\ if that
// fails). Desktop builds write to ./work/black_box/ only when that folder exists (tests).
#include <cmath>
#include <cstdio>
#include <cstring>
#include "../../core/t154.h"
#include "../anim/env_util.h"
#if defined(__wasm__) || defined(__wasi__)
#include <sys/stat.h>
#endif

namespace t154 { namespace msrp_logic {
using namespace env;

static const char *const HEADER =
    "1\tSim time\tTime stamp\tLatitude\tLongtitude\tTrueCRS\tMSL alt\tPitch\tRoll\tSlip\tYoke pitch\tYoke roll\tYoke yaw\tTrim pitch\tTrim roll\tTrim yaw\tStab pos\tFlaps L\tFlaps R\tSlats\tAileron L\tAileron R\tElevator L\tElevator R\tRudder\tSpoiler OUT L\tSpoiler MID L\tSpoiler INN L\tSpoiler OUT R\tSpoiler MID R\tSpoiler INN R\tBaro alt\tRadio alt\tVertical spd\tAoA\tG-load\tAirspeed\tMach No\tMag CRS\tTKS CRS\tILS CRS\tILS GS\tCRS Flag\tGS Flag\tWind dir\tWind speed\tENG 1 RPM\tENG 2 RPM\tENG 3 RPM\tENG 1 FF\tENG 2 FF\tENG 3 FF\tTotal weight\tTotal CG\tTotal fuel\tOn Ground\tGear Down\tABSU Roll mode\tABSU Pitch mode\tABSU AT mode\tMarker\t\n"
    "2\tsec\tHH:MM:SS\tdeg\tdeg\tdeg\tm\tdeg\tdeg\tdeg\tratio\tratio\tratio\tratio\tratio\tratio\tdeg\tdeg\tdeg\tdeg\tdeg\tdeg\tdeg\tdeg\tdeg\tratio\tratio\tratio\tratio\tratio\tratio\tm\tm\tm/s\tdeg\tg\tkm/h\tM\tdeg\tdeg\tdot\tdot\tbool\tbool\tdeg\tkm/h\t%\t%\t%\tkg/h\tkg/h\tkg/h\tkg\t%MAC\tkg\tbool\tbool\tmode\tmode\tmode\tmode\t\n"
    "3\t0/0\t0/0\t0/0\t0/0\t0/0\t0/0\t-10/20\t-30/30\t-20/20\t-1/1\t-1/1\t-1/1\t-1/1\t-1/1\t-1/1\t0/-5.5\t0/45\t0/45\t0/22\t-20/20\t-20/20\t-20/25\t-20/25\t-25/25\t0/1\t0/1\t0/1\t0/1\t0/1\t0/1\t0/0\t0/900\t-30/30\t-5/12\t-0.5/2.5\t-100/600\t-0.2/0.86\t0/0\t0/0\t-1/1\t-1/1\t0/0\t0/0\t0/0\t0/0\t40/96\t40/96\t40/96\t400/5300\t400/5300\t400/5300\t54000/100000\t18/32\t2500/40000\t0/0\t0/0\t0/0\t0/0\t0/0\t0/0\t\n"
    "4\ttime\ttime\tcoordinates\tcoordinates\tcourse\tMSL\torientation\torientation\torientation\tyoke\tyoke\tyoke\ttrim\ttrim\ttrim\tstab\twing mech\twing mech\twing mech\tcontrols\tcontrols\tcontrols\tcontrols\tcontrols\tspoilers\tspoilers\tspoilers\tspoilers\tspoilers\tspoilers\taltitude\taltitude\tvertical speed\taoa\tG-load\tairspeed\tmach\tcourse\tcourse\tILS\tILS\tILS\tILS\tcourse\twind speed\tengine RPM\tengine RPM\tengine RPM\tfuel flow\tfuel flow\tfuel flow\tmass\tCG\tmass\tevent\tevent\tevent\tevent\tevent\tevent\t\n"
    ;

static char filename[160];
static char panel_numbers[32];
static double save_timer;
static char row[2048];
static int rowlen;

static void ap(const char *s) {
  const int n = (int)strlen(s);
  if (rowlen + n < (int)sizeof row) { memcpy(row + rowlen, s, n); rowlen += n; row[rowlen] = 0; }
}
static void num(double v) {   // LuaJIT tostring(number)
  char b[40];
  snprintf(b, sizeof b, "%.14g", v);
  ap(b);
}
static void numt(double v) { num(v); ap("\t"); }
static double r2(double v) { return std::floor(v * 100) * 0.01; }
static double sym2(double v) {   // floor / ceil toward zero at 0.01 (xp154 pitch, roll, ...)
  if (v > 0) return std::floor(v * 100) * 0.01;
  if (v < 0) return std::ceil(v * 100) * 0.01;
  return v;
}

static const char *dir_candidates[] = {"\\work\\black_box\\", "work/black_box/", "\\work\\"};
static const char *g_dir = nullptr;

static void create_file_name() {
  rowlen = 0;
  num(get(D_switchers_eng_msrp_date_ten)); num(get(D_switchers_eng_msrp_date_one)); ap("_");
  num(get(D_switchers_eng_msrp_month_ten)); num(get(D_switchers_eng_msrp_month_one)); ap("_");
  num(get(D_switchers_eng_msrp_year_ten)); num(get(D_switchers_eng_msrp_year_one)); ap("_");
  num(get(D_switchers_eng_msrp_route_hun)); num(get(D_switchers_eng_msrp_route_ten)); num(get(D_switchers_eng_msrp_route_one));
  snprintf(panel_numbers, sizeof panel_numbers, "%s", row);
  rowlen = 0;
}

static FILE *open_rec(const char *mode) {
  if (!g_dir) {
#if defined(__wasm__) || defined(__wasi__)
    mkdir("\\work\\black_box", 0777);
#endif
    for (const char *d : dir_candidates) {   // first folder where a file can be created
      snprintf(filename, sizeof filename, "%s%s.bbox", d, panel_numbers);
      FILE *f = fopen(filename, "a");
      if (f) { fclose(f); g_dir = d; break; }
#if !(defined(__wasm__) || defined(__wasi__))
      if (d == dir_candidates[1]) return nullptr;   // desktop: only ./work/black_box/
#endif
    }
    if (!g_dir) return nullptr;
  }
  snprintf(filename, sizeof filename, "%s%s.bbox", g_dir, panel_numbers);
  return fopen(filename, mode);
}

static bool create_file() {
  FILE *f = open_rec("r");
  if (f) {   // a non-empty file exists: append
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fclose(f);
    if (n > 0) return true;
  }
  f = open_rec("w");
  if (!f) return false;
  fprintf(f, "0\t%s\n", panel_numbers);
  fputs(HEADER, f);
  fclose(f);
  return true;
}

static bool write_file() {
  rowlen = 0;
  ap("9\t");
  numt(r2(sim("sim/time/total_flight_time_sec")));
  num(sim("sim/cockpit2/clock_timer/zulu_time_hours")); ap(":");
  num(sim("sim/cockpit2/clock_timer/zulu_time_minutes")); ap(":");
  num(sim("sim/cockpit2/clock_timer/zulu_time_seconds")); ap("\t");
  numt(std::floor(sim("sim/flightmodel/position/latitude") * 1000000) * 0.000001);
  numt(std::floor(sim("sim/flightmodel/position/longitude") * 1000000) * 0.000001);
  numt(r2(sim("sim/flightmodel/position/true_psi")));
  numt(r2(sim("sim/flightmodel/position/elevation")));
  numt(sym2(get(D_gyro_mgv_contr_pitch)));
  numt(sym2(get(D_gyro_mgv_contr_roll)));
  numt(sym2(sim("sim/cockpit2/gauges/indicators/sideslip_degrees")));
  numt(sym2(get(D_controlls_yoke_pitch)));
  numt(sym2(get(D_controlls_yoke_roll)));
  numt(sym2(get(D_controlls_pedals)));
  numt(sym2(get(D_trimmers_int_pitch_trim)));
  numt(sym2(get(D_trimmers_int_roll_trim)));
  numt(sym2(get(D_trimmers_int_yaw_trim)));
  numt(r2(get(D_gauges_misc_stab_ind)));
  numt(r2(get(D_gauges_misc_flap_left_ind)));
  numt(r2(get(D_gauges_misc_flap_right_ind)));
  numt(std::floor(sim("sim/flightmodel2/controls/slat1_deploy_ratio") * 100) * 0.22);   // xp154: * 0.22
  numt(sym2(sim("sim/flightmodel/controls/wing3l_ail1def")));
  numt(sym2(sim("sim/flightmodel/controls/wing3r_ail1def")));
  numt(sym2(-sim("sim/flightmodel/controls/hstab1_elv1def")));
  numt(sym2(-sim("sim/flightmodel/controls/hstab2_elv1def")));
  numt(sym2(sim("sim/flightmodel/controls/vstab2_rud1def")));
  numt(std::floor(sim("sim/flightmodel/controls/wing2l_spo1def") * 100 / 20) * 0.01);
  numt(std::floor(sim("sim/flightmodel/controls/wing2l_spo2def") * 100 / 45) * 0.01);
  numt(std::floor(sim("sim/flightmodel2/wing/speedbrake1_deg", 0) * 100 / 50) * 0.01);
  numt(std::floor(sim("sim/flightmodel/controls/wing2r_spo1def") * 100 / 20) * 0.01);
  numt(std::floor(sim("sim/flightmodel/controls/wing2r_spo2def") * 100 / 45) * 0.01);
  numt(std::floor(sim("sim/flightmodel2/wing/speedbrake1_deg", 1) * 100 / 50) * 0.01);
  double baro_alt = sim("sim/flightmodel/position/elevation") +
                    (29.92 - sim("sim/weather/barometer_sealevel_inhg")) * 1000 * 0.3048;
  if (baro_alt > 0) baro_alt = std::floor(baro_alt * 10) * 0.1;
  else if (baro_alt < 0) baro_alt = std::ceil(baro_alt * 10) * 0.1;
  numt(baro_alt);
  numt(std::floor(get(D_misc_rv5_alt_left) * 10) * 0.1);
  numt(std::floor(sim("sim/cockpit2/gauges/indicators/vvi_fpm_pilot") * 0.00508 * 100) * 0.01);
  numt(r2(get(D_gauges_misc_aoa_ind)));
  numt(r2(get(D_gauges_misc_gforce_ind)));
  numt(std::floor(sim("sim/cockpit2/gauges/indicators/airspeed_kts_pilot") * 1.852 * 10) * 0.1);
  numt(std::floor(get(D_svs_machno) * 10000) * 0.0001);
  numt(r2(get(D_tks_course_gmk)));
  numt(r2(get(D_tks_course_gpk)));
  numt(std::floor(get(D_radio_nav1_cs) * 100 * 2.5) * 0.01);
  numt(std::floor(get(D_radio_nav1_gs) * 100 * 2.5) * 0.01);
  numt(get(D_radio_nav1_cs_flag));
  numt(get(D_radio_nav1_gs_flag));
  numt(r2(sim("sim/weather/wind_direction_degt")));
  numt(std::floor(sim("sim/weather/wind_speed_kt") * 1.852 * 100) * 0.01);
  numt(r2(get(D_gauges_engine_rpm_high_1)) * (1 - 2 * bool2int(sim("sim/flightmodel/engine/ENGN_propmode", 0) == 3)));
  numt(r2(get(D_gauges_engine_rpm_high_2)) * (1 - 2 * bool2int(sim("sim/flightmodel/engine/ENGN_propmode", 1) == 3)));
  numt(r2(get(D_gauges_engine_rpm_high_3)) * (1 - 2 * bool2int(sim("sim/flightmodel/engine/ENGN_propmode", 2) == 3)));
  numt(r2(get(D_gauges_eng_fuel_flow_1)));
  numt(r2(get(D_gauges_eng_fuel_flow_2)));
  numt(r2(get(D_gauges_eng_fuel_flow_3)));
  numt(std::floor(sim("sim/flightmodel/weight/m_total")));
  numt(r2(get(D_misc_cg_pos_actual)));
  numt(std::floor(sim("sim/flightmodel/weight/m_fuel_total")));
  numt(bool2int(sim("sim/flightmodel2/gear/tire_vertical_deflection_mtr", 2) > 0.01));
  numt(bool2int(sim("sim/flightmodel2/gear/deploy_ratio", 0) > 0.99 && sim("sim/flightmodel2/gear/deploy_ratio", 1) > 0.99 &&
                sim("sim/flightmodel2/gear/deploy_ratio", 2) > 0.99));
  numt(get(D_absu_roll_main_mode));
  numt(get(D_absu_pitch_main_mode));
  numt(get(D_absu_stu_mode));
  double mark = 0;
  if (sim("sim/cockpit/misc/inner_marker_lit") == 1) mark = 1;
  else if (sim("sim/cockpit/misc/middle_marker_lit") == 1) mark = 2;
  else if (sim("sim/cockpit/misc/outer_marker_lit") == 1) mark = 3;
  numt(mark);
  ap("\n");
  FILE *f = open_rec("a");
  if (!f) return false;
  fputs(row, f);
  fclose(f);
  return true;
}

static void init() {
  save_timer = 0;
  create_file_name();
}

static void update() {
  const double passed = get(D_time_frame_time);
  const double airspeed = sim("sim/cockpit2/gauges/indicators/airspeed_kts_pilot") * 1.852;
  const bool power27_L = get(D_elec_bus27_volt_left) > 13;
  const bool power27_R = get(D_elec_bus27_volt_right) > 13;
  save_timer = save_timer + passed;
  const bool power = (power27_L || power27_R) &&
                     (get(D_switchers_eng_msrp_main_switch) == 1 ||
                      get(D_elec_gen1_work) + get(D_elec_gen2_work) + get(D_elec_gen3_work) > 0);
  if (save_timer > 1) {
    save_timer = 0;
    if ((airspeed > 80 || (get(D_switchers_eng_msrp_mlp_1) == 1 || get(D_switchers_eng_msrp_mlp_2) == 1)) && power) {
      create_file();
      write_file();
      put(D_msrp_msrp_recording, 1);
    } else {
      create_file_name();
      put(D_msrp_msrp_recording, 0);
    }
  }
  if (power) {
    if (power27_R) { put(D_msrp_msrp_27_L_cc, 0); put(D_msrp_msrp_27_R_cc, 5); }
    else if (power27_L) { put(D_msrp_msrp_27_L_cc, 5); put(D_msrp_msrp_27_R_cc, 0); }
  } else {
    put(D_msrp_msrp_27_L_cc, 0);
    put(D_msrp_msrp_27_R_cc, 0);
  }
  put(D_msrp_msrp_power, bool2int(power));
}

}}  // namespace t154::msrp_logic

T154_SYSTEM(msrp_logic, 232, ::t154::msrp_logic::init, ::t154::msrp_logic::update)
