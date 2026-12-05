// read-only SimConnect probe: prints L:vars of the user aircraft once (no writes)
#include <windows.h>
#include <SimConnect.h>
#include <cstdio>
#include <vector>
#include <string>
int main(int argc, char **argv) {
  HANDLE h = 0;
  if (FAILED(SimConnect_Open(&h, "lprobe", nullptr, 0, 0, 0))) { printf("no sim\n"); return 1; }
  std::vector<std::string> n;
  for (int i = 1; i < argc; i++) n.push_back(argv[i]);
  for (auto &s : n) SimConnect_AddToDataDefinition(h, 1, ("L:" + s).c_str(), "number", SIMCONNECT_DATATYPE_FLOAT64);
  SimConnect_RequestDataOnSimObject(h, 1, 1, SIMCONNECT_OBJECT_ID_USER, SIMCONNECT_PERIOD_ONCE);
  for (int t = 0; t < 300; t++) {
    SIMCONNECT_RECV *r; DWORD sz;
    while (SUCCEEDED(SimConnect_GetNextDispatch(h, &r, &sz))) {
      if (r->dwID == SIMCONNECT_RECV_ID_SIMOBJECT_DATA) {
        double *v = (double *)&((SIMCONNECT_RECV_SIMOBJECT_DATA *)r)->dwData;
        for (size_t i = 0; i < n.size(); i++) printf("%-28s %g\n", n[i].c_str(), v[i]);
        SimConnect_Close(h); return 0;
      }
      if (r->dwID == SIMCONNECT_RECV_ID_EXCEPTION) printf("exception %lu\n", ((SIMCONNECT_RECV_EXCEPTION *)r)->dwException);
    }
    Sleep(10);
  }
  printf("timeout\n"); SimConnect_Close(h); return 1;
}
