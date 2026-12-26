// STAND-IN (gameplay lane replaces this).
#include "sim/sim.h"
namespace sg {
MoveParams moveParamsFor(const Hero& h, u32) { MoveParams p; p.speed = h.moveSpeed; p.height = heroDef(h.kit).height; p.radius = heroDef(h.kit).radius; return p; }
void stepMovement(MoveState& m, const InputCmd& in, const MoveParams& p, const World& w, u32 tick, float dt) {
  float k = damp(m.grounded ? 14 : 4, dt); m.vel.x += (in.moveX * p.speed - m.vel.x) * k; m.vel.z += (in.moveZ * p.speed - m.vel.z) * k; m.vel.y -= p.gravity * dt;
  if ((in.buttons & BTN_JUMP) && m.grounded) m.vel.y = p.jumpSpeed;
  m.pos += m.vel * dt; Vec3 n; bool g; w.resolveCapsule(m.pos, p.radius, p.height, n, g); m.grounded = g; if (g && m.vel.y < 0) { m.vel.y = 0; m.coyoteTick = tick; } m.yaw = in.yaw; m.pitch = in.pitch;
}
}  // namespace sg
