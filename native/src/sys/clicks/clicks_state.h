#pragma once

namespace t154 {
namespace clicks {

struct TcasState {
  double sqwk_1000, sqwk_0100, sqwk_0010, sqwk_0001;
  double unit_sel, unit_sel_timeout;
  double bus27;
};
TcasState &tcas_state();

struct ItvState {
  double itv_start, itv_sec_loc, itv_corr;
  double min_while_change;
  double itv_1, itv_2, itv_3, itv_4;
};
ItvState &itv_state();

struct VhfState { double vhf1_fast, vhf2_fast; };
VhfState &vhf_state();

struct GndState { double will_change; };
GndState &gnd_state();

struct VbeState { double vbe_press_timer; };
VbeState &vbe_state();

struct KavState {
  bool vs_select;
  double vs_select_timer, test_timer, da_timer, push_wait;
  bool captured, outside_1000, deviation;
  double capture_flash;
  bool std_on;
  double std_saved;
  bool was_powered;
};
KavState &kav_state();

struct AbsuCmdState { bool TOGA_mode, TOGA_button, AP_button; };
AbsuCmdState &absu_cmd_state();

enum MfdPage { MFD_MAP = 0, MFD_PLAN = 1, MFD_FPL = 2 };
struct MfdState {
  bool on;
  double boot;
  bool boot_ack;
  int page;
  bool menu;
  int cur;
  double test_t;
  bool dfmenu, dfedit;
  int dfcur;
  bool apt, vor, ndb, rings, wind, vsd, inset, cons, curves, holds, tr_aural, tr_pred;
  int tfc;
  double terr_brt;
  bool fpl_auto;
  int fpl_top;
  int src;
  bool trp_found, trp_auto_terr;
  int df[8];
  void (*step_plan)(int d);
  void (*plan_reset)();
  bool (*fms_dual)();
};
MfdState &mfd_state();
extern const double MFD_BOOT_END;
extern const int MFD_MENU_N;
extern const int MFD_RANGES_N;

void efb_set_pref_tablet(int t);

struct UnsKey { int unit; int v1; char name[12]; };
int uns_key_queue(const UnsKey **out);
void uns_key_consume(int n);

}
}
