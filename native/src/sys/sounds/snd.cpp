// Tu-154M native, stream SND: xp154 SASL sound API -> MSFS sound package L:vars (see snd.h; HOST rules S7 / S8 of
// contract/requests_HOST_from_SCSND.md, same behaviour as the Lua build's host/lua/host/sound.lua).
// L:var I/O through t154.h lvar_id / lvar_get / lvar_set (CORE SND-1).
#include "snd.h"
#include "snd_internal.h"
#include "snd_table.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cctype>
#include <string>
#include <vector>

namespace t154 {
namespace snd {

// gid / gval / gmax: level loops (kLevelLoops) also publish L:<name minus _LP>_G = loudest playing sample gain / 1000
// (0..1), read by a VolumeCurve in sound.xml. 03/12: these airflow / air-con loops fade in X-Plane, but the binary _LP
// switch played them at full volume (gear airflow hiss from ~55 kt on the take-off roll).
struct LvOut { std::string name; int id; double val; int refs; bool loop, written; int gid; double gval, gmax; };
static const char *const kLevelLoops[] = {"T154SND_gear_noise_LP", "T154SND_air_cond_LP", "T154SND_lights_noise_LP",
                                          "T154SND_deice_air_LP"};
struct Smp { int row; int vrow; bool playing, loop; double t, gain, pitch; int lv; };

static std::vector<LvOut> gLv;
static std::vector<Smp> gSm(1);         // handle 0 unused
static int gVo[2] = {-1, -1};           // L:T154VO_A / _B ids
static int gVoNext = 0;
static double gVoReset[2] = {-1, -1};
static int gVoIdx[2] = {0, 0};
static const double VO_RESET = 0.15;
static Stats gStats;

static int lv_of(const char *name) {
  for (size_t i = 0; i < gLv.size(); i++) if (gLv[i].name == name) return (int)i;
  LvOut o; o.name = name; o.id = lvar_id(name); o.val = 0; o.refs = 0; o.loop = false; o.written = false;
  o.gid = -1; o.gval = -1; o.gmax = 0;
  for (const char *ll : kLevelLoops)
    if (o.name == ll) { std::string g = o.name.substr(0, o.name.size() - 3) + "_G"; o.gid = lvar_id(g.c_str()); }
  gLv.push_back(o);
  return (int)gLv.size() - 1;
}
// Debug only: env T154_SND_TRACE = file -> "frame<TAB>L:var<TAB>value" per write (sound audit against the Lua
// reference). Not set in normal runs: one null check per write.
static FILE *gTrace = nullptr;
static bool gTraceChecked = false;
static unsigned gTraceFrame = 0;
static void trace_open() {
  if (gTraceChecked) return;
  gTraceChecked = true;
#ifndef _MSFS_WASM
  const char *p = std::getenv("T154_SND_TRACE");
  if (p && p[0]) gTrace = std::fopen(p, "wb");
#endif
}
static void lv_write(int i, double v) {
  gLv[i].val = v;
  lvar_set(gLv[i].id, v);
  if (gTrace) std::fprintf(gTrace, "%u\t%.4f\t%s\t%.6g\n", gTraceFrame, run_time(), gLv[i].name.c_str(), v);
}

static std::string lower(const char *s) {
  std::string r(s ? s : "");
  for (auto &c : r) { c = (char)std::tolower((unsigned char)c); if (c == '\\') c = '/'; }
  return r;
}

int load(const char *path) {
  std::string p = lower(path);
  std::string rel;
  size_t k = p.find("custom sounds/");
  if (k != std::string::npos) rel = p.substr(k + 14);
  size_t km = p.find("/modules/");
  std::string relm = km != std::string::npos ? p.substr(km + 9) : std::string();
  size_t b = p.rfind('/');
  std::string base = b == std::string::npos ? p : p.substr(b + 1);
  Smp s{}; s.row = -1; s.vrow = -1; s.gain = 1000; s.pitch = 1; s.t = -1; s.lv = -1;
  if (!rel.empty()) for (int i = 0; i < kVoiceRowN; i++) if (rel == kVoiceRows[i].path) { s.vrow = i; break; }
  if (s.vrow < 0) {
    int hit = -1;
    if (!rel.empty()) for (int i = 0; i < kSampleRowN && hit < 0; i++) if (rel == kSampleRows[i].path) hit = i;
    if (hit < 0 && !relm.empty()) for (int i = 0; i < kSampleRowN && hit < 0; i++) if (relm == kSampleRows[i].path) hit = i;
    if (hit < 0) for (int i = 0; i < kSampleRowN && hit < 0; i++) {   // bare file name (first row with that name)
      const char *rp = kSampleRows[i].path, *sl = std::strrchr(rp, '/');
      if (base == (sl ? sl + 1 : rp)) hit = i;
    }
    if (hit >= 0 && kSampleRows[hit].mode == M_VOICE) {   // voice rows of the sample table point at the voice table
      for (int i = 0; i < kVoiceRowN; i++) if (kVoiceRows[i].idx == kSampleRows[hit].voice) { s.vrow = i; break; }
      hit = -1;
    }
    s.row = hit;
    if (hit < 0 && s.vrow < 0) gStats.unknown++;
  }
  if (s.row >= 0) {
    const SampleRow &r = kSampleRows[s.row];
    if ((r.mode == M_SHOT || r.mode == M_LOOP) && r.lvar && r.lvar[0]) {
      std::string lv = r.lvar;
      if (r.mode == M_LOOP && (lv.size() < 3 || lv.compare(lv.size() - 3, 3, "_LP") != 0)) lv += "_LP";
      s.lv = lv_of(lv.c_str());
      if (r.mode == M_LOOP) gLv[s.lv].loop = true;
    }
  }
  if (s.vrow >= 0 && gVo[0] < 0) { gVo[0] = lvar_id("T154VO_A"); gVo[1] = lvar_id("T154VO_B"); }
  gSm.push_back(s);
  return (int)gSm.size() - 1;
}

static inline Smp *at(int h) { return (h > 0 && h < (int)gSm.size()) ? &gSm[h] : nullptr; }

void play(int h, bool loop) {
  Smp *s = at(h);
  if (!s) return;
  if (s->vrow >= 0) {   // S8 voice channel
    int ch = gVoNext; gVoNext = (gVoNext + 1) % 2;
    int idx = kVoiceRows[s->vrow].idx;
    lvar_set(gVo[ch], idx);
    gVoIdx[ch] = idx; gVoReset[ch] = run_time() + VO_RESET;
    s->playing = true; s->loop = false; s->t = run_time();
    gStats.voices++;
    return;
  }
  const SampleRow *r = s->row >= 0 ? &kSampleRows[s->row] : nullptr;
  if (s->playing && s->loop) return;   // loop already running
  s->loop = loop;
  s->playing = true;
  s->t = run_time();
  if (s->lv >= 0) {
    gStats.plays++;
    if (r->mode == M_LOOP) {
      // L:var published in frame(): on while >= 1 of its samples plays with an audible gain; a loop row played as a
      // one-shot (xp154 playSample(h, false): dlt, ARM-406 ...) counts for its sample length only
    } else {
      lv_write(s->lv, gLv[s->lv].val + 1);
    }
  }
}

void stop(int h) {
  Smp *s = at(h);
  if (!s || s->vrow >= 0) return;
  s->playing = false;
}

double duration(int h) {
  Smp *s = at(h);
  if (!s) return 0;
  if (s->vrow >= 0) return kVoiceRows[s->vrow].sec;
  return s->row >= 0 ? kSampleRows[s->row].sec : 0;
}

bool playing(int h) {
  Smp *s = at(h);
  if (!s || !s->playing) return false;
  if (s->loop) return true;
  double dur = duration(h);
  if (dur <= 0) dur = 0.5;
  if (run_time() - s->t > dur) { s->playing = false; return false; }
  return true;
}

void gain(int h, double g) { if (Smp *s = at(h)) s->gain = g; }
double get_gain(int h) { Smp *s = at(h); return s ? s->gain : 1000; }
void pitch(int h, double p) { if (Smp *s = at(h)) s->pitch = p; }
double get_pitch(int h) { Smp *s = at(h); return s ? s->pitch : 1; }
int voice_idx(int h) { Smp *s = at(h); return (s && s->vrow >= 0) ? kVoiceRows[s->vrow].idx : 0; }

// ---- internal (snd_internal.h) --------------------------------------------------------------------------------------
// Loop L:vars (L:T154SND_<id>_LP): xp154 keeps many loops running for good and silences them with gain 0
// (starter, APU, wipers, gyros ...). The Lua build's bridge published "playing" only, so such loops sounded all the
// time; here a loop L:var is 1 while at least one of its samples plays with gain > LOOP_GAIN_ON (SASL 0..1000 scale).
static const double LOOP_GAIN_ON = 1.0;
void frame() {
  trace_open();
  gTraceFrame++;
  if (gTrace && (gTraceFrame & 63) == 0) std::fflush(gTrace);
  for (auto &o : gLv) { o.refs = 0; o.gmax = 0; }
  for (size_t h = 1; h < gSm.size(); h++) {
    const Smp &s = gSm[h];
    if (s.lv >= 0 && gLv[s.lv].loop && s.gain > LOOP_GAIN_ON && playing((int)h)) {
      gLv[s.lv].refs++;
      if (s.gain > gLv[s.lv].gmax) gLv[s.lv].gmax = s.gain;
    }
  }
  for (size_t i = 0; i < gLv.size(); i++) {
    LvOut &o = gLv[i];
    if (!o.loop) continue;
    double v = o.refs > 0 ? 1 : 0;
    if (v != o.val || !o.written) { lv_write((int)i, v); o.written = true; }
    if (o.gid >= 0) {
      double g = o.gmax / 1000; g = g > 1 ? 1 : (g < 0 ? 0 : g);
      if (std::fabs(g - o.gval) > 0.005 || (g == 0 && o.gval != 0)) {
        o.gval = g; lvar_set(o.gid, g);
        if (gTrace) std::fprintf(gTrace, "%u\t%.4f\t%s_G\t%.6g\n", gTraceFrame, run_time(), o.name.c_str(), g);
      }
    }
  }
  // voice channel reset (S8): back to 0 after 0.15 s unless rewritten meanwhile
  double now = run_time();
  for (int ch = 0; ch < 2; ch++)
    if (gVoReset[ch] >= 0 && now >= gVoReset[ch]) {
      gVoReset[ch] = -1;
      if (lvar_get(gVo[ch]) == gVoIdx[ch]) lvar_set(gVo[ch], 0);
    }
}
void bump_lvar(int lv) { gStats.plays++; lv_write(lv, gLv[lv].val + 1); }
int lvar_slot(const char *name) { return lv_of(name); }
const Stats &stats() { return gStats; }

}  // namespace snd
}  // namespace t154
