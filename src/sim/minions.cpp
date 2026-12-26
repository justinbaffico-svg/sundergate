#include "sim/combat.h"
namespace sg {
void SimOps::wave() {
  ++rt.wave;
  rt.nextWave = now + secs(25);
  event(EV_WAVE, {}, {}, float(rt.wave));
  for (u8 t : {BLUE, RED}) {
    int count = 0;
    for (auto& m : s.minions)
      if (m.alive && m.team == t) ++count;
    int remaining = std::min(24 - count, rt.wave % 3 && s.epoch < 3 ? 5 : 6);
    for (auto& m : s.minions)
      if (!m.alive && remaining > 0) {
        int n = --remaining;
        m = {};
        m.alive = 1;
        m.team = t;
        m.type = n < 3 ? MN_MELEE : n < 5 ? MN_RANGED : MN_SIEGE;
        m.pos = {teamDir(t) * (-67.f - (n / 3) * 1.65f), 0, (n % 3 - 1) * 1.6f};
        m.pos.y = std::max(-2.f, w.navHeight(m.pos.x, m.pos.z)) + .15f;
        m.hp = m.maxHp = (m.type == MN_SIEGE   ? 1450
                          : m.type == MN_MELEE ? 250
                                               : 185) *
                         (1 + .045f * s.depth) * (s.suddenDeath ? 1.6f : s.epoch == 3 ? 1.35f : 1);
        m.yaw = t == BLUE ? 0 : PI;
      }
  }
}
void SimOps::minions() {
  for (int i = 0; i < MAX_MINIONS; i++) {
    auto& m = s.minions[i];
    if (!m.alive) continue;
    auto id = minionId(i);
    bool siege = m.type == MN_SIEGE, melee = m.type == MN_MELEE;
    float reach = siege ? 12 : melee ? 1.45f : 8.5f;
    // Late siege shells can lob over defenders, forcing them to leave
    // the safety of the Gate and intercept the incoming wave.
    float siegeRange = s.suddenDeath ? 32 : s.epoch == 3 ? 23 : 12;
    if ((now + i) % 6 == 0 || !visible(m.target) || team(m.target) == m.team) {
      float best = 1e6f;
      m.target = ID_NONE;
      each([&](EntityId j) {
        if (team(j) == m.team || !visible(j) || (isStructure(j) && !s.structures[j - ID_STRUCTURE].vulnerable))
          return;
        float d = body(j).distanceTo(m.pos + up(.75f));
        if (d > (siege && isStructure(j) ? siegeRange : std::max(10.f, reach))) return;
        float priority = isMinion(j) ? 0 : isStructure(j) ? (siege ? -2 : 1) : 2;
        if (isHero(j))
          for (int k = 0; k < MAX_HEROES; k++)
            if (team(k) == m.team && rt.heroes[k].hurtBy[j] && now < rt.heroes[k].hurtBy[j] + secs(2)) priority = -1;
        float score = priority * 14 + d;
        if (score < best) {
          best = score;
          m.target = j;
        }
      });
    }
    bool canAct = now >= m.stunUntil;
    Vec3 dir = w.flowDir(m.team, m.pos);
    // A severed bridge disconnects the entire flow field behind the
    // break. Advance to the near shore and let the siege crew mend it.
    if (lengthSq(dir) < .01f) dir = heading({teamDir(m.team) * 6, 0, -m.pos.z});
    if (siege && (now + i) % secs(2) == 0) {
      Vec3 ahead = m.pos + dir * 4;
      ahead.y = 0;
      if (w.groundY(ahead.x, ahead.z, 3) < -1)
        sim.terrain({OP_HEAL, MT_GRASS, ahead, 5});
    }
    float speed = (s.suddenDeath ? 5.4f : 4.7f) * (now < m.slowUntil ? .6f : 1);
    bool attacking = false;
    if (m.target != ID_NONE && canAct) {
      auto dst = body(m.target);
      Vec3 origin = m.pos + up(siege ? 1.25f : .9f);
      Vec3 delta = dst.center() - origin;
      float d = length(delta);
      dir = heading(delta);
      float range = siege && isStructure(m.target) ? siegeRange : reach;
      if (dst.distanceTo(origin) <= range && (siege || !w.raycast(origin, normalize(delta), d).hit)) {
        attacking = true;
        if (now >= m.nextAttack) {
          m.anim = AN_BASIC_A;
          m.animTick = now;
          m.nextAttack = now + secs(siege ? 2.4f : melee ? 1.1f : 1.4f);
          float dmg = (siege ? 240 : melee ? 27 : 32) * (1 + .045f * s.depth) * (s.suddenDeath ? 2 : 1);
          Attack a = from(id, siege ? MP_SIEGE_SHELL : MP_MINION_BOLT);
          event(EV_CAST, a, origin, range, m.target, normalize(delta));
          if (melee) {
            event(EV_IMPACT, a, dst.center(), .5f, m.target, dir);
            damage(a, m.target, dmg, true, true);
          } else if (siege) {
            float time = std::max(.32f, d / 16);
            fire(a, origin, delta / time + up(10 * time), time + .05f, dmg, .34f, 1.65f, ID_NONE, 20);
          } else
            fire(a, origin, normalize(delta) * 19, .85f, dmg, .18f, 0, m.target);
        }
      } else if (!w.pathStep(m.pos, dst.pos, dir))
        dir = w.flowDir(m.team, m.pos);
    }
    Vec3 separate;
    for (auto& other : s.minions)
      if (&other != &m && other.alive) {
        Vec3 diff = flat(m.pos - other.pos);
        float ds = lengthSq(diff);
        if (ds < 1.4f) separate += normalize(diff, {0, 0, i % 2 ? 1.f : -1.f}) * (1.4f - ds);
      }
    Vec3 desired = canAct ? dir * (attacking ? 0 : speed) + separate * 1.5f : Vec3{};
    if (lengthSq(desired) > speed * speed) desired = heading(desired) * speed;
    if (m.grounded) {
      m.vel = desired;
      if (!attacking && canAct && lengthSq(desired) > 1) {
        Vec3 ahead = m.pos + dir * .78f;
        float rise = w.groundY(ahead.x, ahead.z, m.pos.y + 3) - m.pos.y;
        if (rise > .55f && rise < 2.9f) {
          m.vel = dir * speed + up(11);
          m.grounded = 0;
        } else if (rise < -1.2f) {
          m.vel = {}; // No landing yet. Wait for regrowth instead of marching into the void.
          for (float gap = 1.5f; gap <= 3.75f; gap += .75f) {
            Vec3 land = m.pos + dir * gap;
            float y = w.groundY(land.x, land.z, m.pos.y + 1.3f);
            if (y > m.pos.y - 1.5f && w.groundY(land.x + dir.x * .6f, land.z + dir.z * .6f, m.pos.y + 1.3f) > m.pos.y - 1.5f) {
              m.vel = dir * 5.4f + up(9);
              m.grounded = 0;
              break;
            }
          }
        }
      }
    }
    m.vel.y -= 24 * DT;
    m.pos += m.vel * DT;
    slideRoundStructures(m.pos, m.vel, siege ? .65f : .4f, s);
    Vec3 normal;
    bool grounded = false;
    w.resolveCapsule(m.pos, siege ? .65f : .4f, siege ? 1.7f : 1.3f, normal, grounded);
    m.grounded = grounded && m.vel.y <= 0;
    if (m.grounded) m.vel.y = 0;
    if (m.pos.y < RIFT_KILL_Y) {
      m.alive = 0;
      event(EV_DEATH, {ID_NONE, KIT_NONE, 0, 1}, m.pos, 0, id);
      continue;
    }
    m.yaw = yawOf(dir);
    if (now >= m.animTick + 10 || m.anim != AN_BASIC_A) {
      u8 anim = !canAct ? AN_STUN : !m.grounded ? AN_JUMP : attacking ? AN_IDLE : AN_RUN;
      if (m.anim != anim) {
        m.anim = anim;
        m.animTick = now;
      }
    }
  }
}
void SimOps::towers() {
  for (int i = 0; i < MAX_STRUCTURES; i++) {
    auto& x = s.structures[i];
    if (!x.alive) continue;
    auto& mem = rt.towers[i];
    auto id = structureId(i);
    auto a = from(id, MP_TOWER_BOLT);
    float range = x.type == SX_GATE ? 17 : 15;
    Vec3 muzzle = x.pos + up(5.3f);
    auto eligible = [&](EntityId j) {
      return visible(j) && team(j) != x.team && team(j) != NEUTRAL && distXZ(body(j).pos, x.pos) < range;
    };
    if (mem.launch) {
      if (!eligible(x.target)) {
        mem.launch = 0;
        x.target = ID_NONE;
        continue;
      }
      if (now < mem.launch) continue;
      if (mem.focus == x.target && isHero(x.target))
        mem.ramp = std::min(4, mem.ramp + 1);
      else
        mem.ramp = 0;
      mem.focus = x.target;
      Vec3 dir = normalize(body(x.target).center() - muzzle);
      float dmg = (x.type == SX_GATE ? 165 : 140) * (1 + .04f * s.depth) * (1 + mem.ramp * .36f);
      fire(a, muzzle, dir * 32, 1, dmg, .35f, 0, x.target);
      event(EV_CAST, a, muzzle, dmg, x.target, dir);
      mem.launch = 0;
      x.nextAttack = now + secs(.62f);
      continue;
    }
    if (now < x.nextAttack) continue;
    float best = 1e6f;
    x.target = ID_NONE;
    each([&](EntityId j) {
      if (isStructure(j) || !eligible(j)) return;
      float d = distXZ(body(j).pos, x.pos);
      if (j == mem.diver && now < mem.anger)
        d -= 50;
      else if (isMinion(j))
        d -= 25;
      if (d < best) {
        best = d;
        x.target = j;
      }
    });
    if (x.target == ID_NONE) {
      mem.focus = ID_NONE;
      continue;
    }
    mem.launch = now + secs(.4f);
    Vec3 end = body(x.target).center();
    x.yaw = yawOf(end - muzzle);
    beam(a, muzzle, end, x.target);
  }
}
} // namespace sg
