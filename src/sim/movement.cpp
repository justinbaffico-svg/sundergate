#include "sim/sim.h"
#include "sim/augments.h"

namespace sg {
MoveParams moveParamsFor(const Hero& h, u32 tick) {
  const auto& def = heroDef(h.kit);
  MoveParams p;
  p.radius = def.radius;
  p.height = def.height;
  p.hover = h.kit == SERAPH;
  p.doubleJump = has(h, SKYHOOK);
  p.speed = h.moveSpeed;
  for (const auto& st : h.status)
    if (st.until > tick) {
      switch (st.type) {
      case ST_STUN:
      case ST_ROOT:
      case ST_AIRBORNE:
        p.canMove = p.canJump = false;
        break;
      case ST_HASTE:
        p.speed *= 1 + st.mag;
        break;
      case ST_SLOW:
        p.speed *= 1 - saturate(st.mag);
        break;
      case ST_LOW_GRAVITY:
        p.gravity = 4;
        break;
      default:
        break;
      }
    }
  p.canDash = p.canMove && tick >= h.readyAt[SLOT_DASH] && tick >= h.castUntil;
  return p;
}

void stepMovement(MoveState& m, const InputCmd& in, const MoveParams& p, const World& w, u32 tick, float dt) {
  m.yaw = in.yaw;
  m.pitch = in.pitch;
  Vec3 wish{in.moveX, 0, in.moveZ};
  if (lengthSq(wish) > 1) wish = normalize(wish);
  if (m.grounded) {
    m.coyoteTick = tick;
    m.jumps = 0;
  }
  if ((in.buttons & BTN_JUMP) && !m.jumpHeld) m.jumpUntil = tick + secs(.14f);
  m.jumpHeld = !!(in.buttons & BTN_JUMP);
  if ((in.buttons & BTN_DASH) && !m.dashHeld && p.canDash && tick >= m.dashUntil) {
    m.dashVel = normalize(wish, dirFromYawPitch(in.yaw, 0)) * 25.f;
    m.dashUntil = tick + secs(.2f);
  }
  m.dashHeld = !!(in.buttons & BTN_DASH);
  bool forced = tick < m.dashUntil;
  if (forced) {
    m.vel = m.dashVel;
    // Horizontal bursts stay level. Launches integrate a ballistic arc.
    if (m.dashVel.y != 0) {
      m.dashVel.y -= p.gravity * dt;
      if (m.dashVel.y == 0) m.dashVel.y = -.001f;
    }
  } else {
    bool coyote = m.grounded || (m.coyoteTick && tick <= m.coyoteTick + secs(.30f) && !m.jumps);
    if (p.canJump && m.jumpUntil && tick <= m.jumpUntil && (coyote || (p.doubleJump && m.jumps < 2))) {
      m.vel.y = p.jumpSpeed;
      m.grounded = 0;
      m.jumps = coyote ? 1 : 2;
      m.jumpUntil = 0;
    }
    Vec3 horizontal{m.vel.x, 0, m.vel.z};
    // Excess momentum bleeds off slowly in the air, even with opposite input.
    float rate = m.grounded ? (lengthSq(wish) > .01f ? 23.f : 30.f)
                            : (lengthSq(horizontal) > p.speed * p.speed * 1.25f || !p.canMove ? 1.85f : 6.f);
    horizontal = lerp(horizontal, wish * (p.canMove ? p.speed : 0.f), damp(rate, dt));
    m.vel.x = horizontal.x;
    m.vel.z = horizontal.z;
    float gravity = p.gravity * (p.hover && m.vel.y < 0 ? .48f : 1.f);
    m.vel.y = std::max(m.vel.y - gravity * dt, p.hover ? -5.f : -42.f);
  }
  const float lift = p.hover ? .4f : 0.f;
  // Mantle from the wall, never from open air. Give the capsule just enough
  // upward speed to clear the lip. Ordinary steering and collision still run,
  // so releasing the stick, knockback or a disappearing ledge can interrupt.
  if (!forced && p.canMove && m.vel.y <= 0 && m.vel.y > -12 && lengthSq(wish) > .09f) {
    Vec3 dir = normalize(wish);
    Vec3 lip = m.pos + dir * (p.radius + .6f);
    float top = w.groundY(lip.x, lip.z, m.pos.y - lift + 3.4f);
    float rise = top + lift - m.pos.y;
    if (rise > .5f && rise <= 3.2f && !w.solid({lip.x, top + p.height, lip.z}) &&
        !w.raycast(m.pos + Vec3{0, p.height - .1f, 0}, {0, 1, 0}, rise + .2f).hit) {
      m.vel.y = std::sqrt(2 * p.gravity * (rise + .24f)) + .5f * p.gravity * dt;
      m.grounded = 0;
    }
  }
  int count = clamp(int(std::ceil(length(m.vel) * dt / .32f)), 1, 8);
  for (int i = 0; i < count; i++) {
    Vec3 next = m.pos + m.vel * (dt / count);
    next.y -= lift;
    bool ground = false;
    Vec3 n;
    if (w.resolveCapsule(next, p.radius, p.height, n, ground)) {
      if (n.y < .55f && dot(m.vel, n) < 0) m.vel -= n * dot(m.vel, n);
    }
    if (!ground && m.grounded && m.vel.y <= 0) {
      float surface = w.groundY(next.x, next.z, next.y + .06f);
      if (surface >= next.y - .23f) {
        next.y = surface;
        ground = true;
      }
    }
    next.y += lift;
    m.pos = next;
    m.grounded = ground && m.vel.y <= 0;
    if (m.grounded) {
      m.vel.y = 0;
      m.coyoteTick = tick;
      m.jumps = 0;
    }
  }
  if (forced && tick + 1 == m.dashUntil) {
    m.vel.x *= .25f;
    m.vel.z *= .25f;
  }
}

void slideRoundStructures(Vec3& pos, Vec3& vel, float radius, const MatchState& s) {
  auto post = [&](Vec3 c, float r, float top) {
    if (pos.y > c.y + top) return;
    Vec3 d{pos.x - c.x, 0, pos.z - c.z};
    float reach = r + radius, l = length(d);
    if (l >= reach) return;
    Vec3 n = l > .01f ? d / l : Vec3{0, 0, 1};
    pos.x = c.x + n.x * reach;
    pos.z = c.z + n.z * reach;
    float into = n.x * vel.x + n.z * vel.z;
    if (into >= 0) return;
    vel.x -= n.x * into;
    vel.z -= n.z * into;
    // Turn a head-on bump into a sidestep so nobody stalls against the middle of a tower.
    Vec3 side{-n.z, 0, n.x};
    float along = side.x * vel.x + side.z * vel.z;
    float turn = -into * .7f * (along < 0 ? -1.f : 1.f);
    vel.x += side.x * turn;
    vel.z += side.z * turn;
  };
  for (const Structure& x : s.structures) {
    if (!x.alive) continue;
    if (x.type == SX_GATE) {
      post(x.pos + Vec3{0, 0, 4.1f}, .9f, 9);
      post(x.pos - Vec3{0, 0, 4.1f}, .9f, 9);
    } else
      post(x.pos, x.type == SX_OUTER ? 1.45f : 1.85f, 7);
  }
}
} // namespace sg
