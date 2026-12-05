// Tu-154M native, AVX: UNS-1 page helpers (uns_pages.lua UIH: T TR TC LB LBR PL PR PRI FLD num2 crs_deg hhmm hplus
// cons_txt latlon_txt ...). Internal to the uns_pages*.cpp / uns_sw*.cpp files.
#pragma once
#include "uns_ctx.h"

namespace t154 {
namespace avx {
namespace uns {

inline int slen(const char *s) { return (int)std::strlen(s); }
inline void T(View &v, int r, int c, const char *s, int col = C_G, bool sm = false) { V_put(v, r, c, s, col, sm); }
inline void TR(View &v, int r, const char *s, int col = C_G, bool sm = false, int e = 24) { V_put(v, r, e - slen(s) + 1, s, col, sm); }
inline void TC(View &v, int r, const char *s, int col = C_G, bool sm = false) { V_put(v, r, (24 - slen(s)) / 2 + 1, s, col, sm); }
inline void LB(View &v, int r, int c, const char *s) { V_put(v, r, c, s, C_W, true); }
inline void LBR(View &v, int r, const char *s, int e = 24) { TR(v, r, s, C_W, true, e); }
inline void PL(View &v, int r, const char *s, int col = C_W) { V_put(v, r, 1, F("%c%s", ARR_L, s), col); }
inline void PR(View &v, int r, const char *s, int col = C_W) { TR(v, r, F("%s%c", s, ARR_R), col); }
inline void PRI(View &v, int r, const char *s) { const char *x = F(" %s%c", s, ARR_R); V_put(v, r, 24 - slen(x) + 1, x, C_W, false, true); }
// data field: inverse box while the cursor is on it, showing the keyed characters
void FLD(View &v, int r, int c, const char *s, int col, const char *id, int w = 0, bool right = false);
inline const char *num2(int n) { return lpad(F("%d", n), 2); }
inline const char *crs_deg(double c) { return F("%s%c", fmt_crs(c), DEG); }
const char *hhmm(double sec);          // NIL -> "--:--"
const char *hplus(double min);
const char *cons_txt(const Cons &c);
const char *fmt_cons(const Cons &c, double ta);
const char *latlon_txt(double lat, double lon);
const char *sub_s(const char *s, int i, int j = -1);   // Lua s:sub(i, j) (1-based, j inclusive, negative from the end)
inline bool cur_is(const char *id) { return !UI.cur.empty() && UI.cur == id; }
inline bool has_cur() { return !UI.cur.empty(); }
bool is_digits(const char *s);
bool is_alpha4(const char *s);
// buf editing for +/- handlers
void buf_toggle_suffix(char a, char b, bool cycle_off);   // A -> B -> (off) / L <-> R
Wpt pos_wpt();                         // { id = "*PPOS*", lat = POS.lat, lon = POS.lon }
bool leg_data(const Wpt *a, const Wpt *b, double *crs, double *dist);
int fpl_wpt_list(int from, int *out, int max);   // flight plan lines (WPT) from `from` (0 = TO line or 1)
int fpl_rows(int *out, int max);
const char *fpl_eta_txt(int k, int ti);
bool fpl_wind_at(int k, double *wd, double *ws);   // uns_pages2.lua
const char *nav_status(int *col);
void nav_top(View &v, bool nxmode, bool notimes = false);
void nav_bottom(View &v, bool no_row11 = false);
void dim_inset_build(View &v);
void dim_inset_lsk(int r);
const Wpt *ref_pos(Wpt *tmp);
// waypoint confirmation (WPT INFO page)
void confirm_wpt(const Wpt *cands, int n, WptCb on_accept);
void ask_wpt(const char *entry, const Wpt &ref, WptCb on_accept);
void want_list(int kinds);
Hold *HD();                           // UI.ctx.hd (LN.hold or the page's own definition)
void hold_retrue(Hold *h);
void hold_open();
int item_hold_k(int k);                // FPL line k is an IT_HOLD of the current LN hold -> 1
extern const char *MON[12];
void def_reset();
// uns_sw.lua: software versions, S/W load, static test, screens drawn instead of a page, 1002 title style
bool sw_press_filter(const char *key);   // true = key consumed (load running, video mode, static test)
void sw_dim_build(View &v);              // ON/OFF DIM window of the active version
void sw_dim_lsk(int r);
bool sw_draw_screen(View &v);
void sw_post_build(View &v, const Page *p);
bool sw_title(View &v, const Page *p, bool msgs, bool flashing);
void sw_static_test();
void sw_reset_all();
void sw_tick(double dt);
const char *sw_other();
void s2_dim_build(View &v);              // uns_sw1002.lua
void s2_dim_lsk(int r);
bool fms_indep_mark();                   // uns_fms2.lua
const char *nav_status_short();          // uns_draw.lua
extern double FMC_BUS_DELAY;
typedef const char *(*NameFn)(const char *);
const char *rwy_short(const char *x);
void list_left(View &v, int sub, const char *label, const char *const *list, int n, NameFn fmt);
const char *pick(const char *const *list, int n, const char *b, NameFn nm = nullptr);
int proc_items(const char *kind, const char *icao, const char *name, const Wpt *start, double elev, const navdb::CifpLeg *const *legs, int nl, Item *out, int max);
int dbg_level();
void dbg_level_set(int l);
void dump_state(const char *reason);
extern int DBG_errors;
extern Str<96> DBG_last_error;
int fpl_rows(int *out, int max);

}  // namespace uns
}  // namespace avx
}  // namespace t154
