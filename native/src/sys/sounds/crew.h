#pragma once
#include "sndlua.h"

namespace t154 {
namespace snd {
namespace crew {
enum Tbl { CPT = 0, COP = 1, NAV = 2, ENG = 3, GND = 4 };
int phrase_row(int tbl, const char *name);
inline int phrase_id(int row) ;
extern double lang;
extern double passed_time;
extern double phrases_max;
#define PH(T, NAME) ::t154::snd::crew::phrase_id(([] { static const int r_ = ::t154::snd::crew::phrase_row(T, NAME); return r_; }()))
int phrase_fail(int tbl, int n);
#define PHF(T, N) ::t154::snd::crew::phrase_fail(T, N)
struct Phr { double id, timeout; };
void put(double num, double id, double timeout);
double q_id(double num);
double q_time(double num);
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
void preview(const int *rows, int n);

inline int phrase_id(int row) { return row < 0 ? -1 : row * 3 + ((int)lang - 1) + 1; }
}
}
}
