// BR-TEST - SimLink mock (bridge/simlink.h): Tu154M_Systems.exe fully offline. The "sim" is the desk twin's world store
// (test/desk/store.cpp: L:vars, A:/E: vars, scenario steps), so the exe on this mock and `t154n clicks` (desk twin) see
// the same inputs and their outputs can be compared (test/bridge/compare.js, run_bridge_gate.cmd).
//
// make_mock_link(scenario):
//   nullptr / ""             desk defaults (cold & dark, on ground, camera in the cockpit), runs until closed
//   "<file>.txt"             desk scenario steps ("<t>; <NAME[:idx]>[|unit]; <value>") on top of the defaults
//   "<file>.lua"             a desk scenario (same as scen=<file>.lua)
//   "k=v;k=v..."             options (env T154_MOCK_<K> as fallback, upper case key):
//     seq=<clicks_seq.tsv>    cockpit writes per core frame (t154n clicks output), applied before that core frame
//     twin=<clicks_lvars_end.tsv>  run its "#frames" core frames, then quit
//     frames=<n>              core frames to run (0 = until closed), overrides twin
//     out=<dir>               where bridge_lvars_end.tsv / bridge_events.tsv / bridge_mock.txt go at quit
//     dt=<s>                  sim frame time (default 1/30, the desk twin's)
//     steps=<file>.txt        scenario steps (same as the plain form)
//     live=1                  value() reads the store live instead of the frame-start snapshot
//     scen=<file>.lua         a desk scenario (native/test/scen/*.lua) in the Lua world host/tests/mock_msfs.lua, run as
//                             a coroutine: SC.frame(n) yields for n frames; quits when the scenario ends. Needs
//                             mock_scen.cpp (+ desk world/twin/Lua) linked; options results=, marks=, shots=, world=
//     pace=1                  real time: pump() waits until wall time reaches sim time (view bandwidth per real second)
//     stats=<file.tsv>        per core frame: wall ms from pump() to flush() = the exe's work for that frame (module
//                             update, draws, view) -> perf.js
//     crash=<core frame>      crash test: access violation in flush() of that core frame (host crash handler check)
// In Tu154M_Systems_mock.exe (T154_BRIDGE) messages go to host_log("mock", ...), else to stderr.
//
// Frame model = the desk twin (twin.cpp) and the node wasm gate (gate/run_wasm.js): pump() starts a frame (seq writes of
// the current core frame, scenario steps for t, value snapshot), the host runs core_frame, flush() ends it (queued
// sets / events applied to the store and recorded), then the boot check (L:T154N_STATE == 2) and the core frame count.
// Sim semantics like SimConnect: sets and events are queued and reach the sim in flush(); reads during a frame return
// the values of its start (sc_api must keep its own write-through cache, like the real link needs).
#include "../../bridge/simlink.h"
#include "../desk/mock.h"
#include "mock_scen.h"
#include <chrono>
#include <cmath>
#include <cstdint>
#include <thread>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

namespace t154 {
namespace bridge {

MockScen *(*g_mock_scen_factory)(const std::map<std::string, std::string> &, const long *, const double *, std::string &) = nullptr;

namespace {

std::string fmt17(double v) { char b[40]; snprintf(b, sizeof b, "%.17g", v); return b; }

struct SeqW { char kind; std::string name; double v; };

class MockLink : public SimLink {
 public:
  explicit MockLink(const char *scenario) {
    std::map<std::string, std::string> o;
    std::string sc = scenario ? scenario : "";
    if (sc.find('=') != std::string::npos) {
      std::stringstream ss(sc);
      std::string kv;
      while (std::getline(ss, kv, ';')) { size_t e = kv.find('='); if (e != std::string::npos) o[desk::trim(kv.substr(0, e))] = desk::trim(kv.substr(e + 1)); }
    } else if (sc.size() > 4 && desk::upper(sc.substr(sc.size() - 4)) == ".LUA") o["scen"] = sc;
    else if (!sc.empty()) o["steps"] = sc;
    auto opt = [&](const char *k) -> std::string {
      auto it = o.find(k);
      if (it != o.end()) return it->second;
      std::string e = "T154_MOCK_" + desk::upper(k);
      const char *v = getenv(e.c_str());
      return v ? v : "";
    };
    desk::av_defaults();
    std::string err;
    if (!opt("steps").empty() && !desk::scen_load(opt("steps"), err)) note("steps: " + err);
    if (!opt("seq").empty()) load_seq(opt("seq"));
    if (!opt("twin").empty()) {
      std::ifstream f(opt("twin"));
      std::string l;
      while (std::getline(f, l)) if (l.rfind("#frames\t", 0) == 0) { frames_ = atol(l.c_str() + 8); break; }
      if (!f.is_open()) note("twin: cannot open " + opt("twin"));
    }
    if (!opt("frames").empty()) frames_ = atol(opt("frames").c_str());
    if (!opt("dt").empty()) dt_ = atof(opt("dt").c_str());
    out_ = opt("out");
    if (!opt("scen").empty()) {
      std::map<std::string, std::string> so;
      for (const char *k : {"scen", "results", "marks", "shots", "world", "trace"}) so[k] = opt(k);
      std::string e2;
      if (!g_mock_scen_factory) note("scen: mock_scen.cpp is not linked into this exe");
      else if (!(scen_ = g_mock_scen_factory(so, &core_, &t_, e2))) note("scen: " + e2);
      if (!scen_) quit_ = true;
    }
    live_ = opt("live") == "1";
    pace_ = opt("pace") == "1";
    if (!opt("crash").empty()) crash_at_ = atol(opt("crash").c_str());
    if (!opt("stats").empty()) {
      stats_ = fopen(opt("stats").c_str(), "wb");
      if (stats_) fprintf(stats_, "frame\tframe_ms\n"); else note("stats: cannot write " + opt("stats"));
    }
    note("mock link: " + (sc.empty() ? std::string("desk defaults") : sc) + (frames_ ? ", " + std::to_string(frames_) + " core frames" : "") +
         (pace_ ? ", real time" : "") + (crash_at_ >= 0 ? ", CRASH TEST at core frame " + std::to_string(crash_at_) : ""));
    st_.sim_running = true;
    st_.paused = false;
    st_.aircraft_path = "SimObjects\\Airplanes\\tu154m_2024\\aircraft.cfg";
  }
  ~MockLink() override { dump(); delete scen_; if (stats_) fclose(stats_); }

  bool open(const char *) override { open_ = true; return true; }
  void close() override { dump(); open_ = false; }
  bool connected() const override { return open_; }
  bool quit_requested() const override { return quit_; }

  bool pump(double *sim_time_s) override {
    if (!open_ || quit_) return false;
    if (in_frame_) {   // pump without flush (host skipped the frame): close it the same way
      flush();
    }
    notes_.clear();
    if (booted_) {
      auto it = seq_.find(core_);
      if (it != seq_.end())
        for (auto &w : it->second) {
          if (w.kind == 'L') desk::lv_cockpit_set(w.name, w.v);
          else if (w.kind == 'A') desk::av_put(desk::upper(w.name), w.v);   // RC-21: A:vars (camera pose for the avatar test)
          else if (w.kind == 'K') {
            uint32_t id = key_id(w.name.c_str());
            if (id) { KeyNote n{id, {(int32_t)w.v, 0, 0, 0, 0}}; notes_.push_back(n); }
            else unwatched_k_++;   // the sim handles a cockpit key event itself; nothing for the exe
          }
        }
    }
    if (scen_ && booted_) {
      int r = scen_->before_frame(dt_);
      if (r <= 0) { if (r < 0) note("scenario error"); quit_ = true; in_frame_ = false; scen_->finish(core_); dump(); return false; }
    }
    desk::scen_apply(t_);
    if (!live_) for (size_t i = 0; i < subs_.size(); i++) snap_[i] = read(subs_[i]);
    if (pace_) {
      if (!wall0_set_) { wall0_ = std::chrono::steady_clock::now(); wall0_set_ = true; }
      std::this_thread::sleep_until(wall0_ + std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<double>(t_)));
    }
    in_frame_ = true;
    fstart_ = std::chrono::steady_clock::now();
    if (sim_time_s) *sim_time_s = t_;
    return true;
  }
  const SysState &state() const override { return st_; }

  int subscribe(const VarDef &d) override {
    std::string key = std::to_string((int)d.kind) + "|" + desk::upper(d.name) + "|" + desk::upper(d.unit) + "|" + std::to_string(d.index);
    auto it = subIdx_.find(key);
    if (it != subIdx_.end()) return it->second;
    if (d.name.empty()) return -1;
    VarDef c = d;
    if (c.kind != VarKind::L) { c.name = desk::upper(desk::trim(c.name)); desk::avar_id_of(c.kind == VarKind::E ? ("E:" + c.name).c_str() : c.name.c_str()); }
    else desk::lv_get_or_create(c.name);
    subs_.push_back(c);
    snap_.push_back(read(c));
    int s = (int)subs_.size() - 1;
    subIdx_.emplace(key, s);
    return s;
  }
  double value(int slot) const override {
    if (slot < 0 || slot >= (int)subs_.size()) return 0;
    return live_ ? read(subs_[slot]) : snap_[slot];
  }
  void set(const VarDef &d, double v) override { q_.push_back({d, v}); }
  void key_event(const char *name, const int32_t p[5]) override { ev_.push_back({'K', kname(name), p ? (double)p[0] : 0, p ? (double)p[1] : 0}); }
  void input_event(const char *name, double v) override { ev_.push_back({'B', name ? name : "", v, 0}); }
  void watch_keys(const std::vector<std::string> &names) override {
    for (auto &n : names) { std::string k = kname(n.c_str()); if (!keyIds_.count(k)) keyIds_[k] = (uint32_t)keyIds_.size() + 1; }
  }
  uint32_t key_id(const char *name) override { auto it = keyIds_.find(kname(name)); return it == keyIds_.end() ? 0 : it->second; }
  const std::vector<KeyNote> &notes() const override { return notes_; }
  // RC-21 avatar test: the camera offset (ft) / look angle (rad) from the A:vars MOCK EYE OFF X..Z / MOCK EYE ANG X..Z (seq kind A)
  bool eye_offset(double xyz[3]) override { static const char *n[3] = {"MOCK EYE OFF X", "MOCK EYE OFF Y", "MOCK EYE OFF Z"}; for (int i = 0; i < 3; i++) xyz[i] = desk::av_value(n[i], 0, ""); return true; }
  bool eye_angle(double xyz[3]) override { static const char *n[3] = {"MOCK EYE ANG X", "MOCK EYE ANG Y", "MOCK EYE ANG Z"}; for (int i = 0; i < 3; i++) xyz[i] = desk::av_value(n[i], 0, ""); return true; }
  const std::vector<Traffic> &traffic(double) override { return traffic_; }

  void flush() override {
    for (auto &s : q_) {
      if (s.d.kind == VarKind::L) { desk::lv_mod_set(desk::lv_get_or_create(s.d.name), s.v); continue; }
      std::string n = desk::upper(desk::trim(s.d.name));
      std::string k = s.d.index ? n + ":" + std::to_string(s.d.index) : n;
      if (desk::g_world) desk::g_world->setA(n, s.d.unit, s.d.index, s.v); else desk::av_put(k, s.v);
      desk::events().push_back({desk::g_frame, 'A', k, s.v});
    }
    q_.clear();
    for (auto &e : ev_) {
      desk::events().push_back({desk::g_frame, e.kind, e.name, e.v});
      if (e.kind == 'K' && desk::g_world) desk::g_world->key(e.name, e.v, e.v2);
    }
    ev_.clear();
    if (!in_frame_) return;   // flush outside a frame: data only
    in_frame_ = false;
    if (stats_ && booted_) fprintf(stats_, "%ld\t%.4f\n", core_, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - fstart_).count());
    if (booted_ && core_ == crash_at_) {
#ifdef T154_BRIDGE
      host_crumb("mock: crash test (access violation on purpose)");
#endif
      note("crash test: access violation now (core frame " + std::to_string(core_) + ")");
      *(volatile int *)(uintptr_t)8 = 1;
    }
    desk::g_frame++;
    t_ += dt_;
    if (booted_) core_++;
    else if (desk::lv_get("T154N_STATE") == 2) {
      booted_ = true; bootFrame_ = desk::g_frame;
      std::string e2;
      if (scen_ && !scen_->booted(e2)) { note("scen: " + e2); quit_ = true; scen_->finish(core_); dump(); }
    }
    if (booted_ && frames_ > 0 && core_ >= frames_) { quit_ = true; dump(); }
  }

 private:
  struct Q { VarDef d; double v; };
  struct E { char kind; std::string name; double v, v2; };
  static std::string kname(const char *n) {
    std::string s = desk::upper(desk::trim(n ? n : ""));
    if (s.rfind("K:", 0) == 0) s = s.substr(2);
    return s;
  }
  double read(const VarDef &d) const {
    if (d.kind == VarKind::L) return desk::lv_get(d.name);
    if (d.kind == VarKind::E) return desk::av_value("E:" + d.name, 0, d.unit);
    return desk::av_value(d.name, d.index, d.unit);
  }
  void load_seq(const std::string &p) {
    std::ifstream f(p);
    if (!f) { note("seq: cannot open " + p); return; }
    std::string l;
    while (std::getline(f, l)) {
      if (l.empty() || l[0] == '#') continue;
      std::stringstream ss(l);
      std::string fr, k, n, v;
      if (!std::getline(ss, fr, '\t') || !std::getline(ss, k, '\t') || !std::getline(ss, n, '\t') || !std::getline(ss, v, '\t')) continue;
      seq_[atol(fr.c_str())].push_back({k.empty() ? 'L' : k[0], n, atof(v.c_str())});
      nseq_++;
    }
  }
  void note(const std::string &s) {
    msgs_.push_back(s);
#ifdef T154_BRIDGE
    host_log("mock", s.c_str());
#else
    fprintf(stderr, "mock_link: %s\n", s.c_str());
#endif
  }
  void dump() {
    if (dumped_ || out_.empty()) return;
    dumped_ = true;
    if (FILE *f = fopen((out_ + "/bridge_lvars_end.tsv").c_str(), "wb")) {
      fprintf(f, "#frames\t%ld\n", core_);
      for (int i = 0; i < desk::lv_count(); i++) fprintf(f, "%s\t%s\n", desk::lv_name(i).c_str(), fmt17(desk::lv_val(i)).c_str());
      fclose(f);
    }
    desk::events_dump(out_ + "/bridge_events.tsv", booted_ ? bootFrame_ : desk::g_frame);
    if (FILE *f = fopen((out_ + "/bridge_mock.txt").c_str(), "wb")) {
      fprintf(f, "frames %ld (core %ld, boot at %ld), subscriptions %zu, seq writes %ld, unwatched cockpit K %ld, watched keys %zu\n",
              desk::g_frame, core_, booted_ ? bootFrame_ : -1L, subs_.size(), nseq_, unwatched_k_, keyIds_.size());
      for (auto &m : msgs_) fprintf(f, "%s\n", m.c_str());
      fclose(f);
    }
  }

  MockScen *scen_ = nullptr;
  FILE *stats_ = nullptr;
  bool pace_ = false, wall0_set_ = false;
  long crash_at_ = -1;
  std::chrono::steady_clock::time_point wall0_, fstart_;
  SysState st_;
  bool open_ = false, quit_ = false, in_frame_ = false, booted_ = false, live_ = false, dumped_ = false;
  double t_ = 0, dt_ = 1.0 / 30.0;
  long core_ = 0, frames_ = 0, bootFrame_ = 0, nseq_ = 0, unwatched_k_ = 0;
  std::string out_;
  std::vector<VarDef> subs_;
  std::vector<double> snap_;
  std::unordered_map<std::string, int> subIdx_;
  std::vector<Q> q_;
  std::vector<E> ev_;
  std::map<long, std::vector<SeqW>> seq_;
  std::unordered_map<std::string, uint32_t> keyIds_;
  std::vector<KeyNote> notes_;
  std::vector<Traffic> traffic_;
  std::vector<std::string> msgs_;
};

}  // namespace

SimLink *make_mock_link(const char *scenario) { return new MockLink(scenario); }

}  // namespace bridge
}  // namespace t154
