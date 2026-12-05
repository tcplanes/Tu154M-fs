// Tu-154M shared cockpit (host <-> slave) for Tu154M_Systems.exe. Design + wire format: native/status/SHARE.md.
//
// A SimLink decorator around the exe's real link (SimConnect or the mock), plus four core seams (src/core/sc_hooks.h).
//   HOST  (authoritative): runs the systems and the MSFS flight model. Publishes every frame tick (30 Hz):
//         the whole dataref store (changes), every A:/E: SimVar the module reads (changes), position / attitude /
//         velocities, cockpit commands, TCAS traffic, who has the controls. Applies the slaves' cockpit inputs (as if
//         clicked here) and, while a slave has the controls, that slave's hardware keys (yoke / rudder / brakes /
//         throttle / gear axes and keys - the module intercepts all of them anyway).
//   SLAVE: its module runs as the X-Plane guest did (tu154b2/crew/ismaster = 1: host-only logic gated off) on the HOST's
//         SimVars (every A:/E: read is answered from the host's values), re-runs the host's cockpit commands, and adopts
//         the host's whole dataref store after its systems each frame (local-only names excepted). Its own aircraft is
//         frozen and placed at the host's position. Its cockpit clicks go to the host (switches move at once locally and
//         are held until the host confirms), its hardware keys only while it has the controls.
//   Control hand-over: any crew member takes the controls (host arbitrates, everyone sees who flies); the holder can
//         give them to anyone. EFB / panel mouse: applied on the host and replayed on every slave.
// Relay: sc/relay/relay.js (password-authenticated, AES-GCM, rooms with 6-digit codes), client in share_net.cpp.
// Settings: relay host / port only from the toolbar menu (Shared > Server), kept in memory for this run, never saved; the
// relay key is the public kOpenRelayKey (04/12 user: no password). --sc-cfg FILE reads them from a file (offline test harness).
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "share.h"
#include "share_net.h"
#include "simlink.h"
#include "core_int.h"
#include "sc_hooks.h"
#include "crew_av.h"
#include "nav_sc.h"
#include <algorithm>
#include <map>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <deque>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace t154 {
namespace efb { bool menu_avatars(); }   // src/sys/efb/menu.cpp: "Crew avatars" option
namespace bridge {
namespace {

using share::JVal;
using share::NetMsg;

double now_s() {
  static LARGE_INTEGER f = [] { LARGE_INTEGER x; QueryPerformanceFrequency(&x); return x; }();
  LARGE_INTEGER c;
  QueryPerformanceCounter(&c);
  return (double)c.QuadPart / (double)f.QuadPart;
}
std::string upper(std::string s) { for (char &c : s) c = (char)toupper((unsigned char)c); return s; }

// ---- byte buffers ----------------------------------------------------------------------------------------------------
struct Out {
  std::vector<uint8_t> b;
  void u8(int v) { b.push_back((uint8_t)v); }
  void u16(int v) { b.push_back((uint8_t)(v >> 8)); b.push_back((uint8_t)v); }
  void i32(int32_t v) { for (int i = 3; i >= 0; i--) b.push_back((uint8_t)((uint32_t)v >> (8 * i))); }
  void f32(float v) { uint32_t u; memcpy(&u, &v, 4); i32((int32_t)u); }
  void f64(double v) { uint64_t u; memcpy(&u, &v, 8); for (int i = 7; i >= 0; i--) b.push_back((uint8_t)(u >> (8 * i))); }
  void str(const char *s) { while (*s) b.push_back((uint8_t)*s++); b.push_back(0); }
  void val(double v) {   // compact value: 0 zero, 1 int8, 2 float32 (exact), 3 float64
    if (v == 0 && !std::signbit(v)) { u8(0); return; }
    if (v == std::trunc(v) && v >= -128 && v <= 127) { u8(1); u8((int)(int8_t)v); return; }
    float f = (float)v;
    if ((double)f == v) { u8(2); f32(f); return; }
    u8(3); f64(v);
  }
  size_t size() const { return b.size(); }
};
struct In {
  const uint8_t *p, *e;
  bool ok = true;
  In(const std::string &s) : p((const uint8_t *)s.data()), e((const uint8_t *)s.data() + s.size()) {}
  bool more() const { return ok && p < e; }
  int u8() { if (p + 1 > e) { ok = false; return 0; } return *p++; }
  int u16() { if (p + 2 > e) { ok = false; return 0; } int v = (p[0] << 8) | p[1]; p += 2; return v; }
  int32_t i32() { if (p + 4 > e) { ok = false; return 0; } uint32_t v = ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3]; p += 4; return (int32_t)v; }
  float f32() { uint32_t u = (uint32_t)i32(); float f; memcpy(&f, &u, 4); return f; }
  double f64() { if (p + 8 > e) { ok = false; return 0; } uint64_t u = 0; for (int i = 0; i < 8; i++) u = (u << 8) | p[i]; p += 8; double d; memcpy(&d, &u, 8); return d; }
  std::string str() { const uint8_t *q = p; while (q < e && *q) q++; if (q >= e) { ok = false; return ""; } std::string s((const char *)p, q - p); p = q + 1; return s; }
  double val() { switch (u8()) { case 0: return 0; case 1: return (double)(int8_t)u8(); case 2: return f32(); case 3: return f64(); default: ok = false; return 0; } }
};

// message kinds (first payload byte)
enum : uint8_t {
  M_HELLO = 'H', M_STATE = 'S', M_NAMES = 'N', M_VDEF = 'v', M_VVAL = 'V', M_FM = 'F', M_CMD = 'C', M_TRAFFIC = 'T',
  M_ROLES = 'O', M_STR = 'Z', M_END = 'E', M_RESYNC = 'R', M_INPUT = 'I', M_KEYS = 'K', M_CTRL = 'Q', M_MOUSE = 'M',
  M_ASK = 'A', M_PROFILE = 'P', M_POSE = 'p', M_TIME = 'W', M_BLOB = 'X', M_YOKE = 'Y', M_TOUCH = 'U', M_NAV = 'G'
};
// control groups (X-Plane shared cockpit: YOKE and THR owned independently)
enum : int { G_YOKE = 1, G_THR = 2 };
// M_CTRL ops (slave -> host)
enum : int { CT_REQUEST = 1, CT_GIVE = 2, CT_ANSWER = 3 };
// M_ASK kinds (host -> member)
enum : int { AK_REQUEST = 1, AK_DECLINED = 2 };
const double ASK_TIMEOUT = 10.0;   // no answer from the holder = granted (an away holder cannot block the crew)
const int TARGET_HOST = 0, TARGET_ALL = 0xFFFF;

// local-only names on a slave (never adopted from the host)
const char *const LOCAL_STATE[] = {"tu154b2/crew/", "tu154sc/", "time/frame_time", "camera", "popup", "cockpit_look", "walk",
                                   "/view_", "sound_volume", "CMND=tu154sc",
                                   // 05/12 user (tablet language not synced, tablet shown on one PC): the whole laptop EFB follows the host -
                                   // language, wallpaper, colours, brightness, orientation, mount too; only its pop-out window ("popup") stays local
};
const char *const LOCAL_AVAR[] = {"CAMERA", "IS CAMERA", "COCKPIT CAMERA", "SIM DISABLED", "SIMULATION RATE", "ACTIVE VIEW"};
// FM sample: what the host sends and the slave writes to its frozen aircraft
struct FmVar { const char *name, *unit; };
const FmVar FMV[] = {{"PLANE LATITUDE", "degrees"}, {"PLANE LONGITUDE", "degrees"}, {"PLANE ALTITUDE", "feet"},
                     {"PLANE PITCH DEGREES", "degrees"}, {"PLANE BANK DEGREES", "degrees"}, {"PLANE HEADING DEGREES TRUE", "degrees"},
                     {"VELOCITY BODY X", "feet per second"}, {"VELOCITY BODY Y", "feet per second"}, {"VELOCITY BODY Z", "feet per second"},
                     {"ROTATION VELOCITY BODY X", "radians per second"}, {"ROTATION VELOCITY BODY Y", "radians per second"},
                     {"ROTATION VELOCITY BODY Z", "radians per second"}};
const int NFM = sizeof(FMV) / sizeof(FMV[0]);
const char *const BLOCK_KEY_ON_SLAVE[] = {"FREEZE", "SLEW", "PAUSE", "SIM_RATE", "SIM_RESET", "REPAIR_AND_REFUEL"};
// slave mirror (04/12). MIRV = every A: read of the model XMLs (tools/port_sc_mirror.js): a slave copies the host's value into
// L:T154SC_A<n> and sets L:T154SC_MIR = 1, so surfaces, flaps / slats, gear, struts, wheels, doors, fans, reversers, lights
// and APU animate as on the host. CTLV = what the slave's own (frozen) MSFS aircraft is driven to, so its engine / APU
// sounds, light halos and flap / gear / spoiler state follow the host (see mirror_ctrl).
struct MirVar { const char *name, *unit; int index; };
const MirVar MIRV[] = {
#include "sc_mirror.inc"
};
const int NMIR = sizeof(MIRV) / sizeof(MIRV[0]);
enum { CT_COMB = 0, CT_N2 = 3, CT_N1 = 6, CT_THR = 9, CT_APU = 12, CT_FLAPS, CT_GEAR, CT_SPOIL, CT_LIGHT, CT_TANK = CT_LIGHT + 8, CT_N = CT_TANK + 6 };
const char *const LIGHT_VAR[8] = {"LIGHT NAV", "LIGHT BEACON", "LIGHT STROBE", "LIGHT LANDING", "LIGHT TAXI", "LIGHT LOGO", "LIGHT WING", "LIGHT RECOGNITION"};
const char *const LIGHT_KEY[8] = {"NAV_LIGHTS_SET", "BEACON_LIGHTS_SET", "STROBES_SET", "LANDING_LIGHTS_SET", "TAXI_LIGHTS_SET", "LOGO_LIGHTS_SET", "WING_LIGHTS_SET", "RECOGNITION_LIGHTS_SET"};
const char *const TANK_VAR[6] = {"FUEL TANK CENTER QUANTITY", "FUEL TANK CENTER2 QUANTITY", "FUEL TANK RIGHT MAIN QUANTITY",
                                 "FUEL TANK LEFT MAIN QUANTITY", "FUEL TANK RIGHT AUX QUANTITY", "FUEL TANK LEFT AUX QUANTITY"};
VarDef ctl_def(int k) {
  if (k < CT_N2) return {VarKind::A, "GENERAL ENG COMBUSTION", "bool", k - CT_COMB + 1};
  if (k < CT_N1) return {VarKind::A, "TURB ENG N2", "percent", k - CT_N2 + 1};
  if (k < CT_THR) return {VarKind::A, "TURB ENG N1", "percent", k - CT_N1 + 1};
  if (k < CT_APU) return {VarKind::A, "GENERAL ENG THROTTLE LEVER POSITION", "percent", k - CT_THR + 1};
  if (k == CT_APU) return {VarKind::A, "APU PCT RPM", "percent over 100", 0};
  if (k == CT_FLAPS) return {VarKind::A, "FLAPS HANDLE INDEX", "number", 0};
  if (k == CT_GEAR) return {VarKind::A, "GEAR HANDLE POSITION", "bool", 0};
  if (k == CT_SPOIL) return {VarKind::A, "SPOILERS HANDLE POSITION", "percent", 0};
  if (k < CT_TANK) return {VarKind::A, LIGHT_VAR[k - CT_LIGHT], "bool", 0};
  return {VarKind::A, TANK_VAR[k - CT_TANK], "gallons", 0};
}

enum Role { OFF = 0, HOST = 1, SLAVE = 2 };
// in-sim UI (toolbar menu): L:T154SC_CMD (+ARG) in, L:T154SC_ST_* out
//   4 request controls (ARG = groups: 1 yoke, 2 throttles, 3 both; 0 = both)   5 give controls (ARG = groups, to the other pilot)
//   7 answer a request (ARG 1 give, 0 keep)   8 set a setting from the text buffer (ARG 1 name, 2 relay host, 3 port, 4 password)
//   9 avatar field (ARG = field * 2^24 + value: 1 look, 2 skin, 3 hair, 4 seat 0 auto..4, 5 tag colour rgb, 6 name tags on,
//     7 preview in the cockpit)   10 design from the text buffer (ARG = byte count: 45 palette bytes + 2048 nibble bytes)
// text buffer = L:T154SC_DZ_SEQ / _OFF / _SUM / _0.._15 (6 bytes per L:var), acknowledged in L:T154SC_DZ_ACK. The exe sends
// the current design back through L:T154SC_DO_OFF / _0.._15 while L:T154SC_DO_WANT = 1 (one chunk per frame, round robin).
enum UiCmd { UI_HOST = 1, UI_JOIN = 2, UI_LEAVE = 3, UI_TAKE = 4, UI_GIVE = 5, UI_RESYNC = 6, UI_ANSWER = 7, UI_SETFIELD = 8,
             UI_AVATAR = 9, UI_DESIGN = 10, UI_MODE = 11 };
const int DZ_VARS = 16, DZ_MAX = 4096;
const int DESIGN_BYTES = 45 + crewav::DW * crewav::DH / 2;   // palette + 2 pixels per byte
// T154SC_ST_STATE: 0 off, 1 connecting, 2 in session, 3 waiting for the host, 4 no config, -1 error
const char *const ST_NAMES[] = {"T154SC_ST_STATE", "T154SC_ST_ROLE", "T154SC_ST_CODE", "T154SC_ST_MEMBERS", "T154SC_ST_PF",
                                "T154SC_ST_PFID", "T154SC_ST_MYID", "T154SC_ST_ERR", "T154SC_ST_PING", "T154SC_ST_KBS"};
enum { ST_STATE, ST_ROLE, ST_CODE, ST_MEMBERS, ST_PF, ST_PFID, ST_MYID, ST_ERR, ST_PING, ST_KBS, ST_N };
// T154SC_ST_ERR: 1 relay unreachable, 2 password rejected, 3 no session with that code, 4 session full, 5 host ended,
// 6 different exe build, 7 wrong aircraft, 8 relay not set in the menu

struct VarRec { VarDef d; bool used = false, ae = false, local = false; std::string key; int h = -1; long gen = -1; };
struct Member { int id; std::string name, role; };
struct FmSample { double t; double v[NFM]; };
struct Pending { double val, until; };
struct RemoteIn { int kind; double v; };
struct MouseEv { int g; float x, y; unsigned f; };
// a crew member's avatar (X-Plane shared cockpit avatar editor: look, skin / hair tone, name-tag colour, painted design)
struct Profile {
  bool have = false;
  int seat = 0;                          // wanted seat: 0 auto, 1 captain, 2 first officer, 3 navigator, 4 engineer
  int look = 2, skin = 0, hair = 0;
  uint8_t tag[3] = {40, 168, 237};
  std::string name;
  uint8_t pal[15][3];
  uint8_t px[crewav::DW * crewav::DH];
  float yaw = 0, pitch = 0;
  float dx = 0, dy = 0, dz = 0;          // head lean (m, aircraft frame: x right, y up, z forward) from the seat's camera
  int live = -1;                         // 05/12: the seat whose camera this pilot is using (0..3, -1 = unknown / outside)
  Profile() { memcpy(pal, crewav::kDefaultPal, sizeof pal); memset(px, 0, sizeof px); }
};
struct CtrlReq { int requester, holder, groups; double until; };

class ShareLink;
ShareLink *g_share = nullptr;

// 3 bytes per L:var (04/12: exact even if a value passes through a 32-bit float between the menu and the exe; with
// 6 bytes per var lost bits made the checksum fail and settings never arrived): text / design transfers
const int BPV = 3;
double pack6(const uint8_t *b, int n) { double v = 0, m = 1; for (int i = 0; i < BPV; i++, m *= 256) v += (i < n ? b[i] : 0) * m; return v; }
void unpack6(double v, uint8_t out[]) {
  if (!(v >= 0) || v > 16777215.0) { memset(out, 0, BPV); return; }
  uint32_t u = (uint32_t)v;
  for (int i = 0; i < BPV; i++) { out[i] = (uint8_t)(u & 255); u >>= 8; }
}
// release version = the commit the release was built from. tools/release/stamp_version.js patches the 7 placeholder
// characters after "T154VER=" in the release exe (and the same placeholder in the package's T154M_Version.js); the menu's
// Info tab shows both (L:T154M_EXE_VER_A / _B = first 4 / last 3 hex digits, 0 / 0 = local build).
volatile const char kT154Ver[] = "T154VER=0000000";
double exe_version() {
  double v = 0;
  for (int i = 8; i < 15; i++) {
    char c = kT154Ver[i];
    int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
    if (d < 0) return 0;
    v = v * 16 + d;
  }
  return v;
}
uint32_t fnv1a(const uint8_t *p, size_t n) { uint32_t h = 2166136261u; for (size_t i = 0; i < n; i++) { h ^= p[i]; h *= 16777619u; } return h; }

// public relay key (not a secret: the relay only needs SOME shared key for its handshake; sessions are guarded by the
// 6-digit code). The relay's relay.cfg password must be this same string.
const char *const kOpenRelayKey = "tu154m-fs-open-relay-v1";

class ShareLink : public SimLink {
 public:
  SimLink *in;
  explicit ShareLink(SimLink *inner) : in(inner) {}

  // ---- SimLink pass-through with the session behaviour ----------------------------------------------------------------
  bool open(const char *n) override { bool ok = in->open(n); if (ok) relink(); return ok; }
  void close() override { in->close(); }
  bool connected() const override { return in->connected(); }
  bool quit_requested() const override { return in->quit_requested(); }
  const SysState &state() const override { return in->state(); }
  int subscribe(const VarDef &d) override {
    int s = in->subscribe(d);
    if (s >= 0) {
      if ((size_t)s >= recs_.size()) recs_.resize(s + 64);
      VarRec &r = recs_[s];
      r.d = d; r.used = true; r.ae = d.kind != VarKind::L; r.h = -1; r.gen = -1;
      r.key = std::string(d.kind == VarKind::A ? "A|" : d.kind == VarKind::E ? "E|" : "L|") + upper(d.name) + "|" + upper(d.unit) + "|" + std::to_string(d.index);
      r.local = false;
      if (r.ae) for (const char *p : LOCAL_AVAR) if (upper(d.name).rfind(p, 0) == 0) r.local = true;
      if (r.ae) var_new_ = true;
    }
    return s;
  }
  double value(int slot) const override {
    if (role_ == SLAVE && ready_ && slot >= 0 && (size_t)slot < recs_.size()) {
      const VarRec &r = recs_[slot];
      if (r.ae && !r.local) {
        if (r.gen != hgen_) resolve(const_cast<VarRec &>(r));
        if (r.h >= 0 && (size_t)r.h < hval_.size() && hhave_[r.h]) return hval_[r.h];
      }
    }
    return in->value(slot);
  }
  void set(const VarDef &d, double v) override {
    if (role_ == SLAVE && ready_ && d.kind == VarKind::A) {   // the frozen slave aircraft is placed by us only
      std::string n = upper(d.name);
      for (int i = 0; i < 6; i++) if (n == FMV[i].name) return;
    }
    in->set(d, v);
  }
  void key_event(const char *name, const int32_t p[5]) override {
    if (role_ == SLAVE && ready_ && name) for (const char *b : BLOCK_KEY_ON_SLAVE) if (strstr(name, b)) return;
    in->key_event(name, p);
  }
  void input_event(const char *name, double v) override { in->input_event(name, v); }
  void watch_keys(const std::vector<std::string> &names) override {
    watched_ = names;
    note_names_.clear();
    in->watch_keys(names);
  }
  uint32_t key_id(const char *name) override { return in->key_id(name); }
  const std::vector<KeyNote> &notes() const override { return notes_; }
  const std::vector<Traffic> &traffic(double radius_m) override {
    const std::vector<Traffic> &t = in->traffic(radius_m);
    if (role_ == HOST) host_traffic_ = t;
    if (role_ == SLAVE && ready_) return slave_traffic_;
    return t;
  }
  bool pump(double *t) override {
    bool frame = in->pump(t);
    if (!mir_sub_ && in->connected()) mirror_subscribe();
    ui_poll();
    net_poll();
    route_notes(frame);
    if (frame && role_ == SLAVE && ready_) place_aircraft();
    return frame;
  }
  void flush() override {
    if (role_ == HOST) host_tick();
    if (role_ == SLAVE) slave_tick();
    crew_tick();
    mirror_tick();
    ui_publish();
    avatars_publish();
    in->flush();
  }

  // ---- setup ----------------------------------------------------------------------------------------------------------
  void configure(int argc, char **argv) {
    std::string cfgp;
    for (int i = 1; i < argc; i++) {
      std::string a = argv[i];
      auto val = [&]() -> std::string { return i + 1 < argc ? argv[++i] : ""; };
      if (a == "--sc-host") start_role_ = HOST;
      else if (a == "--sc-join") { start_role_ = SLAVE; start_code_ = val(); }
      else if (a == "--sc-name") name_ = val();
      else if (a == "--sc-cfg") cfgp = val();
      else if (a == "--sc-take") start_take_ = true;
      else if (a == "--sc-local") mode_ = 1;                       // test harness: locally hosted mode
      else if (a == "--sc-lhost") { mode_ = 1; loc_ip_ = val(); }
      else if (a == "--sc-lport") loc_port_ = atoi(val().c_str());
    }
    const char *la = getenv("LOCALAPPDATA");
    std::string work = std::string(la ? la : ".") + "\\Tu154M_Systems\\work\\";
    cfg_path_ = cfgp;   // 04/12: no sc_server.cfg any more - only the offline test harness passes --sc-cfg
    av_path_ = work + "sc_avatar.cfg";
    cli_name_ = name_;
    if (!cfg_path_.empty()) load_cfg_info();
    else if (!name_.empty()) me_.name = name_;
    if (mode_ == 0 && (cfg_host_.empty() || cfg_port_ <= 0)) { ui_state_ = 4; err_ = 8; }   // the menu shows "enter the relay on the Server tab"
    load_avatar();
  }
  void start_if_requested() {
    if (start_role_ == HOST) begin(HOST, "");
    else if (start_role_ == SLAVE) begin(SLAVE, start_code_);
  }

  // ---- core seams -----------------------------------------------------------------------------------------------------
  void on_pre_pull() {
    if (role_ == HOST) host_inject_inputs();
    if (role_ == SLAVE && ready_) slave_run_commands();
    if (role_ == SLAVE) force_local_roles();
  }
  bool on_input(int kind, const char *name, int idx, const char *lvar, double v) {
    if (role_ != SLAVE || !net_.up() || !in_room_) return false;
    Out &o = inputs_;
    if (o.size() == 0) o.u8(M_INPUT);
    o.u8(kind); o.f64(v); o.str(lvar ? lvar : "");
    if (kind == LV_DREF) {   // shown at once, held against the host's older value until it confirms
      if (v == -77) return false;
      std::string n = name ? name : "";
      if (idx >= 0) n += "[" + std::to_string(idx) + "]";
      int id = t154::dyn(n.c_str(), 'f');
      if (id >= 0) pending_[id] = {v, now_s() + 1.5};
      return false;
    }
    return true;   // commands and sim rows run on the host (the host's broadcast comes back)
  }
  void on_cmd(const char *name, int phase) {
    if (role_ != HOST || !in_room_) return;
    if (cmds_.size() == 0) cmds_.u8(M_CMD);
    cmds_.u8(phase); cmds_.str(name);
  }
  void on_post_systems() {
    schook::session = in_room_ && role_ != OFF;   // 04/12 user: VSI needle not synced (tcas.cpp crew path keyed on it)
    if (role_ == SLAVE && ready_) slave_adopt();
    if (role_ == SLAVE) force_local_roles();
  }

  // ---- mouse ----------------------------------------------------------------------------------------------------------
  bool mouse_local(int g, float x, float y, unsigned f) {
    if (!in_room_ || !net_.up()) return true;
    Out o; o.u8(M_MOUSE); o.u8(g); o.f32(x); o.f32(y); o.i32((int32_t)f);
    if (role_ == HOST) { net_.data(TARGET_ALL, o.b.data(), o.size()); return true; }
    if (role_ == SLAVE) { net_.data(TARGET_HOST, o.b.data(), o.size()); return false; }
    return true;
  }
  // 05/12 user (crew taps on the 3D tablet did nothing): 3D screen touches, same route as the mouse
  bool touch_local(int a, int k, float x, float y, float v) {
    if (!in_room_ || !net_.up()) return true;
    Out o; o.u8(M_TOUCH); o.u8(a); o.u8(k); o.f32(x); o.f32(y); o.f32(v);
    if (role_ == HOST) { net_.data(TARGET_ALL, o.b.data(), o.size()); return true; }
    if (role_ == SLAVE) { net_.data(TARGET_HOST, o.b.data(), o.size()); if (touch_logs_ < 3) { touch_logs_++; log("tablet: touch %d sent to the host", k); } return false; }
    return true;
  }
  bool touch_remote(int *a, int *k, float *x, float *y, float *v) {
    if (touch_q_.empty()) return false;
    TouchEv e = touch_q_.front(); touch_q_.pop_front();
    *a = e.a; *k = e.k; *x = e.x; *y = e.y; *v = e.v;
    return true;
  }
  bool mouse_remote(int *g, float *x, float *y, unsigned *f) {
    if (mouse_q_.empty()) return false;
    MouseEv m = mouse_q_.front(); mouse_q_.pop_front();
    *g = m.g; *x = m.x; *y = m.y; *f = m.f;
    return true;
  }

 private:
  // config / session
  std::string cfg_path_, name_, start_code_;
  Role start_role_ = OFF;
  bool start_take_ = false;
  share::Net net_;
  share::Relay relay_;   // 05/12 locally hosted mode: this exe is the relay
  int mode_ = 0;         // 0 remote relay, 1 locally hosted (host runs the relay, guests enter the host IP)
  std::string loc_ip_, my_ip_;
  int loc_port_ = 47154;
  double my_ip_t_ = -100;
  Role role_ = OFF;
  bool in_room_ = false, ready_ = false, host_online_ = false, net_started_ = false;
  std::string code_, token_;
  int my_id_ = 0, pf_id_ = 1, err_ = 0, ui_state_ = 0;
  std::vector<Member> members_;
  double last_ping_ = 0, ping_ms_ = 0, last_rx_ = 0;
  // SimVars
  std::vector<VarRec> recs_;
  bool var_new_ = false;
  // host side
  std::vector<double> sent_;            // last value sent per wire id
  std::vector<uint8_t> sent_have_;
  int names_sent_ = 0;
  std::vector<double> vsent_;           // last SimVar value sent per slot
  std::vector<uint8_t> vdef_sent_;
  std::vector<std::string> str_sent_;
  double tick_t_ = 0, traffic_t_ = 0;
  std::vector<Traffic> host_traffic_;
  Out cmds_, inputs_;
  std::unordered_map<std::string, std::deque<RemoteIn>> rin_;   // host: slave inputs per L:var
  std::unordered_map<std::string, int> lvid_;
  std::deque<std::pair<std::string, KeyNote>> rnotes_;          // host: the flying slave's keys (by name)
  int fm_slots_[NFM];
  bool fm_sub_ = false;
  // mirror (both roles subscribe, so the host sends the values; a slave drives its own aircraft / model from them)
  int mir_slots_[NMIR > 0 ? NMIR : 1], ctl_slots_[CT_N];
  bool mir_sub_ = false;
  double mir_t_ = 0, mir_apu_prev_ = 0, mir_cool_[CT_N] = {}, thr_trim_[3] = {};
  struct EngM { bool crank = false, ign = false; double since = -1, rest = 0; } engm_[3];
  // slave side
  std::vector<double> hv_;              // host state per wire id
  std::vector<uint8_t> hhv_;
  std::vector<int> lid_;                // wire id -> local state id (-1 unresolved, -2 local-only)
  std::vector<std::string> dyn_names_;  // host dyn wire names (index = wire id - dyn base)
  std::unordered_map<std::string, int> hkey_;   // SimVar key -> host index
  std::vector<double> hval_;
  std::vector<uint8_t> hhave_;
  long hgen_ = 0;
  std::vector<std::string> hstr_;
  std::vector<uint8_t> hstr_have_;
  std::unordered_map<int, Pending> pending_;
  std::deque<std::pair<int, std::string>> rcmds_;
  std::unordered_set<std::string> held_;
  std::vector<Traffic> slave_traffic_;
  std::deque<FmSample> fm_;
  double fm_off_ = 1e9;
  bool frozen_ = false;
  // notes
  std::vector<std::string> watched_;
  mutable std::unordered_map<uint32_t, std::string> note_names_;
  std::vector<KeyNote> notes_;
  std::deque<MouseEv> mouse_q_;
  struct TouchEv { int a, k; float x, y, v; };
  std::deque<TouchEv> touch_q_;
  int touch_logs_ = 0;
  // ui
  int ui_slots_[2] = {-1, -1};
  double st_last_[ST_N];
  bool st_init_ = false;
  double ui_wait_zero_ = 0;
  long long kb_t0_bytes_ = 0;
  double kb_t0_ = 0, kbs_ = 0;
  long kb_n_ = 0;
  // controls: yoke (pf_id_) and throttles owned independently, takeover requests answered GIVE / KEEP by the holder
  int thr_id_ = 1;
  std::vector<CtrlReq> reqs_;                   // host: open requests
  int ask_from_ = 0, ask_groups_ = 0;           // a request for my controls, waiting for my answer
  double ask_until_ = 0;
  int decl_groups_ = 0, decl_by_ = 0;           // my request was declined (shown for a few seconds)
  double decl_until_ = 0;
  // relay settings (menu, memory only) shown in the menu: never the password itself
  std::string av_path_, cli_name_, cfg_host_, cfg_name_, cfg_pass_;   // relay settings: memory only (cfg_pass_ never published / logged)
  int cfg_port_ = 0;
  bool cfg_pw_ = false;
  // avatars
  Profile me_;
  bool tags_on_ = true, preview_ = false;
  std::map<int, Profile> prof_;                 // other crew members by id
  double prof_t_ = 0, pose_t_ = 0, pose_sent_t_ = 0;
  float pose_sent_[2] = {1e9f, 1e9f};
  bool prof_dirty_ = true;
  int cam_slots_[2] = {-1, -1}, view_slots_[2] = {-1, -1};
  int live_seat_ = -1; bool cam_moved_ = false, dyn_seen_ = false; const char *pose_src_ = ""; int seat_sent_ = -9; double cam_ready_t_ = -1;
  int seat_of_me_ = -1;
  // time sync
  int time_slots_[3] = {-1, -1, -1};
  double time_t_ = 0, time_set_t_ = -100;
  // menu text buffer / design read-back
  int dz_slots_[DZ_VARS + 4];
  bool dz_sub_ = false;
  double dz_seq_ = 0;
  uint8_t dz_[DZ_MAX];
  int do_slot_ = -1, do_chunk_ = 0;
  std::unordered_map<std::string, double> pub_;   // published L:vars (changes only)

  static int wire_dyn_base() { return D_COUNT + DA_TOTAL; }
  void log(const char *fmt, ...) {
    char b[400];
    va_list a; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a);
    host_log("share", b);
  }
  void relink() {   // a new sim connection: our own subscriptions died with the old one
    fm_sub_ = false;
    ui_slots_[0] = ui_slots_[1] = -1;
    st_init_ = false;
    cam_slots_[0] = cam_slots_[1] = -1; view_slots_[0] = view_slots_[1] = -1;
    time_slots_[0] = time_slots_[1] = time_slots_[2] = -1;
    dz_sub_ = false; do_slot_ = -1;
    pub_.clear();
  }

  // ---- config + session start / stop ------------------------------------------------------------------------------------
  bool read_cfg(std::string *host, int *port, std::string *pw) {
    FILE *f = fopen(cfg_path_.c_str(), "rb");
    if (!f) return false;
    char line[512];
    while (fgets(line, sizeof line, f)) {
      std::string l = line;
      while (!l.empty() && (l.back() == '\n' || l.back() == '\r' || l.back() == ' ')) l.pop_back();
      size_t s = l.find_first_not_of(" \t");
      if (s == std::string::npos || l[s] == '#') continue;
      size_t eq = l.find('=');
      if (eq == std::string::npos) continue;
      std::string k = l.substr(s, eq - s), v = l.substr(eq + 1);
      while (!k.empty() && (k.back() == ' ' || k.back() == '\t')) k.pop_back();
      size_t vs = v.find_first_not_of(" \t");
      v = vs == std::string::npos ? "" : v.substr(vs);
      if (k == "host") *host = v;
      else if (k == "port") *port = atoi(v.c_str());
      else if (k == "password") *pw = v;
      else if (k == "name") cfg_name_ = v;
    }
    fclose(f);
    name_ = !cli_name_.empty() ? cli_name_ : cfg_name_;
    return !host->empty() && *port > 0 && !pw->empty();
  }
  // what the menu shows: host, port, name, whether a password is set (the password is wiped at once)
  void load_cfg_info() {
    std::string h, pw;
    int p = 0;
    cfg_name_.clear();
    read_cfg(&h, &p, &pw);
    cfg_host_ = h; cfg_port_ = p; cfg_pw_ = !pw.empty(); cfg_pass_ = pw;
    if (!pw.empty()) SecureZeroMemory(&pw[0], pw.size());
    if (me_.name.empty() || me_.name == "Pilot") me_.name = name_.empty() ? "Pilot" : name_;
  }
  void begin(Role r, const std::string &code) {
    end_session(false);
    // 04/12 user: the relay settings come only from the menu (Shared > Server), are used for this run and never saved
    // 04/12 user: "remove the relay password - not needed": the relay runs with the public key below unless one is entered
    std::string host = cfg_host_, pw = cfg_pass_.empty() ? std::string(kOpenRelayKey) : cfg_pass_;
    int port = cfg_port_;
    if (mode_ == 1) {   // 05/12 user: "locally hosted mode - host HOSTS the server ... guests type in the host's ip address"
      pw = kOpenRelayKey; port = loc_port_;
      if (r == HOST) {
        std::string why;
        if (!relay_.start(loc_port_, pw, &why)) { err_ = 9; ui_state_ = 4; log("ERROR: cannot host the session: %s", why.c_str()); return; }
        host = "127.0.0.1";
        my_ip_ = share::local_ipv4(); my_ip_t_ = now_s();
        log("hosting locally: guests connect to %s port %d (open/forward TCP %d for guests outside your network)", my_ip_.c_str(), loc_port_, loc_port_);
      } else host = loc_ip_;
    }
    if (host.empty() || port <= 0) {
      err_ = 8; ui_state_ = 4;
      log("no relay settings - enter server and port in the toolbar menu: Shared > Server");
      return;
    }
    if (!me_.name.empty()) name_ = me_.name;
    if (name_.empty()) name_ = "Pilot";
    role_ = r; code_ = r == SLAVE ? code : ""; token_.clear();
    schook::slave = r == SLAVE;
    err_ = 0; ui_state_ = 1; in_room_ = false; ready_ = false; pf_id_ = 1; thr_id_ = 1; my_id_ = 0;
    reqs_.clear(); ask_from_ = 0; decl_until_ = 0; prof_.clear(); prof_dirty_ = true;
    log("session: connecting as %s%s%s", r == HOST ? "HOST" : "SLAVE", r == SLAVE ? " to session " : "", r == SLAVE ? code.c_str() : "");
    net_.start(host, port, pw, name_);
    SecureZeroMemory(&pw[0], pw.size());
    net_started_ = true;
  }
  void end_session(bool say) {
    if (net_started_) {
      if (net_.up() && in_room_) { net_.ctrl("{\"op\":\"leave\"}"); Sleep(50); }
      net_.stop();
      net_started_ = false;
    }
    if (relay_.running()) relay_.stop();
    if (role_ == SLAVE) slave_release();
    navsc::remote_mode(false); nav_wait_.clear(); nav_rx_.clear();
    if (say && role_ != OFF) log("session ended");
    role_ = OFF; schook::slave = false; in_room_ = false; ready_ = false; code_.clear(); token_.clear(); members_.clear(); pf_id_ = 1; thr_id_ = 1; my_id_ = 0;
    reqs_.clear(); ask_from_ = 0; decl_until_ = 0; prof_.clear();
    ui_state_ = 0;
    rin_.clear(); rnotes_.clear(); rcmds_.clear(); held_.clear(); mouse_q_.clear(); touch_q_.clear(); pending_.clear(); cam_moved_ = false; cam_ready_t_ = -1; live_seat_ = -1; seat_sent_ = -9;
    cmds_.b.clear(); inputs_.b.clear();
  }
  void slave_release() {
    if (frozen_) freeze(false);
    mirror_release();
    t154::set(D_tu154b2_crew_ismaster, 0);
    t154::set(D_tu154b2_crew_hascontrol_1, 0);
    t154::set(D_tu154sc_active, 0);
    for (auto &h : held_) cmd_run_name(h.c_str(), END);
    held_.clear();
    hhv_.assign(hhv_.size(), 0);
    hhave_.assign(hhave_.size(), 0);
    hkey_.clear(); hgen_++;
    fm_.clear(); fm_off_ = 1e9;
  }
  void force_local_roles() {
    t154::set(D_tu154b2_crew_ismaster, 1);       // X-Plane guest semantics: host-only logic off
    t154::set(D_tu154b2_crew_hascontrol_1, 1);   // no flight-control / brake outputs from the slave module
    t154::set(D_tu154sc_active, 1);
  }
  bool i_fly() const { return role_ == OFF || !in_room_ || pf_id_ == my_id_; }

  // ---- network --------------------------------------------------------------------------------------------------------
  void net_poll() {
    if (!net_started_) return;
    NetMsg m;
    int n = 0;
    while (n++ < 2000 && net_.poll(&m)) {
      last_rx_ = now_s();
      if (m.type == 100) on_connected();
      else if (m.type == 101) on_disconnected(m.body);
      else if (m.type == 1) on_ctrl(m.body);
      else if (m.type == 2) on_data(m.from, m.body);
    }
    double t = now_s();
    if (net_.up() && t - last_ping_ > 5) { last_ping_ = t; char b[80]; snprintf(b, sizeof b, "{\"op\":\"ping\",\"t\":%.3f}", t); net_.ctrl(b); }
    if (t - kb_t0_ > 5) { long long b = net_.tx_bytes() + net_.rx_bytes(); kbs_ = (b - kb_t0_bytes_) / 1024.0 / (t - kb_t0_); kb_t0_bytes_ = b; kb_t0_ = t;
      if (in_room_ && ++kb_n_ % 6 == 0) log("traffic %.0f KB/s (both directions), ping %.0f ms, crew %d", kbs_, ping_ms_, (int)members_.size()); }
  }
  void on_connected() {
    log("relay connected (authenticated, encrypted)");
    net_.ctrl("{\"op\":\"hello\",\"v\":1,\"ac\":\"T154M\",\"name\":" + share::json_str(name_) + "}");
    if (role_ == HOST) {
      if (!code_.empty() && !token_.empty()) net_.ctrl("{\"op\":\"host\",\"code\":\"" + code_ + "\",\"token\":\"" + token_ + "\"}");
      else net_.ctrl("{\"op\":\"host\"}");
    } else if (role_ == SLAVE) net_.ctrl("{\"op\":\"join\",\"code\":" + share::json_str(code_) + "}");
  }
  void on_disconnected(const std::string &why) {
    if (why.find("password") != std::string::npos || why.find("prove") != std::string::npos) err_ = 2;
    else if (!in_room_) err_ = 1;
    if (in_room_) log("relay connection lost (%s) - reconnecting", why.c_str());
    else if (ui_state_ != -1) log("relay: %s - retrying", why.c_str());
    in_room_ = false;
    ui_state_ = err_ == 2 ? -1 : 1;
    if (err_ == 2) { log("ERROR: the relay rejected the password - check it in Shared > Server"); net_.stop(); net_started_ = false; }
  }
  void on_ctrl(const std::string &js) {
    JVal j;
    if (!share::json_parse(js, &j)) return;
    std::string op = j.str("op");
    if (op == "pong") { ping_ms_ = (now_s() - j.num("t")) * 1000; return; }
    if (op == "welcome") return;
    if (op == "room") {
      bool resumed = j.num("resumed") != 0;
      code_ = j.str("code"); my_id_ = (int)j.num("id");
      if (role_ == HOST) { token_ = j.str("token"); host_online_ = true; }
      else host_online_ = j.num("host_online", 1) != 0;
      in_room_ = true; err_ = 0; ui_state_ = (role_ == SLAVE && !host_online_) ? 3 : 2;
      log("session %s: %s (crew id %d)%s", code_.c_str(), role_ == HOST ? "HOST - give this code to the crew" : "joined as SLAVE", my_id_,
          resumed ? " - resumed" : "");
      if (role_ == HOST) { sent_have_.assign(sent_have_.size(), 0); if (!resumed) pf_id_ = 1; send_roles(TARGET_ALL); }
      if (role_ == SLAVE) { ready_ = false; request_resync(); }
      return;
    }
    if (op == "members") {
      members_.clear();
      for (const JVal &m : j["list"].a) members_.push_back({(int)m.num("id"), m.str("name"), m.str("role")});
      if (role_ == HOST) {
        bool ch = false;
        if (!present(pf_id_)) { log("the pilot flying left - yoke back to the host"); pf_id_ = 1; ch = true; }
        if (!present(thr_id_)) { log("the throttle holder left - throttles back to the host"); thr_id_ = 1; ch = true; }
        if (ch) send_roles(TARGET_ALL);
      }
      for (auto it = prof_.begin(); it != prof_.end();) it = present(it->first) ? std::next(it) : prof_.erase(it);
      prof_dirty_ = true;   // newcomers need my avatar
      std::string l;
      for (auto &m : members_) l += (l.empty() ? "" : ", ") + m.name + "#" + std::to_string(m.id) + (m.role == "host" ? " (host)" : "");
      log("crew: %s", l.c_str());
      return;
    }
    if (op == "host_lost") { host_online_ = false; ui_state_ = 3; log("host lost - holding the last state, waiting for the host"); return; }
    if (op == "host_back") { host_online_ = true; ui_state_ = 2; log("host is back"); request_resync(); return; }
    if (op == "closed") { log("session closed by the relay: %s", j.str("why").c_str()); err_ = 5; end_session(false); err_ = 5; return; }
    if (op == "error") {
      std::string c = j.str("code");
      err_ = c == "no_room" ? 3 : c == "room_full" ? 4 : c == "aircraft" ? 7 : 1;
      log("ERROR: relay: %s", j.str("msg").c_str());
      end_session(false);
      ui_state_ = -1;
      return;
    }
  }
  void request_resync() { uint8_t r = M_RESYNC; net_.data(TARGET_HOST, &r, 1); }
  void send_roles(int target) {
    Out o; o.u8(M_ROLES); o.u16(pf_id_); o.u16(thr_id_);
    net_.data(target, o.b.data(), o.size());
  }
  bool present(int id) const {
    if (id == 1 && (role_ == HOST || host_online_)) return true;
    for (auto &m : members_) if (m.id == id) return true;
    return false;
  }

  void on_data(int from, const std::string &body) {
    if (body.empty()) return;
    uint8_t k = (uint8_t)body[0];
    In r(body);
    r.u8();
    if (k == M_PROFILE) { recv_profile(from, r); return; }
    if (k == M_NAV) { recv_nav(from, r); return; }
    if (k == M_POSE) {
      float y = r.f32(), p = r.f32();
      if (r.ok && std::isfinite(y) && std::isfinite(p)) { Profile &pr = prof_[from]; pr.yaw = y; pr.pitch = p;
        if (pose_rx_logs_ < 3 && (y != 0 || p != 0)) { pose_rx_logs_++; log("head: %s looks yaw %.1f pitch %.1f", member_name(from).c_str(), y, p); }
        float x = r.f32(), h = r.f32(), z = r.f32();   // older builds send no offsets
        if (r.ok && std::isfinite(x) && std::isfinite(h) && std::isfinite(z)) { pr.dx = std::clamp(x, -2.5f, 2.5f); pr.dy = std::clamp(h, -1.2f, 1.2f); pr.dz = std::clamp(z, -4.5f, 4.5f); }   // RC-21: the whole camera offset (body + head)
        float st = r.f32();   // RC-18+: the seat whose camera they use
        if (r.ok && std::isfinite(st)) { int ns = (int)std::lround(st); ns = ns >= 0 && ns < crewav::SEATS ? ns : -1;
          if (ns != pr.live && seat_rx_logs_ < 6) { seat_rx_logs_++; log("head: %s sits in seat %d", member_name(from).c_str(), ns); }
          if (ns >= 0) pr.live = ns; } }   // -1 (outside view, older builds) keeps the last seat
      return;
    }
    if (role_ == HOST) {
      switch (k) {
        case M_RESYNC: send_snapshot(from); send_profile(from); break;
        case M_INPUT:
          while (r.more()) { int kind = r.u8(); double v = r.f64(); std::string lv = r.str(); if (r.ok && !lv.empty()) rin_[lv].push_back({kind, v}); }
          break;
        case M_KEYS:   // each key only from the holder of its group (yoke / throttles)
          while (r.more()) {
            std::string n = r.str(); KeyNote kn{}; for (int i = 0; i < 5; i++) kn.data[i] = r.i32();
            if (r.ok && from == (is_thr_key(n) ? thr_id_ : pf_id_)) rnotes_.push_back({n, kn});
          }
          break;
        case M_CTRL: {
          int op = r.u8(), tgt = r.u16(), grp = r.u8(), ans = r.u8();
          if (!r.ok) break;
          if (op == CT_REQUEST) ctrl_request(from, grp);
          else if (op == CT_GIVE) ctrl_give(from, tgt, grp);
          else if (op == CT_ANSWER) ctrl_answer(from, tgt, grp, ans != 0);
          break;
        }
        case M_MOUSE: {
          int g = r.u8(); float x = r.f32(), y = r.f32(); unsigned f = (unsigned)r.i32();
          if (!r.ok) break;
          mouse_q_.push_back({g, x, y, f});
          net_.data(TARGET_ALL, (const uint8_t *)body.data(), body.size());   // every slave replays it (the sender too)
          break;
        }
        case M_TOUCH: {
          int a = r.u8(), kk = r.u8(); float x = r.f32(), y = r.f32(), v = r.f32();
          if (!r.ok) break;
          touch_q_.push_back({a, kk, x, y, v});
          if (touch_logs_ < 3) { touch_logs_++; log("tablet: touch %d from %s", kk, member_name(from).c_str()); }
          net_.data(TARGET_ALL, (const uint8_t *)body.data(), body.size());   // every slave replays it (the sender too)
          break;
        }
      }
      return;
    }
    if (role_ != SLAVE || from != 1) return;
    switch (k) {
      case M_HELLO: {
        int dc = r.i32(), da = r.i32(), ds = r.i32();
        if (dc != D_COUNT || da != DA_TOTAL || ds != DS_COUNT) {
          err_ = 6; ui_state_ = -1;
          log("ERROR: the host runs a different Tu154M_Systems build (%d/%d/%d vs %d/%d/%d) - update both", dc, da, ds, (int)D_COUNT, DA_TOTAL, (int)DS_COUNT);
          end_session(false); err_ = 6; ui_state_ = -1;
        }
        break;
      }
      case M_NAMES:
        while (r.more()) { int w = r.u16(); std::string n = r.str(); if (!r.ok) break; size_t j = w - wire_dyn_base(); if (j >= dyn_names_.size()) dyn_names_.resize(j + 1); dyn_names_[j] = n; if ((size_t)w < lid_.size()) lid_[w] = -1; }
        break;
      case M_STATE:
        while (r.more()) {
          int w = r.u16(); double v = r.val();
          if (!r.ok) break;
          if ((size_t)w >= hv_.size()) { hv_.resize(w + 256, 0); hhv_.resize(w + 256, 0); lid_.resize(w + 256, -1); }
          hv_[w] = v; hhv_[w] = 1;
        }
        break;
      case M_STR:
        while (r.more()) { int i = r.u16(); std::string s = r.str(); if (!r.ok) break; if ((size_t)i >= hstr_.size()) { hstr_.resize(i + 1); hstr_have_.resize(i + 1, 0); } hstr_[i] = s; hstr_have_[i] = 1; }
        break;
      case M_VDEF:
        while (r.more()) {
          int h = r.u16(); int kind = r.u8(); int idx = r.i32(); std::string n = r.str(), u = r.str();
          if (!r.ok) break;
          std::string key = std::string(kind == 0 ? "A|" : "E|") + upper(n) + "|" + upper(u) + "|" + std::to_string(idx);
          hkey_[key] = h;
          if ((size_t)h >= hval_.size()) { hval_.resize(h + 64, 0); hhave_.resize(h + 64, 0); }
        }
        hgen_++;
        break;
      case M_VVAL:
        while (r.more()) { int h = r.u16(); double v = r.val(); if (!r.ok) break; if ((size_t)h >= hval_.size()) { hval_.resize(h + 64, 0); hhave_.resize(h + 64, 0); } hval_[h] = v; hhave_[h] = 1; }
        break;
      case M_FM: {
        FmSample s; s.t = r.f64();
        for (int i = 0; i < NFM; i++) s.v[i] = r.f64();
        if (!r.ok) break;
        double off = now_s() - s.t;
        fm_off_ = std::min(fm_off_ + 0.0005, off);   // lowest delay seen, slowly forgiving
        fm_.push_back(s);
        while (fm_.size() > 64) fm_.pop_front();
        break;
      }
      case M_CMD:
        while (r.more()) { int ph = r.u8(); std::string n = r.str(); if (!r.ok) break; rcmds_.push_back({ph, n}); }
        break;
      case M_TRAFFIC: {
        int n = r.u16();
        std::vector<Traffic> t;
        for (int i = 0; i < n && r.ok; i++) { Traffic x; x.lat = r.f64(); x.lon = r.f64(); x.alt_m = r.f64(); x.vs_fpm = r.f64(); t.push_back(x); }
        if (r.ok) slave_traffic_ = t;
        break;
      }
      case M_ROLES: {
        int pf = r.u16(), th = r.u16();
        if (!r.ok) break;
        if (pf != pf_id_) log(pf == my_id_ ? "YOU HAVE THE CONTROLS" : "controls: %s", pf == my_id_ ? "" : member_name(pf).c_str());
        if (th != thr_id_) log(th == my_id_ ? "YOU HAVE THE THROTTLES" : "throttles: %s", th == my_id_ ? "" : member_name(th).c_str());
        pf_id_ = pf; thr_id_ = th;
        if (ask_from_ && !(holds(my_id_) & ask_groups_)) ask_from_ = 0;   // nothing left to answer
        break;
      }
      case M_ASK: {
        int kind = r.u8(), who = r.u16(), grp = r.u8();
        if (!r.ok) break;
        if (kind == AK_REQUEST) { ask_from_ = who; ask_groups_ = grp; ask_until_ = now_s() + ASK_TIMEOUT; log("%s asks for the %s", member_name(who).c_str(), groups_txt(grp)); }
        else if (kind == AK_DECLINED) { decl_by_ = who; decl_groups_ = grp; decl_until_ = now_s() + 6; log("%s keeps the %s", member_name(who).c_str(), groups_txt(grp)); }
        break;
      }
      case M_TIME: { double z = r.f64(); int doy = r.u16(), yr = r.u16(); if (r.ok) time_follow(z, doy, yr); break; }
      case M_MOUSE: { int g = r.u8(); float x = r.f32(), y = r.f32(); unsigned f = (unsigned)r.i32(); if (r.ok) mouse_q_.push_back({g, x, y, f}); break; }
      case M_BLOB: recv_blobs(r); break;
      case M_TOUCH: { int a = r.u8(), kk = r.u8(); float x = r.f32(), y = r.f32(), v = r.f32(); if (r.ok) touch_q_.push_back({a, kk, x, y, v}); break; }
      case M_YOKE: { float a = r.f32(), b = r.f32(), c = r.f32(); if (r.ok) { yoke_in_[0] = a; yoke_in_[1] = b; yoke_in_[2] = c; yoke_have_ = true; } break; }
      case M_END:
        if (!ready_) {
          ready_ = true;
          lid_.assign(lid_.size(), -1);
          freeze(true);
          log("host state adopted - the cockpit follows the host");
          navsc::remote_mode(true);
          if (start_take_) { start_take_ = false; take_controls(); }
        }
        break;
    }
  }
  // ---- nav data from the host (05/12 user: "navdata must be synced to host when flying on shared cockpit") ----------------
  // guest -> host: 'Q' name. host -> guest: 'D' name, u8 st (1 data, 2 none), i32 total, i32 offset, i32 length, bytes
  struct NavWait { int from; std::string name; double t; int st = 0, off = 0; std::string data; };
  std::vector<NavWait> nav_wait_;
  std::unordered_map<std::string, std::string> nav_rx_;
  void recv_nav(int from, In &r) {
    int sub = r.u8();
    std::string name = r.str();
    if (!r.ok || name.empty() || name.size() > 64) return;
    if (sub == 'Q' && role_ == HOST) {
      if (name.compare(0, 3, "AWY") == 0) { navsc::host_awy(from, name); return; }
      for (auto &w : nav_wait_) if (w.from == from && w.name == name) return;
      NavWait nw; nw.from = from; nw.name = name; nw.t = now_s(); nav_wait_.push_back(nw);
      log("nav: %s asks for %s", member_name(from).c_str(), name.c_str());
    } else if (sub == 'A' && role_ == SLAVE) {
      while (r.ok && r.more()) { int n = r.u16(); if (!r.ok || r.e - r.p < n) break; navsc::remote_awy(std::string((const char *)r.p, n)); r.p += n; }
    } else if (sub == 'D' && role_ == SLAVE) {
      int st = r.u8(), total = r.i32(), off = r.i32(), len = r.i32();
      if (!r.ok || total < 0 || total > (64 << 20) || off < 0 || len < 0 || off + len > total || r.e - r.p < len) return;
      std::string &b = nav_rx_[name];
      if ((int)b.size() != total) b.assign(total, 0);
      if (len) memcpy(&b[off], r.p, len);
      if (off + len == total) {
        navsc::remote_put(name, st, b);
        log("nav: %s from the host (%d bytes)", name.c_str(), st == 1 ? total : 0);
        nav_rx_.erase(name);
      }
    }
  }
  // big files (the whole fix list) go out a few 40 KB pieces per tick so the cockpit sync keeps flowing
  void nav_answer() {
    int budget = 3;
    for (size_t i = 0; i < nav_wait_.size() && budget > 0;) {
      NavWait &w = nav_wait_[i];
      if (!w.st) {
        w.st = navsc::host_fetch(w.name, &w.data);
        if (!w.st && now_s() - w.t < 60) { i++; continue; }
        if (!w.st) w.st = 2;   // 60 s without an answer from the simulator: none
        if (w.st != 1) w.data.clear();
      }
      const int CH = 40000, total = (int)w.data.size();
      do {
        int len = std::min(CH, total - w.off);
        Out o; o.u8(M_NAV); o.u8('D'); o.str(w.name.c_str()); o.u8(w.st); o.i32(total); o.i32(w.off); o.i32(len);
        o.b.insert(o.b.end(), w.data.begin() + w.off, w.data.begin() + w.off + len);
        net_.data(w.from, o.b.data(), o.size());
        w.off += len; budget--;
      } while (w.off < total && budget > 0);
      if (w.off >= total) { log("nav: %s sent to %s (%d bytes)", w.name.c_str(), member_name(w.from).c_str(), total); nav_wait_.erase(nav_wait_.begin() + i); }
    }
    // airway / hold results, grouped per crew member
    std::map<int, Out> per;
    int tag; std::string rec;
    for (int k = 0; k < 4000 && navsc::host_awy_take(&tag, &rec); k++) {
      Out &o = per[tag];
      if (o.b.empty()) { o.u8(M_NAV); o.u8('A'); o.str("-"); }
      o.u16((int)rec.size()); o.b.insert(o.b.end(), rec.begin(), rec.end());
      if (o.size() > 40000) { net_.data(tag, o.b.data(), o.size()); o.b.clear(); }
    }
    for (auto &kv : per) if (kv.second.size() > 3) net_.data(kv.first, kv.second.b.data(), kv.second.size());
  }
  std::string member_name(int id) {
    for (auto &m : members_) if (m.id == id) { auto pr = prof_.find(id); return (pr != prof_.end() && !pr->second.name.empty() ? pr->second.name : m.name) + (id == 1 ? " (host)" : ""); }
    return id == 1 ? "host" : "crew #" + std::to_string(id);
  }

  // ---- control hand-over (X-Plane shared cockpit: YOKE and THR owned independently) ---------------------------------------
  // A crew member REQUESTS a group; the host passes the request to the holder, who answers GIVE or KEEP. An absent holder,
  // or no answer within ASK_TIMEOUT, grants it. The holder (or the host) can GIVE a group to anyone at any time.
  int holds(int id) const { return (pf_id_ == id ? G_YOKE : 0) | (thr_id_ == id ? G_THR : 0); }
  static const char *groups_txt(int g) { return g == (G_YOKE | G_THR) ? "yoke and throttles" : g == G_THR ? "throttles" : "yoke"; }
  void set_owner(int groups, int id) {
    int py = pf_id_, pt = thr_id_;
    if (groups & G_YOKE) pf_id_ = id;
    if (groups & G_THR) thr_id_ = id;
    if (pf_id_ != py) { log("controls: %s", member_name(pf_id_).c_str()); for (auto it = rnotes_.begin(); it != rnotes_.end();) it = !is_thr_key(it->first) ? rnotes_.erase(it) : std::next(it); }
    if (thr_id_ != pt) { log("throttles: %s", member_name(thr_id_).c_str()); for (auto it = rnotes_.begin(); it != rnotes_.end();) it = is_thr_key(it->first) ? rnotes_.erase(it) : std::next(it); }
  }
  void ask_holder(int holder, int requester, int groups) {   // host: show / send the request to the holder
    if (holder == my_id_) { ask_from_ = requester; ask_groups_ = groups; ask_until_ = now_s() + ASK_TIMEOUT; log("%s asks for the %s", member_name(requester).c_str(), groups_txt(groups)); return; }
    Out o; o.u8(M_ASK); o.u8(AK_REQUEST); o.u16(requester); o.u8(groups);
    net_.data(holder, o.b.data(), o.size());
  }
  void tell_declined(int requester, int holder, int groups) {
    if (requester == my_id_) { decl_by_ = holder; decl_groups_ = groups; decl_until_ = now_s() + 6; log("%s keeps the %s", member_name(holder).c_str(), groups_txt(groups)); return; }
    Out o; o.u8(M_ASK); o.u8(AK_DECLINED); o.u16(holder); o.u8(groups);
    net_.data(requester, o.b.data(), o.size());
  }
  void ctrl_request(int from, int groups) {   // host
    if (!groups) groups = G_YOKE | G_THR;
    int now_g = 0;
    std::map<int, int> ask;
    for (int g : {G_YOKE, G_THR}) {
      if (!(groups & g)) continue;
      int h = g == G_YOKE ? pf_id_ : thr_id_;
      if (h == from) continue;
      if (!present(h)) now_g |= g; else ask[h] |= g;
    }
    if (now_g) set_owner(now_g, from);
    for (auto &a : ask) {
      bool dup = false;
      for (auto &q : reqs_) if (q.requester == from && q.holder == a.first) { q.groups |= a.second; q.until = now_s() + ASK_TIMEOUT; dup = true; }
      if (!dup) reqs_.push_back({from, a.first, a.second, now_s() + ASK_TIMEOUT});
      log("%s requests the %s from %s", member_name(from).c_str(), groups_txt(a.second), member_name(a.first).c_str());
      ask_holder(a.first, from, a.second);
    }
    send_roles(TARGET_ALL);
  }
  void ctrl_answer(int holder, int requester, int groups, bool give) {   // host
    for (auto it = reqs_.begin(); it != reqs_.end();) {
      if (it->holder == holder && it->requester == requester) {
        int g = it->groups & groups & holds(holder);
        if (give && g) set_owner(g, requester);
        if (!give) tell_declined(requester, holder, it->groups & groups);
        it = reqs_.erase(it);
      } else ++it;
    }
    send_roles(TARGET_ALL);
  }
  void ctrl_give(int from, int tgt, int groups) {   // host: only the holder of a group (or the host) gives it away
    if (!groups) groups = G_YOKE | G_THR;
    if (!present(tgt)) tgt = 1;
    int g = 0;
    if ((groups & G_YOKE) && (from == pf_id_ || from == 1)) g |= G_YOKE;
    if ((groups & G_THR) && (from == thr_id_ || from == 1)) g |= G_THR;
    if (g) set_owner(g, tgt);
    send_roles(TARGET_ALL);
  }
  void ctrl_timeouts() {   // host: a holder that does not answer hands the group over
    double t = now_s();
    bool ch = false;
    for (auto it = reqs_.begin(); it != reqs_.end();) {
      if (t < it->until) { ++it; continue; }
      int g = it->groups & holds(it->holder);
      if (g && present(it->requester)) { log("no answer from %s - %s to %s", member_name(it->holder).c_str(), groups_txt(g), member_name(it->requester).c_str()); set_owner(g, it->requester); ch = true; }
      it = reqs_.erase(it);
    }
    if (ch) send_roles(TARGET_ALL);
  }
  int other_pilot() const {   // "give to the other pilot": the host gives to the first slave, a slave back to the host
    if (role_ == HOST) { for (auto &m : members_) if (m.id != 1) return m.id; return 1; }
    return 1;
  }
  void take_controls(int groups = G_YOKE | G_THR) {
    if (!in_room_) return;
    if (role_ == HOST) ctrl_request(1, groups);
    else { Out o; o.u8(M_CTRL); o.u8(CT_REQUEST); o.u16(0); o.u8(groups); o.u8(0); net_.data(TARGET_HOST, o.b.data(), o.size()); }
  }
  void give_controls(int groups, int tgt = 0) {
    if (!in_room_) return;
    if (!groups) groups = G_YOKE | G_THR;
    if (tgt <= 0) tgt = other_pilot();
    if (role_ == HOST) ctrl_give(1, tgt, groups);
    else { Out o; o.u8(M_CTRL); o.u8(CT_GIVE); o.u16(tgt); o.u8(groups); o.u8(0); net_.data(TARGET_HOST, o.b.data(), o.size()); }
  }
  void answer_request(bool give) {
    if (!ask_from_ || !in_room_) return;
    log("%s the %s to %s", give ? "giving" : "keeping", groups_txt(ask_groups_), member_name(ask_from_).c_str());
    if (role_ == HOST) ctrl_answer(1, ask_from_, ask_groups_, give);
    else { Out o; o.u8(M_CTRL); o.u8(CT_ANSWER); o.u16(ask_from_); o.u8(ask_groups_); o.u8(give ? 1 : 0); net_.data(TARGET_HOST, o.b.data(), o.size()); }
    ask_from_ = 0;
  }
  static bool is_thr_key(const std::string &n) { return n.find("THROTTLE") != std::string::npos; }

  // ---- hardware keys: only the pilot flying's reach the host's module -------------------------------------------------------
  const std::string &note_name(uint32_t id) const {
    if (note_names_.empty()) for (auto &n : watched_) { uint32_t k = in->key_id(n.c_str()); if (k) note_names_[k] = n; }
    static const std::string none;
    auto it = note_names_.find(id);
    return it == note_names_.end() ? none : it->second;
  }
  void route_notes(bool frame) {
    notes_.clear();
    const std::vector<KeyNote> &loc = in->notes();
    if (!in_room_ || role_ == OFF) { notes_ = loc; return; }
    if (role_ == HOST) {
      if (pf_id_ == 1 && thr_id_ == 1) notes_ = loc;
      else for (const KeyNote &n : loc) { if ((is_thr_key(note_name(n.event_id)) ? thr_id_ : pf_id_) == 1) notes_.push_back(n); }
      if (frame) {
        while (!rnotes_.empty()) {
          KeyNote kn = rnotes_.front().second;
          kn.event_id = in->key_id(rnotes_.front().first.c_str());
          rnotes_.pop_front();
          if (kn.event_id) notes_.push_back(kn);
        }
      }
      return;
    }
    // slave: the holder of a group sends that group's keys to the host; never applied here
    if ((pf_id_ == my_id_ || thr_id_ == my_id_) && !loc.empty() && net_.up()) {
      Out o; o.u8(M_KEYS);
      for (const KeyNote &n : loc) {
        const std::string &nm = note_name(n.event_id);
        if (nm.empty() || (is_thr_key(nm) ? thr_id_ : pf_id_) != my_id_) continue;
        o.str(nm.c_str()); for (int i = 0; i < 5; i++) o.i32(n.data[i]);
      }
      if (o.size() > 1) net_.data(TARGET_HOST, o.b.data(), o.size());
    }
  }

  // ---- HOST ------------------------------------------------------------------------------------------------------------
  int lvar(const std::string &n) {
    auto it = lvid_.find(n);
    if (it != lvid_.end()) return it->second;
    int id = t154::lvar_id(n.c_str());
    lvid_[n] = id;
    return id;
  }
  void host_inject_inputs() {   // one value per L:var per frame (momentary press / release stay separate frames)
    for (auto it = rin_.begin(); it != rin_.end();) {
      if (it->second.empty()) { it = rin_.erase(it); continue; }
      RemoteIn ri = it->second.front(); it->second.pop_front();
      int id = lvar(it->first);
      double v = ri.v;
      if (ri.kind == LV_CMD_ONCE) v = lvar_get(id) + v;
      lvar_set(id, v);
      ++it;
    }
  }
  void fm_subscribe() {
    if (fm_sub_) return;
    for (int i = 0; i < NFM; i++) fm_slots_[i] = in->subscribe(VarDef{VarKind::A, FMV[i].name, FMV[i].unit, 0});
    fm_sub_ = true;
  }
  // wire id -> current local value. Ids: [0, D_COUNT) scalars, [D_COUNT, +DA_TOTAL) array elements, then dyn slots
  static double wire_get(int w) {
    if (w < D_COUNT) return get((D)w);
    if (w < D_COUNT + DA_TOTAL) return get((D)(schook::arr_base() + (w - D_COUNT)));
    return get((D)(D_COUNT + (w - wire_dyn_base())));
  }
  int wire_count() const { return wire_dyn_base() + schook::dyn_count(); }
  void host_tick() {
    if (!in_room_ || !net_.up()) { cmds_.b.clear(); return; }
    if (cmds_.size() > 1) net_.data(TARGET_ALL, cmds_.b.data(), cmds_.size());
    cmds_.b.clear();
    fm_subscribe();
    double t = now_s();
    if (t - tick_t_ < 1.0 / 30) return;
    tick_t_ = t;
    if (net_.queued() > (6u << 20)) return;   // a slow uplink: skip a tick, deltas stay cumulative
    send_names(TARGET_ALL, false);
    send_vdefs(TARGET_ALL, false);
    // state changes
    int n = wire_count();
    if ((int)sent_.size() < n) { sent_.resize(n, 0); sent_have_.resize(n, 0); }
    Out o; o.u8(M_STATE);
    for (int w = 0; w < n; w++) {
      double v = wire_get(w);
      if (v != v) v = 0;
      if (sent_have_[w] && sent_[w] == v) continue;
      sent_[w] = v; sent_have_[w] = 1;
      o.u16(w); o.val(v);
      if (o.size() > 60000) { net_.data(TARGET_ALL, o.b.data(), o.size()); o.b.resize(1); }
    }
    if (o.size() > 1) net_.data(TARGET_ALL, o.b.data(), o.size());
    send_strings(TARGET_ALL, false);
    // SimVar changes
    Out v; v.u8(M_VVAL);
    if (vsent_.size() < recs_.size()) vsent_.resize(recs_.size(), NAN);
    for (size_t s = 0; s < recs_.size(); s++) {
      const VarRec &r = recs_[s];
      if (!r.used || !r.ae) continue;
      double x = in->value((int)s);
      if (x == vsent_[s] || (x != x && vsent_[s] != vsent_[s])) continue;
      vsent_[s] = x;
      v.u16((int)s); v.val(x != x ? 0 : x);
    }
    if (v.size() > 1) net_.data(TARGET_ALL, v.b.data(), v.size());
    // position / attitude / velocities
    Out f; f.u8(M_FM); f.f64(t);
    for (int i = 0; i < NFM; i++) f.f64(fm_slots_[i] >= 0 ? in->value(fm_slots_[i]) : 0);
    net_.data(TARGET_ALL, f.b.data(), f.size());
    if (t - traffic_t_ > 1.0) { traffic_t_ = t; send_traffic(TARGET_ALL); }
    if (t - blob_t_ > 0.1) { blob_t_ = t; send_blobs(TARGET_ALL, false); }
    nav_answer();
    send_yoke();   // every host tick (30 Hz): 10 Hz looked choppy
  }
  void send_names(int target, bool all) {
    int dn = schook::dyn_count();
    int from = all ? 0 : names_sent_;
    if (from >= dn) return;
    Out o; o.u8(M_NAMES);
    for (int j = from; j < dn; j++) { o.u16(wire_dyn_base() + j); o.str(schook::dyn_name(j)); if (o.size() > 60000) { net_.data(target, o.b.data(), o.size()); o.b.resize(1); } }
    if (o.size() > 1) net_.data(target, o.b.data(), o.size());
    if (!all) names_sent_ = dn;
  }
  void send_vdefs(int target, bool all) {
    if (!all && !var_new_) return;
    var_new_ = false;
    if (vdef_sent_.size() < recs_.size()) vdef_sent_.resize(recs_.size(), 0);
    Out o; o.u8(M_VDEF);
    for (size_t s = 0; s < recs_.size(); s++) {
      const VarRec &r = recs_[s];
      if (!r.used || !r.ae || (!all && vdef_sent_[s])) continue;
      if (!all) vdef_sent_[s] = 1;
      o.u16((int)s); o.u8(r.d.kind == VarKind::A ? 0 : 1); o.i32(r.d.index); o.str(r.d.name.c_str()); o.str(r.d.unit.c_str());
    }
    if (o.size() > 1) net_.data(target, o.b.data(), o.size());
  }
  void send_strings(int target, bool all) {
    if (str_sent_.size() < (size_t)DS_COUNT) str_sent_.resize(DS_COUNT);
    Out o; o.u8(M_STR);
    for (int i = 0; i < DS_COUNT; i++) {
      const char *s = gets((DS)i);
      if (!all && str_sent_[i] == s) continue;
      if (!all) str_sent_[i] = s;
      o.u16(i); o.str(s);
    }
    if (o.size() > 1) net_.data(target, o.b.data(), o.size());
  }
  void send_traffic(int target) {
    Out o; o.u8(M_TRAFFIC);
    int n = (int)std::min<size_t>(host_traffic_.size(), 60);
    o.u16(n);
    for (int i = 0; i < n; i++) { o.f64(host_traffic_[i].lat); o.f64(host_traffic_[i].lon); o.f64(host_traffic_[i].alt_m); o.f64(host_traffic_[i].vs_fpm); }
    net_.data(target, o.b.data(), o.size());
  }
  void send_snapshot(int target) {   // everything a (re)joining slave needs, in order, then M_END
    log("full state to crew #%d", target);
    { Out h; h.u8(M_HELLO); h.i32(D_COUNT); h.i32(DA_TOTAL); h.i32(DS_COUNT); net_.data(target, h.b.data(), h.size()); }
    send_names(target, true);
    send_vdefs(target, true);
    Out v; v.u8(M_VVAL);
    for (size_t s = 0; s < recs_.size(); s++) { if (!recs_[s].used || !recs_[s].ae) continue; double x = in->value((int)s); v.u16((int)s); v.val(x != x ? 0 : x); }
    net_.data(target, v.b.data(), v.size());
    int n = wire_count();
    Out o; o.u8(M_STATE);
    for (int w = 0; w < n; w++) {
      double x = wire_get(w);
      o.u16(w); o.val(x != x ? 0 : x);
      if (o.size() > 60000) { net_.data(target, o.b.data(), o.size()); o.b.resize(1); }
    }
    if (o.size() > 1) net_.data(target, o.b.data(), o.size());
    send_strings(target, true);
    if (fm_sub_) { Out f; f.u8(M_FM); f.f64(now_s()); for (int i = 0; i < NFM; i++) f.f64(fm_slots_[i] >= 0 ? in->value(fm_slots_[i]) : 0); net_.data(target, f.b.data(), f.size()); }
    send_traffic(target);
    send_roles(target);
    send_time(target);
    send_blobs(target, true);
    uint8_t e = M_END;
    net_.data(target, &e, 1);
  }

  // ---- SLAVE -----------------------------------------------------------------------------------------------------------
  void resolve(VarRec &r) const {
    r.gen = hgen_;
    auto it = hkey_.find(r.key);
    r.h = it == hkey_.end() ? -1 : it->second;
  }
  int local_id(int w) {
    if ((size_t)w >= lid_.size()) lid_.resize(w + 256, -1);
    int &l = lid_[w];
    if (l != -1) return l;
    const char *name = nullptr;
    std::string tmp;
    if (w < D_COUNT) { l = w; name = kD[w].name; }
    else if (w < D_COUNT + DA_TOTAL) {
      l = schook::arr_base() + (w - D_COUNT);
      int k = w - D_COUNT;
      for (int a = 0; a < DA_COUNT; a++) if (k >= kDA[a].off && k < kDA[a].off + kDA[a].size) { name = kDA[a].name; break; }
    } else {
      size_t j = w - wire_dyn_base();
      if (j >= dyn_names_.size() || dyn_names_[j].empty()) return -1;   // name not here yet
      tmp = dyn_names_[j];
      name = tmp.c_str();
      l = t154::dyn(name, 'f');
      if (l < 0) { l = -2; return l; }
    }
    if (name) for (const char *p : LOCAL_STATE) if (strstr(name, p)) { l = -2; break; }
    return l;
  }
  // ---- plain-data system state (sc_hooks.h blobs: UNS-1 FMS, MFD-640 ...) -------------------------------------------------
  // 04/12 user: "displays are not synced - I clicked a button, the host screen changed, the guest's did not": the UNS / MFD
  // keep their pages, flight plan and power-up test in C++ state, not in the dataref store. The host sends changed 256-byte
  // blocks 10x per second (everything to a joining crew member); a slave keeps the host image and copies it in every frame.
  // Message: M_BLOB, u8 full, then entries {u8 region, i32 region size, i32 offset, u16 length, bytes}.
  static const int BLK = 256;
  void send_blobs(int target, bool full) {
    int nb = schook::blob_count();
    if ((int)bsent_.size() < nb) bsent_.resize(nb);
    Out o; o.u8(M_BLOB); o.u8(full ? 1 : 0);
    auto flush = [&] { if (o.size() > 2) net_.data(target, o.b.data(), o.size()); o.b.resize(2); };
    for (int i = 0; i < nb; i++) {
      const schook::Blob &bl = schook::blob(i);
      const uint8_t *p = (const uint8_t *)bl.p;
      std::vector<uint8_t> &last = bsent_[i];
      bool fresh = (int)last.size() != bl.n;
      if (fresh && !full) last.assign(p, p + bl.n);   // first diff tick: every block goes out
      for (int off = 0; off < bl.n; off += BLK) {
        int len = std::min(BLK, bl.n - off);
        if (!full && !fresh && memcmp(&last[off], p + off, len) == 0) continue;
        o.u8(i); o.i32(bl.n); o.i32(off); o.u16(len);
        o.b.insert(o.b.end(), p + off, p + off + len);
        if (!full) memcpy(&last[off], p + off, len);
        if (o.size() > 48000) flush();
      }
    }
    flush();
  }
  void recv_blobs(In &r) {
    int full = r.u8();
    int nb = schook::blob_count();
    if ((int)bimg_.size() < nb) { bimg_.resize(nb); bready_.resize(nb, 0); }
    while (r.more()) {
      int i = r.u8(), n = r.i32(), off = r.i32(), len = r.u16();
      if (!r.ok || r.e - r.p < len) return;
      if (i < nb && n == schook::blob(i).n && off >= 0 && off + len <= n) {   // a region of another size = another build: ignored
        if ((int)bimg_[i].size() != n) bimg_[i].assign(n, 0);
        memcpy(&bimg_[i][off], r.p, len);
        if (full && off + len == n) { if (!bready_[i]) log("state: %s from the host", schook::blob(i).name); bready_[i] = 1; }
      }
      r.p += len;
    }
  }
  void apply_blobs() {
    for (size_t i = 0; i < bimg_.size(); i++)
      if (bready_[i] && (int)bimg_[i].size() == schook::blob((int)i).n) memcpy(schook::blob((int)i).p, bimg_[i].data(), bimg_[i].size());
    // 04/12 user: the yoke moved only on the PC of the pilot flying - every PC shows the host aircraft's yoke input
    if (yoke_have_) {
      static const char *const kIn[3] = {"T154_YOKE_IN_Y", "T154_YOKE_IN_X", "T154_YOKE_IN_Z"};
      for (int a = 0; a < 3; a++) {
        if (yoke_id_[a] < 0) yoke_id_[a] = lvar(kIn[a]);
        yoke_cur_[a] += (yoke_in_[a] - yoke_cur_[a]) * (float)sm_k;   // eased like the throttles
        lvar_set(yoke_id_[a], std::round(yoke_cur_[a] * 1000) / 1000);
      }
    }
  }
  void send_yoke() {
    static const char *const kIn[3] = {"T154_YOKE_IN_Y", "T154_YOKE_IN_X", "T154_YOKE_IN_Z"};
    float v[3];
    bool ch = false;
    for (int a = 0; a < 3; a++) { if (yoke_id_[a] < 0) yoke_id_[a] = lvar(kIn[a]); v[a] = (float)lvar_get(yoke_id_[a]); ch = ch || v[a] != yoke_sent_[a]; }
    if (!ch && now_s() - yoke_sent_t_ < 2) return;
    yoke_sent_t_ = now_s();
    Out o; o.u8(M_YOKE);
    for (int a = 0; a < 3; a++) { o.f32(v[a]); yoke_sent_[a] = v[a]; }
    net_.data(TARGET_ALL, o.b.data(), o.size());
  }
  void slave_adopt() {
    double t = now_s();
    double sdt = std::clamp(t - adopt_t_, 0.0, 0.2);
    adopt_t_ = t;
    sm_k = 1 - std::exp(-sdt / 0.07);   // ~70 ms easing: hides the 30 Hz network steps and jitter
    if (smooth_.empty()) {
      smooth_.assign(D_COUNT, 0); sm_val_.assign(D_COUNT, NAN);
      for (int i = 0; i < D_COUNT; i++) { const char *n = kD[i].name; if (n && strstr(n, "controlls/throttle_") && !strstr(n, "lock")) smooth_[i] = 1; }
    }
    apply_blobs();
    for (size_t w = 0; w < hv_.size(); w++) {
      if (!hhv_[w]) continue;
      int id = local_id((int)w);
      if (id < 0) continue;
      double v = hv_[w];
      if (!pending_.empty()) {
        auto p = pending_.find(id);
        if (p != pending_.end()) {
          if (t < p->second.until && std::fabs(v - p->second.val) > 1e-6) continue;   // our click, not confirmed yet
          pending_.erase(p);
        }
      }
      if (id < (int)smooth_.size() && smooth_[id]) {   // 04/12 user: the other pilot's throttle levers moved in steps
        double &c = sm_val_[id];
        if (!(c == c) || std::fabs(v - c) > 50) c = v; else c += (v - c) * sm_k;
        v = c;
      }
      t154::set((D)id, v);
    }
    for (size_t i = 0; i < hstr_.size() && i < (size_t)DS_COUNT; i++) if (hstr_have_[i] && hstr_[i] != gets((DS)i)) sets((DS)i, hstr_[i].c_str());
  }
  void slave_run_commands() {
    std::unordered_set<std::string> begun;
    while (!rcmds_.empty()) {
      auto c = rcmds_.front(); rcmds_.pop_front();
      Phase ph = (Phase)c.first;
      if (ph == BEGIN) { held_.insert(c.second); begun.insert(c.second); }
      if (ph == END) held_.erase(c.second);
      cmd_run_name(c.second.c_str(), ph);
    }
    for (auto &h : held_) if (!begun.count(h)) cmd_run_name(h.c_str(), CONTINUE);
  }
  void freeze(bool on) {
    int32_t p[5] = {on ? 1 : 0, 0, 0, 0, 0};
    in->key_event("FREEZE_LATITUDE_LONGITUDE_SET", p);
    in->key_event("FREEZE_ALTITUDE_SET", p);
    in->key_event("FREEZE_ATTITUDE_SET", p);
    frozen_ = on;
  }
  static double lerp_ang(double a, double b, double f) { double d = std::fmod(b - a + 540.0, 360.0) - 180.0; return a + d * f; }
  // ---- slave mirror ----------------------------------------------------------------------------------------------------
  void mirror_subscribe() {
    for (int n = 0; n < NMIR; n++) mir_slots_[n] = subscribe(VarDef{VarKind::A, MIRV[n].name, MIRV[n].unit, MIRV[n].index});
    for (int k = 0; k < CT_N; k++) ctl_slots_[k] = subscribe(ctl_def(k));
    mir_sub_ = true;
  }
  void kev(const char *name, int32_t v) { int32_t p[5] = {v, 0, 0, 0, 0}; in->key_event(name, p); }
  double hostv(int k) const { return ctl_slots_[k] >= 0 ? value(ctl_slots_[k]) : 0; }       // decorator: the host value on a slave
  double localv(int k) const { return ctl_slots_[k] >= 0 ? in->value(ctl_slots_[k]) : 0; }   // the slave own sim
  bool cool(int k, double s) { double t = now_s(); if (t < mir_cool_[k]) return false; mir_cool_[k] = t + s; return true; }
  void mirror_tick() {
    if (!mir_sub_) return;
    bool on = role_ == SLAVE && ready_;
    pub("T154SC_MIR", on ? 1 : 0);
    if (!on) return;
    char nm[24];
    for (int n = 0; n < NMIR; n++) { snprintf(nm, sizeof nm, "T154SC_A%d", n); pub(nm, mir_slots_[n] >= 0 ? value(mir_slots_[n]) : 0); }
    mirror_ctrl();
  }
  void starter(int i, bool on) {
    EngM &e = engm_[i];
    if (on == e.crank) return;
    e.crank = on;
    log("mirror: engine %d starter %s", i + 1, on ? "on (host engine running / cranking)" : "off");
    char ev[40];
    snprintf(ev, sizeof ev, "SET_STARTER%d_HELD", i + 1); kev(ev, on ? 1 : 0);
    if (!on) { snprintf(ev, sizeof ev, "STARTER%d_SET", i + 1); kev(ev, 0); }
  }
  // drive the frozen slave aircraft to the host's state: the sounds (MSFS engine / APU sound follows its own engines), light
  // halos and flap / gear / spoiler state come from the local sim, not from the model XML
  void mirror_ctrl() {
    const double t = now_s();
    if (t - mir_t_ < 0.2) return;
    const double dt = mir_t_ > 0 ? std::min(1.0, t - mir_t_) : 0.2;
    mir_t_ = t;
    for (int i = 0; i < 3; i++) {
      EngM &e = engm_[i];
      const bool hl = hostv(CT_COMB + i) > 0.5, ll = localv(CT_COMB + i) > 0.5;
      const double hn2 = hostv(CT_N2 + i), ln2 = localv(CT_N2 + i);
      // light-off as the EFB Ready start (sim/fns.cpp eng_tick): crank with the host (starter sound), ignite at N2 21 %
      bool crank = !ll && t >= e.rest && ((hl) || (hn2 > 3 && hn2 > ln2 + 2));
      if (crank && e.since < 0) e.since = t;
      if (!crank) e.since = -1;
      if (crank && t - e.since > 90) { crank = false; e.since = -1; e.rest = t + 30; }   // no light-off: rest, then retry
      if (crank && hl && ln2 >= 21) {
        if (!e.ign) { e.ign = true; char ev[40]; snprintf(ev, sizeof ev, "TURBINE_IGNITION_SWITCH_SET%d", i + 1); kev(ev, 2); }
        in->set(ctl_def(CT_COMB + i), 1);
      }
      if (ll) e.ign = false;
      starter(i, crank);
      if (!hl && ll && cool(CT_COMB + i, 1.0)) { in->set(ctl_def(CT_COMB + i), 0); log("mirror: engine %d shut down (host)", i + 1); }
      // lever = host lever; forward thrust gets a slow N1 trim (the frozen aircraft sees no ram air)
      const double hlev = hostv(CT_THR + i);
      if (hl && ll && hlev >= 0) thr_trim_[i] = std::clamp(thr_trim_[i] + 0.5 * (hostv(CT_N1 + i) - localv(CT_N1 + i)) * dt, -10.0, 10.0);
      else thr_trim_[i] = 0;
      const double lev = hlev >= 0 ? std::clamp(hlev + thr_trim_[i], 0.0, 100.0) : hlev;
      if (std::fabs(lev - localv(CT_THR + i)) > 0.3) in->set(ctl_def(CT_THR + i), lev);
    }
    // APU: start with the host's spool-up, stop when the host's is down
    const double ha = hostv(CT_APU), la = localv(CT_APU);
    if (ha > 0.05 && ha > mir_apu_prev_ + 1e-4 && la < 0.02 && cool(CT_APU, 10)) { kev("APU_STARTER", 1); log("mirror: APU start"); }
    if (ha < 0.02 && la > 0.3 && cool(CT_APU, 10)) { kev("APU_OFF_SWITCH", 1); log("mirror: APU off"); }
    mir_apu_prev_ = ha;
    const int hf = (int)std::lround(hostv(CT_FLAPS));   // index 1 = slats only, so slats follow too
    if (hf != (int)std::lround(localv(CT_FLAPS)) && cool(CT_FLAPS, 0.5)) { in->set(ctl_def(CT_FLAPS), hf); log("mirror: flaps handle %d", hf); }
    const int hg = hostv(CT_GEAR) > 0.5;
    if (hg != (localv(CT_GEAR) > 0.5) && cool(CT_GEAR, 1.0)) { kev("GEAR_SET", hg); log("mirror: gear %s", hg ? "down" : "up"); }
    if (std::fabs(hostv(CT_SPOIL) - localv(CT_SPOIL)) > 2 && cool(CT_SPOIL, 0.3)) in->set(ctl_def(CT_SPOIL), hostv(CT_SPOIL));
    for (int k = 0; k < 8; k++) {
      const int h = hostv(CT_LIGHT + k) > 0.5;
      if (h != (localv(CT_LIGHT + k) > 0.5) && cool(CT_LIGHT + k, 1.0)) kev(LIGHT_KEY[k], h);
    }
    for (int k = 0; k < 6; k++)   // the slave's engines burn its own tanks: keep them at the host's quantities
      if (std::fabs(hostv(CT_TANK + k) - localv(CT_TANK + k)) > 2 && cool(CT_TANK + k, 5)) in->set(ctl_def(CT_TANK + k), hostv(CT_TANK + k));
  }
  void mirror_release() {
    for (int i = 0; i < 3; i++) { starter(i, false); engm_[i] = EngM(); thr_trim_[i] = 0; }
    mir_t_ = 0;
  }
  void place_aircraft() {   // host position, interpolated 100 ms behind the newest sample (jitter buffer)
    if (fm_.empty()) return;
    double rt = now_s() - fm_off_ - 0.10;
    const FmSample *a = &fm_.front(), *b = nullptr;
    for (size_t i = 0; i < fm_.size(); i++) {
      if (fm_[i].t <= rt) a = &fm_[i];
      else { b = &fm_[i]; break; }
    }
    double v[NFM];
    if (b && b->t > a->t && a->t <= rt) {
      double f = (rt - a->t) / (b->t - a->t);
      for (int i = 0; i < NFM; i++) v[i] = (i == 1 || (i >= 3 && i <= 5)) ? lerp_ang(a->v[i], b->v[i], f) : a->v[i] + (b->v[i] - a->v[i]) * f;
    } else {
      for (int i = 0; i < NFM; i++) v[i] = a->v[i];
    }
    if (std::fabs(v[0]) < 1e-9 && std::fabs(v[1]) < 1e-9) return;   // the host has no position yet
    for (int i = 0; i < NFM; i++) in->set(VarDef{VarKind::A, FMV[i].name, FMV[i].unit, 0}, v[i]);
    if (!frozen_) freeze(true);
  }
  void slave_tick() {
    if (ready_ && in_room_ && net_.up()) {
      std::string n;
      while (navsc::remote_take(&n)) { Out o; o.u8(M_NAV); o.u8('Q'); o.str(n.c_str()); net_.data(TARGET_HOST, o.b.data(), o.size()); log("nav: %s asked from the host", n.c_str()); }
    }
    if (inputs_.size() > 1 && net_.up()) net_.data(TARGET_HOST, inputs_.b.data(), inputs_.size());
    inputs_.b.clear();
  }

  // ---- in-sim UI (toolbar menu) ---------------------------------------------------------------------------------------------
  void pub(const std::string &n, double v) {
    auto it = pub_.find(n);
    if (it != pub_.end() && it->second == v) return;
    pub_[n] = v;
    in->set(VarDef{VarKind::L, n.c_str(), "number", 0}, v);
  }
  void pub_text(const std::string &prefix, const std::string &s, int nvars) {
    for (int i = 0; i < nvars; i++) {
      uint8_t b[BPV] = {0};
      for (int k = 0; k < BPV; k++) { size_t j = (size_t)i * BPV + k; b[k] = j < s.size() ? (uint8_t)s[j] : 0; }
      pub(prefix + std::to_string(i), pack6(b, BPV));
    }
  }
  std::string dz_text(size_t max) {   // the text buffer as printable ASCII
    std::string s;
    for (size_t i = 0; i < max && i < (size_t)DZ_MAX && dz_[i]; i++) if (dz_[i] >= 32 && dz_[i] < 127) s += (char)dz_[i];
    while (!s.empty() && s.back() == ' ') s.pop_back();
    while (!s.empty() && s[0] == ' ') s.erase(0, 1);
    return s;
  }
  void dz_poll() {
    if (!dz_sub_) {
      const char *n0[] = {"T154SC_DZ_SEQ", "T154SC_DZ_OFF", "T154SC_DZ_SUM", "T154SC_DO_WANT"};
      for (int i = 0; i < 4; i++) dz_slots_[i] = in->subscribe(VarDef{VarKind::L, n0[i], "number", 0});
      for (int i = 0; i < DZ_VARS; i++) dz_slots_[4 + i] = in->subscribe(VarDef{VarKind::L, ("T154SC_DZ_" + std::to_string(i)).c_str(), "number", 0});
      dz_sub_ = true;
      return;
    }
    double seq = in->value(dz_slots_[0]);
    if (seq > 0 && seq != dz_seq_) {
      int off = (int)in->value(dz_slots_[1]);
      double sum = in->value(dz_slots_[2]);
      uint8_t chunk[DZ_VARS * BPV];
      double s = 0;
      for (int i = 0; i < DZ_VARS; i++) unpack6(in->value(dz_slots_[4 + i]), chunk + i * BPV);
      for (uint8_t c : chunk) s += c;
      if (s == sum && off >= 0 && off + DZ_VARS * BPV <= DZ_MAX && off % BPV == 0) {   // complete chunk: keep + acknowledge
        memcpy(dz_ + off, chunk, sizeof chunk);
        dz_seq_ = seq;
        pub("T154SC_DZ_ACK", seq);
      }
    }
    // the current design back to the menu, one chunk per frame while it asks
    if (in->value(dz_slots_[3]) == 1) {
      uint8_t d[DESIGN_BYTES + DZ_VARS * BPV] = {0};
      design_bytes(me_, d);
      int chunks = (DESIGN_BYTES + DZ_VARS * BPV - 1) / (DZ_VARS * BPV);
      do_chunk_ = (do_chunk_ + 1) % chunks;
      int off = do_chunk_ * DZ_VARS * BPV;
      for (int i = 0; i < DZ_VARS; i++) pub("T154SC_DO_" + std::to_string(i), pack6(d + off + i * BPV, BPV));
      pub("T154SC_DO_OFF", off);
      pub("T154SC_DO_SEQ", (double)(++do_seq_));
    }
  }
  long do_seq_ = 0;
  void ui_poll() {
    if (!in->connected()) return;
    if (ui_slots_[0] < 0) {
      ui_slots_[0] = in->subscribe(VarDef{VarKind::L, "T154SC_CMD", "number", 0});
      ui_slots_[1] = in->subscribe(VarDef{VarKind::L, "T154SC_ARG", "number", 0});
      return;
    }
    dz_poll();
    double c = in->value(ui_slots_[0]);
    if (ui_wait_zero_ > 0) { if (c == 0 || now_s() > ui_wait_zero_) ui_wait_zero_ = 0; return; }
    if (c == 0 || c != c) return;
    double arg = in->value(ui_slots_[1]);
    in->set(VarDef{VarKind::L, "T154SC_CMD", "number", 0}, 0);
    ui_wait_zero_ = now_s() + 1.0;
    switch ((int)c) {
      case UI_HOST: begin(HOST, ""); break;
      case UI_JOIN: { char b[16]; snprintf(b, sizeof b, "%06d", (int)arg); begin(SLAVE, b); break; }
      case UI_LEAVE: end_session(true); err_ = 0; break;
      case UI_TAKE: take_controls((int)arg & 3 ? (int)arg & 3 : 3); break;
      case UI_GIVE: give_controls((int)arg & 3); break;
      case UI_RESYNC: if (role_ == SLAVE) { ready_ = false; request_resync(); } break;
      case UI_ANSWER: answer_request(arg != 0); break;
      case UI_SETFIELD: ui_setfield((int)arg); break;
      case UI_AVATAR: ui_avatar((int)std::floor(arg / 16777216.0), (int)std::fmod(arg, 16777216.0)); break;
      case UI_DESIGN: ui_design((int)arg); break;
      case UI_MODE:
        if (role_ == OFF && (arg == 0 || arg == 1)) { mode_ = (int)arg; if (ui_state_ == 4) { ui_state_ = 0; err_ = 0; } log("settings: %s mode", mode_ ? "locally hosted" : "remote relay"); }
        break;
    }
  }
  void ui_setfield(int f) {   // memory only (04/12 user: "Do not save the settings, use them one time")
    std::string v = dz_text(f == 2 ? 120 : 64);
    if (f == 5 || f == 6) {   // locally hosted: host IP (guests), port
      std::string t; for (char ch : v) if (!isspace((unsigned char)ch)) t += ch;
      bool ok5 = false;
      if (f == 5 && !t.empty() && t.size() < 64) { loc_ip_ = t; ok5 = true; }
      if (f == 6) { int p = atoi(t.c_str()); if (p > 1023 && p < 65536) { loc_port_ = p; ok5 = true; } }
      SecureZeroMemory(dz_, sizeof dz_);
      if (ok5 && ui_state_ == 4) { ui_state_ = 0; err_ = 0; }
      log("settings: %s %s", f == 5 ? "host address" : "local port", ok5 ? "set for this run (not saved)" : "not accepted");
      return;
    }
    bool ok = false;
    if (f == 1 && !v.empty()) { if (v.size() > 22) v.resize(22); me_.name = v; name_ = v; prof_dirty_ = true; ok = true; }
    else if (f == 2 && !v.empty()) { cfg_host_ = v; ok = true; }
    else if (f == 3) { int p = atoi(v.c_str()); if (p > 0 && p < 65536) { cfg_port_ = p; ok = true; } }
    else if (f == 4 && !v.empty()) {
      if (!cfg_pass_.empty()) SecureZeroMemory(&cfg_pass_[0], cfg_pass_.size());
      cfg_pass_ = v; cfg_pw_ = true; ok = true;
    }
    if (!v.empty()) SecureZeroMemory(&v[0], v.size());
    SecureZeroMemory(dz_, sizeof dz_);
    const char *what[] = {"", "crew name", "relay server", "relay port", "relay password"};
    if (ok) {
      if (ui_state_ == 4 && !cfg_host_.empty() && cfg_port_ > 0) { ui_state_ = 0; err_ = 0; }
      log("settings: %s set for this run (not saved)", what[f]);
    } else log("settings: %s not accepted (empty or out of range)", what[f]);
  }
  void ui_avatar(int field, int v) {
    switch (field) {
      case 1: me_.look = std::clamp(v, 0, crewav::LOOKS - 1); break;
      case 2: me_.skin = v & 3; break;
      case 3: me_.hair = v & 3; break;
      case 4: me_.seat = std::clamp(v, 0, 4); break;
      case 5: me_.tag[0] = (uint8_t)(v >> 16); me_.tag[1] = (uint8_t)(v >> 8); me_.tag[2] = (uint8_t)v; break;
      case 6: tags_on_ = v != 0; break;
      case 7: preview_ = v != 0; return;
      default: return;
    }
    prof_dirty_ = true;
    save_avatar();
  }
  void ui_design(int n) {
    if (n == DESIGN_BYTES) {
      uint8_t pal[45];
      memcpy(pal, dz_, 45);
      memcpy(me_.pal, pal, 45);
      for (int i = 0; i < crewav::DW * crewav::DH / 2; i++) {
        uint8_t b = dz_[45 + i];
        me_.px[2 * i] = b >> 4; me_.px[2 * i + 1] = b & 15;
      }
      prof_dirty_ = true;
      save_avatar();
      log("avatar: design saved (%u)", (unsigned)fnv1a(dz_, DESIGN_BYTES));
    }
    memset(dz_, 0, sizeof dz_);
  }
  void ui_publish() {
    if (!in->connected()) return;
    double st[ST_N];
    st[ST_STATE] = ui_state_;
    st[ST_ROLE] = role_;
    st[ST_CODE] = code_.empty() ? 0 : atof(code_.c_str());
    st[ST_MEMBERS] = (double)members_.size();
    st[ST_PF] = (in_room_ && pf_id_ == my_id_) ? 1 : 0;
    st[ST_PFID] = pf_id_;
    st[ST_MYID] = my_id_;
    st[ST_ERR] = err_;
    st[ST_PING] = std::round(ping_ms_);
    st[ST_KBS] = std::round(kbs_);
    for (int i = 0; i < ST_N; i++) {
      if (st_init_ && st_last_[i] == st[i]) continue;
      st_last_[i] = st[i];
      in->set(VarDef{VarKind::L, ST_NAMES[i], "number", 0}, st[i]);
    }
    st_init_ = true;
    double t = now_s();
    // controls: holders, a request waiting for my answer, a declined request of mine
    pub("T154SC_ST_THR", (in_room_ && thr_id_ == my_id_) ? 1 : 0);
    pub("T154SC_ST_THRID", thr_id_);
    bool ask = ask_from_ && t < ask_until_ && in_room_;
    pub("T154SC_ST_ASK_FROM", ask ? ask_from_ : 0);
    pub("T154SC_ST_ASK_GRP", ask ? ask_groups_ : 0);
    pub("T154SC_ST_ASK_LEFT", ask ? std::ceil(ask_until_ - t) : 0);
    bool decl = t < decl_until_ && in_room_;
    pub("T154SC_ST_DECL_BY", decl ? decl_by_ : 0);
    pub("T154SC_ST_DECL_GRP", decl ? decl_groups_ : 0);
    { const double v = exe_version(); pub("T154M_EXE_VER_A", std::floor(v / 4096)); pub("T154M_EXE_VER_B", std::fmod(v, 4096)); }   // 4 + 3 hex digits
    // settings (never the password)
    pub_text("T154SC_CF_HOST", cfg_host_, 20);
    pub_text("T154SC_CF_NAME", me_.name, 8);
    pub("T154SC_CF_PORT", cfg_port_);
    pub("T154SC_CF_PWSET", cfg_pw_ ? 1 : 0);
    if (t - my_ip_t_ > 15) { my_ip_ = share::local_ipv4(); my_ip_t_ = t; }
    pub("T154SC_CF_MODE", mode_);
    pub("T154SC_CF_LPORT", loc_port_);
    pub("T154SC_CF_HOSTING", relay_.running() ? 1 + relay_.connections() : 0);
    pub_text("T154SC_CF_LIP", loc_ip_, 7);
    pub_text("T154SC_CF_MYIP", my_ip_, 7);
    // crew list (up to 6): id, flags (1 host, 2 yoke, 4 throttles, 8 me), seat 0..3 (-1 none), name
    int n = 0;
    if (in_room_) for (auto &m : members_) {
      if (n >= 6) break;
      std::string p = "T154SC_CR" + std::to_string(n) + "_";
      int fl = (m.id == 1 ? 1 : 0) | (m.id == pf_id_ ? 2 : 0) | (m.id == thr_id_ ? 4 : 0) | (m.id == my_id_ ? 8 : 0);
      auto it = seats_.find(m.id);
      pub(p + "ID", m.id); pub(p + "FL", fl); pub(p + "SEAT", it == seats_.end() ? -1 : it->second);
      auto pr = prof_.find(m.id);
      pub_text(p + "N", m.id == my_id_ ? me_.name : (pr != prof_.end() && !pr->second.name.empty() ? pr->second.name : m.name), 8);
      n++;
    }
    pub("T154SC_ST_NCREW", n);
    // my avatar
    pub("T154SC_AV_LOOK", me_.look); pub("T154SC_AV_SKIN", me_.skin); pub("T154SC_AV_HAIR", me_.hair);
    pub("T154SC_AV_SEAT", me_.seat); pub("T154SC_AV_TAGRGB", me_.tag[0] * 65536 + me_.tag[1] * 256 + me_.tag[2]);
    pub("T154SC_AV_TAGS", tags_on_ ? 1 : 0); pub("T154SC_AV_PREVIEW", preview_ ? 1 : 0);
    pub("T154SC_AV_MYSEAT", seat_of_me_);
    { uint8_t d[DESIGN_BYTES]; design_bytes(me_, d); pub("T154SC_AV_HASH", (double)(fnv1a(d, DESIGN_BYTES) & 0xFFFFFFu)); }   // 24 bits: exact through a float
  }

  // ---- avatars (X-Plane shared cockpit: own figures at the seats, looks, tones, name tags, painted designs, head pose) --------
  std::map<int, int> seats_;          // crew id -> seat 0..3 (everyone, me included; the same on every PC)
  float sy_[crewav::SEATS] = {}, sp_[crewav::SEATS] = {}, sx_[crewav::SEATS] = {}, sh_[crewav::SEATS] = {}, sz_[crewav::SEATS] = {};
  float lean_sent_[3] = {1e9f, 1e9f, 1e9f};
  double blob_t_ = 0, yoke_sent_t_ = 0;
  std::vector<std::vector<uint8_t>> bsent_, bimg_;
  std::vector<char> bready_;
  float yoke_in_[3] = {0, 0, 0}, yoke_sent_[3] = {1e9f, 1e9f, 1e9f};
  int yoke_id_[3] = {-1, -1, -1};
  bool yoke_have_ = false;
  float yoke_cur_[3] = {0, 0, 0};
  double adopt_t_ = 0, sm_k = 1;
  std::vector<char> smooth_;
  std::vector<double> sm_val_;
  bool eye_logged_ = false;
  int lean_mode_seat_ = -9, lean_mode_ = 1; double lean_flip_t_ = -1;   // head_lean: 1 = the offset holds the seat camera's InitialXyz, 0 = it does not
  int pose_logs_ = 0, pose_rx_logs_ = 0, seat_rx_logs_ = 0, seat_logs_ = 0;
  double av_t_ = 0;
  static void design_bytes(const Profile &p, uint8_t *out) {
    memcpy(out, p.pal, 45);
    for (int i = 0; i < crewav::DW * crewav::DH / 2; i++) out[45 + i] = (uint8_t)(((p.px[2 * i] & 15) << 4) | (p.px[2 * i + 1] & 15));
  }
  void send_profile(int target) {
    if (!net_.up() || !in_room_) return;
    Out o; o.u8(M_PROFILE); o.u8(1);
    o.u8(me_.seat); o.u8(me_.look); o.u8(me_.skin); o.u8(me_.hair); o.u8(me_.tag[0]); o.u8(me_.tag[1]); o.u8(me_.tag[2]);
    o.str(me_.name.c_str());
    uint8_t d[DESIGN_BYTES]; design_bytes(me_, d);
    o.b.insert(o.b.end(), d, d + DESIGN_BYTES);
    net_.data(target, o.b.data(), o.size());
  }
  void recv_profile(int from, In &r) {
    if (r.u8() != 1) return;
    Profile p;
    p.seat = r.u8(); p.look = r.u8(); p.skin = r.u8(); p.hair = r.u8(); p.tag[0] = (uint8_t)r.u8(); p.tag[1] = (uint8_t)r.u8(); p.tag[2] = (uint8_t)r.u8();
    p.name = r.str();
    if (!r.ok || r.e - r.p < DESIGN_BYTES) return;
    memcpy(p.pal, r.p, 45);
    for (int i = 0; i < crewav::DW * crewav::DH / 2; i++) { uint8_t b = r.p[45 + i]; p.px[2 * i] = b >> 4; p.px[2 * i + 1] = b & 15; }
    p.seat = std::clamp(p.seat, 0, 4); p.look = std::clamp(p.look, 0, crewav::LOOKS - 1); p.skin &= 3; p.hair &= 3;
    if (p.name.size() > 22) p.name.resize(22);
    Profile &q = prof_[from];
    bool first = !q.have;
    p.yaw = q.yaw; p.pitch = q.pitch; p.dx = q.dx; p.dy = q.dy; p.dz = q.dz; p.have = true;
    q = p;
    if (first) log("avatar of %s received", member_name(from).c_str());
  }
  void save_avatar() {
    FILE *f = fopen(av_path_.c_str(), "wb");
    if (!f) return;
    fprintf(f, "look=%d\r\nskin=%d\r\nhair=%d\r\nseat=%d\r\ntag=%d,%d,%d\r\ntags=%d\r\ndesign=", me_.look, me_.skin, me_.hair, me_.seat,
            me_.tag[0], me_.tag[1], me_.tag[2], tags_on_ ? 1 : 0);
    uint8_t d[DESIGN_BYTES]; design_bytes(me_, d);
    for (int i = 0; i < DESIGN_BYTES; i++) fprintf(f, "%02x", d[i]);
    fprintf(f, "\r\n");
    fclose(f);
  }
  void load_avatar() {
    FILE *f = fopen(av_path_.c_str(), "rb");
    if (!f) return;
    static char line[2 * DESIGN_BYTES + 64];
    while (fgets(line, sizeof line, f)) {
      int a, b, c;
      if (sscanf(line, "look=%d", &a) == 1) me_.look = std::clamp(a, 0, crewav::LOOKS - 1);
      else if (sscanf(line, "skin=%d", &a) == 1) me_.skin = a & 3;
      else if (sscanf(line, "hair=%d", &a) == 1) me_.hair = a & 3;
      else if (sscanf(line, "seat=%d", &a) == 1) me_.seat = std::clamp(a, 0, 4);
      else if (sscanf(line, "tag=%d,%d,%d", &a, &b, &c) == 3) { me_.tag[0] = (uint8_t)a; me_.tag[1] = (uint8_t)b; me_.tag[2] = (uint8_t)c; }
      else if (sscanf(line, "tags=%d", &a) == 1) tags_on_ = a != 0;
      else if (!strncmp(line, "design=", 7) && strlen(line) >= 7 + 2 * (size_t)DESIGN_BYTES) {
        uint8_t d[DESIGN_BYTES];
        for (int i = 0; i < DESIGN_BYTES; i++) { unsigned x; sscanf(line + 7 + 2 * i, "%2x", &x); d[i] = (uint8_t)x; }
        memcpy(me_.pal, d, 45);
        for (int i = 0; i < crewav::DW * crewav::DH / 2; i++) { me_.px[2 * i] = d[45 + i] >> 4; me_.px[2 * i + 1] = d[45 + i] & 15; }
      }
    }
    fclose(f);
  }
  // seats: wanted seats first (lowest crew id wins), then automatic: the host takes the captain's seat, the others the
  // first officer's, the navigator's and the engineer's in id order. Same inputs on every PC = same seats everywhere.
  void assign_seats() {
    const std::map<int, int> prev = seats_;   // 05/12 user (avatars switch places): a seat's holder keeps it
    seats_.clear();
    std::vector<std::pair<int, int>> want;   // id, wanted 0 auto / 1..4
    for (auto &m : members_) {
      int w = m.id == my_id_ ? me_.seat : (prof_.count(m.id) ? prof_[m.id].seat : 0);
      want.push_back({m.id, w});
    }
    std::sort(want.begin(), want.end());
    bool taken[crewav::SEATS] = {};
    // 05/12 user (avatar position not synced): first everybody's real seat (the cockpit camera they use); two in one camera:
    // the one already sitting there keeps it, else the lowest id
    std::stable_sort(want.begin(), want.end(), [&](const std::pair<int, int> &a, const std::pair<int, int> &b) {
      auto lv = [&](int id) { return id == my_id_ ? live_seat_ : (prof_.count(id) ? prof_[id].live : -1); };
      auto pa = prev.find(a.first), pb = prev.find(b.first);
      bool ha = pa != prev.end() && pa->second == lv(a.first), hb = pb != prev.end() && pb->second == lv(b.first);
      return ha && !hb; });
    for (auto &w : want) {
      int lv = w.first == my_id_ ? live_seat_ : (prof_.count(w.first) ? prof_[w.first].live : -1);
      if (lv >= 0 && lv < crewav::SEATS && !taken[lv]) { taken[lv] = true; seats_[w.first] = lv; }
    }
    for (auto &w : want) if (seats_.count(w.first)) w.second = -1;
    for (auto &w : want) { auto pv = prev.find(w.first); if (!seats_.count(w.first) && pv != prev.end() && !taken[pv->second]) { taken[pv->second] = true; seats_[w.first] = pv->second; } }
    for (auto &w : want) if (w.second >= 1 && w.second <= 4 && !taken[w.second - 1] && !seats_.count(w.first)) { taken[w.second - 1] = true; seats_[w.first] = w.second - 1; }
    for (auto &w : want) {
      if (seats_.count(w.first)) continue;
      static const int host_order[] = {0, 1, 2, 3}, crew_order[] = {1, 0, 2, 3};
      const int *ord = w.first == 1 ? host_order : crew_order;
      for (int k = 0; k < 4; k++) if (!taken[ord[k]]) { taken[ord[k]] = true; seats_[w.first] = ord[k]; break; }
    }
    auto it = seats_.find(my_id_);
    seat_of_me_ = it == seats_.end() ? -1 : it->second;
  }
  void crew_tick() {
    double t = now_s();
    if (role_ == HOST && in_room_) {
      ctrl_timeouts();
      if (t - time_t_ > 10) { time_t_ = t; send_time(TARGET_ALL); }
    }
    if (ask_from_ && t > ask_until_ + 1) ask_from_ = 0;
    if (!in_room_ || !net_.up()) return;
    if (prof_dirty_ || t - prof_t_ > 8) { prof_dirty_ = false; prof_t_ = t; send_profile(TARGET_ALL); }
    // head pose from my camera, 10 Hz while it moves
    if (in->connected() && cam_slots_[0] == -1) {
      // 04/12 user (heads never moved): an indexed SimVar needs its index in the name - ":0" too (plain = no data)
      cam_slots_[0] = in->subscribe(VarDef{VarKind::A, "CAMERA GAMEPLAY PITCH YAW:0", "radians", 0});
      cam_slots_[1] = in->subscribe(VarDef{VarKind::A, "CAMERA GAMEPLAY PITCH YAW:1", "radians", 0});
      view_slots_[0] = in->subscribe(VarDef{VarKind::A, "CAMERA VIEW TYPE AND INDEX:0", "number", 0});
      view_slots_[1] = in->subscribe(VarDef{VarKind::A, "CAMERA VIEW TYPE AND INDEX:1", "number", 0});
      log("head: camera pitch / yaw %s, view type %s", cam_slots_[0] >= 0 && cam_slots_[1] >= 0 ? "subscribed" : "REJECTED by the sim",
          view_slots_[0] >= 0 && view_slots_[1] >= 0 ? "subscribed" : "REJECTED by the sim");
      if (cam_slots_[0] < 0 || cam_slots_[1] < 0) cam_slots_[0] = cam_slots_[1] = -2;   // no retry storm
    }
    if (cam_slots_[0] != -1 && t - pose_t_ > 0.05) {   // RC-21: 20 Hz (smoother figures)
      pose_t_ = t;
      live_seat_ = live_seat();
      // 05/12 user (heads still not moving): STRUCT EYEPOINT DYNAMIC ANGLE first (the cockpit camera's look angle), the
      // gameplay camera SimVar as the fallback
      double ang[3]; const char *src = "none";
      float pitch = 0, yaw = 0;
      bool dyn = in->eye_angle(ang);
      if (dyn && (std::fabs(ang[0]) > 1e-4 || std::fabs(ang[1]) > 1e-4)) dyn_seen_ = true;
      if (dyn && dyn_seen_) { pitch = (float)(-ang[0] * 57.29578); yaw = (float)(-ang[1] * 57.29578); src = "eye angle"; }
      else if (cam_slots_[0] >= 0) { pitch = (float)(-in->value(cam_slots_[0]) * 57.29578); yaw = (float)(-in->value(cam_slots_[1]) * 57.29578); src = "camera"; }
      if (strcmp(src, pose_src_)) { pose_src_ = src; log("head: look direction from %s", src); }
      if (!std::isfinite(pitch) || !std::isfinite(yaw)) pitch = yaw = 0;
      while (yaw > 180) yaw -= 360;
      while (yaw < -180) yaw += 360;
      yaw = std::clamp(yaw, -100.f, 100.f); pitch = std::clamp(pitch, -45.f, 45.f);
      float lean[3] = {0, 0, 0};
      head_lean(live_seat_, lean);
      bool moved = std::fabs(yaw - pose_sent_[0]) > 0.25f || std::fabs(pitch - pose_sent_[1]) > 0.25f || live_seat_ != seat_sent_;
      for (int i = 0; i < 3; i++) moved = moved || std::fabs(lean[i] - lean_sent_[i]) > 0.004f;
      if (moved || t - pose_sent_t_ > 5) {
        pose_sent_[0] = yaw; pose_sent_[1] = pitch; pose_sent_t_ = t;
        if (live_seat_ != seat_sent_ && seat_logs_ < 6) { seat_logs_++; log("head: I sit in seat %d", live_seat_); }
        seat_sent_ = live_seat_;
        if (pose_logs_ < 5 && moved) { pose_logs_++; log("head: sending yaw %.1f pitch %.1f lean %.2f %.2f %.2f seat %d", yaw, pitch, lean[0], lean[1], lean[2], live_seat_); }
        for (int i = 0; i < 3; i++) lean_sent_[i] = lean[i];
        Out o; o.u8(M_POSE); o.f32(yaw); o.f32(pitch); o.f32(lean[0]); o.f32(lean[1]); o.f32(lean[2]); o.f32((float)live_seat_);
        net_.data(TARGET_ALL, o.b.data(), o.size());
      }
    }
    // 05/12 user: the crew PC starts in the captain's camera although its figure sits elsewhere -> once per session, move
    // its camera to its seat (first officer: Pilot view option 5 = CoPilot camera)
    if (role_ == SLAVE && ready_ && !cam_moved_ && seat_of_me_ >= 0 && view_slots_[0] >= 0 && (cam_ready_t_ < 0 ? (cam_ready_t_ = t, false) : t - cam_ready_t_ > 3)) {
      cam_moved_ = true;
      if (seat_of_me_ == 1 && live_seat_ != 1) {
        in->set(VarDef{VarKind::A, "CAMERA VIEW TYPE AND INDEX:0", "number", 0}, 1);
        in->set(VarDef{VarKind::A, "CAMERA VIEW TYPE AND INDEX:1", "number", 0}, 5);
        log("head: my seat is the first officer's - camera moved there");
      }
    }
  }
  // the seat whose camera I use: CAMERA VIEW TYPE AND INDEX (cameras.cfg: Pilot views 2 = Captain, 5 = First Officer;
  // Instrument views in file order: 0 Navigator, 1 Flight Engineer, 5 FE Panel, 9 Captain Console, 10 FO Console; the
  // other instrument / quick views keep the last seat), outside views = none. Without the SimVar: nearest seat camera.
  int live_seat() {
    if (view_slots_[0] >= 0 && view_slots_[1] >= 0) {
      int ty = (int)std::lround(in->value(view_slots_[0])), ix = (int)std::lround(in->value(view_slots_[1]));
      if (ty == 1) return ix == 5 ? 1 : (ix == 1 || ix == 2 || ix == 4) ? 0 : live_seat_;
      if (ty == 2) { static const int INSTR[] = {2, 3, -1, -1, -1, 3, -1, -1, -1, 0, 1}; int v = ix >= 0 && ix < 11 ? INSTR[ix] : -1; return v >= 0 ? v : live_seat_; }
      if (ty == 3) return live_seat_;
      if (ty == 4 || ty == 5) return live_seat_;   // 05/12 user (avatars switch places): an outside view keeps the last seat
    }
    double o[3];
    if (!in->eye_offset(o)) return live_seat_;
    int best = live_seat_; double bn = 0.6 * 0.6;
    for (int k = 0; k < crewav::SEATS; k++) { double n = 0; for (int i = 0; i < 3; i++) { double v = o[i] * 0.3048 - SEAT_REF[k][i]; n += v * v; } if (n < bn) { bn = n; best = k; } }
    return best;
  }
  // 05/12 user: "the head should be where I actually look, and my position synced too": STRUCT EYEPOINT DYNAMIC OFFSET minus my
  // seat camera's InitialXyz (cameras.cfg, m from the captain eye) = how far the pilot leans. The offset may or may not hold the
  // camera's own InitialXyz - whichever reading is smaller wins (RC-21: no cut-off, the body follows)
  static constexpr double SEAT_REF[4][3] = {{0, 0, 0}, {0.981, 0, 0}, {0.5, 0, -0.4}, {0.478, 0.028, -1.194}};
  void head_lean(int seat, float out[3]) {
    double o[3];
    if (seat < 0 || !in->eye_offset(o)) return;
    double a[3], b[3], na = 0, nb = 0;
    for (int i = 0; i < 3; i++) { a[i] = o[i] * 0.3048; b[i] = a[i] - SEAT_REF[seat][i]; na += a[i] * a[i]; nb += b[i] * b[i]; }
    // 05/12 in-sim check (FO leaning 0.5 m toward the captain moved the figure toward the window): "the smaller reading" flips
    // to the raw offset on a lean past half the seat offset. Hysteresis instead: the reading in use is kept until the other
    // one has been clearly smaller (< 0.12 m while this one is > 0.3 m) for 2 s (a fixed latch locked onto the zero offset a
    // view reports for its first frames)
    {
      const double sa = std::sqrt(na), sb = std::sqrt(nb), t = now_s();
      if (lean_mode_seat_ != seat) { lean_mode_seat_ = seat; lean_mode_ = sb < sa ? 1 : 0; lean_flip_t_ = -1; }
      const double cur = lean_mode_ == 1 ? sb : sa, oth = lean_mode_ == 1 ? sa : sb;
      if (oth < 0.12 && cur > 0.3) { if (lean_flip_t_ < 0) lean_flip_t_ = t; else if (t - lean_flip_t_ > 2) { lean_mode_ ^= 1; lean_flip_t_ = -1; } }
      else lean_flip_t_ = -1;
    }
    const double *d = lean_mode_ == 1 ? b : a;
    if (!eye_logged_) { eye_logged_ = true; log("head: eye offset %.2f %.2f %.2f ft, seat %d, lean %.2f %.2f %.2f m", o[0], o[1], o[2], seat, d[0], d[1], d[2]); }
    // RC-21 (05/12 user: "the whole avatar should move when I move in the cockpit"): the whole offset; the receivers split it
    // into the head lean (first 0.25 m) and the body movement (the rest)
    static const double LIM[3] = {2.5, 1.2, 4.5};
    for (int i = 0; i < 3; i++) out[i] = (float)std::clamp(d[i], -LIM[i], LIM[i]);
  }
  void avatars_publish() {
    if (!in->connected()) return;
    double t = now_s(), dt = std::clamp(t - av_t_, 0.0, 0.5);
    av_t_ = t;
    struct Show { bool on = false; const Profile *p = nullptr; bool tag = false; };
    Show sh[crewav::SEATS];
    // 04/12 user: figures only for the OTHER crew members (never yourself, nobody when flying alone); the menu's
    // "Crew avatars" switch hides them completely
    bool figures = efb::menu_avatars();
    if (in_room_) {
      assign_seats();
      if (figures) for (auto &s : seats_) {
        if (s.first == my_id_) continue;
        auto it = prof_.find(s.first);
        static Profile anon[crewav::SEATS];
        if (it == prof_.end()) anon[s.second].name = member_name(s.first);
        sh[s.second].on = true;
        sh[s.second].p = it != prof_.end() ? &it->second : &anon[s.second];
        sh[s.second].tag = tags_on_;
      }
    } else {
      seats_.clear(); seat_of_me_ = -1;
    }
    float k = (float)(1 - std::exp(-dt / 0.10));
    for (int s = 0; s < crewav::SEATS; s++) {
      crewav::Seat &cs = crewav::g_seat[s];
      std::string pre = "T154SC_AV" + std::to_string(s) + "_";
      if (!sh[s].on) {
        if (cs.on) { cs.on = false; crewav::g_gen++; }
        pub(pre + "ON", 0);
        continue;
      }
      const Profile &p = *sh[s].p;
      sy_[s] += (p.yaw - sy_[s]) * k; sp_[s] += (p.pitch - sp_[s]) * k;
      sx_[s] += (p.dx - sx_[s]) * k; sh_[s] += (p.dy - sh_[s]) * k; sz_[s] += (p.dz - sz_[s]) * k;
      cs.on = true; cs.tag = sh[s].tag && !p.name.empty(); cs.look = p.look; cs.skin = p.skin; cs.hair = p.hair;
      memcpy(cs.tag_rgb, p.tag, 3);
      snprintf(cs.name, sizeof cs.name, "%s", p.name.c_str());
      memcpy(cs.pal, p.pal, sizeof cs.pal); memcpy(cs.px, p.px, sizeof cs.px);
      cs.yaw = sy_[s]; cs.pitch = sp_[s];
      pub(pre + "ON", 1); pub(pre + "LOOK", p.look); pub(pre + "SKIN", p.skin); pub(pre + "HAIR", p.hair);
      pub(pre + "TAG", cs.tag ? 1 : 0);
      pub(pre + "YAW", std::round(sy_[s] * 10) / 10); pub(pre + "PITCH", std::round(sp_[s] * 10) / 10);
      {   // lean into the figure's frame (model: x = figure's left, z forward; the engineer sits turned -90 deg)
        static const float SEAT_YAW[crewav::SEATS] = {0, 0, 0, -90};   // = tools/port_avatars.js SEATS[].yaw
        float mx = -sx_[s], mz = sz_[s], a = -SEAT_YAW[s] * 3.14159265f / 180;
        float lx = mx * std::cos(a) + mz * std::sin(a), lz = -mx * std::sin(a) + mz * std::cos(a);
        const float kfig = 1 / 0.92f;   // the figures are scaled to 92 % (tools/port_avatars.js FIG_SCALE): metres in the seat frame
        // 05/12 (in-sim check: a 0.5 m forward lean slid the body out of the seat, the head floated ahead on its neck): the upper
        // body first tilts about the hip (LP pitch + = forward, up to 40 deg; LR roll + = figure's left, up to 30 deg; legs stay),
        // the head leans the rest up to 0.12 m (0.12 m up / down), the body (BX..BZ, move_x/y/z) slides only what is left.
        // The tilt lowers the head a little - like a real pilot leaning in; the vertical camera offset goes to the head / body.
        float d[3] = {lx * kfig, sh_[s] * kfig, lz * kfig}, hl[3];
        const float H = 0.61f;   // hip pivot -> neck pivot, figure units (tools/port_avatars.js J.N - J.P)
        const float lp = std::clamp(std::atan2(d[2], H), -0.40f, 0.70f), lr = std::clamp(std::atan2(d[0], H), -0.52f, 0.52f);
        const float carried[3] = {H * std::cos(lp) * std::sin(lr), 0, H * std::sin(lp)};
        float e[3];
        for (int i = 0; i < 3; i++) e[i] = d[i] - carried[i];
        static const float HL[3] = {0.08f, 0.12f, 0.06f};   // forward: 6 cm (more showed a bare neck ahead of the collar)
        for (int i = 0; i < 3; i++) hl[i] = std::clamp(e[i], -HL[i], HL[i]);
        auto q = [](float v) { return std::round(v * 500) / 500; };   // 2 mm
        pub(pre + "LP", std::round(lp * 57.29578f * 10) / 10); pub(pre + "LR", std::round(lr * 57.29578f * 10) / 10);
        pub(pre + "DX", q(hl[0])); pub(pre + "DY", q(hl[1])); pub(pre + "DZ", q(hl[2]));
        pub(pre + "BX", q(e[0] - hl[0])); pub(pre + "BY", q(e[1] - hl[1])); pub(pre + "BZ", q(e[2] - hl[2]));
      }
    }
  }

  // ---- time (the host's UTC date and time; MSFS weather: use live weather on every PC) -------------------------------------
  bool time_sub() {
    if (!in->connected()) return false;
    if (time_slots_[0] < 0) {
      time_slots_[0] = in->subscribe(VarDef{VarKind::E, "ZULU TIME", "seconds", 0});
      time_slots_[1] = in->subscribe(VarDef{VarKind::E, "ZULU DAY OF YEAR", "number", 0});
      time_slots_[2] = in->subscribe(VarDef{VarKind::E, "ZULU YEAR", "number", 0});
      return false;
    }
    return true;
  }
  void send_time(int target) {
    if (!time_sub()) return;
    double z = in->value(time_slots_[0]), d = in->value(time_slots_[1]), y = in->value(time_slots_[2]);
    if (!(y > 1900) || !(d >= 1)) return;
    Out o; o.u8(M_TIME); o.f64(z); o.u16((int)d); o.u16((int)y);
    net_.data(target, o.b.data(), o.size());
  }
  void time_follow(double z, int doy, int yr) {
    if (!time_sub() || now_s() - time_set_t_ < 30) return;
    double lz = in->value(time_slots_[0]), ld = in->value(time_slots_[1]), ly = in->value(time_slots_[2]);
    double diff = std::fabs(lz - z);
    if (diff > 43200) diff = 86400 - diff;
    if ((int)ly == yr && (int)ld == doy && diff < 90) return;
    time_set_t_ = now_s();
    int h = (int)std::floor(z / 3600) % 24, m = (int)std::floor(z / 60) % 60;
    int32_t p[5] = {0, 0, 0, 0, 0};
    p[0] = yr; in->key_event("ZULU_YEAR_SET", p);
    p[0] = doy; in->key_event("ZULU_DAY_SET", p);
    p[0] = h; in->key_event("ZULU_HOURS_SET", p);
    p[0] = m; in->key_event("ZULU_MINUTES_SET", p);
    log("time: following the host (UTC %02d:%02d, day %d of %d)", h, m, doy, yr);
  }
};

}  // namespace

// ---- public ------------------------------------------------------------------------------------------------------------
SimLink *share_wrap(SimLink *inner, int argc, char **argv) {
  if (!inner) return inner;
  ShareLink *s = new ShareLink(inner);
  s->configure(argc, argv);
  g_share = s;
  schook::pre_pull = [] { g_share->on_pre_pull(); };
  schook::input = [](int k, const char *n, int i, const char *l, double v) { return g_share->on_input(k, n, i, l, v); };
  schook::cmd = [](const char *n, int p) { g_share->on_cmd(n, p); };
  schook::post_systems = [] { g_share->on_post_systems(); };
  schook::touch = [](int a, int k, float x, float y, float v) { return g_share->touch_local(a, k, x, y, v); };
  schook::touch_remote = [](int *a, int *k, float *x, float *y, float *v) { return g_share->touch_remote(a, k, x, y, v); };
  std::string why;
  if (!share::crypto_selftest(&why)) host_logf("share", "ERROR: crypto self-test failed (%s) - shared cockpit disabled", why.c_str());
  else s->start_if_requested();
  return s;
}
bool share_mouse_local(int g, float x, float y, unsigned f) { return g_share ? g_share->mouse_local(g, x, y, f) : true; }
bool share_mouse_remote(int *g, float *x, float *y, unsigned *f) { return g_share ? g_share->mouse_remote(g, x, y, f) : false; }

}  // namespace bridge
}  // namespace t154
