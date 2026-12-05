// Tu-154M native, AVX: UNS-1 FMS (xp154 main_panel/uns1/*) - shared model of the port.
// Lua -> C++ mapping:
//   * every Lua global state table (POS PWR UI MSGS FPL LN VN FUELD PERF TCOMP RDR POSBIAS TUNE) is a POD struct; the
//     per-FMS ones live in struct Fms (uns_fms2.lua INST[1..2]); the macros below address the ACTIVE FMS (FMS_ID),
//     fms_with() switches it exactly like uns_fms2.lua fms_enter.
//   * nil numbers = NaN (NIL / isnil / has), nil strings = "" (Str), nil tables = has_* flags.
//   * flight plan items are values in FPL.items[]; Lua table identity (LN.to_it == it) = the item's uid (unique, kept
//     by crossfill copies like uns_fms2.lua's deep copy memo). itp(uid) finds the item in the active plan or in the
//     ring of recently deleted items (Lua kept a removed item alive while LN referenced it).
//   * no allocation: fixed capacities (FPL 160 items, 100 pilot waypoints, 40 routes ...), text in fixed buffers.
#pragma once
#include "avx.h"
#include "navdb.h"
#include "uns_view.h"
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <cstdint>

namespace t154 {
namespace avx {
namespace uns {

// ---------------------------------------------------------------- nil / strings
static const double NIL = NAN;
inline bool isnil(double v) { return v != v; }
inline bool has(double v) { return v == v; }
inline double nz(double v, double d = 0) { return v == v ? v : d; }   // Lua (v or d)

// scratch formatting (ring of buffers, for building one CDU line; never kept)
const char *F(const char *fmt, ...);
inline bool streq(const char *a, const char *b) { return std::strcmp(a ? a : "", b ? b : "") == 0; }
inline bool starts(const char *s, const char *p) { return std::strncmp(s, p, std::strlen(p)) == 0; }

// ---------------------------------------------------------------- uns_util.lua
static const double R_NM = 3440.065, D2R = 3.14159265358979323846 / 180, R2D = 180 / 3.14159265358979323846;
static const double FT_PER_NM = 6076.12, G = 9.80665;
inline double norm360(double a) { a = lua_mod(a, 360); if (a < 0) a += 360; return a; }
inline double norm180(double a) { return lua_mod(a + 180, 360) - 180; }
inline double clamp(double v, double a, double b) { return v < a ? a : (v > b ? b : v); }
inline double roundn(double v, int n = 0) { double m = std::pow(10.0, n); return std::floor(v * m + 0.5) / m; }
double gc_dist(double lat1, double lon1, double lat2, double lon2);
double gc_brg(double lat1, double lon1, double lat2, double lon2);
void gc_dest(double lat, double lon, double brg, double dist, double *olat, double *olon);
void gc_xtk(double latA, double lonA, double latB, double lonB, double lat, double lon, double *xt, double *at, double *len);
bool gc_intersect(double lat1, double lon1, double b1, double lat2, double lon2, double b2, double *olat, double *olon);
inline void to_xy(double lat0, double lon0, double lat, double lon, double *x, double *y) {
  *x = norm180(lon - lon0) * 60 * std::cos(lat0 * D2R); *y = (lat - lat0) * 60;
}
inline void from_xy(double lat0, double lon0, double x, double y, double *lat, double *lon) {
  *lat = lat0 + y / 60; *lon = norm180(lon0 + x / (60 * std::cos(lat0 * D2R)));
}
double turn_radius(double gs_kt, double bank);
// formatting: results in the F() ring
const char *fmt_lat(double lat);
const char *fmt_lon(double lon);
const char *fmt_alt(double ft, double ta = NIL);
const char *fmt_crs(double c);
const char *fmt_time(double min);
const char *fmt_zulu(double sec);
const char *fmt_dist(double d);
const char *fmt_freq_vor(double f);
const char *lpad(const char *s, int n);
const char *rpad(const char *s, int n);
bool parse_latlon(const char *s, double *lat, double *lon);
double parse_alt(const char *s);   // NIL = invalid
double tonum(const char *s);       // Lua tonumber (NIL when not a number)
int split(const char *s, char sep, char out[][32], int max);
void trim(const char *s, char *out, int n);
void upper_nospace(const char *s, char *out, int n);

// ---------------------------------------------------------------- model types
struct Wpt {
  S16 id;
  S8 kind;        // FIX VOR NDB DME APT RWY PLT LL PBD COND
  Str<4> region;
  S8 apt;
  Str<40> name;
  double lat = 0, lon = 0, freq = NIL, elev = NIL, hdg = NIL, len = NIL;
  bool cf = false;      // leg_start point
  double d_ = 0;        // lookup sort distance
  bool valid() const { return !id.empty() || lat != 0 || lon != 0; }
};
struct Cons { char d = 0; double a1 = NIL, a2 = NIL; bool pilot = false; bool has() const { return d != 0; } };
struct Arc { bool has = false; Wpt c; double r = 0; char dir = 'R'; };
struct HoldDef { bool has = false; double inbd_mag = NIL, leg_nm = NIL, leg_min = NIL; char turn = 'R'; Str<4> term; bool pub = false; };
enum { IT_WPT, IT_DISC, IT_EOA, IT_HOLD };
struct Item {
  int uid = 0;
  uint8_t t = IT_WPT;
  Wpt w;
  S16 via;
  Cons alt;
  double spd = NIL;
  bool ovfly = false;
  S8 proc;             // ORIG RWYDEP SID STAR APP MAP DEST RWYARR
  Str<4> leg;          // ARINC path terminator
  Arc arc;
  HoldDef hold;        // procedural hold (HA / HF / HM)
  int hold_ref = 0;    // IT_HOLD: the LN hold's id
  bool faf = false, map = false;
  bool has_cond = false; double cond_alt = NIL;
  double crs = NIL;    // magnetic
  char tdir = 0;
  S16 label;
  bool arr = false, dep = false, icpt = false, skip = false, hold_done = false;
  S8 nav_id;
  double wind_dir = NIL, wind_spd = NIL;   // FPL winds (pages)
  double spd_pilot = NIL;
  Cons alt_chart;                          // TEMP COMP: charted constraint while compensated (uns_pages2.lua it.alt_chart)
  bool alt_pilot = false;
};
static const int MAXI = 160;

struct Turn { Wpt c; double r = 0; char dir = 'R'; int d = 1; double b1 = 0, sweep = 0, cout = 0; };
struct Pt { S16 id; double lat = 0, lon = 0; bool cf = false; int arc_n = 0; double arc[400]; };
struct Pvor { Wpt w; double crs = 0, crs_true = 0; bool inbound = true; };
struct Hold {
  int id = 0;
  Wpt fix;
  double inbd = 0, inbd_true = NIL, leg_nm = NIL, leg_min = NIL;
  char turn = 'R';
  S16 entry;           // AUTO DIRECT PARALLEL TEARDROP
  S16 entry_used;
  bool armed = false, active = false, exit = false, done = false, hgs_msg = false, pub = false;
  S8 phase;
  double R = NIL, L = NIL;
  int circuits = 0, force = 0;
  Str<4> term;
  double alt = NIL;
  int proc_it = 0;
};
struct DtoHold { bool has = false; double trk = 0, lat = 0, lon = 0, s = 0; };

struct Pos {
  bool valid = false; double lat = 0, lon = 0, alt = 0, gs = 0, trk = 0, trk_mag = 0, hdg_mag = 0, tas = 0, mach = 0, magvar = 0;
  double magvar_auto = 0;
  bool on_ground = true; double wind_dir = 0, wind_spd = 0, sat = 15, fob = 0, ff = 0, ffe[3] = {0, 0, 0}, ffs[3] = {0, 0, 0}, gw = 0, zulu = 0;
};
struct Pwr {
  bool on = false, has_power = false, user_off = false, accepted = false; double boot_t = 0; S8 state = "OFF";
  double off_z = NIL; S8 off_reason; S8 resume_kind; double off_time = NIL; double stby_z = NIL;
  bool swl = false;                     // S/W load in progress (uns_sw.lua PWR.swl ~= nil)
  S16 swl_from; bool hard_off = false;   // uns_sw.lua L.from, PWR.hard_off (1002 CONFIRM OFF)
  double swl_t = 0; S16 swl_to;
};
struct Settings {
  S16 hoppie_logon; S16 callsign; bool dl_enabled = false; double def_vs = 2500, def_fpa = 3.0; int debug = 1;
  double man_var = NIL, man_hdg = NIL; bool gps_desel = false; S16 simbrief_id;
  bool dual_sync = false; double disp_off = NIL; S16 sw;           // software version ("1000.3" / "1002.6")
  S16 sw_fail; bool mono = false;       // failed load (message at the next start), 1002 MONOCHROME
  double rnp_man = NIL;                 // 1002 NAV REF manual RNP
  bool mapd = false, temp_f = false, vmax = false; double spd_decel = NIL;   // 1002 MAP DISPLAY, PERF MENU, SPD LIM
  int spd_lim[2] = {0, 0}, spd_cstr[2] = {0, 0}, clb_lim[2] = {0, 0};      // {kt, ft}, 0 = nil
  int mfd_df[8] = {-1, -1, -1, -1, -1, -1, -1, -1};
  bool kg = true;                       // fuel units (pages)
  int ta = 18000;
  int tune_pre[2][4] = {{121500, 118000, 122800, 121600}, {121500, 123450, 122800, 121900}};   // TUNE presets (uns_tune.lua SETTINGS.tune)
  int tune_rcl[2] = {0, 0}; int tune_last = 0;
};
struct Radio { double nav1 = 0, nav2 = 0, adf1 = 0, adf2 = 0, com1 = 0, com2 = 0, xpdr = 0; };
struct Ap { bool sns = false; double roll_mode = 0; };
struct Msg { Str<28> text; int lvl = 1; bool new_ = true; double t = 0; int seq = 0; };

struct Dep { S8 rwy; S16 sid; S16 trans; };
struct ArrP { S16 star; S16 trans; S16 app; S16 apptrans; S8 rwy; };
struct Fpl {
  int n = 0; Item items[MAXI];
  bool has_orig = false, has_dest = false; Wpt orig, dest;
  Dep dep; ArrP arr; double ta = 18000; int ver = 0; double crz = NIL; S16 flt_id;
};
struct Ln {
  S8 mode = "NONE";
  int to_it = 0, fr_it = 0; bool has_fr_pt = false; Pt fr_pt;
  bool linked = false, valid = false;
  double xtk = 0, dtk = 0, dtk_true = 0, atk = 0, leg_len = 0, dist_to = 0, ete = 0, lead = 0, roll = 0, ff = 0, icpt = 0;
  bool has_turn = false; Turn turn;
  double offset = 0; char dto_dir = 0;
  double hdg_sel = NIL; char hdg_dir = 0;
  bool has_pvor = false; Pvor pvor;
  bool has_hold = false; Hold hold;
  int appr = 0; double fs = 5; bool dr = false; double dr_trk = NIL; double last_seq_t = 0; bool msg_unlinked = false;
  double in_lead = 0; DtoHold dto_hold; bool dto_big = false, dto_live = false; double dto_redraw = 0, relink_t = 0;
  double trk_rate = NIL, trk_prev = NIL, last_dt = 0;
  int icpt_it = 0; double icpt_ray = NIL; bool icpt_ok = false, hdg_icpt = false, noicpt_msg = false, icpt_done = false;
  int ovfly_dct = 0, rf_msg = 0, alert_msg = 0; char fs_man = 0; bool appr_missed = false, appr_aval_msg = false;
};
struct VEnt { int it = 0; double off = 0, alt = NIL, fill = NIL, vsr = NIL; bool auto_ = false; };
struct VProf { double d = 0; S16 id; Cons c; double alt = NIL; int k = 0; };
struct Vn {
  bool active = false; int tgt_it = 0; bool has_tgt = false; Wpt tgt; double tgt_alt = NIL, manual = NIL, offset = 0, fpa = 3.0, tgt_vs = -2500;
  bool use_vs = false; double vdev = 0, vs_req = 0, tod = -1, dist = -1;
  bool vto = false; double vto_lat = 0, vto_lon = 0, vto_alt = 0, vto_d0 = 0;
  bool tod_msg = false, tod2_msg = false; int wpt_msg = 0; S8 phase = "CRZ"; S16 mode = "INACTIVE";
  double max_fpa = 6.0;
  int n_user = 0; VEnt user[9];
  int n_list = 0; VEnt list[9];
  bool has_to_e = false; VEnt to_e;
  double vs_set = NIL, lock_fpa = NIL, cur_fpa = NIL;
  int n_prof = 0; VProf profile[120];
};
struct Fueld {
  double bow = 55300, pax = 0, pax_wt = 80, cargo = 0, alt_f = 0, hold_f = 0, extra = 0; bool init = false; double start_fob = NIL, zulu_off = 0;
  double ff_man[3] = {NIL, NIL, NIL}; double zfw_man = NIL; bool fob_conf = false; double fob_man = NIL; double res = NIL;
  double taxi = NIL; bool by_tank = false;   // FUEL ENTRY BY TANK (uns_pages2.lua)
  double v1 = NIL, vr = NIL, v2 = NIL, vref = NIL, toepr = NIL, mctepr = NIL;   // 1002 MAN PERF (FUELD.vspd)
};
struct Perf {
  double used = 0, eta_dest = NIL, ete_dest = NIL, fuel_dest = NIL, dist_dest = NIL, endur = NIL, range = NIL, airborne_t = 0;
  bool landed = false; double flight_time = 0, block_start = NIL;
  double dr_t = 0; bool posunc = false, varw = false, dbchk = false;
  double used_e[3] = {0, 0, 0}, ff_zero[3] = {0, 0, 0}; bool ff_fail[3] = {false, false, false};
  double gw = 0, lw = NIL, esad = 0, takeoff_z = NIL, takeoff_fuel = NIL, land_z = NIL, trip_fuel = NIL;
};


// ---------------------------------------------------------------- UI (uns_pages.lua UI)
struct StackE { S16 page; int sub = 1; };
struct ListRet { bool has = false; S16 page; int sub = 1; S16 cur; };
struct Ui {
  S16 page = "INIT"; int sub = 1; S16 cur; Str<32> buf; int nstack = 0; StackE stack[12];
  Str<28> err; double err_t = 0; bool dim_inset = false;
  int del_armed = 0;              // armed DEL line (0 = nil)
  ListRet list_ret;
};

// ---------------------------------------------------------------- FMS context (uns_fms2.lua INST)
struct Ctx;   // page context (uns_pages*.lua UI.ctx), uns_ctx.h
struct Fms {
  Pos pos; Pwr pwr; Ui ui; int nmsgs = 0; Msg msgs[4]; Fpl fpl; Ln ln; Vn vn; Fueld fueld; Perf perf;
  D u_power, u_brt, u_msg;
  Ctx *ctx;
  struct Extra *x;   // TCOMP RDR POSBIAS TUNE (uns_ctx.h)
};
extern Fms *CUR;        // the active FMS
extern int FMS_ID;
#define POS (CUR->pos)
#define PWR (CUR->pwr)
#define UI (CUR->ui)
#define FPL (CUR->fpl)
#define LN (CUR->ln)
#define VN (CUR->vn)
#define FUELD (CUR->fueld)
#define PERF (CUR->perf)
#define CTX (*CUR->ctx)
Fms &fms_inst(int id);
void fms_enter(int id);
struct FmsWith { int prev; explicit FmsWith(int id) : prev(FMS_ID) { fms_enter(id); } ~FmsWith() { fms_enter(prev); } };
extern bool FMS2_ON;
extern Settings SETTINGS;
extern Radio RADIO;
extern Ap AP;

// ---------------------------------------------------------------- items
Item *itp(int uid);                    // the item (active plan, else recently deleted), never null
int new_uid();
int fpl_index(int uid);                // 1-based, 0 = nil
inline Item &IT(int k) { return FPL.items[k - 1]; }   // 1-based like Lua
Item item_wpt(const Wpt &w);
Item item_disc(const char *label = "*NO LINK*");
void fpl_insert(int pos, const Item &it);   // table.insert(FPL.items, pos, it)
void fpl_remove(int pos);                   // table.remove (graveyard copy)
int fpl_count_wpts();

// ---------------------------------------------------------------- debug (uns_debug.lua)
void dlog(int level, const char *fmt, ...);
void dbg_set(int i, double v);
void dbg_flush();
extern int DBG_seq;

// ---------------------------------------------------------------- nav (uns_navdb.lua glue over navdb.h)
void navdb_tick();
bool get_airport(const char *icao, Wpt *out);
int lookup_ident(const char *id, const double *rlat, const double *rlon, const char *region, Wpt *out, int max);
bool find_wpt(const char *id, const double *rlat, const double *rlon, const char *region, Wpt *out, Wpt *list = nullptr, int *nlist = nullptr, int max = 0);
int nearest_list(double lat, double lon, const int *kinds, int nk, double radius_nm, int max, Wpt *out);
int airway_path(const char *name, const Wpt &a, const char *b, Wpt *out, int max, const char **err);
int airways_at(const char *id, const char **out, int max);
bool get_runway(const char *icao, const char *rw, navdb::CifpRwy **out);
int runway_list(const char *icao, const char **out, int max);
const char *app_name(const char *id);
int procs_for(const char *icao, int kind, const char *rw, const char **out, int max);
int proc_runways(const char *icao, int kind, const char *name, const char **out, int max);   // -1 = nil (all)
bool rwy_ok(const char *const *list, int n, const char *rw);
int proc_transitions(const char *icao, int kind, const char *name, const char **out, int max);
int proc_legs(const char *icao, int kind, const char *name, const char *rw, const char *trans, const navdb::CifpLeg **out, int max);
const navdb::Hold *published_hold(const char *id, const char *region);
bool cifp_pending(const char *icao);   // CIFP file still loading (async; xp154 loaded it synchronously)
extern struct PilotDb { int n = 0; Wpt w[100]; } PILOT;
Wpt *pilot_find(const char *id);

// ---------------------------------------------------------------- fpl (uns_fpl.lua)
void fpl_changed(const char *reason);
double magvar_at(double lat, double lon);
double cf_true(const Item *it);
Wpt leg_start(const Item *it, const Wpt &A);
double turn_delta(double cin, double cout, const Item *it);
void turn_rollout(double lat, double lon, double trk, double tgt, int d, double gs, double bank, double tas, double wdir, double wspd, double *olat, double *olon);
const char *cf_entry(const Item *it, double lat, double lon, double trk, double gs, double *d);
bool is_hdg_leg(const char *leg);
const char *leg_label(const Item *it, const char *deg);
bool is_floating(const Item *it);
bool icpt_line(const Item *list, int n, int i, Wpt *N, double *lc, bool *before);
bool icpt_point(const Item *list, int n, int i, double lat, double lon, double ray, double *olat, double *olon);
bool make_wpt_from_entry(const char *s, const Wpt *ref, Wpt *out, Wpt *cands, int *ncands, const char **err, int *at_index = nullptr);
void fpl_delete(int pos);
void fpl_delete_range(int a, int b);
void fpl_clear();
void set_origin(const Wpt &apt);
void set_dest(const Wpt &apt);
int dest_index();
int insert_airway(int pos, const char *awy, const char *exit_id, const char **err);
bool load_departure(const char *rw, const char *sid, const char *trans, const char **err);
bool load_arrival(const char *star, const char *strans, const char *app, const char *atrans, const char *rw, const char **err);
void save_request();
void save_tick(double dt);
void save_now();
void load_saved();
bool store_route(const char *name);
bool copy_route(const char *name, const char **err);
struct Route { S16 name; int n = 0; Wpt w[100]; S16 via[100]; };
extern struct Routes { int n = 0; Route r[40]; } ROUTES;

// ---------------------------------------------------------------- lnav (uns_lnav.lua)
static const double BANK = 22;
double absu_inv(double b);
void flyby_geom(double d_abs, double R, double avail_in, double len_out, double *lead, double *r, bool *big);
void flyby_geom_wind(double d_abs, double cin, double cout, double gs, double bank, double avail_in, double len_out, double *lead, double *r, bool *big, double *Ru);
double turn_gs(double cin, double cout, double gs);
int to_index();
int fr_index();
int next_wpt(int i, int *blk = nullptr);
void hold_item_remove(int hold_id);    // -1 = every (HOLD) line
bool hold_item_insert(const Hold &h);
int prev_wpt_index(int i);
void lnav_set_leg_item(int fr_uid, int to_uid, const char *why);
void lnav_set_leg_pt(const Pt *fr, int to_uid, const char *why);
bool lnav_autolink(const char *why);
void lnav_fpl_changed();
struct DtoPath { int n = 0; double pts[400]; double tlat = 0, tlon = 0; int dir = 0; double straight = NIL; };
void dto_path(double lat0, double lon0, double trk, const Wpt &w, double R, int dir, bool wind, DtoPath *res);
void lnav_dto(int uid, char dir);
void lnav_dto_new(const Wpt &w, char dir);
void lnav_cmd_hdg(double hdg, char dir);
bool lnav_hdg_icpt_possible(double hdg_mag);
void lnav_set_icpt(bool on);
void lnav_cancel_hdg();
void lnav_pvor(const Wpt &w, double crs_mag, bool inbound);
void lnav_cancel_pvor();
void lnav_set_offset(double nm);
void arm_hold(Hold h);
void cancel_hold(bool silent);
void exit_hold();
const char *lnav_hold_entry(const Hold *h, double *trk);
void hold_dims(double inbd_true, double leg_nm, double leg_min, double gs, double *R, double *L);
void lnav_update(double dt);
void lnav_outputs();
bool appr_type_ok();
double appr_eoa_dist();
bool lnav_appr_avail();
bool lnav_arm_appr();
bool lnav_act_appr();
bool lnav_missed_appr(const char **err);
void appr_update();

// ---------------------------------------------------------------- vnav / perf (uns_vnav.lua)
double dist_along_to(int k);
double dist_to_dest();
int vnav_list(VEnt *l);
double vwpt_dist(const VEnt &e);
inline double e_alt(const VEnt &e) { return has(e.alt) ? e.alt : e.fill; }
void vnav_set_manual(int it, double alt, double offset);
void vnav_cancel(const char *why);
bool vnav_set_tgt_vs(double vs, const char **err);
bool vnav_vto(int n, const char **err);
void vnav_update(double dt);
void vnav_outputs();
void vnav_build_profile();
void perf_update(double dt);

// ---------------------------------------------------------------- pages / messages (uns_pages*.lua)
void msg_add(const char *text, int lvl = 1);
int msg_new_count();
bool msg_is_dl(const Msg &m);
bool msg_flashing();
bool msg_blink_on();
void flash(const char *text);
void goto_page(const char *name, int sub = 1, bool keep = false);
void go_back();
void set_cursor(const char *id);
void press(const char *key);
enum { FE_HAS, FE_ENTER, FE_PM };
struct Page {
  const char *name;
  int (*n)();                                   // null = 1
  void (*build)(View &v, int sub);
  void (*lsk)(char side, int row, int sub);     // side 'L' / 'R', row 1..5
  void (*open)();
  const char *menu;                             // MENU key target page
  void (*menu_fn)();
  void (*prevnext)(int d);
  bool (*on_list)();
  void (*enter)();                              // ENTER with no field selected
  void (*close)();
  // data fields (Lua p.fields[id]): FE_HAS -> 1/0; FE_ENTER -> 1 accepted / 0 rejected (*err) / -1 no such field;
  // FE_PM -> 1 handled / -1 no +/- handler
  int (*field)(const char *id, int op, const char *buf, const char **err);
};
const Page *page_find(const char *name);
void pages_register(const Page *p);     // PAGES[name] = p (later registration replaces: uns_sw page sets)
void pages_register_1002(const Page *p);  // PAGES_1002[name] = p (SCN 1002.6 set, active while SW_NEW())
const Page *page_find_1002(const char *name);
const Page *page_find_base(const char *name);   // PAGES_BASE
bool page_is_1002(const Page *p);        // Lua p.sw1002
bool dl_unread();                        // DL.inbox has a new uplink (NVU SOURCE lamp)

// ---------------------------------------------------------------- per-FMS frame (uns1.lua)
void uns_frame(double dt);
void build_cdu_view(View &v);
extern double SIM_RUN_TIME;   // os.clock replacement (sim run time, s)
double os_clock();

// software version (uns_sw.lua)
bool SW_NEW();
const char *sw_ver();
const char *sw_acft();

}  // namespace uns
}  // namespace avx
}  // namespace t154
