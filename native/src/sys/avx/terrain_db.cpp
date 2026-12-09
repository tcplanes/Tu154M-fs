#include "avx.h"
#include "../../core/t154.h"
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <vector>

namespace t154 {
namespace avx {
namespace {
struct Block { int state = 0; std::vector<uint8_t> data; double used = 0; };
std::map<int, Block> gB;
double gClock = 0;
const size_t MAX_BLOCKS = 6;

int key_of(int la0, int lo0) { return (la0 + 90) * 1000 + (lo0 + 180); }

void on_file(const char *, const char *data, size_t len, void *ud) {
  int k = (int)(intptr_t)ud;
  Block &b = gB[k];
  if (data && len >= 404 && memcmp(data, "TDB1", 4) == 0) { b.data.assign((const uint8_t *)data, (const uint8_t *)data + len); b.state = 2; }
  else { b.data.clear(); b.state = 3; }
  t154::log("tdb: block %d %s (%u bytes)", k, b.state == 2 ? "loaded" : "sea / missing", (unsigned)len);
}

void evict() {
  while (gB.size() > MAX_BLOCKS) {
    auto old = gB.end();
    for (auto it = gB.begin(); it != gB.end(); ++it)
      if (it->second.state != 1 && (old == gB.end() || it->second.used < old->second.used)) old = it;
    if (old == gB.end()) return;
    gB.erase(old);
  }
}
}

bool tdb_lookup(double lat, double lon, double *elev_m) {
  if (!(lat > -89.99 && lat < 89.99)) return false;
  while (lon >= 180) lon -= 360;
  while (lon < -180) lon += 360;
  int la = (int)std::floor(lat), lo = (int)std::floor(lon);
  int la0 = (int)std::floor(la / 10.0) * 10, lo0 = (int)std::floor(lo / 10.0) * 10;
  int k = key_of(la0, lo0);
  Block &b = gB[k];
  b.used = ++gClock;
  if (b.state == 0) {
    b.state = 1;
    char rel[48]; snprintf(rel, sizeof rel, "tdb/B%d_%d.bin", la0, lo0);
    ::t154::read_file(rel, on_file, (void *)(intptr_t)k);
    evict();
    return false;
  }
  if (b.state == 1) return false;
  if (b.state == 3) { *elev_m = 0; return true; }
  uint32_t off;
  memcpy(&off, &b.data[4 + 4 * ((la - la0) * 10 + (lo - lo0))], 4);
  if (off == 0) { *elev_m = 0; return true; }
  if (off + 4 + 61 * 61 > b.data.size()) return false;
  const uint8_t *t = &b.data[off];
  int16_t base; memcpy(&base, t, 2);
  double step = t[2];
  const uint8_t *q = t + 4;
  double y = (lat - la) * 60, x = (lon - lo) * 60;
  int i = (int)y, j = (int)x; if (i > 59) i = 59; if (j > 59) j = 59;
  double fy = y - i, fx = x - j;
  double v = (1 - fy) * ((1 - fx) * q[i * 61 + j] + fx * q[i * 61 + j + 1]) + fy * ((1 - fx) * q[(i + 1) * 61 + j] + fx * q[(i + 1) * 61 + j + 1]);
  *elev_m = base + v * step;
  return true;
}
}
}
