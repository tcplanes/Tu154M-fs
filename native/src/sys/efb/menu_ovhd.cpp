#include <cmath>
#include <cstdio>
#include "efb.h"
#include "menu_ovhd.h"
#include "../../core/core_int.h"

namespace t154 {
namespace efb {

namespace {

enum Kind {
  K_SW,
  K_MOM,
  K_MOMN,
  K_BTN,
  K_CNT,
};

#define SW "tu154b2/custom/switchers/ovhd/"
#define BT "tu154b2/custom/buttons/ovhd/"
#define RT "tu154b2/custom/rotary/ovhd/"
const struct { const char *n; double lo, hi; int k; } OVH[] = {
  {SW "auasp_on", 0, 1, K_SW}, {SW "agr_on", 0, 1, K_SW}, {SW "kln_on", 0, 1, K_SW}, {SW "rv5_1_on", 0, 1, K_SW},
  {SW "rv5_2_on", 0, 1, K_SW}, {SW "vhf_1_on", 0, 1, K_SW}, {SW "vhf_2_on", 0, 1, K_SW}, {SW "vbe_2_on", 0, 1, K_SW},
  {SW "var_left", 0, 1, K_SW}, {SW "uvid_on", 0, 1, K_SW}, {SW "eup_on", 0, 1, K_SW}, {SW "bkk_on", 0, 1, K_SW},
  {SW "sau_stu_on", 0, 1, K_SW}, {SW "pkp_left_on", 0, 1, K_SW}, {SW "pkp_right_on", 0, 1, K_SW}, {SW "mgv_contr", 0, 1, K_SW},
  {SW "tks_on_1", 0, 1, K_SW}, {SW "tks_on_2", 0, 1, K_SW}, {SW "tks_heat", 0, 1, K_SW}, {SW "tks_corr_1", 0, 1, K_SW},
  {SW "tks_corr_2", 0, 1, K_SW}, {SW "curs_pnp_mode_1", 0, 1, K_SW}, {SW "curs_pnp_mode_2", 0, 1, K_SW}, {SW "svs_on", 0, 1, K_SW},
  {SW "svs_heat", 0, 1, K_SW}, {SW "var_right", 0, 1, K_SW}, {SW "tcas_on", 0, 1, K_SW}, {SW "emerg_light_on", 0, 1, K_SW},
  {SW "vbe_1_on", 0, 1, K_SW}, {SW "curs_np_on_1", 0, 1, K_SW}, {SW "curs_np_on_2", 0, 1, K_SW}, {SW "tra_67_on", 0, 1, K_SW},
  {SW "rsbn_on", 0, 1, K_SW}, {SW "rsbn_recon", 0, 1, K_SW}, {SW "stabil_ga_main", 0, 1, K_SW}, {SW "stabil_ga_reserv", 0, 1, K_SW},
  {SW "micron_1_on", 0, 1, K_SW}, {SW "micron_2_on", 0, 1, K_SW}, {SW "spu_on", 0, 1, K_SW}, {SW "sgs_on", 0, 1, K_SW},
  {SW "sd75_1_on", 0, 1, K_SW}, {SW "sd75_2_on", 0, 1, K_SW}, {SW "mars_on", 0, 1, K_SW}, {SW "diss_on", 0, 1, K_SW},
  {SW "diss_mode", 0, 1, K_SW}, {SW "vent_1", 0, 1, K_SW}, {SW "vent_2", 0, 1, K_SW}, {SW "sign_belts", 0, 1, K_SW},
  {SW "sign_nosmoke", 0, 1, K_SW}, {SW "sign_exit", 0, 1, K_SW}, {SW "arm406", 0, 1, K_SW}, {SW "ushdb_mode_1", 0, 1, K_SW},
  {SW "ushdb_mode_2", 0, 1, K_SW}, {SW "egpws_alarm_1", 0, 1, K_SW}, {SW "egpws_alarm_2", 0, 1, K_SW}, {SW "egpws_relief", 0, 1, K_SW},
  {SW "egpws_mode", 0, 1, K_SW},
  {SW "bkk_contr_cap", 0, 1, K_SW}, {SW "bkk_on_cap", 0, 1, K_SW}, {SW "sau_stu_cap", 0, 1, K_SW}, {SW "pkp_left_cap", 0, 1, K_SW},
  {SW "pkp_right_cap", 0, 1, K_SW}, {SW "mgv_contr_cap", 0, 1, K_SW}, {SW "emerg_light_cap", 0, 1, K_SW},
  {SW "egpws_alarm_1_cap", 0, 1, K_SW}, {SW "egpws_alarm_2_cap", 0, 1, K_SW}, {BT "transponder_emerg_cap", 0, 1, K_SW},
  {"tu154b2/custom/switchers/nav_1_mile_km", 0, 1, K_SW}, {"tu154b2/custom/switchers/nav_2_mile_km", 0, 1, K_SW},
  {SW "ark_1_channel", 0, 1, K_SW}, {SW "ark_2_channel", 0, 1, K_SW}, {SW "tks_mode_left", 0, 1, K_SW},
  {SW "tks_mode_right", 0, 1, K_SW},
  {SW "nvu_calc_set", -1, 1, K_SW}, {SW "window_heat_1", -1, 1, K_SW}, {SW "window_heat_2", -1, 1, K_SW},
  {SW "window_heat_3", -1, 1, K_SW},
  {SW "pitot_heat_1", -1, 1, K_MOMN}, {SW "pitot_heat_2", -1, 1, K_MOMN}, {SW "pitot_heat_3", -1, 1, K_MOMN},
  {SW "auasp_contr", -1, 1, K_MOM}, {SW "bkk_contr", -1, 1, K_MOM}, {SW "tks_course_set", -1, 1, K_MOM},
  {SW "tks_mode", 0, 2, K_SW}, {SW "ark_1_mode", 0, 3, K_SW}, {SW "ark_2_mode", 0, 3, K_SW}, {SW "transponder_mode", 0, 6, K_SW},
  {BT "rsbn_ch_ten", 0, 4, K_SW}, {BT "rsbn_ch_one", 0, 9, K_SW},
  {SW "ark_1_hundr_left", 1, 17, K_SW}, {SW "ark_1_tens_left", 1, 10, K_SW}, {SW "ark_1_ones_left", 0, 9, K_SW},
  {SW "ark_1_hundr_right", 1, 17, K_SW}, {SW "ark_1_tens_right", 1, 10, K_SW}, {SW "ark_1_ones_right", 0, 9, K_SW},
  {SW "ark_2_hundr_left", 1, 17, K_SW}, {SW "ark_2_tens_left", 1, 10, K_SW}, {SW "ark_2_ones_left", 0, 9, K_SW},
  {SW "ark_2_hundr_right", 1, 17, K_SW}, {SW "ark_2_tens_right", 1, 10, K_SW}, {SW "ark_2_ones_right", 0, 9, K_SW},
  {RT "tks_lat_set", -90, 90, K_SW},
  {BT "tks_signal_off", 0, 1, K_BTN}, {BT "svs_contr", 0, 1, K_BTN}, {BT "egpws_control", 0, 1, K_BTN},
  {BT "egpws_contr_gs", 0, 1, K_BTN}, {BT "rsbn_control_strobe", 0, 1, K_BTN}, {BT "rsbn_control_azimuth", 0, 1, K_BTN},
  {BT "rsbn_control_distance", 0, 1, K_BTN}, {BT "nav_1_but_1", 0, 1, K_BTN}, {BT "nav_1_but_2", 0, 1, K_BTN},
  {BT "nav_1_but_3", 0, 1, K_BTN}, {BT "nav_2_but_1", 0, 1, K_BTN}, {BT "nav_2_but_2", 0, 1, K_BTN}, {BT "nav_2_but_3", 0, 1, K_BTN},
  {BT "ark_1_ramka", 0, 1, K_BTN}, {BT "ark_2_ramka", 0, 1, K_BTN}, {BT "tks_corrr_button", 0, 1, K_BTN},
  {BT "transponder_but_1", 0, 1, K_BTN}, {BT "transponder_but_2", 0, 1, K_BTN}, {BT "transponder_but_3", 0, 1, K_BTN},
  {BT "transponder_but_4", 0, 1, K_BTN}, {BT "transponder_sign", 0, 1, K_BTN}, {BT "transponder_control", 0, 1, K_BTN},
  {BT "transponder_emerg", 0, 1, K_BTN},
  {RT "nav_1_left", -1e9, 1e9, K_CNT}, {RT "nav_1_right", -1e9, 1e9, K_CNT}, {RT "nav_2_left", -1e9, 1e9, K_CNT},
  {RT "nav_2_right", -1e9, 1e9, K_CNT}, {RT "vhf_1_left", -1e9, 1e9, K_CNT}, {RT "vhf_1_right", -1e9, 1e9, K_CNT},
  {RT "vhf_2_left", -1e9, 1e9, K_CNT}, {RT "vhf_2_right", -1e9, 1e9, K_CNT},
};
#undef SW
#undef BT
#undef RT
enum {
  OVH_N = sizeof(OVH) / sizeof(OVH[0]), OVH_NPUB = 102,
  I_VHF1_ON = 5, I_VHF2_ON = 6, I_NAV1_ON = 29, I_NAV2_ON = 30, I_XPDR_MODE = 86,
};
static_assert(OVH_N == 133, "OVH table size changed: update T154M_P2D_OVHD.js");

const char *const OVH_LAMP[] = {"bkk_ok", "heat_ok_1", "heat_ok_2", "heat_ok_3", "tks_main_fail", "tks_contr_fail"};
enum { OVH_NL = sizeof(OVH_LAMP) / sizeof(OVH_LAMP[0]) };

enum { ST_L, ST_NAV1, ST_NAV2, ST_COM1, ST_COM2, ST_XPDR, ST_FIX, OVH_NW_MAX = 8 };
const char *const ST_FIX_N[ST_FIX] = {"T154M_ST_OVH_L", "T154M_ST_OVH_NAV1", "T154M_ST_OVH_NAV2", "T154M_ST_OVH_COM1",
                                      "T154M_ST_OVH_COM2", "T154M_ST_OVH_XPDR"};

D ovh[OVH_N], lamp[OVH_NL], bus27l, bus27r, bus36p2, bus36r, bus115_1, bus115_3;
SimH h_nav1, h_nav2, h_com1, h_com2, h_xpdr;
double held[OVH_N];
int pw[OVH_NPUB], ps[OVH_NPUB], pb[OVH_NPUB];
int nw = 0;
int st_id[ST_FIX + OVH_NW_MAX];
double st_last[ST_FIX + OVH_NW_MAX], st_v[ST_FIX + OVH_NW_MAX];

double ov_clamp(double v, double a, double b) { return v < a ? a : v > b ? b : v; }
double ov_rnd(double v) { return floor(v + 0.5); }
bool momentary(int i, double v) {
  int k = OVH[i].k;
  return k == K_MOM || k == K_BTN || (k == K_MOMN && v < 0);
}

}

void ovhd_init() {
  char b[64];
  for (int i = 0; i < OVH_N; i++) { ovh[i] = dr(OVH[i].n); held[i] = -1; }
  int w = 0, sh = 0;
  for (int i = 0; i < OVH_NPUB; i++) {
    int bits = 0;
    while ((double)(1 << bits) <= OVH[i].hi - OVH[i].lo) bits++;
    if (sh + bits > 52) { w++; sh = 0; }
    pw[i] = w; ps[i] = sh; pb[i] = bits;
    sh += bits;
  }
  nw = w + 1;
  if (nw > OVH_NW_MAX) nw = OVH_NW_MAX;
  for (int k = 0; k < OVH_NL; k++) { snprintf(b, sizeof b, "tu154b2/custom/lights/small/%s", OVH_LAMP[k]); lamp[k] = dr(b); }
  bus27l = dr("tu154b2/custom/elec/bus27_volt_left"); bus27r = dr("tu154b2/custom/elec/bus27_volt_right");
  bus36p2 = dr("tu154b2/custom/elec/bus36_volt_pts250_2"); bus36r = dr("tu154b2/custom/elec/bus36_volt_right");
  bus115_1 = dr("tu154b2/custom/elec/bus115_1_volt"); bus115_3 = dr("tu154b2/custom/elec/bus115_3_volt");
  h_nav1 = sim_h("sim/cockpit2/radios/actuators/nav1_frequency_hz");
  h_nav2 = sim_h("sim/cockpit2/radios/actuators/nav2_frequency_hz");
  h_com1 = sim_h("sim/cockpit2/radios/actuators/com1_frequency_hz");
  h_com2 = sim_h("sim/cockpit2/radios/actuators/com2_frequency_hz");
  h_xpdr = sim_h("sim/cockpit/radios/transponder_code");
  for (int j = 0; j < ST_FIX; j++) st_id[j] = lvar_id(ST_FIX_N[j]);
  for (int j = 0; j < nw; j++) { snprintf(b, sizeof b, "T154M_ST_OVH_S%d", j); st_id[ST_FIX + j] = lvar_id(b); }
  for (int j = 0; j < ST_FIX + OVH_NW_MAX; j++) st_last[j] = NAN;
}

bool ovhd_cmd(int code, double arg, double arg2) {
  if (code != OVH_CMD_SET && code != OVH_CMD_STEP) return false;
  int i = (int)arg2;
  if (i < 0 || i >= OVH_N || !std::isfinite(arg)) return true;
  double v = code == OVH_CMD_SET ? arg : get(ovh[i]) + arg;
  v = ov_clamp(ov_rnd(v), OVH[i].lo, OVH[i].hi);
  set(ovh[i], v);
  held[i] = momentary(i, v) && v != 0 ? now() + 3 : -1;
  dirty();
  return true;
}

void ovhd_publish() {
  double t = now();
  for (int i = 0; i < OVH_N; i++)
    if (held[i] > 0 && t > held[i]) {
      held[i] = -1;
      double v = get(ovh[i]);
      if (v != 0 && momentary(i, v)) set(ovh[i], 0);
    }
  double lb = 0;
  for (int k = 0; k < OVH_NL; k++) if (get(lamp[k]) > 0.005) lb += (double)(1 << k);
  bool so72 = get(ovh[I_XPDR_MODE]) > 0 && get(bus27l) > 13;
  if (so72) lb += (double)(1 << OVH_NL);
  st_v[ST_L] = lb;
  auto fq = [](SimH h) { return floor(sim(h) * 10 + 0.5) / 10; };
  st_v[ST_NAV1] = get(ovh[I_NAV1_ON]) == 1 && get(bus36p2) > 30 && get(bus115_1) > 100 ? fq(h_nav1) : 0;
  st_v[ST_NAV2] = get(ovh[I_NAV2_ON]) == 1 && get(bus36r) > 30 && get(bus115_3) > 100 ? fq(h_nav2) : 0;
  st_v[ST_COM1] = get(ovh[I_VHF1_ON]) == 1 && get(bus27l) > 13 ? fq(h_com1) : 0;
  st_v[ST_COM2] = get(ovh[I_VHF2_ON]) == 1 && get(bus27r) > 13 ? fq(h_com2) : 0;
  st_v[ST_XPDR] = ov_clamp(ov_rnd(sim(h_xpdr)), 0, 7777);
  for (int j = 0; j < nw; j++) st_v[ST_FIX + j] = 0;
  for (int i = 0; i < OVH_NPUB; i++) {
    double f = ov_clamp(ov_rnd(get(ovh[i]) - OVH[i].lo), 0, (double)((1 << pb[i]) - 1));
    st_v[ST_FIX + pw[i]] += std::ldexp(f, ps[i]);
  }
  for (int j = 0; j < ST_FIX + nw; j++)
    if (!(st_v[j] == st_last[j])) { lvar_set(st_id[j], st_v[j]); st_last[j] = st_v[j]; }
}

}
}
