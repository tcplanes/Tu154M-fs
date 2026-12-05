// Tu-154M native, stream SND (misc): port of xp154 Custom Module/save_state.lua (component 4 of modules/main.lua).
// xp154 keeps the cockpit state (switch / knob positions, radios, fuel, failures, wear) in liveries/<livery>/saved_state.ini:
// read once 2 s after load, written every 30 s while the wheel chocks are in (anim/gear_blocks) or on save_state = 1.
// Same key=value file format and the same 390 keys (table generated from the Lua: gen_save.js -> save_state.gen.cpp),
// same quirks: values are read with Lua "(%w+)=(%-?%d+)", i.e. only the integer part (that is why xp154 writes some
// values x10 / x1000); keys missing from the file keep their value (xp154 pre-fills var_table with the current values).
// Special cases ported by hand: rusLang sets both language datarefs; unsKnob is re-applied for 3 s; cold start (N2 < 10 %)
// loads the default 10 815 kg payload into m_stations.
// MSFS: one file in the module work folder (\work\saved_state.ini) for all liveries: package files are read-only and
// the work folder is flat. File I/O only at the 2 s read and the 30 s writes (written only when the text changed).
#include "../../core/t154.h"
#include "save_state.h"
#include "work_file.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cctype>
#include <cmath>
#include <string>
#include <vector>

namespace t154 {
namespace misc {
namespace {
struct Ref { bool sim; int id; std::string base; int idx; SimH h; };
static std::vector<Ref> wref, rref0, rref1;
static int id_hide_rus, id_hide_eng;
static Ref uns_knob;
static double uns_knob_saved = -1, uns_knob_hold = 0, start_counter = 0, save_counter = 0;
static bool file_read = false;

static Ref mk(const char *path) {
  Ref r{false, -1, std::string(), -1, 0};
  if (!path) return r;
  std::string p = path;
  bool sim = p.compare(0, 4, "sim/") == 0 && p.compare(0, 11, "sim/custom/") != 0;
  if (!sim) { r.id = dyn(path, 'f'); return r; }
  r.sim = true;
  size_t b = p.find('[');
  if (b != std::string::npos) { r.idx = std::atoi(p.c_str() + b + 1); p = p.substr(0, b); }
  r.base = p;
  r.h = sim_h(r.base.c_str(), r.idx);   // CORE SND-3: handle, no lookup in update()
  return r;
}
static double rget(const Ref &r) { return r.sim ? sim(r.h) : (r.id >= 0 ? get((D)r.id) : 0); }
static void rset(const Ref &r, double v) {
  if (r.sim) sim_set(r.h, v);
  else if (r.id >= 0) set((D)r.id, v);
}

// Work file: work_file.h (wasm \work\, exe / desk T154_WORK_DIR, desk tests only with T154_SAVE_STATE=1).
static FILE *open_work(const char *mode) { return open_work_file("saved_state.ini", mode); }

// The text is built in a static buffer and written only when it differs from the last write: the Lua build saw MSFS
// hang right after work-folder writes (host vfs.lua), so the file is touched as rarely as possible (xp154: every 30 s).
static char wbuf[32768], wlast[32768];
static void write_file() {
  int n = 0;
  for (int i = 0; i < kSaveRowN && n < (int)sizeof wbuf - 64; i++) {
    const SaveRow &r = kSaveRows[i];
    if (!r.wpath) continue;
    double v = rget(wref[i]) * r.wmul;
    if (r.wkind == 1) v = std::floor(v);
    else if (r.wkind == 2) v = std::floor(v + 0.5);
    n += snprintf(wbuf + n, sizeof wbuf - n, "%s=%.14g\n", r.key, v);   // Lua tostring(number)
  }
  n += snprintf(wbuf + n, sizeof wbuf - n, "failDef0=1\n");   // enableFailures in this file was written with the OFF default
  if (std::strcmp(wbuf, wlast) == 0 || !work_enabled()) return;
  FILE *f = open_work("w");
  if (!f) { log("save_state: write state fail"); return; }
  fwrite(wbuf, 1, n, f);
  fclose(f);
  std::memcpy(wlast, wbuf, n + 1);
}

// Lua string.gmatch(text, "(%w+)=(%-?%d+)")
static void read_file() {
  FILE *f = open_work("r");
  if (!f) { if (work_enabled()) log("save_state: error reading state file"); return; }
  std::string s;
  char buf[4096];
  size_t n;
  while ((n = fread(buf, 1, sizeof buf, f)) > 0) s.append(buf, n);
  fclose(f);
  std::vector<std::pair<std::string, double>> kv;
  size_t p = 0, L = s.size();
  while (p < L) {
    size_t q = p;
    while (q < L && std::isalnum((unsigned char)s[q])) q++;
    if (q > p && q < L && s[q] == '=') {
      size_t d = q + 1, e;
      bool neg = d < L && s[d] == '-';
      e = neg ? d + 1 : d;
      size_t ds = e;
      while (e < L && std::isdigit((unsigned char)s[e])) e++;
      if (e > ds) {
        kv.emplace_back(s.substr(p, q - p), std::atof(s.substr(d, e - d).c_str()));
        p = e;
        continue;
      }
    }
    p++;
  }
  auto find = [&](const char *k, double &v) {
    bool hit = false;
    for (auto &e : kv) if (e.first == k) { v = e.second; hit = true; }   // later lines win (var_table[k] = v)
    return hit;
  };
  double v;
  for (int i = 0; i < kSaveRowN; i++) {
    const SaveRow &r = kSaveRows[i];
    if (!find(r.key, v)) continue;
    // 05/12 user: failures OFF by default. Files written before this change hold the old default (1 = low) that nobody
    // chose, so the level is only restored from files that carry the failDef0 marker (written from now on).
    if (!std::strcmp(r.key, "enableFailures")) { double m; if (!find("failDef0", m)) continue; }
    if (!std::strcmp(r.key, "rusLang")) { set((D)id_hide_eng, v); set((D)id_hide_rus, 1 - v); continue; }
    if (!std::strcmp(r.key, "unsKnob")) {
      uns_knob_saved = std::fmax(0, std::fmin(1, v / 1000));
      uns_knob_hold = 3;
      rset(uns_knob, uns_knob_saved);
      continue;
    }
    const Ref *rr[2] = {&rref0[i], &rref1[i]};
    for (int k = 0; k < 2; k++) {
      const SaveRead &rd = r.r[k];
      if (!rd.path) continue;
      double x = rd.op == '/' ? v / rd.v : rd.op == 'n' ? 1 - v : v * rd.v;
      rset(*rr[k], x);
    }
  }
  log("save_state: reading last state: OK (%d keys)", (int)kv.size());
}

static int id_frame_time, id_save_state, id_gear_blocks;
static void init() {
  wref.clear(); rref0.clear(); rref1.clear();
  for (int i = 0; i < kSaveRowN; i++) {
    wref.push_back(mk(kSaveRows[i].wpath));
    rref0.push_back(mk(kSaveRows[i].r[0].path));
    rref1.push_back(mk(kSaveRows[i].r[1].path));
  }
  id_hide_rus = dyn("tu154b2/custom/lang/hide_rus_objects", 'i');
  id_hide_eng = dyn("tu154b2/custom/lang/hide_eng_objects", 'i');
  id_frame_time = dyn("tu154b2/custom/time/frame_time", 'f');
  id_save_state = dyn("tu154b2/custom/save_state", 'i');
  id_gear_blocks = dyn("tu154b2/custom/anim/gear_blocks", 'i');
  uns_knob = mk("sim/cockpit2/switches/instrument_brightness_ratio[17]");
  start_counter = save_counter = 0; file_read = false; uns_knob_hold = 0; uns_knob_saved = -1;
}

static void update() {
  double passed = get((D)id_frame_time);
  start_counter += passed;
  save_counter += passed;
  if (start_counter > 2 && !file_read) {
    read_file();
    file_read = true;
    if (sim("sim/flightmodel/engine/ENGN_N2_", 0) < 10) {   // cold start: xp154 lb_default_stations(10815)
      static const double st[9][2] = {{0, 30}, {1, 25}, {2, 240}, {3, 620}, {4, 15 * 75}, {5, 35 * 75}, {6, 38 * 75}, {7, 33 * 75}, {8, 11 * 75}};
      for (auto &s : st) sim_set("sim/flightmodel/weight/m_stations", s[1], (int)s[0]);
    }
  }
  if (uns_knob_hold > 0 && uns_knob_saved >= 0) { uns_knob_hold -= passed; rset(uns_knob, uns_knob_saved); }
  if ((save_counter > 30 || get((D)id_save_state) == 1) && get((D)id_gear_blocks) > 0 && file_read) {   // xp154: string.len(liv) > 0
    write_file();
    save_counter = 0;
    set((D)id_save_state, 0);
  }
}
}  // namespace
}  // namespace misc
}  // namespace t154

static void save_state_init() { t154::misc::init(); }
static void save_state_update() { t154::misc::update(); }
T154_SYSTEM(save_state, 8, save_state_init, save_state_update)
