#include "callouts.h"
#include "crew.h"
#include "snd_table.h"
#include <cstring>
#include <cstdio>

namespace t154 {
namespace snd {
namespace crew {

double lang = 1, passed_time = 0, phrases_max = 21;
static const int QN = 48;
static Phr Q[QN + 1];
static int gVoiceH[812 + 1 + 64];
static int gDummyH = 0;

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
void put(double num, double id, double timeout) {
  if (!callouts::allow_phrase((int)id)) return;
  if ((int)num >= 1 && (int)num <= QN) Q[(int)num] = {id, timeout};
}
double q_id(double num) { return Q[qi(num)].id; }
double q_time(double num) { return Q[qi(num)].timeout; }

double move_phr(double num) {
  int mx = (int)phrases_max;
  Q[mx] = {0, 0};
  for (int i = (int)num; i <= mx - 1; i++) Q[i] = Q[i + 1];
  return 1;
}
double add_important(Phr p) {
  if (!callouts::allow_phrase((int)p.id)) return 1;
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

static int handle_of(double id) {
  int pid = (int)id;
  if (pid <= 0) return 0;
  int row = (pid - 1) / 3, l = (pid - 1) % 3;
  if (row >= kPhraseRowN) return gDummyH;
  int vi = kPhraseRows[row].idx[l];
  if (vi <= 0 || vi > 812 + 64) return gDummyH;
  return gVoiceH[vi];
}

static const double kRepeatGap = 20.0;
static double gLastSaid[812 * 3 + 3];
static bool is_digit_row(int row) {
  const char *n = kPhraseRows[row].name;
  return n[0] >= '0' && n[0] <= '9' && n[1] == 0;
}
double read_phrase() {
  double timeout = Q[1].timeout;
  if (Q[1].id != 0 && G(enable_crew_vo) == 1) {
    const int pid = (int)Q[1].id, row = (pid - 1) / 3;
    if (row >= 0 && row < kPhraseRowN && pid < (int)(sizeof gLastSaid / sizeof gLastSaid[0]) && !is_digit_row(row)) {
      const double now = run_time();
      if (gLastSaid[pid] > 0 && now - gLastSaid[pid] < kRepeatGap) {
        log("SND crew: repeat of %d/%s dropped", kPhraseRows[row].tbl, kPhraseRows[row].name);
        move_phr(1);
        return 0.1;
      }
      gLastSaid[pid] = now;
    }
    int h = handle_of(Q[1].id);
    double g = clampd(G(voice_gain), 0, 2) * 1000;
    g = g < 1000 ? g : 1000;
    gain(h, g);
    play(h, false);
    if (row >= 0 && row < kPhraseRowN) log("SND crew: say %d/%s", kPhraseRows[row].tbl, kPhraseRows[row].name);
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

static int gPv[32], gPvN = 0, gPvK = 0;
static double gPvT = 0;
void preview(const int *rows, int n) {
  gPvN = 0; gPvK = 0; gPvT = 0;
  for (int k = 0; k < n && gPvN < 32; k++) if (rows[k] >= 0 && rows[k] < kPhraseRowN) gPv[gPvN++] = rows[k];
}
static void preview_update() {
  if (gPvK >= gPvN) return;
  gPvT -= passed_time;
  if (gPvT > 0) return;
  const int row = gPv[gPvK++];
  const int h = handle_of(phrase_id(row));
  double g = clampd(G(voice_gain), 0, 2) * 1000;
  gain(h, g < 1000 ? g : 1000);
  play(h, false);
  const double d = duration(h);
  gPvT = (d > 0.05 ? d : 1.2) + 0.15;
  log("SND crew: preview %d/%s", kPhraseRows[row].tbl, kPhraseRows[row].name);
}

static void init() {
  bind_all();
  for (int i = 0; i <= QN; i++) Q[i] = {0, 0};
  for (auto &t : gLastSaid) t = 0;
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
  if (vl >= 1 && vl <= 3) lang = vl; else lang = G(hide_rus_objects) + 1;
  if (lang < 1 || lang > 3) lang = 1;
  talk_timeout -= passed_time;
  if (talk_timeout <= 0) talk_timeout = read_phrase();
  preview_update();
  if (G(ismaster) == 0 && G(replay_mode) == 0) {
    callouts::set_regular(true);
    regular_talk();
    callouts::set_regular(false);
    checklist_1(); checklist_2(); checklist_3(); checklist_4(); checklist_5();
    checklist_6(); checklist_7(); checklist_8(); checklist_9();
  }
}

}

void crew_init() { crew::init(); }
void crew_update() { crew::update(); }

}
}
