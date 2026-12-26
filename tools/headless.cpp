// STAND-IN (bots lane replaces this): runs a match without graphics.
#include <chrono>
#include <cstdio>
#include <memory>
#include "sim/sim.h"
int main() { auto s = std::make_unique<sg::Sim>(); s->init({}); auto t = std::chrono::steady_clock::now(); for (int i = 0; i < 1800; i++) { s->step(); s->world.events().clear(); s->world.dirtyChunks().clear(); } double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count(); printf("%.3f ms/tick\n", ms / 1800); }
