// TEST stream - click test runner. For every cockpit-writable row of contract/ckpt_drefs.csv (dref w/rw, cmd hold/once,
// sim w) it finds the model's MouseRect (native/test/data/clickspots.tsv), runs the click code like MSFS does (RPN with
// M:Event, L:var reads/writes), runs gauge frames and checks:
//   reacted   dref: the dataref changed; cmd: BEGIN/END reached the command (and a system handler exists);
//             sim: the module sent an A:var set / K: event
//   readback  the row's L:var equals the dataref after the press and after the release (core publish / adopt)
//   cross     no other cockpit-input L:var changed (switch A must not move switch B)
//   side      other L:vars that changed (lamps, needles; info only; L:vars that move by themselves are excluded)
// Output: native/test/out/clicks_report.csv, clicks_seq.tsv (cockpit writes per core frame, replayed by the Lua
// reference), summary line "CLICKS n/N PASS".
#include "clicks.h"
#include "mock.h"
#include "twin.h"
#include "scen.h"
#include "core_int.h"
#include "sys/anim/swanim_list.gen.h"   // tu154 switch_anim_list: guard cover -> switch pairs (intended cap effects)
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <unordered_map>
#include <unordered_set>

namespace desk {
namespace {

std::vector<std::string> csv_split(const std::string &line) {
  std::vector<std::string> f;
  std::string cur;
  bool q = false;
  for (size_t i = 0; i < line.size(); i++) {
    char c = line[i];
    if (q) { if (c == '"') { if (i + 1 < line.size() && line[i + 1] == '"') { cur += '"'; i++; } else q = false; } else cur += c; }
    else if (c == '"') q = true;
    else if (c == ',') { f.push_back(cur); cur.clear(); }
    else if (c != '\r') cur += c;
  }
  f.push_back(cur);
  return f;
}
std::string clean(const std::string &s) { std::string o = s; for (char &c : o) if (!isalnum((unsigned char)c) && c != '_') c = '_'; return o; }

// core sim() caches by the name address: pass interned names only
static const char *stable_name(const std::string &n) { static std::set<std::string> S; return S.insert(n).first->c_str(); }
struct Row { std::string name, kind, lvar, rw, mode, used; int idx; double mn, mx; };
struct Spot { std::string comp, flags, writes, code; };

struct Obs { int begin = 0, cont = 0, end = 0; };
std::unordered_map<std::string, Obs> gObs;
void observer(t154::Phase ph, void *ud) {
  Obs &o = gObs[(const char *)ud];
  if (ph == t154::BEGIN) o.begin++; else if (ph == t154::CONTINUE) o.cont++; else o.end++;
}

const char *kEvents[] = {"LeftSingle", "WheelUp", "WheelDown", "RightSingle", "LeftDrag+", "LeftDrag-"};

struct Plan {
  const Spot *spot = nullptr; std::string ev; double rx = 0, ry = 0; std::string rel;
  std::vector<std::pair<const Spot *, std::string>> prep;   // clicks before the press (guard cap open)
};

bool has_flag(const std::string &flags, const std::string &ev) {
  std::string e = ev.substr(0, ev.find_first_of("+-"));
  std::stringstream ss(flags);
  std::string t;
  while (std::getline(ss, t, '+')) if (t == e) return true;
  return false;
}
std::string mev(const std::string &ev) { return ev.substr(0, ev.find_first_of("+-")); }
double drag(const std::string &ev) { return ev.find('+') != std::string::npos ? 0.1 : (ev.find('-') != std::string::npos ? -0.1 : 0); }

// first spot + event whose click writes the row's L:var to a value different from the current one; else a 2-click
// sequence on the same spot (guarded switches: the first LeftSingle opens the cap, the second one flips the switch)
bool plan_click(const std::vector<const Spot *> &spots, const std::string &lvar, Plan &p, double *want = nullptr) {
  auto hit = [&](const std::vector<CockpitWrite> &w) {
    for (auto &x : w) if (x.kind == 'L' && x.name == lvar && x.v != lv_get(lvar) && (!want || x.v == *want)) return true;
    return false;
  };
  auto set = [&](const Spot *s, const char *ev) {
    double d = drag(ev);
    p.spot = s; p.ev = ev; p.rx = p.ry = d;
    p.rel = (mev(ev) == "LeftSingle" || mev(ev) == "LeftDrag") && has_flag(s->flags, "LeftRelease") ? "LeftRelease" : "";
  };
  for (int depth = 1; depth <= 2; depth++) {
    for (const Spot *s : spots) {
      for (const char *e1 : kEvents) {
        if (!has_flag(s->flags, e1)) continue;
        std::unordered_map<std::string, double> sh;
        auto w1 = cockpit_click(s->code, mev(e1), drag(e1), drag(e1), true, nullptr, &sh);
        if (depth == 1) { if (hit(w1)) { p.prep.clear(); set(s, e1); return true; } continue; }
        if (w1.empty()) continue;
        for (const char *e2 : kEvents) {
          if (!has_flag(s->flags, e2)) continue;
          std::unordered_map<std::string, double> sh2 = sh;
          auto w2 = cockpit_click(s->code, mev(e2), drag(e2), drag(e2), true, nullptr, &sh2);
          bool ok = false;
          for (auto &x : w2) if (x.kind == 'L' && x.name == lvar && x.v != lv_get(lvar) && (!want || x.v == *want)) ok = true;
          if (ok) { p.prep = {{s, e1}}; set(s, e2); return true; }
        }
      }
    }
  }
  return false;
}

}  // namespace

int run_clicks(const ClickOpts &o) {
  // ---- inputs ------------------------------------------------------------------------------------------------------
  std::vector<Row> rows;
  {
    std::ifstream f(o.csv);
    if (!f) { fprintf(stderr, "cannot open %s\n", o.csv.c_str()); return 2; }
    std::string line;
    std::getline(f, line);
    std::vector<std::string> h = csv_split(line);
    auto col = [&](const char *n) { for (size_t i = 0; i < h.size(); i++) if (h[i] == n) return (int)i; return -1; };
    int cN = col("name"), cK = col("kind"), cI = col("idx"), cL = col("lvar"), cRW = col("rw"), cMin = col("min"), cMax = col("max"),
        cM = col("cmd_mode"), cU = col("used_by");
    while (std::getline(f, line)) {
      auto c = csv_split(line);
      if ((int)c.size() <= cU) continue;
      Row r;
      r.name = c[cN]; r.kind = c[cK]; r.lvar = c[cL]; r.rw = c[cRW]; r.mode = c[cM]; r.used = c[cU];
      r.idx = c[cI].empty() ? -1 : atoi(c[cI].c_str());
      r.mn = c[cMin].empty() ? NAN : atof(c[cMin].c_str());
      r.mx = c[cMax].empty() ? NAN : atof(c[cMax].c_str());
      if (r.rw.find('w') == std::string::npos) continue;
      if (r.kind == "sim" && r.lvar.empty()) r.lvar = "T154W_" + clean(r.name) + (r.idx >= 0 ? "_" + std::to_string(r.idx) : "");
      rows.push_back(r);
    }
  }
  std::vector<Spot> spots;
  std::unordered_map<std::string, std::vector<const Spot *>> spotsBy;
  {
    std::ifstream f(o.spots);
    if (!f) { fprintf(stderr, "cannot open %s (node native/test/tools/extract_clicks.js)\n", o.spots.c_str()); return 2; }
    std::string line;
    while (std::getline(f, line)) {
      if (line.empty() || line[0] == '#') continue;
      std::vector<std::string> t;
      std::stringstream ss(line);
      std::string x;
      while (std::getline(ss, x, '\t')) t.push_back(x);
      if (t.size() < 4) continue;
      spots.push_back({t[0], t[1], t[2], t[3]});
    }
    for (auto &s : spots) {
      std::stringstream ss(s.writes);
      std::string w;
      while (std::getline(ss, w, ',')) if (w.size() > 2 && w[0] == 'L') spotsBy[w.substr(2)].push_back(&s);
    }
  }
  std::unordered_set<std::string> inputs;
  std::unordered_map<std::string, std::string> lvarOf;
  for (auto &r : rows) { inputs.insert(r.lvar); if (r.idx < 0) lvarOf[r.name] = r.lvar; }
  // intended effects: row -> L:vars it may move (not cross-writes), and rows that are N/A (not cockpit-testable)
  //  1. tu154 guard logic: closing a cover moves its switch to the safe position (swanim_list guard_cap)
  //  2. native/test/data/click_effects.tsv: "<row name>\t<L:var>|N/A\t<reason>" (documented command targets, UI-only)
  std::unordered_map<std::string, std::set<std::string>> allowed;
  std::unordered_map<std::string, std::string> na;
  std::unordered_set<std::string> closeSpot;
  std::unordered_map<std::string, std::vector<std::pair<std::string, double>>> preconds;
  for (const auto &e : t154::swanim::kEntries) {
    if (e.guard_cap < 0) continue;
    auto it = lvarOf.find(e.src);
    if (it != lvarOf.end()) allowed[t154::swanim::kEntries[e.guard_cap].src].insert(it->second);
  }
  {
    std::ifstream f(o.effects);
    std::string line;
    while (std::getline(f, line)) {
      if (line.empty() || line[0] == '#') continue;
      std::vector<std::string> t;
      std::stringstream ss(line);
      std::string x;
      while (std::getline(ss, x, '\t')) t.push_back(x);
      if (t.size() < 2) continue;
      if (t[1] == "N/A") na[t[0]] = t.size() > 2 ? t[2] : "N/A";
      else if (t[1] == "close") closeSpot.insert(t[0]);
      else if (t[1].rfind("pre ", 0) == 0) {   // "pre <dataref>=<value>": precondition set by code before the click
        size_t eq = t[1].find('=');
        if (eq != std::string::npos) preconds[t[0]].push_back({t[1].substr(4, eq - 4), atof(t[1].c_str() + eq + 1)});
      }
      else allowed[t[0]].insert(t[1]);
    }
  }

  // ---- boot ----------------------------------------------------------------------------------------------------------
  Twin tw;
  tw.dt = o.dt;
  FILE *trace = nullptr;
  if (!o.trace.empty()) { trace = fopen(o.trace.c_str(), "wb"); tw.trace = trace; }
  std::string err;
  if (!tw.boot(600, err)) { fprintf(stderr, "BOOT FAIL: %s\n", err.c_str()); return 1; }
  tw.frames(o.warm);
  // L:vars that change by themselves (timers, needles, blinkers): not side effects of a click
  std::unordered_set<int> noise;
  {
    std::vector<double> a(lv_count());
    for (int i = 0; i < lv_count(); i++) a[i] = lv_val(i);
    for (int k = 0; k < o.noiseFrames; k++) {
      tw.frame();
      for (int i = 0; i < lv_count(); i++) { if (i >= (int)a.size()) a.push_back(lv_val(i)); if (lv_val(i) != a[i]) noise.insert(i); a[i] = lv_val(i); }
    }
  }
  // command dispatch observer (core g_cmd_observer, TEST-2: sees every cmd_run_name / run_sim_command, no side effects)
  std::unordered_map<std::string, bool> handled;
  for (auto &r : rows) if (r.kind == "cmd" && !handled.count(r.name)) handled[r.name] = t154::cmd_known(r.name.c_str());
  t154::g_cmd_observer = [](const char *name, t154::Phase ph) { observer(ph, (void *)name); };

  FILE *seq = fopen(o.seq.c_str(), "wb");
  FILE *rep = fopen(o.report.c_str(), "wb");
  if (!rep || !seq) { fprintf(stderr, "cannot write %s / %s\n", o.report.c_str(), o.seq.c_str()); return 2; }
  fprintf(seq, "# core_frame\tkind\tname\tvalue  (cockpit writes applied before that core frame; GENERATED by t154n clicks)\n");
  fprintf(rep, "name,kind,idx,lvar,rw,mode,spot,event,lvar_before,lvar_press,dref_before,dref_press,dref_after,reacted,readback,"
               "cross,side_n,side,handler,phases,status,reason\n");

  auto applyS = [&](const Spot *sp, const std::string &ev, double rx, double ry, std::vector<std::string> &clicked) {
    std::string e2;
    auto w = cockpit_click(sp->code, ev, rx, ry, false, &e2);
    for (auto &x : w) {
      fprintf(seq, "%ld\t%c\t%s\t%s\n", tw.coreFrames, x.kind, x.name.c_str(), fmt17(x.v).c_str());
      if (x.kind == 'L') clicked.push_back(x.name);
    }
    if (!e2.empty()) fprintf(stderr, "RPN error in %s: %s\n", sp->comp.c_str(), e2.c_str());
  };
  // press: prep clicks first (2 frames apart, like separate mouse clicks); release: the release event only
  auto apply = [&](const Plan &p, const std::string &ev, std::vector<std::string> &clicked) {
    if (ev != p.rel || p.rel.empty())
      for (auto &pr : p.prep) { applyS(pr.first, mev(pr.second), drag(pr.second), drag(pr.second), clicked); tw.frames(2); }
    applyS(p.spot, ev, p.rx, p.ry, clicked);
  };

  int N = 0, pass = 0, nNA = 0;
  std::map<std::string, int> reasons;
  int first = o.first, last = o.count > 0 ? std::min((int)rows.size(), o.first + o.count) : (int)rows.size();
  for (int ri = first; ri < last; ri++) {
    const Row &r = rows[ri];
    if (!o.filter.empty() && r.name.find(o.filter) == std::string::npos && r.lvar.find(o.filter) == std::string::npos) continue;
    if (r.kind == "device") continue;   // screen click areas (ckpt_screen_clicks.md), not L:var spots
    const auto &sp = spotsBy[r.lvar];
    double *slot = (r.kind == "dref") ? t154::slot_of(r.name.c_str(), r.idx) : nullptr;
    // sim rows of map class "local" (no map entry) or "fn" without a SimVar / K: write: the value lives in the module
    // (t154::sim), no A:var / K: event by design -> checked like a dataref
    bool simLocal = false;
    if (r.kind == "sim") {
      const t154::SimRow *sr = nullptr;
      for (int i = 0; i < t154::kSimN; i++) if (r.name == t154::kSim[i].name) { sr = &t154::kSim[i]; break; }
      simLocal = !sr || (!sr->wvar && !sr->kev);
    }
    auto cur = [&]() { return slot ? *slot : t154::sim(stable_name(r.name), r.idx); };
    bool track = slot || simLocal;
    bool isNA = sp.empty() || na.count(r.name);
    if (!isNA) N++;
    // "close" spots (click_effects.tsv): the spot only ever writes 0 (e.g. EFB popup close button; the popup is opened by
    // code): open it first through the cockpit L:var, then the click must bring it back to 0
    double closeRestore = NAN;
    if (!isNA && closeSpot.count(r.name) && lv_get(r.lvar) == 0) {
      closeRestore = 0;
      if (slot) *slot = 1;   // opened by code like tu154 (T154.ipad.lua); the core publishes it to the L:var
      else { fprintf(seq, "%ld\tL\t%s\t1\n", tw.coreFrames, r.lvar.c_str()); lv_cockpit_set(r.lvar, 1); }
      tw.frames(o.settle);
    }
    // "pre" (click_effects.tsv): state the tu154 logic needs for the switch to stay where the click puts it (e.g. the EFB
    // cable is forced to 0 while the EFB is not enabled); set by code before the click, restored after the row
    // A dataref with a cockpit-writable L:var (T154X_<name>) is set through that L:var and recorded in clicks_seq.tsv, so
    // the wasm replay (TWIN) sees the same state; others are slot writes the replay cannot repeat (warned on stderr).
    std::vector<std::pair<double *, double>> preSaved;
    std::vector<std::pair<std::string, double>> preLv;
    if (!isNA && preconds.count(r.name)) {
      for (auto &pc : preconds[r.name]) {
        std::string lv = "T154X_" + pc.first;
        for (char &c : lv) if (c == '/') c = '_';
        if (lv_find(lv) >= 0) {
          preLv.push_back({lv, lv_get(lv)});
          fprintf(seq, "%ld\tL\t%s\t%s\n", tw.coreFrames, lv.c_str(), fmt17(pc.second).c_str());
          lv_cockpit_set(lv, pc.second);
        } else if (double *s = t154::slot_of(pc.first.c_str(), -1)) {
          fprintf(stderr, "clicks: pre %s of %s is a slot write (no %s), not in clicks_seq.tsv: TWIN may differ\n", pc.first.c_str(), r.name.c_str(), lv.c_str());
          preSaved.push_back({s, *s}); *s = pc.second;
        }
      }
      tw.frames(o.settle);
    }
    Plan p;
    std::string status, reason;
    std::string lb = fmt17(lv_get(r.lvar)), lpress = "", db = track ? fmt17(cur()) : "", dpress = "", dafter = "";
    std::string reacted = "", readback = "", cross = "", side = "", phases = "";
    int sideN = 0;
    std::string hand = r.kind == "cmd" ? (handled[r.name] ? "yes" : "no") : "";
    if (na.count(r.name)) { status = "N/A"; reason = na[r.name]; }
    else if (sp.empty()) { status = "N/A"; reason = "no L:var click spot (model drives it with K: events, or not clickable)"; }
    else if (!plan_click(sp, r.lvar, p)) { status = "FAIL"; reason = "click changes nothing (value at limit?)"; }
    if (p.spot) {
      // guard cap on its own spot (<lvar>_cap, e.g. fuel_buzzer: tu154 forces the switch while the cap is closed): open it first
      // (also a shared cover: the longest "<prefix>_cap" L:var whose prefix starts the row's L:var, e.g. ppn13_cap -> ppn13_absu_test)
      std::string capLv;
      for (auto &kv : spotsBy) {
        const std::string &k = kv.first;
        if (k.size() < 5 || k.compare(k.size() - 4, 4, "_cap") != 0 || k == r.lvar) continue;
        std::string pre = k.substr(0, k.size() - 4);
        if (r.lvar.compare(0, pre.size(), pre) == 0 && k.size() > capLv.size()) capLv = k;
      }
      auto ci = capLv.empty() ? spotsBy.end() : spotsBy.find(capLv);
      double one = 1;
      Plan cap;
      if (p.prep.empty() && ci != spotsBy.end() && lv_get(capLv) < 1 && plan_click(ci->second, capLv, cap, &one)) {
        std::vector<std::pair<const Spot *, std::string>> pre = cap.prep;
        pre.push_back({cap.spot, cap.ev});
        for (auto &x : p.prep) pre.push_back(x);
        p.prep = pre;
      }
    }
    if (p.spot) {
      // ---- click -----------------------------------------------------------------------------------------------------
      std::vector<double> pre(lv_count());
      for (int i = 0; i < lv_count(); i++) pre[i] = lv_val(i);
      double l0 = lv_get(r.lvar), d0 = track ? cur() : 0;
      size_t ev0 = events().size();
      if (r.kind == "cmd") gObs[r.name] = Obs{};
      std::vector<std::string> clicked;
      apply(p, mev(p.ev), clicked);
      bool changed = false, rbPress = true, rbRel = true;
      for (int k = 0; k < o.hold; k++) {
        tw.frame();
        if (track && cur() != d0) changed = true;
      }
      lpress = fmt17(lv_get(r.lvar));
      if (track) { dpress = fmt17(cur()); rbPress = o.hold == 0 || lv_get(r.lvar) == cur(); }   // --hold 0: press+release in one frame
      if (!p.rel.empty()) apply(p, p.rel, clicked);
      for (int k = 0; k < o.settle; k++) { tw.frame(); if (track && cur() != d0) changed = true; }
      if (track) { dafter = fmt17(cur()); rbRel = lv_get(r.lvar) == cur(); }
      // ---- effects -----------------------------------------------------------------------------------------------------
      std::set<std::string> cl(clicked.begin(), clicked.end());
      std::vector<std::string> crossV, sideV;
      const std::set<std::string> &okFx = allowed[r.name];
      for (int i = 0; i < lv_count(); i++) {
        double before = i < (int)pre.size() ? pre[i] : 0;
        if (lv_val(i) == before || cl.count(lv_name(i)) || lv_name(i) == r.lvar) continue;
        if (okFx.count(lv_name(i))) sideV.push_back(lv_name(i));   // intended effect (guard cover -> switch, command target)
        else if (inputs.count(lv_name(i))) crossV.push_back(lv_name(i));
        else if (!noise.count(i)) sideV.push_back(lv_name(i));
      }
      sideN = (int)sideV.size();
      for (size_t i = 0; i < sideV.size() && i < 4; i++) side += (i ? " " : "") + sideV[i];
      for (size_t i = 0; i < crossV.size() && i < 4; i++) cross += (i ? " " : "") + crossV[i];
      int modEv = 0;
      for (size_t i = ev0; i < events().size(); i++) modEv++;
      bool ok = true;
      if (r.kind == "dref" || simLocal) {
        reacted = changed ? "yes" : "no";
        readback = (rbPress && rbRel) ? "yes" : (!rbPress ? "no(press)" : "no(release)");
        if (!changed && l0 != d0) { ok = false; reason = "L:var stale before the click (L:var != dataref; CLICKS-6, w-only rows not published)"; }
        else if (!changed) { ok = false; reason = "dataref did not change"; }
        else if (!(rbPress && rbRel)) { ok = false; reason = "L:var != dataref after " + std::string(!rbPress ? "press" : "release"); }
      } else if (r.kind == "cmd") {
        Obs ob = gObs[r.name];
        char b[64];
        snprintf(b, sizeof b, "B%d C%d E%d", ob.begin, ob.cont, ob.end);
        phases = b;
        bool viaK = !handled[r.name] && r.name.compare(0, 4, "sim/") == 0;
        bool disp = viaK ? modEv > 0 : (ob.begin >= 1 && ob.end == ob.begin);
        if (viaK) phases = "K:" + std::to_string(modEv);
        reacted = disp ? "yes" : "no";
        double lr = lv_get(r.lvar);
        readback = lr == 0 ? "yes" : "no(L:var " + fmt17(lr) + ")";
        if (!disp) { ok = false; reason = viaK ? "sim command: no handler and no K: event" : "dispatch: phases " + phases; }
        else if (lr != 0) { ok = false; reason = "command L:var not cleared"; }
        else if (!viaK && !handled[r.name]) { ok = false; reason = "no system handler"; }
      } else {   // sim
        reacted = modEv > 0 ? "yes" : "no";
        readback = "";
        if (!modEv) { ok = false; reason = "sim write: no A:var set / K: event"; }
      }
      if (!crossV.empty()) { ok = false; reason += (reason.empty() ? "" : "; ") + std::string("cross-write ") + crossV[0]; }
      status = ok ? "PASS" : "FAIL";
      // ---- restore -----------------------------------------------------------------------------------------------------
      if (r.kind != "cmd" && lv_get(r.lvar) != l0) {
        Plan back;
        std::vector<std::string> c2;
        if (plan_click(sp, r.lvar, back, &l0)) {
          apply(back, mev(back.ev), c2);
          tw.frames(o.hold);
          if (!back.rel.empty()) apply(back, back.rel, c2);
        } else {
          fprintf(seq, "%ld\tL\t%s\t%s\n", tw.coreFrames, r.lvar.c_str(), fmt17(l0).c_str());
          lv_cockpit_set(r.lvar, l0);
        }
      }
      tw.frames(o.settle);
      // other L:vars the clicks wrote (guard caps, hold-command -1 marks): back to their values before the test
      for (auto &n : cl) {
        int id = lv_find(n);
        if (n == r.lvar || id < 0 || id >= (int)pre.size() || lv_val(id) == pre[id]) continue;
        fprintf(seq, "%ld\tL\t%s\t%s\n", tw.coreFrames, n.c_str(), fmt17(pre[id]).c_str());
        lv_cockpit_set(n, pre[id]);
      }
      tw.frames(o.settle);
    }
    if (!std::isnan(closeRestore) && lv_get(r.lvar) != closeRestore) {
      fprintf(seq, "%ld\tL\t%s\t%s\n", tw.coreFrames, r.lvar.c_str(), fmt17(closeRestore).c_str());
      lv_cockpit_set(r.lvar, closeRestore);
      tw.frames(o.settle);
    }
    if (!preSaved.empty() || !preLv.empty()) {   // preconditions back, the same way they were set
      for (auto &s : preSaved) *s.first = s.second;
      for (auto &s : preLv) { fprintf(seq, "%ld\tL\t%s\t%s\n", tw.coreFrames, s.first.c_str(), fmt17(s.second).c_str()); lv_cockpit_set(s.first, s.second); }
      tw.frames(o.settle);
    }
    if (status == "PASS") pass++;
    else if (status == "N/A") nNA++;
    else {
      std::string key = reason.substr(0, reason.find(" L:"));
      key = key.substr(0, key.find(';'));
      if (key.rfind("cross-write", 0) == 0) key = "cross-write";
      if (key.rfind("dispatch", 0) == 0) key = "dispatch (phases wrong)";
      key = r.kind + ": " + key;
      reasons[key]++;
    }
    auto q = [](const std::string &s) { return s.find_first_of(",\"") == std::string::npos ? s : "\"" + s + "\""; };
    fprintf(rep, "%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%d,%s,%s,%s,%s,%s\n", q(r.name).c_str(), r.kind.c_str(),
            r.idx >= 0 ? std::to_string(r.idx).c_str() : "", r.lvar.c_str(), r.rw.c_str(), r.mode.c_str(),
            p.spot ? p.spot->comp.c_str() : "", p.ev.c_str(), lb.c_str(), lpress.c_str(), db.c_str(), dpress.c_str(), dafter.c_str(),
            reacted.c_str(), q(readback).c_str(), q(cross).c_str(), sideN, q(side).c_str(), hand.c_str(), phases.c_str(), status.c_str(),
            q(reason).c_str());
  }
  fclose(rep);
  fclose(seq);
  if (trace) fclose(trace);
  // end state of every L:var (the node gate replays clicks_seq.tsv into the wasm and compares: desk twin == wasm)
  if (FILE *le = fopen((o.seq.substr(0, o.seq.find_last_of("/\\") + 1) + "clicks_lvars_end.tsv").c_str(), "wb")) {
    fprintf(le, "#frames\t%ld\n", tw.coreFrames);
    for (int i = 0; i < lv_count(); i++) fprintf(le, "%s\t%s\n", lv_name(i).c_str(), fmt17(lv_val(i)).c_str());
    fclose(le);
  }
  // module -> sim events (A sets, K / H events) by core frame: compared with the bridge exe (test/bridge, BR-TEST)
  events_dump(o.seq.substr(0, o.seq.find_last_of("/\\") + 1) + "clicks_events.tsv", g_frame - tw.coreFrames);
  // end frame of both gauges (env T154_CLICKS_SHOTS=<dir>): the bridge pixel gate compares the exe's view stream with them
  if (const char *sd = getenv("T154_CLICKS_SHOTS"); sd && *sd) {
    std::string err;
    for (int g = 0; g < 2; g++) {
      std::string f = std::string(sd) + (g ? "/clicks_end_efb.png" : "/clicks_end_panel.png");
      // draw time = start of the last frame (tw.t - dt): the exe draws inside a frame at the sim time pump() gave
      if (!render_png(g, f, tw.t - tw.dt, 0, 0, 0, 0, err)) fprintf(stderr, "clicks: render %s: %s\n", f.c_str(), err.c_str());
    }
    if (FILE *tf = fopen((std::string(sd) + "/clicks_end_t.txt").c_str(), "wb")) { fprintf(tf, "%.17g\n", tw.t); fclose(tf); }
  }
  double tot = 0, mx = 0;
  for (double v : tw.updMs) { tot += v; mx = std::max(mx, v); }
  FILE *sum = fopen(o.summary.c_str(), "wb");
  for (FILE *f : {stdout, sum}) {
    if (!f) continue;
    if (o.hold == 0)   // coordinator 02/12: a mouse click never presses + releases inside one sim frame -> informational
      fprintf(f, "CLICKS-HOLD0 %d/%d (informational only, not a gate: same-frame press+release; %d N/A)\n", pass, N, nNA);
    else
      fprintf(f, "CLICKS %d/%d PASS (%d N/A: not cockpit L:var clicks, see clicks_report.csv)\n", pass, N, nNA);
    for (auto &kv : reasons) fprintf(f, "  FAIL %5d  %s\n", kv.second, kv.first.c_str());
    fprintf(f, "  %ld core frames, update ms avg %.3f max %.3f, %d L:vars, noise %d\n", tw.coreFrames,
            tw.updMs.empty() ? 0 : tot / tw.updMs.size(), mx, lv_count(), (int)noise.size());
  }
  if (sum) fclose(sum);
  return (pass == N || o.hold == 0) ? 0 : 1;
}

}  // namespace desk
