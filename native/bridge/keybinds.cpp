// Tu-154M systems bridge - controller key bindings engine (03/12, KEYS). See keybinds.h.
//   controller thread : DirectInput 8 (background, non-exclusive: never takes a device away from MSFS), polls every
//                       attached game controller at ~125 Hz, queues button / POV edges; re-enumerates every 4 s
//                       (replugged devices come back under the same key: VID:PID + ordinal of that VID:PID)
//   systems thread    : keybinds_frame() before the core frame: drains the edges and performs the bound actions by
//                       writing the cockpit L:var the 3D click writes (core lv_pull adopts it next, a shared-cockpit
//                       slave forwards it), or running the command (TK_CMD) like a cockpit command row
//   UI thread         : keybinds_win.cpp (catalogue, bindings, capture)
// Hold actions keep their value at least MIN_HOLD frames (a quick tap still reaches the systems); repeat = first
// repeat after 400 ms, then every 100 ms while held.
#define WIN32_LEAN_AND_MEAN
#define DIRECTINPUT_VERSION 0x0800
#include <windows.h>
#include <objbase.h>
#include <timeapi.h>
#include <dinput.h>
#include <MSFS/MSFS.h>
#include <MSFS/MSFS_Vars.h>
#include "keybinds.h"
#include "t154.h"
#include "core_int.h"
#include "sc_hooks.h"
#include "logx.h"
#include <algorithm>
#include <cctype>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <deque>
#include <map>
#include <mutex>
#include <set>
#include <thread>
#include <unordered_map>
#pragma comment(lib, "dinput8.lib")
#pragma comment(lib, "dxguid.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "winmm.lib")

namespace t154 {
void cmd_each(void (*fn)(const char *name, void *ud), void *ud);   // core lvars.cpp
namespace bridge {
namespace {

const int MIN_HOLD = 3;                       // frames
const DWORD REP_DELAY = 400, REP_EVERY = 100;  // ms
std::string g_work, g_file;

// ---- catalogue ---------------------------------------------------------------------------------------------------------
std::vector<KbEntry> g_cat;
std::atomic<bool> g_cat_ready{false};
std::unordered_map<std::string, int> g_cat_idx;

struct Fav { const char *id, *name, *target; int act; double val; bool rep; };
// target: L:var of a cockpit row, or a command (row used when the cockpit has a command row for it)
const Fav kFav[] = {
  {"absu_pitch_up", "ABSU pitch wheel UP (hold)", "T154_switchers_console_absu_pitch_wheel_dir", KA_HOLD, 1, false},
  {"absu_pitch_dn", "ABSU pitch wheel DOWN (hold)", "T154_switchers_console_absu_pitch_wheel_dir", KA_HOLD, -1, false},
  {"absu_h", "ABSU H - altitude hold (СТАБ Н)", "T154_buttons_console_absu_stab_h", KA_HOLD, 1, false},
  {"absu_v", "ABSU V - speed hold (СТАБ V)", "T154_buttons_console_absu_stab_v", KA_HOLD, 1, false},
  {"absu_m", "ABSU M - Mach hold (СТАБ М)", "T154_buttons_console_absu_stab_m", KA_HOLD, 1, false},
  {"absu_stab", "ABSU STAB - pitch stabilisation (СТАБ)", "T154_buttons_console_absu_stab", KA_HOLD, 1, false},
  {"absu_at", "ABSU AT - autothrottle (СТАБ СКОР)", "T154_buttons_console_absu_stab_speed", KA_HOLD, 1, false},
  {"absu_zk", "ABSU ZK - heading (ЗК)", "T154_buttons_console_absu_zk", KA_HOLD, 1, false},
  {"absu_nvu", "ABSU NVU - NAV (НВУ)", "T154_buttons_console_absu_nvu", KA_HOLD, 1, false},
  {"absu_gs", "ABSU GS - glide slope (ГЛИСС)", "T154_buttons_console_absu_gs", KA_HOLD, 1, false},
  {"absu_app", "ABSU APP - approach (ЗАХОД)", "T154_buttons_console_absu_app", KA_HOLD, 1, false},
  {"absu_az1", "ABSU AZ-1 (АЗ-1)", "T154_buttons_console_absu_az1", KA_HOLD, 1, false},
  {"absu_az2", "ABSU AZ-2 (АЗ-2)", "T154_buttons_console_absu_az2", KA_HOLD, 1, false},
  {"absu_reset", "ABSU RESET (СБРОС ПРОГР)", "T154_buttons_console_absu_reset", KA_HOLD, 1, false},
  {"ap_disc", "AP disconnect (yoke button)", "sim/autopilot/fdir_toggle", KA_CMD, 1, false},
  {"absu_toga", "TOGA / go-around (УХОД)", "sim/engines/TOGA_power", KA_CMD, 1, false},
  {"absu_turn_l", "ABSU turn handle LEFT (5 deg steps)", "T154_switchers_console_absu_turn_handle", KA_STEP, -5, true},
  {"absu_turn_r", "ABSU turn handle RIGHT (5 deg steps)", "T154_switchers_console_absu_turn_handle", KA_STEP, 5, true},
  {"absu_turn_c", "ABSU turn handle CENTRE", "T154_switchers_console_absu_turn_handle", KA_SET, 0, false},
  {"absu_spd_up", "ABSU AT speed UP (hold)", "T154_switchers_console_absu_speed_change", KA_HOLD, 1, false},
  {"absu_spd_dn", "ABSU AT speed DOWN (hold)", "T154_switchers_console_absu_speed_change", KA_HOLD, -1, false},
  {"absu_roll_ch", "ABSU roll channel switch (КРЕН)", "T154_switchers_console_absu_roll_ch_on", KA_TOGGLE, 1, false},
  {"absu_pitch_ch", "ABSU pitch channel switch (ТАНГАЖ)", "T154_switchers_console_absu_pitch_ch_on", KA_TOGGLE, 1, false},
  {"absu_nav_sw", "ABSU NAV switch (НАВИГ)", "T154_switchers_console_absu_nav_on", KA_TOGGLE, 1, false},
  {"absu_land_sw", "ABSU landing switch (ПОСАД)", "T154_switchers_console_absu_landing_on", KA_TOGGLE, 1, false},
  {"absu_dir_sw", "ABSU director switch (ДИРЕКТ)", "T154_switchers_console_absu_needles_on", KA_TOGGLE, 1, false},
  {"absu_at_prep", "ABSU AT prepare switch (ПОДГОТ АТ)", "T154_switchers_console_absu_speed_prepare", KA_TOGGLE, 1, false},
  {"gear_up", "Landing gear UP", "sim/flight_controls/landing_gear_up", KA_CMD, 1, false},
  {"gear_dn", "Landing gear DOWN", "sim/flight_controls/landing_gear_down", KA_CMD, 1, false},
  {"gear_tg", "Landing gear toggle", "sim/flight_controls/landing_gear_toggle", KA_CMD, 1, false},
  {"flaps_up", "Flaps UP one step", "sim/flight_controls/flaps_up", KA_CMD, 1, false},
  {"flaps_dn", "Flaps DOWN one step", "sim/flight_controls/flaps_down", KA_CMD, 1, false},
  {"trim_up", "Pitch trim UP / nose up (hold)", "sim/flight_controls/pitch_trim_up", KA_CMD, 1, false},
  {"trim_dn", "Pitch trim DOWN / nose down (hold)", "sim/flight_controls/pitch_trim_down", KA_CMD, 1, false},
  {"trim_to", "Pitch trim takeoff setting", "sim/flight_controls/pitch_trim_takeoff", KA_CMD, 1, false},
  {"ail_trim_l", "Aileron trim LEFT (hold)", "sim/flight_controls/aileron_trim_left", KA_CMD, 1, false},
  {"ail_trim_r", "Aileron trim RIGHT (hold)", "sim/flight_controls/aileron_trim_right", KA_CMD, 1, false},
  {"rud_trim_l", "Rudder trim LEFT (hold)", "sim/flight_controls/rudder_trim_left", KA_CMD, 1, false},
  {"rud_trim_r", "Rudder trim RIGHT (hold)", "sim/flight_controls/rudder_trim_right", KA_CMD, 1, false},
  {"stab_up", "Stabiliser manual UP (hold)", "T154_controll_stab_manual", KA_HOLD, 1, false},
  {"stab_dn", "Stabiliser manual DOWN (hold)", "T154_controll_stab_manual", KA_HOLD, -1, false},
  {"spoil_up", "Spoilers handle + (extend a step)", "T154W_sim_cockpit2_controls_speedbrake_ratio", KA_STEP, 0.25, false},
  {"spoil_dn", "Spoilers handle - (retract a step)", "T154W_sim_cockpit2_controls_speedbrake_ratio", KA_STEP, -0.25, false},
  {"spoil_tg", "Spoilers handle toggle (0 / full)", "T154W_sim_cockpit2_controls_speedbrake_ratio", KA_TOGGLE, 1, false},
  {"brakes", "Wheel brakes (hold)", "sim/flight_controls/brakes_regular", KA_CMD, 1, false},
  {"pbrake", "Parking brake toggle", "T154_controll_parking_brake", KA_TOGGLE, 1, false},
  {"nws", "Nosewheel steering toggle", "sim/flight_controls/nwheel_steer_toggle", KA_CMD, 1, false},
  {"thr_lock", "Throttle lock (стопор РУД) toggle", "T154_controlls_throttle_lock", KA_TOGGLE, 1, false},
  {"land_lt", "Landing lights toggle", "sim/lights/landing_lights_toggle", KA_CMD, 1, false},
  {"nav_lt", "Nav lights toggle", "sim/lights/nav_lights_toggle", KA_CMD, 1, false},
  {"strobe_lt", "Strobe lights toggle", "sim/lights/strobe_lights_toggle", KA_CMD, 1, false},
};

std::string lower(std::string s) { for (char &c : s) c = (char)tolower((unsigned char)c); return s; }
bool has(const std::string &s, const char *k) { return s.find(k) != std::string::npos; }
std::string strip(const char *name) {
  std::string n = name;
  for (const char *p : {"tu154b2/custom/", "sim/custom/", "swanim/"}) if (n.rfind(p, 0) == 0) n = n.substr(strlen(p));
  return n;
}
std::string group_of(const std::string &n0) {
  std::string n = lower(n0);
  if (has(n, "absu") || has(n, "ppn13")) return "ABSU autopilot";
  if (n.rfind("uns", 0) == 0 || has(n, "/uns") || has(n, "uns/")) return "UNS-1 FMS";
  if (has(n, "nvu") || has(n, "vbe") || has(n, "pa3")) return "NVU / PA-3 / VBE";
  if (has(n, "kav/")) return "KAV-485";
  if (has(n, "mfd/")) return "MFD-640";
  if (has(n, "tcas") || has(n, "transponder") || has(n, "xpdr")) return "TCAS / transponder";
  if (has(n, "egpws") || has(n, "srpbz") || has(n, "taws")) return "TAWS";
  if (has(n, "wxr") || has(n, "radar")) return "Weather radar";
  if (has(n, "kontur") || has(n, "ubs/")) return "Kontur / UBS displays";
  if (has(n, "efb")) return "EFB";
  if (has(n, "lamp_test")) return "Lamp tests";
  if (has(n, "vhf") || has(n, "radio") || has(n, "spu") || has(n, "/nav/") || has(n, "nav_1") || has(n, "nav_2") ||
      has(n, "nav_select") || has(n, "obs") || has(n, "adf") || has(n, "com1") || has(n, "com2") || has(n, "siv")) return "Radios / nav";
  if (has(n, "tks") || has(n, "zk_select") || has(n, "compas") || has(n, "gpk") || has(n, "kurs")) return "TKS / compass";
  if (has(n, "gear") || has(n, "brake") || has(n, "controll") || has(n, "flaps") || has(n, "slat") || has(n, "stab") ||
      has(n, "trimm") || has(n, "trim") || has(n, "spoil") || has(n, "speedbrake") || has(n, "nosewheel") || has(n, "nwheel") ||
      has(n, "yoke") || has(n, "throttle") || has(n, "mixture") || has(n, "flight_controls") || has(n, "pedal")) return "Flight controls / gear";
  if (has(n, "light") || has(n, "lights/") || has(n, "flood")) return "Lights";
  if (has(n, "fuel") || has(n, "payload") || has(n, "t154gnd") || has(n, "refuel") || has(n, "tank")) return "Fuel / payload / ground";
  if (has(n, "apu")) return "APU";
  if (has(n, "fire") || has(n, "ext")) return "Fire protection";
  if (has(n, "hydro")) return "Hydraulics";
  if (has(n, "airbleed") || has(n, "press") || has(n, "cond") || has(n, "skv")) return "Air cond / pressure";
  if (has(n, "ice") || has(n, "heat") || has(n, "wiper")) return "Anti-ice / wipers";
  if (has(n, "eng") || has(n, "starter") || has(n, "start")) return "Engines";
  if (has(n, "bus") || has(n, "elec") || has(n, "gen") || has(n, "bat") || has(n, "azs")) return "Electrics";
  if (has(n, "gauges") || has(n, "sard") || has(n, "itv") || has(n, "alt") || has(n, "vsi") || has(n, "speed") || has(n, "acs") ||
      has(n, "ahz") || has(n, "clock")) return "Instruments";
  if (has(n, "ovhd")) return "Overhead (other)";
  if (has(n, "console")) return "Console (other)";
  if (has(n, "cabin") || has(n, "seat") || has(n, "camera") || has(n, "panels/") || has(n, "anim") || has(n, "window") ||
      has(n, "look") || has(n, "popup") || has(n, "lang") || has(n, "sound")) return "Cabin / view / panels";
  return "Other";
}
std::string pretty(const std::string &n) {
  std::string s;
  for (char c : n) s += c == '/' ? std::string(" > ") : c == '_' ? std::string(" ") : std::string(1, c);
  return s;
}
bool dir_name(const std::string &n, int *sign) {   // command names ending in a direction: repeat while held
  std::string l = lower(n);
  for (const char *k : {"_up", "_p", "_plus", "_right", "_inc", "_cw", "/up", "_fine_up", "_coarse_up"}) {
    size_t kl = strlen(k);
    if (l.size() >= kl && !l.compare(l.size() - kl, kl, k)) { *sign = 1; return true; }
  }
  for (const char *k : {"_dn", "_down", "_m", "_minus", "_left", "_dec", "_ccw", "/down"}) {
    size_t kl = strlen(k);
    if (l.size() >= kl && !l.compare(l.size() - kl, kl, k)) { *sign = -1; return true; }
  }
  return false;
}

int row_by_lvar(const char *lv) { for (int j = 0; j < kLvN; j++) if (kLv[j].lvar && !strcmp(kLv[j].lvar, lv)) return j; return -1; }
int cmdrow_by_name(const char *n) {
  for (int j = 0; j < kLvN; j++)
    if ((kLv[j].kind == LV_CMD_HOLD || kLv[j].kind == LV_CMD_ONCE) && kLv[j].lvar && *kLv[j].lvar && !strcmp(kLv[j].name, n)) return j;
  return -1;
}
void add(KbEntry e) { g_cat_idx[e.id] = (int)g_cat.size(); g_cat.push_back(std::move(e)); }
void fill_row(KbEntry &e, int j) {
  const LvRow &r = kLv[j];
  e.tk = TK_ROW; e.row = j; e.lvkind = r.kind; e.target = r.lvar;
  e.lo = r.min == r.min ? r.min : 0; e.hi = r.max == r.max ? r.max : 1;
  if (e.hi < e.lo) std::swap(e.lo, e.hi);
}

void build_catalogue() {
  std::set<std::string> cmds;
  cmd_each([](const char *n, void *ud) { ((std::set<std::string> *)ud)->insert(n); }, &cmds);
  for (int i = 0; i < kSimCmdN; i++) if (kSimCmd[i].k && *kSimCmd[i].k) cmds.insert(kSimCmd[i].name);
  // 1. common functions (named), first in the list
  for (const Fav &f : kFav) {
    KbEntry e; e.id = std::string("fav:") + f.id; e.name = f.name; e.group = "* Common (ABSU, controls)"; e.fav = true;
    e.act = f.act; e.val = f.val; e.rep = f.rep;
    int j = !strncmp(f.target, "T154", 4) ? row_by_lvar(f.target) : cmdrow_by_name(f.target);
    if (j >= 0) fill_row(e, j);
    else if (cmds.count(f.target)) { e.tk = TK_CMD; e.target = f.target; e.lvkind = LV_CMD_HOLD; }
    else { logx(LOGL_WARN, "cockpit", "keybinds: common function %s has no target %s", f.id, f.target); continue; }
    add(e);
  }
  // 2. every cockpit control the 3D model can click (writable L:var rows)
  std::set<std::string> rowcmds;
  for (int j = 0; j < kLvN; j++) {
    const LvRow &r = kLv[j];
    if (!(r.flags & LV_W) || !r.lvar || !*r.lvar || r.kind == LV_DEVICE) continue;
    std::string base = r.kind == LV_SIM ? std::string(r.name) : strip(r.name);
    if (r.idx >= 0) base += "[" + std::to_string(r.idx) + "]";
    KbEntry e; fill_row(e, j);
    e.group = group_of(r.name); e.name = pretty(base);
    if (r.kind == LV_CMD_HOLD || r.kind == LV_CMD_ONCE) {
      rowcmds.insert(r.name);
      int sg; e.id = std::string("lv:") + r.lvar; e.act = KA_CMD; e.rep = dir_name(r.name, &sg); add(e);
      continue;
    }
    std::string l = lower(r.name);
    double span = e.hi - e.lo;
    bool button = has(l, "button") || has(l, "btn") || has(l, "push") || has(l, "test") || has(l, "pusk") || has(l, "reset") ||
                  has(l, "_key") || has(l, "call");
    bool integral = std::floor(e.lo) == e.lo && std::floor(e.hi) == e.hi;
    if (button && e.lo == 0 && e.hi == 1) { e.id = std::string("lv:") + r.lvar; e.act = KA_HOLD; e.val = 1; add(e); continue; }
    if (span <= 1 && integral && e.lo >= 0) { e.id = std::string("lv:") + r.lvar; e.act = KA_TOGGLE; add(e); continue; }
    // knobs / multi-position switches / levers: one entry per direction
    double step = integral ? 1 : (span <= 1.01 ? 0.1 : span / 20);
    bool rep = !(integral && span <= 2);
    KbEntry a = e, b = e;
    a.id = std::string("lv:") + r.lvar + "#+"; a.name += "  (+)"; a.act = KA_STEP; a.val = step; a.rep = rep;
    b.id = std::string("lv:") + r.lvar + "#-"; b.name += "  (-)"; b.act = KA_STEP; b.val = -step; b.rep = rep;
    add(a); add(b);
  }
  // 3. commands without a cockpit control (xp154 keyboard commands, X-Plane commands the systems handle)
  for (const std::string &c : cmds) {
    if (rowcmds.count(c)) continue;
    KbEntry e; e.tk = TK_CMD; e.lvkind = LV_CMD_HOLD; e.target = c; e.id = "cmd:" + c;
    e.group = "Commands: " + group_of(c); e.name = pretty(c); e.act = KA_CMD;
    int sg; e.rep = dir_name(c, &sg) && !has(lower(c), "trim") && !has(lower(c), "brake");
    add(e);
  }
  int nf = 0, nr = 0, nc = 0;
  for (const KbEntry &e : g_cat) (e.fav ? nf : e.tk == TK_CMD ? nc : nr)++;
  g_cat_ready = true;
  logx(LOGL_INFO, "cockpit", "keybinds: %d bindable functions (%d common, %d cockpit controls, %d commands)", (int)g_cat.size(), nf, nr, nc);
}

// ---- bindings store --------------------------------------------------------------------------------------------------
std::mutex g_bm;
std::vector<KbBind> g_binds;
std::atomic<int> g_bver{0};
std::string g_note;

std::string jesc(const std::string &s) {
  std::string o;
  for (char c : s) { if (c == '"' || c == '\\') o += '\\'; if ((unsigned char)c >= 0x20) o += c; }
  return o;
}
void save_locked() {
  std::string tmp = g_file + ".tmp";
  FILE *f = ::fopen(tmp.c_str(), "wb");
  if (!f) { g_note = "cannot write " + g_file; return; }
  fprintf(f, "{\n  \"version\": 1,\n  \"bindings\": [\n");
  for (size_t i = 0; i < g_binds.size(); i++) {
    const KbBind &b = g_binds[i];
    fprintf(f, "    {\"entry\": \"%s\", \"dev\": \"%s\", \"devname\": \"%s\", \"btn\": %d, \"act\": \"%s\", \"val\": %.9g, \"rep\": %d}%s\n",
            jesc(b.entry).c_str(), jesc(b.dev).c_str(), jesc(b.devname).c_str(), b.btn, kb_act_name(b.act), b.val, b.rep ? 1 : 0,
            i + 1 < g_binds.size() ? "," : "");
  }
  fprintf(f, "  ]\n}\n");
  fclose(f);
  MoveFileExA(tmp.c_str(), g_file.c_str(), MOVEFILE_REPLACE_EXISTING);
}
// tiny reader for the file save_locked writes (one object per binding; unknown keys ignored)
bool jstr(const std::string &o, const char *k, std::string *v) {
  std::string key = std::string("\"") + k + "\"";
  size_t p = o.find(key);
  if (p == std::string::npos) return false;
  p = o.find(':', p + key.size());
  if (p == std::string::npos) return false;
  p = o.find('"', p);
  if (p == std::string::npos) return false;
  std::string s;
  for (size_t i = p + 1; i < o.size(); i++) {
    if (o[i] == '\\' && i + 1 < o.size()) { s += o[++i]; continue; }
    if (o[i] == '"') { *v = s; return true; }
    s += o[i];
  }
  return false;
}
bool jnum(const std::string &o, const char *k, double *v) {
  std::string key = std::string("\"") + k + "\"";
  size_t p = o.find(key);
  if (p == std::string::npos) return false;
  p = o.find(':', p + key.size());
  if (p == std::string::npos) return false;
  *v = atof(o.c_str() + p + 1);
  return true;
}
void load() {
  FILE *f = ::fopen(g_file.c_str(), "rb");
  if (!f) return;
  std::string s;
  char b[4096];
  size_t n;
  while ((n = fread(b, 1, sizeof b, f)) > 0) s.append(b, n);
  fclose(f);
  size_t p = s.find("\"bindings\"");
  if (p == std::string::npos) return;
  std::vector<KbBind> v;
  for (size_t a = s.find('{', p); a != std::string::npos; a = s.find('{', a + 1)) {
    size_t e = s.find('}', a);
    if (e == std::string::npos) break;
    std::string o = s.substr(a, e - a + 1);
    KbBind kb; std::string act; double d;
    if (!jstr(o, "entry", &kb.entry) || !jstr(o, "dev", &kb.dev)) continue;
    jstr(o, "devname", &kb.devname);
    if (jnum(o, "btn", &d)) kb.btn = (int)d; else continue;
    if (jstr(o, "act", &act)) for (int i = 0; i < KA_N; i++) if (act == kb_act_name(i)) kb.act = i;
    if (jnum(o, "val", &d)) kb.val = d;
    if (jnum(o, "rep", &d)) kb.rep = d != 0;
    v.push_back(kb);
    a = e;
  }
  std::lock_guard<std::mutex> g(g_bm);
  g_binds = v;
  g_bver++;
}

// ---- controllers (DirectInput 8) ---------------------------------------------------------------------------------
struct Dev {
  IDirectInputDevice8W *d = nullptr;
  GUID inst{};
  std::string key, name;
  int buttons = 0, povs = 0;
  unsigned char st[128 + 16] = {};   // current state: buttons, then 4 hats x 4 directions
  bool seen = false;
};
struct Ev { std::string dev; int btn; bool down; DWORD t; };
IDirectInput8W *g_di = nullptr;
std::vector<Dev *> g_devs;            // controller thread only
std::mutex g_dm;                      // guards g_devinfo, g_q, g_cap*, g_live
std::vector<KbDevice> g_devinfo;
std::deque<Ev> g_q;
std::atomic<bool> g_poll{false}, g_stop{false}, g_rescan{false};
std::thread g_thr;
bool g_cap = false, g_capgot = false;
std::string g_capdev, g_capname; int g_capbtn = 0;
std::string g_live;

std::string narrow(const wchar_t *w) {
  char b[512];
  int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, b, sizeof b, nullptr, nullptr);
  return n > 0 ? std::string(b) : std::string();
}
std::string guid_str(const GUID &g) {
  char b[64];
  snprintf(b, sizeof b, "%08lX%04X%04X%02X%02X%02X%02X%02X%02X%02X%02X", g.Data1, g.Data2, g.Data3, g.Data4[0], g.Data4[1], g.Data4[2],
           g.Data4[3], g.Data4[4], g.Data4[5], g.Data4[6], g.Data4[7]);
  return b;
}
struct EnumOut { std::vector<DIDEVICEINSTANCEW> v; };
BOOL CALLBACK enum_cb(LPCDIDEVICEINSTANCEW i, LPVOID p) { ((EnumOut *)p)->v.push_back(*i); return DIENUM_CONTINUE; }

void enumerate() {
  EnumOut eo;
  if (FAILED(g_di->EnumDevices(DI8DEVCLASS_GAMECTRL, enum_cb, &eo, DIEDFL_ATTACHEDONLY))) return;
  // stable keys: VID:PID + ordinal among the same VID:PID (ordered by instance GUID)
  std::sort(eo.v.begin(), eo.v.end(), [](const DIDEVICEINSTANCEW &a, const DIDEVICEINSTANCEW &b) {
    if (a.guidProduct.Data1 != b.guidProduct.Data1) return a.guidProduct.Data1 < b.guidProduct.Data1;
    return guid_str(a.guidInstance) < guid_str(b.guidInstance);
  });
  std::map<DWORD, int> ord;
  std::vector<Dev *> keep;
  for (const DIDEVICEINSTANCEW &i : eo.v) {
    int n = ord[i.guidProduct.Data1]++;
    char key[48];
    snprintf(key, sizeof key, "%04X:%04X#%d", (unsigned)LOWORD(i.guidProduct.Data1), (unsigned)HIWORD(i.guidProduct.Data1), n);
    Dev *d = nullptr;
    for (Dev *x : g_devs) if (x && IsEqualGUID(x->inst, i.guidInstance)) { d = x; break; }
    if (d) { d->key = key; keep.push_back(d); continue; }
    IDirectInputDevice8W *dd = nullptr;
    if (FAILED(g_di->CreateDevice(i.guidInstance, &dd, nullptr)) || !dd) continue;
    if (FAILED(dd->SetDataFormat(&c_dfDIJoystick2))) { dd->Release(); continue; }
    DIDEVCAPS caps{}; caps.dwSize = sizeof caps;
    dd->GetCapabilities(&caps);
    d = new Dev;
    d->d = dd; d->inst = i.guidInstance; d->key = key; d->name = narrow(i.tszProductName);
    d->buttons = std::min<int>(caps.dwButtons, 128); d->povs = std::min<int>(caps.dwPOVs, 4);
    dd->Acquire();
    keep.push_back(d);
    logx(LOGL_INFO, "cockpit", "keybinds: controller %s [%s], %d buttons, %d hats", d->name.c_str(), key, d->buttons, d->povs);
  }
  for (Dev *x : g_devs) if (std::find(keep.begin(), keep.end(), x) == keep.end()) {
    logx(LOGL_INFO, "cockpit", "keybinds: controller %s [%s] gone", x->name.c_str(), x->key.c_str());
    x->d->Unacquire(); x->d->Release(); delete x;
  }
  g_devs = keep;
  std::lock_guard<std::mutex> g(g_dm);
  g_devinfo.clear();
  for (Dev *x : g_devs) g_devinfo.push_back({x->key, x->name, x->buttons, x->povs});
}

void poll_dev(Dev *d, std::vector<Ev> &out) {
  HRESULT hr = d->d->Poll();
  if (FAILED(hr)) { d->d->Acquire(); hr = d->d->Poll(); }
  DIJOYSTATE2 js;
  hr = d->d->GetDeviceState(sizeof js, &js);
  if (FAILED(hr)) { d->d->Acquire(); return; }
  unsigned char ns[128 + 16] = {};
  for (int b = 0; b < 128; b++) ns[b] = (js.rgbButtons[b] & 0x80) ? 1 : 0;
  for (int h = 0; h < 4; h++) {
    DWORD a = js.rgdwPOV[h];
    if (LOWORD(a) == 0xFFFF || h >= d->povs) continue;
    ns[128 + h * 4 + 0] = (a > 29250 || a < 6750) ? 1 : 0;
    ns[128 + h * 4 + 1] = (a > 2250 && a < 15750) ? 1 : 0;
    ns[128 + h * 4 + 2] = (a > 11250 && a < 24750) ? 1 : 0;
    ns[128 + h * 4 + 3] = (a > 20250 && a < 33750) ? 1 : 0;
  }
  if (!d->seen) { memcpy(d->st, ns, sizeof ns); d->seen = true; return; }   // buttons held at start: no edge
  DWORD t = GetTickCount();
  for (int b = 0; b < 128 + 16; b++)
    if (ns[b] != d->st[b]) out.push_back({d->key, b, ns[b] != 0, t});
  memcpy(d->st, ns, sizeof ns);
}

void thread_main() {
  if (FAILED(DirectInput8Create(GetModuleHandleW(nullptr), DIRECTINPUT_VERSION, IID_IDirectInput8W, (void **)&g_di, nullptr)) || !g_di) {
    logx(LOGL_ERROR, "cockpit", "keybinds: DirectInput 8 not available - controller bindings off");
    std::lock_guard<std::mutex> g(g_bm);
    g_note = "DirectInput 8 not available";
    return;
  }
  timeBeginPeriod(1);
  DWORD last_enum = 0;
  while (!g_stop) {
    DWORD now = GetTickCount();
    if (!last_enum || now - last_enum > 4000 || g_rescan.exchange(false)) { enumerate(); last_enum = GetTickCount(); }
    std::vector<Ev> ev;
    for (Dev *d : g_devs) poll_dev(d, ev);
    {
      std::lock_guard<std::mutex> g(g_dm);
      for (Ev &e : ev) {
        if (g_cap && e.down && !g_capgot) {
          g_capgot = true; g_capdev = e.dev; g_capbtn = e.btn;
          for (Dev *d : g_devs) if (d->key == e.dev) g_capname = d->name;
        }
        g_q.push_back(e);
      }
      while (g_q.size() > 512) g_q.pop_front();
      std::string live;
      for (Dev *d : g_devs) {
        std::string held;
        for (int b = 0; b < 128 + 16; b++) if (d->st[b]) held += (held.empty() ? "" : ", ") + kb_button_name(b);
        if (!held.empty()) live += (live.empty() ? "" : "   |   ") + d->name + ": " + held;
      }
      g_live = live;
    }
    Sleep(8);
  }
  for (Dev *d : g_devs) { d->d->Unacquire(); d->d->Release(); delete d; }
  g_devs.clear();
  g_di->Release(); g_di = nullptr;
  timeEndPeriod(1);
}

// ---- actions (systems thread) ----------------------------------------------------------------------------------------
struct Act {                       // one binding at run time
  KbBind b;
  int e = -1;                      // catalogue index
  bool down = false, relq = false; // held / release waiting for MIN_HOLD
  long pressFrame = 0;
  DWORD nextRep = 0;
  int repPhase = 0;                // command repeat: 1 = released, press again next frame
};
std::vector<Act> g_act;
int g_aver = -1;
long g_frame = 0;
std::unordered_map<std::string, int> g_lvid;   // L:var name -> id
std::string g_last;

int lvid(const std::string &n) {
  auto it = g_lvid.find(n);
  if (it != g_lvid.end()) return it->second;
  int id = lvar_id(n.c_str());
  g_lvid[n] = id;
  return id;
}
std::string synth(const std::string &cmd) {   // synthetic L:var of a command without a cockpit row (shared cockpit)
  std::string s = "T154K_";
  for (char c : cmd) s += isalnum((unsigned char)c) ? c : '_';
  return s;
}
// command without a cockpit row: like lv_pull's cockpit command input (slave: to the host; else run + host broadcast)
void cmd_phase(const KbEntry &e, Phase ph) {
  if (schook::input) {
    std::string lv = synth(e.target);
    if (schook::input(LV_CMD_HOLD, e.target.c_str(), -1, lv.c_str(), ph == BEGIN ? 1.0 : -1.0)) return;
  }
  if (schook::cmd) schook::cmd(e.target.c_str(), (int)ph);
  run_command_name(e.target.c_str(), ph);
}
double cur_value(const KbEntry &e) {
  const LvRow &r = kLv[e.row];
  if (r.kind == LV_SIM) return sim(r.name, r.idx);
  double v = lvar_get(lvid(r.lvar));
  return v == v ? v : 0;
}
void write_row(const KbEntry &e, double v) {
  if (v < e.lo) v = e.lo;
  if (v > e.hi) v = e.hi;
  lvar_set(lvid(kLv[e.row].lvar), v);
}

void press(Act &a) {
  const KbEntry &e = g_cat[a.e];
  int act = a.b.act;
  if (e.tk == TK_CMD) { cmd_phase(e, BEGIN); return; }
  const LvRow &r = kLv[e.row];
  int id = lvid(r.lvar);
  if (r.kind == LV_CMD_HOLD) { lvar_set(id, 1); return; }
  if (r.kind == LV_CMD_ONCE) { double c = lvar_get(id); lvar_set(id, (c == c ? c : 0) + 1); return; }
  switch (act) {
    case KA_HOLD: case KA_SET: write_row(e, a.b.val); break;
    case KA_TOGGLE: { double c = cur_value(e); write_row(e, c > (e.lo + e.hi) / 2 ? e.lo : e.hi); break; }
    case KA_STEP: write_row(e, cur_value(e) + a.b.val); break;
    default: write_row(e, e.hi); break;
  }
}
void release(Act &a) {
  const KbEntry &e = g_cat[a.e];
  if (e.tk == TK_CMD) { cmd_phase(e, END); return; }
  const LvRow &r = kLv[e.row];
  if (r.kind == LV_CMD_HOLD) { lvar_set(lvid(r.lvar), -1); return; }
  if (r.kind == LV_CMD_ONCE) return;
  if (a.b.act == KA_HOLD || a.b.act == KA_CMD) write_row(e, 0 < e.lo ? e.lo : (0 > e.hi ? e.hi : 0));
}
bool is_cmd(const Act &a) {
  const KbEntry &e = g_cat[a.e];
  return e.tk == TK_CMD || kLv[e.row].kind == LV_CMD_HOLD;
}
void repeat(Act &a) {
  const KbEntry &e = g_cat[a.e];
  if (is_cmd(a)) { release(a); a.repPhase = 1; return; }   // END now, BEGIN again next frame
  if (e.tk == TK_ROW && kLv[e.row].kind == LV_CMD_ONCE) { press(a); return; }
  if (a.b.act == KA_STEP) press(a);
}

void resync_bindings() {
  std::vector<KbBind> v;
  { std::lock_guard<std::mutex> g(g_bm); v = g_binds; g_aver = g_bver; }
  for (Act &a : g_act) if ((a.down || a.relq) && a.e >= 0 && a.repPhase != 1) release(a);   // nothing stays stuck when a binding changes
  g_act.clear();
  for (const KbBind &b : v) {
    auto it = g_cat_idx.find(b.entry);
    if (it == g_cat_idx.end()) { logx(LOGL_WARN, "cockpit", "keybinds: unknown function %s (kept in the file, not active)", b.entry.c_str()); continue; }
    Act a; a.b = b; a.e = it->second;
    g_act.push_back(a);
  }
}

// host side of a slave's command binding: the session injects the synthetic L:var (1 press, -1 release)
// (like lv_pull's hold rows: a release seen without its press = press now, release MIN_HOLD frames later)
struct SynthIn { int lv = -1; bool held = false, relq = false; long t0 = 0; };
std::unordered_map<int, SynthIn> g_synth;   // catalogue index -> state
void synth_run(const KbEntry &e, Phase ph) {
  if (schook::cmd) schook::cmd(e.target.c_str(), (int)ph);
  run_command_name(e.target.c_str(), ph);
}
void host_synth_inputs() {
  for (size_t i = 0; i < g_cat.size(); i++) {
    const KbEntry &e = g_cat[i];
    if (e.tk != TK_CMD) continue;
    SynthIn &s = g_synth[(int)i];
    if (s.lv < 0) { if (g_frame % 30) continue; s.lv = fsVarsGetLVarId(synth(e.target).c_str()); if (s.lv < 0) continue; }
    if (s.held && s.relq && g_frame - s.t0 >= MIN_HOLD) { s.held = s.relq = false; synth_run(e, END); }
    double x = lvar_get(s.lv);
    if (x != x || x == 0) continue;
    lvar_set(s.lv, 0);
    if (x > 0) {
      if (!s.held) { s.held = true; s.relq = false; s.t0 = g_frame; synth_run(e, BEGIN); }
    } else {
      if (!s.held) { s.held = true; s.t0 = g_frame; synth_run(e, BEGIN); }
      s.relq = true;
      if (g_frame - s.t0 >= MIN_HOLD) { s.held = s.relq = false; synth_run(e, END); }
    }
  }
}

// test only (mock runs, no controller): env T154_KB_TEST = "<entry id>@<press frame>-<release frame>;..." presses the
// function with its default action exactly as a bound button would (e.g. "fav:absu_h@300-306;fav:gear_dn@400-404")
struct TestPress { Act a; long f0, f1; bool down = false; };
std::vector<TestPress> g_test;
bool g_test_parsed = false;
void test_frame() {
  if (!g_test_parsed) {
    g_test_parsed = true;
    const char *t = getenv("T154_KB_TEST");
    std::string s = t ? t : "";
    // T154_KB_TEST_JOIN=1: only the shared-cockpit slave presses (pair test: its bindings must act on the host)
    if (getenv("T154_KB_TEST_JOIN") && !strstr(GetCommandLineA(), "--sc-join")) s.clear();
    size_t p = 0;
    while (p < s.size()) {
      size_t q = s.find(';', p);
      std::string it = s.substr(p, q == std::string::npos ? std::string::npos : q - p);
      p = q == std::string::npos ? s.size() : q + 1;
      size_t at = it.rfind('@'), dash = it.rfind('-');
      if (at == std::string::npos || dash == std::string::npos || dash < at) continue;
      auto ci = g_cat_idx.find(it.substr(0, at));
      if (ci == g_cat_idx.end()) { logx(LOGL_WARN, "cockpit", "keybinds test: unknown %s", it.c_str()); continue; }
      TestPress tp;
      const KbEntry &e = g_cat[ci->second];
      tp.a.e = ci->second; tp.a.b.entry = e.id; tp.a.b.act = e.act; tp.a.b.val = e.val; tp.a.b.rep = e.rep;
      tp.f0 = atol(it.c_str() + at + 1); tp.f1 = atol(it.c_str() + dash + 1);
      g_test.push_back(tp);
    }
  }
  for (TestPress &t : g_test) {
    if (!t.down && g_frame == t.f0) { t.down = true; t.a.pressFrame = g_frame; press(t.a); logx(LOGL_INFO, "cockpit", "keybinds test: press %s", t.a.b.entry.c_str()); }
    if (t.down && g_frame == t.f1) { t.down = false; release(t.a); logx(LOGL_INFO, "cockpit", "keybinds test: release %s", t.a.b.entry.c_str()); }
  }
}

}  // namespace

const char *kb_act_name(int a) {
  static const char *n[] = {"command", "hold", "toggle", "set", "step"};
  return a >= 0 && a < KA_N ? n[a] : "command";
}
std::string kb_button_name(int b) {
  char s[32];
  if (b < 128) snprintf(s, sizeof s, "button %d", b + 1);
  else { static const char *d[] = {"up", "right", "down", "left"}; snprintf(s, sizeof s, "hat %d %s", (b - 128) / 4 + 1, d[(b - 128) % 4]); }
  return s;
}
std::string kb_bind_text(const KbBind &b) {
  std::string n = b.devname;
  { std::lock_guard<std::mutex> g(g_dm); for (const KbDevice &d : g_devinfo) if (d.key == b.dev) n = d.name; }
  return (n.empty() ? b.dev : n) + ": " + kb_button_name(b.btn);
}
const std::vector<KbEntry> *kb_catalogue() { return g_cat_ready ? &g_cat : nullptr; }
std::vector<KbBind> kb_bindings() { std::lock_guard<std::mutex> g(g_bm); return g_binds; }
void kb_set_binding(const KbBind &b) {
  { std::lock_guard<std::mutex> g(g_bm);
    bool done = false;
    for (KbBind &x : g_binds) if (x.entry == b.entry) { x = b; done = true; }
    if (!done) g_binds.push_back(b);
    save_locked(); g_bver++; }
  kb_ensure_polling();
}
void kb_clear_binding(const std::string &entry) {
  std::lock_guard<std::mutex> g(g_bm);
  g_binds.erase(std::remove_if(g_binds.begin(), g_binds.end(), [&](const KbBind &x) { return x.entry == entry; }), g_binds.end());
  save_locked(); g_bver++;
}
void kb_clear_all() { std::lock_guard<std::mutex> g(g_bm); g_binds.clear(); save_locked(); g_bver++; }
std::vector<KbDevice> kb_devices() { std::lock_guard<std::mutex> g(g_dm); return g_devinfo; }
std::string kb_pressed_text() { std::lock_guard<std::mutex> g(g_dm); return g_live; }
void kb_ensure_polling() {
  if (g_poll.exchange(true)) return;
  g_stop = false;
  g_thr = std::thread(thread_main);
}
void kb_rescan() { g_rescan = true; }
void kb_capture(bool on) { std::lock_guard<std::mutex> g(g_dm); g_cap = on; g_capgot = false; }
bool kb_captured(std::string *dev, std::string *devname, int *btn) {
  std::lock_guard<std::mutex> g(g_dm);
  if (!g_cap || !g_capgot) return false;
  *dev = g_capdev; *devname = g_capname; *btn = g_capbtn;
  g_cap = false; g_capgot = false;
  return true;
}
std::string kb_file() { return g_file; }
std::string kb_status() {
  std::lock_guard<std::mutex> g(g_bm);
  return g_note.empty() ? g_last : g_note;
}

void keybinds_start(const char *work_dir) {
  g_work = work_dir ? work_dir : ".";
  g_file = g_work + "\\keybinds.json";
  load();
  size_t n = kb_bindings().size();
  if (n) { logx(LOGL_INFO, "cockpit", "keybinds: %d controller binding(s) from %s", (int)n, g_file.c_str()); kb_ensure_polling(); }
}

void keybinds_frame() {
  g_frame++;
  if (!g_cat_ready) {
    static int st_lv = -1, booted = 0;     // core booted (msfs.cpp: T154N_STATE 2) = every command handler registered
    if (st_lv < 0) st_lv = lvar_id("T154N_STATE");
    if (lvar_get(st_lv) >= 2) booted++;
    if (booted >= 2) build_catalogue();
    else { std::lock_guard<std::mutex> g(g_dm); g_q.clear(); }   // nothing acts before the systems run
    if (!g_cat_ready) return;
  }
  if (g_aver != g_bver) resync_bindings();
  std::vector<Ev> ev;
  bool cap;
  { std::lock_guard<std::mutex> g(g_dm); ev.assign(g_q.begin(), g_q.end()); g_q.clear(); cap = g_cap; }
  DWORD now = GetTickCount();
  for (const Ev &x : ev) {
    if (cap || now - x.t > 1000) continue;   // capturing in the window / stale (sim was paused in the menu)
    for (Act &a : g_act) {
      if (a.b.btn != x.btn || a.b.dev != x.dev) continue;
      if (x.down && !a.down) {
        if (a.relq) { release(a); a.relq = false; }
        a.down = true; a.pressFrame = g_frame; a.nextRep = now + REP_DELAY; a.repPhase = 0;
        press(a);
        g_last = "last: " + g_cat[a.e].name + " (" + kb_button_name(x.btn) + ")";
        T154_DBG("cockpit", "keybinds: %s pressed -> %s", kb_button_name(x.btn).c_str(), g_cat[a.e].name.c_str());
      } else if (!x.down && a.down) {
        a.down = false;
        if (a.repPhase == 1) { a.repPhase = 0; continue; }       // a repeat had released it already
        if (g_frame - a.pressFrame >= MIN_HOLD) release(a); else a.relq = true;
      }
    }
  }
  for (Act &a : g_act) {
    if (a.relq && g_frame - a.pressFrame >= MIN_HOLD) { a.relq = false; release(a); }
    if (!a.down) continue;
    if (a.repPhase == 1) { a.repPhase = 0; a.pressFrame = g_frame; press(a); continue; }
    if (a.b.rep && (long)(now - a.nextRep) >= 0 && g_frame - a.pressFrame >= MIN_HOLD) { a.nextRep = now + REP_EVERY; repeat(a); }
  }
  if (schook::pre_pull) host_synth_inputs();
  test_frame();
}

void keybinds_stop() {
  if (!g_poll) return;
  g_stop = true;                            // the process ends right after (TerminateProcess): no join, no DirectInput wait
  if (g_thr.joinable()) g_thr.detach();
}

}  // namespace bridge
}  // namespace t154
