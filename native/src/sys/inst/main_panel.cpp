#include "inst.h"

namespace t154 { namespace inst {

static uint32_t gRnd = 0x9E3779B9u;
double rnd01() { gRnd ^= gRnd << 13; gRnd ^= gRnd >> 17; gRnd ^= gRnd << 5; return (gRnd >> 8) * (1.0 / 16777216.0); }

#define MOD(n) namespace n { void init(); void update(); }
#define MOD2(n) namespace n { void init(); void update_l(); void update_r(); }
MOD(vers) MOD(sc_controls) MOD(achs1) MOD(clock24) MOD(mech_aneroid) MOD(svs) MOD(termo) MOD(uvid_15fk) MOD(mach_meters)
MOD(uap14) MOD(eup53) MOD(agr) MOD2(pkp) MOD(mgv) MOD(bkk) MOD2(vbe) MOD2(rv5) MOD(door_panel) MOD(usvp)
MOD2(km5) MOD(gyro) MOD(ush3) MOD(bgmk) MOD(tks_panel) MOD(tks_fails) MOD2(pnp) MOD2(rmi) MOD(diss_panel) MOD(diss_logic)
MOD(rsbn_panel) MOD(rsbn_logic) MOD2(vhf) MOD2(course_mp) MOD2(ark15) MOD(spu) MOD(mrp) MOD(radio_fails) MOD(dme_display)

static void init_a() {
  vers::init(); sc_controls::init(); achs1::init(); clock24::init(); mech_aneroid::init(); svs::init(); termo::init();
  uvid_15fk::init(); mach_meters::init(); uap14::init(); eup53::init(); agr::init(); pkp::init(); mgv::init(); bkk::init();
  vbe::init(); rv5::init(); door_panel::init();
}
static void update_a() {
  vers::update(); sc_controls::update(); achs1::update(); clock24::update(); mech_aneroid::update(); svs::update();
  termo::update(); uvid_15fk::update(); mach_meters::update(); uap14::update(); eup53::update(); agr::update();
  pkp::update_l(); pkp::update_r(); mgv::update(); bkk::update(); vbe::update_l(); vbe::update_r();
  rv5::update_l(); rv5::update_r(); door_panel::update();
}

static void init_b() {
  km5::init(); gyro::init(); ush3::init(); bgmk::init(); tks_panel::init(); tks_fails::init(); pnp::init(); rmi::init();
  diss_panel::init(); diss_logic::init(); usvp::init(); rsbn_panel::init(); rsbn_logic::init(); vhf::init(); course_mp::init();
  ark15::init(); spu::init(); mrp::init(); radio_fails::init(); dme_display::init();
}
static void update_b() {
  km5::update_l(); km5::update_r(); gyro::update(); ush3::update(); bgmk::update(); tks_panel::update(); tks_fails::update();
  pnp::update_l(); pnp::update_r(); rmi::update_l(); rmi::update_r();
  diss_panel::update(); diss_logic::update(); usvp::update(); rsbn_panel::update(); rsbn_logic::update();
  vhf::update_l(); vhf::update_r(); course_mp::update_l(); course_mp::update_r(); ark15::update_l(); ark15::update_r();
  spu::update(); mrp::update(); radio_fails::update(); dme_display::update();
}

MOD(misc_lamps) MOD(water_panel) MOD(misc_fails)
}}
namespace t154 { namespace absu {
namespace commands { void init(); }
#define AMOD(n) namespace n { void init(); void update(); }
AMOD(panel) AMOD(mode) AMOD(controls) AMOD(at) AMOD(indicator) AMOD(fails) AMOD(integrator) AMOD(svk) AMOD(ppn)
#undef AMOD
namespace ra56 { void init(); void update_pitch(); void update_roll(); void update_yaw(); }
}}
namespace t154 { namespace inst {
static void init_c() {
  namespace A = ::t154::absu;
  A::commands::init(); A::panel::init(); A::mode::init(); A::controls::init(); A::at::init(); A::indicator::init();
  A::fails::init(); A::ra56::init(); A::integrator::init(); A::svk::init(); A::ppn::init();
  misc_lamps::init(); water_panel::init();
}
static void update_c() {
  namespace A = ::t154::absu;
  A::panel::update(); A::mode::update(); A::controls::update(); A::at::update(); A::indicator::update(); A::fails::update();
  A::ra56::update_pitch(); A::ra56::update_roll(); A::ra56::update_yaw(); A::integrator::update(); A::svk::update();
  A::ppn::update();
  misc_lamps::update(); water_panel::update();
}
static void init_d() { misc_fails::init(); }
static void update_d() { misc_fails::update(); }

}}

T154_SYSTEM(main_panel_a, 91, ::t154::inst::init_a, ::t154::inst::update_a)
T154_SYSTEM(main_panel_b, 93, ::t154::inst::init_b, ::t154::inst::update_b)
T154_SYSTEM(main_panel_c, 96, ::t154::inst::init_c, ::t154::inst::update_c)
T154_SYSTEM(main_panel_d, 99, ::t154::inst::init_d, ::t154::inst::update_d)
