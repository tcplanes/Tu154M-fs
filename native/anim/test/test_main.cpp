// Scenario runner (C++ side). Scenario lines:  set <name> <value> | frame <dt> | run <n> <dt> | # comment
// Output: one line per frame "F <n>" then "<name> <value %.17g>" for every code-written value that changed.
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>
#include "test_core.h"
using namespace t154;
int main(int argc, char **argv) {
  if (argc < 3) { fprintf(stderr, "usage: anim_test <scenario> <out>\n"); return 2; }
  std::ifstream in(argv[1]);
  FILE *out = fopen(argv[2], "w");
  std::vector<std::string> lines, only;
  for (std::string l; std::getline(in, l);) {
    lines.push_back(l);
    if (l.rfind("# systems:", 0) == 0) { std::istringstream q(l.substr(10)); for (std::string w; q >> w;) only.push_back(w); }
  }
  if (only.empty()) only = {"vent", "ext_anim", "rain_mask", "switch_anim"};   // ANIM scenarios
  tc_init(only);
  std::map<std::string, double> last;
  std::map<std::string, bool> seen;
  int frame = 0;
  auto step = [&](double dt) {
    tc_frame(dt); frame++;
    fprintf(out, "F %d\n", frame);
    for (auto &n : g_written) {
      double v = tc_get(n);
      if (!seen[n] || last[n] != v) { fprintf(out, "%s %.17g\n", n.c_str(), v); last[n] = v; seen[n] = true; }
    }
  };
  for (const std::string &line : lines) {
    std::istringstream s(line);
    std::string op; s >> op;
    if (op.empty() || op[0] == '#') continue;
    if (op == "set") { std::string n; double v; s >> n >> v; tc_set(n, v); }
    else if (op == "frame") { double dt; s >> dt; step(dt); }
    else if (op == "cmd") { std::string n; int ph; s >> n >> ph; tc_command(n, ph); }
    else if (op == "run") { int n; double dt; s >> n >> dt; for (int i = 0; i < n; i++) step(dt); }
  }
  fclose(out);
  return 0;
}
