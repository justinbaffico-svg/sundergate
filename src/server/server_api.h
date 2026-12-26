#pragma once
#include "core/math.h"
extern "C" {
// Each room owns a separate module instance. Pass five kit bytes, 255 for random.
// Returned pointers are module-owned. Consume a frame before the next call.
void srv_init(sg::u32 seed, int difficulty, const sg::u8* kits);
void srv_human(int slot, int active);
sg::u8* srv_buffer();
int srv_input(int slot, int len);
int srv_step();
const sg::u8* srv_frame(int slot);
int srv_size();
int srv_pending(int slot);
sg::u32 srv_tick();
sg::u32 srv_hash();
int srv_kit(int slot);
}
#ifndef __EMSCRIPTEN__
namespace sg {
class Sim;
const Sim& serverForTest();
} // namespace sg
#endif
