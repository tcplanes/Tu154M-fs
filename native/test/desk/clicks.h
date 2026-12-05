// TEST stream - click test runner (clicks.cpp).
#pragma once
#include <string>

namespace desk {

struct ClickOpts {
  std::string csv = "contract/ckpt_drefs.csv";
  std::string spots = "native/test/data/clickspots.tsv";
  std::string effects = "native/test/data/click_effects.tsv";   // intended cross effects + N/A rows (hand-kept, sourced)
  std::string report = "native/test/out/clicks_report.csv";
  std::string seq = "native/test/out/clicks_seq.tsv";
  std::string summary = "native/test/out/clicks_summary.txt";
  std::string trace;              // optional per-frame dataref trace (reference diff)
  std::string filter;             // only rows whose name / L:var contains this
  double dt = 1.0 / 30.0;
  int warm = 60;                  // frames after the boot before the first click
  int noiseFrames = 120;          // idle frames that find the L:vars moving by themselves
  int hold = 6;                   // frames between press and release
  int settle = 8;                 // frames after the release
  int first = 0, count = 0;       // row range (0 = all)
};
int run_clicks(const ClickOpts &o);

}  // namespace desk
