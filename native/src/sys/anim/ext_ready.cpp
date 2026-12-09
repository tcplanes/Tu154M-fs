#include "../../core/t154.h"
#include "../../core/core_int.h"

namespace t154 {
namespace ext_ready {
static double *p_ready;
static void init() { p_ready = slot_of("tu154b2/custom/HOST_READY", -1); *p_ready = 1; }
static void update() { *p_ready = 1; }
}
}

T154_SYSTEM(ext_ready, 111, ::t154::ext_ready::init, ::t154::ext_ready::update)
