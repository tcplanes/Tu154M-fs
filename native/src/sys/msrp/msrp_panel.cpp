// Tu-154M native, stream ENV: port of xp154 Custom Module/msrp/msrp_panel.lua (component 1 of msrp).
// Load: the date wheels are set from the computer's date (xp154 os.date; WASI has no time zone, so UTC in MSFS).
// Every frame: MLP / UP-2 / MARS lamps. The digit wheel wrap (0..9) and the startup switch reset are in the CLICKS
// stream, the switch sounds in the sound port.
// xp154's route-number bump (when a .bbox for the same date and route already exists in Custom Module/black_box/, a
// folder the recorder never writes to) has nothing to check here: the recorder appends to an existing file instead.
#include <cmath>
#include <ctime>
#include "../../core/t154.h"
#include "../anim/env_util.h"

namespace t154 { namespace msrp_panel {
using namespace env;

static bool mlp_lit_1, mlp_lit_2;
static double mlp_1_timer, mlp_2_timer;

static void set_date() {
  const std::time_t t = std::time(nullptr);
  const std::tm *d = std::localtime(&t);
  if (!d) return;
  const double day = d->tm_mday, month = d->tm_mon + 1, year = d->tm_year + 1900;
  const double date_ten = std::floor(day / 10), date_one = day - date_ten * 10;
  const double month_ten = std::floor(month / 10), month_one = month - month_ten * 10;
  const double year_thou = std::floor(year / 1000);
  const double year_hun = std::floor((year - year_thou * 1000) / 100);
  const double year_ten = std::floor((year - year_thou * 1000 - year_hun * 100) / 10);
  const double year_one = year - year_thou * 1000 - year_hun * 100 - year_ten * 10;
  // route number: xp154 re-splits route_hun*100 + route_ten*10 + route_one with its own (buggy) formula
  const double flightNum = get(D_switchers_eng_msrp_route_hun) * 100 + get(D_switchers_eng_msrp_route_ten) * 10 +
                           get(D_switchers_eng_msrp_route_one);
  const double route_hun = std::floor(flightNum / 100);
  const double route_ten = std::floor((flightNum - route_hun) / 10);
  const double route_one = flightNum - route_hun - route_ten;
  put(D_switchers_eng_msrp_date_ten, date_ten);
  put(D_switchers_eng_msrp_date_one, date_one);
  put(D_switchers_eng_msrp_month_ten, month_ten);
  put(D_switchers_eng_msrp_month_one, month_one);
  put(D_switchers_eng_msrp_year_ten, year_ten);
  put(D_switchers_eng_msrp_year_one, year_one);
  put(D_switchers_eng_msrp_route_hun, route_hun);
  put(D_switchers_eng_msrp_route_ten, route_ten);
  put(D_switchers_eng_msrp_route_one, route_one);
}

static void init() {
  mlp_lit_1 = mlp_lit_2 = false;
  mlp_1_timer = mlp_2_timer = 0;
  set_date();
}

static double lmax(double a, double b) { return b > a ? b : a; }

static void update() {
  const double passed = get(D_time_frame_time);
  const double airspeed = sim("sim/cockpit2/gauges/indicators/airspeed_kts_pilot") * 1.852;
  const double nose_sw = 1 - sim("sim/flightmodel2/gear/on_ground", 1);
  const double main_sw = lmax(lmax(lmax(get(D_switchers_eng_msrp_main_switch), get(D_elec_gen1_work)),
                                   get(D_elec_gen2_work)), get(D_elec_gen3_work));
  const double test_btn = get(D_buttons_lamp_test_msrp) * lmax((get(D_elec_bus27_volt_right) - 10) / 18.5, 0) * main_sw;
  const double day_night = 0.75 + get(D_switchers_eng_msrp_night_day) * 0.25;
  const double lamps_brt =
      lmax((lmax(get(D_elec_bus27_volt_left), get(D_elec_bus27_volt_right)) - 10) / 18.5, 0) * day_night * main_sw;
  double mlp_1_brt = 0, mlp_2_brt = 0;
  if (main_sw == 1) {
    if (get(D_switchers_eng_msrp_mlp_1) == 1 || airspeed > 80) {
      mlp_1_timer = mlp_1_timer + passed;
      if (mlp_1_timer > 7.1) { mlp_lit_1 = !mlp_lit_1; mlp_1_timer = 0; }
    } else {
      mlp_1_timer = 0;
      mlp_lit_1 = false;
    }
    mlp_1_brt = bool2int(mlp_lit_1);
    if (get(D_switchers_eng_msrp_mlp_2) == 1) {
      mlp_2_timer = mlp_2_timer + passed;
      if (mlp_2_timer > 6.9) { mlp_lit_2 = !mlp_lit_2; mlp_2_timer = 0; }
    } else {
      mlp_2_timer = 0;
      mlp_lit_2 = false;
    }
    mlp_2_brt = bool2int(mlp_lit_2);
  } else {
    mlp_1_timer = mlp_2_timer = 0;
  }
  put(D_lights_small_msrp_mlp_main, lmax(mlp_1_brt * lamps_brt, test_btn));
  put(D_lights_small_msrp_mlp_aux, lmax(mlp_2_brt * lamps_brt, test_btn));
  put(D_lights_small_msrp_up2, lmax(lamps_brt, test_btn));
  put(D_lights_small_msrp_mars, lmax(lmax(get(D_switchers_ovhd_mars_on), nose_sw) * lamps_brt, test_btn));
}

}}  // namespace t154::msrp_panel

T154_SYSTEM(msrp_panel, 231, ::t154::msrp_panel::init, ::t154::msrp_panel::update)
