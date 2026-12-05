// TEST stream - mock MSFS 2024 SDK for the desktop twin (see mock.h). Implements the SDK functions the native module
// may call: fsVars* (L/A/E/units), fsEvents* (key / H events), legacy named variables, execute_calculator_code
// (RPN subset, native/test/desk/rpn.cpp), aircraft_varget. Everything in memory; module writes and events are recorded.
#include <MSFS/MSFS.h>
#include <MSFS/MSFS_Vars.h>
#include <MSFS/MSFS_Events.h>
#include <MSFS/Legacy/gauges.h>
#include "mock.h"
#include "rpn.h"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <unordered_map>

namespace desk {

static std::vector<std::string> &Hnames() { static std::vector<std::string> v; return v; }

// ---- RPN environment: module calculator code ------------------------------------------------------------------------
struct ModEnv : RpnEnv {
  double getL(const std::string &n) override { return lv_get(n); }
  void setL(const std::string &n, double v) override { lv_mod_set(lv_get_or_create(n), v); }
  double getA(const std::string &n, const std::string &u) override { avar_id_of(n.c_str()); return av_value(n, 0, u); }
  void setA(const std::string &n, const std::string &u, double v) override {
    std::string k = upper(trim(n));
    if (g_world) g_world->setA(k, u, 0, v); else av_put(k, v);
    events().push_back({g_frame, 'A', k, v});
  }
  void key(const std::string &n, double v, bool) override {
    events().push_back({g_frame, 'K', upper(trim(n)), v});
    if (g_world) g_world->key(upper(trim(n)), v, 0);
  }
};

// ---- RPN environment: cockpit clicks --------------------------------------------------------------------------------
struct CockpitEnv : RpnEnv {
  std::string ev; double rx = 0, ry = 0; bool dry = false;
  std::vector<CockpitWrite> w;
  std::unordered_map<std::string, double> shadow;   // dry run: writes visible to later reads of the same code
  double getL(const std::string &n) override { auto it = shadow.find(n); return it != shadow.end() ? it->second : lv_get(n); }
  void setL(const std::string &n, double v) override {
    w.push_back({'L', n, v});
    if (dry) shadow[n] = v; else lv_cockpit_set(n, v);
  }
  double getA(const std::string &n, const std::string &u) override { return av_value(n, 0, u); }
  void setA(const std::string &n, const std::string &, double v) override { w.push_back({'A', n, v}); if (!dry) av_put(n, v); }
  void key(const std::string &n, double v, bool) override { w.push_back({'K', upper(trim(n)), v}); }
  double getM(const std::string &n) override { return (n == "RelativeX" || n == "X") ? rx : ((n == "RelativeY" || n == "Y") ? ry : 0); }
  std::string mevent() override { return ev; }
};
std::vector<CockpitWrite> cockpit_click(const std::string &code, const std::string &ev, double relx, double rely, bool dry,
                                        std::string *err, std::unordered_map<std::string, double> *shadow) {
  CockpitEnv e;
  e.ev = ev; e.rx = relx; e.ry = rely; e.dry = dry;
  if (dry && shadow) e.shadow = *shadow;
  RpnResult r = rpn_exec(code, e);
  if (!r.ok && err) *err = r.err;
  if (dry && shadow) *shadow = e.shadow;
  return e.w;
}

}  // namespace desk

using namespace desk;

// =====================================================================================================================
// SDK functions (signatures of the MSFS 2024 SDK headers)
// =====================================================================================================================
static int param_index(const FsVarParamArray &p) {
  if (p.size == 0 || !p.array) return 0;
  if (p.array[0].type == FsVarParamTypeInteger) return (int)p.array[0].intValue;
  if (p.array[0].type == FsVarParamTypeDouble) return (int)p.array[0].doubleValue;
  return 0;
}

extern "C" {
// units
FsUnitId fsVarsGetUnitId(const char *unitName) { return unit_of(unitName); }
// A:vars
FsAVarId fsVarsGetAVarId(const char *n) { return avar_id_of(n); }
FsVarError fsVarsAVarGet(FsAVarId id, FsUnitId unit, FsVarParamArray param, double *result, FsObjectId) {
  if (id < 0 || id >= (int)avar_names_used().size()) return FS_VAR_ERROR_FAIL;
  if (result) *result = av_value(avar_names_used()[id], param_index(param), unit_name(unit));
  return FS_VAR_ERROR_NONE;
}
FsVarError fsVarsAVarSet(FsAVarId id, FsUnitId unit, FsVarParamArray param, double value, FsObjectId) {
  if (id < 0 || id >= (int)avar_names_used().size()) return FS_VAR_ERROR_FAIL;
  int i = param_index(param);
  std::string k = i ? avar_names_used()[id] + ":" + std::to_string(i) : avar_names_used()[id];
  if (g_world) g_world->setA(avar_names_used()[id], unit_name(unit), i, value); else av_put(k, value);
  events().push_back({g_frame, 'A', k, value});
  return FS_VAR_ERROR_NONE;
}
FsVarError fsVarsAVarBufferGet(FsAVarId, FsUnitId, FsVarParamArray, void *buffer, int size, FsObjectId) {
  if (buffer && size > 0) ((char *)buffer)[0] = 0;
  return FS_VAR_ERROR_NONE;
}
// E:vars
FsEVarId fsVarsGetEVarId(const char *n) { return avar_id_of((std::string("E:") + (n ? n : "")).c_str()); }
FsVarError fsVarsEVarGet(FsEVarId id, FsUnitId unit, double *v) {
  if (id < 0 || id >= (int)avar_names_used().size()) return FS_VAR_ERROR_FAIL;
  if (v) *v = av_value(avar_names_used()[id], 0, unit_name(unit));
  return FS_VAR_ERROR_NONE;
}
// L:vars
FsLVarId fsVarsGetLVarId(const char *n) { return n ? lv_find(n) : -1; }
FsLVarId fsVarsRegisterLVar(const char *n) { return n ? lv_get_or_create(n) : -1; }
FsVarError fsVarsGetLVarName(FsLVarId id, char *buf, int size) {
  if (id < 0 || id >= lv_count() || !buf || size <= 0) return FS_VAR_ERROR_FAIL;
  snprintf(buf, (size_t)size, "%s", lv_name(id).c_str());
  return FS_VAR_ERROR_NONE;
}
FsVarError fsVarsLVarGet(FsLVarId id, FsUnitId, double *r) {
  if (id < 0 || id >= lv_count()) return FS_VAR_ERROR_FAIL;
  if (r) *r = lv_val(id);
  return FS_VAR_ERROR_NONE;
}
FsVarError fsVarsLVarSet(FsLVarId id, FsUnitId, double v) {
  if (id < 0 || id >= lv_count()) return FS_VAR_ERROR_FAIL;
  lv_mod_set(id, v);
  return FS_VAR_ERROR_NONE;
}
// events
void fsEventsTriggerKeyEvent(FsEventId id, FsVarParamArray p) {
  double v = (p.size && p.array && p.array[0].type == FsVarParamTypeInteger) ? (double)p.array[0].intValue : 0;
  events().push_back({g_frame, 'K', "#" + std::to_string(id), v});
}
void fsEventsRegisterKeyEventHandler(FsEventsKeyEventHandler, void *) {}
void fsEventsUnregisterKeyEventHandler(FsEventsKeyEventHandler, void *) {}
FsHEventId fsEventsRegisterHEvent(const char *n) { Hnames().push_back(n ? n : ""); return (FsHEventId)Hnames().size() - 1; }
FsEventsError fsEventsHEventCall(FsHEventId id, FsVarParamArray) {
  events().push_back({g_frame, 'H', (id >= 0 && id < (int)Hnames().size()) ? Hnames()[id] : "#" + std::to_string(id), 0});
  return FS_EVENTS_ERROR_NONE;
}
}  // extern "C"

// ---- legacy gauge API (gauges.h, FSAPI) -----------------------------------------------------------------------------
ID FSAPI check_named_variable(PCSTRINGZ n) { return n ? lv_find(n) : -1; }
ID FSAPI register_named_variable(PCSTRINGZ n) { return n ? lv_get_or_create(n) : -1; }
FLOAT64 FSAPI get_named_variable_value(ID id) { return lv_val(id); }
FLOAT64 FSAPI get_named_variable_typed_value(ID id, ENUM) { return lv_val(id); }
void FSAPI set_named_variable_value(ID id, FLOAT64 v) { lv_mod_set(id, v); }
void FSAPI set_named_variable_typed_value(ID id, FLOAT64 v, ENUM) { lv_mod_set(id, v); }
PCSTRINGZ FSAPI get_name_of_named_variable(ID id) { return (id >= 0 && id < lv_count()) ? lv_name(id).c_str() : ""; }
ENUM FSAPI get_units_enum(PCSTRINGZ n) { return (ENUM)unit_of(n); }
ENUM FSAPI get_aircraft_var_enum(PCSTRINGZ n) { return (ENUM)avar_id_of(n); }
FLOAT64 FSAPI aircraft_varget(ENUM sv, ENUM units, SINT32 index) {
  if ((int)sv < 0 || (int)sv >= (int)avar_names_used().size()) return 0;
  return av_value(avar_names_used()[sv], index, unit_name((int)units));
}
BOOL FSAPI execute_calculator_code(PCSTRINGZ code, FLOAT64 *f, SINT32 *i, PCSTRINGZ *s) {
  ModEnv e;
  RpnResult r = rpn_exec(code ? code : "", e);
  if (!r.ok) log_lines().push_back(std::string("[mock] calculator code error: ") + r.err + " in: " + (code ? code : ""));
  if (f) *f = r.value;
  if (i) *i = (SINT32)r.value;
  if (s) *s = "";
  return r.ok ? TRUE : FALSE;
}
ERR FSAPI trigger_key_event(ID32 id, UINT32 v) { events().push_back({g_frame, 'K', "#" + std::to_string(id), (double)v}); return 0; }
void FSAPI send_key_event(ID32 id, UINT32 v) { events().push_back({g_frame, 'K', "#" + std::to_string(id), (double)v}); }
