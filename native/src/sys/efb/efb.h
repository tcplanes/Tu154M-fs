#pragma once
#include <cstdint>
#include <cstdio>
#include "../../core/t154.h"
#include "texts.gen.h"

namespace t154 {
namespace efb {

inline D dr(const char *name) { return (D)dyn(name, 'f'); }
inline double gv(D id) { return get(id); }

int lang();
enum { TX_X_CHECKLIST = TX_COUNT, TX_X_NVU };
const char *tx_extra(int t, int l);
inline const char *L(Tx t) { int l = lang(); return (t >= 0 && t < TX_COUNT) ? kTx[t][l < 0 || l > 2 ? 1 : l] : tx_extra((int)t, l); }
const char *L_day(int wd);
const char *L_month(int m);

void ipad_btn(int page, int btn, Phase ph);
void ipad_fuel_amount(double kg);
double ipad_ballast(double fuel_total);

struct Tanks { double t1, t4, t2l, t2r, t3l, t3r; };
void lb_distribute(double total, double out[6]);
double lb_ballast(double total);
double lb_set_fuel(double total);
struct Live { double zfw, tow, fuel, pax, cargo, cg; };
void lb_live(Live &o);
double lb_cg_pct(double cg_offset_z_m);
void lb_preset(int k);
void lb_load_now();
void lb_load_stations(double pax_frac, double cargo_frac);
double lb_planned_pax();
double lb_planned_tanks(double o[6]);
bool ground_link_ext_power();
bool gpu_connected();
void gpu_connect(bool on);
extern const char *const kZoneName[5];
extern const int kZoneSeats[5];
extern const char *const kZoneRef[5];

enum StartState { ST_COLD = 0, ST_TURN = 1, ST_READY = 2 };
void startup_apply(int which);
void startup_cancel();
bool startup_busy();
const char *startup_step_text();
float startup_progress();
int startup_default();
void startup_set_default(int which);
int startup_kind();
int startup_last(double &t, int &state);
bool startup_can_apply();
int startup_engines_running();
bool startup_apu_running();
double startup_apu_n1();
bool startup_batteries();
bool startup_on_ground();
bool startup_stopped();

enum DispState { DS_OFF = 0, DS_BOOT, DS_LOCK, DS_ON, DS_SHUTDOWN };
DispState disp_state();
double disp_t();
int power();
void power_on();
bool locked();
void unlock();
void sleep();
void shutdown();
void signout();
void restart();
int orient();
void rotate();
double brightness();
double screen_factor();
bool brightness_auto();
void set_brightness(double v);
void set_brightness_auto(bool on);
bool dark();
void set_dark(bool v);
int accent();
void set_accent(int k);
void set_lang(int l);
bool auto_login();
void set_auto_login(bool on);
int voice_lang();
void set_voice_lang(int v);
int gpws_lang();
void set_gpws_lang(int v);
double callout_vol();
void set_callout_vol(double v);
double volume();
void set_volume(double v);
double eng_vol();
void set_eng_vol(double v);
double env_vol();
void set_env_vol(double v);
double alt_scatter();
void set_alt_scatter(double v);
bool loadscreen();
void set_loadscreen(bool on);
bool cabin_shown();
void set_cabin_shown(bool on);
bool nvu_ovhd_shown();
void set_nvu_ovhd_shown(bool on);
int groza_type();
enum { RADAR_GROZA = 1, RADAR_GROZA_M = 2, RADAR_WXR = 3 };
int radar_eff();
int xpdr_type();
void set_groza_type(int v);
void set_xpdr_type(int v);
int vbe_type();
int vsi_type();
void set_vbe_type(int v);
void set_vsi_type(int v);
int panel_layout();
void set_panel_layout(int v);
bool save_state_on();
void set_save_state_on(bool on);
bool experimental();
bool gse_hidden();
void set_gse_hidden(bool on);
void set_experimental(bool on);
double battery();
bool charging();
int start_menu();
void set_start_menu(int v);
enum { NWIN = 13 };
extern int W_ST[NWIN], W_Z[NWIN], W_MAX[NWIN], W_TAB[NWIN];
extern float W_R[4 * NWIN];
void push_windows(bool rect_only = false);
void set_tab(int i, int k);
int get_tab(int i);
int wallpaper_count();
int wallpaper_index();
const char *wallpaper_file(int k);
const char *wallpaper_thumb(int k);
const char *wallpaper_title(int k);
void set_wallpaper(int k);
void flight_number(char out[8]);
void set_flight_number(const char *s);
const char *sb_id();
void set_sb_id(const char *s);
void sb_request();
void fuel_request(double kg);
void clock(int &hh, int &mm, char *longs, int nl, char *shorts, int ns);
void sound(const char *name);
void toast(const char *title, const char *msg, int glyph);
struct Toast { char title[64]; char msg[240]; int glyph; double t; };
extern Toast TOASTS[3];
extern int TOAST_N;
void toast_close(int i);
bool screen_visible();
void dirty();
double now();

struct FailItem { const char *name, *dr; bool sim, crit; int cat; };
extern const FailItem kFail[];
extern const int kFailN;
extern const char *const kFailCat[16];
extern const char *const kFailHyd[3];
extern const double kFailHydFull[3];
extern const char *const kFireN[7];
bool fail_is(int k);
void fail_set(int k, bool failed);
int fail_scan(int &ncrit, int cnt[16], int tot[16], bool bad[]);
double mx_value(int group, int k);
void tks_align();
void mx_do(int which);
int fail_level();
void fail_set_level(int v);
enum { KB_PW = 720, KB_PH = 1296, KB_LINES = 60, KB_COLS = 72, KB_DOC_OFP = 1, KB_DOC_SUM = 2, KB_DOC_CHARTS = 3 };
int kb_npages(int doc);
int kb_page_lines(int doc, int page, const char **lines);
bool kb_holder_ok();
bool kb_pinned();
int kb_page();
int kb_doc();
void kb_turn(int d);
void kb_unpin();
void kb_print(int doc, int page);
bool kb_printing(double &t0, double &t1, int &n);
int kb_base();
int kb_front();
double kb_paper_factor();
FILE *open_work(const char *name, const char *mode);
void door_slider_set(int i, double v);
void ground_preset(int k);
int sref(const char *fmt, ...);
double sv(int h, double def = 0);
enum { STUDY_ENGINE = 1, STUDY_FUEL, STUDY_HYDRO, STUDY_ELEC, STUDY_ABSU, STUDY_N = 5 };
extern int STUDY_REQ;
struct StudyHist { int n, head; double t[360], thr[3][360], lev[3][360]; };
extern StudyHist STUDY_HIST;
struct StudyRte { const char *name; double n2g[2], n2a[2], n1g[2], n1a[2], kg, ka, egtg, egta; };
extern const StudyRte STUDY_RTE[7];
int study_regime(double n2, double burning, double s, char *name, int cap);
struct SbFix { char id[12], via[12], typ[6]; double alt, lat, lon; bool sidstar; };
struct SbOfp {
  char orig[8], dest[8], altn[8], orig_name[64], dest_name[64], altn_name[64], orig_rwy[8], dest_rwy[8];
  char flt[16], fltno[8], callsign[16], ci[12], ac[40], units[8];
  char route[2048], metar_o[256], metar_d[256], metar_a[256];
  double dist_nm, crz_ft, ete, out, inn, pax, bags, cargo, payload, oew, zfw, zfw_max, tow, tow_max, ldw, ldw_max;
  double f_taxi, f_trip, f_cont, f_altn, f_res, f_extra, f_to, f_block, f_ldg;
  double alt_km, alt_fl, org_lat, org_lon, dst_lat, dst_lon, rwy_len_to, rwy_len_ld;
  int nfix; SbFix fix[160];
};
extern SbOfp SB;
extern bool SB_ok, SB_busy;
extern char SB_err[160];
extern const char *SB_text;
extern int SB_gen;
bool sb_fetch(bool silent);
void sb_apply_load();
void sb_apply_calc();
void sb_send_uns();
void sb_export_fms();

}
}
