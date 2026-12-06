// xp154 plugins/xtlua/scripts/T154.config (worker script): aircraft options (t154cfg/* commands, SimConfig JSON),
// v2-only Kontur state, CPT/FO baro and panel-light sync, antenna / autoladder payload minimums.
// Kept as xp154 behaves:
//  - simConfigData.data and the sim/custom/t154cfg/simconfig string are modelled as a struct + "valid" flag; the only
//    strings this script ever holds are "null" (json.encode(simConfigData.data.values), which is nil) and the encoded
//    defaults, so hasSimConfig() "decodes" those two. (xp154: after the first option command the data decoded to nil and later
//    option commands were dropped until the livery was reloaded - fixed 06/12, GitHub #8, see push_sim_config.)
//  - there is no per-livery T154_config.dat in MSFS (no acf_livery_path file): aircraft_simConfig always takes the
//    defaults branch. The livery path is constant, so livery_change() runs once (first check: livery_path is nil).
//  - sim/custom/b2/avionics_kln|gps and tu154b2/custom/lights/{left,right}_pkp_set do not exist (no creator in xp154): XTLua
//    reads them as 0 and drops writes, so they are left out.
#include "xt.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

// 06/12 GitHub #8 (EFB Realism / Ground services options could not be changed): xp154's pushSimConfig encodes nil, so
// after the first option command every later one was dropped (data_ok false) - now the current options are encoded and
// kept. MSFS has no per-livery T154_config.dat: Save writes work/t154cfg.txt, loaded at the next flight.
namespace t154 { namespace efb { FILE *open_work(const char *name, const char *mode); } }

namespace t154 {
namespace xt {
namespace {

struct Cfg {
  int ground;                                   // 0 / 1 / 2
  bool autoladder, antenna;                     // "YES" / "NO"
  int sync_baro, sync_lights;                   // 0 "NO", 1 "CPT", 2 "FO"
  bool ear, slow, brake, ppd, door, apu, walk;  // "YES" / "NO"
};
const Cfg DEF = {0, false, false, 0, 0, false, false, false, false, false, false, true};

Cfg data;          // simConfigData["data"].SIM
bool data_ok;      // simConfigData["data"] ~= nil
enum Str { S_EMPTY, S_NULL, S_JSON } str;   // T154_simconfig_data
Cfg str_cfg;       // what S_JSON encodes
bool set_sim_config, livery_known;
int liv_chk_frames;

const char *yn(bool b) { return b ? "YES" : "NO"; }
const char *cfo(int v) { return v == 1 ? "CPT" : v == 2 ? "FO" : "NO"; }
void put_str(Str s, const Cfg *c = nullptr) {
  str = s;
  if (s == S_NULL) { sets(DS_simc_t154cfg_simconfig, "null"); return; }
  str_cfg = *c;
  static char buf[512];
  std::snprintf(buf, sizeof buf,
                "{\"SIM\":{\"ground\":%d,\"has_autoladder\":\"%s\",\"has_antenna\":\"%s\",\"sync_baro\":\"%s\","
                "\"sync_lights\":\"%s\",\"ear_effect\":\"%s\",\"slow_vario\":\"%s\",\"brake_heat\":\"%s\","
                "\"ppd_icing\":\"%s\",\"door_icing\":\"%s\",\"apu_heat_start\":\"%s\",\"walk_icons\":\"%s\","
                "\"kontur_on_off\":\"V2_KLN\"}}",
                c->ground, yn(c->autoladder), yn(c->antenna), cfo(c->sync_baro), cfo(c->sync_lights), yn(c->ear),
                yn(c->slow), yn(c->brake), yn(c->ppd), yn(c->door), yn(c->apu), yn(c->walk));
  sets(DS_simc_t154cfg_simconfig, buf);
}

void kontur_v2() {
  xs(D_b2_kontur_on, 0);
  xs(D_simc_b2_kontur_off, 1);
}
void set_loaded_configs() {
  if (!data_ok) return;   // simConfigData["data"].SIM: Lua error
  if (data.ground == 0) { xs(D_simc_t154cfg_hide_mil, 1); xs(D_simc_t154cfg_hide_civ, 1); xs(D_simc_t154cfg_hide_def, 0); }
  else if (data.ground == 1) { xs(D_simc_t154cfg_hide_mil, 1); xs(D_simc_t154cfg_hide_civ, 0); xs(D_simc_t154cfg_hide_def, 1); }
  else if (data.ground == 2) {
    xs(D_simc_t154cfg_hide_mil, 0); xs(D_simc_t154cfg_hide_civ, 1); xs(D_simc_t154cfg_hide_def, 1);
    xs(D_payload_kitchens, 0);
  }
  xs(D_simc_t154cfg_hide_autoladder, data.autoladder ? 0 : 1);
  xs(D_simc_t154cfg_hide_antenna, data.antenna ? 0 : 1);
  xs(D_simc_t154cfg_sync_baro, data.sync_baro);
  xs(D_simc_t154cfg_sync_lights, data.sync_lights);
  xs(D_simc_t154cfg_slow_vario, data.slow);
  xs(D_simc_t154cfg_brake_heat, data.brake);
  xs(D_simc_t154cfg_ear_effect, data.ear);
  xs(D_simc_t154cfg_ppd_icing, data.ppd);
  xs(D_simc_t154cfg_door_icing, data.door);
  xs(D_simc_t154cfg_apu_heat_start, data.apu);
  xs(D_simc_t154cfg_walk_icons, data.walk);
  xs(D_simc_b2_kontur_90th, 1);
  xs(D_simc_b2_kontur_70th, 1);
  xs(D_simc_b2_kontur_pa_off, 1);
  kontur_v2();
  xs(D_simc_t154cfg_newsimconfig, 0);
}
void done_new_sim_config() { xs(D_simc_t154cfg_newsimconfig, 0); }
void push_sim_config() {   // xp154 pushed nil here (options dead after the first change, GitHub #8): the live options
  put_str(S_JSON, &data);
  xs(D_simc_t154cfg_newsimconfig, 1);
  run_after_time(done_new_sim_config, 1);
}
bool load_saved(Cfg &c) {
  FILE *f = efb::open_work("t154cfg.txt", "r");
  if (!f) return false;
  c = DEF;
  char line[96];
  while (fgets(line, sizeof line, f)) {
    char *eq = strchr(line, '=');
    if (!eq) continue;
    *eq = 0;
    const int v = atoi(eq + 1);
    const char *k = line;
    if (!strcmp(k, "ground")) c.ground = v >= 0 && v <= 2 ? v : 0;
    else if (!strcmp(k, "autoladder")) c.autoladder = v != 0;
    else if (!strcmp(k, "antenna")) c.antenna = v != 0;
    else if (!strcmp(k, "sync_baro")) c.sync_baro = v >= 0 && v <= 2 ? v : 0;
    else if (!strcmp(k, "sync_lights")) c.sync_lights = v >= 0 && v <= 2 ? v : 0;
    else if (!strcmp(k, "ear")) c.ear = v != 0;
    else if (!strcmp(k, "slow")) c.slow = v != 0;
    else if (!strcmp(k, "brake")) c.brake = v != 0;
    else if (!strcmp(k, "ppd")) c.ppd = v != 0;
    else if (!strcmp(k, "door")) c.door = v != 0;
    else if (!strcmp(k, "apu")) c.apu = v != 0;
    else if (!strcmp(k, "walk")) c.walk = v != 0;
  }
  fclose(f);
  return true;
}
void aircraft_sim_config() {   // no T154_config.dat: the options saved from the EFB, else the defaults
  static Cfg saved;
  if (!load_saved(saved)) saved = DEF;
  else log("t154cfg: saved aircraft options loaded");
  put_str(S_JSON, &saved);
  run_after_time(set_loaded_configs, 3);
}
void livery_change() {
  livery_known = true;
  xs(D_simc_t154cfg_newsimconfig, 1);
  run_after_time(aircraft_sim_config, 2);
}
bool has_sim_config() {
  if (xg(D_simc_t154cfg_newsimconfig) == 1) {
    if (str == S_EMPTY) return false;   // string.len <= 1
    data_ok = str == S_JSON;
    if (data_ok) data = str_cfg;
    set_sim_config = true;
  }
  return set_sim_config;
}

// ---- commands (phase 0 only; every one starts with simConfigData["data"].SIM: no data -> Lua error) ----
#define CFG_CMD(NAME) void NAME(int phase, double) { if (phase != 0 || !data_ok) return;
#define CFG_END push_sim_config(); }
CFG_CMD(cmd_gtech)
  if (data.ground == 0) { data.ground = 1; xs(D_simc_t154cfg_hide_mil, 1); xs(D_simc_t154cfg_hide_civ, 0); xs(D_simc_t154cfg_hide_def, 1); }
  else if (data.ground == 1) { data.ground = 2; xs(D_simc_t154cfg_hide_mil, 0); xs(D_simc_t154cfg_hide_civ, 1); xs(D_simc_t154cfg_hide_def, 1); }
  else { data.ground = 0; xs(D_simc_t154cfg_hide_mil, 1); xs(D_simc_t154cfg_hide_civ, 1); xs(D_simc_t154cfg_hide_def, 0); }
CFG_END
CFG_CMD(cmd_antenna) data.antenna = !data.antenna; xs(D_simc_t154cfg_hide_antenna, data.antenna ? 0 : 1); CFG_END
CFG_CMD(cmd_autoladder) data.autoladder = !data.autoladder; xs(D_simc_t154cfg_hide_autoladder, data.autoladder ? 0 : 1); CFG_END
// NO -> CPT -> FO -> NO
CFG_CMD(cmd_sync_baro) data.sync_baro = data.sync_baro == 1 ? 2 : data.sync_baro == 2 ? 0 : 1; xs(D_simc_t154cfg_sync_baro, data.sync_baro); CFG_END
CFG_CMD(cmd_sync_lights) data.sync_lights = data.sync_lights == 1 ? 2 : data.sync_lights == 2 ? 0 : 1; xs(D_simc_t154cfg_sync_lights, data.sync_lights); CFG_END
CFG_CMD(cmd_slow_vario) data.slow = !data.slow; xs(D_simc_t154cfg_slow_vario, data.slow); CFG_END
CFG_CMD(cmd_ear_effect) data.ear = !data.ear; xs(D_simc_t154cfg_ear_effect, data.ear); CFG_END
CFG_CMD(cmd_brake_heat) data.brake = !data.brake; xs(D_simc_t154cfg_brake_heat, data.brake); CFG_END
CFG_CMD(cmd_ppd_icing) data.ppd = !data.ppd; xs(D_simc_t154cfg_ppd_icing, data.ppd); CFG_END
CFG_CMD(cmd_door_icing) data.door = !data.door; xs(D_simc_t154cfg_door_icing, data.door); CFG_END
CFG_CMD(cmd_apu_heat) data.apu = !data.apu; xs(D_simc_t154cfg_apu_heat_start, data.apu); CFG_END
CFG_CMD(cmd_walk_icons) data.walk = !data.walk; xs(D_simc_t154cfg_walk_icons, data.walk); CFG_END
#undef CFG_CMD
#undef CFG_END
void cmd_kontur(int phase, double) {   // v2 cockpit only (xp154 2026-11-15)
  if (phase != 0 || !data_ok) return;
  if (sim("sim/flightmodel/failures/onground_all") > 0) {
    kontur_v2();
    xs(D_simc_b2_kontur_90th, 1);
    xs(D_simc_b2_kontur_70th, 1);
    xs(D_simc_b2_kontur_pa_off, 1);
    push_sim_config();
  }
}
void cmd_save(int phase, double) {   // X-Plane: T154_config.dat in the livery folder; MSFS: work/t154cfg.txt (GitHub #8)
  if (phase != 0 || !data_ok) return;
  FILE *f = efb::open_work("t154cfg.txt", "w");
  if (!f) { log("t154cfg: cannot write t154cfg.txt"); return; }
  fprintf(f, "ground=%d\nautoladder=%d\nantenna=%d\nsync_baro=%d\nsync_lights=%d\near=%d\nslow=%d\nbrake=%d\nppd=%d\ndoor=%d\napu=%d\nwalk=%d\n",
          data.ground, data.autoladder, data.antenna, data.sync_baro, data.sync_lights, data.ear, data.slow, data.brake, data.ppd,
          data.door, data.apu, data.walk);
  fclose(f);
  log("t154cfg: aircraft options saved");
}

// ---- callbacks ----
void chunk() {
  data = DEF;
  data_ok = true;
  str = S_EMPTY;
  set_sim_config = livery_known = false;
  liv_chk_frames = 0;
  set_loaded_configs();
  struct { const char *n; XCmd f; } T[] = {
      {"t154cfg/changesynclights", cmd_sync_lights}, {"t154cfg/changesyncbaro", cmd_sync_baro},
      {"t154cfg/changetech", cmd_gtech}, {"t154cfg/changeautoladder", cmd_autoladder},
      {"t154cfg/changeantenna", cmd_antenna}, {"t154cfg/slow_vario", cmd_slow_vario},
      {"t154cfg/ear_effect", cmd_ear_effect}, {"t154cfg/brake_heat", cmd_brake_heat},
      {"t154cfg/ppd_icing", cmd_ppd_icing}, {"t154cfg/door_icing", cmd_door_icing},
      {"t154cfg/apu_start_heat", cmd_apu_heat}, {"t154cfg/walk_icons", cmd_walk_icons},
      {"t154cfg/savecfg", cmd_save}, {"t154cfg/kontur_onoff", cmd_kontur},
  };
  for (auto &t : T) xcmd_name(t.n, t.f);
}
void flight_start() {
  put_str(S_NULL);
  xs(D_simc_t154cfg_newsimconfig, 1);
  run_after_time(aircraft_sim_config, 1);
}
void after_physics() {
  if (xg(D_b2_kontur_on) != 0) xs(D_b2_kontur_on, 0);
  if (xg(D_simc_b2_kontur_off) != 1) xs(D_simc_b2_kontur_off, 1);
  if (!has_sim_config()) return;
  liv_chk_frames = liv_chk_frames - 1;
  if (liv_chk_frames <= 0) {
    liv_chk_frames = 30;
    if (!livery_known) livery_change();
  }
  // lights_sync (the pkp_set pair does not exist)
  const double sl = xg(D_simc_t154cfg_sync_lights);
  if (sl == 1) {
    const double v = xg(D_lights_left_panel_int_set);
    xs(D_lights_mid_left_panel_int_set, v); xs(D_lights_right_panel_int_set, v); xs(D_lights_mid_right_panel_int_set, v);
  } else if (sl == 2) {
    const double v = xg(D_lights_right_panel_int_set);
    xs(D_lights_mid_left_panel_int_set, v); xs(D_lights_mid_right_panel_int_set, v); xs(D_lights_left_panel_int_set, v);
  }
  // baro_sync
  const double sb = xg(D_simc_t154cfg_sync_baro);
  if (sb == 1) {
    xs(D_gauges_alt_vd15_pressure_right, xg(D_gauges_alt_vd15_pressure_left));
    xs(D_gauges_alt_vd15_pressure_eng, xg(D_gauges_alt_vd15_pressure_left));
    xs(D_gauges_alt_vbe_press_right, xg(D_gauges_alt_vbe_press_left));
  } else if (sb == 2) {
    xs(D_gauges_alt_vd15_pressure_left, xg(D_gauges_alt_vd15_pressure_right));
    xs(D_gauges_alt_vd15_pressure_eng, xg(D_gauges_alt_vd15_pressure_right));
    xs(D_gauges_alt_vbe_press_left, xg(D_gauges_alt_vbe_press_right));
    xs(D_gauges_alt_uvid_pressure_knob, xg(D_gauges_alt_vbe_press_right));
  }
  // antenna / autoladder
  if (xg(D_simc_t154cfg_hide_antenna) < 1 && xg(D_payload_cargo_1) < 5500) xs(D_payload_cargo_1, 5500);
  if (xg(D_simc_t154cfg_hide_autoladder) < 1 && xg(D_payload_various) < 400) xs(D_payload_various, 400);
}

}  // namespace
T154_XT_SCRIPT(config, "T154.config", P_W_CONFIG, chunk, nullptr, flight_start, after_physics)
}  // namespace xt
}  // namespace t154
