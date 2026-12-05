// Tu-154M native, INST: port of xp154 main_panel/achs1.lua (three AChS-1 clocks: time, flight timer, chronometer).
// Tick / button sounds (loadSample, inn_balance gains) belong to the sounds stream (SND).
#include "inst.h"

namespace t154 { namespace inst { namespace achs1 {

struct Clk {
  D hours, mins, ft_hours, ft_mins, sw_mins, secs, LK, RK, flag, fail;
  int sec_mode, flight_mode;
  double sec_time, start_sec, flight_time, start_flight;
};
static Clk c[3] = {
  {D_gauges_acs1_needle_hours, D_gauges_acs1_needle_mins, D_gauges_acs1_flight_timer_hours, D_gauges_acs1_flight_timer_mins,
   D_gauges_acs1_stopwatch_mins, D_gauges_acs1_needle_secs, D_gauges_acs1_left_knob_press, D_gauges_acs1_right_knob_press,
   D_gauges_acs1_flag_pos, D_failures_acs1_fail},
  {D_gauges_acs2_needle_hours, D_gauges_acs2_needle_mins, D_gauges_acs2_flight_timer_hours, D_gauges_acs2_flight_timer_mins,
   D_gauges_acs2_stopwatch_mins, D_gauges_acs2_needle_secs, D_gauges_acs2_left_knob_press, D_gauges_acs2_right_knob_press,
   D_gauges_acs2_flag_pos, D_failures_acs2_fail},
  {D_gauges_acs3_needle_hours, D_gauges_acs3_needle_mins, D_gauges_acs3_flight_timer_hours, D_gauges_acs3_flight_timer_mins,
   D_gauges_acs3_stopwatch_mins, D_gauges_acs3_needle_secs, D_gauges_acs3_left_knob_press, D_gauges_acs3_right_knob_press,
   D_gauges_acs3_flag_pos, D_failures_acs3_fail},
};
static double knob_last;
static const SimRef utc = XP("sim/time/zulu_time_sec"), run = XP("sim/time/total_running_time_sec");

void init() {
  for (auto &k : c) { k.sec_mode = k.flight_mode = 0; k.sec_time = k.start_sec = k.flight_time = k.start_flight = 0; }
  knob_last = 0;
}

static void knob_work() {
  double summ = 0;
  for (auto &k : c) summ += G(k.LK) + G(k.RK);
  if (summ == 0) { knob_last = 0; return; }
  if (summ != knob_last) {
    knob_last = summ;
    double st = run();
    for (auto &k : c) {   // elseif chain: first pressed knob only
      if (G(k.LK) == 1) { if (++k.flight_mode > 2) k.flight_mode = 0; k.start_flight = st; return; }
      if (G(k.RK) == 1) { if (++k.sec_mode > 2) k.sec_mode = 0; k.start_sec = st; return; }
    }
  }
}

void update() {
  knob_work();
  double st = run(), mt = utc();
  double fe = G(D_failures_failures_enabled);
  bool MASTER = G(D_tu154b2_crew_ismaster) != 1;
  double sec_a = mt * 360 / 60, min_a = sec_a / 60, hour_a = min_a / 12;
  for (auto &k : c) if (fe * G(k.fail) == 0) P(k.hours, hour_a);
  for (auto &k : c) if (fe * G(k.fail) == 0) P(k.mins, min_a);
  if (!MASTER) return;
  for (auto &k : c) {
    double cm, cs;
    if (k.sec_mode == 0) { k.sec_time = 0; cm = cs = 0; }
    else {
      if (k.sec_mode == 1) { k.sec_time = st - k.start_sec; k.sec_time = std::floor(k.sec_time * 5) / 5; }
      cm = k.sec_time * 360 / (60 * 60); cs = cm * 60;
    }
    if (fe * G(k.fail) == 0) { P(k.secs, cs); P(k.sw_mins, cm); }
  }
  for (auto &k : c) {
    double fh, fm;
    if (k.flight_mode == 0) { k.flight_time = 0; fh = fm = 0; P(k.flag, -1); }
    else if (k.flight_mode == 1) { k.flight_time = st - k.start_flight; fh = k.flight_time * 360 / (60 * 60 * 12); fm = fh * 12; P(k.flag, 1); }
    else { fh = k.flight_time * 360 / (60 * 60 * 12); fm = fh * 12; P(k.flag, 0); }
    if (fe * G(k.fail) == 0) { P(k.ft_mins, fm); P(k.ft_hours, fh); }
  }
}

}}}  // namespace t154::inst::achs1
