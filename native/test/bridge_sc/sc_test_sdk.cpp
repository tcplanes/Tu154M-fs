// BR-SC offline test: the SDK calls of the test, made from a TU that includes the real MSFS headers (sc_test.cpp needs
// windows.h, which clashes with MSFS_WindowsTypes.h). Plain-typed wrappers only.
#include <MSFS/MSFS.h>
#include <MSFS/MSFS_Vars.h>
#include <MSFS/MSFS_Network.h>
#include <MSFS/Legacy/gauges.h>
#include <MSFS/Types/MSFS_EventsEnum.h>
#include <cstdlib>
#include <string>

namespace sdk {
static FsVarParamArray idx(int i, FsVarParamVariant &p) {
  p.type = FsVarParamTypeInteger; p.intValue = (unsigned)i;
  FsVarParamArray a; a.size = i ? 1 : 0; a.array = i ? &p : nullptr; return a;
}
int unit(const char *n) { return fsVarsGetUnitId(n); }
int avar(const char *n) { return fsVarsGetAVarId(n); }
double aget(int id, int u, int i) { FsVarParamVariant p; double v = -1; fsVarsAVarGet(id, u, idx(i, p), &v, 0); return v; }
void aset(int id, int u, int i, double v) { FsVarParamVariant p; fsVarsAVarSet(id, u, idx(i, p), v, 0); }
double av_legacy(const char *n, const char *u, int i) { return aircraft_varget(get_aircraft_var_enum(n), get_units_enum(u), i); }
int evar(const char *n) { return fsVarsGetEVarId(n); }
double eget(int id, int u) { double v = -1; fsVarsEVarGet(id, u, &v); return v; }
int lreg(const char *n) { return fsVarsRegisterLVar(n); }
int lfind(const char *n) { return fsVarsGetLVarId(n); }
double lget(int id) { double v = -1; fsVarsLVarGet(id, 0, &v); return v; }
void lset(int id, double v) { fsVarsLVarSet(id, 0, v); }
int named_reg(const char *n) { return register_named_variable(n); }
double named_get(int id) { return get_named_variable_value(id); }
bool calc(const char *code, double *r, std::string *s) {
  FLOAT64 f = 0; SINT32 i = 0; PCSTRINGZ ps = nullptr;
  BOOL ok = execute_calculator_code(code, &f, &i, &ps);
  if (r) *r = f;
  if (s) *s = ps ? ps : "";
  return ok != 0;
}
void key_by_id_select1() { trigger_key_event(KEY_SELECT_1, 0); }
unsigned key_throttle_set() { return KEY_THROTTLE_SET; }
typedef void (*KH)(unsigned ev, unsigned d0, void *ud);
static KH g_kh; static void *g_kud;
static void kh1(ID32 ev, UINT32 d0, UINT32, UINT32, UINT32, UINT32, PVOID ud) { if (g_kh) g_kh((unsigned)ev, d0, ud); }
void key_handler(KH f, void *ud) {
  if (f) { g_kh = f; g_kud = ud; register_key_event_handler_EX1(kh1, ud); }
  else { unregister_key_event_handler_EX1(kh1, g_kud); g_kh = nullptr; }
}
// network
typedef void (*NetCb)(long long id, int err, void *ud);
static NetCb g_ncb;
static void ncb(FsNetworkRequestId id, int err, void *ud) { g_ncb((long long)id, err, ud); }
long long http_get(const char *url, NetCb cb, void *ud) { g_ncb = cb; return (long long)fsNetworkHttpRequestGet(url, nullptr, ncb, ud); }
std::string http_data(long long id) {
  unsigned char *d = fsNetworkHttpRequestGetData((FsNetworkRequestId)id);
  unsigned long n = fsNetworkHttpRequestGetDataSize((FsNetworkRequestId)id);
  std::string s = d ? std::string((char *)d, n) : "";
  free(d);   // MSFS contract: the caller frees the data
  return s;
}
std::string http_header(long long id, const char *section) {
  char *h = fsNetworkHttpRequestGetHeaderSection((FsNetworkRequestId)id, section);
  std::string s = h ? h : "";
  free(h);
  return s;
}
}  // namespace sdk
