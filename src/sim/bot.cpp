// STAND-IN (bots lane replaces this).
#include "sim/sim.h"
namespace sg {
InputCmd botThink(const MatchState& s, const World& w, int hero, int, BotMemory&, Rng& rng) {
  const Hero& h = s.heroes[hero]; InputCmd c; Vec3 d = w.flowDir(h.team, h.mv.pos); if (std::fabs(h.mv.pos.x) < 6) d = {0, 0, std::sin(s.tick * .03f + hero)};
  c.moveX = d.x; c.moveZ = d.z; c.yaw = h.team == BLUE ? 0 : PI; c.aim = h.mv.pos + dirFromYawPitch(c.yaw, 0) * 12; if (rng.f() < .1f) c.buttons = BTN_BASIC; return c;
}
}  // namespace sg
