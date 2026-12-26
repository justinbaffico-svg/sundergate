#include "sim/world_internal.h"
namespace sg {
using namespace land;
namespace {
Vec3 abs3(Vec3 v) {
  return {std::fabs(v.x), std::fabs(v.y), std::fabs(v.z)};
}
bool slab(Vec3 p, Vec3 v, Vec3 h, float& lo, float& hi, Vec3& n) {
  auto clip = [&](float a, float d, float r, Vec3 axis) {
    if (std::fabs(d) < 1e-8f) return std::fabs(a) <= r;
    float t = -a / d, s = r / std::fabs(d);
    if (t - s > lo) {
      lo = t - s;
      n = d > 0 ? -axis : axis;
    }
    hi = std::min(hi, t + s);
    return hi >= lo;
  };
  return clip(p.x, v.x, h.x, {1, 0, 0}) && clip(p.y, v.y, h.y, {0, 1, 0}) && clip(p.z, v.z, h.z, {0, 0, 1});
}
// Restricted to a line, a trilinear cell is a cubic. Check its turning points as
// well as the endpoints so grazing rays cannot skip a thin lip within one voxel.
float crossing(const u8* g, Vec3 p, Vec3 s) {
  auto row = [&](int i, float t) { return lerp(g[i], g[i + 1], p.x + s.x * t); };
  auto eval = [&](float t) {
    float z = p.z + s.z * t;
    return lerp(lerp(row(0, t), row(GNX, t), z), lerp(row(Plane, t), row(Plane + GNX, t), z), p.y + s.y * t) - 128;
  };
  float a = eval(0);
  if (a > 0) return 0;
  float v = eval(1), b = eval(1.f / 3), c = eval(2.f / 3);
  float A = 13.5f * (v - 3 * c + 3 * b - a), B = 9 * (c - 2 * b + a) - A / 3, C = v - a - B * .5f - A / 3;
  float end = 1;
  if (std::fabs(A) < 1e-5f) {
    if (B < 0 && C > 0) end = std::min(1.f, -C / B);
  } else {
    float discr = B * B - 4 * A * C;
    if (discr >= 0) {
      float t = (-B - std::sqrt(discr)) / (2 * A);
      if (t > 0 && t < 1 && eval(t) > 0) end = t;
    }
  }
  if (eval(end) <= 0) return 2;
  float l = 0;
  for (int i = 0; i < 15; i++) {
    float mid = (l + end) * .5f;
    if (eval(mid) > 0)
      end = mid;
    else
      l = mid;
  }
  return end;
}
} // namespace
Vec3 World::normal(Vec3 p) const {
  constexpr float r = .18f;
  auto diff = [&](Vec3 e) { return density(p - e) - density(p + e); };
  return normalize(Vec3{diff({r, 0, 0}), diff({0, r, 0}), diff({0, 0, r})});
}
bool World::solid(Vec3 p) const {
  if (density(p) > 0) return true;
  bool hit = false;
  d->nearby(p, 0, [&](int, const Block& b) {
    Vec3 v = abs3(p - b.pos) - b.half;
    if (std::max({v.x, v.y, v.z}) <= 0) hit = true;
  });
  return hit;
}
RayHit World::raycast(Vec3 from, Vec3 dir, float maxT) const {
  RayHit h;
  if (!(maxT >= 0) || lengthSq(dir) < 1e-12f) return h;
  dir = normalize(dir);
  Vec3 half = Vec3{GNX - 1, GNY - 1, GNZ - 1} * (.5f * CELL), n{};
  float t = 0, end = maxT;
  if (!slab(from - GRID_ORIGIN - half, dir, half, t, end, n)) return h;
  Vec3 q = (from - GRID_ORIGIN) / CELL, v = dir / CELL;
  int x = clamp(int(q.x + v.x * t), 0, GNX - 2), y = clamp(int(q.y + v.y * t), 0, GNY - 2),
      z = clamp(int(q.z + v.z * t), 0, GNZ - 2);
  auto boundary = [](float q, float v, int i) { return v == 0 ? 1e30f : (i + (v > 0) - q) / v; };
  int bin = -1;
  for (int count = 0; count < GNX + GNY + GNZ && t <= end; count++) {
    int k = x / 5 + BX * (z / 5);
    if (k != bin) {
      bin = k;
      for (int i : d->home().bins[bin]) {
        const Block& b = d->blocks[i];
        if (b.state != BS_INTACT) continue;
        float a = 0, best = end;
        Vec3 face = -dir;
        if (slab(from - b.pos, dir, b.half, a, best, face)) {
          end = a;
          h = {true, a, from + dir * a, face, i, b.mat};
        }
      }
    }
    float tx = boundary(q.x, v.x, x), ty = boundary(q.y, v.y, y), tz = boundary(q.z, v.z, z);
    float stop = std::max(t, std::min({tx, ty, tz, end}));
    int idx = cellIndex(x, y, z);
    const u8* g = d->den.data() + idx;
    if (g[0] > 128 || g[1] > 128 || g[GNX] > 128 || g[GNX + 1] > 128 || g[Plane] > 128 || g[Plane + 1] > 128 ||
        g[Plane + GNX] > 128 || g[Plane + GNX + 1] > 128) {
      float u = crossing(g, q + v * t - Vec3{float(x), float(y), float(z)}, v * (stop - t));
      if (u <= 1) {
        float a = lerp(t, stop, u);
        Vec3 pos = from + dir * a;
        Vec3 m = q + v * a;
        int j = cellIndex(clamp(int(m.x + .5f), 0, GNX - 1), clamp(int(m.y + .5f), 0, GNY - 1),
                          clamp(int(m.z + .5f), 0, GNZ - 1));
        return {true, a, pos, normal(pos), -1, d->mat[j]};
      }
    }
    if (stop >= end) break;
    if (tx <= stop) x += v.x > 0 ? 1 : -1;
    if (ty <= stop) y += v.y > 0 ? 1 : -1;
    if (tz <= stop) z += v.z > 0 ? 1 : -1;
    if (x < 0 || x >= GNX - 1 || y < 0 || y >= GNY - 1 || z < 0 || z >= GNZ - 1) break;
    t = stop;
  }
  return h;
}
float World::groundY(float x, float z, float from) const {
  float u = (x + 88) / CELL, v = (z + 28) / CELL;
  if (u < 0 || u >= GNX - 1 || v < 0 || v >= GNZ - 1 || from < -16) return Rift;
  float best = Rift;
  d->nearby({x, from, z}, 0, [&](int, const Block& b) {
    if (std::fabs(x - b.pos.x) <= b.half.x && std::fabs(z - b.pos.z) <= b.half.z && from >= b.pos.y - b.half.y)
      best = std::max(best, std::min(from, b.pos.y + b.half.y));
  });
  int i = int(u), k = int(v);
  float last = -128;
  for (int j = std::min(49, int((std::min(from, 24.f) + 16) / CELL) + 1); j >= 0; j--) {
    float y = (j - 20) * CELL;
    if (y + CELL <= best) break;
    const u8* g = d->den.data() + cellIndex(i, j, k);
    float a = lerp(lerp(g[0], g[1], u - i), lerp(g[GNX], g[GNX + 1], u - i), v - k) - 128;
    if (a > 0) {
      float surface = y + CELL * a / (a - last);
      return std::max(best, std::min(from, surface));
    }
    last = a;
  }
  return best;
}
bool World::resolveCapsule(Vec3& p, float r, float h, Vec3& n, bool& grounded) const {
  grounded = false;
  n = {};
  bool hit = false;
  r = clamp(r, .04f, 2.f);
  h = std::max(h, 2 * r);
  int spans = std::max(1, int(std::ceil((h - 2 * r) / std::max(.24f, 1.2f * r))));
  for (int pass = 0; pass < 5; pass++) {
    Vec3 before = p;
    for (int j = 0; j <= spans; j++) {
      Vec3 c = p + Vec3{0, lerp(r, h - r, float(j) / spans), 0};
      float pen = density(c) + r;
      if (pen < -.025f) continue;
      Vec3 axis = normal(c);
      if (j == 0 && axis.y > .58f) {
        grounded = true;
        if (pen > 0) p.y += pen / axis.y;
      } else if (pen > 0) {
        if (j > 0 && axis.y > 0 && axis.y < .58f) axis = normalize(Vec3{axis.x, 0, axis.z});
        p += axis * pen;
      } else
        continue;
      n = axis;
      hit = true;
    }
    d->nearby(p, r + .1f, [&](int, const Block& b) {
      Vec3 a = p - b.pos;
      float y0 = b.pos.y - b.half.y, y1 = b.pos.y + b.half.y;
      if (y1 < p.y - .03f || y0 >= p.y + h) return;
      float dx = a.x - clamp(a.x, -b.half.x, b.half.x), dz = a.z - clamp(a.z, -b.half.z, b.half.z);
      float lateral = dx * dx + dz * dz;
      if (lateral >= r * r) return;
      float sy = clamp(b.pos.y, p.y + r, p.y + h - r);
      Vec3 gap{dx, sy - clamp(sy, y0, y1), dz};
      if (y1 - p.y <= .501f) {
        if (y1 >= p.y - .025f && !solid({p.x, y1 + h - .02f, p.z})) {
          p.y = std::max(p.y, y1);
          n = {0, 1, 0};
          grounded = hit = true;
        }
        return;
      }
      float len = length(gap);
      if (len >= r) return;
      if (len > .0001f) {
        n = gap / len;
        p += n * (r - len);
      } else {
        float px = b.half.x - std::fabs(a.x) + r, pz = b.half.z - std::fabs(a.z) + r;
        if (y0 > p.y && p.y + h - y0 < std::min(px, pz)) {
          p.y = y0 - h;
          n = {0, -1, 0};
        } else if (px < pz) {
          n = {std::copysign(1.f, a.x), 0, 0};
          p += n * px;
        } else {
          n = {0, 0, std::copysign(1.f, a.z)};
          p += n * pz;
        }
      }
      hit = true;
    });
    if (lengthSq(p - before) < 1e-8f) break;
  }
  return hit;
}
bool World::resolveCapsule(Vec3 previous, Vec3& p, float r, float h, Vec3& n, bool& grounded) const {
  Vec3 delta = p - previous;
  int steps = clamp(int(std::ceil(length(delta) / std::max(.05f, r * .45f))), 1, 128);
  Vec3 step = delta / float(steps);
  p = previous;
  bool hit = false;
  n = {};
  for (int i = 0; i < steps; i++) {
    p += step;
    Vec3 axis;
    if (resolveCapsule(p, r, h, axis, grounded)) {
      n = axis;
      hit = true;
    }
  }
  return hit;
}
} // namespace sg
