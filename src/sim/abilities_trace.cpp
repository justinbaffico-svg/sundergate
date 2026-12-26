#include "sim/combat.h"
namespace sg {
// Earliest contact between a moving sphere and a vertical capsule. Test the
// cylinder and both round caps separately, including a start inside the body.
static float contact(Vec3 origin, Vec3 d, Body b, float width) {
  Vec3 v = origin - b.pos;
  float r = b.r + width;
  float dy = v.y - clamp(v.y, b.r, b.height - b.r);
  if (v.x * v.x + dy * dy + v.z * v.z <= r * r) return 0;
  float best = 1e6f;
  float a = lengthSq(flat(d)), k = dot(flat(v), flat(d));
  float disc = k * k - a * (lengthSq(flat(v)) - r * r);
  if (a > 1e-7f && disc >= 0) {
    float t = (-k - std::sqrt(disc)) / a, y = v.y + t * d.y;
    if (t >= 0 && y >= b.r && y <= b.height - b.r) best = t;
  }
  for (float y : {b.r, b.height - b.r}) {
    Vec3 o = v - up(y);
    float q = dot(o, d);
    float z = q * q - lengthSq(o) + r * r;
    if (z >= 0) {
      float t = -q - std::sqrt(z);
      if (t >= 0) best = std::min(best, t);
    }
  }
  return best;
}
EntityId SimOps::trace(Attack a, Vec3 p, Vec3 d, float& reach, float width, const HitSet* skip, bool allies) {
  EntityId hit = ID_NONE;
  u8 t = team(a.src);
  each([&](EntityId j) {
    if (j == a.src || (skip && skip->contains(j))) return;
    if (team(j) == t && !(allies && isHero(j))) return;
    auto b = body(j);
    float bounds = width + b.r + reach;
    if (std::abs(b.pos.x - p.x) > bounds || std::abs(b.pos.z - p.z) > bounds) return;
    float dist = contact(p, d, b, width);
    if (dist <= reach) {
      reach = dist;
      hit = j;
    }
  });
  return hit;
}
EntityId SimOps::nearest(u8 t, Vec3 p, float range, const HitSet* skip, bool los) const {
  EntityId hit = ID_NONE;
  each([&](EntityId j) {
    if (team(j) == t || !visible(j) || (skip && skip->contains(j)) ||
        (isStructure(j) && !s.structures[j - ID_STRUCTURE].vulnerable))
      return;
    Vec3 delta = body(j).center() - p;
    float dist = length(delta);
    if (dist < range && (!los || !w.raycast(p, normalize(delta), dist).hit)) {
      hit = j;
      range = dist;
    }
  });
  return hit;
}
void SimOps::line(Attack a, Vec3 p, Vec3 d, float reach, float width, float amount, float dig) {
  bool single = a.kit == ODESSA && a.slot == 0;
  if (single || a.kit == THORNE) {
    auto wall = w.raycast(p, d, reach);
    if (wall.hit) reach = wall.t;
  }
  EntityId dst = ID_NONE;
  if (single) {
    dst = trace(a, p, d, reach, width);
    if (dst != ID_NONE) {
      auto target = body(dst);
      if (isHero(dst) && (p + d * reach).y > target.pos.y + .78f * target.height) a.sub = 1;
      event(EV_IMPACT, a, p + d * reach, width, dst, d);
      damage(a, dst, amount);
    }
  } else
    each([&](EntityId j) {
      if (team(a.src) == team(j)) return;
      float t = contact(p, d, body(j), width);
      if (t > reach) return;
      if (damage(a, j, amount)) {
        event(EV_IMPACT, a, p + d * t, width, j, d);
        if (a.kit == BRAKKA) push(a, j, up(8), .6f);
        if (a.kit == THORNE) status(a, j, ST_ROOT, 1.1f);
      }
    });
  if (reach < heroDef(a.kit).ability[a.slot].range && dst == ID_NONE && (single || a.kit == THORNE))
    event(EV_IMPACT, a, p + d * reach, width, ID_NONE, -d);
  beam(a, p, p + d * reach, dst);
  if (dig > 0)
    for (float t = dig; t <= reach + .25f; t += dig * 1.4f) carve(a, p + d * t, dig, d);
}
void SimOps::cone(Attack a, Vec3 p, Vec3 dir, float range, float cosine, float amount) {
  area(a, p, range, [&](EntityId j) {
    Vec3 delta = body(j).center() - p;
    auto n = normalize(delta);
    if (dot(heading(delta), heading(dir)) < cosine || (a.kit == CINDER9 && dot(n, dir) < cosine - .12f)) return;
    if (w.raycast(p, n, std::max(0.f, length(delta) - body(j).r)).hit) return;
    if (damage(a, j, amount, true, a.kit != CINDER9)) {
      event(EV_IMPACT, a, p + delta, 1, j, n);
      if (a.kit == BRAKKA && a.sub == 2) push(a, j, heading(delta) * 13 + up(5), .28f);
    }
  });
}
void SimOps::arc(Attack a, Vec3 p, Vec3 dir) {
  auto& h = s.heroes[a.src];
  h.passive = h.passive >= 3 ? 0 : h.passive + 1;
  float t = 19;
  auto wall = w.raycast(p, dir, t);
  if (wall.hit) t = wall.t;
  EntityId j = trace(a, p, dir, t, .3f);
  if (j == ID_NONE) {
    beam(a, p, p + dir * t);
    if (wall.hit) event(EV_IMPACT, a, wall.pos, .4f, ID_NONE, wall.normal);
    return;
  }
  HitSet struck;
  for (int hop = 0; hop < 3 && j != ID_NONE; hop++) {
    a.sub = hop;
    Vec3 e = body(j).center();
    struck.add(j);
    beam(a, p, e, j);
    event(EV_IMPACT, a, e, .6f, j, normalize(e - p));
    damage(a, j, h.power * (1 - .18f * hop));
    if (!h.passive) status(a, j, ST_STUN, .4f);
    p = e;
    j = nearest(h.team, e, 6, &struck);
  }
}
Projectile* SimOps::fire(Attack a, Vec3 p, Vec3 velocity, float seconds, float amount, float radius, float dig,
                         EntityId dst, float gravity) {
  for (int n = 0; n < MAX_PROJECTILES; n++) {
    auto& q = s.projectiles[n];
    if (q.alive) continue;
    q = {1,   team(a.src),         a.kit, a.slot,     a.sub, a.src, dst, p, velocity, gravity, radius, dig, amount,
         now, now + secs(seconds), 0,     ++rt.serial};
    rt.projectileHits[n] = {};
    return &q;
  }
  return nullptr;
}
void SimOps::impact(Projectile& q, EntityId j, Vec3 n) {
  Attack a{q.owner, q.kit, q.slot, q.sub};
  event(EV_IMPACT, a, q.pos, q.radius, j, n);
  q.alive = 0;
  if (q.kit == PIP && q.slot == 1 && !q.sub) {
    if (j != ID_NONE) damage(a, j, q.damage);
    a.sub = 1;
    zone(a, q.pos, 2, .5f, {}, j);
  } else if (q.kit == ODESSA && q.slot == 2) {
    Vec3 p = q.pos;
    float y = w.groundY(p.x, p.z, p.y + 1);
    if (y > -10) p.y = y;
    a.sub = 1;
    zone(a, p, 3, 10);
  } else if (q.kit == CINDER9) {
    blast(a, q.pos, 3.5f, q.damage, 3, 7);
    a.sub = 1;
    zone(a, q.pos, 4, 4);
  } else if (q.kit == SERAPH && q.slot == 1)
    blast(a, q.pos, 4, q.damage, 2, 9);
  else if (q.carve > 0)
    blast(a, q.pos, q.carve + .95f, q.damage, q.carve);
  else if (j != ID_NONE) {
    if (q.kit == THORNE && q.team == team(j))
      heal(a, j, q.damage);
    else if (damage(a, j, q.damage) && q.kit == GRIMSHAW && q.slot == 1 && alive(q.owner)) {
      Vec3 delta = body(q.owner).pos - body(j).pos;
      push(a, j, heading(delta) * std::min(48.f, length(delta) * 3.35f) + up(6), .48f);
      beam(a, body(q.owner).center(), q.pos, j);
    }
  }
}
void SimOps::missiles() {
  for (int n = 0; n < MAX_PROJECTILES; n++) {
    auto& q = s.projectiles[n];
    if (!q.alive) continue;
    auto& hits = rt.projectileHits[n];
    Attack a{q.owner, q.kit, q.slot, q.sub};
    bool fan = q.kit == NYX && q.slot == 2, orb = q.slot == 1 && (q.kit == SERAPH || q.kit == VOLTA);
    if (fan && !q.sub && now >= q.dieTick) {
      q.sub = a.sub = 1;
      hits = {};
      q.target = q.owner;
      q.dieTick = now + secs(1.2f);
    }
    if (now >= q.dieTick) {
      impact(q, ID_NONE, up(1));
      continue;
    }
    if (q.kit == SERAPH && !q.slot) q.vel += normalize(q.vel) * (30 * DT);
    if (q.target != ID_NONE && visible(q.target)) {
      Vec3 delta = body(q.target).center() - q.pos;
      if (fan && lengthSq(delta) < 1) {
        q.alive = 0;
        continue;
      }
      float turn = fan || q.kit == KIT_NONE ? 1.f : .4f;
      q.vel = normalize(lerp(normalize(q.vel), normalize(delta), turn), normalize(delta)) * length(q.vel);
    }
    Vec3 delta = q.vel * DT - up(.5f * q.gravity * DT * DT);
    q.vel.y -= q.gravity * DT;
    float dist = length(delta);
    Vec3 dir = normalize(delta);
    // Sweep the nose and four rim points through the terrain and block grid.
    // Keep the surface point for impact FX, compare center travel with actors.
    auto wall = w.raycast(q.pos, dir, dist + q.radius);
    if (wall.hit) wall.t = std::max(0.f, wall.t - q.radius);
    Vec3 right = normalize(cross(dir, up(1)), {1, 0, 0}) * q.radius;
    Vec3 top = cross(dir, right);
    for (auto offset : {right, -right, top, -top}) {
      auto edge = w.raycast(q.pos + offset, dir, wall.hit ? wall.t : dist);
      if (edge.hit && (!wall.hit || edge.t < wall.t)) wall = edge;
    }
    if (wall.hit) dist = wall.t;
    if (orb && (now - q.bornTick) % 6 == 0) {
      area(a, q.pos, q.kit == VOLTA ? 3 : 4, [&](EntityId j) {
        Vec3 end = body(j).center();
        if (q.kit == VOLTA) {
          beam(a, q.pos, end, j);
          damage(a, j, q.damage);
        } else {
          status(a, j, ST_SLOW, .8f, .55f);
          push(a, j, heading(q.pos - end) * 9 + up(2));
        }
      });
    }
    float t = dist;
    EntityId j = ID_NONE;
    if (q.kit == KIT_NONE && q.slot == MP_TOWER_BOLT && visible(q.target)) {
      float time = contact(q.pos, dir, body(q.target), q.radius);
      if (time <= dist) {
        t = time;
        j = q.target;
      }
    } else
      j = trace(a, q.pos, dir, t, q.radius, &hits, q.kit == THORNE);
    if (j != ID_NONE && isHero(j) && active(s.heroes[j], ST_PARRY, now) && team(j) != q.team) {
      q.pos += dir * t;
      event(EV_IMPACT, from(j, 2, 1), q.pos, q.radius, q.owner, -dir);
      q.target = q.owner;
      q.owner = j;
      q.team = team(j);
      q.vel = -q.vel;
      hits = {};
      q.dieTick = now + secs(1);
      continue;
    }
    if (orb) j = ID_NONE;
    if (fan) {
      while (j != ID_NONE) {
        event(EV_IMPACT, a, q.pos + dir * t, q.radius, j, dir);
        damage(a, j, q.damage);
        hits.add(j);
        t = dist;
        j = trace(a, q.pos, dir, t, q.radius, &hits);
      }
    }
    if (j != ID_NONE) {
      q.pos += dir * t;
      impact(q, j, dir);
    } else if (wall.hit) {
      q.pos = wall.pos;
      if (fan && !q.sub) {
        q.pos += wall.normal * (q.radius + .12f);
        q.dieTick = now + 1;
        event(EV_IMPACT, a, q.pos, q.radius, ID_NONE, wall.normal);
      } else
        impact(q, ID_NONE, wall.normal);
    } else
      q.pos += delta;
  }
}
} // namespace sg
