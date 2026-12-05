// SND stream: xp154 sounds/crew_voices.lua + voice_func.lua + voice_tables.lua + voice_pol.lua (queue, phrase table,
// numbers, read_phrase). The talk / checklist logic (voice_talk.lua, chk_*.lua) is crew_talk.gen.cpp.
// Phrase samples: kPhraseRows (gen_snd.js) = file index on the S8 voice channels (L:T154VO_A / _B) per language.
#include "crew.h"
#include "snd_table.h"
#include <cstring>
#include <cstdio>

namespace t154 {
namespace snd {
namespace crew {

double lang = 1, passed_time = 0, phrases_max = 21;
static const int QN = 48;                  // xp154 phrases_tbl grows past phrases_max on num + k writes; never read there
static Phr Q[QN + 1];                      // 1-based like xp154
static int gVoiceH[812 + 1 + 64];          // voice file index -> snd handle (lazy, init)
static int gDummyH = 0;                    // handle that never sounds (file missing in xp154 too)

DREF(frame_time, "tu154b2/custom/time/frame_time");
DREF(hide_rus_objects, "tu154b2/custom/lang/hide_rus_objects");
DREF(ismaster, "tu154b2/crew/ismaster");
SREF(replay_mode, "sim/operation/prefs/replay_mode");
DREF(enable_crew_vo, "tu154b2/custom/sounds/enable_crew_vo");
DREF(voice_lang, "tu154b2/custom/lang/voice_lang");
DREF(voice_gain, "tu154b2/custom/lang/voice_gain");

int phrase_row(int tbl, const char *name) {
  for (int i = 0; i < kPhraseRowN; i++) if (kPhraseRows[i].tbl == tbl && std::strcmp(kPhraseRows[i].name, name) == 0) return i;
  log("SND crew: phrase %d/%s missing", tbl, name);
  return -1;
}

int phrase_fail(int tbl, int n) {
  static int rows[5][5];
  static bool done = false;
  if (!done) {
    char b[16];
    for (int t = 0; t < 5; t++) for (int k = 0; k < 5; k++) { snprintf(b, sizeof b, "fail_%d", k + 1); rows[t][k] = phrase_row(t, b); }
    done = true;
  }
  int k = lua_random(1, n) - 1;
  return phrase_id(rows[tbl][k < 0 ? 0 : (k > 4 ? 4 : k)]);
}

static inline int qi(double num) { int i = (int)num; return i < 1 ? 1 : (i > QN ? QN : i); }
void put(double num, double id, double timeout) { if ((int)num >= 1 && (int)num <= QN) Q[(int)num] = {id, timeout}; }
double q_id(double num) { return Q[qi(num)].id; }
double q_time(double num) { return Q[qi(num)].timeout; }

// move phrases one step up from given position
double move_phr(double num) {
  int mx = (int)phrases_max;
  Q[mx] = {0, 0};
  for (int i = (int)num; i <= mx - 1; i++) Q[i] = Q[i + 1];
  return 1;
}
// add some important phrase, that should be spoken next
double add_important(Phr p) {
  int mx = (int)phrases_max;
  for (int i = mx - 1; i >= 2; i--) Q[i] = Q[i - 1];
  Q[1] = p;
  return 1;
}
double find_empty() {
  int mx = (int)phrases_max;
  for (int i = 1; i <= mx - 1; i++) if (Q[i].id == 0) return i;
  return mx;
}
double find_remove(double id) {
  int mx = (int)phrases_max;
  for (int i = 1; i <= mx - 1; i++) if (Q[i].id == id) move_phr(i);
  return 1;
}

static int handle_of(double id) {   // phrase id -> sample handle
  int pid = (int)id;
  if (pid <= 0) return 0;
  int row = (pid - 1) / 3, l = (pid - 1) % 3;
  if (row >= kPhraseRowN) return gDummyH;
  int vi = kPhraseRows[row].idx[l];
  if (vi <= 0 || vi > 812 + 64) return gDummyH;
  return gVoiceH[vi];
}

// play first phrase from the table and move next ones up one step
double read_phrase() {
  double timeout = Q[1].timeout;
  if (Q[1].id != 0 && G(enable_crew_vo) == 1) {
    int h = handle_of(Q[1].id);
    double g = clampd(G(voice_gain), 0, 2) * 1000;
    g = g < 1000 ? g : 1000;   // SASL 3.22: no max-gain setter (voice_func.lua), callouts capped at 100 %
    gain(h, g);
    play(h, false);
  }
  move_phr(1);
  return timeout;
}

static void say_num(int tbl, double number, double length) {
  static int digit[5][10];
  static bool done = false;
  if (!done) {
    char b[4];
    for (int t = 0; t < 5; t++) for (int d = 0; d < 10; d++) { snprintf(b, sizeof b, "%d", d); digit[t][d] = t == GND ? -1 : phrase_row(t, b); }
    done = true;
  }
  double n = number, nt[6];
  // dep_number (maximum 5 digits)
  double d1 = std::floor(n / 10000); n -= d1 * 10000;
  double d2 = std::floor(n / 1000); n -= d2 * 1000;
  double d3 = std::floor(n / 100); n -= d3 * 100;
  double d4 = std::floor(n / 10);
  double d5 = n - d4 * 10;
  nt[1] = d1; nt[2] = d2; nt[3] = d3; nt[4] = d4; nt[5] = d5;
  for (int i = 6 - (int)length; i <= 5; i++) {
    double num = find_empty();
    double pause = i == 5 ? 0.5 : 0;
    double v = nt[i];
    for (int d = 0; d <= 9; d++) if (v == d) { put(num, phrase_id(digit[tbl][d]), 0.5 + pause); break; }
  }
}
double capt_say_num(double number, double length, double) { say_num(CPT, number, length); return 1; }
double cop_say_num(double number, double length, double) { say_num(COP, number, length); return 1; }
double nav_say_num(double number, double length, double) { say_num(NAV, number, length); return 1; }
double eng_say_num(double number, double length, double) { say_num(ENG, number, length); return 1; }

static double talk_timeout = 3;

static void init() {
  bind_all();
  for (int i = 0; i <= QN; i++) Q[i] = {0, 0};
  for (auto &h : gVoiceH) h = 0;
  for (int i = 0; i < kVoiceRowN; i++) {
    int vi = kVoiceRows[i].idx;
    if (vi > 0 && vi < (int)(sizeof gVoiceH / sizeof gVoiceH[0])) {
      char p[200];
      snprintf(p, sizeof p, "Custom Sounds/%s", kVoiceRows[i].path);
      gVoiceH[vi] = load(p);
    }
  }
  gDummyH = load("Custom Sounds/crew/missing_in_xp154.wav");
  init_vvars();
  talk_timeout = 3;
}

static void update() {
  passed_time = G(frame_time);
  double vl = G(voice_lang);
  if (vl >= 1 && vl <= 3) lang = vl; else lang = G(hide_rus_objects) + 1;   // language
  if (lang < 1 || lang > 3) lang = 1;
  talk_timeout -= passed_time;
  if (talk_timeout <= 0) talk_timeout = read_phrase();   // read phrase and set new timeout
  if (G(ismaster) == 0 && G(replay_mode) == 0) {          // talk only in singleplayer mode and not in replay mode
    regular_talk();
    checklist_1(); checklist_2(); checklist_3(); checklist_4(); checklist_5();
    checklist_6(); checklist_7(); checklist_8(); checklist_9();
  }
}

}  // namespace crew

// sounds.lua components order: cabin_sounds, cabin_sounds2, cockpit_sounds, engines_sound, starter_cutout,
// crew_voices, touchdown, FE_top_sounds, right_panel_sounds, left_panel_sounds, door_sounds -> orders 251..261
void crew_init() { crew::init(); }
void crew_update() { crew::update(); }

}  // namespace snd
}  // namespace t154
