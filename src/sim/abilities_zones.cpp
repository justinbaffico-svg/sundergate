#include "sim/combat.h"
namespace sg {
Zone* SimOps::zone(Attack a, Vec3 p, float radius, float seconds, Vec3 dir, EntityId attached) {
  for (int n = 0; n < MAX_ZONES; n++) {
    auto& z = s.zones[n];
    if (z.alive) continue;
    z = {1,   team(a.src),         a.kit, a.slot,     a.sub, a.src, p, dir, radius, 0, 0,
         now, now + secs(seconds), now,   ++rt.serial};
    rt.attached[n] = attached;
    rt.zoneHits[n] = {};
    if (a.slot == SLOT_ULT && (a.kit == ODESSA || a.kit == PIP)) event(EV_IMPACT, a, p, radius, ID_NONE, -up(1));
    return &z;
  }
  return nullptr;
}
void SimOps::zones() {
  for (int n = 0; n < MAX_ZONES; n++) {
    auto& z = s.zones[n];
    if (!z.alive) continue;
    Attack a{z.owner, z.kit, z.slot, z.sub};
    auto& h = s.heroes[z.owner];
    if (z.kit == PIP && z.slot == 1 && alive(rt.attached[n])) z.pos = body(rt.attached[n]).center();
    if (now >= z.dieTick) {
      z.alive = 0;
      if (z.slot == 4) {
        if (z.kit == ODESSA) {
          beam(a, z.pos + up(24), z.pos);
          blast(a, z.pos, 5, 5 * h.power, 5, 15);
        }
        if (z.kit == PIP) blast(a, z.pos, 9, 7.5f * h.power, 9, 22);
        if (z.kit == SERAPH) blast(a, z.pos, 6, 3 * h.power, 5, 13);
      }
      if (z.kit == PIP && z.slot == 1) {
        event(EV_EXPLOSION, a, z.pos, 2, ID_NONE, up(1));
        a.sub = 2;
        for (int k = 0; k < 5; k++)
          fire(a, z.pos + up(.35f), dirFromYawPitch(k * TAU / 5, 0) * 4 + up(6), .7f, h.power * .92f, .22f, 2,
               ID_NONE, 22);
      }
      if ((z.slot == SLOT_DASH || (z.kit == BRAKKA && z.slot == 2) || (z.kit == THORNE && z.slot == 3)) &&
          has(h, DEMOLITION))
        blast(a, z.pos, z.radius + 2, 2 * h.power, 2, 10);
    } else if (now >= z.nextPulse)
      pulse(z, n);
  }
}
void SimOps::pulse(Zone& z, int n) {
  auto& h = s.heroes[z.owner];
  auto& hits = rt.zoneHits[n];
  Attack a{z.owner, z.kit, z.slot, z.sub};
  Vec3 p = z.pos;
  float pow = h.power, r = z.radius;
  u32 age = now - z.bornTick;
  z.nextPulse = z.dieTick;
  if (z.slot == SLOT_DASH) return;
  if (z.slot == 4 && (z.kit == KITSURA || z.kit == CINDER9 || z.kit == NYX) &&
      (!h.alive || active(h, ST_STUN, now) || active(h, ST_AIRBORNE, now))) {
    z.alive = 0;
    h.castUntil = now;
    return;
  }
  switch (z.kit) {
  case NYX: {
    z.nextPulse = now + 8;
    EntityId j = nearest(z.team, p + up(1), r, &hits, false);
    if (j == ID_NONE) {
      hits = {};
      j = nearest(z.team, p + up(1), r, nullptr, false);
    }
    if (j == ID_NONE) return;
    hits.add(j);
    a.sub = age / 8 + 1;
    Vec3 end = body(j).center();
    Vec3 v = dirFromYawPitch(age * 1.15f, 0);
    h.mv.pos = body(j).pos - v * 1.45f;
    h.mv.vel = {};
    beam(a, end - v * 2, end + v * 2, j);
    event(EV_IMPACT, a, end, 1, j, v);
    damage(a, j, pow * 1.15f, true, true);
    break;
  }
  case CINDER9:
    if (z.slot == 1 || z.slot == 3) {
      z.nextPulse = now + 12;
      area(a, p, r, [&](EntityId j) {
        damage(a, j, pow * .33f);
        status(a, j, ST_BURN, .65f, pow * .12f);
      });
    } else if (z.slot == 4) {
      z.nextPulse = now + 5;
      z.pos = h.mv.pos + up(heroDef(h.kit).height * .62f);
      z.dir = normalize(h.aim - z.pos, z.dir);
      z.length = 24;
      line(a, z.pos, z.dir, 24, 1.45f, pow * .45f);
      for (float t = 2; t <= 24; t += 2.4f) {
        Vec3 point = z.pos + z.dir * t;
        if (point.y > h.mv.pos.y + 3) continue;
        point.y = std::min(point.y, h.mv.pos.y + .4f);
        carve(a, point, 1.6f, z.dir);
      }
    }
    break;
  case ODESSA:
    if (z.slot == 2) {
      z.nextPulse = now + 2;
      bool triggered = false;
      area(a, p, r, [&](EntityId j) {
        if (!isHero(j) && !isMinion(j)) return;
        triggered = true;
        push(a, j, heading(p - body(j).pos) * std::min(12.f, distXZ(p, body(j).pos) * 4) + up(3));
        status(a, j, ST_ROOT, 1.2f);
        damage(a, j, pow);
      });
      if (triggered) {
        z.alive = 0;
        event(EV_EXPLOSION, a, p, r, ID_NONE, up(1));
      }
    }
    break;
  case THORNE:
    if (z.slot == 2) {
      z.nextPulse = now + 15;
      for (int i = 0; i < MAX_HEROES; i++)
        if (team(i) == z.team && distance(p, body(i).pos) < r) heal(a, i, pow * .53f);
    }
    break;
  case VOLTA:
    z.nextPulse = now + 15;
    area(a, p, r, [&](EntityId j) {
      Vec3 end = body(j).pos;
      beam(a, end + up(14), end, j);
      event(EV_IMPACT, a, end, 1.2f, j, -up(1));
      damage(a, j, pow * .72f);
      carve(a, end, 1.2f);
    });
    break;
  case GRIMSHAW:
    z.nextPulse = now + 2;
    z.pos += z.dir * (40.f / 30);
    carve(a, z.pos, 3, z.dir);
    area(a, z.pos, r, [&](EntityId j) {
      if (hits.contains(j)) return;
      hits.add(j);
      event(EV_IMPACT, a, body(j).center(), 3, j, z.dir);
      if (damage(a, j, pow * 5)) push(a, j, z.dir * 23 + up(12), .65f);
    });
    break;
  case KITSURA: {
    z.nextPulse = now + 4;
    a.sub = age / 4 + 1;
    Vec3 dir = rotate(quatYaw((int(a.sub) - 5) * .14f), z.dir);
    if (a.sub % 2 == 0) dir = rotate(quatYaw((5 - int(a.sub)) * .14f), z.dir);
    beam(a, p + up(1), p + dir * 10 + up(.5f));
    cone(a, p + up(1), z.dir, 10, .74f, pow * (.52f + .048f * z.length));
    for (float t = 1; t <= 10; t += 1.5f) carve(a, p + dir * t, 1, dir);
    break;
  }
  case PIP:
    if (z.slot == 3) {
      Vec3 muzzle = p + up(1.15f);
      auto j = nearest(z.team, muzzle, r);
      z.nextPulse = now + (j == ID_NONE ? 4 : 16);
      if (j == ID_NONE) return;
      z.dir = normalize(body(j).center() - muzzle);
      event(EV_CAST, {EntityId(ID_TURRET + n), KIT_NONE, MP_TURRET_SHOT}, muzzle, r, j, z.dir);
      fire({z.owner, KIT_NONE, MP_TURRET_SHOT}, muzzle, z.dir * 27, .66f, pow * .49f, .2f, 0, j);
    }
    break;
  case SERAPH:
    z.nextPulse = now + 3;
    area(a, p, r, [&](EntityId j) {
      Vec3 toward = p + up(1) - body(j).pos;
      push(a, j, normalize(toward) * std::min(14.f, 4 * length(toward)) + up(2));
      if (age % 12 == 0) {
        damage(a, j, pow * .38f);
        status(a, j, ST_SLOW, .6f, .7f);
      }
    });
    if (age % 15 == 0) {
      Vec3 edge = p + dirFromYawPitch(age * .24f, 0) * (5 - age * .04f);
      carve(a, edge, 1.8f, normalize(p - edge));
    }
    break;
  default:
    break;
  }
}
} // namespace sg
