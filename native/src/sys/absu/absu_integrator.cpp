// Tu-154M native, INST: port of xp154 main_panel/absu/absu_integrator.lua (V / M / H integral terms for absu_controls).
#include "../inst/inst.h"
namespace t154 { namespace absu { namespace integrator {
using namespace ::t154::inst;
static const SimRef ias = XP("sim/cockpit2/gauges/indicators/airspeed_kts_pilot");
static double H_stab, V_stab, M_stab, integ_h, integ_v, integ_m, V_smth, M_smth;
static const double v_lim = 1000, h_lim = 2000, m_lim = 1;
void init() { H_stab = V_stab = M_stab = integ_h = integ_v = integ_m = V_smth = M_smth = 0; }
void update() {
  double ps = G(D_absu_pitch_sub_mode), passed = dt();
  double airspeed = ias() * 1.852, mach = G(D_svs_machno), p_s = G(D_svs_p_s_smoothed);
  double alt = 288 / 0.0065 * (1 - std::pow(p_s / 101325, 0.0065 * 28.96));
  if (p_s < 22250) alt = 11000 + 28.96 * 216.6500 * std::log(22250 / p_s);
  if (ps == 2) {
    V_smth += (airspeed - V_smth) * passed * 1;
    integ_v = clampv(integ_v + (V_smth - V_stab) * passed, -v_lim, v_lim);
    M_stab = mach; M_smth = M_stab; H_stab = alt; integ_m = 0; integ_h = 0;
  } else if (ps == 3) {
    M_smth += (mach - M_smth) * passed * 1;
    integ_m = clampv(integ_m + (M_smth - M_stab) * passed, -m_lim, m_lim);
    V_stab = airspeed; V_smth = V_stab; integ_h = 0; integ_v = 0; H_stab = alt;
  } else if (ps == 4) {
    double P_H = alt - H_stab;
    if (std::fabs(P_H) < 100) integ_h += P_H * passed;
    integ_h = clampv(integ_h, -h_lim, h_lim);
    V_stab = airspeed; V_smth = V_stab; integ_m = 0; integ_v = 0; M_stab = mach; M_smth = M_stab;
  } else {
    V_stab = airspeed; V_smth = V_stab; M_stab = mach; M_smth = M_stab; H_stab = alt; integ_m = 0; integ_v = 0; integ_h = 0;
  }
  P(D_absu_d_H_integral, integ_h); P(D_absu_d_V_integral, integ_v); P(D_absu_d_M_integral, integ_m);
}
}}}
