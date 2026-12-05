// BR-TEST - self-test of the SimLink mock (mock_link.cpp) against the simlink.h contract, without the module:
// boot detection, seq writes at the right core frame, frame-start snapshot, queued sets/events, key notes, dumps.
// Build + run: native\test\bridge\run_mock_selftest.cmd. Lives in test/tools, not test/bridge: build_bridge.js --mock
// compiles every test/bridge/*.cpp into Tu154M_Systems_mock.exe, and this file has its own main().
#include "../../bridge/simlink.h"
#include "../desk/mock.h"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>

using namespace t154::bridge;
static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d  ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

int main(int argc, char **argv) {
  std::string dir = argc > 1 ? argv[1] : ".";
  {
    std::ofstream s(dir + "/selftest_seq.tsv");
    s << "# core_frame\tkind\tname\tvalue\n0\tL\tT154C_test\t1\n3\tL\tT154C_test\t2\n3\tK\tTHROTTLE_FULL\t0\n4\tK\tFLAPS_UP\t0\n";
  }
  std::string sc = "seq=" + dir + "/selftest_seq.tsv;frames=6;out=" + dir;
  SimLink *L = make_mock_link(sc.c_str());
  CHECK(L->open("selftest") && L->connected(), "open");
  CHECK(L->state().sim_running && L->state().aircraft_path.find("tu154m_2024") != std::string::npos, "state");
  int cam = L->subscribe({VarKind::A, "CAMERA STATE", "number", 0});
  int ct = L->subscribe({VarKind::L, "T154C_test", "number", 0});
  int st = L->subscribe({VarKind::L, "T154N_STATE", "number", 0});
  CHECK(cam >= 0 && ct >= 0 && st >= 0 && L->subscribe({VarKind::A, "camera state", "NUMBER", 0}) == cam, "subscribe / dedup");
  L->watch_keys({"THROTTLE_FULL"});
  CHECK(L->key_id("K:THROTTLE_FULL") != 0 && L->key_id("FLAPS_UP") == 0, "key ids");
  double t = -1;
  int frames = 0;
  // 3 boot frames (STATE 0, 1, 2 set at the end of frame 3), then core frames 0..5
  for (int f = 0; f < 3; f++) {
    CHECK(L->pump(&t), "pump boot %d", f);
    frames++;
    CHECK(L->value(cam) == 2, "camera state default 2 (got %g)", L->value(cam));
    CHECK(L->value(ct) == 0, "seq not applied before boot");
    L->set({VarKind::L, "T154N_STATE", "number", 0}, f);
    CHECK(L->value(st) == (f ? f - 1 : 0), "set is queued until flush (snapshot %g)", L->value(st));
    L->flush();
  }
  CHECK(!L->quit_requested(), "no quit at boot");
  int32_t p[5] = {7, 0, 0, 0, 0};
  for (int c = 0; c < 6; c++) {
    CHECK(L->pump(&t), "pump core %d", c);
    CHECK(std::abs(t - (3 + c) / 30.0) < 1e-9, "sim time %g", t);
    if (c == 0) CHECK(L->value(ct) == 1, "seq write at core 0 (got %g)", L->value(ct));
    if (c == 3) { CHECK(L->value(ct) == 2, "seq write at core 3"); CHECK(L->notes().size() == 1 && L->notes()[0].event_id == L->key_id("THROTTLE_FULL"), "watched cockpit key -> note"); }
    if (c == 4) CHECK(L->notes().empty(), "unwatched key -> no note");
    if (c == 1) { L->key_event("K:GEAR_DOWN", p); L->set({VarKind::A, "GENERAL ENG THROTTLE LEVER POSITION", "percent", 2}, 55); }
    if (c == 2) CHECK(desk::av_value("GENERAL ENG THROTTLE LEVER POSITION", 2, "percent") == 55, "A set reached the store");
    L->flush();
  }
  CHECK(L->quit_requested(), "quit after frames=6");
  CHECK(!L->pump(&t), "no frames after quit");
  delete L;
  std::ifstream lv(dir + "/bridge_lvars_end.tsv"), ev(dir + "/bridge_events.tsv");
  std::string l, all;
  std::getline(lv, l);
  CHECK(l == "#frames\t6", "lvars header '%s'", l.c_str());
  while (std::getline(ev, l)) all += l + "\n";
  CHECK(all.find("1\tK\tGEAR_DOWN\t7\n") != std::string::npos, "K event at core frame 1 in events dump:\n%s", all.c_str());
  CHECK(all.find("1\tA\tGENERAL ENG THROTTLE LEVER POSITION:2\t55\n") != std::string::npos, "A set at core frame 1");
  printf("mock_link selftest: %s (%d failed)\n", fails ? "FAIL" : "PASS", fails);
  return fails ? 1 : 0;
}
