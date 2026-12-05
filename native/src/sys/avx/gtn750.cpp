// Tu-154M native, AVX: port of xp154 Custom Module/main_panel/gtn750.lua (GTN750 supplement + navigation unit
// selector bookkeeping). MSFS has no TDS GTNXi plugin: the lazy TDS lookup never finds its datarefs (refs.course nil),
// exactly xp154 without the plugin: GTN750_flag raised, available 0. Layout flags (tcas_gtn_pos, tcas_*_taws, uns_asi70*),
// uns/model3d, anim/uns_efb and the nav unit cycle command are ported 1:1.
// avionics_type.txt persistence (show_gns across reloads): \work\avionics_type.txt (CORE answer to AVX-2: WASI fopen
// under \work\, small rare writes like the EFB prefs).
#include "avx.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace t154 {
namespace avx {
namespace gtn {

static bool av_has_saved; static double av_saved, av_model, av_t; static bool av_reapplied, av_model_set, av_in_v1;
static bool vloc; static double vloc_timer;

static void cycle(Phase ph, void *) {
  if (ph != BEGIN) return;
  double unit = 4;   // MSFS: UNS-1 only (xp154 cycles 3 -> 4 -> 0)
  if (unit == 4) set(D_uns_model3d, 0);
  set(D_anim_show_gns, unit);
}

// \work\avionics_type.txt (xp154 data/output/avionics_type.txt): line 1 show_gns, line 2 uns/model3d (ignored on read)
static FILE *av_open(const char *mode) {
  FILE *f = std::fopen("\\work\\avionics_type.txt", mode);
  if (!f) f = std::fopen("work/avionics_type.txt", mode);
  return f;
}
static bool av_read(double *out) {
  FILE *f = av_open("r");
  if (!f) return false;
  char line[32] = {0};
  bool ok = std::fgets(line, sizeof line, f) != nullptr;
  std::fclose(f);
  if (!ok) return false;
  char *e; double v = std::strtod(line, &e);
  if (e == line || v < 0 || v > 4) return false;
  v = std::floor(v);
  if (v == 2) v = 3;
  if (v == 1) v = 0;
  *out = v;
  return true;
}
static void av_write(double v) {
  FILE *f = av_open("w");
  if (f) { std::fprintf(f, "%d\n%d\n", (int)v, (int)get(D_uns_model3d)); std::fclose(f); }
}

static void avionics_persist() {
  av_t += get(D_time_frame_time);
  if (get(D_b2_kontur_on) == 1) {
    if (get(D_anim_show_gns) != 0) set(D_anim_show_gns, 0);
    av_in_v1 = true;
    return;
  }
  if (av_in_v1) { av_in_v1 = false; if (av_has_saved) set(D_anim_show_gns, av_saved); }
  if (av_has_saved && !av_reapplied && av_t > 8) { set(D_anim_show_gns, av_saved); av_reapplied = true; }
  double cur = get(D_anim_show_gns);
  // MSFS 03/12: the model has only the UNS-1 + KAV-485 + MFD-640 cockpit (CONTRACT: show_gns forced 4, the converter dropped
  // the KLN / GNS / GTN faces). Any other value would blank the UNS screens and clicks on an unchanged cockpit.
  if (cur != 4) { cur = 4; set(D_anim_show_gns, 4); }
  double mdl = get(D_uns_model3d);
  if (av_t > 9 && (!av_has_saved || cur != av_saved || !av_model_set || mdl != av_model)) {
    av_write(cur); av_saved = cur; av_has_saved = true; av_model = mdl; av_model_set = true;
  }
}

static void init() {
  av_has_saved = av_read(&av_saved); if (!av_has_saved || av_saved != 4) { av_saved = 4; av_has_saved = false; }
  set(D_anim_show_gns, 4);   // MSFS: UNS-1 only (see avionics_persist)
  av_model = 0; av_model_set = false; av_t = 0; av_reapplied = false; av_in_v1 = false;
  vloc = false; vloc_timer = 0;
  on_command(C_gps_nav_unit_cycle, cycle);
}

static void update() {
  avionics_persist();
  if (get(D_uns_model3d) != 0) set(D_uns_model3d, 0);
  double sg = get(D_anim_show_gns);
  set(D_anim_uns_efb, sg == 4 ? 1 : 0);
  // TDS lookup: never found in MSFS (found_all stays false, refs empty)
  set(D_anim_tcas_gtn_pos, b2i(sg >= 2));
  set(D_anim_tcas_ovhd_taws, b2i(sg == 4 && get(D_anim_show_taws) == 0));
  set(D_anim_tcas_gtn_taws, b2i((sg == 2 || sg == 3) && get(D_anim_show_taws) == 1));
  set(D_anim_uns_asi70, b2i(sg == 4 && get(D_simc_b2_kontur_70th) > 0.5));
  set(D_anim_uns_asi70n, b2i(sg == 4 && get(D_simc_b2_kontur_70th) <= 0.5));
  if (sg == 4) {
    set(D_gtn750_power, 0); set(D_gtn750_available, 0); set(D_gtn750_vloc, 0);
    vloc = false; vloc_timer = 0;
    return;
  }
  bool power = get(D_switchers_ovhd_kln_on) == 1 && get(D_elec_bus27_volt_right) > 13;
  set(D_gtn750_power, b2i(power));
  const bool active = false;   // read("unit1") / read("unit2"): no TDS
  set(D_gtn750_available, 0);  // refs.course == nil
  if (get(D_tu154b2_crew_ismaster) == 1) return;
  double dt = get(D_time_frame_time);
  static const SimRef s_n1{"sim/cockpit2/radios/indicators/nav1_hdef_dots_pilot", -1};
  double raw_hdef = 0, n1 = s_n1.get();
  if (std::fabs(n1) > 0.05 && std::fabs(n1) < 2.4 && std::fabs(raw_hdef - n1) < 0.01) vloc_timer = std::fmin(vloc_timer + dt, 3);
  else vloc_timer = std::fmax(vloc_timer - dt, 0);
  if (!vloc && vloc_timer >= 1.5) vloc = true;
  else if (vloc && vloc_timer <= 0) vloc = false;
  set(D_gtn750_vloc, b2i(vloc));
  (void)active;
  // flag = not active or refs.course == nil -> always raised without the plugin
  set(D_SC_GTN750_flag, 1);
  set(D_SC_GTN750_roll_valid, 0);
  set(D_SC_GTN750_roll, 0);
  set(D_SC_GTN750_dev, 0);
  set(D_SC_GTN750_hdef, 0);
}

}  // namespace gtn
}  // namespace avx
}  // namespace t154

T154_SYSTEM(gtn750, ::t154::avx::ORD_GNS, ::t154::avx::gtn::init, ::t154::avx::gtn::update)
