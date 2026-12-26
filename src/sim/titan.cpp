#include "sim/combat.h"
namespace sg {
void SimOps::titan() {
  auto& t = s.titan;
  if (!t.alive || sundering(s)) return;
  if (now % 8 == 0 || !visible(t.target) || team(t.target) == t.team) {
    t.target = nearest(t.team, t.pos + up(2), 17, nullptr, false);
    if (t.team == NEUTRAL && isStructure(t.target)) t.target = ID_NONE;
  }
  Vec3 dir = t.team == NEUTRAL ? Vec3{} : w.flowDir(t.team, t.pos);
  bool attack = false;
  if (t.target != ID_NONE) {
    auto dst = body(t.target);
    if (dst.distanceTo(t.pos + up(1.5f)) < 4.7f) {
      dir = heading(dst.pos - t.pos);
      attack = true;
      if (now >= t.nextAttack) {
        t.nextAttack = now + secs(2.5f);
        t.anim = AN_BASIC_A;
        t.animTick = now;
        auto a = from(ID_TITAN, MP_TITAN_ROCK);
        Vec3 at = t.pos + dir * 3;
        event(EV_TITAN_SLAM, a, at, 5, t.target, dir);
        blast(a, at, 5, 280 + s.depth * 8, 2.4f, 14);
      }
    } else if (!w.pathStep(t.pos, dst.pos, dir))
      dir = heading(dst.pos - t.pos);
  }
  if (now >= t.animTick + 20) {
    u8 anim = attack || lengthSq(dir) < .1f ? AN_IDLE : AN_RUN;
    if (anim != t.anim) {
      t.anim = anim;
      t.animTick = now;
    }
  }
  if (lengthSq(dir) > .1f) t.yaw = yawOf(dir);
  t.vel = attack ? Vec3{} : dir * 3.8f;
  t.pos += t.vel * DT;
  float y = w.navHeight(t.pos.x, t.pos.z);
  t.pos.y = lerp(t.pos.y, y < -4 ? 0 : y, .22f);
}
void SimOps::finish(u8 winner) {
  if (s.phase == PH_ENDED) return;
  s.phase = PH_ENDED;
  s.winner = winner;
  s.endTick = now;
  for (auto& h : s.heroes)
    if (h.alive && h.team == winner) {
      h.anim = AN_VICTORY;
      h.animTick = now;
    }
  event(EV_MATCH_END, from(structureId(winner * 3 + 2)), {}, s.seconds());
}
void SimOps::timeline() {
  u32 elapsed = now - s.startTick;
  if (elapsed == 1) {
    event(EV_MATCH_START);
    // Apply the opening armour before anyone can fire.
    for (int i = 0; i < MAX_HEROES; ++i) status(from(i), i, ST_ARMOR, 32, 500);
  }
  int lost = 0;
  for (auto& x : s.structures)
    if (!x.alive && x.type != SX_GATE) lost++;
  s.depth = s.seconds() / 60 + .4f * lost + .015f * (s.teamKills[0] + s.teamKills[1]);
  if (s.sunderStart && now == s.sunderStart + SUNDER_TICKS) {
    event(EV_EPOCH, {ID_NONE, KIT_NONE, 0, s.epoch});
    if (s.epoch >= 2) {
      auto& t = s.titan;
      t = {};
      t.alive = 1;
      t.pos = {0, 0, s.epoch == 2 ? 7.f : 0.f};
      t.pos.y = std::max(0.f, w.navHeight(t.pos.x, t.pos.z));
      t.hp = t.maxHp = s.epoch == 2 ? 4500 : 6500;
      t.nextAttack = now + secs(1.5f);
      event(EV_TITAN_SPAWN, from(ID_TITAN), t.pos, t.hp, ID_TITAN, up(1));
    }
  }
  if (s.epoch < 3 && s.depth >= 4 * (s.epoch + 1) && !sundering(s)) {
    ++s.epoch;
    s.sunderStart = now;
    w.beginSundering(s.epoch, now);
    event(EV_SUNDER_WARN, {ID_NONE, KIT_NONE, 0, s.epoch}, {}, 3);
  }
  if (sundering(s)) {
    u32 age = now - s.sunderStart;
    Attack a{ID_NONE, KIT_NONE, 0, s.epoch};
    if (age == SUNDER_WARN) event(EV_SUNDER_BLAST, a, {}, 2);
    if (age == SUNDER_WARN + SUNDER_BLAST) event(EV_SUNDER_REBUILD, a, {}, 5);
    if (age >= SUNDER_WARN) {
      float front = 88.f * (age - SUNDER_WARN) / SUNDER_BLAST;
      for (int i = 0; i < MAX_MINIONS; i++)
        if (auto& m = s.minions[i]; m.alive && std::abs(m.pos.x) <= front) {
          m.alive = 0;
          event(EV_DEATH, {}, m.pos, 0, minionId(i));
        }
    }
  } else if (now >= rt.nextWave)
    wave();
  if (!s.suddenDeath && elapsed >= secs(900)) {
    s.suddenDeath = 1;
    event(EV_SUDDEN_DEATH);
    for (auto& h : s.heroes)
      if (!h.alive) h.respawnAt = std::min(h.respawnAt, now + secs(12));
    for (auto& m : s.minions)
      if (m.alive) {
        // Ascension waves already received part of the sudden-death bonus.
        float boost = 1.6f / 1.35f;
        m.hp *= boost;
        m.maxHp *= boost;
      }
  }
  auto& blue = s.structures[2];
  auto& red = s.structures[5];
  if (elapsed >= secs(1080)) {
    // Quadratic burn consumes a full untouched gate by the cap. Compare both
    // sides before clamping so simultaneous depletion never favours slot order.
    float u = (elapsed - secs(1080)) * DT / 120;
    for (auto* gate : {&blue, &red}) {
      gate->hp -= gate->maxHp * (2 * u * DT / 120);
      if (gate->hp <= 0) {
        gate->alive = 0;
        event(EV_STRUCTURE_DOWN, {}, gate->pos, 5, structureId(gate->team * 3 + 2));
      }
    }
    if (!blue.alive || !red.alive || elapsed >= secs(1200)) {
      u8 winner = blue.hp == red.hp ? (s.teamKills[0] == s.teamKills[1] ? u8(sim.rng.below(2))
                                                                        : u8(s.teamKills[1] > s.teamKills[0]))
                                    : u8(red.hp > blue.hp);
      blue.hp = std::max(0.f, blue.hp);
      red.hp = std::max(0.f, red.hp);
      finish(winner);
    }
  }
}
} // namespace sg
