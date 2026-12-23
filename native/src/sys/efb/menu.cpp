#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include "efb.h"
#include "../../core/core_int.h"
#include "../../gfx/gfx_swr.h"
#include "menu_ovhd.h"
#include "checklist.h"
#if defined(_MSFS_WASM)
#include <MSFS/MSFS_CommBus.h>
#endif

namespace t154 {
namespace avx { int groza_warmup(double *remain); namespace kln { void panel_cmd(int c); } namespace uns { void dl_set_logon_panel(const char *code); } }
namespace efb {

enum Cmd {
  M_PAX = 1, M_CARGO = 2, M_KITCHEN = 3, M_CABIN = 4, M_PRESET = 5, M_FUEL = 6, M_TANK = 7, M_LOAD_NOW = 8, M_LOAD_SLOW = 9,
  M_STARTUP = 20, M_STARTUP_CANCEL = 21, M_STARTUP_DEFAULT = 22, M_DOOR = 23, M_GPU = 24, M_CHOCKS = 25, M_STAIRS = 26,
  M_GND_PRESET = 27, M_SERVICE = 28, M_DEICE_TYPE = 29, M_DEICE_START = 30,
  M_LOOK = 40, M_AVATARS = 41, M_EFB_SHOWN = 42, M_TABLET = 43, M_FLTNO = 44, M_CABIN_LIGHT = 45, M_LOADSCREEN = 46,
  M_AVIONICS = 47, M_SYNC_BARO = 48, M_SYNC_LIGHTS = 49, M_NOSEWHEEL = 50, M_THRO_SPREAD = 51, M_REALISM = 52, M_GND_VEH = 53,
  M_AUTOLADDER = 54, M_ANTENNA = 55, M_YOKES = 56, M_TAWS_WARN = 57,
  M_NVU_OVHD = 59,
  M_CLIP = 58,
  M_GROZA_TYPE = 70, M_XPDR_TYPE = 71, M_EXPERIMENTAL = 72,
  M_VBE_TYPE = 65, M_VSI_TYPE = 66,
  M_ACFT_VOL = 60, M_CREW_VO = 61, M_EFB_VOL = 62, M_CALLOUT_VOL = 63, M_VOICE_LANG = 64,
  M_EFB_LANG = 80, M_FAIL_LEVEL = 81, M_SAVE_CFG = 82,
  M_P2D = 90,
  M_P2D_OVHD = 91, M_P2D_OVHD_STEP = 92,
  M_P2D_CDU = 94,
  M_P2D_MFD = 95,
  M_P2D_KLN = 96,
  M_CHK = 97,
};

#define ABSU_SW "tu154b2/custom/switchers/console/absu_"
#define ABSU_BT "tu154b2/custom/buttons/console/absu_"
static const struct { const char *n; double lo, hi; } P2D[] = {
  {ABSU_SW "nav_on", 0, 1}, {ABSU_SW "landing_on", 0, 1}, {ABSU_SW "needles_on", 0, 1}, {ABSU_SW "roll_ch_on", 0, 1},
  {ABSU_SW "pitch_ch_on", 0, 1}, {ABSU_SW "smooth_on", 0, 1}, {ABSU_SW "smooth_on_cap", 0, 1}, {ABSU_SW "speed_prepare", 0, 1},
  {ABSU_SW "speed_prepare_cap", 0, 1},
  {ABSU_SW "speed_us_right_left", 0, 1}, {ABSU_SW "speed_off", -1, 1}, {ABSU_SW "speed_off_cap", 0, 1}, {ABSU_SW "zpu_sel", 0, 1},
  {ABSU_SW "speed_mode", 0, 4}, {ABSU_BT "throt_off_1", 0, 1}, {ABSU_BT "throt_off_2", 0, 1}, {ABSU_BT "throt_off_3", 0, 1},
  {ABSU_BT "arrest_cap", 0, 1},
  {ABSU_SW "turn_handle", -50, 50},
  {ABSU_BT "zk", 0, 1}, {ABSU_BT "reset", 0, 1}, {ABSU_BT "nvu", 0, 1}, {ABSU_BT "az1", 0, 1}, {ABSU_BT "az2", 0, 1},
  {ABSU_BT "app", 0, 1}, {ABSU_BT "gs", 0, 1}, {ABSU_BT "stab_m", 0, 1}, {ABSU_BT "stab_v", 0, 1}, {ABSU_BT "stab_h", 0, 1},
  {ABSU_BT "stab", 0, 1}, {ABSU_BT "stab_speed", 0, 1}, {ABSU_BT "speed_test_1", 0, 1}, {ABSU_BT "speed_test_2", 0, 1},
  {ABSU_BT "arrest", 0, 1}, {ABSU_SW "speed_change", -1, 1}, {ABSU_SW "pitch_wheel_dir", -1, 1},
  {"tu154b2/custom/absu/toga_comm", 0, 1},
};
#undef ABSU_SW
#undef ABSU_BT
enum { P2D_N = sizeof(P2D) / sizeof(P2D[0]), P2D_NSW = 18, P2D_TURN = 18 };
static D p2d[P2D_N];
static const char *const P2D_LAMP[] = {
  "lights/button/absu_zk", "lights/button/absu_reset", "lights/button/absu_nvu", "lights/button/absu_az1", "lights/button/absu_az2",
  "lights/button/absu_app", "lights/button/absu_gz", "lights/button/absu_stab_m", "lights/button/absu_stab_v",
  "lights/button/absu_stab_h", "lights/button/absu_stab", "lights/button/absu_stab_spd", "lights/button/absu_thro1",
  "lights/button/absu_thro2", "lights/button/absu_thro3", "lights/small/stu_roll", "lights/small/stu_pitch", "lights/small/stu_toga",
  "lights/small/at_1", "lights/small/at_2"};
enum { P2D_NL = sizeof(P2D_LAMP) / sizeof(P2D_LAMP[0]) };
static constexpr double P2D_LIT = 0.005;
static D p2d_lamp[P2D_NL], p2d_roll_mode, p2d_pitch_mode;
static double p2d_held_t = -1;

static int l_cmd, l_arg, l_arg2, l_ack;
static SimH door[7];
static D z[5], c1, c2, kitch, cabin, tk[6], slow_btn, smooth, pax_req, cargo_req, fuel_req, nofuel, tow, cax[4],
    gpu, chocks, lad1, lad2, svc[4], look, look_busy, shown, ipad, cab_l[3], vol, crew_vo,
    taws_off, show_gns, uns3d, sync_baro, sync_lights, pedals, spread, real[6], gveh, hide_ladder, hide_ant,
    di_type, di_start, di_time, di_hold, di_was;
static SimH h_gs, h_ongnd;
static SimH h_mfuel[6];
static int slow_release = 0;
static const char *const CAB_CMD[3] = {"t154/cabin_light_main", "t154/cabin_light_side", "t154/cabin_light_stndby"};
static const char *const REAL_DR[6] = {"sim/custom/t154cfg/ear_effect", "sim/custom/t154cfg/slow_vario", "sim/custom/t154cfg/brake_heat",
                                       "sim/custom/t154cfg/ppd_icing", "sim/custom/t154cfg/door_icing", "sim/custom/t154cfg/apu_heat_start"};
static const char *const REAL_CMD[6] = {"t154cfg/ear_effect", "t154cfg/slow_vario", "t154cfg/brake_heat", "t154cfg/ppd_icing",
                                        "t154cfg/door_icing", "t154cfg/apu_start_heat"};

struct Cyc { D id; const char *cmd; int target, left; double t; bool on; };
static Cyc CYC[4];
static int rnd(double v) { return (int)floor(v + 0.5); }
static void cycle_to(D id, const char *cmd, int target, int n) {
  Cyc *slot = nullptr;
  for (auto &c : CYC) if (c.on && c.id == id) slot = &c;
  if (rnd(get(id)) == target) { if (slot) slot->on = false; return; }
  if (!slot) for (auto &c : CYC) if (!c.on) { slot = &c; break; }
  if (!slot) return;
  *slot = {id, cmd, target, n + 1, 0, true};
}
static void cmd_once(const char *n);
static void cycle_update() {
  double t = now();
  for (auto &c : CYC) {
    if (!c.on) continue;
    if (rnd(get(c.id)) == c.target || c.left <= 0) c.on = false;
    else if (t >= c.t) { cmd_once(c.cmd); c.left--; c.t = t + 0.3; }
  }
}
static bool deice_can() {
  return get(chocks) < 0.5 && sim(h_gs) < 0.5 && sim(h_ongnd) == 1;
}

static int AVATARS = 1;
static double save_t = -1;
static void load_menu_prefs() {
  FILE *f = open_work("t154m_menu.txt", "r");
  if (!f) return;
  char k[64]; double v;
  while (fscanf(f, "%63[^=]=%lf\n", k, &v) == 2) if (!strcmp(k, "avatars")) AVATARS = v != 0;
  fclose(f);
}
static void save_menu_prefs() {
  FILE *f = open_work("t154m_menu.txt", "w");
  if (!f) return;
  fprintf(f, "avatars=%d\n", AVATARS);
  fclose(f);
}

static double pack_fltno() {
  char s[8]; flight_number(s);
  double v = 0;
  for (int k = 0; k < 4; k++) {
    char c = s[k] ? s[k] : 0;
    int d = c >= '0' && c <= '9' ? 1 + c - '0' : c >= 'A' && c <= 'Z' ? 11 + c - 'A' : 0;
    v = v * 37 + d;
    if (!s[k]) { for (int j = k + 1; j < 4; j++) v *= 37; break; }
  }
  return v;
}
static char CLIP[40], CLIP_IN[40];
const char *panel_clipboard() { return CLIP; }
static void clip_chunk(double a, int ib) {
  int idx = ib & 15; bool last = (ib & 16) != 0, logon = (ib & 32) != 0;
  if (idx == 0) CLIP_IN[0] = 0;
  size_t n = strlen(CLIP_IN);
  if (n != (size_t)idx * 4) { CLIP_IN[0] = 0; t154::log("menu: text chunk %d lost, transfer dropped", idx); return; }
  long v = (long)a; char c4[5]; int m = 0;
  for (int k = 3; k >= 0; k--) {
    int d = (int)((v >> (6 * k)) & 63);
    if (!d) break;
    c4[m++] = d <= 10 ? (char)(48 + d - 1) : d <= 36 ? (char)(65 + d - 11) : d <= 62 ? (char)(97 + d - 37) : (char)95;
  }
  c4[m] = 0;
  if (n + m < sizeof CLIP_IN) { memcpy(CLIP_IN + n, c4, m + 1); }
  if (!last) return;
  if (logon) { avx::uns::dl_set_logon_panel(CLIP_IN); t154::log("menu: Hoppie logon code set (%d chars)", (int)strlen(CLIP_IN)); }
  else { memcpy(CLIP, CLIP_IN, sizeof CLIP); t154::log("menu: clipboard set (%d chars)", (int)strlen(CLIP)); }
  CLIP_IN[0] = 0;
}
static void unpack_fltno(double v, char out[8]) {
  long long n = (long long)v;
  int d[4];
  for (int k = 3; k >= 0; k--) { d[k] = (int)(n % 37); n /= 37; }
  int j = 0;
  for (int k = 0; k < 4; k++) if (d[k] > 0) out[j++] = d[k] <= 10 ? (char)('0' + d[k] - 1) : (char)('A' + d[k] - 11);
  out[j] = 0;
}

void door_slider_set(int i, double v) {
  if (i < 0 || i > 15) return;
  v = v != 0 ? 1 : 0;
  char c[112]; snprintf(c, sizeof c, "%d (>L:T154W_sim_cockpit2_switches_custom_slider_on_%d, number)", (int)v, i);
  plat::calc(c);
  sim_set("sim/cockpit2/switches/custom_slider_on", v, i);
}
void ground_preset(int k) {
  switch (k) {
    case 0:
      for (D d : {chocks, gpu, lad1}) set(d, 1);
      door_slider_set(4, 1);
      toast(L(TX_app_ground), L(TX_gs_p_arrive_done), GL_check); break;
    case 1:
      for (D d : {chocks, gpu, lad1, svc[1], svc[0]}) set(d, 1);
      for (int k : {4, 2, 3, 6}) door_slider_set(k, 1);
      toast(L(TX_app_ground), L(TX_gs_p_turn_done), GL_check); break;
    case 2:
      run_command_name("t154_efb/x/gnd_remove_all", BEGIN); run_command_name("t154_efb/x/gnd_remove_all", END);
      toast(L(TX_app_ground), L(TX_gs_p_depart_done), GL_check); break;
    default:
      for (int k = 0; k < 7; k++) door_slider_set(k, 0);
      for (D d : {svc[1], svc[0], lad1, lad2}) set(d, 0);
      for (D d : {chocks, svc[2], svc[3], gpu}) set(d, 1);
      toast(L(TX_app_ground), L(TX_gs_p_night_done), GL_moon); break;
  }
}

static void cmd_once(const char *n) { run_command_name(n, BEGIN); run_command_name(n, END); }

static const char *const CDU_KEYS[] = {
  "key_0", "key_1", "key_2", "key_3", "key_4", "key_5", "key_6", "key_7", "key_8", "key_9",
  "key_A", "key_B", "key_C", "key_D", "key_E", "key_F", "key_G", "key_H", "key_I", "key_J", "key_K", "key_L", "key_M",
  "key_N", "key_O", "key_P", "key_Q", "key_R", "key_S", "key_T", "key_U", "key_V", "key_W", "key_X", "key_Y", "key_Z",
  "lsk_l1", "lsk_l2", "lsk_l3", "lsk_l4", "lsk_l5", "lsk_r1", "lsk_r2", "lsk_r3", "lsk_r4", "lsk_r5",
  "data", "nav", "vnav", "dto", "list", "prev", "fuel", "fpl", "perf", "tune", "menu", "next",
  "back", "msg", "pwr_dim", "plus_minus", "enter", "slash", "dot", "minus",
};
static const char *const MFD_KEYS[] = {"left_1", "left_2", "left_3", "left_4", "wx", "terr", "traf", "nav", "arc_360", "ext",
                                       "menu", "sel", "up", "down", "test", "dim", "bright"};
static void p2d_key(const char *pfx, const char *const *tbl, int n, int i) {
  if (i < 0 || i >= n) return;
  char b[64];
  snprintf(b, sizeof b, "%s%s", pfx, tbl[i]);
  cmd_once(b);
}
static double clampd(double v, double a, double b) { return v < a ? a : v > b ? b : v; }
static void run(int c, double a, double b) {
  int ib = (int)b;
  switch (c) {
    case M_PAX: if (ib >= 0 && ib < 5) set(z[ib], clampd(floor(a), 0, kZoneSeats[ib])); break;
    case M_CARGO: if (ib == 0) set(c1, clampd(floor(a), 0, 12900)); else if (ib == 1) set(c2, clampd(floor(a), 0, 10400)); break;
    case M_KITCHEN: set(kitch, clampd(floor(a), 0, 2000)); break;
    case M_CABIN: set(cabin, clampd(floor(a), 0, 8)); break;
    case M_PRESET: lb_preset((int)a); break;
    case M_FUEL: fuel_request(clampd(a, 3000, 39750)); break;
    case M_TANK: {
      static const double MAXT[6] = {3300, 6595, 9500, 9500, 5405, 5405};
      if (ib >= 0 && ib < 6) set(tk[ib], clampd(floor(a), 0, MAXT[ib]));
      break;
    }
    case M_LOAD_NOW: lb_load_now(); toast(L(TX_app_load), L(TX_ld_fast_done), GL_check); break;
    case M_LOAD_SLOW: set(slow_btn, 1); slow_release = 2; break;
    case M_STARTUP: if (startup_can_apply()) startup_apply((int)a); break;
    case M_STARTUP_CANCEL: startup_cancel(); break;
    case M_STARTUP_DEFAULT: startup_set_default((int)a); break;
    case M_DOOR:
      if (ib >= 0 && ib < 7) {
        door_slider_set(ib, a != 0);
        if (ib < 2 && a != 0) set(ib ? D_simc_anim_cockpit_window_right_slide : D_simc_anim_cockpit_window_left_slide, 1);
      }
      break;
    case M_GPU: gpu_connect(a != 0); break;
    case M_CHOCKS: set(chocks, a != 0); break;
    case M_STAIRS: set(ib == 2 ? lad2 : lad1, a != 0); break;
    case M_GND_PRESET: ground_preset((int)a); break;
    case M_SERVICE: if (ib >= 0 && ib < 4) set(svc[ib], a != 0); break;
    case M_LOOK: break;
    case M_AVATARS: AVATARS = a != 0; save_t = now() + 2; break;
    case M_EFB_SHOWN: set(shown, a != 0); break;
    case M_TABLET: set(ipad, a != 0); break;
    case M_FLTNO: { char s[8]; unpack_fltno(a, s); set_flight_number(s); break; }
    case M_CLIP: clip_chunk(a, ib); break;
    case M_CABIN_LIGHT: if (ib >= 0 && ib < 3 && (get(cab_l[ib]) != 0) != (a != 0)) cmd_once(CAB_CMD[ib]); break;
    case M_LOADSCREEN: set_loadscreen(a != 0); break;
    case M_ACFT_VOL: set(vol, floor(clampd(a, 0, 1) * 20 + 0.5) * 50); break;
    case M_CREW_VO: set(crew_vo, a != 0); break;
    case M_EFB_VOL: set_volume(clampd(a, 0, 1)); break;
    case M_CALLOUT_VOL: set_callout_vol(clampd(a, 0, 2)); break;
    case M_VOICE_LANG: set_voice_lang((int)clampd(a, 0, 3)); break;
    case M_EFB_LANG: set_lang((int)clampd(a, 0, 2)); break;
    case M_FAIL_LEVEL: fail_set_level((int)clampd(a, 0, 3)); break;
    case M_SAVE_CFG: cmd_once("t154cfg/savecfg"); break;
    case M_DEICE_TYPE: if (get(di_start) <= 0) set(di_type, clampd(floor(a), 0, 4)); break;
    case M_DEICE_START: if (deice_can() && get(di_start) <= 0) set(di_start, 1); break;
    case M_TAWS_WARN: set(taws_off, a != 0 ? 0 : 1); break;
    case M_NVU_OVHD: set_nvu_ovhd_shown(a != 0); break;
    case M_VBE_TYPE: set_vbe_type((int)clampd(floor(a + 0.5), 0, 3)); break;
    case M_VSI_TYPE: set_vsi_type((int)clampd(floor(a + 0.5), 0, 2)); break;
    case M_GROZA_TYPE: set_groza_type((int)clampd(floor(a + 0.5), 0, 3)); break;
    case M_XPDR_TYPE: break;
    case M_EXPERIMENTAL: efb::set_experimental(a != 0); break;
    case M_AVIONICS: efb::set_panel_layout(a == 0 ? 1 : a == 5 ? 2 : 0); break;
    case M_SYNC_BARO: cycle_to(sync_baro, "t154cfg/changesyncbaro", (int)clampd(a, 0, 2), 3); break;
    case M_SYNC_LIGHTS: cycle_to(sync_lights, "t154cfg/changesynclights", (int)clampd(a, 0, 2), 3); break;
    case M_NOSEWHEEL: set(pedals, a != 0); break;
    case M_THRO_SPREAD: set(spread, floor(clampd(a, 0, 1) * 10 + 0.5) / 10); break;
    case M_REALISM: if (ib >= 0 && ib < 6 && (get(real[ib]) != 0) != (a != 0)) cmd_once(REAL_CMD[ib]); break;
    case M_GND_VEH: cycle_to(gveh, "t154cfg/changetech", (int)clampd(a, 0, 2), 3); break;
    case M_AUTOLADDER: if ((get(hide_ladder) == 0) != (a != 0)) cmd_once("t154cfg/changeautoladder"); break;
    case M_YOKES: sim_set("sim/cockpit2/switches/custom_slider_on", a != 0 ? 0 : 1, 8); break;
    case M_ANTENNA: if ((get(hide_ant) == 0) != (a != 0)) cmd_once("t154cfg/changeantenna"); break;
    case M_P2D_CDU:
      p2d_key(rnd(a) == 2 ? "tu154b2/custom/uns2/" : "tu154b2/custom/uns/", CDU_KEYS, (int)(sizeof CDU_KEYS / sizeof *CDU_KEYS), ib);
      return;
    case M_P2D_KLN:
      if (ib >= 1000) {
#if defined(_MSFS_WASM)
        char k[16]; snprintf(k, sizeof k, "%d", ib - 1000);
        fsCommBusCall("T154N_KLN_KEY", k, (unsigned)strlen(k) + 1, FsCommBusBroadcast_JS);
#endif
        return;
      }
      avx::kln::panel_cmd(ib); return;
    case M_CHK:
      if (ib >= 1 && ib <= chk::NSEC) chk::choose(ib);
      else if (ib >= 21 && ib <= 20 + chk::NROW) chk::toggle(ib - 20);
      else if (ib == 50 || ib == 51) chk::set_side(ib - 50);
      else if (ib == 60) chk::stop();
      return;
    case M_P2D_MFD: p2d_key("tu154b2/custom/mfd/", MFD_KEYS, (int)(sizeof MFD_KEYS / sizeof *MFD_KEYS), ib); return;
    case M_P2D:
      if (ib >= 0 && ib < P2D_N) {
        set(p2d[ib], clampd(floor(a + 0.5), P2D[ib].lo, P2D[ib].hi));
        if (ib > P2D_TURN) p2d_held_t = a != 0 ? now() + 3 : -1;
      }
      break;
    default: break;
  }
  dirty();
}

static const char *const ST_N[] = {
  "T154M_MENU_READY",
  "T154M_ST_PAX_1", "T154M_ST_PAX_2", "T154M_ST_PAX_3", "T154M_ST_PAX_4", "T154M_ST_PAX_5", "T154M_ST_CARGO_1", "T154M_ST_CARGO_2",
  "T154M_ST_KITCHEN", "T154M_ST_CABIN", "T154M_ST_TANK_1", "T154M_ST_TANK_2", "T154M_ST_TANK_3", "T154M_ST_TANK_4", "T154M_ST_TANK_5",
  "T154M_ST_TANK_6", "T154M_ST_FUEL_PLAN", "T154M_ST_ZFW", "T154M_ST_TOW", "T154M_ST_CG_ZFW", "T154M_ST_CG_TO", "T154M_ST_CG_CR",
  "T154M_ST_CG_LD", "T154M_ST_STAB_TO", "T154M_ST_BOARDING", "T154M_ST_PAX_PROG", "T154M_ST_CARGO_PROG", "T154M_ST_FUEL_PROG",
  "T154M_LIVE_ZFW", "T154M_LIVE_TOW", "T154M_LIVE_FUEL", "T154M_LIVE_PAX", "T154M_LIVE_CARGO", "T154M_LIVE_CG",
  "T154M_LIVE_TANK_1", "T154M_LIVE_TANK_2", "T154M_LIVE_TANK_3", "T154M_LIVE_TANK_4", "T154M_LIVE_TANK_5", "T154M_LIVE_TANK_6",
  "T154M_ST_STARTUP_BUSY", "T154M_ST_STARTUP_KIND", "T154M_ST_STARTUP_PROG", "T154M_ST_STARTUP_DEFAULT", "T154M_ST_CAN_APPLY",
  "T154M_ST_ENG_RUN", "T154M_ST_APU", "T154M_ST_BATT", "T154M_ST_PARKED",
  "T154M_ST_DOOR_0", "T154M_ST_DOOR_1", "T154M_ST_DOOR_2", "T154M_ST_DOOR_3", "T154M_ST_DOOR_4", "T154M_ST_DOOR_5", "T154M_ST_DOOR_6",
  "T154M_ST_GPU", "T154M_ST_CHOCKS", "T154M_ST_STAIRS_1", "T154M_ST_STAIRS_2", "T154M_ST_SVC_0", "T154M_ST_SVC_1", "T154M_ST_SVC_2",
  "T154M_ST_SVC_3",
  "T154M_ST_LOOK", "T154M_ST_LOOK_BUSY", "T154M_ST_AVATARS", "T154M_ST_EFB_SHOWN", "T154M_ST_TABLET", "T154M_ST_FLTNO",
  "T154M_ST_CABIN_LIGHT_0", "T154M_ST_CABIN_LIGHT_1", "T154M_ST_CABIN_LIGHT_2", "T154M_ST_LOADSCREEN",
  "T154M_ST_ACFT_VOL", "T154M_ST_CREW_VO", "T154M_ST_EFB_VOL", "T154M_ST_CALLOUT_VOL", "T154M_ST_VOICE_LANG",
  "T154M_ST_EFB_LANG", "T154M_ST_FAIL_LEVEL",
  "T154M_ST_DEICE_TYPE", "T154M_ST_DEICE_RUN", "T154M_ST_DEICE_TIME", "T154M_ST_DEICE_HOLD", "T154M_ST_DEICE_CAN", "T154M_ST_DEICE_WAS",
  "T154M_ST_AVIONICS", "T154M_ST_SYNC_BARO", "T154M_ST_SYNC_LIGHTS", "T154M_ST_NOSEWHEEL", "T154M_ST_THRO_SPREAD",
  "T154M_ST_REAL_0", "T154M_ST_REAL_1", "T154M_ST_REAL_2", "T154M_ST_REAL_3", "T154M_ST_REAL_4", "T154M_ST_REAL_5",
  "T154M_ST_GND_VEH", "T154M_ST_AUTOLADDER", "T154M_ST_ANTENNA", "T154M_ST_YOKES",
  "T154M_ST_P2D_L", "T154M_ST_P2D_S1", "T154M_ST_P2D_S2", "T154M_ST_P2D_TURN", "T154M_ST_P2D_MODE",
  "T154M_ST_STAB_IND",
  "T154M_ST_TAWS_WARN",
  "T154M_ST_CHK",
  "T154M_ST_NVU_OVHD",
  "T154M_ST_GROZA",
  "T154M_ST_INST",
  "T154M_ST_PANEL_OPT2",
  "T154M_ST_RADAR",
};
enum { NST = sizeof(ST_N) / sizeof(ST_N[0]) };
static int ST_ID[NST];
static double ST_LAST[NST], V[NST];
static double next_pub = 0;
static int l_scr = -1, l_hb = -1, l_full = -1;
static double hb_last = NAN, hb_t = -1e9;
static void p2d_stream() {
  const double hb = lvar_get(l_hb), t = now();
  const bool full = lvar_get(l_full) != 0;
  if (!(hb == hb_last) || full) { hb_last = hb; hb_t = t; }
  if (full) lvar_set(l_full, 0);
  const int mask = t - hb_t < 2 ? (int)clampd(rnd(lvar_get(l_scr)), 0, 7) : 0;
  if (mask || full) swr::request(mask, full);
  static std::string out;
  if (swr::take(out)) {
#if defined(_MSFS_WASM)
    fsCommBusCall("T154M_P2D_SCR", out.c_str(), (unsigned)out.size() + 1, FsCommBusBroadcast_JS);
#endif
    out.clear();
  }
}

static void collect() {
  int n = 0;
  V[n++] = 1;
  for (int i = 0; i < 5; i++) V[n++] = get(z[i]);
  V[n++] = get(c1); V[n++] = get(c2); V[n++] = get(kitch); V[n++] = get(cabin);
  double plan = 0;
  for (int i = 0; i < 6; i++) { V[n++] = get(tk[i]); plan += get(tk[i]); }
  V[n++] = plan; V[n++] = get(nofuel); V[n++] = get(tow);
  for (int i = 0; i < 4; i++) V[n++] = get(cax[i]);
  double cto = get(cax[1]);
  V[n++] = cto > 32 ? 2 : cto >= 24 ? 1 : 0;
  V[n++] = get(smooth) == 1; V[n++] = get(pax_req); V[n++] = get(cargo_req); V[n++] = get(fuel_req);
  Live lv; lb_live(lv);
  V[n++] = lv.zfw; V[n++] = lv.tow; V[n++] = lv.fuel; V[n++] = floor(lv.pax + 0.5); V[n++] = lv.cargo; V[n++] = floor(lv.cg * 10 + 0.5) / 10;
  static const int MF[6] = {0, 1, 3, 2, 5, 4};
  for (int i = 0; i < 6; i++) V[n++] = floor(sim(h_mfuel[MF[i]]) + 0.5);
  V[n++] = startup_busy(); V[n++] = startup_kind(); V[n++] = floor(startup_progress() * 100 + 0.5) / 100; V[n++] = startup_default();
  V[n++] = startup_can_apply(); V[n++] = startup_engines_running(); V[n++] = startup_apu_running(); V[n++] = startup_batteries();
  V[n++] = startup_on_ground() && startup_stopped();
  for (int i = 0; i < 7; i++) V[n++] = sim(door[i]) > 0.5;
  V[n++] = gpu_connected(); V[n++] = get(chocks) > 0.5; V[n++] = get(lad1) > 0.5; V[n++] = get(lad2) > 0.5;
  for (int i = 0; i < 4; i++) V[n++] = get(svc[i]) > 0.5;
  V[n++] = get(look); V[n++] = get(look_busy) == 1; V[n++] = AVATARS; V[n++] = get(shown) == 1; V[n++] = get(ipad) == 1; V[n++] = pack_fltno();
  for (int i = 0; i < 3; i++) V[n++] = get(cab_l[i]) != 0;
  V[n++] = loadscreen();
  V[n++] = get(vol) / 1000; V[n++] = get(crew_vo) == 1; V[n++] = floor(volume() * 100 + 0.5) / 100; V[n++] = floor(callout_vol() * 100 + 0.5) / 100;
  V[n++] = voice_lang(); V[n++] = lang(); V[n++] = fail_level();
  V[n++] = rnd(get(di_type)); V[n++] = get(di_start) > 0; V[n++] = floor(get(di_time) / 6 + 0.5) / 10;
  V[n++] = floor(get(di_hold) / 60 + 0.5); V[n++] = deice_can(); V[n++] = rnd(get(di_was));
  { const int pl = efb::panel_layout(); V[n++] = pl == 0 ? 4 : pl == 2 ? 5 : 0; }
  V[n++] = rnd(get(sync_baro)); V[n++] = rnd(get(sync_lights)); V[n++] = get(pedals) != 0; V[n++] = floor(get(spread) * 10 + 0.5) / 10;
  for (int i = 0; i < 6; i++) V[n++] = get(real[i]) != 0;
  V[n++] = rnd(get(gveh)); V[n++] = get(hide_ladder) == 0; V[n++] = get(hide_ant) == 0;
  V[n++] = sim("sim/cockpit2/switches/custom_slider_on", 8) == 0;
  double lb = 0;
  for (int k = 0; k < P2D_NL; k++) if (get(p2d_lamp[k]) > P2D_LIT) lb += (double)(1 << k);
  V[n++] = lb;
  for (int h = 0; h < 2; h++) {
    double s = 0;
    for (int k = h * 9 + 8; k >= h * 9; k--) s = s * 8 + clampd(rnd(get(p2d[k]) - P2D[k].lo), 0, 7);
    V[n++] = s;
  }
  V[n++] = rnd(get(p2d[P2D_TURN]));
  V[n++] = clampd(rnd(get(p2d_roll_mode)), 0, 2) + 3 * clampd(rnd(get(p2d_pitch_mode)), 0, 2);
  { static D si = dr("tu154b2/custom/gauges/misc/stab_ind"); V[n++] = rnd(get(si) * 10) / 10; }
  V[n++] = get(taws_off) == 0 ? 1 : 0;
  V[n++] = chk::pack();
  V[n++] = nvu_ovhd_shown() ? 1 : 0;
  { double rem = 0; const int st = avx::groza_warmup(&rem); V[n++] = st * 10000.0 + ceil(rem); }
  V[n++] = vbe_type() + 4 * vsi_type();
  V[n++] = (groza_type() <= 2 ? groza_type() : 0) + 3 * xpdr_type();
  V[n++] = groza_type() + 10 * radar_eff();
}

#if defined(_MSFS_WASM)
static void kln_scr_relay(const char *buf, unsigned size, void *) {
  if (buf && size) fsCommBusCall("T154N_KLN_SCR", buf, size, FsCommBusBroadcast_JS);
}
#endif
static void init() {
#if defined(_MSFS_WASM)
  fsCommBusRegister("T154N_KLN_SCR_IN", kln_scr_relay, nullptr);
#endif
  l_cmd = lvar_id("T154M_CMD"); l_arg = lvar_id("T154M_ARG"); l_arg2 = lvar_id("T154M_ARG2"); l_ack = lvar_id("T154M_ACK");
  l_scr = lvar_id("T154M_P2D_SCR"); l_hb = lvar_id("T154M_P2D_HB"); l_full = lvar_id("T154M_P2D_FULL");
  for (int i = 0; i < NST; i++) { ST_ID[i] = lvar_id(ST_N[i]); ST_LAST[i] = NAN; }
  char b[96];
  auto p = [&](const char *s) { snprintf(b, sizeof b, "tu154b2/custom/payload/%s", s); return dr(b); };
  auto e = [&](const char *s) { snprintf(b, sizeof b, "sim/custom/t154_efb/%s", s); return dr(b); };
  auto an = [&](const char *s) { snprintf(b, sizeof b, "tu154b2/custom/anim/%s", s); return dr(b); };
  for (int i = 0; i < 5; i++) z[i] = p(kZoneRef[i]);
  c1 = p("cargo_1"); c2 = p("cargo_2"); kitch = p("kitchens"); cabin = p("cabin_num");
  tk[0] = p("tank_1"); tk[1] = p("tank_4"); tk[2] = p("tank_2L"); tk[3] = p("tank_2R"); tk[4] = p("tank_3L"); tk[5] = p("tank_3R");
  slow_btn = dr("sim/custom/payload/load_slow_btn_new");
  smooth = dr("sim/custom/start_smooth_loading"); pax_req = dr("sim/custom/pax_req"); cargo_req = dr("sim/custom/cargo_req"); fuel_req = dr("sim/custom/fuel_req");
  nofuel = e("nofuel_weight"); tow = e("takeoff_weight");
  cax[0] = e("cax_nf"); cax[1] = e("cax_to"); cax[2] = e("cax_cr"); cax[3] = e("cax_ld");
  for (int i = 0; i < 7; i++) door[i] = sim_h("sim/cockpit2/switches/custom_slider_on", i);
  gpu = an("gpu_present"); chocks = an("gear_blocks"); lad1 = an("ladder_1_call"); lad2 = an("ladder_2_call");
  svc[0] = an("fuel_tanker_call"); svc[1] = an("catering_call"); svc[2] = an("sensors_caps"); svc[3] = an("engine_caps");
  look = dr("tu154b2/custom/cockpit/look"); look_busy = dr("tu154b2/custom/cockpit/look_switching");
  shown = dr("tu154b2/custom/efb_win/shown"); ipad = e("enabled");
  cab_l[0] = dr("sim/custom/cabin/cent_light_efb"); cab_l[1] = dr("sim/custom/cabin/side_light_efb"); cab_l[2] = dr("sim/custom/cabin/stby_light_efb");
  vol = dr("tu154b2/custom/sounds_voulme"); crew_vo = dr("tu154b2/custom/sounds/enable_crew_vo");
  for (int i = 0; i < 6; i++) h_mfuel[i] = sim_h("sim/flightmodel/weight/m_fuel", i);
  taws_off = dr("tu154b2/custom/taws/srpbz_off");
  show_gns = an("show_gns"); uns3d = dr("tu154b2/custom/uns/model3d");
  sync_baro = dr("sim/custom/t154cfg/sync_baro"); sync_lights = dr("sim/custom/t154cfg/sync_lights");
  pedals = dr("tu154b2/custom/have_pedals"); spread = dr("tu154b2/custom/engines/thro_spread");
  for (int i = 0; i < 6; i++) real[i] = dr(REAL_DR[i]);
  gveh = e("ground_veh_type"); hide_ladder = dr("sim/custom/t154cfg/hide_autoladder"); hide_ant = dr("sim/custom/t154cfg/hide_antenna");
  auto gn = [&](const char *s) { snprintf(b, sizeof b, "sim/custom/t154gnd/%s", s); return dr(b); };
  di_type = gn("ai_fluid_type"); di_start = gn("ai_started"); di_time = gn("ai_time"); di_hold = gn("ai_fluid_timeout_set");
  di_was = gn("ai_fluid_type_was");
  h_gs = sim_h("sim/flightmodel2/position/groundspeed"); h_ongnd = sim_h("sim/flightmodel/failures/onground_all");
  for (int i = 0; i < P2D_N; i++) p2d[i] = dr(P2D[i].n);
  for (int k = 0; k < P2D_NL; k++) { snprintf(b, sizeof b, "tu154b2/custom/%s", P2D_LAMP[k]); p2d_lamp[k] = dr(b); }
  p2d_roll_mode = dr("tu154b2/custom/gauges/console/absu_roll_mode"); p2d_pitch_mode = dr("tu154b2/custom/gauges/console/absu_pitch_mode");
  ovhd_init();
  load_menu_prefs();
  lvar_set(l_cmd, 0);
}
static void update() {
  if (slow_release > 0 && --slow_release == 0) set(slow_btn, 0);
  cycle_update();
  int c = (int)lvar_get(l_cmd);
  if (c != 0) {
    const double a = lvar_get(l_arg), b = lvar_get(l_arg2);
    if (!ovhd_cmd(c, a, b)) run(c, a, b);
    lvar_set(l_cmd, 0);
    lvar_set(l_ack, std::fmod(lvar_get(l_ack) + 1, 1e6));
  }
  double t = now();
  if (p2d_held_t > 0 && t > p2d_held_t) {
    p2d_held_t = -1;
    for (int i = P2D_TURN + 1; i < P2D_N; i++) if (get(p2d[i]) != 0) set(p2d[i], 0);
  }
  if (save_t > 0 && t > save_t) { save_t = -1; save_menu_prefs(); }
  p2d_stream();
  if (t < next_pub) return;
  next_pub = t + 0.2;
  collect();
  ovhd_publish();
  for (int i = 0; i < NST; i++)
    if (!(V[i] == ST_LAST[i])) { lvar_set(ST_ID[i], V[i]); ST_LAST[i] = V[i]; }
}

bool menu_avatars() { return AVATARS != 0; }

}
}

T154_SYSTEM(efb_menu, 284, ::t154::efb::init, ::t154::efb::update)
