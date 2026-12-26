// Bots against hand-made situations. Everything goes through botThink + stepMovement, so these hold for any sim and any flat enough world.
#include <cstring>
#include <memory>
#include "sim/bot_internal.h"
#include "sim/sim.h"
#include "test.h"
using namespace sg;
namespace {
/// A tiny stage: movement and bots are real, combat is not.
struct Stage {
  std::unique_ptr<MatchState> st = std::make_unique<MatchState>(); std::unique_ptr<World> w = std::make_unique<World>(); MatchState& s = *st;
  BotMemory mem[MAX_HEROES]; InputCmd in[MAX_HEROES]; Rng rng{7}; int df = DF_NIGHTMARE; bool think[MAX_HEROES] = {};
  Stage() {
    w->init(1); s.phase = PH_PLAYING; s.tick = 300;
    static const float xs[3] = {26, 48, 72};
    for (int i = 0; i < MAX_STRUCTURES; i++) { Structure& x = s.structures[i]; x.alive = 1; x.team = i < 3 ? BLUE : RED; x.type = u8(i % 3); x.vulnerable = i % 3 == 0; x.pos = {(i < 3 ? -1 : 1) * xs[i % 3], 0, 0}; x.hp = x.maxHp = 5000; }
    for (int i = 0; i < MAX_HEROES; i++) s.heroes[i].team = i < TEAM_SIZE ? BLUE : RED;
  }
  Hero& put(int i, int kit, Vec3 p, float hp = 1, bool bot = true) {
    Hero& h = s.heroes[i]; const HeroDef& d = heroDef(kit); h.kit = u8(kit); h.alive = 1; h.isBot = bot; h.maxHp = d.hp; h.hp = d.hp * hp; h.moveSpeed = 6.5f; h.power = 60; h.level = 6;
    float g = w->groundY(p.x, p.z, 4); h.mv.pos = {p.x, g > -900 ? g : 0, p.z}; h.mv.grounded = 1; h.mv.yaw = h.team == BLUE ? 0 : PI; think[i] = bot; return h;
  }
  void cool(int i, std::initializer_list<int> slots) { for (int k : slots) s.heroes[i].readyAt[k] = 1u << 30; }
  void step(bool move = true) {
    s.tick++;
    for (int i = 0; i < MAX_HEROES; i++) if (think[i] && s.heroes[i].alive) in[i] = botThink(s, *w, i, df, mem[i], rng);
    for (int i = 0; move && i < MAX_HEROES; i++) if (s.heroes[i].alive) stepMovement(s.heroes[i].mv, in[i], moveParamsFor(s.heroes[i], s.tick), *w, s.tick, DT);
    w->step(s.tick); w->events().clear(); w->dirtyChunks().clear();
  }
  /// Ticks until hero presses any of `mask`, or -1.
  int until(int i, u16 mask, int limit, bool move = false) { for (int t = 0; t < limit; t++) { step(move); if (in[i].buttons & mask) return t; } return -1; }
  bot::Mem peek(int i) const { bot::Mem m; std::memcpy(static_cast<void*>(&m), mem[i].data, sizeof m); return m; }
  Vec3 drift(int i, int ticks) { Vec3 a = s.heroes[i].mv.pos; for (int t = 0; t < ticks; t++) step(); return s.heroes[i].mv.pos - a; }
  /// Where the floor ends going +Z at this x.
  float ledge(float x) const { float z = 0; while (z < 26 && w->navHeight(x, z) > -10) z += .4f; return z; }
  /// Dig right through the deck.
  void hole(Vec3 p, float r) { for (float y = 1; y > -14; y -= r * .6f) w->apply({OP_CARVE, MT_ROCK, {p.x, y, p.z}, r}); }
  void settle() { for (int t = 0; t < 3; t++) w->step(s.tick); }
};
int ticksToShoot(int df) { Stage g; g.df = df; g.put(0, SERAPH, {-8, 0, 0}); g.cool(0, {1, 2, 3, 4, 5}); for (int t = 0; t < 20; t++) g.step(false); g.put(5, GRIMSHAW, {4, 0, 1}, 1, false); return g.until(0, BTN_BASIC, 200); }
}  // namespace

TEST(bots_memory_fits) { CHECK(sizeof(bot::Mem) <= sizeof(BotMemory)); }

TEST(bots_repulse_throws_people_off) {
  Stage g; float x = 2, z = g.ledge(x); g.put(0, SERAPH, {x, 0, z - 6.5f}); g.put(5, BRAKKA, {x, 0, z - 3.f}, 1, false); g.cool(0, {1, 3, 4, 5});
  int t = g.until(0, BTN_2, 60); CHECK(t >= 0);
  Vec3 push = g.s.heroes[5].mv.pos - g.s.heroes[0].mv.pos, aim = g.in[0].aim - g.s.heroes[0].mv.pos; CHECK(push.z > 1); CHECK(aim.z > .5f);
}
TEST(bots_pusher_gets_on_the_inside) {   // side by side on the lip: circle round so the push goes out
  Stage g; float x = 2, z = g.ledge(x); g.put(0, SERAPH, {x - 7, 0, z - 3}); g.put(5, BRAKKA, {x, 0, z - 3}, 1, false); g.cool(0, {0, 1, 3, 4, 5});
  for (int i = 1; i < 10; i++) g.mem[i] = {};
  float best = -99; for (int t = 0; t < 90; t++) { g.step(); best = std::max(best, g.s.heroes[5].mv.pos.z - g.s.heroes[0].mv.pos.z); if (g.in[0].buttons & BTN_2) break; }
  CHECK(best > 1.f); CHECK(g.s.heroes[0].mv.pos.y > -2);
}
TEST(bots_hurt_and_outnumbered_leaves) {
  Stage g; g.put(0, VOLTA, {-4, 0, 0}, .18f); for (int i = 5; i < 8; i++) g.put(i, BRAKKA, {5.f, 0, float(i - 6) * 3}, 1, false);
  g.s.heroes[0].lastHitBy = heroId(5); g.s.heroes[0].lastHitTick = g.s.tick; Vec3 d = g.drift(0, 60); CHECK(d.x < -5); CHECK(g.peek(0).stance != bot::STANCE_ENGAGE);
}
TEST(bots_healthy_and_ahead_goes_in) {
  Stage g; for (int i = 0; i < 4; i++) g.put(i, i == 0 ? BRAKKA : int(CINDER9), {-14, 0, float(i) * 2 - 3}); g.put(5, ODESSA, {2, 0, 0}, .5f, false);
  Vec3 d = g.drift(0, 50); CHECK(d.x > 5); CHECK(g.peek(0).stance == bot::STANCE_ENGAGE);
}
TEST(bots_walk_round_holes) {
  for (int kit : {BRAKKA, ODESSA, PIP}) for (float z : {0.f, 2.5f}) {
    Stage g; g.hole({-6, 0, z}, 3.2f); g.hole({3, 0, -z}, 3.2f); g.settle(); g.put(0, kit, {-16, 0, 0}); g.put(1, THORNE, {-16, 0, 3}); g.s.minions[0] = {}; Minion& m = g.s.minions[0]; m.alive = 1; m.team = BLUE; m.pos = {30, 0, 0};
    float low = 9, far = -99; for (int t = 0; t < 330; t++) { g.step(); low = std::min(low, g.s.heroes[0].mv.pos.y); far = std::max(far, g.s.heroes[0].mv.pos.x); }
    CHECK(low > -3); CHECK(far > -1);
  }
}
TEST(bots_hop_a_trench) {
  Stage g; for (float z = -27; z < 27; z += .8f) g.hole({-6, 0, z}, 1.1f);
  g.settle(); g.put(0, KITSURA, {-14, 0, 0}); g.cool(0, {1, 2, 3, 4, 5}); g.s.minions[0].alive = 1; g.s.minions[0].team = BLUE; g.s.minions[0].pos = {20, 0, 0};
  bool jumped = false; float low = 9; for (int t = 0; t < 300; t++) { g.step(); jumped |= g.in[0].buttons & BTN_JUMP; low = std::min(low, g.s.heroes[0].mv.pos.y); }
  CHECK(jumped); CHECK(low > -4); CHECK(g.s.heroes[0].mv.pos.x > -3);
}
TEST(bots_lead_a_runner) {
  Stage g; g.put(0, SERAPH, {-10, 0, 0}); g.cool(0, {1, 2, 3, 4, 5}); Hero& t = g.put(5, BRAKKA, {4, 0, -9}, 1, false); t.lastHitTick = 0;
  float sum = 0; int n = 0;
  for (int k = 0; k < 75; k++) {
    t.mv.vel = {0, 0, 6}; t.mv.pos.z += 6 * DT; g.step(false);
    if (k < 40) continue;
    const Hero& me = g.s.heroes[0]; const bot::AbHint& h = bot::kKit[SERAPH].ab[0]; Vec3 eye = me.mv.pos + Vec3{0, heroDef(SERAPH).height * .8f, 0}, meet = t.mv.pos;
    for (int i = 0; i < 4; i++) meet = t.mv.pos + t.mv.vel * (h.windup + distXZ(meet, eye) / h.speed);
    Vec3 d = g.in[0].aim - eye; float along = distXZ(meet, eye); Vec3 at = eye + d * (along / std::max(.1f, std::sqrt(d.x * d.x + d.z * d.z))); sum += distXZ(at, meet); n++;
  }
  CHECK(sum / n < 1.3f);  // Nightmare aim is deliberately not pixel-perfect, or hitscan heroes dominate it
  CHECK(sum / n < 6.f * 14 / 23 * .5f);   // and clearly better than not leading at all
}
TEST(bots_reactions_scale_with_difficulty) {
  int slow = ticksToShoot(DF_RECRUIT), fast = ticksToShoot(DF_NIGHTMARE); CHECK(fast >= 3); CHECK(fast < 15); CHECK(slow > fast + 5);
}
TEST(bots_team_agrees) {
  Stage g; g.df = DF_WARLORD; for (int i = 0; i < 5; i++) g.put(i, i * 2, {-8.f - i, 0, float(i) * 3 - 6}); for (int i = 5; i < 10; i++) g.put(i, (i - 5) * 2 + 1, {8.f + i, 0, float(i - 7) * 3}, i == 7 ? .3f : 1.f, false);
  for (int t = 0; t < 45; t++) g.step(false);
  bot::Mem a = g.peek(0); CHECK(a.focus != bot::NONE8);
  for (int i = 1; i < 5; i++) { bot::Mem b = g.peek(i); CHECK(a.focus == b.focus); CHECK(a.stance == b.stance); CHECK(a.anchor == b.anchor); }
}
TEST(bots_follow_and_protect_players) {   // a player low on health is being hit by the far enemy: that enemy becomes the target
  Stage g; g.put(0, ODESSA, {0, 0, 4}, .3f, false); for (int i = 1; i < 5; i++) g.put(i, i, {-6, 0, float(i) * 3 - 8}); g.put(5, BRAKKA, {7, 0, -5}, 1, false); g.put(6, GRIMSHAW, {6, 0, 5}, 1, false);
  for (int t = 0; t < 30; t++) { g.s.heroes[0].lastHitBy = heroId(6); g.s.heroes[0].lastHitTick = g.s.tick; g.step(false); }
  CHECK(g.peek(1).focus == 1); CHECK(g.peek(4).focus == 1);
}
TEST(bots_press_do_not_hold) {
  Stage g; for (int i = 0; i < 10; i++) g.put(i, i, {i < 5 ? -7.f : 7.f, 0, float(i % 5) * 3 - 6}); u16 prev[10] = {}; bool ok = true, finite = true, cast = false;
  for (int t = 0; t < 600; t++) {
    g.step();
    for (int i = 0; i < 10; i++) {
      const InputCmd& c = g.in[i]; u16 b = c.buttons & ~BTN_BASIC; ok &= !(b & prev[i]); prev[i] = b; cast |= b & (BTN_1 | BTN_2 | BTN_3);
      finite &= std::isfinite(c.aim.x + c.aim.y + c.aim.z + c.yaw + c.pitch) && c.moveX * c.moveX + c.moveZ * c.moveZ < 1.01f;
    }
  }
  CHECK(ok); CHECK(finite); CHECK(cast);
}
TEST(bots_repeatable) {
  auto run = [] { Stage g; for (int i = 0; i < 10; i++) g.put(i, i, {i < 5 ? -9.f : 9.f, 0, float(i % 5) * 3 - 6}); for (int t = 0; t < 300; t++) g.step(); float h = 0; for (int i = 0; i < 10; i++) h += (i + 1) * (g.s.heroes[i].mv.pos.x * 3 + g.s.heroes[i].mv.pos.z); return h; };
  CHECK(run() == run());
}
TEST(bots_snare_before_lance) {
  Stage g; g.put(0, ODESSA, {-6, 0, 0}); g.put(1, BRAKKA, {-3, 0, 2}); g.put(5, CINDER9, {7, 0, 0}, 1, false); g.cool(0, {4});
  int first = 0; for (int t = 0; t < 90 && !first; t++) { g.step(false); first = g.in[0].buttons & (BTN_1 | BTN_2); } CHECK(first == BTN_2);
  g.cool(0, {2}); g.s.heroes[5].status[0] = {ST_ROOT, heroId(0), 1, g.s.tick + 60}; CHECK(g.until(0, BTN_1, 40) >= 0);
}
TEST(bots_thorne_mends) {
  Stage g; g.put(0, THORNE, {-10, 0, 0}); g.put(1, BRAKKA, {-4, 0, 3}, .3f, false); g.put(5, GRIMSHAW, {3, 0, 3}, 1, false); g.cool(0, {1, 3, 4});
  CHECK(g.until(0, BTN_2, 45) >= 0); CHECK(distXZ(g.in[0].aim, g.s.heroes[1].mv.pos) < 4);
}
TEST(bots_step_out_of_the_lance) {
  Stage g; Hero& h = g.put(0, VOLTA, {-6, 0, 0}); g.put(5, ODESSA, {22, 0, 0}, 1, false); for (int t = 0; t < 20; t++) g.step(false);
  Zone& z = g.s.zones[0]; z.alive = 1; z.team = RED; z.kit = ODESSA; z.slot = SLOT_ULT; z.owner = heroId(5); z.pos = h.mv.pos; z.radius = 5; z.bornTick = g.s.tick; z.dieTick = g.s.tick + secs(1.2f);
  for (u32 t = 0; t < secs(1.2f); t++) g.step(); CHECK(distXZ(h.mv.pos, z.pos) > 5);
}
TEST(bots_do_not_feed_a_parry) {
  Stage g; g.put(0, ODESSA, {-8, 0, 0}); Hero& k = g.put(5, KITSURA, {6, 0, 0}, 1, false); g.cool(0, {1, 2, 3, 4, 5}); CHECK(g.until(0, BTN_BASIC, 60) >= 0);
  k.status[0] = {ST_PARRY, heroId(5), 1, g.s.tick + 30}; CHECK(g.until(0, BTN_BASIC, 28) < 0);
}
TEST(bots_pick_cards) {
  Stage g; Hero& h = g.put(0, BRAKKA, {-60, 0, 0}); h.offer[0] = h.offer[1] = h.offer[2] = 0; int t = g.until(0, BTN_AUG1 | BTN_AUG2 | BTN_AUG3, 200); CHECK(t > 10); CHECK(t < 120);
}

TEST(bots_team_ping) {
  Stage g;
  g.put(0, ODESSA, {0, 0, 0});
  g.put(1, BRAKKA, {0, 0, 4}, 1, false);
  g.s.pings[BLUE] = {{-15, 0, 0}, g.s.tick, 1};
  CHECK(g.drift(0, 30).x < -3);
  g.put(5, CINDER9, {3, 0, -2}, .6f, false);
  g.put(6, GRIMSHAW, {5, 0, 4}, 1, false);
  g.s.pings[BLUE] = {{5, 0, 4}, g.s.tick, 1};
  for (int t = 0; t < 30; t++) g.step(false);
  CHECK(g.peek(0).target == heroId(6));
}

TEST(bots_share_human_focus) {
  for (int difficulty : {DF_RECRUIT, DF_VETERAN, DF_NIGHTMARE}) {
    Stage g;
    g.df = difficulty;
    g.put(0, BRAKKA, {0, 0, 0}, 1, false);
    for (int i = 5; i < 10; ++i) g.put(i, ODESSA, {10, 0, float(i - 7)});
    int peak = 0;
    for (int t = 0; t < 120; ++t) {
      g.step(false);
      int focus = 0;
      for (int i = 5; i < 10; ++i) {
        auto m = g.peek(i);
        focus += m.target == 0 || m.shoot == 0 || (m.pendSlot != bot::NONE8 && m.pendTgt == 0);
      }
      peak = std::max(peak, focus);
    }
    CHECK(peak == (difficulty == DF_RECRUIT ? 2 : difficulty == DF_VETERAN ? 3 : 5));
  }
}
