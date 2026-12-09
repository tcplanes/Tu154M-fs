#pragma once
#include <cstdint>

namespace t154 {
namespace avx {
namespace navdb {

enum { T_AIRPORT = 1, T_NDB = 2, T_VOR = 4, T_ILS = 8, T_LOC = 16, T_GS = 32, T_OM = 64, T_MM = 128, T_IM = 256, T_FIX = 512, T_DME = 1024 };
enum Kind { K_FIX, K_NDB, K_VOR, K_DME, K_APT, K_OTHER };

struct Rec {
  double lat, lon;
  float elev_m;
  float hdg;
  int32_t freq;
  uint16_t type;
  uint8_t row;
  uint8_t kind;
  char id[8];
  char region[4];
  char apt[8];
  const char *name;
};

void start();
void tick();
bool all_loaded();
bool idx_ready();
bool awy_ready();
bool hold_ready();
bool xplm_ready();
const char *cycle();
const char *eff();

int count();
const Rec *rec(int ref);
const char *navaid_name(int ref);
int find(const char *name, const char *id, const double *lat, const double *lon, const int *freq, int typemask);
int first_of_type(int type);
int last_of_type(int type);

int lookup(const char *id, const Rec **out, int max);

struct Hold { char id[8], region[4], apt[8]; double inbd, leg_min, leg_nm; char turn; double mina, maxa, spd; };
const Hold *published_hold(const char *id, const char *region  );

struct AwySeg { char a[8], ra[4], b[8], rb[4]; char dir; };
int airway_segments(const char *name, const AwySeg **out, int max);
bool airway_exists(const char *name);
int airways_at(const char *id, const char **out, int max);
int n_airways();
int n_idents();

enum { CIFP_SID, CIFP_STAR, CIFP_APPCH };
struct CifpLeg {
  int seq; char rtype[4]; char fix[8], region[4], sect[4]; char desc[8]; char turn[4]; char pt[4]; char nav[8], nav_region[4];
  double arc_r, theta, rho, crs;
  double dist, time;
  char altd[4]; double alt1, alt2;
  double spd; char center[8], center_region[4];
};
struct CifpTrans { char name[12]; int n; const CifpLeg *const *legs; };
struct CifpProc { char name[12]; int n_trans; const CifpTrans *trans; };
struct CifpRwy { char id[8]; double lat, lon, elev; double hdg, len; bool hdg_done; };
struct Cifp {
  int n_proc[3]; const CifpProc *proc[3];
  int n_rwy; CifpRwy *rwy;
};
enum CifpState { CIFP_PENDING, CIFP_MISSING, CIFP_READY };
const Cifp *cifp(const char *icao, CifpState *state = nullptr);
const CifpProc *cifp_proc(const Cifp *P, int kind, const char *name);
const CifpTrans *cifp_trans(const CifpProc *p, const char *name);
void cifp_drop_all();
void reload();
CifpRwy *cifp_rwy(const Cifp *P, const char *id);

struct Provider {
  void (*fix_routes)(const char *id, const char *region);
  void (*airway_walk)(const char *name, const char *id, const char *region);
};
void set_provider(const Provider *p);
void want_fix(const char *id, const char *region  );
void want_airway(const char *name, const char *id, const char *region);
void add_awy_seg(const AwySeg &s, const char *name);
void add_hold(const Hold &h);
void awy_busy(int delta);
int awy_version();

bool magvar(double lat, double lon, double *var);
struct Rsbn { int chan; char name[40]; char id[4]; double freq, lat, lon, elev; };
int rsbn_count();
const Rsbn *rsbn(int i);

}
}
}
