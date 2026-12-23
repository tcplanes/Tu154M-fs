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
  r.h = sim_h(r.base.c_str(), r.idx);
  return r;
}
static double rget(const Ref &r) { return r.sim ? sim(r.h) : (r.id >= 0 ? get((D)r.id) : 0); }
static void rset(const Ref &r, double v) {
  if (r.sim) sim_set(r.h, v);
  else if (r.id >= 0) set((D)r.id, v);
}

static FILE *open_work(const char *mode) { return open_work_file("saved_state.ini", mode); }

static char wbuf[32768], wlast[32768];
static bool state_on() { return get(D_save_state_enabled) != 0; }
static bool is_setting(const char *key) {
  static const char *const K[] = {"rusLang", "volume", "starterTRQ", "crewvo", "hardwareCockpit", "enableFailures", "useNWaxis",
                                  "gnsInstaled", "RXPInstaled", "walkEnab", "efbEnabl", "yokeHeight", "psvpmode"};
  for (const char *k : K) if (!std::strcmp(key, k)) return true;
  return false;
}
static void write_file() {
  const bool all = state_on();
  int n = 0;
  for (int i = 0; i < kSaveRowN && n < (int)sizeof wbuf - 64; i++) {
    const SaveRow &r = kSaveRows[i];
    if (!r.wpath || (!all && !is_setting(r.key))) continue;
    double v = rget(wref[i]) * r.wmul;
    if (r.wkind == 1) v = std::floor(v);
    else if (r.wkind == 2) v = std::floor(v + 0.5);
    n += snprintf(wbuf + n, sizeof wbuf - n, "%s=%.14g\n", r.key, v);
  }
  n += snprintf(wbuf + n, sizeof wbuf - n, "failDef0=1\n");
  if (std::strcmp(wbuf, wlast) == 0 || !work_enabled()) return;
  FILE *f = open_work("w");
  if (!f) { log("save_state: write state fail"); return; }
  fwrite(wbuf, 1, n, f);
  fclose(f);
  std::memcpy(wlast, wbuf, n + 1);
}

static void read_file() {
  FILE *f = open_work("r");
  if (!f) { if (work_enabled()) log("save_state: no saved state yet (first run), defaults used"); return; }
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
    for (auto &e : kv) if (e.first == k) { v = e.second; hit = true; }
    return hit;
  };
  double v;
  const bool all = state_on();
  for (int i = 0; i < kSaveRowN; i++) {
    const SaveRow &r = kSaveRows[i];
    if (!all && !is_setting(r.key)) continue;
    if (!find(r.key, v)) continue;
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
  log("save_state: reading last state: OK (%d keys%s)", (int)kv.size(), all ? "" : ", state saving off: settings only");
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
    if (sim("sim/flightmodel/engine/ENGN_N2_", 0) < 10) {
      static const double st[9][2] = {{0, 30}, {1, 25}, {2, 240}, {3, 620}, {4, 15 * 75}, {5, 35 * 75}, {6, 38 * 75}, {7, 33 * 75}, {8, 11 * 75}};
      for (auto &s : st) sim_set("sim/flightmodel/weight/m_stations", s[1], (int)s[0]);
    }
  }
  if (uns_knob_hold > 0 && uns_knob_saved >= 0) { uns_knob_hold -= passed; rset(uns_knob, uns_knob_saved); }
  if ((save_counter > 30 || get((D)id_save_state) == 1) && get((D)id_gear_blocks) > 0 && file_read) {
    write_file();
    save_counter = 0;
    set((D)id_save_state, 0);
  }
}
}
}
}

static void save_state_init() { t154::misc::init(); }
static void save_state_update() { t154::misc::update(); }
T154_SYSTEM(save_state, 8, save_state_init, save_state_update)
