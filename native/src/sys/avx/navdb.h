// Tu-154M native, AVX: navigation database (PRIVATE nav data: the user's X-Plane files packed by host/tools/navpack.js,
// never published). Replaces, natively:
//   * XPLMNavigation for the SASL nav API (sasl.findNavAid / getNavAidInfo / findFirstNavAidOfType ...), as the host
//     build's host/lua/host/navdb.lua did: earth_aptmeta.dat airports + earth_nav.dat navaids + earth_fix.dat fixes
//   * uns1/uns_navdb.lua NAVDB: ident index (fixes, NDB/VOR/DME), holdings, airways, CIFP procedures (on demand)
//   * mag_dec.dat magnetic variation grid, rsbn.dat (aircraft files)
// Files are read through avx::read_file (AVX-4, async). Parsing is spread over frames in navdb::tick() (budget per
// frame), allocation happens only while loading (never in steady-state update()).
#pragma once
#include <cstdint>

namespace t154 {
namespace avx {
namespace navdb {

// XPLMNavType bits
enum { T_AIRPORT = 1, T_NDB = 2, T_VOR = 4, T_ILS = 8, T_LOC = 16, T_GS = 32, T_OM = 64, T_MM = 128, T_IM = 256, T_FIX = 512, T_DME = 1024 };
enum Kind { K_FIX, K_NDB, K_VOR, K_DME, K_APT, K_OTHER };   // UNS kinds ("FIX", "NDB", "VOR", "DME", "APT")

struct Rec {
  double lat, lon;
  float elev_m;          // airports / navaids (XPLM height, m)
  float hdg;             // earth_nav column 7 (ILS course / VOR slaved variation)
  int32_t freq;          // earth_nav frequency column (10 kHz units for VOR/ILS, kHz for NDB)
  uint16_t type;         // T_* bit
  uint8_t row;           // earth_nav row code (0 = airport / fix)
  uint8_t kind;          // Kind
  char id[8];
  char region[4];
  char apt[8];           // fix / navaid airport column ("ENRT" for fixes stored as "")
  const char *name;      // navaid name / airport ICAO (pool string, never null)
};

void start();            // request the files (system init)
void tick();             // parse budget per frame (called by uns1 / nvu updates, cheap when idle)
bool all_loaded();        // every file done (loaded or missing)
bool idx_ready();        // NAVDB.idx_ready: fixes + navaids indexed
bool awy_ready();
bool hold_ready();
bool xplm_ready();       // airports + navaids loaded (XPLM API usable)
const char *cycle();     // NAVDB.cycle ("----" when unknown)
const char *eff();       // NAVDB.eff

// ---- XPLM-like API (refs 0..count-1, -1 = XPLM_NAV_NOT_FOUND) ----
int count();
const Rec *rec(int ref);
// GFX-2: ident of navaid ref (tu154b2/custom/radio/app_names[] holds XPLM refs), "" when unknown
const char *navaid_name(int ref);
// XPLMFindNavAid(nameFragment, idFragment, lat, lon, freq, typeMask): pointers may be null (= nil)
int find(const char *name, const char *id, const double *lat, const double *lon, const int *freq, int typemask);
int first_of_type(int type);
int last_of_type(int type);

// ---- UNS NAVDB ident index: records of ident `id` in xp154 order (fixes first, then NDB / VOR / DME, file order) ----
int lookup(const char *id, const Rec **out, int max);

// ---- holdings (earth_hold.dat) ----
struct Hold { char id[8], region[4], apt[8]; double inbd, leg_min, leg_nm; char turn; double mina, maxa, spd; };
const Hold *published_hold(const char *id, const char *region /* null = any */);

// ---- airways (earth_awy.dat) ----
struct AwySeg { char a[8], ra[4], b[8], rb[4]; char dir; };
// segments of airway `name` in file order; returns count (<= max)
int airway_segments(const char *name, const AwySeg **out, int max);
bool airway_exists(const char *name);
// airway names at fix `id`, sorted; returns count
int airways_at(const char *id, const char **out, int max);
int n_airways();
int n_idents();

// ---- CIFP (CIFP/<ICAO>.dat, parsed on demand, async) ----
enum { CIFP_SID, CIFP_STAR, CIFP_APPCH };
struct CifpLeg {
  int seq; char rtype[4]; char fix[8], region[4], sect[4]; char desc[8]; char turn[4]; char pt[4]; char nav[8], nav_region[4];
  double arc_r, theta, rho, crs;      // NaN = nil
  double dist, time;                  // dist NaN when the leg is timed (time set), time NaN otherwise
  char altd[4]; double alt1, alt2;    // NaN = nil
  double spd; char center[8], center_region[4];
};
struct CifpTrans { char name[12]; int n; const CifpLeg *const *legs; };
struct CifpProc { char name[12]; int n_trans; const CifpTrans *trans; };   // trans in xp154 torder
struct CifpRwy { char id[8]; double lat, lon, elev; double hdg, len; bool hdg_done; };
struct Cifp {
  int n_proc[3]; const CifpProc *proc[3];   // in xp154 P.order[kind]
  int n_rwy; CifpRwy *rwy;                  // sorted by id
};
enum CifpState { CIFP_PENDING, CIFP_MISSING, CIFP_READY };
// load_cifp(): nullptr while pending (request started, *state = CIFP_PENDING) or when the airport has no file
const Cifp *cifp(const char *icao, CifpState *state = nullptr);
const CifpProc *cifp_proc(const Cifp *P, int kind, const char *name);
const CifpTrans *cifp_trans(const CifpProc *p, const char *name);
void cifp_drop_all();
void reload();           // drop everything and read the nav files again (the shared cockpit guest takes the host's files)    // forget every parsed airport (fetched again on the next request) - shared cockpit data source switch
CifpRwy *cifp_rwy(const Cifp *P, const char *id);

// ---- on-demand data from the simulator (exe bridge nav_sc.cpp: MSFS facilities through SimConnect). No provider = the
// files above only (desk / wasm builds). With a provider, airways and holds are not in a file: they are asked for when
// the FMS needs them and arrive a moment later (main thread); awy_ready() is false while an airway is being fetched.
struct Provider {
  void (*fix_routes)(const char *id, const char *region);                      // airways + holds through one fix
  void (*airway_walk)(const char *name, const char *id, const char *region);   // the whole airway, starting at this fix
};
void set_provider(const Provider *p);
void want_fix(const char *id, const char *region /* "" = any */);              // once per fix
void want_airway(const char *name, const char *id, const char *region);        // once per airway + start fix
void add_awy_seg(const AwySeg &s, const char *name);                           // provider results (deduplicated)
void add_hold(const Hold &h);
void awy_busy(int delta);                                                      // fetches in flight
int awy_version();                                                             // bumped by every new segment

// ---- aircraft files ----
bool magvar(double lat, double lon, double *var);   // false when mag_dec.dat missing (xp154 nil)
struct Rsbn { int chan; char name[40]; char id[4]; double freq, lat, lon, elev; };
int rsbn_count();
const Rsbn *rsbn(int i);

}  // namespace navdb
}  // namespace avx
}  // namespace t154
