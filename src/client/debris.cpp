#include "client/debris.h"
#include <array>

namespace sg {
namespace {
struct Body {
  BlockInstance box;
  Vec3 velocity, momentum, invInertia;
  float age = 0, life = 9, quiet = 0;
  int block = -1, epoch = -1;
  Vec3 angular(Vec3 v) const { return rotate(box.rot, rotate(conj(box.rot), v) * invInertia); }
  void launch(Vec3 vel, Vec3 spin) {
    velocity = vel;
    Vec3 h = box.half * box.half;
    Vec3 inertia{(h.y + h.z) / 3, (h.x + h.z) / 3, (h.x + h.y) / 3};
    invInertia = {1 / inertia.x, 1 / inertia.y, 1 / inertia.z};
    momentum = rotate(box.rot, inertia * rotate(conj(box.rot), spin));
  }
  void integrate(float dt, const World& world) {
    if (quiet > .36f) return;
    velocity.y -= 22 * dt;
    velocity *= 1 - .24f * dt;
    box.pos += velocity * dt;
    Vec3 spin = angular(momentum);
    Quat dq = Quat{spin.x, spin.y, spin.z, 0} * box.rot;
    auto q = box.rot;
    box.rot =
        normalize(Quat{q.x + dq.x * dt * .5f, q.y + dq.y * dt * .5f, q.z + dq.z * dt * .5f, q.w + dq.w * dt * .5f});
    momentum *= 1 - .38f * dt;
    if (world.density(box.pos) < -length(box.half) - .06f) return;
    Vec3 a = rotate(box.rot, {box.half.x, 0, 0}), b = rotate(box.rot, {0, box.half.y, 0}),
         c = rotate(box.rot, {0, 0, box.half.z});
    float deep = 0;
    Vec3 push{};
    int contacts = 0;
    for (int j = 0; j < 8; j++) {
      Vec3 arm = (j & 1 ? a : -a) + (j & 2 ? b : -b) + (j & 4 ? c : -c);
      Vec3 point = box.pos + arm;
      float pen = world.density(point);
      if (pen < -.012f) continue;
      Vec3 n = world.normal(point);
      if (pen > deep) {
        deep = pen;
        push = n;
      }
      contacts++;
      // Unit mass. Account for the angular velocity at the contact point and the
      // effective inverse mass along each impulse direction.
      auto mass = [&](Vec3 axis) {
        Vec3 torque = cross(arm, axis);
        return 1 / (1 + dot(torque, angular(torque)));
      };
      Vec3 v = velocity + cross(angular(momentum), arm);
      float vn = dot(v, n);
      if (vn >= 0) continue;
      float bounce = vn < -2 ? .27f : 0;
      float normalImpulse = -(1 + bounce) * vn * mass(n);
      Vec3 tangent = v - n * vn;
      float speed = length(tangent);
      Vec3 impulse = n * normalImpulse;
      if (speed > 1e-5f) {
        tangent = tangent / speed;
        impulse -= tangent * std::min(normalImpulse * .68f, speed * mass(tangent));
      }
      velocity += impulse;
      momentum += cross(arm, impulse);
    }
    if (!contacts) {
      quiet = 0;
      return;
    }
    box.pos += push * (deep * .86f);
    momentum *= 1 - std::min(.55f, dt * contacts * 4);
    if (lengthSq(velocity) < .28f && lengthSq(angular(momentum)) < 1.8f)
      quiet += dt;
    else
      quiet = 0;
  }
};
struct Flight {
  Vec3 pos;
  Quat rot;
  u32 start = 0;
  int epoch = -1;
};
} // namespace
struct Debris::Impl {
  std::vector<BlockInstance> out;
  std::vector<Body> bodies;
  std::array<Flight, MAX_BLOCKS> flights;
  int budget = 2000, cursor = 0;
  Rng rng{129876};
  u32 last = 0;
  float fraction = 0;
  void spawn(Body body) {
    if (int(bodies.size()) < budget)
      bodies.push_back(body);
    else if (budget) {
      // Prefer expiring or sleeping rubble. Fixed work even for a full shock front.
      int best = cursor;
      for (int j = 0; j < 6; j++) {
        auto score = [](const Body& b) { return b.age / b.life + (b.quiet > .36f ? 1 : 0); };
        if (score(bodies[cursor]) > score(bodies[best])) best = cursor;
        cursor = (cursor + 1) % budget;
      }
      bodies[best] = body;
    }
  }
};
Debris::Debris() : d(new Impl) {
  setBudget(2000);
}
Debris::~Debris() {
  delete d;
}
void Debris::reset() {
  d->out.clear();
  d->bodies.clear();
  d->flights.fill({});
  d->last = 0;
  d->cursor = 0;
  d->fraction = 0;
}
void Debris::setBudget(int maxBodies) {
  d->budget = clamp(maxBodies, 0, 8192);
  d->cursor = 0;
  d->bodies.reserve(d->budget);
  if (int(d->bodies.size()) > d->budget) d->bodies.resize(d->budget);
  d->out.reserve(d->budget + MAX_BLOCKS);
}
void Debris::onWorldEvent(const WorldEvent& e, const World& w) {
  auto& rng = d->rng;
  if (e.type == WE_BLOCK_BROKEN && e.block < w.blocks().size()) {
    const auto& b = w.blocks()[e.block];
    Body a;
    a.block = e.block;
    a.epoch = w.epoch();
    a.box = {e.pos, b.rot, b.half, b.mat, b.shape, 100};
    a.launch(e.impulse + rng.unit() * 2, rng.unit() * rng.range(2, 8));
    a.life = rng.range(9, 16);
    d->spawn(a);
  } else if (e.type == WE_CARVED) {
    int count = clamp(int(e.radius * 7), 3, 48);
    for (int i = 0; i < count; i++) {
      Body a;
      Vec3 v = rng.unit();
      v.y = std::fabs(v.y) * .55f;
      float r = rng.range(.075f, .29f) * std::min(1.4f, .7f + .12f * e.radius);
      a.box = {e.pos + v * e.radius * .72f,
               quatYaw(i),
               {r, r * rng.range(.48f, 1), r * rng.range(.65f, 1.32f)},
               e.mat,
               u8(i % 4 == 0),
               255};
      a.launch(v * rng.range(2, 11) + Vec3{0, rng.range(4, 11), 0} + e.impulse * 1.5f, rng.unit() * rng.range(4, 18));
      a.life = rng.range(3, 7);
      d->spawn(a);
    }
  }
}
void Debris::impulse(Vec3 pos, float radius, float strength) {
  for (auto& b : d->bodies) {
    Vec3 v = b.box.pos - pos;
    float dist = length(v);
    if (dist >= radius) continue;
    float f = (1 - dist / radius) * strength;
    b.velocity += (normalize(v) + Vec3{0, .55f, 0}) * f;
    b.momentum += cross(d->rng.unit() * b.box.half, normalize(v)) * (.16f * f);
    b.quiet = 0;
  }
}
void Debris::attract(Vec3 pos, float radius, float strength) {
  for (auto& b : d->bodies) {
    Vec3 v = pos - b.box.pos;
    float dist = length(v);
    if (dist >= radius) continue;
    Vec3 axis = normalize(v);
    b.velocity += (axis + cross({0, 1, 0}, axis) * .25f) * ((1 - dist / radius) * strength);
    b.quiet = 0;
  }
}
void Debris::step(float dt, const World& w, u32 tick) {
  dt = clamp(dt, 0.f, .067f);
  d->fraction = tick == d->last ? std::min(.99f, d->fraction + dt * TICK_HZ) : 0;
  d->last = tick;
  d->out.clear();
  int steps = clamp(int(std::ceil(dt * 59)), 1, 4);
  for (size_t i = 0; i < d->bodies.size();) {
    Body& b = d->bodies[i];
    b.age += dt;
    bool returning = b.epoch == w.epoch() && b.block >= 0 && b.block < int(w.blocks().size()) &&
                     w.blocks()[b.block].state != BS_BROKEN;
    if (returning) d->flights[b.block] = {b.box.pos, b.box.rot, w.blocks()[b.block].changedTick, b.epoch};
    if (returning || b.age >= b.life || b.box.pos.y < -26) {
      b = d->bodies.back();
      d->bodies.pop_back();
      continue;
    }
    if (b.quiet > .36f && w.density(b.box.pos) < -length(b.box.half) - .1f) b.quiet = 0;
    for (int j = 0; j < steps; j++) b.integrate(dt / steps, w);
    auto box = b.box;
    box.heat = u8(box.heat * saturate(1 - b.age * .57f));
    box.fade = u8(255 * saturate(b.life - b.age));
    d->out.push_back(box);
    i++;
  }
  for (int i = 0; i < int(w.blocks().size()); i++) {
    const Block& b = w.blocks()[i];
    if (b.state != BS_RETURNING) continue;
    auto& f = d->flights[i];
    Rng rng(hash32(i + 1));
    Vec3 spin = rng.unit();
    if (f.epoch != w.epoch() || f.start != b.changedTick) {
      f = {b.pos + Vec3{spin.x * 8, -18 - b.pos.y, spin.z * 8}, quatAxisAngle(spin, 2.7f), b.changedTick, w.epoch()};
    }
    float t = saturate((float(tick >= f.start ? tick - f.start : 0) + d->fraction) / BLOCK_RETURN);
    float u = smoothstep(0, 1, t), arc = 4 * u * (1 - u);
    Vec3 p = lerp(f.pos, b.pos, u) + Vec3{spin.z * 4, 3.6f, -spin.x * 4} * arc;
    Quat q = quatAxisAngle(spin, TAU * u) * nlerp(f.rot, b.rot, u);
    d->out.push_back({p, q, b.half, b.mat, b.shape, u8(255 * arc)});
  }
}
const std::vector<BlockInstance>& Debris::instances() const {
  return d->out;
}
} // namespace sg
