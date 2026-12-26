// STAND-IN (net lane replaces this).
#include "sim/sim.h"
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#else
#define EMSCRIPTEN_KEEPALIVE
#endif
static sg::Sim* gSim = nullptr;
extern "C" { EMSCRIPTEN_KEEPALIVE void srv_init(unsigned seed) { delete gSim; gSim = new sg::Sim; sg::MatchConfig c; c.seed = seed; gSim->init(c); } EMSCRIPTEN_KEEPALIVE void srv_step() { if (gSim) gSim->step(); } }
