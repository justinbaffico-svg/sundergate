#include "test.h"
#include "sim/combat.h"
#include <chrono>
#include <cstring>
#include <memory>
#include <type_traits>

using namespace sg;
namespace {
static_assert(std::is_trivially_copyable_v<MatchState> && std::is_standard_layout_v<MatchState>);
bool finite3(Vec3 v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }
bool seen(const Sim& sim, u8 type, EntityId src = ID_NONE, int slot = -1) {
  for (auto& e : sim.events())
    if (e.type == type && (src == ID_NONE || src == e.src) && (slot < 0 || slot == e.slot)) return true;
  return false;
}
void tick(Sim& sim, int count = 1) {
  for (int i = 0; i < count; i++) {
    sim.step();
    sim.world.events().clear();
    sim.world.dirtyChunks().clear();
  }
}
std::unique_ptr<Sim> duel(int kit = ODESSA, int target = BRAKKA, float range = 2) {
  MatchConfig cfg;
  cfg.standIn = false;  // fixtures hold heroes still on purpose
  for (auto& item : cfg.slots) item.isBot = 0;
  cfg.slots[0].kit = kit;
  cfg.slots[5].kit = target;
  auto sim = std::make_unique<Sim>();
  sim->init(cfg);
  for (int i = 0; i < MAX_HEROES; i++)
    if (i != 0 && i != 5) sim->s.heroes[i].alive = 0;
  auto& a = sim->s.heroes[0];
  auto& b = sim->s.heroes[5];
  a.level = 5;
  a.hp *= .5f;
  a.mv.pos = {0, .05f, 0};
  b.mv.pos = {range, .05f, 0};
  a.mv.grounded = b.mv.grounded = 1;
  return sim;
}
InputCmd aim(const Sim& sim, int slot) {
  InputCmd c;
  c.buttons = slot == SLOT_DASH ? BTN_DASH : 1 << slot;
  c.aim = sim.s.heroes[5].mv.pos + up(1);
  return c;
}
} // namespace
TEST(sim_idle_player_gets_a_stand_in) {
  Sim sim;
  MatchConfig cfg;
  cfg.slots[0] = {VOLTA, 0};
  sim.init(cfg);
  InputCmd still;
  auto run = [&](float seconds) {
    for (u32 i = 0; i < secs(seconds); i++) {
      still.seq++;
      sim.setInput(0, still);
      sim.step();
    }
  };
  run(Sim::IDLE_SECONDS - 1);
  CHECK(!sim.s.heroes[0].isBot);
  Vec3 before = sim.s.heroes[0].mv.pos;
  run(6);
  CHECK(sim.s.heroes[0].isBot);
  CHECK(distXZ(before, sim.s.heroes[0].mv.pos) > 4);  // the bot is really playing
  still.yaw += .2f;  // the player looks around: control returns at once
  run(.1f);
  CHECK(!sim.s.heroes[0].isBot);
  still.moveX = 1;  // holding a direction is not idling
  run(Sim::IDLE_SECONDS + 3);
  CHECK(!sim.s.heroes[0].isBot);
}
TEST(sim_towers_are_solid) {
  Sim sim;
  sim.init({});
  const Structure& tower = sim.s.structures[0];
  Vec3 pos = tower.pos + Vec3{-6, 0, 0}, vel{7, 0, 0};
  float closest = 100;
  for (int i = 0; i < 90; i++) {
    vel.x += (7 - vel.x) * .4f;
    pos += vel * DT;
    slideRoundStructures(pos, vel, .45f, sim.s);
    closest = std::min(closest, distXZ(pos, tower.pos));
  }
  CHECK(closest > 1.8f);
  CHECK(pos.x > tower.pos.x + 3);  // slid round rather than sticking
  pos = sim.s.structures[2].pos + Vec3{-3, 0, 0};
  vel = {7, 0, 0};
  for (int i = 0; i < 60; i++) {
    pos += vel * DT;
    slideRoundStructures(pos, vel, .8f, sim.s);
  }
  CHECK(pos.x > sim.s.structures[2].pos.x + 5);  // the portal is open
}
TEST(sim_replay_and_timing) {
  auto run = [](unsigned seed) {
    auto sim = std::make_unique<Sim>();
    MatchConfig cfg;
    cfg.seed = seed;
    sim->init(cfg);
    auto& s = sim->s;
    u32 digest = 0;
    int waves = 0, epochs = 0;
    auto start = std::chrono::steady_clock::now();
    while (s.phase != PH_ENDED && s.tick < secs(1200)) {
      tick(*sim);
      waves += seen(*sim, EV_WAVE);
      epochs += seen(*sim, EV_EPOCH);
      for (auto& h : s.heroes) {
        CHECK(finite3(h.mv.pos) && finite3(h.mv.vel) && std::isfinite(h.hp));
        CHECK(h.alive || h.respawnAt > s.tick || (s.phase == PH_ENDED && h.respawnAt == s.tick));
        CHECK(h.level <= 16 && h.augmentCount <= MAX_AUGMENTS);
        CHECK(!h.alive || h.mv.pos.y >= RIFT_KILL_Y);
        digest = hash32(digest + u32(std::abs(h.mv.pos.x) * 1000) + u32(std::abs(h.mv.pos.z) * 1000) + h.kills +
                        h.level + u32(h.hp));
      }
      for (auto& m : s.minions)
        if (m.alive) CHECK(finite3(m.pos) && std::isfinite(m.hp));
      for (auto& q : s.projectiles)
        if (q.alive) CHECK(finite3(q.pos) && finite3(q.vel) && q.dieTick >= s.tick);
      for (auto& z : s.zones)
        if (z.alive) CHECK(finite3(z.pos) && z.dieTick >= s.tick);
      for (auto& e : sim->events()) {
        CHECK(finite3(e.pos) && finite3(e.dir) && std::isfinite(e.value));
        digest = hash32(digest + e.src + e.type * 100 + e.dst + s.tick);
      }
    }
    double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() / s.tick;
    printf("Bot seed %u: %.4f ms/tick including World, %u ticks, %d waves, %d transitions, %u:%u kills, winner %u, "
           "digest %u\n",
           seed, ms, s.tick, waves, epochs, s.teamKills[0], s.teamKills[1], s.winner, digest);
    CHECK(s.phase == PH_ENDED && s.winner < NEUTRAL && s.tick == s.endTick && s.tick <= secs(1200));
    CHECK(seen(*sim, EV_MATCH_END));
    CHECK(waves > 1);
    tick(*sim);
    CHECK(s.tick == s.endTick && sim->events().empty());
    return hash32(digest + s.endTick + s.winner + sim->world.hash());
  };
  auto first = run(224);
  CHECK(run(224) == first);
}
TEST(sim_every_ability) {
  for (int kit = 0; kit < NUM_HERO_KITS; kit++)
    for (int slot = 0; slot <= 4; slot++) {
      auto sim = duel(kit);
      auto& s = sim->s;
      auto& h = s.heroes[0];
      auto& victim = s.heroes[5];
      auto& def = heroDef(kit).ability[slot];
      CHECK(*def.desc && strlen(def.desc) < 110);
      auto c = aim(*sim, slot);
      if (kit == BRAKKA && slot == 4) c.aim.x = 3;
      sim->setInput(0, c);
      tick(*sim);
      CHECK(seen(*sim, EV_CAST, 0, slot));
      CHECK(h.readyAt[slot] > s.tick && h.cdTicks[slot] == secs(def.cooldown));
      bool fill = false, impact = false, damage = false, heal = false, status = false, beam = false, carve = false;
      for (int n = 0; n < 100; n++) {
        for (auto& e : sim->events())
          if (e.src == 0) {
            impact |= e.type == EV_IMPACT || e.type == EV_EXPLOSION;
            damage |= e.type == EV_DAMAGE && e.dst == 5;
            heal |= e.type == EV_HEAL;
            status |= e.type == EV_STATUS;
            beam |= e.type == EV_BEAM;
          }
        for (auto& op : sim->ops()) {
          fill |= op.kind == OP_FILL;
          carve |= op.kind == OP_CARVE;
        }
        sim->setInput(0, n == 1 ? c : InputCmd{});
        tick(*sim);
        if (n == 1) {
          if (kit == SERAPH && slot == 1) {
            CHECK(seen(*sim, EV_CAST, 0, slot) && seen(*sim, EV_EXPLOSION, 0, slot));
            CHECK(h.readyAt[1] == 1 + secs(9));
          } else
            CHECK(!seen(*sim, EV_CAST, 0, slot));
        }
      }
      bool ok = damage;
      if ((kit == BRAKKA && slot == 2) || (kit == THORNE && slot == 3)) ok = fill && impact;
      if ((kit == NYX && slot == 3) || (kit == VOLTA && slot == 3) || (kit == KITSURA && slot == 2)) ok = status;
      if ((kit == THORNE && (slot == 2 || slot == 4)) || (kit == GRIMSHAW && slot == 3)) ok = heal;
      if ((kit == BRAKKA && (slot == 1 || slot == 4)) || (kit == ODESSA && (slot == 1 || slot == 4)) ||
          (kit == PIP && slot != 3) || (kit == GRIMSHAW && slot == 4) || (kit == CINDER9 && slot == 4))
        ok &= carve;
      if ((kit == VOLTA && !slot) || (kit == ODESSA && slot < 2)) ok &= beam;
      if (!ok)
        printf("  Missing effect: %s %s, hp %.2f, hit %d, status %d, beam %d, carve %d\n", heroDef(kit).name,
               def.name, victim.hp, damage, status, beam, carve);
      CHECK(ok);
    }
}

TEST(sim_prediction) {
  auto sim = duel();
  auto& h = sim->s.heroes[0];
  auto& m = h.mv;
  MoveState predicted = m;
  InputCmd input;
  input.buttons = BTN_DASH;
  input.moveZ = 1;
  for (u32 t = 1; t <= 8; t++) {
    stepMovement(predicted, input, moveParamsFor(h, t), sim->world, t, DT);
    sim->setInput(0, input);
    tick(*sim);
    CHECK(distance(predicted.pos, m.pos) < .001f);
  }
  CHECK(m.pos.z > 4.8f && h.readyAt[SLOT_DASH] == 1 + secs(7));
  m = {};
  m.pos = {0, .2f, 0};
  m.vel.y = -6;
  input = {};
  input.buttons = BTN_JUMP;
  auto p = moveParamsFor(h, 15);
  for (int t = 15; t <= 18; t++) stepMovement(m, input, p, sim->world, t, DT);
  CHECK(m.jumps == 1 && m.vel.y > 0);
  m = {};
  m.pos = {0, 3, 0};
  m.coyoteTick = 18;
  stepMovement(m, input, p, sim->world, 20, DT);
  CHECK(m.jumps == 1 && m.vel.y > 0);
  m.jumpHeld = 0;
  m.vel.y = -4;
  stepMovement(m, input, p, sim->world, 21, DT);
  CHECK(m.vel.y < 0);
  p.doubleJump = true;
  m.jumpHeld = 0;
  stepMovement(m, input, p, sim->world, 22, DT);
  CHECK(m.jumps == 2 && m.vel.y > 0);
}
TEST(sim_swept_collision_and_parry) {
  auto sim = duel(SERAPH, KITSURA, 5);
  auto& s = sim->s;
  auto& victim = s.heroes[5];
  auto fire = [&]() { SimOps(*sim).fire({0, SERAPH, 0}, {0, 1, 0}, {360, 0, 0}, 1, 100, .18f); };
  fire();
  tick(*sim);
  CHECK(victim.hp < victim.maxHp && seen(*sim, EV_IMPACT, 0));
  auto hp = victim.hp;
  SimOps(*sim).fire({0, SERAPH, 0}, {0, 1, 0}, {360, -240, 0}, 1, 100, .18f);
  tick(*sim);
  CHECK(hp == victim.hp && seen(*sim, EV_IMPACT, 0));
  for (auto& e : sim->events())
    if (e.type == EV_IMPACT && e.src == 0) CHECK(e.dst == ID_NONE && e.pos.x < 4);
  SimOps(*sim).status({5, KITSURA, 2}, 5, ST_PARRY, 1);
  fire();
  tick(*sim);
  CHECK(victim.hp == hp && seen(*sim, EV_IMPACT, 5, 2));
  tick(*sim);
  CHECK(seen(*sim, EV_DAMAGE, 5));
  SimOps(*sim).damage({0, SERAPH, 0}, 5, 10, true, true);
  CHECK(active(s.heroes[0], ST_STUN, s.tick));
}
TEST(sim_ring_and_assist) {
  auto sim = duel(NYX);
  auto& s = sim->s;
  auto& victim = s.heroes[5];
  tick(*sim);
  SimOps op(*sim);
  op.respawn(1);
  op.damage(op.from(1), 5, 55);
  op.damage(op.from(0, 1), 5, 60);
  s.heroes[0].readyAt[1] = 999;
  victim.mv.pos = {2, -15, 20};
  tick(*sim);
  CHECK(!victim.alive && s.heroes[0].kills == 1 && s.heroes[0].ringOuts == 1 && s.heroes[1].assists == 1);
  CHECK(s.heroes[0].readyAt[1] <= s.tick);
  CHECK(seen(*sim, EV_DEATH, 0));
  tick(*sim, victim.respawnAt - s.tick);
  CHECK(victim.alive && victim.hp == victim.maxHp);
  SimOps(*sim).damage(op.from(0), 5, 10);
  tick(*sim, secs(6));
  victim.mv.pos = {2, -15, 20};
  tick(*sim);
  CHECK(!victim.alive && s.heroes[0].kills == 1 && s.heroes[1].assists == 1);
}
TEST(sim_towers_and_gate) {
  auto sim = duel();
  tick(*sim);
  auto& s = sim->s;
  auto& outer = s.structures[3];
  auto& inner = s.structures[4];
  auto& gate = s.structures[5];
  auto& h = s.heroes[0];
  h.mv.pos = {20, 0, 0};
  auto& m = s.minions[0];
  m.team = BLUE;
  m.pos = {18, 0, 2};
  m.hp = 1000;
  m.alive = 1;
  tick(*sim);
  CHECK(outer.target == minionId(0) && seen(*sim, EV_BEAM, 203));
  tick(*sim, secs(.4f));
  CHECK(seen(*sim, EV_CAST, 203));
  SimOps op(*sim);
  op.damage(op.from(0), 5, 10);
  tick(*sim, secs(.66f));
  CHECK(outer.target == 0);
  CHECK(!op.damage(op.from(0), 204, 1e6f) && !op.damage(op.from(0), 205, 1e6f));
  op.damage(op.from(0), 203, 1e6f);
  CHECK(!outer.alive && inner.vulnerable && !gate.vulnerable);
  op.damage(op.from(0), 204, 1e6f);
  CHECK(!inner.alive && gate.vulnerable);
  op.damage(op.from(0), 205, 1e6f);
  CHECK(!gate.alive && s.phase == PH_ENDED && s.winner == BLUE);
}
TEST(sim_progression_and_cards) {
  CHECK(augmentCount() == 24);
  auto sim = duel();
  auto& s = sim->s;
  auto& h = s.heroes[0];
  h.level = 1;
  auto ult = aim(*sim, 4);
  sim->setInput(0, ult);
  tick(*sim);
  CHECK(!seen(*sim, EV_CAST, 0, 4));
  SimOps op(*sim);
  op.xp(0, 1500);
  tick(*sim);
  CHECK(h.level == 16 && h.offersQueued == 4 && h.offer[0] != 255);
  int card = h.offer[0];
  tick(*sim, secs(21));
  CHECK(h.offer[0] == card && !h.augmentCount);
  for (int k = 0; k < 5; k++) {
    CHECK(h.offer[0] != h.offer[1] && h.offer[0] != h.offer[2] && h.offer[1] != h.offer[2]);
    CHECK(!has(h, Augment(h.offer[0])));
    InputCmd cmd;
    cmd.buttons = BTN_AUG1;
    sim->setInput(0, cmd);
    tick(*sim);
    CHECK(seen(*sim, EV_AUGMENT, 0));
    sim->setInput(0, {});
    tick(*sim);
  }
  CHECK(h.augmentCount == 5 && h.offer[0] == 255);
  auto& bot = s.heroes[1];
  bot.isBot = 1;
  bot.offersQueued = 1;
  SimOps(*sim).offer(1, 0);
  s.tick += secs(20);
  SimOps(*sim).offer(1, 0);
  CHECK(bot.augmentCount == 1);
}
TEST(sim_relic_and_terrain_perks) {
  auto sim = duel();
  auto& s = sim->s;
  auto& h = s.heroes[0];
  h.augments[0] = LIFELINE;
  h.augments[1] = EXCAVATOR;
  h.augments[2] = QUARRY;
  h.augments[3] = AFTERBURNER;
  h.augmentCount = 4;
  float before = h.hp;
  sim->setInput(0, aim(*sim, 0));
  tick(*sim);
  CHECK(h.hp > before && !sim->ops().empty());
  sim->setInput(0, aim(*sim, 5));
  tick(*sim);
  CHECK(seen(*sim, EV_EXPLOSION, 0, SLOT_DASH));
  sim->setInput(0, {});
  tick(*sim, 8);
  auto& r = s.pickups[0];
  h.mv.pos = r.pos;
  before = h.hp;
  tick(*sim);
  CHECK(!r.active && r.respawnAt == s.tick + secs(40) && h.hp > before);
  h.mv.pos = {0, -15, 24};
  tick(*sim);
  CHECK(h.alive && h.mv.vel.y > 0 && seen(*sim, EV_EXPLOSION, 0));
  h.mv.pos = {0, -17, 24};
  tick(*sim);
  CHECK(!h.alive);
}
TEST(sim_transitions_titan_and_tiebreak) {
  auto sim = duel();
  auto& s = sim->s;
  s.tick = secs(480) - 1;
  s.epoch = 1;
  tick(*sim);
  CHECK(sundering(s) && seen(*sim, EV_SUNDER_WARN));
  s.heroes[0].mv.pos = {0, -15, 20};
  tick(*sim, SUNDER_WARN);
  CHECK(seen(*sim, EV_SUNDER_BLAST) && s.heroes[0].alive);
  tick(*sim, SUNDER_BLAST);
  CHECK(seen(*sim, EV_SUNDER_REBUILD));
  tick(*sim, SUNDER_REBUILD);
  CHECK(seen(*sim, EV_EPOCH) && seen(*sim, EV_TITAN_SPAWN));
  CHECK(s.titan.alive && s.titan.team == NEUTRAL);
  SimOps op(*sim);
  op.damage(op.from(0), ID_TITAN, 1e6f);
  CHECK(s.titan.alive && s.titan.team == BLUE && seen(*sim, EV_TITAN_CAPTURED));
  s.tick = secs(900) - 1;
  tick(*sim);
  CHECK(s.suddenDeath && seen(*sim, EV_SUDDEN_DEATH));
  s.tick = secs(1200) - 1;
  s.structures[5].hp = 5500;
  tick(*sim);
  CHECK(s.phase == PH_ENDED && s.winner == BLUE && s.endTick == secs(1200));
}

TEST(sim_combo_passives_and_charges) {
  auto sim = duel(KITSURA);
  auto& h = sim->s.heroes[0];
  auto c = aim(*sim, 1);
  sim->setInput(0, c);
  tick(*sim, 9);
  CHECK(h.charges[1] == 1 && h.passive >= 2);
  sim->setInput(0, {});
  tick(*sim);
  sim->setInput(0, aim(*sim, 1));
  tick(*sim);
  CHECK(h.charges[1] == 0 && h.readyAt[1] == 1 + secs(8));
  sim->setInput(0, {});
  tick(*sim, 1 + secs(8) - sim->s.tick);
  CHECK(h.charges[1] == 1);
  tick(*sim, secs(8));
  CHECK(h.charges[1] == 2);
  auto volta = duel(VOLTA);
  volta->setInput(0, aim(*volta, 0));
  tick(*volta, 1 + 3 * secs(.58f));
  CHECK(active(volta->s.heroes[5], ST_STUN, volta->s.tick));
  auto brakka = duel(BRAKKA);
  brakka->setInput(0, aim(*brakka, 0));
  tick(*brakka, 1 + 2 * secs(.54f));
  CHECK(brakka->s.heroes[5].mv.vel.x > 5);
  auto burn = duel(CINDER9);
  burn->setInput(0, aim(*burn, 0));
  tick(*burn, 25);
  CHECK(burn->s.heroes[0].passive > .3f);
  burn->setInput(0, {});
  tick(*burn, 50);
  CHECK(burn->s.heroes[0].passive == 0);
}
TEST(sim_armor_shield_difficulty_and_backstab) {
  auto measure = [](int difficulty, bool bot, bool behind) {
    auto sim = std::make_unique<Sim>();
    MatchConfig cfg;
    cfg.difficulty = difficulty;
    cfg.slots[0] = {NYX, u8(bot)};
    cfg.slots[5] = {ODESSA, 0};
    sim->init(cfg);
    auto& h = sim->s.heroes[5];
    h.mv.yaw = behind ? 0 : PI;
    SimOps op(*sim);
    op.shield(op.from(5), 5, 40, 5);
    op.damage(op.from(0), 5, 110);
    CHECK(h.shield == 0);
    return h.maxHp - h.hp + 40;
  };
  CHECK(std::abs(measure(DF_RECRUIT, true, false) - 85) < .01f);
  CHECK(std::abs(measure(DF_NIGHTMARE, true, false) - 115) < .01f);
  CHECK(std::abs(measure(DF_NIGHTMARE, false, false) - 100) < .01f);
  CHECK(std::abs(measure(DF_RECRUIT, false, true) - 135) < .01f);
}
TEST(sim_locks_and_healing) {
  auto sim = duel(THORNE, BRAKKA, 8);
  SimOps op(*sim);
  op.respawn(1);
  auto& ally = sim->s.heroes[1];
  ally.mv.pos = {4, .08f, 0};
  ally.hp *= .5f;
  auto hp = ally.hp;
  sim->setInput(0, aim(*sim, 0));
  tick(*sim, 7);
  CHECK(ally.hp > hp);
  auto& hero = sim->s.heroes[0];
  SimOps(*sim).status(op.from(5), 0, ST_ROOT, 1);
  InputCmd dash = aim(*sim, 5);
  sim->setInput(0, dash);
  tick(*sim);
  CHECK(hero.readyAt[5] == 0 && !seen(*sim, EV_DASH, 0));
  SimOps(*sim).status(op.from(5), 0, ST_STUN, 1);
  sim->setInput(0, aim(*sim, 4));
  tick(*sim);
  CHECK(!seen(*sim, EV_CAST, 0, 4));
}

// Keep pools occupied and include all ten bot decisions. Report wall time without
// tying correctness to the speed of the current host or sanitizer build.
TEST(sim_full_pool_timing) {
  auto sim = std::make_unique<Sim>();
  sim->init({});
  auto& s = sim->s;
  for (auto& h : s.heroes) h.hp = h.maxHp = 100000;
  for (auto& x : s.structures) x.hp = x.maxHp = 100000;
  auto start = std::chrono::steady_clock::now();
  const auto eventCapacity = sim->events().capacity(), opCapacity = sim->ops().capacity();
  for (int frame = 0; frame < 600; frame++) {
    for (int i = 0; i < MAX_HEROES; i++)
      if (!s.heroes[i].alive) SimOps(*sim).respawn(i);
    for (int i = 0; i < MAX_MINIONS; i++) {
      auto& m = s.minions[i];
      if (!m.alive) {
        m.alive = 1;
        m.hp = m.maxHp = 100000;
        m.team = i % 2;
        m.type = i % 3;
        m.pos = {teamDir(m.team) * (-3.f - i / 8), 1, float(i % 8) - 4};
      }
    }
    for (int i = 0; i < MAX_PROJECTILES; i++) {
      auto& q = s.projectiles[i];
      if (!q.alive)
        q = {1,          BLUE, SERAPH, 0, 0, 0,      ID_NONE,    {-40, 7, float(i % 8) - 4},
             {20, 0, 0}, 0,    .3f,    0, 1, s.tick, s.tick + 60};
    }
    for (int i = 0; i < MAX_ZONES; i++) {
      auto& z = s.zones[i];
      if (!z.alive)
        z = {1,
             RED,
             PIP,
             3,
             0,
             6,
             {10, 0, float(i % 8) - 4},
             {},
             12,
             0,
             300,
             s.tick,
             s.tick + 360,
             s.tick + u32(i % 16)};
    }
    if (!s.titan.alive) s.titan = {1, NEUTRAL, AN_IDLE, 0, {0, 0, 0}, {}, 0, 100000, 100000};
    sim->step();
    sim->world.events().clear();
    sim->world.dirtyChunks().clear();
  }
  CHECK(sim->events().capacity() == eventCapacity && sim->ops().capacity() == opCapacity);
  CHECK(s.tick == 600);
  double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() / s.tick;
  printf("Entity pool stress: %.3f ms/tick for %u ticks incl World\n", ms, s.tick);
}

TEST(sim_mantle_and_crumble) {
  World w;
  w.init(1);
  w.apply({OP_FILL, MT_ROCK, {2, 1.4f, 0}, 1.55f, 1, {}, 300});
  MoveState m;
  m.pos = {-2, 0, 0};
  m.grounded = 1;
  InputCmd input;
  input.moveX = 1;
  MoveParams p;
  float peak = 0;
  for (u32 t = 1; t < 40; ++t) {
    stepMovement(m, input, p, w, t, DT);
    peak = std::max(peak, m.pos.y);
  }
  CHECK(peak > 2.7f && peak < 3.8f && m.pos.x > 2);
  m = {};
  m.grounded = 1;
  m.pos = {-4, 0, 0};
  w.apply({OP_CARVE, MT_ROCK, m.pos, 6});
  input = {};
  for (u32 t = 40; t < 47; ++t) stepMovement(m, input, p, w, t, DT);
  input.buttons = BTN_JUMP;
  stepMovement(m, input, p, w, 47, DT);
  CHECK(m.vel.y > 0 && m.jumps == 1);
  input.buttons = BTN_DASH;
  p.canDash = true;
  stepMovement(m, input, p, w, 48, DT);
  CHECK(m.dashUntil > 48);
}

TEST(sim_relic_shelves) {
  auto sim = duel();
  auto& s = sim->s;
  for (int epoch = 0; epoch < 4; epoch++) {
    if (epoch) {
      s.tick = secs(240.f * epoch) - 1;
      tick(*sim, SUNDER_TICKS + 1);
      CHECK(s.epoch == epoch);
    }
    for (auto& r : s.pickups) {
      CHECK(r.active && sim->world.onLane(r.pos.x, r.pos.z));
      CHECK(std::abs(sim->world.groundY(r.pos.x, r.pos.z, 4) + .7f - r.pos.y) < .02f);
    }
    Vec3 p = s.pickups[0].pos;
    sim->terrain({OP_CARVE, MT_ROCK, p, 5});
    tick(*sim);
    CHECK(s.pickups[0].active && distXZ(s.pickups[0].pos, p) > 3);
  }
}

TEST(sim_recruit_control_recovery_and_ping) {
  Sim sim;
  MatchConfig cfg;
  cfg.difficulty = DF_RECRUIT;
  cfg.slots[0].isBot = 0;
  sim.init(cfg);
  SimOps op(sim);
  op.status(op.from(5), 0, ST_STUN, .4f);
  InputCmd c;
  c.buttons = BTN_PING;
  c.aim = {-7, 0, 2};
  sim.setInput(0, c);
  tick(sim, 15);
  CHECK(sim.s.pings[BLUE].tick == 1 && sim.s.pings[BLUE].hero == 0 && sim.s.pings[RED].tick == 0);
  SimOps next(sim);
  next.status(next.from(6), 0, ST_ROOT, 1);
  next.push(next.from(7), 0, up(12), 1);
  auto& h = sim.s.heroes[0];
  CHECK(!active(h, ST_AIRBORNE, sim.s.tick) && !active(h, ST_ROOT, sim.s.tick));
  tick(sim, 50);
  SimOps later(sim);
  later.status(later.from(6), 0, ST_ROOT, 1);
  CHECK(active(h, ST_ROOT, sim.s.tick));
}

TEST(sim_siege_repairs_severed_lane) {
  auto sim = duel();
  auto& s = sim->s;
  auto& w = sim->world;
  for (auto& h : s.heroes) h.alive = 0;
  tick(*sim);
  for (auto& m : s.minions) m.alive = 0;
  for (float z = -24; z <= 24; z += 3)
    for (float y = 0; y >= -12; y -= 3)
      sim->terrain({OP_CARVE, MT_ROCK, {0, y, z}, 3.6f});
  tick(*sim);
  CHECK(w.groundY(0, 0, 2) < RIFT_KILL_Y);
  auto& crew = s.minions[0];
  crew = {};
  crew.team = BLUE;
  crew.type = MN_SIEGE;
  crew.hp = crew.maxHp = 1450;
  crew.alive = 1;
  crew.pos = {-12, 0, 0};
  bool repaired = false;
  for (int n = 0; n < int(secs(11)); ++n) {
    tick(*sim);
    for (auto& op : sim->ops()) repaired |= op.kind == OP_HEAL;
  }
  CHECK(repaired && crew.alive && crew.pos.x > 3);
}
