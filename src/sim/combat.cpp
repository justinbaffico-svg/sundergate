#include "sim/combat.h"
namespace sg {
static bool turret(EntityId i) { return i >= ID_TURRET && i < ID_TURRET + MAX_ZONES; }
u8 SimOps::team(EntityId i) const {
  if (isHero(i)) return s.heroes[i].team;
  if (isMinion(i)) return s.minions[i - ID_MINION].team;
  if (isStructure(i)) return s.structures[i - ID_STRUCTURE].team;
  if (i == ID_TITAN) return s.titan.team;
  if (turret(i)) return s.zones[i - ID_TURRET].team;
  return NEUTRAL;
}
bool SimOps::alive(EntityId i) const {
  if (isHero(i)) return s.heroes[i].alive;
  if (isMinion(i)) return s.minions[i - ID_MINION].alive;
  if (isStructure(i)) return s.structures[i - ID_STRUCTURE].alive;
  if (i == ID_TITAN) return s.titan.alive;
  return turret(i) && s.zones[i - ID_TURRET].alive && s.zones[i - ID_TURRET].hp > 0;
}
Body SimOps::body(EntityId i) const {
  if (isHero(i)) {
    auto& h = s.heroes[i];
    auto& d = heroDef(h.kit);
    return {h.mv.pos, d.radius, d.height};
  }
  if (isMinion(i)) {
    auto& m = s.minions[i - ID_MINION];
    return m.type == MN_SIEGE ? Body{m.pos, .7f, 1.7f} : Body{m.pos};
  }
  if (isStructure(i)) {
    auto& x = s.structures[i - ID_STRUCTURE];
    return {x.pos, x.type == SX_GATE ? 3.f : 1.9f, 7.f};
  }
  if (i == ID_TITAN) return {s.titan.pos, 1.6f, 5};
  if (turret(i)) return {s.zones[i - ID_TURRET].pos, .55f, 1.4f};
  return {};
}
void SimOps::status(Attack a, EntityId j, u8 type, float seconds, float mag) {
  if (!alive(j)) return;
  u32 until = now + secs(seconds);
  if (isMinion(j)) {
    auto& m = s.minions[j - ID_MINION];
    if (type == ST_SLOW)
      m.slowUntil = std::max(m.slowUntil, until);
    else if (type == ST_STUN || type == ST_ROOT || type == ST_AIRBORNE)
      m.stunUntil = std::max(m.stunUntil, until);
    else
      return;
  } else if (isHero(j)) {
    auto& h = s.heroes[j];
    if (!h.isBot && isHero(a.src) && s.heroes[a.src].isBot && (type == ST_ROOT || type == ST_AIRBORNE || type == ST_STUN) &&
        sim.cfg_.difficulty <= DF_VETERAN) {
      auto& ready = rt.heroes[j].controlReady;
      if (now < ready) return;
      ready = until + secs(sim.cfg_.difficulty == DF_RECRUIT ? 1.6f : .45f);
    }
    Status* replace = h.status;
    for (auto& v : h.status) {
      if (v.type == type) {
        if (type == ST_ARMOR && v.until >= until && v.mag > mag) return;
        if (v.until > now && v.src == a.src && v.mag == mag) {
          v.until = std::max(v.until, until);
          return;
        }
        replace = &v;
        break;
      }
      if (v.until < replace->until) replace = &v;
    }
    if (type == ST_STUN || type == ST_AIRBORNE || type == ST_ROOT) {
      if (h.mv.dashUntil > now) h.castUntil = 0;
      h.mv.dashUntil = 0;
    }
    if (replace->type == ST_SHIELDED && type != ST_SHIELDED) h.shield = 0;
    if (type == ST_BURN) rt.heroes[j].burnSlot = a.slot;
    *replace = {type, a.src, mag, until};
  } else
    return;
  a.sub = type;
  event(EV_STATUS, a, body(j).center(), seconds, j);
}
void SimOps::heal(Attack a, EntityId j, float amount) {
  if (!alive(j) || !isHero(j)) return;
  auto& h = s.heroes[j];
  amount = std::min(h.maxHp - h.hp, amount);
  if (amount <= 0) return;
  h.hp += amount;
  if (isHero(a.src)) s.heroes[a.src].healed += amount;
  event(EV_HEAL, a, body(j).center(), amount, j);
}
void SimOps::shield(Attack a, EntityId j, float amount, float duration) {
  if (!alive(j) || !isHero(j)) return;
  auto& h = s.heroes[j];
  h.shield = std::min(h.maxHp * .25f, h.shield + amount);
  status(a, j, ST_SHIELDED, duration);
}
void SimOps::push(Attack a, EntityId j, Vec3 velocity, float stun) {
  if (!alive(j)) return;
  if (isHero(j)) {
    auto& h = s.heroes[j];
    if (!h.isBot && now < rt.heroes[j].controlReady) return;
    if (active(h, ST_UNTARGETABLE, now) || (h.kit == SERAPH && lengthSq(velocity) < 64)) return;
    if (team(a.src) != h.team && isHero(a.src)) {
      h.lastHitBy = a.src;
      h.lastHitTick = now;
      rt.heroes[j].lastHitSlot = a.slot;
      rt.heroes[j].hurtBy[a.src] = now;
    }
    h.mv.dashUntil = 0;
    h.mv.vel = h.mv.vel * .25f + velocity;
    h.mv.grounded = 0;
  } else if (isMinion(j)) {
    auto& m = s.minions[j - ID_MINION];
    m.vel = velocity;
    m.grounded = 0;
  } else
    return;
  if (stun > 0) status(a, j, ST_AIRBORNE, stun);
}
void SimOps::reward(u8 t, Vec3 p, float amount) {
  for (int i = 0; i < MAX_HEROES; i++)
    if (team(i) == t) xp(i, amount * (s.heroes[i].alive && distXZ(p, s.heroes[i].mv.pos) < 27 ? 1.f : .22f));
}
void SimOps::die(EntityId i, Attack a, bool ring) {
  auto& h = s.heroes[i];
  if (!h.alive) return;
  h.alive = 0;
  h.hp = h.shield = 0;
  h.deaths++;
  h.streak = 0;
  h.anim = AN_DEATH;
  h.animTick = now;
  h.castUntil = h.mv.dashUntil = 0;
  h.respawnAt = now + secs(std::min(s.suddenDeath ? 12.f : 25.f, 6.f + 1.2f * h.level));
  for (auto& st : h.status) st = {};
  if (ring) a = now <= h.lastHitTick + secs(6) ? from(h.lastHitBy, rt.heroes[i].lastHitSlot) : Attack{};
  a.sub = ring;
  event(EV_DEATH, a, h.mv.pos, 0, i);
  if (team(a.src) < NEUTRAL && team(a.src) != h.team) {
    s.teamKills[team(a.src)]++;
    reward(team(a.src), h.mv.pos, 7);
  }
  for (int k = 0; k < MAX_HEROES; k++) {
    u32 when = rt.heroes[i].hurtBy[k];
    if (k != a.src && (!when || now > when + secs(6))) continue;
    auto& other = s.heroes[k];
    if (k == a.src) {
      other.kills++;
      other.streak++;
      other.ringOuts += ring;
      if (other.streak >= 2) event(EV_STREAK, from(k), other.mv.pos, other.streak, i);
    } else
      other.assists++;
    if (other.kit == NYX) {
      other.readyAt[1] = now;
      other.charges[1] = 1;
    }
    if (has(other, MOMENTUM)) {
      other.readyAt[SLOT_DASH] = now;
      other.charges[SLOT_DASH] = 1;
      status(from(k), k, ST_HASTE, 2, .4f);
    }
  }
  if (isHero(a.src) && has(s.heroes[a.src], FALLOUT))
    blast(from(a.src, SLOT_ULT, 20), h.mv.pos, 5, s.heroes[a.src].power * 2, 3, 12, false);
}
bool SimOps::damage(Attack a, EntityId j, float amount, bool proc, bool melee) {
  if (s.phase == PH_ENDED || !alive(j) || j == a.src || team(a.src) == team(j) || amount <= 0) return false;
  Hero* src = isHero(a.src) ? &s.heroes[a.src] : nullptr;
  Hero* dst = isHero(j) ? &s.heroes[j] : nullptr;
  Vec3 pos = body(j).center();
  bool bonus = false;
  float armor = 0;
  if (dst) {
    if (active(*dst, ST_UNTARGETABLE, now)) return false;
    if (melee && active(*dst, ST_PARRY, now)) {
      status(from(j, 2), a.src, ST_STUN, 1);
      event(EV_IMPACT, from(j, 2, 1), pos, 1, a.src);
      return false;
    }
    armor = dst->armor;
    for (auto& v : dst->status)
      if (v.until > now && v.type == ST_ARMOR) armor += v.mag;
  }
  if (isStructure(j)) {
    auto& x = s.structures[j - ID_STRUCTURE];
    if (!x.vulnerable || team(a.src) == NEUTRAL) return false;
    armor = s.suddenDeath ? 0 : 65 * (1 - smoothstep(4, 12, s.depth));
    if (src) {
      bool escorted = false;
      for (auto& m : s.minions)
        if (m.alive && m.team == src->team && distXZ(m.pos, x.pos) < 14) {
          escorted = true;
          break;
        }
      // A wave opens the defence. Long-range chip alone cannot replace the escort.
      if (escorted) amount *= 1.8f;
      else {
        bool close = distXZ(src->mv.pos, x.pos) < 16;
        amount *= close ? 1.f : .12f;
        if (s.epoch == 3) amount *= 1.6f;
      }
      if (a.slot == 0 && has(*src, RAM)) amount *= 2;
    }
  }
  // Ascension exposes the foundations. A successful late push can finish
  // before the defending team has time to respawn.
  if (isStructure(j)) amount *= 1 + 3.5f * smoothstep(630, 960, s.seconds());
  if (src) {
    if (src->isBot)
      amount *= sim.cfg_.difficulty == DF_RECRUIT ? .85f : sim.cfg_.difficulty == DF_NIGHTMARE ? 1.15f : 1.f;
    if (proc) {
      if (src->kit == NYX && dst && dot(heading(src->mv.pos - pos), dirFromYawPitch(dst->mv.yaw, 0)) < -.35f) {
        amount *= 1.35f;
        bonus = true;
      }
      if (src->kit == ODESSA && a.slot == 0 && a.sub == 1) {
        amount *= 1.4f;
        bonus = true;
      }
      if (src->kit == ODESSA && distXZ(pos, src->mv.pos) > 15) {
        amount *= 1.3f;
        bonus = true;
      }
      if (a.slot == 0 && dst && has(*src, EXECUTION) && dst->hp < dst->maxHp * .3f) {
        amount *= 1.6f;
        bonus = true;
      }
      if (src->kit == KITSURA && a.slot > 0 && a.slot < 4 && !isStructure(j))
        src->passive = std::min(9.f, src->passive + 1);
    }
  }
  amount *= 100 / (100 + armor);
  if (dst) {
    auto& history = rt.heroes[j];
    history.hurt = now;
    if (src) {
      history.hurtBy[a.src] = now;
      for (int k = 0; k < MAX_STRUCTURES; k++) {
        auto& x = s.structures[k];
        if (x.alive && x.team == dst->team && distXZ(src->mv.pos, x.pos) < 17) {
          rt.towers[k].diver = a.src;
          rt.towers[k].anger = now + secs(3);
        }
      }
    }
    if (src || !isHero(dst->lastHitBy) || now > dst->lastHitTick + secs(6)) {
      dst->lastHitBy = a.src;
      dst->lastHitTick = now;
      history.lastHitSlot = a.slot;
    }
    amount = std::min(amount, dst->hp + dst->shield);
    dst->dmgTaken += amount;
    float blocked = std::min(amount, dst->shield);
    dst->shield -= blocked;
    dst->hp -= amount - blocked;
  }
  if (src) {
    src->dmgDealt += amount;
    if (dst && proc && (src->kit == NYX || src->kit == KITSURA)) heal(a, a.src, amount * .18f);
  }
  Attack hit = a;
  hit.sub = bonus;
  event(EV_DAMAGE, hit, pos, amount, j, normalize(pos - body(a.src).center()));
  if (dst) {
    if (dst->hp <= .001f)
      die(j, a, false);
    else if (melee && has(*dst, REPRISAL))
      damage(from(j), a.src, amount * .25f, false);
  } else if (isMinion(j)) {
    auto& m = s.minions[j - ID_MINION];
    m.hp -= amount;
    if (m.hp <= 0) {
      m.alive = 0;
      event(EV_DEATH, a, m.pos, 0, j);
      reward(team(a.src), m.pos, m.type == MN_SIEGE ? 3 : 1.5f);
      if (src && has(*src, SALVAGE)) shield(a, a.src, src->maxHp * .04f, 10);
    }
  } else if (isStructure(j)) {
    auto& x = s.structures[j - ID_STRUCTURE];
    x.hp -= amount;
    if (x.hp <= 0) {
      x.hp = 0;
      x.alive = 0;
      event(EV_STRUCTURE_DOWN, a, x.pos, 5, j);
      reward(team(a.src), x.pos, 30);
      if (x.type == SX_GATE)
        finish(team(a.src));
      else {
        s.structures[j - ID_STRUCTURE + 1].vulnerable = 1;
        carve(a, x.pos, 4);
      }
    }
  } else if (j == ID_TITAN) {
    auto& t = s.titan;
    t.hp -= amount;
    if (t.hp <= 0) {
      if (t.team == NEUTRAL) {
        t.team = team(a.src);
        t.hp = t.maxHp;
        t.target = ID_NONE;
        t.nextAttack = now + secs(1);
        event(EV_TITAN_CAPTURED, a, t.pos, t.hp, j);
      } else {
        t.alive = 0;
        event(EV_DEATH, a, t.pos, 0, j);
      }
      reward(team(a.src), t.pos, 25);
    }
  } else {
    auto& z = s.zones[j - ID_TURRET];
    z.hp -= amount;
    if (z.hp <= 0) {
      z.alive = 0;
      event(EV_DEATH, a, z.pos, 0, j);
    }
  }
  if (src && proc) {
    if (src->kit == GRIMSHAW) status(a, j, ST_SLOW, 1, .25f);
    if (a.slot == 0) {
      if (dst && has(*src, VAMPIRE)) heal(a, a.src, amount * .18f);
      if (has(*src, FROST)) status(a, j, ST_SLOW, .8f, .3f);
      if (has(*src, TEMPEST) && ++rt.heroes[a.src].tempest % 4 == 0)
        blast(from(a.src, 0, 21), pos, 3, src->power, 0, 0, false);
    } else if (has(*src, TOXIN))
      status(a, j, ST_BURN, 2, .25f * src->power);
  }
  return true;
}
void SimOps::carve(Attack a, Vec3 p, float radius, Vec3 dir) {
  if (radius <= 0) return;
  auto before = w.events().size();
  sim.terrain({OP_CARVE, MT_ROCK, p, radius, 1, dir});
  rt.craters[rt.craterIndex++ % 128] = {p, radius, now + secs(5)};
  if (!isHero(a.src)) return;
  auto& h = s.heroes[a.src];
  auto& history = rt.heroes[a.src];
  h.terrainBroken += radius * radius;
  if (has(h, QUARRY) && now >= history.quarryAt) {
    history.quarryAt = now + secs(1);
    heal(a, a.src, .04f * h.maxHp);
  }
  if (h.kit == PIP && a.sub != 3) {
    // Read the new events by index. Secondary explosions may grow the World queue.
    auto end = w.events().size();
    for (auto i = before; i < end; i++)
      if (w.events()[i].type == WE_BLOCK_BROKEN)
        blast(from(a.src, a.slot, 3), w.events()[i].pos, 2.4f, .35f * h.power, 0, 0, false);
  }
}
void SimOps::blast(Attack a, Vec3 pos, float radius, float amount, float dig, float force, bool proc) {
  event(EV_EXPLOSION, a, pos, radius, ID_NONE, up(1));
  area(a, pos, radius, [&](EntityId j) {
    if (damage(a, j, amount, proc) && force > 0)
      push(a, j, heading(body(j).pos - pos) * force + up(force * .6f), .3f);
  });
  if (dig > 0) carve(a, pos, dig);
}
} // namespace sg
