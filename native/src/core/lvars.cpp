// Tu-154M native - cockpit L:var exchange (contract/ckpt_drefs.csv) + command dispatch (CORE stream).
// Click protocol of the MSFS cockpit model (unchanged from the Lua build, host/lua/host/lvar_bus.lua):
//  - dataref rows rw=w / rw: the model writes the L:var; a change is adopted into the dataref (clamped to min / max).
//    Momentary dataref buttons: the model writes 1 on press and RELEASE_MARK (-77) on release (only while it reads > 0);
//    an unseen press (release mark with no press seen) is 1 now and 0 after MINH frames.
//  - command rows "hold": 1 = pressed, -1 = released (a press + release between two frames arrives as -1 only),
//    0 = released (keyboard / old XML). BEGIN on press, CONTINUE while held, END on release (at least MINH frames after
//    BEGIN). The core clears -1 to 0 once consumed.
//  - command rows "once": the L:var counts presses; each one = BEGIN + END; the core resets it to 0.
//  - readable rows: the dataref value is written to the L:var when it changed (change only).
#include "core_int.h"
#include "sc_hooks.h"
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

namespace t154 {

static const int MINH = 2;             // frames (the Lua build needed 6 for its 10 Hz lanes; native runs every frame)
static const double RELEASE_MARK = -77;
static const int ONCE_MAX = 16;
static long gFrame = 0;

struct Lv {                             // one cockpit L:var
  int id;                               // platform L:var id
  double last;                          // last value seen / written (shared by adopt and push)
  bool init;
};
struct Adopt { int lv; double *p; double min, max; int relAt; int t0; const LvRow *row; };
struct Pub { int lv; double *p; };
struct SimIo { int lv; const char *name; int idx; double min, max; const char *lvar; };   // kind=sim rows (L:T154W_*)
struct CmdIn { int lv; std::string name; bool hold; int state, t0; bool relNext; const char *lvar; double seen; };

static std::vector<Lv> gL;
static std::unordered_map<std::string, int> gLvByName;
static std::vector<Adopt> gAdopt;
static std::vector<Pub> gPub;
static std::vector<CmdIn> gCmdIn;
static std::vector<SimIo> gSimIn, gSimPub;

static int lv_index(const char *name) {
  auto it = gLvByName.find(name);
  if (it != gLvByName.end()) return it->second;
  Lv l; l.id = plat::lvar_id(name); l.last = 0; l.init = false;
  gL.push_back(l);
  int i = (int)gL.size() - 1;
  gLvByName.emplace(name, i);
  return i;
}
static void lv_write(int i, double v) { gL[i].last = v; gL[i].init = true; plat::lvar_set(gL[i].id, v); }

// ---- commands -----------------------------------------------------------------------------------------------------
struct CmdRec { std::vector<std::pair<CmdFn, void *>> fns; bool active = false; bool held = false; double *state = nullptr; };
static std::unordered_map<std::string, CmdRec> &cmds() { static std::unordered_map<std::string, CmdRec> m; return m; }
static CmdRec &cmd_rec(const std::string &name) {
  CmdRec &r = cmds()[name];
  if (!r.state) r.state = slot_of(("CMND=" + name).c_str(), -1);   // XTLua-style command state (cockpit CMND= rows)
  return r;
}
void (*g_cmd_observer)(const char *name, Phase ph) = nullptr;   // TEST-2 (test only)
void on_command(C id, CmdFn fn, void *ud) { if (id < C_COUNT) cmd_rec(kC[id]).fns.push_back({fn, ud}); }
void on_command_name(const char *name, CmdFn fn, void *ud) { cmd_rec(name).fns.push_back({fn, ud}); }   // CLICKS-2
void on_sim_command(const char *xp, CmdFn fn, void *ud) { cmd_rec(xp).fns.push_back({fn, ud}); }
bool cmd_known(const char *name) { auto it = cmds().find(name); return it != cmds().end() && !it->second.fns.empty(); }
// KEYS 03/12: every command with a native handler (key bindings catalogue; systems thread, after sys init)
void cmd_each(void (*fn)(const char *name, void *ud), void *ud) {
  for (auto &kv : cmds()) if (!kv.second.fns.empty()) fn(kv.first.c_str(), ud);
}

static const SimCmd *sim_cmd(const char *name) {
  for (int i = 0; i < kSimCmdN; i++) if (!strcmp(kSimCmd[i].name, name)) return &kSimCmd[i];
  return nullptr;
}
// X-Plane's own action for a sim/... command = the MSFS K: event of the map (CLICKS-4: xp154 handlers returning 1 call it)
void run_sim_default(const char *xp, Phase ph) {
  const SimCmd *c = sim_cmd(xp);
  char code[160];
  if (c) {
    if (ph == BEGIN && c->k) { snprintf(code, sizeof code, "%.9g (>K:%s)", c->v, c->k); plat::calc(code); }
    if (ph == END && c->ke) { snprintf(code, sizeof code, "%.9g (>K:%s)", c->ve, c->ke); plat::calc(code); }
    return;
  }
  static std::unordered_map<std::string, bool> warned;
  if (!warned[xp]) { warned[xp] = true; log("native: no MSFS mapping for sim command %s", xp); }
}
void cmd_run_name(const char *name, Phase ph) {
  if (g_cmd_observer) g_cmd_observer(name, ph);
  CmdRec &r = cmd_rec(name);
  if (ph == BEGIN) { r.active = true; *r.state = 1; }
  for (auto &f : r.fns) f.first(ph, f.second);
  if (ph == END) { r.active = false; *r.state = 0; }
  if (r.fns.empty() && !strncmp(name, "sim/", 4)) run_sim_default(name, ph);
}
static void run_held(const char *name, Phase ph) {
  CmdRec &r = cmd_rec(name);
  r.held = (ph == BEGIN) ? true : (ph == END ? false : r.held);
  cmd_run_name(name, ph);
}
void run_command(C id, Phase ph) { if (id < C_COUNT) run_held(kC[id], ph); }
void run_command_name(const char *name, Phase ph) { run_held(name, ph); }
void run_sim_command(const char *xp, Phase ph) { run_held(xp, ph); }   // native handlers, else the K: default
void cmd_frame() {   // commands held by code (run_command BEGIN without END): CONTINUE every frame
  for (auto &kv : cmds()) if (kv.second.held && kv.second.active) for (auto &f : kv.second.fns) f.first(CONTINUE, f.second);
}

// ---- table -------------------------------------------------------------------------------------------------------
void lv_init() {
  for (int j = 0; j < kLvN; j++) {
    const LvRow &r = kLv[j];
    if (!r.lvar || !*r.lvar) continue;
    int i = lv_index(r.lvar);
    if (r.kind == LV_CMD_HOLD || r.kind == LV_CMD_ONCE) {
      CmdIn c; c.lv = i; c.name = r.name; c.hold = r.kind == LV_CMD_HOLD; c.state = 0; c.t0 = 0; c.relNext = false;
      c.lvar = r.lvar; c.seen = 0;
      cmd_rec(c.name);
      gCmdIn.push_back(c);
      continue;
    }
    if (r.kind == LV_SIM) {   // TEST-1: cockpit writes of X-Plane sim datarefs -> sim_set; reads <- sim()
      if (r.flags & LV_W) gSimIn.push_back({i, r.name, r.idx, r.min, r.max, r.lvar});
      if (r.flags & LV_R) gSimPub.push_back({i, r.name, r.idx, r.min, r.max, r.lvar});
      continue;
    }
    if (r.kind != LV_DREF) continue;
    double *p = slot_of(r.name, r.idx);
    if (r.flags & LV_W) gAdopt.push_back({i, p, r.min, r.max, -1, -1, &r});
    if (r.flags & LV_R) gPub.push_back({i, p});
  }
  // first frame: publish every readable value (the model starts from the xp154 defaults)
  for (auto &p : gPub) lv_write(p.lv, *p.p);
  for (auto &a : gAdopt) if (!gL[a.lv].init) lv_write(a.lv, *a.p);
  for (auto &s : gSimPub) lv_write(s.lv, sim(s.name, s.idx));
  for (auto &s : gSimIn) if (!gL[s.lv].init) lv_write(s.lv, sim(s.name, s.idx));
  log("native: %d L:vars, %d adopted, %d published, %d command inputs", (int)gL.size(), (int)gAdopt.size(), (int)gPub.size(),
      (int)gCmdIn.size());
}

// shared cockpit (sc_hooks.h): a slave forwards cockpit inputs to the host; the host broadcasts cockpit commands
static inline bool hook_in(int kind, const char *name, int idx, const char *lvar, double v) {
  return schook::input && schook::input(kind, name, idx, lvar, v);
}
static inline void cmd_in(const char *name, Phase ph) {
  if (schook::cmd && ph != CONTINUE) schook::cmd(name, (int)ph);
  cmd_run_name(name, ph);
}

void lv_pull() {
  gFrame++;
  if (schook::pre_pull) schook::pre_pull();
  for (auto &a : gAdopt) {
    Lv &l = gL[a.lv];
    double x = plat::lvar_get(l.id);
    if (x != x) x = l.last;
    if (a.relAt >= 0) {                                   // momentary button waiting for its release frame
      if (gFrame >= a.relAt) { a.relAt = -1; *a.p = 0; lv_write(a.lv, 0); }
      continue;
    }
    if (x == RELEASE_MARK) {
      if (hook_in(LV_DREF, a.row->name, a.row->idx, a.row->lvar, x)) { l.last = x; continue; }
      bool pressed = l.last > 0;
      if (!pressed) { *a.p = 1; l.last = 1; }
      a.relAt = (pressed && a.t0 >= 0 && a.t0 + MINH > gFrame) ? a.t0 + MINH : (pressed ? gFrame : gFrame + MINH);
      if (a.relAt <= gFrame) { a.relAt = -1; *a.p = 0; lv_write(a.lv, 0); } else lv_write(a.lv, 1);
      continue;
    }
    if (x > 0 && l.last <= 0) a.t0 = (int)gFrame;
    if (x != l.last) {
      if (hook_in(LV_DREF, a.row->name, a.row->idx, a.row->lvar, x)) { l.last = x; continue; }
      if (a.min == a.min && x < a.min) x = a.min;
      if (a.max == a.max && x > a.max) x = a.max;
      l.last = x;
      *a.p = x;
    }
  }
  for (auto &s : gSimIn) {
    Lv &l = gL[s.lv];
    double x = plat::lvar_get(l.id);
    if (x != x || x == l.last) continue;
    if (hook_in(LV_SIM, s.name, s.idx, s.lvar, x)) { l.last = x; continue; }
    if (s.min == s.min && x < s.min) x = s.min;
    if (s.max == s.max && x > s.max) x = s.max;
    l.last = x;
    sim_set(s.name, x, s.idx);
  }
  for (auto &c : gCmdIn) {
    double x = plat::lvar_get(gL[c.lv].id);
    if (x != x) x = 0;
    if (schook::input && x != c.seen) {
      c.seen = x;
      if (schook::input(c.hold ? LV_CMD_HOLD : LV_CMD_ONCE, c.name.c_str(), -1, c.lvar, x)) {   // slave: forwarded
        if (x != 0 && (!c.hold || x < 0)) { lv_write(c.lv, 0); c.seen = 0; }
        continue;
      }
    }
    if (c.hold) {
      if (x > 0) {
        c.relNext = false;
        if (c.state == 0) { c.state = 1; c.t0 = (int)gFrame; cmd_in(c.name.c_str(), BEGIN); }
        else cmd_in(c.name.c_str(), CONTINUE);
      } else {
        if (x < 0) {
          if (c.state == 0) { c.state = 1; c.t0 = (int)gFrame; cmd_in(c.name.c_str(), BEGIN); }
          c.relNext = true;
          lv_write(c.lv, 0);
        } else if (c.state == 1) c.relNext = true;
        if (c.relNext && c.state == 1) {
          if (gFrame - c.t0 >= MINH) { c.state = 0; c.relNext = false; cmd_in(c.name.c_str(), END); }
          else cmd_in(c.name.c_str(), CONTINUE);
        }
      }
    } else if (x != 0) {
      int n = (int)(std::fabs(x) + 0.5);
      if (n < 1) n = 1;
      int rest = 0;
      if (n > ONCE_MAX) { rest = n - ONCE_MAX; n = ONCE_MAX; }
      for (int k = 0; k < n; k++) { cmd_in(c.name.c_str(), BEGIN); cmd_in(c.name.c_str(), END); }
      lv_write(c.lv, rest);
    }
  }
}

void lv_push() {
  // CLICKS-6: write-only rows follow code changes of their dataref (startup positions, guards, spring returns), so the
  // model's toggle manipulators compute the next click from the real value
  for (auto &a : gAdopt) {
    if (a.relAt >= 0) continue;
    double v = *a.p;
    if (v == v && gL[a.lv].last != v) lv_write(a.lv, v);
  }
  for (auto &s : gSimPub) { double v = sim(s.name, s.idx); if (gL[s.lv].last != v) lv_write(s.lv, v); }
  for (auto &p : gPub) {
    double v = *p.p;
    if (v != v) v = 0;
    Lv &l = gL[p.lv];
    if (!l.init || l.last != v) lv_write(p.lv, v);
  }
}

}  // namespace t154
