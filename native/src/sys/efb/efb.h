// Tu-154M native EFB stream (src/sys/efb): the xp154 laptop EFB (SASL Custom Module/efb_win/*.lua) and the iPad EFB
// logic (XTLua T154.ipad.lua) ported to C++. Drawing lives in src/gfx/efb (NanoVG through t154::g, GFX device registry).
// Shared declarations of the EFB logic (no drawing types here).
#pragma once
#include <cstdint>
#include <cstdio>
#include "../../core/t154.h"
#include "texts.gen.h"

namespace t154 {
namespace efb {

inline D dr(const char *name) { return (D)dyn(name, 'f'); }   // init only (string lookup)
inline double gv(D id) { return get(id); }

// ---- language ------------------------------------------------------------------------------------------------------
int lang();                                   // 0 RU, 1 EN, 2 PL (efb_win/lang)
inline const char *L(Tx t) { int l = lang(); return (t >= 0 && t < TX_COUNT) ? kTx[t][l < 0 || l > 2 ? 1 : l] : ""; }
const char *L_day(int wd);                    // 0 = Sunday
const char *L_month(int m);                   // 1..12

// ---- iPad logic (ipad.cpp, T154.ipad.lua) --------------------------------------------------------------------------
void ipad_btn(int page, int btn, Phase ph);   // the iPad btnN handler with efb_page = page for the call
void ipad_fuel_amount(double kg);              // t154_efb/x/fuel_amount (x_fuel_req kg -> fuel_for_load)
double ipad_ballast(double fuel_total);        // RLE 9.1.3.2 tank-4 ballast

// ---- load & balance (lb.cpp, efb_apps.lua LB + LB_REF) --------------------------------------------------------------
struct Tanks { double t1, t4, t2l, t2r, t3l, t3r; };
void lb_distribute(double total, double out[6]);   // tank_1, tank_4, tank_2L, tank_2R, tank_3L, tank_3R
double lb_ballast(double total);
double lb_set_fuel(double total);                   // planned tanks (tank_* payload datarefs), returns the total
struct Live { double zfw, tow, fuel, pax, cargo, cg; };
void lb_live(Live &o);                              // what X-Plane / MSFS flies now (m_stations / m_fuel)
double lb_cg_pct(double cg_offset_z_m);             // 45 + z / 0.052845
void lb_preset(int k);                              // 0 empty, 1 25 %, 2 50 %, 3 75 %, 4 full (random ranges)
void lb_load_now();                                 // load_fast_btn (instant boarding + fuel)
extern const char *const kZoneName[5];
extern const int kZoneSeats[5];
extern const char *const kZoneRef[5];

// ---- startup states (startup.cpp, efb_startup.lua) ------------------------------------------------------------------
enum StartState { ST_COLD = 0, ST_TURN = 1, ST_READY = 2 };
void startup_apply(int which);                      // runs the job (EFB Settings / menu)
void startup_cancel();
bool startup_busy();
const char *startup_step_text();                    // current step (localised), "" when idle
float startup_progress();                           // 0..1
int startup_default();                              // 0 cold, 1 turn, 2 ready (efb_startup.txt)
void startup_set_default(int which);
int startup_kind();                                  // running job kind, -1 none
int startup_last(double &t, int &state);             // last finished message key (Tx) or -1
bool startup_can_apply();
int startup_engines_running();
bool startup_apu_running();
double startup_apu_n1();
bool startup_batteries();
bool startup_on_ground();
bool startup_stopped();

// ---- EFB window state (efb_state.cpp, efb_win.lua) ------------------------------------------------------------------
enum DispState { DS_OFF = 0, DS_BOOT, DS_LOCK, DS_ON, DS_SHUTDOWN };
DispState disp_state();
double disp_t();                                    // s in the boot / shutdown state
int power();                                        // efb_win/power: 0 off, 1 on, 2 screen off
bool locked();
void unlock();
void sleep();
void shutdown();
void signout();
void restart();
int orient();                                       // 0 landscape, 1 portrait
void rotate();
double brightness();                                // effective 0..1
double screen_factor();                             // brightness^1.1
bool brightness_auto();
void set_brightness(double v);
void set_brightness_auto(bool on);
bool dark();
void set_dark(bool v);
int accent();
void set_accent(int k);
void set_lang(int l);
bool auto_login();                                   // login screen Auto-Login toggle (pref autologin)
void set_auto_login(bool on);
int voice_lang();
void set_voice_lang(int v);
double callout_vol();
void set_callout_vol(double v);
double volume();
void set_volume(double v);
bool loadscreen();
void set_loadscreen(bool on);
bool cabin_shown();             // passenger cabin model (EFB Settings > Cabin)
void set_cabin_shown(bool on);
double battery();
bool charging();
int start_menu();
void set_start_menu(int v);
// windows (12 app slots, synced arrays)
extern int W_ST[12], W_Z[12], W_MAX[12], W_TAB[12];
extern float W_R[48];
void push_windows(bool rect_only = false);
void set_tab(int i, int k);
int get_tab(int i);
// wallpapers
int wallpaper_count();
int wallpaper_index();                               // 1-based
const char *wallpaper_file(int k);                   // "wallpapers/<file>"
const char *wallpaper_thumb(int k);                  // "wallpapers/thumbs/<file>"
const char *wallpaper_title(int k);
void set_wallpaper(int k);
// flight number (card): up to 4 chars A-Z 0-9
void flight_number(char out[8]);
void set_flight_number(const char *s);
// SimBrief
const char *sb_id();
void set_sb_id(const char *s);
void sb_request();
void fuel_request(double kg);
// clock
void clock(int &hh, int &mm, char *longs, int nl, char *shorts, int ns);
// sound / toast
void sound(const char *name);                        // tap, key, notify, error, startup, shutdown
void toast(const char *title, const char *msg, int glyph);
struct Toast { char title[64]; char msg[240]; int glyph; double t; };
extern Toast TOASTS[3];
extern int TOAST_N;
void toast_close(int i);
bool screen_visible();
void dirty();                                        // something changed: redraw now
double now();

// ---- failures & maintenance (fail.cpp, efb_fail.lua; catalogue fail.gen.cpp from panels_2d/failures_2d.lua) ----------
struct FailItem { const char *name, *dr; bool sim, crit; int cat; };
extern const FailItem kFail[];
extern const int kFailN;
extern const char *const kFailCat[16];      // all eng apu fuel hydro elec ctrl gear air ice fire absu nav inst light other
extern const char *const kFailHyd[3];
extern const double kFailHydFull[3];
extern const char *const kFireN[7];
bool fail_is(int k);
void fail_set(int k, bool failed);
int fail_scan(int &ncrit, int cnt[16], int tot[16], bool bad[]);   // active failures
double mx_value(int group, int k);          // 0 runtime s (APU, eng 1-3), 1 brakes 0..1, 2 oil L, 3 hydro L, 4 fire used
void mx_do(int which);                      // 0 repair all, 1 overhaul, 2 brakes, 3 oil, 4 hydraulics, 5 fire bottles
int fail_level();
void fail_set_level(int v);
// ---- kneeboard / pedestal document holder (kneeboard.cpp, efb_kneeboard.lua; charts are not available in MSFS) --------
enum { KB_PW = 720, KB_PH = 1296, KB_LINES = 60, KB_COLS = 72, KB_DOC_OFP = 1, KB_DOC_SUM = 2, KB_DOC_CHARTS = 3 };
int kb_npages(int doc);
int kb_page_lines(int doc, int page, const char **lines);   // lines of a page (pointers valid until the next OFP)
bool kb_holder_ok();
bool kb_pinned();
int kb_page();
int kb_doc();
void kb_turn(int d);
void kb_unpin();
void kb_print(int doc, int page);                       // print (timed) and pin
bool kb_printing(double &t0, double &t1, int &n);
int kb_base();
int kb_front();
double kb_paper_factor();
// ---- toolbar menu (menu.cpp: T154M_* L:vars, contract in native/menu_pkg/README.md) + shared helpers -----------------
FILE *open_work(const char *name, const char *mode);    // \work\<name> (desk: ./work/<name>)
void ground_preset(int k);                              // 0 arrival, 1 turnaround, 2 departure, 3 overnight
// ---- system study pages (study.cpp: xp154 engine_study logic; drawn by gfx/efb/apps_study*.cpp, display only) ----------
// Reads by name, bound once: sref() interns the name (printf format) and returns a handle; sv() reads it (missing = def).
// "sim/..." names go through sim_h (an "[i]" suffix = index), every other name through dyn().
int sref(const char *fmt, ...);
double sv(int h, double def = 0);
enum { STUDY_ENGINE = 1, STUDY_FUEL, STUDY_HYDRO, STUDY_ELEC, STUDY_ABSU, STUDY_N = 5 };
extern int STUDY_REQ;                                // page asked by a tu154b2/custom/study/*_toggle command (gfx consumes)
// engine history: 2 Hz, 180 s, always on (xp154 engine_study.lua hist_push); ring of 360, head 1-based like xp154
struct StudyHist { int n, head; double t[360], thr[3][360], lev[3][360]; };
extern StudyHist STUDY_HIST;
// RTE regime of an engine from its gauge N2: >0 row 1..7, 0 not running, -1 above takeoff, -2 below idle, -3 between
struct StudyRte { const char *name; double n2g[2], n2a[2], n1g[2], n1a[2], kg, ka, egtg, egta; };
extern const StudyRte STUDY_RTE[7];
int study_regime(double n2, double burning, double s, char *name, int cap);
// ---- SimBrief (simbrief.cpp, efb_sb.lua) ----------------------------------------------------------------------------
struct SbFix { char id[12], via[12], typ[6]; double alt, lat, lon; bool sidstar; };
struct SbOfp {
  char orig[8], dest[8], altn[8], orig_name[64], dest_name[64], altn_name[64], orig_rwy[8], dest_rwy[8];
  char flt[16], fltno[8], callsign[16], ci[12], ac[40], units[8];
  char route[2048], metar_o[256], metar_d[256], metar_a[256];
  double dist_nm, crz_ft, ete, out, inn, pax, bags, cargo, payload, oew, zfw, zfw_max, tow, tow_max, ldw, ldw_max;
  double f_taxi, f_trip, f_cont, f_altn, f_res, f_extra, f_to, f_block, f_ldg;   // NAN = not in the OFP
  double alt_km, alt_fl, org_lat, org_lon, dst_lat, dst_lon, rwy_len_to, rwy_len_ld;   // NAN = none
  int nfix; SbFix fix[160];
};
extern SbOfp SB;
extern bool SB_ok, SB_busy;
extern char SB_err[160];
extern const char *SB_text;                          // briefing (plan_html stripped), "" none
extern int SB_gen;                                   // +1 per parsed OFP
bool sb_fetch(bool silent);
void sb_apply_load();
void sb_apply_calc();
void sb_send_uns();
void sb_export_fms();

}  // namespace efb
}  // namespace t154
