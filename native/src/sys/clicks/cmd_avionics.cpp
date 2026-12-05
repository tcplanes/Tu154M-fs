// Tu-154M native, CLICKS: avionics bezel commands created by the xp154 SASL modules, 1:1.
//   main_panel/uns1/uns1.lua     tu154b2/custom/uns/<key>, uns2/<key>, popup toggles, nav_src_toggle, key animation,
//                                nav source guard
//   uns_fms/uns_core.lua         tu154/uns/key/<KEY>, tu154/uns2/key/<KEY> (cockpit v1 UNS screen)
//   main_panel/uns1/uns_mfd.lua  tu154b2/custom/mfd/<key> (mfd_key_base), key animation, power / self test gate
//   main_panel/kav485.lua        tu154b2/custom/kav/* + the push / select timers of its update()
//   main_panel/wxr_kav.lua       tu154b2/custom/wxr/*
//   efb_win/efb_win.lua          tu154b2/custom/efb_win/{holder_toggle, power, rotate, popup_toggle, ipad_toggle}
// The FMS itself (what a UNS key does on the CDU pages) is the UNS stream: keys go into uns_key_queue (fms_press).
#include "clicks.h"
#include "clicks_state.h"
#include "../../core/sc_hooks.h"
#include <cmath>
#include <cstring>
#include <cstdint>
#include <cstdio>

namespace t154 {
namespace clicks {

#define HND(name) static void name(Phase phase, double duration, void *ud)
#define UNUSED (void)duration; (void)ud

static D a_show_gns;
static double lua_mod(double a, double b) { return a - std::floor(a / b) * b; }

// ================================================ UNS-1 keys (uns1.lua) ===============================================
static const char *KEYS[63];
static char key_names[63][12];
static void build_keys() {
  int n = 0;
  for (int i = 0; i <= 9; i++) { key_names[n][0] = 0; strcpy(key_names[n], "key_0"); key_names[n][4] = (char)('0' + i); n++; }
  for (int i = 0; i < 26; i++) { strcpy(key_names[n], "key_A"); key_names[n][4] = (char)('A' + i); n++; }
  for (int i = 0; i < 5; i++) { strcpy(key_names[36 + i], "lsk_l1"); key_names[36 + i][5] = (char)('1' + i); }
  for (int i = 0; i < 5; i++) { strcpy(key_names[41 + i], "lsk_r1"); key_names[41 + i][5] = (char)('1' + i); }
  // xp154: KEYS[36 + i] and KEYS[41 + i] for i = 0..4 -> 36..45; F1 / F2 overwrite 46..57 (KEYS[45 + i], i = 1..6)
  const char *F1[] = {"data", "nav", "vnav", "dto", "list", "prev"};
  const char *F2[] = {"fuel", "fpl", "perf", "tune", "menu", "next"};
  for (int i = 1; i <= 6; i++) { strcpy(key_names[45 + i], F1[i - 1]); strcpy(key_names[51 + i], F2[i - 1]); }
  strcpy(key_names[58], "back"); strcpy(key_names[59], "msg"); strcpy(key_names[60], "pwr_dim");
  strcpy(key_names[61], "plus_minus"); strcpy(key_names[62], "enter");
  for (int i = 0; i < 63; i++) KEYS[i] = key_names[i];
}
static int key_index(const char *name) {
  for (int i = 0; i < 63; i++) if (strcmp(KEYS[i], name) == 0) return i;
  return -1;
}

static UnsKey QK[64];
static int nQK = 0;
int uns_key_queue(const UnsKey **out) { *out = QK; return nQK; }
void uns_key_consume(int n) {
  if (n >= nQK) { nQK = 0; return; }
  for (int i = n; i < nQK; i++) QK[i - n] = QK[i];
  nQK -= n;
}
static void fms_press(int unit, const char *name, int v1) {
  if (nQK >= 64) uns_key_consume(1);   // oldest key dropped (the UNS stream reads every frame)
  UnsKey &k = QK[nQK++];
  k.unit = unit; k.v1 = v1;
  strncpy(k.name, name, sizeof(k.name) - 1); k.name[sizeof(k.name) - 1] = 0;
}

static const double KEY_MIN_DOWN = 0.12;
struct UnsUnit {
  double anim[63], hold_min[63];   // hold_min 0 = nil
  bool held[63];
  DA key_anim;
  D popup;
};
static UnsUnit U1, U2;
static D u_nav_src, u_nav_src_cap;
static double nav_src_last = -1;   // xp154 false
static const bool FMS2_ON = true;  // Tu-154M (uns_fms2.lua: sw_acft() == "M")

static void key_press(int unit, const char *name) {
  if (get(a_show_gns) != 4) return;
  if (unit == 2 && !FMS2_ON) return;
  int i = key_index(name);
  UnsUnit &u = unit == 2 ? U2 : U1;
  if (i >= 0) u.hold_min[i] = KEY_MIN_DOWN;
  if (participant()) return;   // the host processes it (CrewSC relays the command)
  fms_press(unit, name, 0);
}
struct UnsKeyUd { int unit; int idx; const char *name; };
static UnsKeyUd KUD[2][63];
static UnsKeyUd KBD[2][3];
HND(uns_key) {
  (void)duration;
  UnsKeyUd *k = (UnsKeyUd *)ud;
  UnsUnit &u = k->unit == 2 ? U2 : U1;
  if (phase == 0) { key_press(k->unit, k->name); u.held[k->idx] = true; }
  else if (phase == 2) u.held[k->idx] = false;
}
HND(uns_kbd) {   // slash / dot / minus (popup keyboard)
  (void)duration;
  UnsKeyUd *k = (UnsKeyUd *)ud;
  if (phase == 0) key_press(k->unit, k->name);
}
HND(uns_popup) {
  (void)duration;
  UnsUnit *u = (UnsUnit *)ud;
  if (phase == 0) set(u->popup, 1 - get(u->popup));
}
HND(uns_nav_src_toggle) {
  UNUSED;
  if (phase == 0) { set(u_nav_src, 1 - get(u_nav_src)); nav_src_last = get(u_nav_src); }
}
// uns_core.lua (v1): tu154/uns/key/<KEY>, tu154/uns2/key/<KEY> -> core.key(k, u) at BEGIN
struct V1Ud { int unit; char name[8]; };
static V1Ud V1K[2][72];   // 17 + 26 + 10 + 12 = 65 keys (64 overflowed into key_names: key 1 broke)
HND(uns_v1_key) {
  (void)duration;
  V1Ud *k = (V1Ud *)ud;
  if (phase == 0) fms_press(k->unit, k->name, 1);
}

static void anim_unit(UnsUnit &u, double dt, bool on) {
  if (u.key_anim == DA_COUNT) return;
  for (int i = 0; i < 63; i++) {
    double hm = u.hold_min[i];
    if (hm > 0) { hm -= dt; if (hm <= 0) hm = 0; u.hold_min[i] = hm; }
    if (on && (u.held[i] || hm > 0)) {
      if (u.anim[i] < 1) u.anim[i] = std::fmin(1, u.anim[i] + dt * 25);
    } else if (u.anim[i] > 0) u.anim[i] = std::fmax(0, u.anim[i] - dt * 12);
    seta(u.key_anim, i, u.anim[i]);
  }
}
static void uns_update(double dt) {
  if (dt <= 0) dt = 0;
  if (FMS2_ON) {
    // navigation source selector: guard closed (cap 0) -> a manipulator write is undone
    double ns = get(u_nav_src);
    if (get(u_nav_src_cap) == 0 && nav_src_last >= 0 && ns != nav_src_last && !participant()) {
      set(u_nav_src, nav_src_last);
      ns = nav_src_last;
    }
    nav_src_last = ns;
  }
  bool on = get(a_show_gns) == 4;
  anim_unit(U1, dt, on);
  if (FMS2_ON) anim_unit(U2, dt, on);
}
static void uns_init() {
  a_show_gns = dref("tu154b2/custom/anim/show_gns");
  build_keys();
  memset(&U1, 0, sizeof U1); memset(&U2, 0, sizeof U2);
  U1.key_anim = darr("tu154b2/custom/uns/key_anim");
  U2.key_anim = darr("tu154b2/custom/uns2/key_anim");
  U1.popup = dref("tu154b2/custom/uns/popup");
  U2.popup = dref("tu154b2/custom/uns2/popup");
  u_nav_src = dref("tu154b2/custom/uns/nav_src");
  u_nav_src_cap = dref("tu154b2/custom/uns/nav_src_cap");
  nav_src_last = -1;
  nQK = 0;
  static char names[2][63][32];
  for (int u = 0; u < 2; u++) {
    const char *pfx = u == 0 ? "tu154b2/custom/uns/" : "tu154b2/custom/uns2/";
    for (int i = 0; i < 63; i++) {
      KUD[u][i] = {u + 1, i, KEYS[i]};
      strcpy(names[u][i], pfx); strcat(names[u][i], KEYS[i]);
      cmd(names[u][i], uns_key, &KUD[u][i]);
      note(names[u][i], "cmd", u == 0 ? "sasl/Custom Module/main_panel/uns1/uns1.lua:152" : "sasl/Custom Module/main_panel/uns1/uns1.lua:192");
    }
    static const char *KB[3] = {"slash", "dot", "minus"};
    static char kbn[2][3][32];
    for (int j = 0; j < 3; j++) {
      KBD[u][j] = {u + 1, -1, KB[j]};
      strcpy(kbn[u][j], pfx); strcat(kbn[u][j], KB[j]);
      cmd(kbn[u][j], uns_kbd, &KBD[u][j]);
      note(kbn[u][j], "cmd", "sasl/Custom Module/main_panel/uns1/uns1.lua:146");
    }
  }
  cmd("tu154b2/custom/uns/popup_toggle", uns_popup, &U1);
  note("tu154b2/custom/uns/popup_toggle", "cmd", "sasl/Custom Module/main_panel/uns1/uns1.lua:160");
  cmd("tu154b2/custom/uns2/popup_toggle", uns_popup, &U2);
  note("tu154b2/custom/uns2/popup_toggle", "cmd", "sasl/Custom Module/main_panel/uns1/uns1.lua:199");
  cmd("tu154b2/custom/uns/nav_src_toggle", uns_nav_src_toggle);
  note("tu154b2/custom/uns/nav_src_toggle", "cmd", "sasl/Custom Module/main_panel/uns1/uns1.lua:202");
  note("tu154b2/custom/uns/nav_src", "guard", "sasl/Custom Module/main_panel/uns1/uns1.lua:428 (nav_src_cap 0 undoes a change)");
  note("tu154b2/custom/uns/key_anim", "anim", "sasl/Custom Module/main_panel/uns1/uns1.lua:456");
  note("tu154b2/custom/uns2/key_anim", "anim", "sasl/Custom Module/main_panel/uns1/uns1.lua:466");
  // v1 (uns_core.lua core.KEYS)
  static const char *V1[] = {"DATA", "NAV", "VNAV", "DTO", "LIST", "PREV", "HOLD", "FPL", "PERF", "TUNE", "MENU", "NEXT",
                             "BACK", "DEL", "DOT", "SLASH", "ENTER"};
  static char v1n[2][72][32];
  for (int u = 0; u < 2; u++) {
    int n = 0;
    auto add = [&](const char *k) {
      V1Ud &x = V1K[u][n];
      x.unit = u + 1;
      strncpy(x.name, k, 7); x.name[7] = 0;
      strcpy(v1n[u][n], u == 0 ? "tu154/uns/key/" : "tu154/uns2/key/"); strcat(v1n[u][n], k);
      cmd(v1n[u][n], uns_v1_key, &x);
      note(v1n[u][n], "cmd", "sasl/Custom Module/uns_fms/uns_core.lua:3782");
      n++;
    };
    for (const char *k : V1) add(k);
    char b[3] = {0, 0, 0};
    for (char c = 'A'; c <= 'Z'; c++) { b[0] = c; add(b); }
    for (char c = '0'; c <= '9'; c++) { b[0] = c; add(b); }
    for (int k = 1; k <= 6; k++) { b[0] = 'L'; b[1] = (char)('0' + k); add(b); b[0] = 'R'; add(b); }
    b[1] = 0;
  }
}
CLICKS_PART(cmd_uns, 300, uns_init, uns_update)

// ================================================ MFD-640 (uns_mfd.lua) ===============================================
static MfdState M;
MfdState &mfd_state() { return M; }
// shared cockpit: the MFD-640 state (page, menu, power-up test, options) follows the host; the hook pointers at the end stay
static struct MfdBlob { MfdBlob() { schook::blob_add("mfd_state", &M, (int)((char *)&M.step_plan - (char *)&M)); } } g_mfd_blob;
const double MFD_BOOT_END = 10.5 * 1.8;
const int MFD_MENU_N = 16;
const int MFD_RANGES_N = 7;
static const int DF_N = 24;
static const int DF_DEFAULT[8] = {0, 1, 3, 6, 4, 7, 8, 9};   // UTC ETA SAT ISA OAT TGT VSR TODV in DF_ORDER
static D m_power, m_brt, m_wxi, m_pop, m_rng, m_arc, m_wx, m_terr, m_traf, m_bus, m_gps, w_kav_mode, w_range;
static const char *MFD_KEYS[17] = {"left_1", "left_2", "left_3", "left_4", "wx", "terr", "traf", "nav", "arc_360",
                                   "ext", "menu", "sel", "up", "down", "test", "dim", "bright"};
static const char *const MKA = "tu154b2/custom/mfd/key_anim";   // 17 elements (arr_set: generated size is 1)
static double mk_anim[17], mk_min[17], mk_held[17];   // mk_held < 0 = nil
static const double MKEY_MIN_DOWN = 0.12, MKEY_MAX_HOLD = 3.0;

static bool booted() { return M.boot >= MFD_BOOT_END && M.boot_ack; }
static bool fms_dual() { return M.fms_dual ? M.fms_dual() : true; }
static void step_plan(int d) { if (M.step_plan) M.step_plan(d); }
static void plan_reset() { if (M.plan_reset) M.plan_reset(); }
static void soft(int n) {
  int p = M.page;
  if (p == MFD_MAP) {
    if (n == 1) { M.inset = !M.inset; M.vsd = false; }
    else if (n == 2) { if (fms_dual()) { M.src = M.src == 2 ? 1 : 2; plan_reset(); } }
    else if (n == 3) { bool o = !(M.apt || M.vor || M.ndb); M.apt = M.vor = M.ndb = o; }
    else if (n == 4) { M.page = MFD_PLAN; plan_reset(); step_plan(0); }
  } else if (p == MFD_PLAN) {
    if (n == 1) M.page = MFD_MAP;
    else if (n == 2) M.page = MFD_FPL;
    else if (n == 3) step_plan(-1);
    else if (n == 4) step_plan(1);
  } else if (p == MFD_FPL) {
    if (n == 1) M.page = MFD_MAP;
    else if (n == 2) { M.page = MFD_PLAN; step_plan(0); }
  }
}
static void menu_sel(int cur) {
  switch (cur) {
    case 1: { double b = get(m_brt) + 0.1; if (b > 1.001) b = 0.2; set(m_brt, b); break; }
    case 2: { double b = M.terr_brt + 0.1; if (b > 1.001) b = 0.2; M.terr_brt = b; break; }
    case 3: M.curves = !M.curves; break;
    case 4: M.holds = !M.holds; break;
    case 5: M.rings = !M.rings; break;
    case 6: M.wind = !M.wind; break;
    case 7: M.apt = !M.apt; break;
    case 8: M.vor = !M.vor; break;
    case 9: M.ndb = !M.ndb; break;
    case 10: M.cons = !M.cons; break;
    case 11: M.tfc = (M.tfc + 1) % 3; break;   // NORM -> ABOVE -> BELOW -> NORM
    case 12: M.inset = !M.inset; break;
    case 13: M.dfmenu = true; M.dfcur = 1; M.dfedit = false; break;
    case 14: M.tr_pred = !M.tr_pred; break;
    case 15: M.tr_aural = !M.tr_aural; break;
    case 16: M.menu = false; break;
  }
}
static void wxr_range(int d);
static void mfd_key_base(const char *k) {
  if (get(a_show_gns) != 4) return;
  if (participant()) return;
  if (!strcmp(k, "dim")) { set(m_brt, clampd(get(m_brt) - 0.08, 0.1, 1)); return; }
  if (!strcmp(k, "bright")) { set(m_brt, clampd(get(m_brt) + 0.08, 0.1, 1)); return; }
  if (!M.on || M.boot < MFD_BOOT_END) return;
  if (!M.boot_ack) { M.boot_ack = true; return; }
  if (!strcmp(k, "test")) { M.test_t = 6; return; }
  if (M.test_t > 0) M.test_t = 0;
  if (!strcmp(k, "menu")) { M.menu = !M.menu; M.cur = 1; M.dfmenu = false; M.dfedit = false; return; }
  bool up = !strcmp(k, "up"), down = !strcmp(k, "down"), sel = !strcmp(k, "sel");
  if (M.menu && M.dfmenu) {
    const int NROW = 10;
    if (M.dfedit) {
      int slot = M.dfcur;   // 1..8
      int pos = M.df[slot - 1] + 1;
      if (up) pos = pos > 1 ? pos - 1 : DF_N;
      else if (down) pos = pos < DF_N ? pos + 1 : 1;
      else if (sel) { M.dfedit = false; return; }
      if (up || down) M.df[slot - 1] = pos - 1;
      return;
    }
    if (up) M.dfcur = M.dfcur > 1 ? M.dfcur - 1 : NROW;
    else if (down) M.dfcur = M.dfcur < NROW ? M.dfcur + 1 : 1;
    else if (sel) {
      if (M.dfcur <= 8) M.dfedit = true;
      else if (M.dfcur == 9) { for (int i = 0; i < 8; i++) M.df[i] = DF_DEFAULT[i]; }
      else M.dfmenu = false;
    }
    return;
  }
  if (M.menu) {
    if (up) M.cur = M.cur > 1 ? M.cur - 1 : MFD_MENU_N;
    else if (down) M.cur = M.cur < MFD_MENU_N ? M.cur + 1 : 1;
    else if (sel) menu_sel(M.cur);
    return;
  }
  if (!strncmp(k, "left_", 5)) { soft(k[5] - '0'); return; }
  if (!strcmp(k, "wx")) { set(m_wx, 1 - get(m_wx)); if (get(m_wx) == 1) set(m_terr, 0); }
  else if (!strcmp(k, "terr")) { M.trp_auto_terr = false; set(m_terr, 1 - get(m_terr)); if (get(m_terr) == 1) set(m_wx, 0); }
  else if (!strcmp(k, "traf")) set(m_traf, 1 - get(m_traf));
  else if (!strcmp(k, "nav")) {
    if (M.page == MFD_MAP) { bool o = !(M.apt || M.vor || M.ndb); M.apt = M.vor = M.ndb = o; }
    else M.page = MFD_MAP;
  } else if (!strcmp(k, "arc_360")) { if (M.page == MFD_MAP) set(m_arc, 1 - get(m_arc)); }
  else if (!strcmp(k, "ext")) {
    M.page = M.page == MFD_MAP ? MFD_PLAN : M.page == MFD_PLAN ? MFD_FPL : MFD_MAP;
    if (M.page == MFD_PLAN) { plan_reset(); step_plan(0); }
    if (M.page == MFD_FPL) M.fpl_auto = true;
  } else if (up || down) {
    int d = up ? 1 : -1;
    if (M.page == MFD_FPL) { M.fpl_auto = false; M.fpl_top = M.fpl_top - d < 1 ? 1 : M.fpl_top - d; }
    else if (get(m_wx) == 1) wxr_range(d);   // wx_cmd("range_up" / "range_dn")
    else set(m_rng, clampd(get(m_rng) + d, 0, MFD_RANGES_N - 1));
  } else if (sel) {
    if (M.page == MFD_PLAN) { plan_reset(); step_plan(0); }
    if (M.page == MFD_FPL) M.fpl_auto = true;
  }
}
HND(mfd_key) {
  (void)duration;
  int i = (int)(intptr_t)ud;
  if (phase == 0) {
    if (get(a_show_gns) == 4) { mk_min[i] = MKEY_MIN_DOWN; mk_held[i] = 0; }
    mfd_key_base(MFD_KEYS[i]);
  } else if (phase == 2) mk_held[i] = -1;
}
HND(mfd_popup) { UNUSED; if (phase == 0) set(m_pop, 1 - get(m_pop)); }
static void mfd_off() {
  M.on = false; set(m_wxi, 0); set(m_power, 0);
  for (int i = 0; i < 17; i++) { mk_anim[i] = 0; mk_held[i] = -1; mk_min[i] = 0; arr_set(MKA, i, 0); }
}
// mfd_update(): key animation, power / self test gate of the keys (the picture itself is the MFD stream)
static void mfd_update(double dt) {
  if (get(a_show_gns) != 4) { if (M.on) mfd_off(); return; }   // uns1.lua: mfd_update only in UNS mode, mfd_off on leaving
  for (int i = 0; i < 17; i++) {
    double hm = mk_min[i];
    if (hm > 0) { hm -= dt; if (hm <= 0) hm = 0; mk_min[i] = hm; }
    double hd = mk_held[i];
    if (hd >= 0) { hd += dt; if (hd > MKEY_MAX_HOLD) hd = -1; mk_held[i] = hd; }
    if (hd >= 0 || hm > 0) { if (mk_anim[i] < 1) mk_anim[i] = std::fmin(1, mk_anim[i] + dt * 25); }
    else if (mk_anim[i] > 0) mk_anim[i] = std::fmax(0, mk_anim[i] - dt * 12);
    arr_set(MKA, i, mk_anim[i]);
  }
  bool was = M.on;
  M.on = get(m_bus) > 13 && get(m_gps) == 1;
  if (M.on && !was) { M.boot = 0; M.test_t = 0; M.boot_ack = false; }
  set(m_power, (M.on && booted()) ? 1 : 0);
  if (!M.on) { set(m_wxi, 0); return; }
  M.boot += dt;
  if (M.test_t > 0) M.test_t -= dt;
}
static void mfd_init() {
  m_power = dref("tu154b2/custom/mfd/power");
  m_brt = dref("tu154b2/custom/mfd/brt");
  m_wxi = dref("tu154b2/custom/mfd/wx_inst");
  m_pop = dref("tu154b2/custom/mfd/popup");
  m_rng = dref("tu154b2/custom/mfd/range");
  m_arc = dref("tu154b2/custom/mfd/arc");
  m_wx = dref("tu154b2/custom/mfd/wx");
  m_terr = dref("tu154b2/custom/mfd/terr");
  m_traf = dref("tu154b2/custom/mfd/traf");
  m_bus = dref("tu154b2/custom/elec/bus27_volt_right");
  m_gps = dref("tu154b2/custom/switchers/ovhd/kln_on");

  void (*sp)(int) = M.step_plan;
  bool (*fd)() = M.fms_dual;
  void (*pr)() = M.plan_reset;
  memset(&M, 0, sizeof M);
  M.step_plan = sp; M.fms_dual = fd; M.plan_reset = pr;   // hooks a system stream may have set before init
  M.page = MFD_MAP; M.cur = 1; M.fpl_top = 1; M.dfcur = 1; M.terr_brt = 1;
  M.apt = M.vor = M.ndb = true; M.rings = M.wind = true; M.cons = true; M.curves = M.holds = true; M.tr_pred = true;
  M.src = 1;
  for (int i = 0; i < 8; i++) M.df[i] = DF_DEFAULT[i];
  for (int i = 0; i < 17; i++) { mk_anim[i] = 0; mk_min[i] = 0; mk_held[i] = -1; }
  static char names[17][40];
  for (int i = 0; i < 17; i++) {
    strcpy(names[i], "tu154b2/custom/mfd/"); strcat(names[i], MFD_KEYS[i]);
    cmd(names[i], mfd_key, (void *)(intptr_t)i);
    note(names[i], "cmd", "sasl/Custom Module/main_panel/uns1/uns_mfd.lua:656 (mfd_key_base :568)");
  }
  cmd("tu154b2/custom/mfd/popup_toggle", mfd_popup);
  note("tu154b2/custom/mfd/popup_toggle", "cmd", "sasl/Custom Module/main_panel/uns1/uns_mfd.lua:666");
  note("tu154b2/custom/mfd/key_anim", "anim", "sasl/Custom Module/main_panel/uns1/uns_mfd.lua:638");
}
CLICKS_PART(cmd_mfd, 310, mfd_init, mfd_update)

// ================================================ KAV-485 (kav485.lua) ================================================
static KavState K;
KavState &kav_state() { return K; }
static const double HPA_PER_INHG = 33.8639;
static D k_bus27, k_uvid_on, k_kav_sw, k_kontur_on, k_baro_inhg, k_baro_unit, k_sel_alt, k_sel_vs, k_alt_armed,
    k_vs_bug_on, k_kav_mode, k_rot[4];
enum { BARO_OUTER, BARO_INNER, SEL_OUTER, SEL_INNER };
static bool kav_powered() {
  bool sw = (get(k_kontur_on) == 1 && get(k_uvid_on) == 1) || (get(k_kontur_on) != 1 && get(k_kav_sw) > 0.5);
  return get(a_show_gns) >= 3 && get(k_bus27) > 13 && sw;
}
static void knob_anim(int k, double dir) { set(k_rot[k], lua_mod(get(k_rot[k]) + dir * 15, 360)); }
static void baro_step(double inhg_step, double hpa_step) {
  K.std_on = false;
  double p = get(k_baro_inhg);
  if (get(k_baro_unit) == 1) {
    double h = std::floor(p * HPA_PER_INHG + 0.5) + hpa_step;
    h = std::fmax(745, std::fmin(1100, h));
    p = h / HPA_PER_INHG;
  } else {
    p = std::floor(p * 100 + 0.5) / 100 + inhg_step;
    p = std::fmax(22.00, std::fmin(32.50, p));
  }
  set(k_baro_inhg, p);
}
static void sel_step(double alt_step, double vs_step) {
  if (K.vs_select) {
    set(k_sel_vs, std::fmax(-3500, std::fmin(3500, get(k_sel_vs) + vs_step)));
    K.vs_select_timer = 10;
  } else set(k_sel_alt, std::fmax(-1000, std::fmin(50000, get(k_sel_alt) + alt_step)));
}
typedef void (*KavFn)();
HND(kav_cmd) {
  (void)duration;
  if (phase == 0 && get(a_show_gns) >= 3) ((KavFn)ud)();
}
static void k_baro_outer_up() { baro_step(0.10, 10); knob_anim(BARO_OUTER, 1); }
static void k_baro_outer_dn() { baro_step(-0.10, -10); knob_anim(BARO_OUTER, -1); }
static void k_baro_inner_up() { baro_step(0.01, 1); knob_anim(BARO_INNER, 1); }
static void k_baro_inner_dn() { baro_step(-0.01, -1); knob_anim(BARO_INNER, -1); }
static void k_baro_push() {
  if (K.push_wait >= 0) { K.push_wait = -1; K.test_timer = 0; K.da_timer = 5; }
  else K.push_wait = 0;
}
static void k_unit() {
  if (get(k_baro_unit) == 1) {
    set(k_baro_unit, 0);
    set(k_baro_inhg, std::floor(get(k_baro_inhg) * 100 + 0.5) / 100);
  } else {
    set(k_baro_unit, 1);
    set(k_baro_inhg, std::floor(get(k_baro_inhg) * HPA_PER_INHG + 0.5) / HPA_PER_INHG);
  }
}
static void k_sel_outer_up() { sel_step(1000, 1000); knob_anim(SEL_OUTER, 1); }
static void k_sel_outer_dn() { sel_step(-1000, -1000); knob_anim(SEL_OUTER, -1); }
static void k_sel_inner_up() { sel_step(100, 100); knob_anim(SEL_INNER, 1); }
static void k_sel_inner_dn() { sel_step(-100, -100); knob_anim(SEL_INNER, -1); }
static void k_sel_pull() {
  K.vs_select = !K.vs_select;
  if (K.vs_select) { K.vs_select_timer = 10; set(k_vs_bug_on, 1); }
}
static void k_alt_key() {
  set(k_alt_armed, 1 - get(k_alt_armed));
  K.captured = false; K.deviation = false; K.capture_flash = 0;
  K.outside_1000 = true;
}
static void k_vs_key() { set(k_vs_bug_on, 1 - get(k_vs_bug_on)); }
// kav485.lua update(): the parts the commands depend on (kav_mode, power edge, push / select timers);
// the display (digits, annunciators, alerter) is the KAV system
static void kav_update(double dt) {
  set(k_kav_mode, get(a_show_gns) >= 3 ? 1 : 0);
  if (!kav_powered()) {
    K.was_powered = false;
    K.test_timer = 0; K.da_timer = 0; K.push_wait = -1;
    return;
  }
  if (!K.was_powered) {
    K.test_timer = 8;
    if (get(k_baro_inhg) < 22 || get(k_baro_inhg) > 32.5) { set(k_baro_unit, 1); set(k_baro_inhg, 1013 / HPA_PER_INHG); }
    K.was_powered = true;
  }
  if (K.push_wait >= 0) {
    K.push_wait += dt;
    if (K.push_wait > 0.6) {
      K.push_wait = -1;
      if (K.std_on) { K.std_on = false; set(k_baro_inhg, K.std_saved); }
      else {
        K.std_on = true;
        K.std_saved = get(k_baro_inhg);
        set(k_baro_inhg, get(k_baro_unit) == 1 ? 1013 / HPA_PER_INHG : 29.92);
      }
    }
  }
  if (K.test_timer > 0) K.test_timer = std::fmax(0, K.test_timer - dt);
  if (K.da_timer > 0) K.da_timer = std::fmax(0, K.da_timer - dt);
  if (K.vs_select) {
    K.vs_select_timer -= dt;
    if (K.vs_select_timer <= 0) K.vs_select = false;
  }
}
static void kav_init() {
  k_bus27 = dref("tu154b2/custom/elec/bus27_volt_left");
  k_uvid_on = dref("tu154b2/custom/switchers/ovhd/uvid_on");
  k_kav_sw = dref("sim/custom/switchers/ovhd/groza_1");
  k_kontur_on = dref("tu154b2/custom/b2/kontur_on");
  k_baro_inhg = dref("tu154b2/custom/kav/baro_inhg");
  k_baro_unit = dref("tu154b2/custom/kav/baro_unit");
  k_sel_alt = dref("tu154b2/custom/kav/sel_alt");
  k_sel_vs = dref("tu154b2/custom/kav/sel_vs");
  k_alt_armed = dref("tu154b2/custom/kav/alt_armed");
  k_vs_bug_on = dref("tu154b2/custom/kav/vs_bug_on");
  k_kav_mode = dref("tu154b2/custom/anim/kav_mode");
  k_rot[BARO_OUTER] = dref("tu154b2/custom/kav/baro_outer_rot");
  k_rot[BARO_INNER] = dref("tu154b2/custom/kav/baro_inner_rot");
  k_rot[SEL_OUTER] = dref("tu154b2/custom/kav/sel_outer_rot");
  k_rot[SEL_INNER] = dref("tu154b2/custom/kav/sel_inner_rot");
  K = {};
  K.push_wait = -1; K.outside_1000 = true; K.std_saved = 29.92;
  // script load: 1013 hPa
  set(k_baro_unit, 1);
  set(k_baro_inhg, 1013 / 33.8639);
  struct { const char *n; KavFn f; int line; } T[] = {
      {"tu154b2/custom/kav/baro_outer_up", k_baro_outer_up, 132}, {"tu154b2/custom/kav/baro_outer_dn", k_baro_outer_dn, 133},
      {"tu154b2/custom/kav/baro_inner_up", k_baro_inner_up, 134}, {"tu154b2/custom/kav/baro_inner_dn", k_baro_inner_dn, 135},
      {"tu154b2/custom/kav/baro_push", k_baro_push, 136},         {"tu154b2/custom/kav/unit", k_unit, 146},
      {"tu154b2/custom/kav/sel_outer_up", k_sel_outer_up, 156},   {"tu154b2/custom/kav/sel_outer_dn", k_sel_outer_dn, 157},
      {"tu154b2/custom/kav/sel_inner_up", k_sel_inner_up, 158},   {"tu154b2/custom/kav/sel_inner_dn", k_sel_inner_dn, 159},
      {"tu154b2/custom/kav/sel_pull", k_sel_pull, 160},           {"tu154b2/custom/kav/alt_key", k_alt_key, 168},
      {"tu154b2/custom/kav/vs_key", k_vs_key, 174},
  };
  static char where[16][64];
  int i = 0;
  for (auto &t : T) {
    cmd(t.n, kav_cmd, (void *)t.f);
    snprintf(where[i], sizeof where[i], "sasl/Custom Module/main_panel/kav485.lua:%d", t.line);
    note(t.n, "cmd", where[i]);
    i++;
  }
  note("tu154b2/custom/kav/baro_push", "timer", "sasl/Custom Module/main_panel/kav485.lua:281 (push_wait > 0.6 s -> STD)");
}
CLICKS_PART(cmd_kav, 320, kav_init, kav_update)

// ================================================ WX radar (wxr_kav.lua) ==============================================
static D w_model, w_mode, w_tilt, w_gain, w_brt, w_stab, w_knob, w_disp, w_trk, w_trk_on;
struct WxCmd { void (*fn)(); bool any; };
HND(wxr_cmd) {
  (void)duration;
  WxCmd *c = (WxCmd *)ud;
  if (phase == 0 && (c->any || get(w_kav_mode) == 1)) c->fn();
}
static void wxr_range(int d) {   // mfd wx_cmd("range_up" / "range_dn"): the command, i.e. with its kav_mode gate
  if (get(w_kav_mode) != 1) return;
  if (d > 0) set(w_range, std::fmin(5, get(w_range) + 1));
  else set(w_range, std::fmax(0, get(w_range) - 1));
}
static void wx_model_cycle() { set(w_model, 0); }
static void wx_mode_up() { set(w_mode, std::fmin(5, get(w_mode) + 1)); }   // model() == 0 (only model left)
static void wx_mode_dn() { set(w_mode, std::fmax(0, get(w_mode) - 1)); }
static void wx_range_up() { set(w_range, std::fmin(5, get(w_range) + 1)); }
static void wx_range_dn() { set(w_range, std::fmax(0, get(w_range) - 1)); }
static void wx_tilt_up() { set(w_tilt, std::fmin(15, get(w_tilt) + 0.5)); }
static void wx_tilt_dn() { set(w_tilt, std::fmax(-15, get(w_tilt) - 0.5)); }
static void wx_gain_up() { set(w_gain, std::fmin(2, get(w_gain) + 0.1)); }
static void wx_gain_dn() { set(w_gain, std::fmax(0, get(w_gain) - 0.1)); }
static void wx_brt_up() { set(w_brt, std::fmin(1, get(w_brt) + 0.05)); }
static void wx_brt_dn() { set(w_brt, std::fmax(0.1, get(w_brt) - 0.05)); }
static void wx_stab() { set(w_stab, 1 - get(w_stab)); }
static void wx_stab_on() { set(w_stab, 1); }
static void wx_stab_off() { set(w_stab, 0); }
static void wx_wx() { set(w_disp, 0); }
static void wx_wxa() { set(w_disp, 1); }
static void wx_map() { set(w_disp, 2); }
static void wx_nav() {}
static void wx_trk_left() { if (get(w_trk_on) == 0) set(w_trk_on, 1); else set(w_trk, clampd(get(w_trk) - 2, -60, 60)); }
static void wx_trk_right() { if (get(w_trk_on) == 0) set(w_trk_on, 1); else set(w_trk, clampd(get(w_trk) + 2, -60, 60)); }
static void wxr_init() {
  w_kav_mode = dref("tu154b2/custom/anim/kav_mode");
  w_model = dref("tu154b2/custom/wxr/model");
  w_mode = dref("tu154b2/custom/wxr/mode");
  w_range = dref("tu154b2/custom/wxr/range");
  w_tilt = dref("tu154b2/custom/wxr/tilt");
  w_gain = dref("tu154b2/custom/wxr/gain");
  w_brt = dref("tu154b2/custom/wxr/brt");
  w_stab = dref("tu154b2/custom/wxr/stab");
  w_knob = dref("tu154b2/custom/wxr/knob");
  w_disp = dref("tu154b2/custom/wxr/disp");
  w_trk = dref("tu154b2/custom/wxr/trk");
  w_trk_on = dref("tu154b2/custom/wxr/trk_on");
  (void)w_knob;
  static WxCmd C[] = {{wx_model_cycle, true}, {wx_mode_up, false},   {wx_mode_dn, false},   {wx_range_up, false},
                      {wx_range_dn, false},   {wx_tilt_up, false},   {wx_tilt_dn, false},   {wx_gain_up, false},
                      {wx_gain_dn, false},    {wx_brt_up, false},    {wx_brt_dn, false},    {wx_stab, false},
                      {wx_stab_on, false},    {wx_stab_off, false},  {wx_wx, false},        {wx_wxa, false},
                      {wx_map, false},        {wx_nav, false},       {wx_trk_left, false},  {wx_trk_right, false}};
  static const char *N[] = {"model_cycle", "mode_up", "mode_dn", "range_up", "range_dn", "tilt_up", "tilt_dn",
                            "gain_up",     "gain_dn", "brt_up",  "brt_dn",   "stab",     "stab_on", "stab_off",
                            "wx",          "wxa",     "map",     "nav",      "trk_left", "trk_right"};
  static char names[20][40];
  for (int i = 0; i < 20; i++) {
    strcpy(names[i], "tu154b2/custom/wxr/"); strcat(names[i], N[i]);
    cmd(names[i], wxr_cmd, &C[i]);
    note(names[i], "cmd", "sasl/Custom Module/main_panel/wxr_kav.lua:66");
  }
}
CLICKS_PART(cmd_wxr, 330, wxr_init, nullptr)

// ================================================ laptop EFB (efb_win.lua) ============================================
static D e_shown, e_power, e_orient, e_popup, e_ipad;
static int pref_tablet = 1;   // PREF.tablet (efb_win.lua prefs file): 1 laptop (default), 0 iPad
void efb_set_pref_tablet(int t) { pref_tablet = t; }
HND(efb_holder) {
  UNUSED;
  if (phase != 0) return;
  if (get(e_shown) == 1) set(e_shown, 0);
  else if (get(e_ipad) == 1) set(e_ipad, 0);
  else set(e_shown, 1);
}
HND(efb_power) {
  UNUSED;
  if (phase != 0) return;
  double p = get(e_power);
  if (p == 0) set(e_power, 1);
  else if (p == 1) set(e_power, 2);
  else set(e_power, 1);
}
HND(efb_rotate) { UNUSED; if (phase == 0) set(e_orient, 1 - get(e_orient)); }   // + pref("orient") (EFB stream)
HND(efb_popup) { UNUSED; if (phase == 0) set(e_popup, 1 - get(e_popup)); }
HND(efb_ipad) { UNUSED; if (phase == 0) set(e_ipad, 0); }   // 03/12 user: old iPad EFB removed
static void efb_init() {
  e_shown = dref("tu154b2/custom/efb_win/shown");
  e_power = dref("tu154b2/custom/efb_win/power");
  e_orient = dref("tu154b2/custom/efb_win/orient");
  e_popup = dref("tu154b2/custom/efb_win/popup");
  e_ipad = dref("sim/custom/t154_efb/enabled");
  // created with defaults shown 1, power 0, orient 0, popup 0 (efb_win.lua:38)
  set(e_shown, 1); set(e_power, 0); set(e_orient, 0); set(e_popup, 0);
  cmd("tu154b2/custom/efb_win/holder_toggle", efb_holder);
  note("tu154b2/custom/efb_win/holder_toggle", "cmd", "sasl/Custom Module/efb_win/efb_win.lua:616");
  cmd("tu154b2/custom/efb_win/power", efb_power);
  note("tu154b2/custom/efb_win/power", "cmd", "sasl/Custom Module/efb_win/efb_win.lua:608");
  cmd("tu154b2/custom/efb_win/rotate", efb_rotate);
  note("tu154b2/custom/efb_win/rotate", "cmd", "sasl/Custom Module/efb_win/efb_win.lua:605");
  cmd("tu154b2/custom/efb_win/popup_toggle", efb_popup);
  note("tu154b2/custom/efb_win/popup_toggle", "cmd", "sasl/Custom Module/efb_win/efb_win.lua:602");
  cmd("tu154b2/custom/efb_win/ipad_toggle", efb_ipad);
  note("tu154b2/custom/efb_win/ipad_toggle", "cmd", "sasl/Custom Module/efb_win/efb_win.lua:612");
}
CLICKS_PART(cmd_efb, 340, efb_init, nullptr)

}  // namespace clicks
}  // namespace t154
