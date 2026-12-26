// STAND-IN (gameplay lane replaces this): heroes run about and basics carve the ground.
#include "sim/sim.h"
namespace sg {
static BotMemory gMem[MAX_HEROES];
void Sim::init(const MatchConfig& cfg) {
  cfg_ = cfg; rng = Rng(cfg.seed); s = MatchState{}; world.init(cfg.seed); s.phase = PH_PLAYING;
  for (int i = 0; i < MAX_HEROES; i++) { Hero& h = s.heroes[i]; h.kit = cfg.slots[i].kit == KIT_NONE ? u8(i) : cfg.slots[i].kit; h.team = i < 5 ? BLUE : RED; h.isBot = cfg.slots[i].isBot; h.alive = 1;
    h.maxHp = h.hp = heroDef(h.kit).hp; h.moveSpeed = heroDef(h.kit).moveSpeed; h.mv.pos = {h.team == BLUE ? -20.f : 20.f, 2, float(i % 5) * 3 - 6}; }
  float xs[3] = {26, 48, 72}; for (int i = 0; i < 6; i++) { Structure& x = s.structures[i]; x.alive = 1; x.team = i < 3 ? BLUE : RED; x.type = u8(i % 3); x.vulnerable = i % 3 == 0; x.pos = {(i < 3 ? -1 : 1) * xs[i % 3], 0, 0}; x.hp = x.maxHp = 3000; x.yaw = i < 3 ? 0 : PI; }
}
void Sim::setInput(int h, const InputCmd& in) { if (h >= 0 && h < MAX_HEROES) in_[h] = in; }
void Sim::setBot(int h, bool b) { s.heroes[h].isBot = b; }
void Sim::step() {
  events_.clear(); ops_.clear(); s.tick++;
  for (int i = 0; i < MAX_HEROES; i++) { Hero& h = s.heroes[i]; if (h.isBot) in_[i] = botThink(s, world, i, cfg_.difficulty, gMem[i], rng); stepMovement(h.mv, in_[i], moveParamsFor(h, s.tick), world, s.tick, DT); h.lastSeq = in_[i].seq;
    u8 an = length(Vec3{h.mv.vel.x, 0, h.mv.vel.z}) > .5f ? AN_RUN : AN_IDLE; if (an != h.anim) { h.anim = an; h.animTick = s.tick; }
    if ((in_[i].buttons & BTN_BASIC) && s.tick >= h.readyAt[0]) { h.readyAt[0] = s.tick + 18; Vec3 p = in_[i].aim; p.y = std::max(p.y, 0.f); if (std::fabs(p.x) < 60) { terrain({OP_CARVE, MT_ROCK, p, 1.4f}); GameEvent e; e.type = EV_EXPLOSION; e.pos = p; e.value = 2; e.kit = h.kit; emit(e); } }
    if (h.mv.pos.y < RIFT_KILL_Y) { h.mv.pos = {h.team == BLUE ? -40.f : 40.f, 2, 0}; h.mv.vel = {}; } }
  world.step(s.tick);
}
}  // namespace sg
