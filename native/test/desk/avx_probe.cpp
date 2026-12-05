// TEST stream (asked by AVX 02/12): SC.avx() for the desk scenarios -> a Lua table with the AVX screen / FMS state that
// has no dataref (uns_cdu_view, fms_inst, mfd_screen, nvu_screen, tcas_screen, taws_screen). Native side only.
// Nav data is private: only states, counts, page titles and error lines are exported, never record contents.
#include <cstring>
#include "../../src/sys/avx/avx_screens.h"
#include "../../src/sys/avx/uns.h"
extern "C" {
#include "../../../host/src/core/lua51/lua.h"
#include "../../../host/src/core/lua51/lauxlib.h"
}

namespace {
void num(lua_State *L, const char *k, double v) { lua_pushnumber(L, v); lua_setfield(L, -2, k); }
void str(lua_State *L, const char *k, const char *v) { lua_pushstring(L, v ? v : ""); lua_setfield(L, -2, k); }
}  // namespace

int sc_avx(lua_State *L) {
  using namespace t154::avx;
  lua_newtable(L);
  for (int u = 1; u <= 2; u++) {
    const uns::Fms &f = uns::fms_inst(u);
    const uns::View &v = uns_cdu_view(u);
    char p[16];
    lua_newtable(L);
    num(L, "on", f.pwr.on); num(L, "has_power", f.pwr.has_power); num(L, "accepted", f.pwr.accepted);
    str(L, "state", f.pwr.state.s); num(L, "pos_valid", f.pos.valid);
    str(L, "ln_mode", f.ln.mode.s); num(L, "to_it", f.ln.to_it); num(L, "ln_valid", f.ln.valid);
    num(L, "fpl_n", f.fpl.n); num(L, "has_orig", f.fpl.has_orig); num(L, "has_dest", f.fpl.has_dest);
    num(L, "view_on", v.on); str(L, "title", v.title.s); str(L, "err", v.err.s);
    snprintf(p, sizeof p, "fms%d", u);
    lua_setfield(L, -2, p);
  }
  const MfdScreen &m = mfd_screen();
  num(L, "mfd_fms_ok", m.fms_ok); num(L, "mfd_legs", m.n_legs); num(L, "mfd_range", m.range_nm);
  const NvuScreen &n = nvu_screen();
  num(L, "nvu_legs", n.n_legs); num(L, "nvu_marks", n.n_marks);
  const TawsScreen &t = taws_screen();
  num(L, "taws_test", t.test_work); str(L, "taws_test_msg", t.test_msg);
  const TcasScreen &c = tcas_screen();
  num(L, "tcas_pwr_l", c.gau[0].tcas_power); num(L, "tcas_mode_l", c.gau[0].mode_show); num(L, "tcas_level_l", c.gau[0].level);
  num(L, "tcas_pwr_r", c.gau[1].tcas_power); num(L, "tcas_mode_r", c.gau[1].mode_show);
  return 1;
}
