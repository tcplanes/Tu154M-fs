// SND stream: xp154 crew callouts + checklist reader (sounds/crew_voices.lua, voice_func.lua, voice_tables.lua,
// voice_pol.lua; the talk / checklist logic is crew_talk.gen.cpp). Internal to src/sys/sounds.
#pragma once
#include "sndlua.h"

namespace t154 {
namespace snd {
namespace crew {
enum Tbl { CPT = 0, COP = 1, NAV = 2, ENG = 3, GND = 4 };
// phrase id = what xp154 keeps in phrases_tbl[i][1] (a sample handle): row * 3 + lang index + 1; 0 = empty slot
int phrase_row(int tbl, const char *name);   // -> kPhraseRows index (init / first use only), -1 unknown
inline int phrase_id(int row) ;
extern double lang;          // xp154 global lang: 1 rus, 2 eng, 3 pol
extern double passed_time;   // xp154 global passed_time = frame_time
extern double phrases_max;
#define PH(T, NAME) ::t154::snd::crew::phrase_id(([] { static const int r_ = ::t154::snd::crew::phrase_row(T, NAME); return r_; }()))
int phrase_fail(int tbl, int n);             // tbl["fail_" .. math.random(1, n)][lang]
#define PHF(T, N) ::t154::snd::crew::phrase_fail(T, N)
struct Phr { double id, timeout; };
void put(double num, double id, double timeout);   // phrases_tbl[num] = {id, timeout}
double q_id(double num);                            // phrases_tbl[num][1]
double q_time(double num);                          // phrases_tbl[num][2]
double find_empty();
double find_remove(double id);
double move_phr(double num);
double add_important(Phr p);
double read_phrase();
double capt_say_num(double number, double length, double lang);
double cop_say_num(double number, double length, double lang);
double nav_say_num(double number, double length, double lang);
double eng_say_num(double number, double length, double lang);
double regular_talk();
double checklist_1(); double checklist_2(); double checklist_3(); double checklist_4(); double checklist_5();
double checklist_6(); double checklist_7(); double checklist_8(); double checklist_9();
void init_vvars();

inline int phrase_id(int row) { return row < 0 ? -1 : row * 3 + ((int)lang - 1) + 1; }
}  // namespace crew
}  // namespace snd
}  // namespace t154
