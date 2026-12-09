#pragma once
#include <cstdint>
#include "uns_view.h"

namespace t154 {
namespace avx {

struct TcasTarget {
  double x, y, z;
  double mark;
  double rate;
  char text[12];
  bool threat;
};
struct TcasGauge {
  bool tcas_power, vvi_power;
  double brightness;
  double vvi_ang_act;
  double vvi_ms;
  int mode_show;
  int range_show, level, ra_mode, ta_select;
  char fl_text[12];
};
struct TcasScreen {
  TcasTarget targets[20];
  TcasGauge gau[2];
  bool so72_code_pwr;
  char so72_code_show[8];
};
const TcasScreen &tcas_screen();

struct TawsSide {
  bool screen_work, env_work;
  double brightness, distance, vvi, GS;
  char range_text[8];
  double height[60];
  double zone[40], zone2[40];
};
struct TawsScreen {
  bool welcome_work; double welcome_brt, welcome_brt_fo; int welcome_phase; char counter_text[16];
  TawsSide side[2];
  bool test_work; double test_brt; const char *test_msg;
};
const TawsScreen &taws_screen();

struct NvuLeg { char name[32]; double S, Z, DTK; };
struct NvuNavaid { int type; double lat, lon, freq; char id[8]; char name[64]; bool hasDME; double s, z; };
struct NvuLegCache { bool valid; int n; NvuNavaid nav[40]; };
struct NvuAirportChart { bool valid; char icao[8]; char name[40]; double lat, lon, elevation_m; int n; NvuNavaid nav[24]; };
struct NvuScreen {
  char plan_name[64], plan_short[64], plan_long[128];
  int n_legs; NvuLeg legs[10];
  bool editor_visible;
  int n_marks; double marks[12]; double map_end;
  int redraw_serial;
  NvuAirportChart dep, arr;
  NvuLegCache leg_cache[10];
  double cursor_pos, scroll_pos;
};
const NvuScreen &nvu_screen();

struct RadarScreen {
  bool power;
  int mode;
  double brightness, contrast, sign_brt;
  double brg, flicker, sweep;
  int sweep_dir;
  double power_counter, blanking_timer, mode_timer, drift_fade_tmr;
  double mask_arr[203];
  double arc[203], range_med[203], range_near[203], range_far[203];
  double arc_ang[4], arc_ang2[4], ang_med[4], ang_med2[4], ang_near[4], ang_near2[4], ang_far[4], ang_far2[4];
  bool test_visible[2];
  int kav_mode; bool kav_on; int kav_xpr; double kav_rng, kav_reff, kav_warm;
};
const RadarScreen &radar_screen();

const uns::View &uns_cdu_view(int unit);
int uns_cdu_serial(int unit);


struct MfdNavaid { char id[8]; double lat, lon, d, freq; };
enum { MFD_TNX = 48, MFD_TNY = 36, MFD_TC = 16 };
struct MfdLeg { int k; int p0, n; };
enum { MFD_MAX_LEGS = 160, MFD_MAX_PTS = 6000 };
struct MfdScreen {
  bool fms_ok;
  int range_nm;
  int n_apt, n_vor, n_ndb; MfdNavaid apt[45], vor[40], ndb[40];
  int nav_serial;
  uint8_t terr[MFD_TNX * MFD_TNY];
  bool terr_valid; double terr_hi_ft, terr_lo_ft;
  int plan_k;
  int n_legs; MfdLeg legs[MFD_MAX_LEGS]; int n_pts; double pts[MFD_MAX_PTS * 2];
  bool has_to_entry; double to_entry[2];
  int route_serial;
  struct Df { char lab[8], val[16], unit[4], extra[8]; } df[8];
  double isa_dev;
};
const MfdScreen &mfd_screen();

struct UnsScreen {
  const uns::View *cdu[2];
  int cdu_serial[2];
  const MfdScreen *mfd;
  int mfd_src;
  int nav_src;
};
const UnsScreen &uns_screen();


struct KlnScreen {
  bool visible;
  double brt;
  char g[7][24], b[7][24];
  bool cage;
};
const KlnScreen &kln_screen();

}
}
