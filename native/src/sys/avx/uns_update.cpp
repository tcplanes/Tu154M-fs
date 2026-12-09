#include "uns_pg.h"
#include "release.h"
#include <cstdlib>
#include <cstring>
#include <string>

namespace t154 {
namespace avx {
namespace uns {

static int g_remote = 0;
static bool g_asked = false;
static bool g_dismissed[3] = {false, false, false};

static void on_reply(bool ok, const char *body, unsigned len, const char *err, void *) {
  if (!ok || !body) { dlog(1, "update check: %s", err ? err : "no reply"); return; }
  std::string b(body, len);
  size_t k = b.find("\"tag_name\"");
  if (k == std::string::npos) { dlog(1, "update check: no tag_name"); return; }
  size_t r = b.find("RC-", k);
  if (r == std::string::npos || r > k + 40) { dlog(1, "update check: tag not RC-n"); return; }
  int n = std::atoi(b.c_str() + r + 3);
  if (n > 0) g_remote = n;
  dlog(1, "update check: latest RC-%d, this build RC-%d", g_remote, T154_RELEASE_RC);
}

void update_check_start() {
  if (g_asked) return;
  g_asked = true;
  if (!http_request("https://api.github.com/repos/tcplanes/Tu154M-fs/releases/latest", nullptr, on_reply, nullptr))
    dlog(1, "update check: no HTTP provider");
}

void update_set_remote(int n) { g_remote = n; }

static int fms_ix() { return (FMS_ID >= 0 && FMS_ID <= 2) ? FMS_ID : 0; }
bool update_warning_active() {
  return g_remote > T154_RELEASE_RC && !g_dismissed[fms_ix()] && PWR.on && PWR.boot_t >= 3 && UI.page == "INIT" && !PWR.accepted;
}

void update_warning_build(View &v) {
  TC(v, 1, "UPDATE AVAILABLE", C_A);
  v.title = "UPDATE AVAILABLE";
  LB(v, 3, 2, "REMOTE VERSION"); TR(v, 3, F("RC-%d", g_remote), C_G);
  LB(v, 5, 2, "YOUR VERSION"); TR(v, 5, F("RC-%d", T154_RELEASE_RC), C_A);
  TC(v, 7, "PLEASE UPGRADE TO", C_A);
  TC(v, 8, "THE LATEST VERSION", C_A);
  PL(v, 11, "DISMISS");
}

bool update_warning_press(const char *key) {
  if (!update_warning_active()) return false;
  if (streq(key, "lsk_l5")) { g_dismissed[fms_ix()] = true; dlog(1, "update warning dismissed"); }
  return true;
}

}
}
}
