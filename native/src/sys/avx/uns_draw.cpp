// Tu-154M native, AVX: port of the logic of xp154 main_panel/uns1/uns_draw.lua - the CDU screen as a View (24 x 11
// character grid + vector extras) that GFX draws (draw_cdu_screen without the sasl.gl calls): power-up self test,
// X FILL screen, the page, its title row, [M] box, MSG annunciator, scratch / error line. The ND / VSD drawing of
// uns_draw.lua (draw_nd / draw_vsd) has no caller in xp154; GFX draws maps from the FPL / LN / VN state.
#include "uns_pg.h"

namespace t154 {
namespace avx {
namespace uns {

// MSG annunciator: flashes slowly while a message is unread; 3 s cycle, on 2.2 s / off 0.8 s (user 2026-11-11)
bool msg_flashing() { for (int i = 0; i < CUR->nmsgs; i++) if (CUR->msgs[i].new_) return true; return false; }
bool msg_blink_on() { return std::fmod(os_clock(), 3.0) < 2.2; }

const char *nav_status_short() {
  if (LN.mode == "HOLD") return "HOLDING";
  if (LN.mode == "HDG") return F("HDG %03d", (int)std::floor(nz(LN.hdg_sel)));
  if (LN.dr) return "UNLINKED";
  if (LN.appr == 2) return "APPR";
  if (VN.active) return "VNAV PATH";
  return nullptr;
}

void build_cdu_view(View &v) {
  v.clear();
  if (!PWR.on) return;
  v.on = true;
  // 1002 DISPLAY window: the whole display shifted up / down by up to half a character
  if (SW_NEW() && has(SETTINGS.disp_off)) v.disp_off = (float)SETTINGS.disp_off;
  // software load / restart / 1002 self test / static test (uns_sw.lua)
  if (sw_draw_screen(v)) return;
  if (PWR.boot_t < 3) {
    V_put(v, 1, 9, "UNS - 1", C_G);
    V_put(v, 2, 1, F("TUPOLEV TU-154%s", sw_acft()), C_G); V_put(v, 2, 22, "154", C_G);
    static const char *items[6] = {"CPU", "RAM", "DATABASE BANK 1", "CONFIG MODULE", "AUXILIARY", "ARINC"};
    for (int i = 1; i <= 6; i++) {
      V_put(v, 4 + i, 2, items[i - 1], C_G);
      if (PWR.boot_t > 0.4 * i) V_put(v, 4 + i, 19, "PASS", C_G);
    }
    return;
  }
  if (fms_xfr_active()) {
    // X FILL RECEIVE IN PROGRESS (manual 5-8): the two units (sending left, receiving right), the message blinking below
    v.lab[0] = F("FMS%d", fms_xfr_from()); v.lab[1] = F("FMS%d", FMS_ID ? FMS_ID : 1);
    V_put(v, 1, 10, "X FILL", C_C);
    if (std::fmod(os_clock(), 1.0) < 0.62) { V_put(v, 9, 6, "X FILL RECEIVE", C_Y); V_put(v, 10, 7, "IN PROGRESS", C_Y); }
    V_put(v, 11, 7, F("FROM %s", v.lab[0].c()), C_W, true);
    v.special = VS_XFILL_UNITS;
    return;
  }
  const Page *p = page_find(UI.page.c());
  if (!p) return;
  v.n = p->n ? p->n() : 1;
  v.title = UI.page.c();
  p->build(v, UI.sub);
  if (UI.sub > v.n) UI.sub = v.n;
  sw_post_build(v, p);
  if (UI.dim_inset) sw_dim_build(v);
  fms_relabel(v);   // FMS2: own sensors / the other FMS numbered from its side
  bool msgs = msg_new_count() > 0;
  if (!UI.err.empty()) v.err = fms_label(UI.err.c());
  if (sw_title(v, p, msgs, msg_flashing() && !msg_blink_on())) return;
  // title row
  if (!v.notitle) {
    int sub = v.sub_override ? v.sub_override : UI.sub;
    const char *full = (v.n >= 1 && !v.nopage) ? F("%s  %d/%d", v.title.c(), sub, v.n) : v.title.c();
    int c = (24 - slen(full)) / 2 + 1;
    V_put(v, 1, c < 1 ? 1 : c, full, v.title_col ? v.title_col : C_C);
  }
  if (p->menu || p->menu_fn) { int c = msgs ? 19 : 23; V_put(v, 1, c, "M", C_G); v.mbox = c; }
  // MSG: flashes slowly while a message is unread, the off phase dim
  if (msgs) V_put(v, 1, 22, "MSG", (!msg_flashing() || msg_blink_on()) ? C_Y : C_DIMY);
  if (v.mbox) {
    double c = v.mbox;
    V_line(v, c - 0.9, 0.15, c - 0.1, 0.15, C_G, 1.5); V_line(v, c - 0.1, 0.15, c - 0.1, 0.9, C_G, 1.5);
    V_line(v, c - 0.1, 0.9, c - 0.9, 0.9, C_G, 1.5); V_line(v, c - 0.9, 0.9, c - 0.9, 0.15, C_G, 1.5);
  }
}

}  // namespace uns
}  // namespace avx
}  // namespace t154
