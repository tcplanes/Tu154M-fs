#pragma once
#include "uns.h"

namespace t154 {
namespace avx {
namespace uns {

struct DlCp { int min = -1, mrn = -1; Str<4> ra; bool has = false; };
struct DlMsg {
  S16 from; S8 type; Str<240> text; double time = 0; Str<4> dir = "UP"; bool new_ = true;
  DlCp cp; S16 answered; bool standby = false; S16 reply; int seq = 0;
};
enum DlCb { CB_NONE, CB_PAGE };
struct DlReq { S8 kind; S16 to; Str<256> packet; int cb = CB_NONE; };
struct Dl {
  int status = 0; Str<40> logon; S16 callsign;
  S16 station; S16 cpdlc; S16 cpdlc_state = "OFF"; S16 cpdlc_pending; int min = 1;
  S16 cpdlc_next; Str<28> cpdlc_name; double cpdlc_wait = 0;
  int nq = 0; DlReq queue[16]; int ninbox = 0; DlMsg inbox[40];
  double poll_t = 20; bool busy = false; double busy_t = 0; S16 last_result; bool enabled = false; int unread = 0;
  int ntwx = 0; S8 twx[5]; bool twx_waiting = false;
};
extern Dl DL;
struct SbFix { S16 id; double lat = 0, lon = 0; S16 via; S8 typ; };
struct SbOfp { S8 orig, dest; int n = 0; SbFix fixes[250]; Str<400> route; S16 flt; double crz = NIL; S16 cs; double cpt_time = 0; };
struct Sb { bool busy = false; bool has_ofp = false; SbOfp ofp; Str<24> err; double t = 0; };
extern Sb SB;
void dl_init();
bool dl_send(const char *kind, const char *to, const char *packet, int cb = CB_NONE);
DlMsg *cpdlc_downlink(const char *text, const char *ra, int mrn);
bool cpdlc_logon(const char *station);
void cpdlc_logoff();
void cpdlc_respond(DlMsg &m, const char *answer);
bool cpdlc_open(const DlMsg &m);
void dl_update(double dt);
void dl_pdc(const char *station, const char *stand, const char *atis);
void dl_info(const char *kind, const char *icao);
void dl_telex(const char *to, const char *text);
bool sb_fetch();
bool sb_load(const char **err);
void dl_msg_all(const char *text, int lvl);

struct PltFix { S8 id; double alt = NIL; bool ovfly = false; };
struct PltRwy { S8 icao; S8 rw; double lat = 0, lon = 0, elev = 0, crs = NIL; };
struct PltProc {
  S8 icao; int kind = 0; S8 name; S8 rw; int n = 0; PltFix fixes[20];
  S8 typ; PltFix opt, faf; double eoa_alt = NIL; int nm = 0; PltFix missed[8];
};
struct PltDb {
  int napt = 0; Wpt apt[16]; int nalign = 0; Wpt align[16];
  int nrwy = 0; PltRwy rwy[32]; int nproc = 0; PltProc proc[32];
};
extern PltDb PLTDB;
extern int PLTDB_ver;
void pltdb_loaded();
const navdb::Cifp *cifp_m(const char *icao, navdb::CifpState *st = nullptr);
const Wpt *plt_airport(const char *icao);
const Wpt *plt_align(const char *id);
struct PeCtx { S8 id; bool has_pos = false; double lat = 0, lon = 0, elev = NIL; Str<40> name; S8 old; };
struct PrCtx { S8 icao, rw; bool has_pos = false; double lat = 0, lon = 0, elev = NIL, crs = NIL; };
struct PpCtx { int kind = 0; S8 icao, name, rw, old; int n = 0; PltFix fixes[20]; };
struct PaCtx { S8 icao, rw, typ = "RNV", old; PltFix opt, faf; double eoa_alt = NIL; int nm = 0; PltFix missed[8]; };

typedef void (*WptCb)(const Wpt &w);
struct WiCtx { bool has = false; int n = 0; Wpt cands[32]; int i = 1; WptCb cb = nullptr; bool info = false; S16 ret_page; int ret_sub = 1; };
struct AwyCtx { bool has = false; S16 name; int pos = 0; bool has_entry = false; Wpt entry; int n = 0; S8 list[200]; int ver = -1; };
struct DepCtx { S8 rwy; S16 sid, trans; };
struct ArrCtx { S16 star, strans, app, atrans; S8 rwy; };
enum { LK_NONE, LK_APT, LK_VOR, LK_NDB, LK_INT, LK_FPL, LK_PLT, LK_AWY, LK_RDR };
struct Ctx {
  WiCtx wi; S16 after_wi; bool want_nx = false; int ins_pos = 0; bool stby_armed = false; bool init_xfl = false;
  bool has_hold_fix = false; Wpt hold_fix;
  bool hd_has = false, hd_ln = false; Hold hd;
  bool has_pv = false; Wpt pv_w;
  S8 dto_dir = "AUTO"; S16 fpl_mode = "NORMAL"; bool clr_armed = false;
  AwyCtx awy;
  int list_kinds = 0;
  DepCtx dep; ArrCtx arr;
  int lk = LK_VOR; int nll = 0; Wpt ll[MAXI]; S16 lfrom;
  S8 def_id; bool def_has_w = false; double def_lat = 0, def_lon = 0; S32 def_pbd, def_rr;
  double fconv = NIL; bool sb_load_armed = false;
  bool pdc_has = false; S8 pdc_st, pdc_stand, pdc_atis;
  bool wx_has = false; S8 wx; int wx_armed = 0; bool wxq_has = false; int wxq_k = 0; S8 wxq_kind, wxq_icao; double wxq_t = 0;
  S16 atc; S16 tx_to; Str<32> tx; bool log_clr_armed = false; int dlm = 0; int cp_armed = 0;
  bool d3sel = false, adc_xfl = false; bool hp_has = false; double hp_lat = 0, hp_lon = 0; bool dp_has = false; Wpt dp_w;
  S8 nd_kind; bool nd_has_apt = false; Wpt nd_apt; S8 nd_rwy; S16 nd_proc, nd_trans; S8 nd_fix, nd_awy;
  bool inv_armed = false; double fman_ff = NIL, fman_gs = NIL; bool fman_has_alt = false; Wpt fman_alt;
  Str<28> verr; int vslot = 1; double tc_alt = NIL;
  PeCtx pe; PrCtx pr; PpCtx pp; PaCtx pa;
  bool stest = false; double stest_t = 0; bool video = false; S16 sw_to; int dimw = 0;
  S8 nl_cur; double nm_since = NIL; S16 nm_mode; int cabin = 0; double cabin_z = 0;
  bool dp_np = false; double dp_nlat = 0, dp_nlon = 0; bool dp_verify = false;
  S8 twx; bool sg_has = false; S8 sg_fr, sg_to; bool sg_req = false; bool wa_has = false; int nwa = 0; S8 wa[5]; bool wa_req = false;
  S8 sync_arm; int vchain = 0; bool vto_pend = false; int vto_pend_it = 0; S8 vto_pend_f;
  int ndv = 0; Wpt dv[12]; bool plnlang = false; bool etp_has[4] = {false, false, false, false}; Wpt etp[4];
  double cpr_alt = NIL; S16 cpr_spd; S8 cpr_dto; Str<24> cpr_free; S16 cpr_due;
  S8 cp_stn; bool cp_off_armed = false; int dlm_ret = 0; S16 dlm_ret_page; int dlm_ret_sub = 1;
  bool xsel_has = false; S8 xsel_kind; int xsel_src = 0; bool xfr_has = false; S8 xfr_kind; double xfr_t = 0; int xfr_from = 2;
  int g[16] = {0};
  double gd[8] = {0};
  S32 gs[4];
};


struct Tcomp { bool on = false; double temp = NIL, elev = NIL; S16 app; };
struct RdrW { Wpt w; int n = 0; };
struct Tune { int radio = 1; int pend = 0; S8 next_cur; };
struct Extra {
  Tcomp tcomp;
  int nrdr = 0; RdrW rdr[25];
  double bias_dlat = 0, bias_dlon = 0, bias_t = NIL;
  Tune tune;
};
#define XT (*CUR->x)
Wpt radar_wpt_add(double lat, double lon);
bool rdr_lookup(const char *id, Wpt *out);
double tcomp_corr(double alt, double t0, double elev);
void tcomp_cancel();
void pos_bias_apply();
int fms_nav_id();
int mfd_src_id();
int fms_other_id();
bool fms_dual();
const char *fms_label(const char *s);
void fms_relabel(View &v);
bool fms_xfr_active();
int fms_xfr_from();
void fms_inst_tick(double dt);
void fms_pair_tick(double dt);
void fms_sw_check(bool had_load);
void fms_page_check();
void fms_nav_outputs_off();
void fms_press(int id, const char *name);
bool xfill_avail(const char *kind);
void fms_xfill(const char *kind);
bool xfill_menu_avail();
bool fms_sync_cfg();
bool fms_sync_init(const char *dir);
void fms_select_indep();
const char *fms_txt(int n);
bool fms_indep_mark();
void fms2_save_tick(double dt);
void fms2_save_now();
struct Pair { bool sync = false, indep = false; int acc[3] = {0, 0, 0}; int seq = 0; };
extern Pair PAIR;
bool load_sections(const char *data, unsigned len, bool (*sink)(const char *tag, const unsigned char *b, unsigned n));

}
}
}
