// Tu-154M native: port of xp154 Custom Module/engines_system/fuel_consumption.lua (engine fuel flow outputs and the
// fuel-flow calibration of the TU-154M-CE reference: extra burn taken from tank 1). Component 7 of engines_system
// (order 157). xp154 runs FM_REFERENCE = true / FF_CAL = true; the older SFC tuning branch is kept behind the flag.
#include "eng_util.h"

namespace t154 { namespace fuel_consumption {
using namespace eu;

static const double M_DCD0 = 0, M_SREF = 201.45;
static const bool FM_REFERENCE = true, FF_CAL = true;
static const Pt M_drag_fade_tbl[] = {{-1, 1}, {0, 1}, {0.05, 0}, {2, 0}};
static const Pt FFC_PART_THR[] = {{-1, 0}, {0.25, 0}, {0.40, 1}, {0.75, 1}, {0.88, 0}, {2, 0}};
static const Pt FFC_PART_ALT[] = {{-1000, 1}, {5000, 1}, {8000, 0}, {30000, 0}};
static const Pt FFC_HI_THR[] = {{-1, 0}, {0.88, 0}, {0.92, 1}, {2, 1}};
static const Pt FFC_HI_ALT[] = {{-1000, 0}, {2000, 0}, {6000, 1}, {30000, 1}};
static double ff_cal_k(double thr, double alt_m) {
  const double k = 1 - 0.09 * interpolate(FFC_PART_THR, thr) * interpolate(FFC_PART_ALT, alt_m);
  return k * (1 + 0.06 * interpolate(FFC_HI_THR, thr) * interpolate(FFC_HI_ALT, alt_m));
}
static const Pt nom_ff_shift_x_tbl[] = {{-300, 0}, {5, 0}, {40, 1200}, {100, 1200}};
static const Pt nom_ff_shift_y_tbl[] = {{-300, 1.04}, {-15, 1.04}, {-5, 1.01}, {5, 1}, {15, 0.97}, {30, 0.86}, {40, 0.84}, {100, 0.84}};
static const Pt isa_corr_alt_fade_tbl[] = {{-300, 0.5}, {0, 0.5}, {4, 1}, {30, 1}};
static const Pt idle_ff_tbl[] = {{-10000, 0.1}, {3, 0.1}, {8, 0.15}, {100, 0.15}};
static const Pt idle_corr_stop[] = {{-1, 69}, {0, 69}, {1.5, 69}, {11, 85}, {100, 85}};
static const Pt idle_ias_tbl[] = {{-100, 0}, {0, 0}, {500, 1}, {5000, 1}};
static const double SFC_hi_base = 0.000019873102, SFC_lo_base = 0.000019731355;

static double filling_prev[3];

static double idle_ff_blend(double alt_baro, double rpm, double stop) {
  const double alt = fmax2(1500, alt_baro) / 1000;
  double corr_ff = -3.20103781965262783160e+02 + 1.07860764257422943047e+03 * alt + 4.83681185827491155749e+00 * rpm -
                   2.14898206701942115160e+02 * std::pow(alt, 2) - 1.63128469219936178547e+01 * alt * rpm +
                   6.80945518505900615480e+00 * std::pow(alt, 3) + 3.63300071705185345650e+00 * std::pow(alt, 2) * rpm +
                   3.28924192801159143151e-01 * std::pow(alt, 4) - 1.94042758759379180278e-01 * std::pow(alt, 3) * rpm;
  if (rpm > stop) corr_ff = 0;
  return corr_ff;
}

static void init() { filling_prev[0] = filling_prev[1] = filling_prev[2] = 0; }

static void update() {
  double rpm[3];
  for (int e = 0; e < 3; e++) rpm[e] = sim("sim/flightmodel/engine/ENGN_N2_", e);
  const double rpm_nom = get(D_tu154b2_engine_nom_KVD);
  const double rpm_max = get(D_tu154b2_engine_max_KVD);
  const double temp_out = sim("sim/weather/temperature_ambient_c");
  const double d_isa = get(D_engines_d_isa_temp);
  const double passed = get(D_time_frame_time);
  const double ias = sim("sim/flightmodel/position/indicated_airspeed") * 1.852;
  double alt_baro = sim("sim/flightmodel2/position/pressure_altitude") / 3.28084;
  const double min_idle = get(D_engines_flight_idle);
  const double filling[3] = {get(D_fuel_line_1_filled), get(D_fuel_line_2_filled), get(D_fuel_line_3_filled)};
  const double corr_stop = interpolate(idle_corr_stop, alt_baro / 1000);
  const double corr_spd = interpolate(idle_ias_tbl, ias);
  double FF[3];
  for (int e = 0; e < 3; e++) FF[e] = sim("sim/cockpit2/engine/indicators/fuel_flow_kg_sec", e) * 3600;
  (void)nom_ff_shift_x_tbl; (void)nom_ff_shift_y_tbl;   // xp154 computes the peak correction and then zeroes it (corr_N = 0)

  double FF_d_isa_corr;
  if (d_isa > 0)
    FF_d_isa_corr = 2.50083192258074888824e-06 * std::pow(d_isa, 3) - 7.63080093350348358065e-05 * std::pow(d_isa, 2) +
                    4.75516247194095274115e-03 * d_isa + 1.00000000000000000000e+00;
  else
    FF_d_isa_corr = 0.006265 * d_isa + 1;
  FF_d_isa_corr = 1 - fmax2(0.8, FF_d_isa_corr);
  static const D kKpp[3] = {D_engine_kpp1, D_engine_kpp2, D_engine_kpp3};
  double FFc[3];
  for (int e = 0; e < 3; e++) {
    double fade = 1;
    if (rpm[e] > rpm_nom) fade = 1 - 1 / (rpm_max - rpm_nom) * (rpm[e] - rpm_nom);
    else if (rpm[e] >= rpm_max) fade = 0;
    const double KPP_corr = 1 + 0.1 * get(kKpp[e]);
    double corr_idle = idle_ff_blend(alt_baro, rpm[e], corr_stop) * corr_spd;
    if (rpm[e] < min_idle - 0.5) corr_idle = 0;
    FFc[e] = FF[e] * (1 - FF_d_isa_corr * fade * interpolate(isa_corr_alt_fade_tbl, alt_baro / 1000)) * (1 - 0) * KPP_corr +
             corr_idle + 1500 * b2i(filling[e] != filling_prev[e]);
  }
  const double ice[3] = {1 + sim("sim/flightmodel/failures/inlet_ice_per_engine", 0) * 0.4,
                         1 + sim("sim/flightmodel/failures/inlet_ice_per_engine", 1) * 0.3,
                         1 + sim("sim/flightmodel/failures/inlet_ice_per_engine", 2) * 0.4};
  if (FFc[0] != FFc[0]) FFc[0] = FF[0];
  if (FFc[1] != FFc[1]) FFc[1] = FF[1];
  if (FFc[2] != FFc[2]) FFc[2] = FF[1];   // xp154: engine 3 falls back to FF_2
  for (int e = 0; e < 3; e++) filling_prev[e] = filling[e];
  for (int e = 0; e < 3; e++) FFc[e] = fmax2(0, fmin2(FFc[e] * ice[e], 6000));
  double delta_FF = (FFc[0] - FF[0] + FFc[1] - FF[1] + FFc[2] - FF[2]) / 3600 * passed;
  const double tank1 = sim("sim/flightmodel/weight/m_fuel", 0);
  if (tank1 - delta_FF < 0) delta_FF = 0;
  if (alt_baro > 12000) alt_baro = 12000;
  const double idle_fuel = interpolate(idle_ff_tbl, alt_baro / 1000);
  const double TO_sfc_corr = 0.001621 * (d_isa + 15) + 0.9725;

  const bool MASTER = get(D_tu154b2_crew_ismaster) != 1;
  if (MASTER && FM_REFERENCE) {
    if (FF_CAL) {
      const double a = sim("sim/flightmodel2/position/pressure_altitude") / 3.28084;
      const double f1 = FF[0] * ff_cal_k(sim("sim/flightmodel/engine/ENGN_thro_use", 0), a);
      const double f2 = FF[1] * ff_cal_k(sim("sim/flightmodel/engine/ENGN_thro_use", 1), a);
      const double f3 = FF[2] * ff_cal_k(sim("sim/flightmodel/engine/ENGN_thro_use", 2), a);
      put(D_engines_FuelFlow_1, f1);
      put(D_engines_FuelFlow_2, f2);
      put(D_engines_FuelFlow_3, f3);
      const double d = (f1 - FF[0] + f2 - FF[1] + f3 - FF[2]) / 3600 * passed;
      if (d == d && d != 0)
        sim_set("sim/flightmodel/weight/m_fuel", fmax2(0, fmin2(3300, sim("sim/flightmodel/weight/m_fuel", 0) - d)), 0);
    } else {
      put(D_engines_FuelFlow_1, FF[0]);
      put(D_engines_FuelFlow_2, FF[1]);
      put(D_engines_FuelFlow_3, FF[2]);
    }
  } else if (MASTER) {
    put(D_engines_FuelFlow_1, FFc[0]);
    put(D_engines_FuelFlow_2, FFc[1]);
    put(D_engines_FuelFlow_3, FFc[2]);
    sim_set("sim/aircraft/overflow/jet_N1_takeoff", rpm_max);
    const double v = sim("sim/flightmodel/position/true_airspeed");
    sim_set("sim/flightmodel/forces/faxil_plug_acf", M_DCD0 * 0.5 * sim("sim/weather/rho") * v * v * M_SREF *
                                                          interpolate(M_drag_fade_tbl, sim("sim/flightmodel/controls/flaprat")));
    sim_set("sim/aircraft/overflow/ff_rat_idle_JET", idle_fuel);
    sim_set("sim/flightmodel/weight/m_fuel", fmax2(0, tank1 - delta_FF), 0);
    sim_set("sim/aircraft/overflow/jet_SFC_locrz", SFC_lo_base);
    sim_set("sim/aircraft/overflow/jet_SFC_hicrz", SFC_hi_base);
    sim_set("sim/aircraft/overflow/jet_SFC_takeoff", 0.000014107 * TO_sfc_corr);
  }
}

}}  // namespace t154::fuel_consumption

T154_SYSTEM(fuel_consumption, 157, ::t154::fuel_consumption::init, ::t154::fuel_consumption::update)
