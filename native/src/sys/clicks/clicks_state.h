// Tu-154M native, CLICKS: xp154 module-local state that command handlers change (Lua locals / XTLua globals, not
// datarefs). Owned here until the system stream that ports the module takes it over (then it includes this header and
// reads / updates the same struct, so click and system logic stay one state as in xp154).
#pragma once

namespace t154 {
namespace clicks {

// T154.tcasCAS67.lua locals (transponder code digits, flight id chars, selection cursor)
struct TcasState {
  double sqwk_1000, sqwk_0100, sqwk_0010, sqwk_0001;   // from sim/custom/tcas2000/code at script load
  double unit_sel, unit_sel_timeout;
  double bus27;   // script local, set by the TCAS update (XTLUA sys/xt/t154_tcas.cpp), read by tcas2000/lpush
};
TcasState &tcas_state();

// T154.zmisc.lua ITV clock locals
struct ItvState {
  double itv_start, itv_sec_loc, itv_corr;
  double min_while_change;
  double itv_1, itv_2, itv_3, itv_4;
};
ItvState &itv_state();

// T154.radio.lua VHF fast-tune counters
struct VhfState { double vhf1_fast, vhf2_fast; };
VhfState &vhf_state();

// T154.zzgnd_tech.lua
struct GndState { double will_change; };
GndState &gnd_state();

// T154.vbe_cm.lua
struct VbeState { double vbe_press_timer; };
VbeState &vbe_state();

// kav485.lua locals touched by the KAV commands (the KAV update in sys/kav owns the display / alerter later)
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

// absu_mode.lua locals set by the sim/engines/TOGA_power and sim/autopilot/fdir_toggle overrides
struct AbsuCmdState { bool TOGA_mode, TOGA_button, AP_button; };
AbsuCmdState &absu_cmd_state();

// uns_mfd.lua MFD table (the parts the MFD-640 keys change)
enum MfdPage { MFD_MAP = 0, MFD_PLAN = 1, MFD_FPL = 2 };
struct MfdState {
  bool on;
  double boot;            // s since power-up; keys act after BOOT_END
  bool boot_ack;
  int page;
  bool menu;
  int cur;
  double test_t;
  bool dfmenu, dfedit;
  int dfcur;
  bool apt, vor, ndb, rings, wind, vsd, inset, cons, curves, holds, tr_aural, tr_pred;
  int tfc;                // 0 NORM, 1 ABOVE, 2 BELOW
  double terr_brt;        // nil in xp154 -> 1
  bool fpl_auto;
  int fpl_top;
  int src;                // MFD source FMS 1 / 2 (Tu-154M)
  bool trp_found, trp_auto_terr;
  int df[8];              // DATA FIELDS slots: index into DF_ORDER (24 ids); SETTINGS.mfd_df
  // hooks into the FMS / MFD system stream (null = not available yet): flight plan stepping (PLAN page centre)
  void (*step_plan)(int d);
  void (*plan_reset)();   // MFD.plan_k = nil
  bool (*fms_dual)();     // null: Tu-154M FMS2 fitted -> true
};
MfdState &mfd_state();
extern const double MFD_BOOT_END;   // 10.5 * 1.8
extern const int MFD_MENU_N;        // 16 menu rows
extern const int MFD_RANGES_N;      // 7

// efb_win.lua PREF.tablet (tablet used last, for the mount click spot): 1 laptop (default), 0 iPad; set by the EFB stream
void efb_set_pref_tablet(int t);

// UNS-1 key presses for the FMS (uns1.lua key_press -> fms_press(unit, name)): queue read by the UNS stream
struct UnsKey { int unit; int v1; char name[12]; };   // v1: uns_fms/uns_core.lua (tu154/uns/key/*), else uns1.lua
int uns_key_queue(const UnsKey **out);   // pending keys (oldest first)
void uns_key_consume(int n);             // remove the first n

}  // namespace clicks
}  // namespace t154
