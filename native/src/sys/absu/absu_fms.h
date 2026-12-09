#pragma once
namespace t154 { namespace absu {
struct FmsHooks {
  int (*count)();
  int (*destination)();
  bool (*entry)(int i, double &lat, double &lon);
};
void set_fms_hooks(const FmsHooks &h);
int fms_count();
int fms_destination();
bool fms_entry(int i, double &lat, double &lon);
}}
