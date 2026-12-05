// Tu-154M native: port of xp154 Custom Module/flap_aero.lua (main.lua order 30).
// High-lift aerodynamics fed back into the X-Plane flight model: flap 1 / flap 2 Cl / Cd / Cm from flap + slat
// position, ground effect, touchdown relief (GND_REL), RC6 per-detent calibration (tu154b2/custom/tune/*), gear drag
// correction (faxil_plug_acf) and the engine moment plug (M_plug_acf, eng_k = 0 by default).
// MSFS: these outputs are X-Plane flight-model inputs (acf_flap*_c?, *_plug_acf) with no SimVar / K: equivalent; they
// are written through sim_set (local rows) so the values exist for readers and tests. The MSFS flight model takes its
// high-lift data from flight_model.cfg (requests_CORE_AIRFRAME.md AF-6). Tug plugin: none (bp/connected = 0).
#include "../../core/t154.h"
#include "../controls/af_util.h"

namespace t154 { namespace flap_aero {
using namespace af;

static const Pt engine_lift_tbl[] = {{-300, 1}, {300, 1}, {420, 0}, {1000, 0}};
static const Pt engine_lift_tbl2[] = {{0, 0}, {5500, 1}, {100000, 1}};
static const double SLAT_DEG_SCALE = 22;

// tu154b2/custom/tune/* (xp154 creates them in a loop with these defaults)
enum { cl_k15, cl_k28, cl_k45, cd_k15, cd_k28, cd_k45, cm_add15, cm_add28, cm_add45, eng_k, gear_dcd, gear_sign,
       gnd_half, gnd_fade_m, gnd_td_s, hia_k15, hia_k28, hia_k45, hia_a0, hia_a1, TN };
static const struct { const char *name; double def; } kTune[TN] = {
    {"cl_k15", 0.9},   {"cl_k28", 0.88},    {"cl_k45", 0.77},  {"cd_k15", 0.8},   {"cd_k28", 0.78},
    {"cd_k45", 0.65},  {"cm_add15", 0.05},  {"cm_add28", 0.125}, {"cm_add45", 0.18}, {"eng_k", 0.0},
    {"gear_dcd", -0.012}, {"gear_sign", 1.0}, {"gnd_half", 1.0}, {"gnd_fade_m", 3.0}, {"gnd_td_s", 1.5},
    {"hia_k15", 0.0},  {"hia_k28", 0.0},    {"hia_k45", 0.42}, {"hia_a0", 11.0},  {"hia_a1", 17.0}};
static D tune[TN];
static double T(int i) { return get(tune[i]); }

static struct { double v; bool armed; } GND_REL;
static bool PLUG_ON;

static void init() {
  char n[96];
  for (int i = 0; i < TN; i++) {
    snprintf(n, sizeof n, "tu154b2/custom/tune/%s", kTune[i].name);
    tune[i] = (D)dyn(n, 'f');
    set(tune[i], kTune[i].def);
  }
  GND_REL.v = 1;
  GND_REL.armed = true;
  PLUG_ON = true;
}

static double by_flap(double f, double a, double b, double c) {
  if (f <= 15) return a;
  if (f <= 28) return a + (b - a) * (f - 15) / 13;
  if (f >= 45) return c;
  return b + (c - b) * (f - 28) / 17;
}

static void update() {
  const double t_L = sim("sim/cockpit2/engine/indicators/thrust_n", 0);
  const double t_R = sim("sim/cockpit2/engine/indicators/thrust_n", 2);
  const double tas = sim("sim/flightmodel/position/true_airspeed") * 3.6;
  const double q = sim("sim/weather/rho") / 2 * std::pow(tas / 3.6, 2);

  const double flap_inn = sim("sim/flightmodel/controls/wing1l_fla1def");
  const double f_inn = maxd(flap_inn, 15);
  const double f_out = maxd(sim("sim/flightmodel/controls/wing2l_fla2def"), 15);
  const double slat = sim("sim/flightmodel2/controls/slat1_deploy_ratio") * SLAT_DEG_SCALE;
  const bool main_on_ground = (sim("sim/flightmodel2/gear/on_ground", 1) + sim("sim/flightmodel2/gear/on_ground", 2)) > 0.5;

  const double slat_cl_add = slat * 0.0016;
  const double slat_cm_add = slat * 0.0024;
  const double slat_cd_add = slat * 0.0007;

  double GE_val = sim("sim/flightmodel/parts/CL_grndeffect", 8);
  if (GE_val < 1.0) GE_val = 1.0;
  if (GE_val > 1.12) GE_val = 1.12;

  double flap1_cm = (-1.15e-04 * std::pow(f_inn, 2) + 2.20e-04 * f_inn - 0.38) + slat_cm_add;
  double flap2_cm = (-2.30e-04 * std::pow(f_out, 2) + 3.10e-04 * f_out - 0.28) + (slat_cm_add * 0.5);
  double cm_corr = (0.43 * std::pow(GE_val, 2) - 0.12 * GE_val - 0.26) / (GE_val - 0.93);

  const double fade = T(gnd_fade_m);
  double rel;
  if (fade > 0.01) {
    const double h_rel = 1 - maxd(0, mind(1, (sim("sim/flightmodel/position/y_agl") - 0.3) / fade));
    if (main_on_ground) {
      GND_REL.armed = true;
      GND_REL.v = mind(1, GND_REL.v + sim("sim/operation/misc/frame_rate_period") / maxd(0.05, T(gnd_td_s)));
    } else if (GND_REL.armed) {
      GND_REL.v = mind(GND_REL.v, h_rel);
      if (h_rel <= 0) GND_REL.armed = false;
    } else {
      GND_REL.v = 0;
    }
    rel = GND_REL.v;
  } else {
    rel = main_on_ground ? 1 : 0;
  }
  cm_corr = cm_corr * (1 - 0.5 * T(gnd_half) * rel);
  flap1_cm = flap1_cm * cm_corr;
  flap2_cm = flap2_cm * cm_corr;

  const double flap1_cd = (2.80e-05 * std::pow(f_inn, 2) + 3.75e-03 * f_inn + 0.058) + slat_cd_add;
  const double flap2_cd = (3.15e-05 * std::pow(f_out, 2) + 3.95e-03 * f_out + 0.063) + slat_cd_add;
  const double cd_corr = 0.00115 * std::pow(GE_val, 33.0) + 0.99;
  double final_cd1 = flap1_cd * cd_corr * 0.93;
  double final_cd2 = flap2_cd * cd_corr * 0.93;

  double flap1_cl = (6.00e-04 * std::pow(f_inn, 2) - 1.30e-02 * f_inn + 1.08) + slat_cl_add;
  double flap2_cl = (7.85e-04 * std::pow(f_out, 2) - 1.20e-02 * f_out + 1.18) + slat_cl_add;

  const double spd_f = interpolate(engine_lift_tbl, tas);
  const double lift_tot = (sim("sim/flightmodel2/wing/elements/element_cl_total", 2) +
                           sim("sim/flightmodel2/wing/elements/element_cl_total", 12)) / 2 * q;
  const double lft_f = interpolate(engine_lift_tbl2, lift_tot);
  const double eng_m = 80000 * 0.05 * 9.81 * 2.6 * (1.45 * (t_L + t_R) / 100000) * spd_f * lft_f * T(eng_k);

  const double fr = flap_inn;
  double k_cl = by_flap(fr, T(cl_k15), T(cl_k28), T(cl_k45));
  const double k_cd = by_flap(fr, T(cd_k15), T(cd_k28), T(cd_k45));
  const double cm_a = by_flap(fr, T(cm_add15), T(cm_add28), T(cm_add45));
  const double hk = by_flap(fr, T(hia_k15), T(hia_k28), T(hia_k45));
  if (hk > 0) {
    const double a0 = T(hia_a0), a1 = T(hia_a1);
    k_cl = k_cl * (1 - hk * maxd(0, mind(1, (sim("sim/flightmodel/position/alpha") - a0) / maxd(0.5, a1 - a0))));
  }
  flap1_cl *= k_cl; flap2_cl *= k_cl;
  final_cd1 *= k_cd; final_cd2 *= k_cd;
  flap1_cm += cm_a; flap2_cm += cm_a;

  const double gdr = (sim("sim/flightmodel2/gear/deploy_ratio", 0) + sim("sim/flightmodel2/gear/deploy_ratio", 1) +
                      sim("sim/flightmodel2/gear/deploy_ratio", 2)) / 3;
  const bool tug = false;   // bp/connected
  if (!tug && (tas > 20 || !main_on_ground)) {
    sim_set("sim/flightmodel/forces/faxil_plug_acf", T(gear_sign) * T(gear_dcd) * q * 201.0 * gdr);
    sim_set("sim/flightmodel/forces/M_plug_acf", tas > 60 ? eng_m : 0);
    PLUG_ON = true;
  } else if (PLUG_ON) {
    PLUG_ON = false;
    if (!tug) { sim_set("sim/flightmodel/forces/faxil_plug_acf", 0); sim_set("sim/flightmodel/forces/M_plug_acf", 0); }
  }

  sim_set("sim/aircraft/controls/acf_flap_cl", flap1_cl);
  sim_set("sim/aircraft/controls/acf_flap2_cl", flap2_cl);
  sim_set("sim/aircraft/controls/acf_flap_cd", final_cd1);
  sim_set("sim/aircraft/controls/acf_flap2_cd", final_cd2);
  sim_set("sim/aircraft/controls/acf_flap_cm", flap1_cm);
  sim_set("sim/aircraft/controls/acf_flap2_cm", flap2_cm);
}

}}  // namespace t154::flap_aero

T154_SYSTEM(flap_aero, 30, ::t154::flap_aero::init, ::t154::flap_aero::update)
