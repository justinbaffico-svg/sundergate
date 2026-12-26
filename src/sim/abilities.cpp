// GameEvent sub on CAST / IMPACT / BEAM / EXPLOSION (0 unless specified):
// Odessa B impact: 1 precision hit. Brakka B, Kitsura B: 0/1/2 combo index. Brakka 3: 1 drag. Nyx 2: 1 returning,
// U: 1..6 strike. Cinder 1/3: 1 pool. Odessa 2: 1 armed trap. Thorne 3: 1 repair.
// Volta B: 1/2 chain hops. Grimshaw 2: 0..4 barrel. Kitsura 2: 1 reflection,
// U: 1..9 slash. Pip 1: 1 sticky, 2 children; 3 on any slot is Shrapnel.
// Seraph 1: 1 recast. Any kit: 20 Fallout, 21 Stormcall, 22 pillar, 23 boots,
// 24 Rift Rebound. Damage, status, death and match events follow types.h.
#include "sim/combat.h"

namespace sg {
void SimOps::wall(Attack a, Vec3 p, Vec3 dir, float width) {
  float life = a.slot == SLOT_DASH ? 2 : 6;
  auto* z = zone(a, p, width * .5f, life, dir);
  if (!z) return;
  Vec3 right = cross(dir, up(1));
  int count = int(width * .5f);
  for (int n = -count; n <= count; n++) {
    float x = float(n);
    Vec3 at = p + right * x - dir * (.065f * x * x);
    for (int l = 0; l < 2; l++)
      sim.terrain(
          {OP_FILL, u8(a.kit == THORNE ? MT_WOOD : MT_ROCK), at + up(.5f + 1.18f * l), 1.07f, 1, dir, z->dieTick});
  }
  event(EV_IMPACT, a, p, width * .5f, ID_NONE, dir);
}
void SimOps::cast(EntityId i, u8 slot) {
  auto& h = s.heroes[i];
  auto& hist = rt.heroes[i];
  auto& m = h.mv;
  auto& def = heroDef(h.kit);
  auto& skill = def.ability[slot];
  float cd = skill.cooldown;
  Attack a = from(i, slot);
  if (!slot) {
    float rate = h.attackSpeed + (h.kit == KITSURA ? h.passive * .05f : 0);
    for (auto& st : h.status)
      if (st.type == ST_ATTACK_SPEED && st.until > now) rate += st.mag;
    cd /= rate;
    hist.lastBasic = now;
    if (h.kit == KITSURA || h.kit == BRAKKA) {
      a.sub = h.comboStep;
      h.comboStep = (h.comboStep + 1) % 3;
    }
  }
  h.cdTicks[slot] = secs(cd);
  h.readyAt[slot] = now + h.cdTicks[slot];
  h.charges[slot]--;
  if (h.charges[slot]) h.readyAt[slot] = now + secs(.26f);
  if (h.kit == KITSURA && slot == 1) {
    if (!hist.recharge) hist.recharge = now + secs(8);
    if (!h.charges[slot]) h.readyAt[slot] = hist.recharge;
  }
  h.anim = slot ? AN_CAST_1 + slot - 1 : AN_BASIC_A + a.sub;
  h.animTick = now;
  h.castSlot = slot;
  for (auto& st : h.status)
    if (st.type == ST_INVISIBLE) st = {};
  Vec3 p = m.pos, origin = p + up(.62f * def.height);
  Vec3 dir = normalize(h.aim - origin, dirFromYawPitch(m.yaw, m.pitch));
  Vec3 f = normalize(flat(dir), dirFromYawPitch(m.yaw, 0));
  float pow = h.power, reach = skill.range;
  Vec3 goal = p + f * std::min(reach, distXZ(h.aim, p));
  if ((h.kit == BRAKKA && slot == 2) || (h.kit == THORNE && slot == 3))
    goal = p + f * clamp(distXZ(h.aim, p), 2.3f, reach);
  float gy = w.groundY(goal.x, goal.z, std::max(p.y + 3.f, h.aim.y + 1));
  goal.y = gy < -8 ? p.y : gy;
  event(EV_CAST, a, origin, reach, ID_NONE, dir, h.aim);
  if (slot == 4 && has(h, AEGIS))
    for (int j = 0; j < MAX_HEROES; j++)
      if (team(j) == h.team && distXZ(p, body(j).pos) < 9) shield(a, j, s.heroes[j].maxHp * .2f, 6);
  auto burst = [&](Vec3 delta, float seconds, bool jump) {
    u32 ticks = secs(seconds);
    float duration = ticks * DT;
    m.dashVel = delta / duration;
    if (jump) m.dashVel.y += 12 * (duration - DT);
    m.dashUntil = h.castUntil = now + ticks;
    if (!def.ranged) status(a, i, ST_ARMOR, 2, 55);
    hist.struck = {};
    hist.dragged = ID_NONE;
    event(EV_DASH, a, p, length(delta), ID_NONE, normalize(m.dashVel));
  };
  auto lob = [&](float speed, float g, float amount, float radius, float dig) {
    float d = clamp(distance(h.aim, origin), .5f, reach);
    float t = d / speed;
    fire(a, origin, dir * speed + up(.5f * g * t), t + .04f, amount * pow, radius, dig, ID_NONE, g);
  };
  auto spread = [&](float angle) { return rotate(quatYaw(angle), dir); };
  switch (h.kit) {
  case BRAKKA:
    if (!slot) cone(a, origin, f, 3, .28f, pow * 1.45f);
    if (slot == 1) line(a, p + up(.3f), f, 14, 1.4f, pow * 2, 1.4f);
    if (slot == 2) wall(a, goal, f, 8);
    if (slot == 3) burst(f * 12, .53f, false);
    if (slot == 4) burst(goal - p, .9f, true);
    break;
  case NYX:
    if (!slot) cone(a, origin, f, 3, .22f, pow * 1.05f);
    if (slot == 1) burst(f * 9, .27f, false);
    if (slot == 2)
      for (int n = -2; n <= 2; n++) fire(a, origin, spread(n * .17f) * 25, .56f, pow * .48f, .26f);
    if (slot == 3) {
      status(a, i, ST_INVISIBLE, 2.5f);
      status(a, i, ST_HASTE, 2.5f, .45f);
    }
    if (slot == 4) {
      h.castUntil = now + secs(1.5f);
      status(a, i, ST_INVISIBLE, 1.5f);
      status(a, i, ST_UNTARGETABLE, 1.5f);
      zone(a, p, 9, 1.5f, f);
    }
    break;
  case CINDER9:
    if (!slot) {
      cone(a, origin, dir, 9, .92f, pow * (.34f + .204f * h.passive));
      h.passive = std::min(1.f, h.passive + .085f);
    }
    if (slot == 1) lob(19, 25, 1.85f, .35f, 3);
    if (slot == 2) {
      blast(a, p, 5, pow * 1.45f);
      area(a, p, 5, [&](EntityId j) {
        status(a, j, ST_BURN, 3, pow * .24f);
        status(a, j, ST_SLOW, 2, .45f);
      });
    }
    if (slot == 3) {
      blast(a, p, 4, pow * 1.2f);
      zone(from(i, 3, 1), p, 4, 2);
      burst(f * 10, .8f, true);
    }
    if (slot == 4) {
      h.castUntil = now + secs(3);
      zone(a, origin, 1.6f, 3, dir);
    }
    break;
  case ODESSA:
    if (!slot || slot == 1)
      line(a, origin, dir, reach, slot ? .65f : .11f, pow * (slot ? 1.9f : 1.35f), slot ? .9f : 0);
    if (slot == 2) lob(24, 15, 0, .2f, 0);
    if (slot == 3) {
      blast(a, p, 2.5f, pow, 1.8f);
      burst(-f * 9, .57f, true);
    }
    if (slot == 4) zone(a, goal, 5, 1.2f, -up(1));
    break;
  case THORNE:
    if (!slot) {
      float t = reach;
      EntityId j = trace(a, origin, dir, t, .65f, nullptr, true);
      fire(a, origin, dir * 28, reach / 28, pow, .31f, 0, visible(j) ? j : ID_NONE);
    }
    if (slot == 1) line(a, origin, f, 16, 1.2f, pow * 1.5f);
    if (slot == 2) zone(a, goal, 5, 4);
    if (slot == 3) {
      bool broken = gy < p.y - 1;
      for (auto& c : rt.craters)
        if (c.until > now && distXZ(c.pos, goal) < c.radius) broken = true;
      if (broken) {
        sim.terrain({OP_HEAL, MT_GRASS, goal, 5});
        event(EV_IMPACT, from(i, 3, 1), goal, 5, ID_NONE, up(1));
      } else
        wall(a, goal, f, 7);
    }
    if (slot == 4) {
      sim.terrain({OP_HEAL, MT_GRASS, p, 12});
      event(EV_EXPLOSION, a, p, 12, ID_NONE, up(1));
      each([&](EntityId j) {
        if (distance(p, body(j).pos) <= 12) {
          if (team(j) == h.team)
            heal(a, j, 6 * pow);
          else
            status(a, j, ST_ROOT, 1.5f);
        }
      });
    }
    break;
  case VOLTA:
    if (!slot) arc(a, origin, dir);
    if (slot == 1) fire(a, origin, dir * 9, 24.f / 9, pow * .63f, .6f);
    if (slot == 2) {
      blast(a, p, 3.2f, pow * 1.4f);
      RayHit b = w.raycast(origin, f, 8);
      m.pos = p + f * (b.hit ? std::max(0.f, b.t - def.radius) : 8.f);
      event(EV_DASH, a, p, distance(p, m.pos), i, f, m.pos);
      blast(a, m.pos, 3.2f, pow * 1.4f);
    }
    if (slot == 3) {
      float t = 18;
      EntityId j = trace(a, origin, dir, t, .8f, nullptr, true);
      if (!isHero(j) || team(j) != h.team) j = i;
      status(a, j, ST_HASTE, 4, .35f);
      status(a, j, ST_ATTACK_SPEED, 4, .65f);
      beam(a, origin, body(j).center(), j);
    }
    if (slot == 4) zone(a, goal, 9, 4);
    break;
  case GRIMSHAW:
    if (!slot) cone(a, origin, f, 3.5f, -.15f, pow * 1.55f);
    if (slot == 1) fire(a, origin, dir * 30, .6f, 1.45f * pow, .4f);
    if (slot == 2)
      for (int n = -2; n <= 2; n++)
        fire(from(i, slot, n + 2), origin, spread(n * .18f) * 27, 24.f / 27, pow * .85f, .35f, 1.6f);
    if (slot == 3) {
      heal(a, i, (h.maxHp - h.hp) * .25f);
      status(a, i, ST_ARMOR, 3, 40);
    }
    if (slot == 4) zone(a, p, 3, 2, f);
    break;
  case KITSURA:
    if (!slot) {
      if (a.sub == 2)
        line(a, origin, f, 8, 1.4f, pow * 1.65f);
      else
        cone(a, origin, f, 3, .15f, pow);
    }
    if (slot == 1) burst(f * 7, .23f, false);
    if (slot == 2) status(a, i, ST_PARRY, 1);
    if (slot == 3) {
      float t = 22;
      auto target = trace(a, origin, dir, t, .7f);
      if (!visible(target)) target = nearest(h.team, h.aim, 6);
      for (int n = -1; n <= 1; n++) fire(a, origin, spread(n * .38f) * 24, 1.05f, pow * .9f, .28f, 0, target);
    }
    if (slot == 4) {
      h.castUntil = now + 36;
      if (auto* z = zone(a, p, 10, 1.2f, f)) z->length = h.passive;
      h.passive = 0;
    }
    break;
  case PIP:
    if (!slot) lob(24, 12, 1.16f, .28f, 1.2f);
    if (slot == 1) lob(19, 18, .7f, .3f, 0);
    if (slot == 2) {
      blast(a, p, 3.5f, pow * 1.6f, 2.2f, 12);
      burst(f * 9, 1.1f, true);
    }
    if (slot == 3) {
      if (auto* z = zone(a, goal, 13, 12)) z->hp = pow * 4;
    }
    if (slot == 4) zone(a, goal, 9, 2.2f);
    break;
  case SERAPH:
    if (!slot) fire(a, origin, dir * 14, .9f, pow * 1.13f, .27f);
    if (slot == 1) fire(a, origin, dir * 10, 2.4f, pow * 2, .52f, 2);
    if (slot == 2) blast(a, p, 6, pow * 1.8f, 0, 31);
    if (slot == 3) {
      blast(a, goal, 4, pow * 1.4f);
      area(a, goal, 4, [&](EntityId j) { push(a, j, up(12), 1); });
    }
    if (slot == 4) zone(a, goal, 9, 3.5f);
    break;
  }
  if (!slot && has(h, EXCAVATOR)) {
    Vec3 at = goal;
    if (!def.ranged) at = p + f * 2;
    carve(a, at, 1.15f);
  }
}
void SimOps::dashHit(EntityId i, Vec3 start) {
  auto& h = s.heroes[i];
  auto& hist = rt.heroes[i];
  if (now >= h.castUntil || h.mv.dashUntil != h.castUntil) return;
  auto a = from(i, h.castSlot);
  Vec3 p = h.mv.pos;
  if (h.kit == BRAKKA && h.castSlot == 4 && now + 1 == h.castUntil) {
    blast(a, p, 7, h.power * 5.8f, 7, 21);
    // Rebound toward the takeoff side, so the caster can steer clear of the hole.
    h.mv.vel = -heading(h.mv.dashVel) * 11 + up(12);
    h.mv.grounded = 0;
  }
  if (!((h.kit == BRAKKA && h.castSlot == 3) || ((h.kit == NYX || h.kit == KITSURA) && h.castSlot == 1))) return;
  area(a, lerp(start, p, .5f) + up(.9f), 1.35f, [&](EntityId j) {
    if (hist.struck.contains(j)) return;
    hist.struck.add(j);
    if (!damage(a, j, h.power * (h.kit == KITSURA ? 1.05f : 2.4f), true, true)) return;
    event(EV_IMPACT, a, body(j).center(), 1, j, normalize(p - start));
    if (h.kit == KITSURA) damage(a, j, h.power * 1.05f, true, true);
    if (h.kit == BRAKKA && isHero(j) && hist.dragged == ID_NONE) hist.dragged = j;
  });
  if (hist.dragged != ID_NONE && alive(hist.dragged)) {
    auto j = hist.dragged;
    Vec3 dir = heading(h.mv.dashVel);
    if (!s.heroes[j].isBot && now < rt.heroes[j].controlReady && !active(s.heroes[j], ST_STUN, now)) {
      hist.dragged = ID_NONE;
      return;
    }
    status(from(i, 3, 1), j, ST_STUN, .16f);
    auto& victim = s.heroes[j].mv;
    victim.pos = p + dir * 1.2f;
    victim.vel = h.mv.dashVel;
    if (now + 1 == h.castUntil) push(a, j, dir * 15 + up(6), .3f);
  }
}
} // namespace sg
