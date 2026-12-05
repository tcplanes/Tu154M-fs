// Tu-154M native, INST: flight-plan access for the ABSU UNS leg tracker. In xp154 this is sasl.countFMSEntries /
// getDestinationFMSEntry / getFMSEntryInfo on X-Plane's FMS. Until a provider registers hooks, the calls report "no
// flight plan", so the tracker returns nil and the xp154 fallback smoothing runs.
// The stream that owns the MSFS flight plan (AVX or CORE, request INST-3) calls set_fms_hooks() from its init().
// Plain function pointers are used (no weak symbols) so the MSVC desk twin and the clang wasm build both link.
#pragma once
namespace t154 { namespace absu {
struct FmsHooks {
  int (*count)();                                  // countFMSEntries(); < 0 = unavailable
  int (*destination)();                            // getDestinationFMSEntry() (0-based index); < 0 = unavailable
  bool (*entry)(int i, double &lat, double &lon);  // getFMSEntryInfo(i) lat / lon; false = nil
};
void set_fms_hooks(const FmsHooks &h);             // defined in absu_controls.cpp
int fms_count();
int fms_destination();
bool fms_entry(int i, double &lat, double &lon);
}}
