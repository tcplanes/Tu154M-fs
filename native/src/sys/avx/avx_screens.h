// Tu-154M native, stream AVX -> GFX: screen state of the avionics modules (xp154 module locals / globals the SASL
// draw() functions read). AVX writes these in its systems (update); GFX only reads them in t154_gfx_draw. Anything that
// is a dataref is NOT repeated here: GFX reads it with t154::get(D_...). Contract notes: native/status/AVX.md.
#pragma once
#include <cstdint>
#include "uns_view.h"

namespace t154 {
namespace avx {

// ================================ TCAS (main_panel/tcas: tcas_logic, tcas_gau x2, so72_panel) ==========================
struct TcasTarget {          // xp154 tcas_show_tbl[i] (tcas_data_tbl.targets), i = 1..20 -> [0..19]; draw uses 2..20
  double x, y, z;            // [1] right (m), [2] forward (m), [3] altitude (target elevation, m)
  double mark;               // [4] X-Plane threat level (sim/cockpit2/tcas/targets/threat), 0 = hide
  double rate;               // [5] -1 descending / 0 / +1 climbing
  char text[12];             // [6] altitude label
  bool threat;               // [7]
};
struct TcasGauge {           // tcas_gau.lua locals (side 1 = left, 2 = right)
  bool tcas_power, vvi_power;
  double brightness;         // (vsi_brt ^ 0.8) * vvi_power; the night overlay alpha is 1 - brightness
  double vvi_ang_act;        // needle angle, deg
  double vvi_ms;
  int mode_show;             // min(2 + 2 * (1 - tcas_fail), mode_set)
  int range_show, level, ra_mode, ta_select;
  char fl_text[12];          // fl_text_draw
};
struct TcasScreen {
  TcasTarget targets[20];
  TcasGauge gau[2];
  bool so72_code_pwr;        // so72_panel.lua text_draw visible
  char so72_code_show[8];    // "d1d2d3d4"
};
const TcasScreen &tcas_screen();

// ================================ TAWS (main_panel/taws: scr_welcome, scr_map_side x2, scr_test) =====================
struct TawsSide {            // scr_map_side.lua (capt 0 = right/FO screen at y 770, capt 1 = captain)
  bool screen_work, env_work;
  double brightness, distance, vvi, GS;
  char range_text[8];
  double height[60];         // heightTable (m relative to the aircraft, -5000 = none)
  double zone[40], zone2[40];  // zoneTable / zoneTable2 (x, y pairs in side-draw pixels)
};
struct TawsScreen {
  // scr_welcome.lua
  bool welcome_work; double welcome_brt, welcome_brt_fo; int welcome_phase; char counter_text[16];
  // scr_map_side.lua: [0] = capt 0 component, [1] = capt 1
  TawsSide side[2];
  // scr_test.lua
  bool test_work; double test_brt; const char *test_msg;
};
const TawsScreen &taws_screen();

// ================================ NVU PA-3 moving map (main_panel/nvu: moving_map.lua, navaid_cache.lua) ==========
struct NvuLeg { char name[32]; double S, Z, DTK; };   // nvu_navplan.Legs[i] (km, km, deg)
struct NvuNavaid { int type; double lat, lon, freq; char id[8]; char name[64]; bool hasDME; double s, z; };  // s/z = leg coords km
struct NvuLegCache { bool valid; int n; NvuNavaid nav[40]; };
struct NvuAirportChart { bool valid; char icao[8]; char name[40]; double lat, lon, elevation_m; int n; NvuNavaid nav[24]; };
struct NvuScreen {
  // nvu_navplan (edited by the flight plan editor / EFB through nvu_plan_*() in nvu.h)
  char plan_name[64], plan_short[64], plan_long[128];
  int n_legs; NvuLeg legs[10];
  bool editor_visible;                 // tu154b2/custom/nvu/pa3/open_editor toggles it (xp154 contextWindow)
  // PA-3 layout (map pixels, PA3_MAP_SCALE_KM = 6.4 px/km): marks = leg ends, map_end = "КОНЕЦ КАРТЫ" line
  int n_marks; double marks[12]; double map_end;
  int redraw_serial;                   // ++ on every xp154 invalidateMap(): GFX re-renders its map tiles
  NvuAirportChart dep, arr;            // airportChartCache
  NvuLegCache leg_cache[10];           // navaidCache.legs
  double cursor_pos, scroll_pos;       // PA3.CursorPos / ScrollPos (targets; animated values are the datarefs)
};
const NvuScreen &nvu_screen();

// ================================ GROZA radar (main_panel/radar/radar.lua), radar_test, wxr_kav ======================
struct RadarScreen {
  // radar.lua locals read by its draw components (needleLit drift masks, arc_LIT sectors, scale / sign lamps)
  bool power;                    // power_counter > 180
  int mode;                      // rls_mode switch 0 stby, 1 ground, 2 meteo, 3 kontur, 4 drift
  double brightness, contrast, sign_brt;
  double brg, flicker, sweep;    // beam bearing (drift mode), drift flicker 0..1, X-Plane sweep angle
  int sweep_dir;                 // -1 / 0 / +1 (radar.lua sweep_dir: the sweep line is drawn 2 deg behind the beam, GFX-3)
  double power_counter, blanking_timer, mode_timer, drift_fade_tmr;
  double mask_arr[203];          // fade of the picture per degree (1 = dark)
  double arc[203], range_med[203], range_near[203], range_far[203];
  double arc_ang[4], arc_ang2[4], ang_med[4], ang_med2[4], ang_near[4], ang_near2[4], ang_far[4], ang_far2[4];
  // radar_test.lua: Kontur WX test pattern visible on the captain [0] / FO [1] screen
  bool test_visible[2];
  // wxr_kav.lua S table (colour WX radar of the GTN750+KAV layout)
  int kav_mode; bool kav_on; int kav_xpr; double kav_rng, kav_reff, kav_warm;
};
const RadarScreen &radar_screen();

// ================================ UNS-1 CDUs (main_panel/uns1: uns_draw.lua draw_cdu, uns1.lua draw)================
// unit 1 = CDU 1 (FMS1, panel X 16..656 Y 2640..3040), unit 2 = CDU 2 (FMS2, Tu-154M, panel X 784..1424). Rebuilt by the
// uns1 system every frame (xp154 drew 15 Hz); brightness = datarefs D_uns_brt / D_uns2_brt, popups D_uns_popup /
// D_uns2_popup, CDU look D_uns_cdu_black. View contract (cells, colours, specials, title fields): status/AVX.md.
const uns::View &uns_cdu_view(int unit);
int uns_cdu_serial(int unit);   // ++ when the view content changed (GFX may skip identical frames)


// ================================ MFD-640 (main_panel/uns1/uns_mfd.lua, non-click logic) ==============================
// Keys / power / boot / menu state = clicks::mfd_state() (stream CLICKS). AVX adds the map data the draw needs; all of it
// belongs to the MFD source FMS (mfd_state().src). Map geometry (MFD pixels 768 x 576): ARC origin (384, 162.3) R 369.6,
// 360 (384, 274) R 230; with the inset ARC (384, 88) R 354, 360 (384, 238) R 196. Ranges 5 10 20 40 80 160 320 NM.
struct MfdNavaid { char id[8]; double lat, lon, d, freq; };   // d = NM from the aircraft (sorted ascending)
enum { MFD_TNX = 48, MFD_TNY = 36, MFD_TC = 16 };              // terrain cells (16 px, row 0 = bottom, as the SASL y)
struct MfdLeg { int k; int p0, n; };                         // route leg ending at FPL item k (1-based): pts[p0 .. p0+n) lat/lon pairs
enum { MFD_MAX_LEGS = 160, MFD_MAX_PTS = 6000 };
struct MfdScreen {
  bool fms_ok;                       // mfd_fms_ok(): FMS data on the ARINC bus (else red crosses)
  int range_nm;                      // MFD_RANGES[D_mfd_range]
  // navaids (nm_refresh, every 2 s or on a range / page change): max 45 APT, 40 VOR, 40 NDB
  int n_apt, n_vor, n_ndb; MfdNavaid apt[45], vor[40], ndb[40];
  int nav_serial;
  // terrain (EGPWS buckets of the 732 TAWS shader, rwy_elev suppression applied): 0 none, 1 green sparse, 2 green dense,
  // 3 yellow sparse, 4 yellow dense, 5 red, 7 water (never: the MSFS probe has no wet flag). i = row * MFD_TNX + col.
  uint8_t terr[MFD_TNX * MFD_TNY];
  bool terr_valid; double terr_hi_ft, terr_lo_ft;   // TR.hi / TR.lo (NaN when no cell)
  // PLAN page centre waypoint (MFD.plan_k, 1-based FPL index, 0 = nil -> TO waypoint)
  int plan_k;
  // route geometry (route_legs_cached, 1 s / on change): fly-by arcs, LNAV turn at the FROM fix, RF arcs
  int n_legs; MfdLeg legs[MFD_MAX_LEGS]; int n_pts; double pts[MFD_MAX_PTS * 2];
  bool has_to_entry; double to_entry[2];
  int route_serial;
  // data fields (8 slots: CENTER 1-4, RIGHT 1-4), DF_ORDER ids, texts as the xp154 draw_df arguments
  struct Df { char lab[8], val[16], unit[4], extra[8]; } df[8];
  double isa_dev;
};
const MfdScreen &mfd_screen();

// ================================ GFX-4: UNS-1 screen state (CDU x2 + MFD-640) =====================================
// One entry point for the UNS draws. cdu[0] = CDU1 (FMS1), cdu[1] = CDU2 (FMS2); serial ++ on content change. mfd =
// the MFD-640 map data (above); keys / menu / page / boot / options are clicks::mfd_state() (clicks_state.h). For the
// MFD's flight-plan texts (PLAN / FPL pages, constraints, TOD) GFX may read the source FMS model READ-ONLY:
// `uns::fms_inst(mfd_src)` (uns.h): fpl.items[0..n), ln, vn, pos, perf. Only in t154_gfx_draw, never write.
struct UnsScreen {
  const uns::View *cdu[2];
  int cdu_serial[2];
  const MfdScreen *mfd;
  int mfd_src;                       // 1 / 2: the FMS feeding the MFD (MFD source key)
  int nav_src;                       // 1 / 2: the FMS feeding the ND / PNP (NAV SOURCE switch)
};
const UnsScreen &uns_screen();

}  // namespace avx
}  // namespace t154
