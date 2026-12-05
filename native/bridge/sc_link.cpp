// Tu-154M systems bridge, stream BR-SC: SimLink on the MSFS 2024 SimConnect SDK (static lib).
//
// Variables: every subscribed A:/E:/L: var is one datum (DatumID = slot) in a chunk data definition of <= kChunk datums,
// requested on the user aircraft with PERIOD_SIM_FRAME | FLAG_CHANGED | FLAG_TAGGED (only changed datums travel, as
// {DatumID, FLOAT64} pairs). New subscriptions go into the open (tail) chunk, which is cleared, rebuilt and re-requested
// at the next pump/flush (same request id = replaces the running request); full chunks are never touched again.
// A datum SimConnect rejects (exception on its AddToDataDefinition send id) is marked bad and left out of later
// rebuilds; tagged format keeps the other datums valid. L: vars use MSFS 2024's "L:name" datums.
// Writes: one ordered queue per frame; consecutive sets are batched into one tagged SetDataOnSimObject per chunk,
// key events (TransmitClientEvent_EX1, priority DEFAULT = below our own key group) and input events keep their order.
// Keys: watch_keys() maps each name to its own client event (separate from the transmit ids) in one notification group,
// maskable, priority HIGHEST_MASKABLE (env T154_KEYS_NOMASK=1: observed only). Our own transmits of a watched key are not
// reported back (priority + a one-shot echo filter).
// Frame: the "Frame" system event; sim time = SIMULATION TIME of the same frame (own definition).
// Connection: non-blocking dispatch loop (<= 2000 messages per pump), heartbeat RequestSystemState every 2 s (a failing
// call = pipe gone -> close(); the host re-opens), QUIT -> quit_requested().
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <windows.h>
#include <SimConnect.h>
#pragma comment(lib, "ws2_32.lib")
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>
#include "simlink.h"
#include "sc_bridge.h"
#include "sc_confirm.h"
#include "core/sim_label.h"

namespace t154 {
namespace bridge {
namespace {

enum : DWORD {
  DEF_TIME = 1, DEF_TRAFFIC = 2, DEF_EYE = 3, DEF_EYEOFF = 4, DEF_EYEANG = 5, DEF_STR0 = 1000, DEF_VAR0 = 100000,
  REQ_TIME = 1, REQ_TRAFFIC = 2, REQ_SIM = 3, REQ_AIRCRAFT = 4, REQ_INPUTS = 5, REQ_HEART = 6, REQ_EYE = 7, REQ_EYEOFF = 8, REQ_EYEANG = 9, REQ_STR0 = 1000, REQ_VAR0 = 100000,
  EV_FRAME = 1, EV_SIMSTART = 2, EV_SIMSTOP = 3, EV_PAUSE = 4, EV_AIRCRAFT = 5, EV_PAUSE_OLD = 6,
  EV_TX0 = 10000,       // transmit client events
  EV_WATCH0 = 50000,    // watched (intercepted) client events
  GRP_KEYS = 1,
};
const size_t kChunk = 400;
const int kMaxStr = 32;

std::string lower(std::string s) { for (char &c : s) c = (char)tolower((unsigned char)c); return s; }
std::string upper(std::string s) { for (char &c : s) c = (char)toupper((unsigned char)c); return s; }
double now_s() { return GetTickCount64() / 1000.0; }

// c.v = what value() answers; writes stay pending until the sim confirms them (sc_confirm.h)
struct Slot { VarDef d; std::string scname, unit; Confirm c; int chunk = -1; bool bad = false; };
struct Chunk { std::vector<int> slots; bool dirty = false; bool created = false; };
struct Op { int kind; int slot; double v; DWORD ev; int32_t p[5]; std::string name; };   // 0 set, 1 key, 2 input event
struct StrVar { std::string name; std::string val; bool have = false; bool bad = false; bool created = false; };

// every SimConnect call is recorded (send id -> what) so an exception names its call
enum SendKind { S_OTHER, S_MAP_TX, S_ENUM, S_DATUM };
struct SendRec { DWORD sid; int kind; int idx; char what[120]; };
const int kSendRing = 8192;

#pragma pack(push, 1)
struct TrafficRec { double lat, lon, alt_m, vs_fpm, is_user; };   // is_user: the by-type request returns our own aircraft too (TCAS ghost "+04" just behind)
struct TagPair { DWORD id; double v; };
#pragma pack(pop)

class ScLink;
ScLink *g_self = nullptr;

class ScLink : public SimLink {
 public:
  ScLink() { ev_ = CreateEventW(nullptr, FALSE, FALSE, nullptr); }
  ~ScLink() override { close(); if (ev_) CloseHandle(ev_); if (g_self == this) g_self = nullptr; }

  bool open(const char *client_name) override {
    if (h_) return true;
    quit_ = false;
    if (FAILED(SimConnect_Open(&h_, client_name ? client_name : "Tu154M_Systems", nullptr, 0, ev_, 0))) { h_ = nullptr; return false; }
    ring_n_ = 0;
    opened_frames_ = 0; summary_done_ = false;
    // system state
    rec(S_OTHER, 0, "open (SimConnect_Open)");
    SimConnect_SubscribeToSystemEvent(h_, EV_FRAME, "Frame"); rec(S_OTHER, 0, "SubscribeToSystemEvent Frame");
    SimConnect_SubscribeToSystemEvent(h_, EV_SIMSTART, "SimStart"); rec(S_OTHER, 0, "SubscribeToSystemEvent SimStart");
    SimConnect_SubscribeToSystemEvent(h_, EV_SIMSTOP, "SimStop"); rec(S_OTHER, 0, "SubscribeToSystemEvent SimStop");
    SimConnect_SubscribeToSystemEvent(h_, EV_PAUSE, "Pause_EX1"); rec(S_OTHER, 0, "SubscribeToSystemEvent Pause_EX1");
    SimConnect_SubscribeToSystemEvent(h_, EV_AIRCRAFT, "AircraftLoaded"); rec(S_OTHER, 0, "SubscribeToSystemEvent AircraftLoaded");
    SimConnect_RequestSystemState(h_, REQ_SIM, "Sim"); rec(S_OTHER, 0, "RequestSystemState Sim");
    SimConnect_RequestSystemState(h_, REQ_AIRCRAFT, "AircraftLoaded"); rec(S_OTHER, 0, "RequestSystemState AircraftLoaded");
    // sim time of every frame
    SimConnect_AddToDataDefinition(h_, DEF_TIME, "SIMULATION TIME", "seconds", SIMCONNECT_DATATYPE_FLOAT64); rec(S_OTHER, 0, "def %u add SIMULATION TIME", DEF_TIME);
    SimConnect_RequestDataOnSimObject(h_, REQ_TIME, DEF_TIME, SIMCONNECT_OBJECT_ID_USER, SIMCONNECT_PERIOD_SIM_FRAME); rec(S_OTHER, 0, "def %u request (sim time)", DEF_TIME);
    // camera eye point (shared cockpit head position), about 10 Hz
    SimConnect_AddToDataDefinition(h_, DEF_EYE, "EYEPOINT POSITION", nullptr, SIMCONNECT_DATATYPE_XYZ); rec(S_OTHER, 0, "def %u add EYEPOINT POSITION", DEF_EYE);
    SimConnect_RequestDataOnSimObject(h_, REQ_EYE, DEF_EYE, SIMCONNECT_OBJECT_ID_USER, SIMCONNECT_PERIOD_SIM_FRAME, 0, 0, 6); rec(S_OTHER, 0, "def %u request (eye point)", DEF_EYE);
    eye_ok_ = false;
    // 05/12 user (heads / positions not synced): the live camera offset and look angle (own definitions: one unknown
    // name must not stop the others)
    SimConnect_AddToDataDefinition(h_, DEF_EYEOFF, "STRUCT EYEPOINT DYNAMIC OFFSET", nullptr, SIMCONNECT_DATATYPE_XYZ); rec(S_OTHER, 0, "def %u add STRUCT EYEPOINT DYNAMIC OFFSET", DEF_EYEOFF);
    SimConnect_RequestDataOnSimObject(h_, REQ_EYEOFF, DEF_EYEOFF, SIMCONNECT_OBJECT_ID_USER, SIMCONNECT_PERIOD_SIM_FRAME, 0, 0, 3); rec(S_OTHER, 0, "def %u request (eye offset)", DEF_EYEOFF);
    SimConnect_AddToDataDefinition(h_, DEF_EYEANG, "STRUCT EYEPOINT DYNAMIC ANGLE", nullptr, SIMCONNECT_DATATYPE_XYZ); rec(S_OTHER, 0, "def %u add STRUCT EYEPOINT DYNAMIC ANGLE", DEF_EYEANG);
    SimConnect_RequestDataOnSimObject(h_, REQ_EYEANG, DEF_EYEANG, SIMCONNECT_OBJECT_ID_USER, SIMCONNECT_PERIOD_SIM_FRAME, 0, 0, 3); rec(S_OTHER, 0, "def %u request (eye angle)", DEF_EYEANG);
    eoff_ok_ = eang_ok_ = false;
    // traffic
    const char *tv[5][2] = {{"PLANE LATITUDE", "degrees"}, {"PLANE LONGITUDE", "degrees"}, {"PLANE ALTITUDE", "meters"}, {"VERTICAL SPEED", "feet per minute"}, {"IS USER SIM", "Bool"}};
    for (auto &v : tv) { SimConnect_AddToDataDefinition(h_, DEF_TRAFFIC, v[0], v[1], SIMCONNECT_DATATYPE_FLOAT64); rec(S_OTHER, 0, "def %u (traffic) add %s", DEF_TRAFFIC, v[0]); }
    // input events: enumerated once the flight runs (an enumerate during loading fails with exception 1 -> retried)
    enum_tries_ = 0; enum_at_ = now_s() + 2;
    for (StrVar &v : strs_) v.created = false;
    for (size_t i = 0; i < strs_.size(); i++) str_define((int)i);
    for (Chunk &c : chunks_) { c.dirty = true; c.created = false; }
    group_created_ = false; bad_tx_.clear(); tx_map_t_.clear(); n_exc_ = 0; lv_changed_ = 0; lv_count_.clear(); n_stale_ = n_lost_ = 0; pend_list_.clear(); deferred_.clear(); lv_last_log_ = now_s();
    tx_ids_.clear();
    watched_applied_.clear();
    apply_watch();
    last_heart_ = now_s();
    g_self = this;
    set_string_var_source(&ScLink::str_source);
    host_log("SC", "SimConnect open");
    return true;
  }
  void close() override { close_why("requested by the host"); }
  void close_why(const char *why) {
    if (h_) { SimConnect_Close(h_); h_ = nullptr; host_logf("SC", "SimConnect closed (%s)", why); }
    if (g_self == this) set_string_var_source(nullptr);
    slots_.clear(); slot_by_key_.clear(); chunks_.clear(); sendid_slot_.clear(); ops_.clear();
    notes_.clear(); traffic_.clear(); traffic_acc_.clear(); inputs_.clear(); inputs_ready_ = false; pending_inputs_.clear();
    tx_ids_.clear(); watched_applied_.clear(); echo_.clear();
    st_ = SysState();
    frame_ = false;
  }
  bool connected() const override { return h_ != nullptr; }
  bool quit_requested() const override { return quit_; }
  const SysState &state() const override { return st_; }

  bool pump(double *sim_time_s) override {
    if (notes_consumed_) { notes_.clear(); notes_consumed_ = false; }
    if (!h_) return false;
    rebuild();
    frame_ = false;
    SIMCONNECT_RECV *p = nullptr;
    DWORD cb = 0;
    for (int guard = 0; guard < 2000 && h_ && SUCCEEDED(SimConnect_GetNextDispatch(h_, &p, &cb)) && p; guard++) {
      handle(p, cb);
      p = nullptr;
    }
    if (!h_) return false;
    test_keys();
    double t = now_s();
    pend_timeouts(t);
    if (t - last_heart_ >= 2.0) {
      last_heart_ = t;
      if (FAILED(SimConnect_RequestSystemState(h_, REQ_HEART, "Sim"))) { close_why("connection lost: heartbeat call failed"); return false; }
      rec(S_OTHER, 0, "RequestSystemState Sim (heartbeat)");
    }
    if (!inputs_ready_ && enum_at_ > 0 && t >= enum_at_ && st_.sim_running && !st_.aircraft_path.empty()) {
      enum_at_ = 0;
      enum_tries_++;
      SimConnect_EnumerateInputEvents(h_, REQ_INPUTS);
      rec(S_ENUM, 0, "EnumerateInputEvents (try %d)", enum_tries_);
    }
    if (t - lv_last_log_ >= 10.0) {   // do cockpit clicks / menu writes arrive? (one line per 10 s)
      lv_last_log_ = t;
      std::vector<std::pair<long, std::string>> top;
      for (auto &kv : lv_count_) top.push_back({kv.second, kv.first});
      std::sort(top.begin(), top.end(), [](const std::pair<long, std::string> &a, const std::pair<long, std::string> &b) { return a.first > b.first; });
      std::string ex;
      for (size_t i = 0; i < top.size() && i < 5; i++) ex += (i ? ", " : " top: ") + top[i].second + " x" + std::to_string(top[i].first);
      host_logf("SC", "L:var traffic: %ld genuine sim-side L:var changes in 10 s (%ld stale snapshots ignored, %ld writes not confirmed in 0.5 s)%s",
                lv_changed_, n_stale_, n_lost_, ex.c_str());
      lv_changed_ = 0; n_stale_ = 0; n_lost_ = 0; lv_count_.clear();
    }
    if (frame_) {
      if (++opened_frames_ == 600) summary();
      if (sim_time_s) *sim_time_s = sim_time_;
      notes_consumed_ = true;   // the caller reads notes() for this frame; cleared at the next pump
      echo_.clear();
      return true;
    }
    return false;
  }

  int subscribe(const VarDef &d) override {
    if (d.name.empty()) { host_log("SC", "subscribe rejected: empty name"); return -1; }
    std::string unit = d.kind == VarKind::L ? (d.unit.empty() ? "number" : d.unit) : (d.unit.empty() ? "number" : d.unit);
    std::string sc;
    if (d.kind == VarKind::L) sc = "L:" + d.name;
    else {
      sc = upper(d.name);
      if (sc.compare(0, 2, "A:") == 0 || sc.compare(0, 2, "E:") == 0) sc = sc.substr(2);   // SimConnect: plain names
      if (d.index > 0) sc += ":" + std::to_string(d.index);
    }
    std::string key = sc + "|" + lower(unit);
    auto it = slot_by_key_.find(key);
    if (it != slot_by_key_.end()) return it->second;
    if (lower(unit) == "string") { host_logf("SC", "subscribe rejected: %s (%s) - strings go through the string source", sc.c_str(), unit.c_str()); return -1; }   // strings: set_string_var_source path, not a FLOAT64 datum
    Slot s;
    s.d = d; s.scname = sc; s.unit = unit;
    slots_.push_back(s);
    int id = (int)slots_.size() - 1;
    slot_by_key_.emplace(key, id);
    if (chunks_.empty() || chunks_.back().slots.size() >= kChunk) chunks_.push_back(Chunk());
    chunks_.back().slots.push_back(id);
    chunks_.back().dirty = true;
    slots_[id].chunk = (int)chunks_.size() - 1;
    return id;
  }
  double value(int slot) const override { return (slot >= 0 && slot < (int)slots_.size()) ? slots_[slot].c.v : 0; }
  void set(const VarDef &d, double v) override {
    int s = subscribe(d);
    if (s < 0 || !h_) return;
    Confirm &c = slots_[s].c;
    bool was = c.pend;
    if (c.write(v, now_s()) && !was) pend_list_.push_back(s);
    Op o; o.kind = 0; o.slot = s; o.v = v; o.ev = 0;
    ops_.push_back(o);
  }
  void key_event(const char *name, const int32_t p[5]) override {
    if (!name || !*name || !h_) return;
    Op o; o.kind = 1; o.slot = -1; o.v = 0; o.ev = tx_id(name); o.name = name;
    for (int k = 0; k < 5; k++) o.p[k] = p ? p[k] : 0;
    ops_.push_back(o);
  }
  void input_event(const char *name, double v) override {
    if (!name || !*name || !h_) return;
    Op o; o.kind = 2; o.slot = -1; o.v = v; o.ev = 0; o.name = name;
    ops_.push_back(o);
  }
  void watch_keys(const std::vector<std::string> &names) override {
    watched_ = names;
    host_logf("SC", "hardware keys: %zu watched%s", names.size(), names.empty() ? " (released)" : "");
    apply_watch();
  }
  uint32_t key_id(const char *name) override {
    if (!name) return 0;
    for (size_t i = 0; i < watched_.size(); i++) if (watched_[i] == name) return EV_WATCH0 + (uint32_t)i;
    return 0;
  }
  const std::vector<KeyNote> &notes() const override { return notes_; }
  bool eye_offset(double xyz[3]) override { if (!eoff_ok_) return false; for (int i = 0; i < 3; i++) xyz[i] = eoff_[i]; return true; }
  bool eye_angle(double xyz[3]) override { if (!eang_ok_) return false; for (int i = 0; i < 3; i++) xyz[i] = eang_[i]; return true; }
  bool eyepoint(double xyz[3]) override { if (!eye_ok_) return false; xyz[0] = eye_[0]; xyz[1] = eye_[1]; xyz[2] = eye_[2]; return true; }
  const std::vector<Traffic> &traffic(double radius_m) override {
    double t = now_s();
    if (h_ && t - traffic_req_ >= 1.0) {
      traffic_req_ = t;
      SimConnect_RequestDataOnSimObjectType(h_, REQ_TRAFFIC, DEF_TRAFFIC, (DWORD)std::max(0.0, std::min(radius_m, 200000.0)), SIMCONNECT_SIMOBJECT_TYPE_AIRCRAFT);
      rec(S_OTHER, 0, "def %u request by type (traffic)", DEF_TRAFFIC);
    }
    return traffic_;
  }
  void flush() override {
    if (!h_) { ops_.clear(); deferred_.clear(); return; }
    rebuild();
    if (!ops_.empty()) { char cr[64]; snprintf(cr, sizeof cr, "sc flush %zu ops", ops_.size()); host_crumb(cr); }
    std::unordered_map<int, std::vector<TagPair>> batch;   // chunk -> pairs (latest value per slot wins inside a batch)
    auto send_sets = [&]() {
      for (auto &b : batch) {
        if (b.second.empty()) continue;
        SimConnect_SetDataOnSimObject(h_, DEF_VAR0 + (DWORD)b.first, SIMCONNECT_OBJECT_ID_USER, SIMCONNECT_DATA_SET_FLAG_TAGGED, 1,
                                      (DWORD)(b.second.size() * sizeof(TagPair)), b.second.data());
        rec(S_OTHER, 0, "def %u set %zu values (first %s)", DEF_VAR0 + (DWORD)b.first, b.second.size(), slots_[b.second[0].id].scname.c_str());
      }
      batch.clear();
    };
    for (const Op &o : ops_) {
      if (o.kind == 0) {
        const Slot &s = slots_[o.slot];
        if (s.bad || s.chunk < 0) continue;
        std::vector<TagPair> &v = batch[s.chunk];
        bool found = false;
        for (TagPair &tp : v) if (tp.id == (DWORD)o.slot) { tp.v = o.v; found = true; break; }
        if (!found) v.push_back(TagPair{(DWORD)o.slot, o.v});
      } else if (o.kind == 1) {
        send_sets();
        if (bad_tx_.count(o.ev)) continue;
        auto mt = tx_map_t_.find(o.ev);
        if (mt != tx_map_t_.end()) {
          if (now_s() - mt->second < 1.0) { if (deferred_.size() < 256) deferred_.push_back(o); continue; }
          tx_map_t_.erase(mt);
        }   // the sim does not know this event (logged once at its map exception)
        // 05/12: MSFS 2020 ignores key events transmitted at priority DEFAULT (sim-tested with a separate client: brake axes
        // never moved, priority HIGHEST works) -> 2020 transmits at HIGHEST; its key group does not mask (apply_watch), so
        // our own events pass it and come back only as echoes
        const DWORD pri = !strcmp(sim_label(), "MSFS 2020") ? SIMCONNECT_GROUP_PRIORITY_HIGHEST : SIMCONNECT_GROUP_PRIORITY_DEFAULT;
        SimConnect_TransmitClientEvent_EX1(h_, SIMCONNECT_OBJECT_ID_USER, o.ev, pri, SIMCONNECT_EVENT_FLAG_GROUPID_IS_PRIORITY,
                                           (DWORD)o.p[0], (DWORD)o.p[1], (DWORD)o.p[2], (DWORD)o.p[3], (DWORD)o.p[4]);
        rec(S_OTHER, 0, "transmit key event %s (%d)", o.name.c_str(), o.p[0]);
        if (key_id(o.name.c_str())) echo_.push_back(KeyNote{key_id(o.name.c_str()), {o.p[0], o.p[1], o.p[2], o.p[3], o.p[4]}});
      } else {
        send_sets();
        send_input(o.name, o.v);
      }
    }
    send_sets();
    ops_.clear();
    if (!deferred_.empty()) ops_.swap(deferred_);   // retried at the next flush (order kept among themselves)
  }

  // string SimVars (LIVERY NAME, ATC ID ...): one STRING256 definition each, refreshed once per second
  static bool str_source(const char *name, std::string *out) { return g_self ? g_self->str_get(name, out) : false; }
  bool str_get(const char *name, std::string *out) {
    std::string n = upper(name ? name : "");
    for (StrVar &s : strs_) if (s.name == n) { if (s.have) *out = s.val; return s.have; }
    if ((int)strs_.size() >= kMaxStr || n.empty()) return false;
    strs_.push_back(StrVar{n, "", false, false});
    if (h_) str_define((int)strs_.size() - 1);
    return false;
  }
  void wait(int ms) { if (h_ && ev_) WaitForSingleObject(ev_, (DWORD)std::max(0, ms)); else Sleep((DWORD)std::max(0, ms)); }

 private:
  HANDLE h_ = nullptr, ev_ = nullptr;
  bool quit_ = false, frame_ = false, notes_consumed_ = false;
  double sim_time_ = 0, last_heart_ = 0, traffic_req_ = -10, eye_[3] = {0, 0, 0};
  bool eye_ok_ = false, eoff_ok_ = false, eang_ok_ = false;
  double eoff_[3] = {0, 0, 0}, eang_[3] = {0, 0, 0};
  SysState st_;
  std::vector<Slot> slots_;
  std::unordered_map<std::string, int> slot_by_key_;
  std::vector<Chunk> chunks_;
  std::unordered_map<DWORD, int> sendid_slot_;
  std::vector<Op> ops_;
  std::vector<KeyNote> notes_, echo_;
  std::vector<Traffic> traffic_, traffic_acc_;
  std::unordered_map<std::string, DWORD> tx_ids_;
  DWORD tx_next_ = EV_TX0;
  std::vector<std::string> watched_, watched_applied_;
  std::unordered_map<std::string, UINT64> inputs_;
  bool inputs_ready_ = false;
  std::vector<std::pair<std::string, double>> pending_inputs_;
  std::vector<StrVar> strs_;
  long opened_frames_ = 0, n_datums_ = 0, n_bad_ = 0, n_exc_ = 0;
  bool summary_done_ = false;
  std::vector<SendRec> ring_ = std::vector<SendRec>(kSendRing);
  long ring_n_ = 0;
  bool group_created_ = false;
  std::unordered_map<DWORD, std::string> bad_tx_;   // client event id -> name the sim rejected
  int enum_tries_ = 0;
  double enum_at_ = 0;
  long lv_changed_ = 0;
  double lv_last_log_ = 0;
  std::unordered_map<std::string, long> lv_count_;
  long n_stale_ = 0, n_lost_ = 0;
  std::vector<int> pend_list_;
  std::unordered_map<DWORD, double> tx_map_t_;          // client event id -> map time (unknown names wait 1 s)
  std::vector<Op> deferred_;
  // record the call just sent (send id -> kind / index / text)
  void rec(int kind, int idx, const char *fmt, ...) {
    DWORD sid = 0;
    if (!h_ || FAILED(SimConnect_GetLastSentPacketID(h_, &sid))) return;
    SendRec &r = ring_[ring_n_++ % kSendRing];
    r.sid = sid; r.kind = kind; r.idx = idx;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(r.what, sizeof r.what, fmt, ap);
    va_end(ap);
  }
  const SendRec *find_send(DWORD sid) const {
    long n = std::min<long>(ring_n_, kSendRing);
    for (long k = 1; k <= n; k++) { const SendRec &r = ring_[(ring_n_ - k) % kSendRing]; if (r.sid == sid) return &r; }
    return nullptr;
  }
  void summary() {
    if (summary_done_) return;
    summary_done_ = true;
    size_t nl = 0, na = 0, ne = 0;
    for (const Slot &s : slots_) (s.d.kind == VarKind::L ? nl : s.d.kind == VarKind::E ? ne : na)++;
    host_logf("SC", "summary: %zu vars (%zu L, %zu A, %zu E) in %zu definitions, %ld rejected, %zu key events (%zu unknown), %zu watched keys, %zu string vars, %zu input events",
              slots_.size(), nl, na, ne, chunks_.size(), n_bad_, tx_ids_.size(), bad_tx_.size(), watched_applied_.size(), strs_.size(), inputs_.size());
  }

  DWORD tx_id(const std::string &name) {
    auto it = tx_ids_.find(name);
    if (it != tx_ids_.end()) return it->second;
    DWORD id = tx_next_++;
    SimConnect_MapClientEventToSimEvent(h_, id, name.c_str());
    rec(S_MAP_TX, (int)id, "map key event %s (client event %lu)", name.c_str(), (unsigned long)id);
    if (!key_name_known(name.c_str())) {
      tx_map_t_[id] = now_s();
      host_logf("SC", "key event %s is not in the SDK event list - first transmit waits 1 s for SimConnect's verdict", name.c_str());
    }
    tx_ids_.emplace(name, id);
    return id;
  }
  void apply_watch() {
    if (!h_ || watched_ == watched_applied_) return;
    if (group_created_) { SimConnect_ClearNotificationGroup(h_, GRP_KEYS); rec(S_OTHER, 0, "ClearNotificationGroup %u (keys)", GRP_KEYS); }
    const char *nm = getenv("T154_KEYS_NOMASK");
    // 05/12: MSFS 2020 transmits go out at HIGHEST (see flush), above this group: a masking group would eat our own
    // output -> 2020 only observes (the echo filter drops our own values); env T154_KEYS_NOMASK=0/1 overrides
    BOOL mask = nm ? !(nm[0] == '1') : strcmp(sim_label(), "MSFS 2020") != 0;
    for (size_t i = 0; i < watched_.size(); i++) {
      DWORD id = EV_WATCH0 + (DWORD)i;
      SimConnect_MapClientEventToSimEvent(h_, id, watched_[i].c_str());
      rec(S_OTHER, 0, "map watched key %s (client event %lu)", watched_[i].c_str(), (unsigned long)id);
      SimConnect_AddClientEventToNotificationGroup(h_, GRP_KEYS, id, mask);
      rec(S_OTHER, 0, "add watched key %s to group %u", watched_[i].c_str(), GRP_KEYS);
      group_created_ = true;
    }
    if (!watched_.empty()) { SimConnect_SetNotificationGroupPriority(h_, GRP_KEYS, SIMCONNECT_GROUP_PRIORITY_HIGHEST_MASKABLE); rec(S_OTHER, 0, "SetNotificationGroupPriority %u", GRP_KEYS); }
    watched_applied_ = watched_;
  }
  void rebuild() {
    if (!h_) return;
    for (size_t c = 0; c < chunks_.size(); c++) {
      Chunk &ch = chunks_[c];
      if (!ch.dirty) continue;
      ch.dirty = false;
      DWORD def = DEF_VAR0 + (DWORD)c;
      if (ch.created) { SimConnect_ClearDataDefinition(h_, def); rec(S_OTHER, 0, "def %lu clear (vars chunk %zu)", (unsigned long)def, c); }
      ch.created = true;
      for (int s : ch.slots) {
        Slot &sl = slots_[s];
        if (sl.bad) continue;
        SimConnect_AddToDataDefinition(h_, def, sl.scname.c_str(), sl.unit.c_str(), SIMCONNECT_DATATYPE_FLOAT64, 0, (DWORD)s);
        DWORD sid = 0;
        if (SUCCEEDED(SimConnect_GetLastSentPacketID(h_, &sid))) sendid_slot_[sid] = s;
        rec(S_DATUM, s, "def %lu add %s (%s)", (unsigned long)def, sl.scname.c_str(), sl.unit.c_str());
        n_datums_++;
      }
      SimConnect_RequestDataOnSimObject(h_, REQ_VAR0 + (DWORD)c, def, SIMCONNECT_OBJECT_ID_USER, SIMCONNECT_PERIOD_SIM_FRAME,
                                        SIMCONNECT_DATA_REQUEST_FLAG_CHANGED | SIMCONNECT_DATA_REQUEST_FLAG_TAGGED);
      rec(S_OTHER, 0, "def %lu request every frame (vars chunk %zu, %zu vars)", (unsigned long)def, c, ch.slots.size());
    }
    if (sendid_slot_.size() > 20000) sendid_slot_.clear();   // exceptions arrive within frames; keep the map bounded
  }
  void str_define(int i) {
    DWORD def = DEF_STR0 + (DWORD)i;
    if (strs_[i].created) { SimConnect_ClearDataDefinition(h_, def); rec(S_OTHER, 0, "def %lu clear (string %s)", (unsigned long)def, strs_[i].name.c_str()); }
    strs_[i].created = true;
    SimConnect_AddToDataDefinition(h_, def, strs_[i].name.c_str(), nullptr, SIMCONNECT_DATATYPE_STRING256);
    rec(S_OTHER, 0, "def %lu add string %s", (unsigned long)def, strs_[i].name.c_str());
    SimConnect_RequestDataOnSimObject(h_, REQ_STR0 + (DWORD)i, def, SIMCONNECT_OBJECT_ID_USER, SIMCONNECT_PERIOD_SECOND,
                                      SIMCONNECT_DATA_REQUEST_FLAG_CHANGED);
    rec(S_OTHER, 0, "def %lu request 1 Hz (string %s)", (unsigned long)def, strs_[i].name.c_str());
  }
  void send_input(const std::string &name, double v) {
    if (!inputs_ready_) { if (pending_inputs_.size() < 256) pending_inputs_.push_back({name, v}); return; }
    auto it = inputs_.find(lower(name));
    if (it == inputs_.end()) { host_logf("SC", "input event %s unknown for this aircraft (dropped)", name.c_str()); return; }
    SimConnect_SetInputEvent(h_, it->second, sizeof(double), &v);
    rec(S_OTHER, 0, "SetInputEvent %s = %g", name.c_str(), v);
  }

  // a value from the sim for slot id (write confirmation, see Slot)
  void take(DWORD id, double x) {
    Slot &sl = slots_[id];
    Confirm::Take k = sl.c.take(x);
    if (k == Confirm::STALE) n_stale_++;
    else if (k == Confirm::GENUINE && sl.d.kind == VarKind::L) { lv_changed_++; lv_count_[sl.d.name]++; }
  }
  void pend_timeouts(double t) {
    size_t w = 0;
    for (size_t i = 0; i < pend_list_.size(); i++) {
      int s = pend_list_[i];
      if (s >= (int)slots_.size()) continue;
      Confirm &c = slots_[s].c;
      if (!c.pend) continue;
      if (c.timeout(t)) { n_lost_++; continue; }
      if (!c.pend) continue;
      pend_list_[w++] = s;
    }
    pend_list_.resize(w);
  }
  void handle(SIMCONNECT_RECV *p, DWORD cb) {
    switch (p->dwID) {
      case SIMCONNECT_RECV_ID_QUIT: quit_ = true; host_log("SC", "sim quit (SimConnect QUIT)"); close_why("sim quit"); return;
      case SIMCONNECT_RECV_ID_OPEN: {   // 04/12: which sim (EFB labels; the same exe serves MSFS 2020 and 2024)
        auto *o = (SIMCONNECT_RECV_OPEN *)p;
        const DWORD mj = o->dwApplicationVersionMajor;
        set_sim_label(mj >= 12 ? "MSFS 2024" : mj == 11 ? "MSFS 2020" : "MSFS");
        if (mj == 11) watched_applied_.clear();   // key group masking depends on the sim (apply_watch)
        host_log("SC", (std::string("connected to ") + o->szApplicationName + " " + std::to_string(mj) + "." +
                        std::to_string(o->dwApplicationVersionMinor) + " (" + sim_label() + ")").c_str());
        return;
      }
      case SIMCONNECT_RECV_ID_EXCEPTION: {
        auto *e = (SIMCONNECT_RECV_EXCEPTION *)p;
        auto it = sendid_slot_.find(e->dwSendID);
        if (it != sendid_slot_.end() && it->second < (int)slots_.size()) {
          Slot &s = slots_[it->second];
          if (!s.bad) host_logf("SC", "SimConnect exception %lu (send %lu): var %s (%s) rejected - error, reads 0", (unsigned long)e->dwException, (unsigned long)e->dwSendID, s.scname.c_str(), s.unit.c_str());
          s.bad = true;
          n_bad_++;
        } else {
          const SendRec *r = find_send(e->dwSendID);
          if (r && r->kind == S_MAP_TX) {   // unknown K: event: never transmit it again
            auto t = tx_ids_.begin();
            for (; t != tx_ids_.end() && t->second != (DWORD)r->idx; ++t) {}
            std::string nm = t != tx_ids_.end() ? t->first : "?";
            bad_tx_[(DWORD)r->idx] = nm;
            host_logf("SC", "SimConnect exception %lu (send %lu): key event %s unknown to MSFS 2024 - error, dropped from now on",
                      (unsigned long)e->dwException, (unsigned long)e->dwSendID, nm.c_str());
          } else if (r && r->kind == S_ENUM) {
            if (enum_tries_ < 3) enum_at_ = now_s() + 5;
            host_logf("SC", "SimConnect exception %lu (send %lu): %s failed%s", (unsigned long)e->dwException, (unsigned long)e->dwSendID, r->what,
                      enum_tries_ < 3 ? " - retry in 5 s" : " - giving up until the next AircraftLoaded (B: input events unavailable)");
          } else if (n_exc_++ < 200) {
            host_logf("SC", "SimConnect exception %lu (send %lu, param %ld): %s - error", (unsigned long)e->dwException, (unsigned long)e->dwSendID,
                      e->dwIndex == SIMCONNECT_RECV_EXCEPTION::UNKNOWN_INDEX ? -1L : (long)e->dwIndex,
                      r ? r->what : "call older than the send record (8192 calls)");
          }
        }
        return;
      }
      case SIMCONNECT_RECV_ID_EVENT_FRAME: {
        auto *e = (SIMCONNECT_RECV_EVENT_FRAME *)p;
        if (e->uEventID == EV_FRAME) frame_ = true;
        return;
      }
      case SIMCONNECT_RECV_ID_EVENT_FILENAME: {
        auto *e = (SIMCONNECT_RECV_EVENT_FILENAME *)p;
        if (e->uEventID == EV_AIRCRAFT) aircraft(e->szFileName);
        return;
      }
      case SIMCONNECT_RECV_ID_EVENT: {
        auto *e = (SIMCONNECT_RECV_EVENT *)p;
        if (e->uEventID == EV_SIMSTART) { if (!st_.sim_running) host_log("SC", "sim start"); st_.sim_running = true; }
        else if (e->uEventID == EV_SIMSTOP) { if (st_.sim_running) host_log("SC", "sim stop"); st_.sim_running = false; }
        else if (e->uEventID == EV_PAUSE) { bool p = e->dwData != 0; if (p != st_.paused) host_logf("SC", "sim %s (pause flags %lu)", p ? "paused" : "resumed", (unsigned long)e->dwData); st_.paused = p; }
        else if (e->uEventID >= EV_WATCH0 && e->uEventID < EV_WATCH0 + watched_.size()) note(KeyNote{e->uEventID, {(int32_t)e->dwData, 0, 0, 0, 0}});
        return;
      }
      case SIMCONNECT_RECV_ID_EVENT_EX1: {
        auto *e = (SIMCONNECT_RECV_EVENT_EX1 *)p;
        if (e->uEventID >= EV_WATCH0 && e->uEventID < EV_WATCH0 + watched_.size())
          note(KeyNote{e->uEventID, {(int32_t)e->dwData0, (int32_t)e->dwData1, (int32_t)e->dwData2, (int32_t)e->dwData3, (int32_t)e->dwData4}});
        return;
      }
      case SIMCONNECT_RECV_ID_SYSTEM_STATE: {
        auto *s = (SIMCONNECT_RECV_SYSTEM_STATE *)p;
        if (s->dwRequestID == REQ_AIRCRAFT) aircraft(s->szString);
        else if (s->dwRequestID == REQ_SIM || s->dwRequestID == REQ_HEART) {
          bool r = s->dwInteger != 0;
          if (r != st_.sim_running) host_logf("SC", "sim state: %s", r ? "running" : "stopped");
          st_.sim_running = r;
        }
        return;
      }
      case SIMCONNECT_RECV_ID_SIMOBJECT_DATA: {
        auto *d = (SIMCONNECT_RECV_SIMOBJECT_DATA *)p;
        const char *base = (const char *)&d->dwData;
        const char *end = (const char *)p + cb;
        if (d->dwRequestID == REQ_TIME) {
          if (base + sizeof(double) <= end) memcpy(&sim_time_, base, sizeof(double));
        } else if (d->dwRequestID == REQ_EYE) {
          if (base + 3 * sizeof(double) <= end) { memcpy(eye_, base, sizeof eye_); eye_ok_ = std::isfinite(eye_[0]) && std::isfinite(eye_[1]) && std::isfinite(eye_[2]); }
        } else if (d->dwRequestID == REQ_EYEOFF || d->dwRequestID == REQ_EYEANG) {
          double *dst = d->dwRequestID == REQ_EYEOFF ? eoff_ : eang_;
          bool &ok = d->dwRequestID == REQ_EYEOFF ? eoff_ok_ : eang_ok_;
          if (base + 3 * sizeof(double) <= end) { memcpy(dst, base, 3 * sizeof(double)); ok = std::isfinite(dst[0]) && std::isfinite(dst[1]) && std::isfinite(dst[2]); }
        } else if (d->dwRequestID >= REQ_VAR0) {
          // tagged: dwDefineCount x {DWORD datum, FLOAT64}
          for (DWORD k = 0; k < d->dwDefineCount && base + sizeof(TagPair) <= end; k++, base += sizeof(TagPair)) {
            TagPair tp;
            memcpy(&tp, base, sizeof tp);
            if (tp.id >= slots_.size()) continue;
            take(tp.id, tp.v);
          }
        } else if (d->dwRequestID >= REQ_STR0 && d->dwRequestID < REQ_STR0 + strs_.size()) {
          StrVar &s = strs_[d->dwRequestID - REQ_STR0];
          size_t n = std::min<size_t>(256, (size_t)(end - base));
          s.val.assign(base, strnlen(base, n));
          s.have = true;
        }
        return;
      }
      case SIMCONNECT_RECV_ID_SIMOBJECT_DATA_BYTYPE: {
        auto *d = (SIMCONNECT_RECV_SIMOBJECT_DATA_BYTYPE *)p;
        if (d->dwRequestID != REQ_TRAFFIC) return;
        if (d->dwentrynumber <= 1) traffic_acc_.clear();
        const char *base = (const char *)&d->dwData;
        if (d->dwoutof > 0 && base + sizeof(TrafficRec) <= (const char *)p + cb) {
          TrafficRec r;
          memcpy(&r, base, sizeof r);
          if (r.is_user < 0.5 && traffic_acc_.size() < 200) traffic_acc_.push_back(Traffic{r.lat, r.lon, r.alt_m, r.vs_fpm});
        }
        if (d->dwentrynumber >= d->dwoutof) traffic_.swap(traffic_acc_), traffic_acc_.clear();
        return;
      }
      case SIMCONNECT_RECV_ID_ENUMERATE_INPUT_EVENTS: {
        auto *e = (SIMCONNECT_RECV_ENUMERATE_INPUT_EVENTS *)p;
        if (e->dwRequestID != REQ_INPUTS) return;
        if (e->dwEntryNumber == 0) inputs_.clear();
        for (DWORD k = 0; k < e->dwArraySize; k++) inputs_[lower(e->rgData[k].Name)] = e->rgData[k].Hash;
        if (e->dwEntryNumber + 1 >= e->dwOutOf) {
          inputs_ready_ = true;
          host_logf("SC", "input events: %zu for this aircraft", inputs_.size());
          std::vector<std::pair<std::string, double>> q;
          q.swap(pending_inputs_);
          for (auto &x : q) send_input(x.first, x.second);
        }
        return;
      }
      default: return;
    }
  }
  void aircraft(const char *path) {
    std::string p = path ? path : "";
    if (p == st_.aircraft_path) return;
    st_.aircraft_path = p;
    host_logf("SC", "AircraftLoaded: %s", p.empty() ? "(none)" : p.c_str());
    inputs_ready_ = false;   // input events belong to the loaded aircraft: enumerate again once the flight runs
    enum_tries_ = 0; enum_at_ = now_s() + 2;
  }
  // test harness only (05/12): env T154_TEST_KEYS_PORT = a localhost UDP port; each datagram "EVENT value" is taken as a
  // watched hardware key note (same path as pedals / yoke / throttle). Unset = nothing is opened.
  void test_keys() {
    static SOCKET sk = INVALID_SOCKET; static bool init = false;
    if (!init) {
      init = true;
      const char *e = getenv("T154_TEST_KEYS_PORT");
      if (!e || atoi(e) <= 0) return;
      WSADATA w; WSAStartup(MAKEWORD(2, 2), &w);
      sk = socket(AF_INET, SOCK_DGRAM, 0);
      sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons((u_short)atoi(e)); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
      if (sk == INVALID_SOCKET || bind(sk, (sockaddr *)&a, sizeof a) != 0) { if (sk != INVALID_SOCKET) closesocket(sk); sk = INVALID_SOCKET; return; }
      u_long nb = 1; ioctlsocket(sk, FIONBIO, &nb);
      host_logf("SC", "test keys: udp %s", e);
    }
    if (sk == INVALID_SOCKET) return;
    char b[256]; int n;
    while ((n = recv(sk, b, sizeof b - 1, 0)) > 0) {
      b[n] = 0; char ev[128]; long v = 0;
      if (sscanf(b, "%127s %ld", ev, &v) >= 1) { uint32_t id = key_id(ev); if (id && notes_.size() < 512) notes_.push_back(KeyNote{id, {(int32_t)v, 0, 0, 0, 0}}); }
    }
  }
  void note(const KeyNote &n) {
    for (size_t i = 0; i < echo_.size(); i++)   // our own transmit coming back: drop once
      if (echo_[i].event_id == n.event_id && echo_[i].data[0] == n.data[0]) { echo_.erase(echo_.begin() + i); return; }
    if (notes_.size() < 512) notes_.push_back(n);
  }
};

}  // namespace

SimLink *make_sc_link() { return new ScLink(); }
void link_wait(SimLink *l, int max_ms) {
  ScLink *s = dynamic_cast<ScLink *>(l);
  if (s) s->wait(max_ms); else Sleep((DWORD)(max_ms < 0 ? 0 : max_ms));
}

}  // namespace bridge
}  // namespace t154
