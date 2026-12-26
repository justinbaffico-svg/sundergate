#include "client/camera.h"
namespace sg {
namespace {
/// Towers and Gates are models, not terrain, so the camera boom tests them separately. Returns the clear distance.
float clearOfStructures(const MatchState& s, Vec3 from, Vec3 dir, float maxT) {
  static const Vec3 half[3] = {{2.0f, 8.f, 2.0f}, {2.5f, 8.f, 2.5f}, {1.7f, 11.f, 5.0f}};
  for (const Structure& x : s.structures) {
    if (!x.alive) continue;
    Vec3 h = half[x.type]; Vec3 lo = x.pos - Vec3{h.x, .5f, h.z}, hi = x.pos + h; float t0 = -1e9f, t1 = 1e9f;
    const float o[3] = {from.x, from.y, from.z}, d[3] = {dir.x, dir.y, dir.z}, a[3] = {lo.x, lo.y, lo.z}, b[3] = {hi.x, hi.y, hi.z}; bool miss = false;
    for (int i = 0; i < 3 && !miss; i++) {
      if (std::fabs(d[i]) < 1e-5f) { miss = o[i] < a[i] || o[i] > b[i]; continue; }
      float u = (a[i] - o[i]) / d[i], v = (b[i] - o[i]) / d[i]; if (u > v) std::swap(u, v); t0 = std::max(t0, u); t1 = std::min(t1, v);
    }
    if (!miss && t0 <= t1 && t0 > 0) maxT = std::min(maxT, t0);  // t0 <= 0: already inside, let the boom leave
  }
  return maxT;
}
}  // namespace
void CameraRig::follow(Vec3 feet, float height, const World& w, const MatchState& s, float dt, float speed01) {
  Vec3 want = feet + Vec3{0, height * .86f + .25f, 0};
  if (first_ || distance(want, pivot_) > 9) { pivot_ = want; first_ = false; dist_ = 5; }
  // Horizontal follow is tight, vertical is softer so stairs and craters do not jolt the view.
  pivot_.x = want.x; pivot_.z = want.z; pivot_.y += (want.y - pivot_.y) * damp(14, dt);
  Vec3 f = dirFromYawPitch(yaw, pitch), r = normalize(cross(f, {0, 1, 0}), {0, 0, 1});
  float desired = 4.1f + height * .75f + speed01 * .35f;
  Vec3 shoulder = pivot_ + r * (.55f + height * .16f);
  RayHit side = w.raycast(pivot_, r, distance(shoulder, pivot_) + .25f);
  if (side.hit) shoulder = pivot_ + r * std::max(0.f, side.t - .25f);
  RayHit h = w.raycast(shoulder, -f, desired + .35f);
  float allowed = h.hit ? std::max(.7f, h.t - .35f) : desired;
  allowed = std::max(.7f, std::min(allowed, clearOfStructures(s, shoulder, -f, desired + .4f) - .4f));
  dist_ = allowed < dist_ ? allowed : dist_ + (allowed - dist_) * damp(5, dt);
  eye_ = shoulder - f * dist_;
  cam.pos = eye_; cam.forward = f; cam.fovY = fov;
}

void CameraRig::attract(const MatchState& s, const World& w, float time, float dt) {
  // Drift around the busiest cluster of living heroes.
  Vec3 best{0, 4, 0}; float bs = -1;
  for (const Hero& h : s.heroes) if (h.alive) {
    float n = 0; Vec3 c; for (const Hero& o : s.heroes) if (o.alive && distXZ(o.mv.pos, h.mv.pos) < 16) { n += o.team == h.team ? 1.f : 1.6f; c += o.mv.pos; }
    int k = 0; for (const Hero& o : s.heroes) k += o.alive && distXZ(o.mv.pos, h.mv.pos) < 16;
    if (n > bs && k) { bs = n; best = c / float(k); }
  }
  if (first_) { focus_ = best; first_ = false; }
  focus_ = lerp(focus_, best, damp(.7f, dt));
  float a = time * .07f; Vec3 off{std::cos(a) * 19, 9.5f + 2.5f * std::sin(time * .11f), std::sin(a) * 19};
  Vec3 at = focus_ + Vec3{0, 1.2f, 0}; Vec3 e = at + off;
  float g = w.groundY(e.x, e.z, 24); if (e.y < g + 2.5f) e.y = g + 2.5f;
  cam.pos = lerp(cam.pos, e, damp(1.5f, dt)); if (distance(cam.pos, e) > 60) cam.pos = e;
  cam.forward = normalize(at - cam.pos); cam.fovY = .95f;
}

void CameraRig::showcase(Vec3 feet, float height, float time) {
  float a = .35f + .18f * std::sin(time * .35f);
  Vec3 at = feet + Vec3{0, height * .56f, 0};
  Vec3 dir{std::cos(a), .10f, std::sin(a)};
  cam.pos = at + normalize(dir) * (height * 1.15f + 2.1f); cam.forward = normalize(at - cam.pos); cam.fovY = .8f; first_ = true;
}

void CameraRig::finish(float aspect, Vec3 shake, float roll) {
  cam.aspect = aspect; Camera& c = cam;
  // Portrait phones: keep a usable horizontal field of view.
  float fy = c.fovY; if (aspect < 1.2f) fy = clamp(2 * std::atan(std::tan(fy * .5f) * 1.2f / aspect), fy, 1.75f);
  c.fovY = fy; c.pos += shake;
  c.right = normalize(cross(c.forward, {0, 1, 0}), {0, 0, 1}); c.up = cross(c.right, c.forward);
  if (roll != 0) { Vec3 u = c.up * std::cos(roll) + c.right * std::sin(roll); c.right = normalize(cross(c.forward, u)); c.up = u; }
  c.view = lookAt(c.pos, c.pos + c.forward, c.up); c.proj = perspective(fy, aspect, c.zNear, c.zFar); c.viewProj = c.proj * c.view;
}

AimResult CameraRig::aim(const std::vector<ActorView>& actors, const World& w, Vec3 feet, float assist) const {
  Vec3 f = dirFromYawPitch(yaw, pitch); AimResult r;
  // Start level with the hero so nothing between camera and hero can be targeted.
  float skip = std::max(0.f, dot(feet + Vec3{0, 1, 0} - eye_, f)) + .4f; Vec3 o = eye_ + f * skip;
  RayHit h = w.raycast(o, f, 70); r.dist = h.hit ? h.t : 70; r.point = o + f * r.dist;
  float bestScore = 1e9f;
  for (const ActorView& a : actors) {
    if (!(a.flags & AF_ENEMY) || (a.flags & (AF_DEAD | AF_STEALTH))) continue;
    float rad = a.model < 10 ? .55f : (a.model <= MDL_MINION_SIEGE ? .5f : 2.0f);
    // Closest approach of the ray to the body's vertical axis.
    Vec3 base = a.pos; float hgt = a.height; Vec3 c = base + Vec3{0, hgt * .55f, 0};
    float t = dot(c - o, f); if (t < 0 || t > r.dist + 2.5f) continue;
    Vec3 p = o + f * t; float py = clamp(p.y, base.y + .15f, base.y + hgt); Vec3 onAxis{base.x, py, base.z};
    float miss = distance(p, onAxis), cone = rad + assist * (.35f + t * .055f);
    if (miss > cone) continue;
    float score = miss + t * .02f - (a.model < 10 ? .6f : 0);
    if (score < bestScore) { bestScore = score; r.target = a.id; r.point = miss <= rad ? p : lerp(p, onAxis, .85f); }
  }
  if (r.target != ID_NONE) r.dist = distance(r.point, o);
  return r;
}
}  // namespace sg
