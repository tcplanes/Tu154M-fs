// Tu-154M native, AVX: port of xp154 main_panel/uns1/uns_tune.lua - TUNE page (UNS-1K manual 2-26..2-28, Frequency
// Management), COM radios only, 8.33 kHz channel spacing. Drives the COM1 / COM2 active frequencies. Radio 1 left,
// radio 2 right, control window: selected radio, active frequency (ACT when the radio reports it), RCL line, four presets.
// ENTER with nothing keyed moves the cursor down the presets and back to the active field; a frequency (13565 ->
// 135.650, 118 -> 118.000) or a preset number 1-4 may be keyed; a new active frequency moves the old one to RCL.
#include "uns_pg.h"
#include <cstdlib>
namespace t154 { namespace misc { namespace radio_msfs { double com_name_unit(int unit, double real_khz); double com_real(double name_khz); void com_tuned(int unit, double name_khz); } } }

namespace t154 {
namespace avx {
namespace uns {

// 118.000 .. 136.990; the last two kHz digits name a 25 kHz frequency (00 25 50 75) or one of its 8.33 channels
bool tune_valid(int khz) {
  if (khz < 118000 || khz > 136990) return false;
  switch (khz % 100) { case 0: case 5: case 10: case 15: case 25: case 30: case 35: case 40: case 50: case 55: case 60: case 65: case 75: case 80: case 85: case 90: return true; }
  return false;
}
// keyed text -> channel in kHz (0 = invalid). Decimal point placed automatically; six digits = the full 8.33 channel;
// a 25 kHz short form 12152 / 12157 -> 121.525 / .575
int tune_parse(const char *b) {
  int khz = 0;
  const char *dot = std::strchr(b, '.');
  if (dot) {
    if (dot - b != 3) return 0;
    for (int i = 0; i < 3; i++) if (b[i] < '0' || b[i] > '9') return 0;
    const char *fr = dot + 1; int lf = slen(fr);
    for (int i = 0; i < lf; i++) if (fr[i] < '0' || fr[i] > '9') return 0;
    if (lf > 3) return 0;
    char f[4] = "000"; for (int i = 0; i < lf; i++) f[i] = fr[i];
    // Lua: (f .. "000"):sub(1, 3) then f:sub(3, 3) == "" never true -> always 3 digits
    khz = ((b[0] - '0') * 100 + (b[1] - '0') * 10 + (b[2] - '0')) * 1000 + std::atoi(f);
    if (lf == 2 && (fr[1] == '2' || fr[1] == '7')) khz += 5;   // 121.52 -> 121.525
  } else {
    int l = slen(b);
    if (!is_digits(b) || l < 3 || l > 6) return 0;
    char s[8]; std::snprintf(s, sizeof s, "%s", b);
    if (l == 5 && (s[4] == '2' || s[4] == '7')) { s[5] = '5'; s[6] = 0; l = 6; }
    char t[8] = "000000"; for (int i = 0; i < l && i < 6; i++) t[i] = s[i];
    khz = std::atoi(t);
  }
  return tune_valid(khz) ? khz : 0;
}
const char *tune_fmt(int khz) {
  if (khz <= 0 || !tune_valid(khz)) return "---.---";
  return F("%03d.%03d", khz / 1000, khz % 1000);
}
static const char *COM_DREF[2] = {"sim/cockpit2/radios/actuators/com1_frequency_hz_833", "sim/cockpit2/radios/actuators/com2_frequency_hz_833"};
static int act_get(int r) { return (int)std::floor(misc::radio_msfs::com_name_unit(r - 1, sim(COM_DREF[r - 1])) + 0.5); }   // channel name
static void act_set(int r, int khz) {
  int old = act_get(r);
  if (old != khz && tune_valid(old)) SETTINGS.tune_rcl[r - 1] = old;
  misc::radio_msfs::com_tuned(r - 1, khz);
  sim_set(COM_DREF[r - 1], khz);   // MSFS 8.33 radios work with channel names (xPilot / VATSIM)
  // Kontur radio: the radio script copies its own VHF-2 / VHF-3 frequency into COM2 every frame; tune it as well
  if (r == 2 && get(D_b2_kontur_on) == 1) {
    bool v2 = get(D_simc_radios_vhf2_3_switch) == 0;
    set(v2 ? D_simc_radios_vhfnew_2_mhz : D_simc_radios_vhfnew_3_mhz, khz / 1000);
    set(v2 ? D_simc_radios_vhfnew_2_khz : D_simc_radios_vhfnew_3_khz, khz % 1000);
  }
  XT.tune.pend = khz;   // ACT blanked until the radio reports the new frequency
  SETTINGS.tune_last = r;
  save_request();
  dlog(1, "TUNE COM%d %s (RCL %s)", r, tune_fmt(khz), tune_fmt(SETTINGS.tune_rcl[r - 1]));
}
static int entry(const char *b) {
  if (slen(b) == 1 && b[0] >= '1' && b[0] <= '4') return SETTINGS.tune_pre[XT.tune.radio - 1][b[0] - '1'];
  return tune_parse(b);
}
static void tune_open() {
  XT.tune.radio = SETTINGS.tune_last == 1 || SETTINGS.tune_last == 2 ? SETTINGS.tune_last : (XT.tune.radio ? XT.tune.radio : 1);
  set_cursor("act");
}
static void tune_build(View &v, int) {
  v.title = "TUNE"; v.nopage = true;
  Tune &t = XT.tune; int r = t.radio;
  if (!t.next_cur.empty()) { UI.cur = t.next_cur.c(); UI.buf = ""; t.next_cur = ""; }
  PL(v, 3, "COM1", r == 1 ? C_C : C_W);
  PR(v, 3, "COM2", r == 2 ? C_C : C_W);
  V_line(v, 6.3, 1.15, 6.3, 11.0, C_W, 1.2); V_line(v, 18.7, 1.15, 18.7, 11.0, C_W, 1.2);
  TC(v, 2, F("COM %d", r), C_W, true);
  int act = act_get(r);
  if (t.pend && act == t.pend) t.pend = 0;
  bool editing = cur_is("act") && !UI.buf.empty();
  FLD(v, 3, 8, tune_fmt(act), C_G, "act", 7);
  if (!editing && !t.pend) T(v, 3, 16, "ACT", C_G, true);
  PL(v, 5, "RCL"); T(v, 5, 8, tune_fmt(SETTINGS.tune_rcl[r - 1]), C_G);
  LB(v, 6, 8, "PRESET");
  for (int i = 1; i <= 4; i++) {
    int row = 6 + i;
    T(v, row, 16, F("%d", i), C_W, true);
    FLD(v, row, 8, tune_fmt(SETTINGS.tune_pre[r - 1][i - 1]), C_G, F("p%d", i), 7);
  }
}
static void tune_lsk(char s, int r, int) {
  if (r == 1) { XT.tune.radio = s == 'L' ? 1 : 2; SETTINGS.tune_last = XT.tune.radio; save_request(); set_cursor("act"); }
  else if (s == 'L' && r == 2) {   // RCL swaps the recall and the active frequency
    int rc = SETTINGS.tune_rcl[XT.tune.radio - 1];
    if (rc && tune_valid(rc)) act_set(XT.tune.radio, rc); else flash("INVALID ENTRY");
    set_cursor("act");
  }
}
static int tune_fields(const char *id, int op, const char *b, const char **err) {
  bool act = streq(id, "act"), p = id[0] == 'p' && id[1] >= '1' && id[1] <= '4' && !id[2];
  if (op == FE_HAS) return act || p;
  if (!(act || p) || op == FE_PM) return -1;
  Tune &t = XT.tune;
  if (act) {
    if (!*b) { t.next_cur = "p1"; return 1; }
    int k = entry(b); if (!k) { *err = "INVALID ENTRY"; return 0; }
    act_set(t.radio, k); t.next_cur = "act"; return 1;
  }
  int i = id[1] - '0';
  const char *nxt = i < 4 ? F("p%d", i + 1) : "act";
  if (!*b) { t.next_cur = nxt; return 1; }
  int k = entry(b); if (!k) { *err = "INVALID ENTRY"; return 0; }
  SETTINGS.tune_pre[t.radio - 1][i - 1] = k; save_request(); t.next_cur = nxt; return 1;
}
static const Page P_TUNE = {"TUNE", nullptr, tune_build, tune_lsk, tune_open, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, tune_fields};
void tune_register() { pages_register(&P_TUNE); }

}  // namespace uns
}  // namespace avx
}  // namespace t154
