// Tu-154M native, stream SND: sounds that xp154 plays inside the SYSTEM modules. Their native ports (ELEC, ENG, FUEL,
// APU, START, FIRE, KSKV, ANTIICE, MSRP, ABSU, INST, OVERHEAD ...) keep the logic only and leave every playSample to
// SND (see their header comments). Before 03/12 SND did not play them: no engineer / overhead / ABSU panel clicks and
// no inverter hum in MSFS (user flight report 03/12).
//  1. generated rows (tools/clicks_gen.js -> panel_clicks.gen.cpp): xp154 check_controls() style "if the switch values
//     changed then playSample" -> the row's datarefs are compared with the previous frame (kinds in panel_clicks.h).
//  2. ELEC event hooks (electric/elec_snd.h): VU-6 inverters (start shot, run loop, PO-4500 / PT-1000 inverter hum
//     loops), GPU start / run / stop, PPO contactor, electric panel + light panel clicks, battery contactors.
//  3. command clicks: KAV-485 keys (kav485.lua cmd() handlers) and the KAV weather radar keys (wxr_kav.lua).
//  4. VBE altimeter alarm (inst_display.h alarm_play / alarm_stop) and the ACHS-1 clock tick loop (achs1.lua).
// Head-position gains (inn_balance) do not apply: MSFS places the package sounds itself.
// update(): fixed tables, handles bound at init, no allocation, no lookups by name.
#include "../../core/t154.h"
#include "snd.h"
#include "panel_clicks.h"
#include "../electric/elec_snd.h"
#include "../inst/inst_display.h"
#include <cmath>
#include <cstring>
#include <cstdio>
#include <cstdlib>

namespace t154 {
namespace snd {
namespace clicks {

// ---- 1. generated rows ----
struct RRef { bool sim; int id; SimH h; };
static const int MAXR = 128;
static RRef gRef[MAXR][CK_MAXREF];
static double gPrev[MAXR][CK_MAXREF];
static int gN[MAXR], gH[MAXR];
static int gRows = 0;
static bool gPrimed = false;

static bool gDbg;
static RRef bind(const char *name) {
  RRef r{false, -1, 0};
  bool sim = !std::strncmp(name, "sim/", 4) && std::strncmp(name, "sim/custom/", 11) != 0;
  if (!sim) { r.id = dyn(name, 'f'); return r; }
  char base[200];
  int idx = -1;
  std::snprintf(base, sizeof base, "%s", name);
  char *b = std::strchr(base, '[');
  if (b) { idx = std::atoi(b + 1); *b = 0; }
  r.sim = true;
  r.h = sim_h(base, idx);
  return r;
}
static double rv(const RRef &r) { return r.sim ? sim(r.h) : (r.id >= 0 ? get((D)r.id) : 0); }

static int load_cs(const char *rel) {
  char p[200];
  std::snprintf(p, sizeof p, "Custom Sounds/%s", rel);
  return load(p);
}

static void rows_init() {
  gRows = kClickRowN < MAXR ? kClickRowN : MAXR;
  for (int i = 0; i < gRows; i++) {
    const ClickRow &r = kClickRows[i];
    gH[i] = load_cs(r.sample);
    int n = 0;
    while (n < CK_MAXREF && r.refs[n]) { gRef[i][n] = bind(r.refs[n]); n++; }
    gN[i] = n;
  }
  gPrimed = false;
#ifndef _MSFS_WASM
  gDbg = std::getenv("T154_SND_DBG") != nullptr;
#endif
}

static bool fires(int kind, const double *prev, const double *cur, int n) {
  double sp = 0, sc = 0;
  bool to1 = false, from1 = false, zero = false, any = false;
  for (int k = 0; k < n; k++) {
    sp += prev[k]; sc += cur[k];
    if (cur[k] != prev[k]) {
      any = true;
      if (cur[k] == 1) to1 = true;
      if (prev[k] == 1) from1 = true;
      if ((cur[k] == 0 && prev[k] > 0) || (cur[k] > 0 && prev[k] == 0)) zero = true;
    }
  }
  switch (kind) {
    case 0: return sc != sp;
    case 1: return sc > sp;
    case 2: return sc < sp;
    case 3: return to1;
    case 4: return from1;
    case 5: return zero;
    case 6: return to1 || (from1 && any);
    case 7: return sc != sp && !(to1 || from1);
  }
  return false;
}

static void rows_update() {
  double cur[CK_MAXREF];
  for (int i = 0; i < gRows; i++) {
    const int n = gN[i];
    for (int k = 0; k < n; k++) cur[k] = rv(gRef[i][k]);
    if (gPrimed && fires(kClickRows[i].kind, gPrev[i], cur, n)) {
      play(gH[i]);
      static int fires_n[MAXR];   // desk debug (env T154_SND_DBG): the first fires of each row
      if (gDbg && ++fires_n[i] <= 3)
        for (int k = 0; k < n; k++)
          if (cur[k] != gPrev[i][k]) log("SNDDBG click %s %s %g -> %g", kClickRows[i].src, kClickRows[i].refs[k], gPrev[i][k], cur[k]);
    }
    for (int k = 0; k < n; k++) gPrev[i][k] = cur[k];
  }
  gPrimed = true;
}

// ---- 2. ELEC hooks ----
static int hPpo, hVuStart, hVuRun[3], hInv[3], hGpuStart, hGpuRun, hGpuStop;
static int hRot, hSw, hSw2, hCap, hBatConn, hBatDisc, hLCap, hLSw, hLBtn, hLRot;
static elec::ElecSound gLast;
static double gGpuTimerLast = 0;

static void elec_init() {
  hPpo = load_cs("new_snds/ppo_L.wav");
  hVuStart = load_cs("new_snds/vu6_start_L.wav");
  for (int i = 0; i < 3; i++) {
    hVuRun[i] = load_cs("new_snds/vu6_run_L.wav");
    hInv[i] = load_cs(i < 2 ? "inverters_L.wav" : "inverters_res_L.wav");
    play(hVuRun[i], true); gain(hVuRun[i], 0);   // xp154: loops started at load, silenced with gain 0
    play(hInv[i], true); gain(hInv[i], 0);
  }
  hGpuStart = load_cs("gpu_start_L.wav");
  hGpuRun = load_cs("gpu_run_L.wav");
  hGpuStop = load_cs("gpu_stop_L.wav");
  hRot = load_cs("plastic_switch_L.wav");
  hSw = load_cs("metal_switch_L.wav");
  hSw2 = load_cs("metal_switch2_L.wav");
  hCap = load_cs("cap_L.wav");
  hBatConn = load_cs("new_snds/bat_conn_L.wav");
  hBatDisc = load_cs("new_snds/bat_disc_L.wav");
  hLCap = load_cs("cap_L.wav");
  hLSw = load_cs("metal_switch_L.wav");
  hLBtn = load_cs("plastic_btn_L.wav");
  hLRot = load_cs("rot_click_big_L.wav");
  gLast = elec::g_snd;
  gGpuTimerLast = elec::g_snd.gpu_work_timer;
}

static void edge(uint32_t now, uint32_t &last, int h) { if (now != last) { play(h); last = now; } }

static void elec_update() {
  const elec::ElecSound &s = elec::g_snd;
  for (int i = 0; i < 3; i++) {
    edge(s.ppo[i], gLast.ppo[i], hPpo);
    edge(s.vu_start[i], gLast.vu_start[i], hVuStart);
    // bus27_logic: run loop while the VU works once its start sample is over (and while it spins down)
    bool run = (s.vu_work[i] && !playing(hVuStart)) || (!s.vu_work[i] && s.invert_counter[i] > 0);
    gain(hVuRun[i], run ? 1000 * std::fmax(0.05, s.invert_counter[i]) : 0);
    // PO-4500 / PT-1000 inverter hum: gain inv_gain (0..1) x 300 in xp154
    gain(hInv[i], s.inv_gain[i] * 300);
  }
  // gpu_logic: start while spinning up with the GPU present, run at work_timer 1, stop while spinning down
  const double wt = s.gpu_work_timer;
  if (wt > 0 && wt < 1 && s.gpu_present == 1 && !playing(hGpuStart) && wt > gGpuTimerLast) { play(hGpuStart); stop(hGpuRun); }
  else if (wt >= 1 && !playing(hGpuRun)) play(hGpuRun, true);
  else if (wt > 0 && wt < 1 && s.gpu_present == 0 && !playing(hGpuStop) && wt < gGpuTimerLast) { play(hGpuStop); stop(hGpuRun); }
  if (wt <= 0) stop(hGpuRun);
  gGpuTimerLast = wt;
  edge(s.panel_rotary, gLast.panel_rotary, hRot);
  edge(s.panel_switch, gLast.panel_switch, hSw);
  edge(s.panel_switch2, gLast.panel_switch2, hSw2);
  edge(s.panel_cap, gLast.panel_cap, hCap);
  edge(s.bat_conn, gLast.bat_conn, hBatConn);
  edge(s.bat_disc, gLast.bat_disc, hBatDisc);
  for (int p = 0; p < 9; p++) {
    edge(s.light_cap[p], gLast.light_cap[p], hLCap);
    edge(s.light_switch[p], gLast.light_switch[p], hLSw);
    edge(s.light_button[p], gLast.light_button[p], hLBtn);
    edge(s.light_rotary[p], gLast.light_rotary[p], hLRot);
  }
}

// ---- 3. command clicks (KAV-485, KAV weather radar) ----
static int hKav, hWxr;
static void kav_click(Phase ph, void *) { if (ph == BEGIN) play(hKav); }
static void wxr_click(Phase ph, void *ud) {   // wxr_kav.lua: phase 0 and (any or kav_mode == 1)
  if (ph == BEGIN && (ud || get(D_anim_kav_mode) == 1)) play(hWxr);
}
static void cmd_init() {
  hKav = load_cs("metal_switch.wav");
  hWxr = load_cs("metal_switch.wav");
  static const char *kKav[] = {"baro_push", "unit", "sel_pull", "alt_key", "vs_key"};
  char n[96];
  for (const char *k : kKav) { std::snprintf(n, sizeof n, "tu154b2/custom/kav/%s", k); on_command_name(n, kav_click); }
  static const char *kWxr[] = {"mode_up", "mode_dn", "range_up", "range_dn", "tilt_up", "tilt_dn", "gain_up", "gain_dn",
                               "brt_up", "brt_dn", "stab", "stab_on", "stab_off", "wx", "wxa", "map", "nav",
                               "trk_left", "trk_right"};
  for (const char *k : kWxr) { std::snprintf(n, sizeof n, "tu154b2/custom/wxr/%s", k); on_command_name(n, wxr_click); }
  static int any = 1;
  on_command_name("tu154b2/custom/wxr/model_cycle", wxr_click, &any);
}

// ---- 4. VBE altimeter alarm, ACHS-1 clock tick ----
static int hVbe, hTick, gVbePlay[2], gVbeStop[2];
static SimH hExt;
static void misc_init() {
  hVbe = load_cs("vbe_alarm.wav");
  hTick = load_cs("acs_tik_tik_L.wav");
  play(hTick, true); gain(hTick, 0);
  hExt = sim_h("sim/graphics/view/view_is_external");
  for (int n = 0; n < 2; n++) { gVbePlay[n] = inst::vbe_display(n).alarm_play; gVbeStop[n] = inst::vbe_display(n).alarm_stop; }
}
static void misc_update() {
  for (int n = 0; n < 2; n++) {
    const inst::VbeDisplay &d = inst::vbe_display(n);
    if (d.alarm_play != gVbePlay[n]) { gVbePlay[n] = d.alarm_play; play(hVbe); }
    if (d.alarm_stop != gVbeStop[n]) { gVbeStop[n] = d.alarm_stop; stop(hVbe); }
  }
  // achs1.lua: tick gain = max(panel gains) / 4 while running and not external (gain 250 near a clock)
  gain(hTick, (!sim_paused_held() && sim(hExt) == 0) ? 250 : 0);   // 05/12: not a single dt-0 tick (loop restart)
}

}  // namespace clicks

void panel_clicks_init() { clicks::rows_init(); clicks::elec_init(); clicks::cmd_init(); clicks::misc_init(); }
void panel_clicks_update() { clicks::rows_update(); clicks::elec_update(); clicks::misc_update(); }

}  // namespace snd
}  // namespace t154
