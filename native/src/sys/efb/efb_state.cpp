// Tu-154M native EFB: laptop EFB state (efb_win/efb_win.lua without the drawing): synced datarefs, local preferences
// (\work\efb_win.txt, same key=value format), power / boot state machine, battery, automatic brightness, crew voice
// language + callout gain, flight number (card), 3D rotation animation, laptop / iPad mount exclusion, toasts, sounds.
// MSFS differences: no Tablet (eftab_3d stays 0), no X-Plane popup window (the pop-out of gauge TU154_EFB is the
// popup; efb_win/popup stays a plain dataref), no physical keyboard capture (the on-screen keyboard is used), no user
// wallpaper folder (the built-in list only).
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include "efb.h"
#include "../sounds/snd.h"
#include "../../core/sc_hooks.h"

namespace t154 {
namespace clicks { void efb_set_pref_tablet(int t); }
namespace efb {

static D dr_shown, dr_power, dr_locked, dr_orient, dr_lang, dr_wp, dr_accent, dr_dark, dr_brt, dr_bauto, dr_start, dr_sbseq;
static D dr_ws[12], dr_wz[12], dr_wm[12], dr_wt[12], dr_wr[48];
static D dr_fltno, dr_fltid, dr_popup, dr_rot, dr_led, dr_avt3d, d_bus27, d_bus36, dr_voice, dr_vgain, ipad_en, d_ltime, d_ldate;
static char sb_id_buf[64] = "";

int W_ST[12], W_Z[12], W_MAX[12], W_TAB[12];
float W_R[48];

// ---- preferences -------------------------------------------------------------------------------------------------------
struct Pref {
  int lang = 1; char wallpaper[64] = "wp6_solid.png"; /* 05/12 user: default = plain blue */ int accent = 1, dark = 0, voice = 0, brt_auto = 0;
  double callout = 1.0, brightness = 0.85, volume = 0.6; int orient = 0; char simbrief[64] = ""; int loadscreen = 1;
  char fltno[8] = ""; int tablet = 1; int autologin = 0;
  int cabin = 0;   // 05/12: passenger cabin shown (port_cabin.js model, L:T154_cabin_hidden = !cabin); user: OFF by default, saved in efb_win.txt
};
static Pref P;
static double pref_dirty_t = -1;
FILE *open_work(const char *name, const char *mode) {
  char p[96];
  snprintf(p, sizeof p, "\\work\\%s", name);
  FILE *f = fopen(p, mode);
  if (!f) { snprintf(p, sizeof p, "work/%s", name); f = fopen(p, mode); }
  return f;
}
static void load_prefs() {
  FILE *f = open_work("efb_win.txt", "r");
  if (!f) return;
  char line[160];
  while (fgets(line, sizeof line, f)) {
    char *eq = strchr(line, '=');
    if (!eq) continue;
    *eq = 0;
    char *v = eq + 1;
    v[strcspn(v, "\r\n")] = 0;
    const char *k = line;
    if (!strcmp(k, "lang")) P.lang = atoi(v);
    else if (!strcmp(k, "wallpaper")) snprintf(P.wallpaper, sizeof P.wallpaper, "%s", v);
    else if (!strcmp(k, "accent")) P.accent = atoi(v);
    else if (!strcmp(k, "dark")) P.dark = atoi(v);
    else if (!strcmp(k, "voice")) P.voice = atoi(v);
    else if (!strcmp(k, "brt_auto")) P.brt_auto = atoi(v);
    else if (!strcmp(k, "callout")) P.callout = atof(v);
    else if (!strcmp(k, "brightness")) P.brightness = atof(v);
    else if (!strcmp(k, "volume")) P.volume = atof(v);
    else if (!strcmp(k, "orient")) P.orient = atoi(v);
    else if (!strcmp(k, "simbrief")) snprintf(P.simbrief, sizeof P.simbrief, "%s", v);
    else if (!strcmp(k, "loadscreen")) P.loadscreen = atoi(v);
    else if (!strcmp(k, "fltno")) snprintf(P.fltno, sizeof P.fltno, "%s", v);
    else if (!strcmp(k, "tablet")) P.tablet = 1;   // 03/12 user: the old iPad EFB is removed (a saved 0 is ignored)
    else if (!strcmp(k, "autologin")) P.autologin = atoi(v);
    else if (!strcmp(k, "cabin")) P.cabin = atoi(v) != 0;
  }
  fclose(f);
}
static void save_prefs() {
  FILE *f = open_work("efb_win.txt", "w");
  if (!f) return;
  fprintf(f, "lang=%d\nwallpaper=%s\naccent=%d\ndark=%d\nvoice=%d\nbrt_auto=%d\ncallout=%g\nbrightness=%g\nvolume=%g\norient=%d\n"
             "simbrief=%s\nloadscreen=%d\nfltno=%s\ntablet=%d\nautologin=%d\ncabin=%d\n",
          P.lang, P.wallpaper, P.accent, P.dark, P.voice, P.brt_auto, P.callout, P.brightness, P.volume, P.orient, P.simbrief,
          P.loadscreen, P.fltno, P.tablet, P.autologin, P.cabin);
  fclose(f);
}
static void pref_changed() { pref_dirty_t = run_time() + 2; }
template <class T> static void prefv(T &k, T v) { if (k != v) { k = v; pref_changed(); } }
static void prefs(char *k, size_t n, const char *v) { if (strcmp(k, v)) { snprintf(k, n, "%s", v); pref_changed(); } }

// ---- small state ----------------------------------------------------------------------------------------------------------
static bool gDirty = true;
void dirty() { gDirty = true; }
double now() { return run_time(); }
int lang() { int l = (int)get(dr_lang); return l < 0 || l > 2 ? 1 : l; }
void set_lang(int l) { set(dr_lang, l); prefv(P.lang, l); dirty(); }
// Auto-Login (login screen toggle, 03/12): skips the sign-in screen after every boot; saved in efb_win.txt
bool auto_login() { return P.autologin != 0; }
void set_auto_login(bool on) { prefv(P.autologin, on ? 1 : 0); dirty(); }
int voice_lang() { return P.voice; }
static int voice_written = -1;
static double callout_written = -1;
void set_voice_lang(int v) { prefv(P.voice, v); voice_written = -1; dirty(); }
double callout_vol() { return P.callout; }
void set_callout_vol(double v) { prefv(P.callout, fmax(0, fmin(2, v))); callout_written = -1; }
double volume() { return P.volume; }
void set_volume(double v) { prefv(P.volume, fmax(0, fmin(1, v))); }
bool loadscreen() { return P.loadscreen != 0; }
void set_loadscreen(bool on) { prefv(P.loadscreen, on ? 1 : 0); dirty(); }
bool cabin_shown() { return P.cabin != 0; }
void set_cabin_shown(bool on) { prefv(P.cabin, on ? 1 : 0); set(D_cabin_hidden, on ? 0 : 1); dirty(); }
int accent() { return (int)get(dr_accent); }
void set_accent(int k) { set(dr_accent, k); prefv(P.accent, k); }
bool dark() { return get(dr_dark) == 1; }
void set_dark(bool v) { set(dr_dark, v ? 1 : 0); prefv(P.dark, v ? 1 : 0); dirty(); }
static double brt_eff = 0.85;
double brightness() { return brt_eff; }
double screen_factor() { return pow(fmax(0, fmin(1, brt_eff)), 1.1); }
bool brightness_auto() { return get(dr_bauto) == 1; }
void set_brightness(double v) { set(dr_brt, v); prefv(P.brightness, v); if (get(dr_bauto) == 1) { set(dr_bauto, 0); prefv(P.brt_auto, 0); } }
void set_brightness_auto(bool on) { set(dr_bauto, on ? 1 : 0); prefv(P.brt_auto, on ? 1 : 0); dirty(); }
int orient() { return (int)get(dr_orient); }
void rotate() { set(dr_orient, 1 - get(dr_orient)); prefv(P.orient, (int)get(dr_orient)); dirty(); }
int start_menu() { return (int)get(dr_start); }
void set_start_menu(int v) { if (get(dr_start) != v) { set(dr_start, v); dirty(); } }
bool screen_visible() { return get(dr_shown) == 1 || get(dr_popup) == 1; }

void push_windows(bool rect_only) {
  if (!rect_only) for (int i = 0; i < 12; i++) { set(dr_ws[i], W_ST[i]); set(dr_wz[i], W_Z[i]); set(dr_wm[i], W_MAX[i]); }
  for (int i = 0; i < 48; i++) set(dr_wr[i], W_R[i]);
  dirty();
}
static void read_windows() {
  for (int i = 0; i < 12; i++) { W_ST[i] = (int)get(dr_ws[i]); W_Z[i] = (int)get(dr_wz[i]); W_MAX[i] = (int)get(dr_wm[i]); W_TAB[i] = (int)get(dr_wt[i]); if (W_TAB[i] < 1) W_TAB[i] = 1; }
  for (int i = 0; i < 48; i++) W_R[i] = (float)get(dr_wr[i]);
}
void set_tab(int i, int k) { if (i >= 0 && i < 12) { W_TAB[i] = k; set(dr_wt[i], k); dirty(); } }
int get_tab(int i) { return (i >= 0 && i < 12) ? (W_TAB[i] < 1 ? 1 : W_TAB[i]) : 1; }

// ---- wallpapers (wallpapers/list.txt) ----------------------------------------------------------------------------------------
struct Wp { const char *file, *title; };
static const Wp WP[] = {
  {"wp_plaf_102_lhr.png", "Siły Powietrzne RP Tu-154M 102"},
  {"wp_plaf_102_waw.png", "Siły Powietrzne RP Tu-154M 102, Warszawa"}, {"wp_plaf_syd.png", "Polish Air Force Tu-154M, Sydney"},
  {"wp_gen_cockpit.png", "Tu-154 cockpit"}, {"wp_gen_atlantic_sunrise.png", "Sunrise over the Atlantic"},
  {"wp_gen_above_clouds.png", "Above the clouds"}, {"wp1_dawn.png", "Dawn"}, {"wp2_aurora.png", "Aurora"}, {"wp3_contours.png", "Contours"},
  {"wp5_ribbons.png", "Ribbons"}, {"wp7_blueprint.png", "Tu-154 blueprint"}, {"wp6_solid.png", "Blue"},
  {"wp_liv_s7_ra85652.png", "Sibir / S7 Tu-154M RA-85652"}, {"wp_liv_sibir_ra85556.png", "Sibir Tu-154B-2 RA-85556"},
  {"wp_liv_rp_101.png", "Republic of Poland Tu-154M (livery)"},
  {"wp_afl_ra85643.png", "Aeroflot Tu-154M RA-85643"}, {"wp_afl_ra85642.png", "Aeroflot Tu-154M RA-85642, Zürich 1998"},
  {"wp_s7_ra85724.png", "S7 Airlines Tu-154M RA-85724"}, {"wp_s7_takeoff.png", "S7 Airlines Tu-154M"},
  {"wp_bel_ew85748_gva.png", "Belavia Tu-154M EW-85748, Genève"}, {"wp_bel_ew85706.png", "Belavia Tu-154M EW-85706"},
};
static const int WPN = sizeof WP / sizeof WP[0];
static char wp_path[WPN][64], wp_thumb[WPN][80];
int wallpaper_count() { return WPN; }
int wallpaper_index() { int k = (int)get(dr_wp); return k < 1 ? 1 : k > WPN ? WPN : k; }
const char *wallpaper_file(int k) { return (k >= 1 && k <= WPN) ? wp_path[k - 1] : ""; }
const char *wallpaper_thumb(int k) { return (k >= 1 && k <= WPN) ? wp_thumb[k - 1] : ""; }
const char *wallpaper_title(int k) { return (k >= 1 && k <= WPN) ? WP[k - 1].title : ""; }
void set_wallpaper(int k) { set(dr_wp, k); if (k >= 1 && k <= WPN) prefs(P.wallpaper, sizeof P.wallpaper, WP[k - 1].file); dirty(); }

// ---- flight number (base 37 pack, flight_card.lua) ---------------------------------------------------------------------------
static const char FN_CH[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";
void flight_number(char out[8]) {
  long v = (long)floor(get(dr_fltid));
  char s[8]; int n = 0;
  for (int i = 0; i < 4; i++) { int c = (int)(v % 37); v /= 37; if (c > 0) s[n++] = FN_CH[c - 1]; }
  for (int i = 0; i < n; i++) out[i] = s[n - 1 - i];
  out[n] = 0;
  if (!n && get(dr_fltno) > 0) snprintf(out, 8, "%d", (int)get(dr_fltno));
}
void set_flight_number(const char *in) {
  char s[8]; int n = 0;
  for (const char *p = in ? in : ""; *p && n < 4; p++) {
    char c = *p;
    if (c >= 'a' && c <= 'z') c -= 32;
    if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) s[n++] = c;
  }
  s[n] = 0;
  bool zeros = n > 0, digits = n > 0;
  for (int i = 0; i < n; i++) { if (s[i] != '0') zeros = false; if (s[i] < '0' || s[i] > '9') digits = false; }
  if (zeros) { s[0] = 0; n = 0; digits = false; }
  long v = 0;
  for (int i = 0; i < n; i++) v = v * 37 + (long)(strchr(FN_CH, s[i]) - FN_CH + 1);
  set(dr_fltid, (double)v);
  set(dr_fltno, digits ? fmin(9999, atoi(s)) : 0);
  prefs(P.fltno, sizeof P.fltno, s);
}

// ---- SimBrief id ------------------------------------------------------------------------------------------------------------
const char *sb_id() { return sb_id_buf; }
void set_sb_id(const char *s) { snprintf(sb_id_buf, sizeof sb_id_buf, "%s", s ? s : ""); prefs(P.simbrief, sizeof P.simbrief, sb_id_buf); }
static int sb_seq_seen = 0;
void sb_request() { set(dr_sbseq, get(dr_sbseq) + 1); sb_seq_seen = (int)get(dr_sbseq); sb_fetch(false); }
void fuel_request(double kg) {
  double tot = lb_set_fuel(kg);
  char m[128]; char n[24];
  snprintf(n, sizeof n, "%.0f", tot);
  snprintf(m, sizeof m, L(TX_ld_fuel_set), n);
  toast(L(TX_app_load), m, GL_check);
}

// ---- battery / clock -------------------------------------------------------------------------------------------------------
static double batt = 86;
static bool charg = false;
double battery() { return batt; }
bool charging() { return charg; }
static const int MDAYS[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
static const char *DAYS[7][3] = {{"воскресенье", "Sunday", "niedziela"}, {"понедельник", "Monday", "poniedziałek"}, {"вторник", "Tuesday", "wtorek"},
                                 {"среда", "Wednesday", "środa"}, {"четверг", "Thursday", "czwartek"}, {"пятница", "Friday", "piątek"}, {"суббота", "Saturday", "sobota"}};
static const char *MONTHS[12][3] = {{"января", "January", "stycznia"}, {"февраля", "February", "lutego"}, {"марта", "March", "marca"},
                                    {"апреля", "April", "kwietnia"}, {"мая", "May", "maja"}, {"июня", "June", "czerwca"}, {"июля", "July", "lipca"},
                                    {"августа", "August", "sierpnia"}, {"сентября", "September", "września"}, {"октября", "October", "października"},
                                    {"ноября", "November", "listopada"}, {"декабря", "December", "grudnia"}};
const char *L_day(int wd) { return DAYS[(wd % 7 + 7) % 7][lang()]; }
const char *L_month(int m) { return MONTHS[(m < 1 || m > 12) ? 0 : m - 1][lang()]; }
static int gYear = 2026;
void clock(int &hh, int &mm, char *longs, int nl, char *shorts, int ns) {
  double t = sim("sim/time/local_time_sec");
  hh = (int)floor(t / 3600) % 24; mm = (int)floor(t / 60) % 60;
  int year = gYear, doy = (int)sim("sim/time/local_date_days");
  bool leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
  int m = 1, d = doy + 1;
  while (m <= 12) { int md = MDAYS[m - 1] + ((m == 2 && leap) ? 1 : 0); if (d <= md) break; d -= md; m++; }
  if (m > 12) { m = 12; d = 31; }
  static const int tt[12] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
  int yy = m < 3 ? year - 1 : year;
  int wd = (yy + yy / 4 - yy / 100 + yy / 400 + tt[m - 1] + d) % 7;
  int l = lang();
  if (shorts) snprintf(shorts, ns, l == 1 ? "%02d/%02d/%d" : "%02d.%02d.%d", d, m, year);
  if (longs) {
    if (l == 1) snprintf(longs, nl, "%s, %s %d", L_day(wd), L_month(m), d);
    else snprintf(longs, nl, "%s, %d %s", L_day(wd), d, L_month(m));
  }
}

// ---- sounds / toasts -------------------------------------------------------------------------------------------------------
static int s_snd[6];
static const char *SND_N[6] = {"tap", "key", "notify", "error", "startup", "shutdown"};
void sound(const char *name) {
  if (!screen_visible() || P.volume <= 0.01) return;
  for (int i = 0; i < 6; i++) if (!strcmp(name, SND_N[i])) { snd::gain(s_snd[i], P.volume * 1000); snd::play(s_snd[i]); return; }
}
Toast TOASTS[3];
int TOAST_N = 0;
void toast(const char *title, const char *msg, int glyph) {
  if (TOAST_N == 3) { for (int i = 0; i < 2; i++) TOASTS[i] = TOASTS[i + 1]; TOAST_N = 2; }
  Toast &t = TOASTS[TOAST_N++];
  snprintf(t.title, sizeof t.title, "%s", title ? title : "");
  snprintf(t.msg, sizeof t.msg, "%s", msg ? msg : "");
  t.glyph = glyph; t.t = run_time();
  sound(glyph == GL_warn ? "error" : "notify");
  dirty();
}
static void toasts_age() {
  int j = 0;
  for (int i = 0; i < TOAST_N; i++) if (run_time() - TOASTS[i].t < 6) TOASTS[j++] = TOASTS[i];
  if (j != TOAST_N) { TOAST_N = j; dirty(); }
}
void toast_close(int i) { if (i < 0 || i >= TOAST_N) return; for (int k = i; k < TOAST_N - 1; k++) TOASTS[k] = TOASTS[k + 1]; TOAST_N--; dirty(); }

// ---- power / boot -----------------------------------------------------------------------------------------------------------
static DispState disp = DS_OFF;
static double disp_tm = 0;
static int last_power = 0;
DispState disp_state() { return disp; }
double disp_t() { return disp_tm; }
int power() { return (int)get(dr_power); }
bool locked() { return get(dr_locked) == 1; }
void unlock() { set(dr_locked, 0); sound("startup"); dirty(); }
void sleep() { set(dr_power, 2); }
void shutdown() { set(dr_power, 0); }
void signout() { set(dr_locked, 1); set_start_menu(0); dirty(); }
static double restart_at = -1;
void restart() { set(dr_power, 0); restart_at = run_time() + 3.0; }
static void power_logic(double dt) {
  int p = (int)get(dr_power);
  if (p != last_power) {
    if (p == 1 && last_power == 0) { disp = DS_BOOT; disp_tm = 0; set(dr_locked, 1); }
    else if (p == 1 && last_power == 2) disp = locked() ? DS_LOCK : DS_ON;
    else if (p == 0 && (disp == DS_ON || disp == DS_LOCK)) { disp = DS_SHUTDOWN; disp_tm = 0; sound("shutdown"); set(dr_locked, 1); }
    else if (p == 0) { disp = DS_OFF; set(dr_locked, 1); }
    else if (p == 2) disp = DS_OFF;
    last_power = p;
    dirty();
  }
  disp_tm += dt;
  if (disp == DS_BOOT) { if (disp_tm > 5.0) { if (P.autologin && locked() && !schook::slave) unlock(); disp = locked() ? DS_LOCK : DS_ON; } dirty(); }
  else if (disp == DS_SHUTDOWN) { if (disp_tm > 2.2) disp = DS_OFF; dirty(); }
  else if (disp == DS_LOCK && !locked()) disp = DS_ON;
  else if (disp == DS_ON && locked()) disp = DS_LOCK;
  if (p == 1 && disp == DS_OFF) { if (P.autologin && locked() && !schook::slave) unlock(); disp = locked() ? DS_LOCK : DS_ON; }
  set(dr_led, p == 1 ? 1 : (p == 2 ? ((int)floor(run_time()) % 4 == 0 ? 1 : 0) : 0));
  charg = get(d_bus27) > 20 || get(d_bus36) > 30;
  if (dt > 0) {
    if (charg) batt = fmin(100, batt + dt * 25 / 3600);
    else if (p == 1) batt -= dt * 12 / 3600;
    else if (p == 2) batt -= dt * 1 / 3600;
  }
  // shared cockpit crew: the host owns power and lock (its values arrive every frame)
  if (batt <= 0) { batt = 0; if (p != 0 && !schook::slave) set(dr_power, 0); }
  if (restart_at > 0 && run_time() >= restart_at) { restart_at = -1; if (!schook::slave) set(dr_power, 1); }
}

// ---- brightness (ambient sensor) ---------------------------------------------------------------------------------------------
static double amb_cache = 1, amb_t = -1;
static double ambient() {
  if (run_time() - amb_t < 0.5 && amb_t >= 0) return amb_cache;
  amb_t = run_time();
  double amb = fmax(0, fmin(1, (sim("sim/graphics/scenery/sun_pitch_degrees") + 6) / 18));
  double ck = sim("sim/cockpit/electrical/cockpit_lights");
  amb_cache = fmax(amb, 0.03 * fmax(0, fmin(1, ck)));
  return amb_cache;
}
static void brightness_update(double dt) {
  double before = brt_eff;
  if (get(dr_bauto) == 1) { double tg = 0.08 + 0.92 * pow(ambient(), 0.6); brt_eff += (tg - brt_eff) * fmin(1, dt / 2.5); }
  else brt_eff = get(dr_brt);
  if (fabs(brt_eff - before) > 0.004) dirty();
}
static void voice_apply() {
  if (fabs(P.callout - callout_written) > 0.001) { callout_written = P.callout; set(dr_vgain, P.callout); }
  int eff = P.voice;
  if (eff == 0 && lang() == 2) eff = 3;
  if (eff != voice_written) { voice_written = eff; set(dr_voice, eff); }
}

// ---- system ----------------------------------------------------------------------------------------------------------------
static double start_now = -1;
static int last_ipad = -1;
static void init() {
  const char *PF = "tu154b2/custom/efb_win/";
  char b[96];
  auto e = [&](const char *n) { snprintf(b, sizeof b, "%s%s", PF, n); return dr(b); };
  dr_shown = e("shown"); dr_power = e("power"); dr_locked = e("locked"); dr_orient = e("orient"); dr_lang = e("lang");
  dr_wp = e("wallpaper"); dr_accent = e("accent"); dr_dark = e("dark"); dr_brt = e("brightness"); dr_bauto = e("brightness_auto");
  dr_start = e("start"); dr_sbseq = e("simbrief_seq");
  for (int i = 0; i < 12; i++) {
    snprintf(b, sizeof b, "%swin_state[%d]", PF, i); dr_ws[i] = dr(b);
    snprintf(b, sizeof b, "%swin_z[%d]", PF, i); dr_wz[i] = dr(b);
    snprintf(b, sizeof b, "%swin_max[%d]", PF, i); dr_wm[i] = dr(b);
    snprintf(b, sizeof b, "%swin_tab[%d]", PF, i); dr_wt[i] = dr(b);
  }
  for (int i = 0; i < 48; i++) { snprintf(b, sizeof b, "%swin_rect[%d]", PF, i); dr_wr[i] = dr(b); }
  dr_fltno = dr("tu154b2/custom/card/flight_number"); dr_fltid = dr("tu154b2/custom/card/flight_id");
  set(dr("tu154b2/custom/efb_win/sp_flap_ld"), 45);   // createGlobalPropertyi default (efb_apps.lua)
  dr_popup = e("popup"); dr_rot = e("rot_anim"); dr_led = e("power_led"); dr_avt3d = e("eftab_3d");
  d_bus27 = dr("tu154b2/custom/elec/bus27_volt_left"); d_bus36 = dr("tu154b2/custom/elec/bus36_volt_left");
  dr_voice = dr("tu154b2/custom/lang/voice_lang"); dr_vgain = dr("tu154b2/custom/lang/voice_gain");
  ipad_en = dr("sim/custom/t154_efb/enabled");
  for (int i = 0; i < WPN; i++) {
    snprintf(wp_path[i], sizeof wp_path[i], "wallpapers/%s", WP[i].file);
    snprintf(wp_thumb[i], sizeof wp_thumb[i], "wallpapers/thumbs/%s", WP[i].file);
  }
  for (int i = 0; i < 6; i++) { snprintf(b, sizeof b, "Custom Module/efb_win/sounds/%s.wav", SND_N[i]); s_snd[i] = snd::load(b); }
  time_t tn = time(nullptr); struct tm *lt = localtime(&tn); if (lt) gYear = lt->tm_year + 1900;
  // created defaults (efb_win.lua:38-63)
  set(dr_shown, 1); set(dr_power, 0); set(dr_locked, 1); set(dr_wp, 1); set(dr_start, 0);
  for (int i = 0; i < 12; i++) { W_ST[i] = W_Z[i] = W_MAX[i] = 0; W_TAB[i] = 1; set(dr_wt[i], 1); }
  load_prefs();
  set(dr_lang, P.lang); set(dr_accent, P.accent); set(dr_dark, P.dark); set(dr_brt, P.brightness);
  set(dr_bauto, P.brt_auto == 1 ? 1 : 0); brt_eff = P.brightness; set(dr_orient, P.orient);
  P.callout = fmax(0, fmin(2, P.callout)); P.voice = (int)fmax(0, fmin(3, P.voice));
  snprintf(sb_id_buf, sizeof sb_id_buf, "%s", P.simbrief);
  { char s[8]; snprintf(s, sizeof s, "%s", P.fltno); if (!strcmp(s, "0")) s[0] = 0; set_flight_number(s); pref_dirty_t = -1; }
  for (int k = 0; k < WPN; k++) if (!strcmp(WP[k].file, "wp6_solid.png")) set(dr_wp, k + 1);   // unknown saved name -> Blue
  for (int k = 0; k < WPN; k++) if (!strcmp(WP[k].file, P.wallpaper)) set(dr_wp, k + 1);
  set(D_cabin_hidden, P.cabin ? 0 : 1);
  clicks::efb_set_pref_tablet(P.tablet);
  on_command_name("tu154b2/custom/efb_win/toggle", [](Phase ph, void *) { if (ph == BEGIN) set(dr_shown, get(dr_shown) == 1 ? 0 : 1); });
  on_command_name("tu154b2/custom/efb_win/unlock", [](Phase ph, void *) { if (ph == BEGIN) { if (get(dr_power) != 1) set(dr_power, 1); else unlock(); } });
  on_command_name("tu154b2/custom/efb_win/kb_release", [](Phase, void *) {});
}

static int last_orient_pref = -1;
static void update() {
  double now_t = run_time(), dt = frame_dt();
  if (start_now < 0) start_now = now_t;
  read_windows();
  power_logic(dt);
  voice_apply();
  brightness_update(dt);
  toasts_age();
  { const double h = P.cabin ? 0 : 1; if (get(D_cabin_hidden) != h) set(D_cabin_hidden, h); }   // keep the saved cabin choice over panel resets
  // slot 11 (xp154 Charts, removed there) is the native System study app (study.cpp, gfx/efb/apps_study.cpp)
  // rotate from the cockpit (clicks command) -> orient preference
  int o = (int)get(dr_orient);
  if (o != last_orient_pref) { if (last_orient_pref >= 0 && !schook::slave) prefv(P.orient, o); last_orient_pref = o; dirty(); }
  double r = get(dr_rot);
  if (fabs(r - o) > 0.001) set(dr_rot, r + (o > r ? 1 : -1) * fmin(fabs(o - r), dt / 0.6));
  if (get(dr_avt3d) != 0) set(dr_avt3d, 0);   // no Tablet in MSFS
  // 03/12 user: the old iPad EFB is removed (it could not be switched back): the laptop is the only tablet
  if (get(ipad_en) != 0) { set(ipad_en, 0); if (now_t - start_now > 2) set(dr_shown, 1); }
  last_ipad = 0;
  if (P.tablet != 1) { prefv(P.tablet, 1); clicks::efb_set_pref_tablet(1); }
  // shared cockpit: a fetch started by the other pilot
  int seq = (int)get(dr_sbseq);
  if (seq != sb_seq_seen) { sb_seq_seen = seq; sb_fetch(true); }
  if (pref_dirty_t > 0 && now_t > pref_dirty_t) { pref_dirty_t = -1; save_prefs(); }
}

T154_SYSTEM(efb_win, 280, init, update)

}  // namespace efb
}  // namespace t154
