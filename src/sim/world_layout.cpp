#include "sim/world_internal.h"

namespace sg::land {
namespace {
float ridge(float x, float z, int seed) {
  int i = int(std::floor(x)), j = int(std::floor(z));
  auto h = [&](int a, int b) { return float(hash32(seed + u32(a) * 733u + u32(b) * 1301u) & 65535) / 32768 - 1; };
  float u = smoothstep(0, 1, x - i), v = smoothstep(0, 1, z - j);
  return lerp(lerp(h(i, j), h(i + 1, j), u), lerp(h(i, j + 1), h(i + 1, j + 1), u), v);
}
float oval(float x, float z, float a, float b) {
  return (1 - std::sqrt(x * x / (a * a) + z * z / (b * b))) * std::min(a, b);
}
// The same promontories survive at different depths as the lane tears apart.
struct Spur {
  float x, z, width, depth, skew;
};
constexpr Spur spurs[] = {{12, 15, 6.6f, 4.8f, .49f},
                          {26, -17, 5.6f, 5, -.23f},
                          {40, 16, 8.4f, 4.1f, -.45f},
                          {60, -15, 7.8f, 4.3f, .48f},
                          {73, 16, 5.4f, 5.5f, -.35f}};
void sculpt(Layout& l, int ep, u32 seed) {
  for (int k = 0; k < GNZ; k++)
    for (int i = 0; i < GNX; i++) {
      float x = std::abs(i - 110) * CELL, z = (k - 35) * CELL, a = std::fabs(z);
      float n = ridge(x * .16f, z * .16f, seed), f = ridge(x * .52f, z * .52f, seed + 9);
      float pad = 100;
      for (float c : {14, 26, 38, 48, 72, 80}) pad = std::min(pad, std::fabs(x - c));
      float free = smoothstep(3, 7, std::max(pad, a));
      float rim = 12.7f + 1.5f * n + .52f * f, edge = rim - a, ledge = -100, neck = -100;
      for (auto s : spurs) {
        float dx = x - s.x, dz = z - s.z;
        ledge = std::max(ledge, oval(dx + s.skew * dz, dz, s.width, s.depth));
        float along = std::copysign(1.f, s.z) * z;
        neck = std::max(neck, std::min({2.5f - std::fabs(dx), along - 1, std::fabs(s.z) - along}));
      }
      float top = (.52f * n + .13f * f + .38f * smoothstep(5, 13, a)) * free;
      float depth = 4 + 2.4f * n + 1.25f * f + 2.2f * std::fabs(ridge(x * .24f, z * .21f, seed + 2));
      float platform = oval(x - 76, z, 11, 12);
      u8 turf = MT_GRASS, stone = MT_ROCK;
      if (ep == 0) {
        edge = std::max(edge, ledge + 1.3f + 1.6f * n + .6f * f);
        // Worn central track, split pavers at the gatehouses and tower aprons.
        if (a < 1.45f + .7f * n + .5f * f) turf = MT_DIRT;
        if ((pad < 2.65f && a < 2.9f) || (x > 67 && a < 4.1f + n)) turf = MT_MASONRY;
        depth += 2.4f * smoothstep(1, 10, edge);
      } else if (ep == 1) {
        float island = oval(x, z, 5, 9);
        for (float c : {14, 26, 38, 48, 60}) {
          float taper = c == 26 || c == 48 ? 11.f : 8.8f;
          island = std::max(island, oval(x - c + n * .48f, z + .85f * n, 5.4f, taper));
        }
        edge = std::max({island + .68f * n, ledge + .55f * f, 3.35f - a, neck});
        bool bridge = island < .6f && ledge < .5f && platform < .5f;
        if (bridge) {
          depth = 1.65f;
          top = 0;
        } else
          top *= smoothstep(-.2f, 2, std::max(island, ledge));
        turf = bridge || a < 1.2f + n * .25f ? MT_MASONRY : MT_SAND;
        if (!bridge && a > 4 && std::fabs(n + .25f * f) < .047f) turf = MT_CRYSTAL;
      } else if (ep == 2) {
        float pit = oval(x, z, 7, 5.4f);
        edge = std::min(std::max(9.8f - a + 1.4f * n, oval(x, z, 17, 14)), -pit + .4f * f);
        top += .48f * free * smoothstep(-4, 0, pit);
        depth += 2.3f;
        stone = turf = MT_BASALT;
        if ((std::fabs(n + .2f * f) < .064f && a > 5) || std::fabs(pit + 1.f + .25f * f) < .43f) turf = MT_CRYSTAL;
        if (std::fabs(pit + 3.f) < .6f || (x > 9 && a < 1.3f + .45f * n)) turf = MT_ROCK;
      } else {
        float facet = std::fabs(std::fmod(x + 6, 12.f) - 6);
        edge = 6.4f + .6f * facet - a;
        edge = std::max(edge, 11 - a - .45f * x);
        top = .16f * free * n;
        depth = 2 + .43f * facet + 1.8f * n;
        turf = MT_VOIDGLASS;
        stone = MT_CRYSTAL;
        if (std::fabs(a - 3.1f) < .36f || (facet < .45f && a > 3)) turf = MT_METAL;
        if (a < 1.15f && facet + a < 1.55f) turf = MT_CRYSTAL;
      }
      edge = std::max(std::min(edge, 82 - x), platform);
      top *= 1 - smoothstep(63, 70, x);
      depth = clamp(depth, 1.6f, 12.f);
      // Tapered, eroded rock roots. Preserve true empty space at the map boundary.
      for (int j = 0; j < GNY; j++) {
        float y = (j - 20) * CELL, d = top - y;
        float side = edge - std::max(0.f, d - .65f) * (.33f + .12f * f);
        float v = std::min({side, d, depth - d});
        int idx = cellIndex(i, j, k);
        l.den[idx] = encode(v);
        l.mat[idx] = d < .65f && edge > .22f ? turf : (ep == 0 && d < 1.9f ? MT_DIRT : stone);
      }
    }
}
} // namespace
void Layout::build(int ep, u32 seed) {
  sculpt(*this, ep, seed);
  blocks.clear();
  parent.clear();
  for (auto& b : bins) b.clear();
  u8 masonry = ep == 2 ? MT_BASALT : ep == 3 ? MT_VOIDGLASS : MT_MASONRY;
  int group = 0;
  for (int mirror : {-1, 1}) {
    Rng rng(seed + ep * 197u);
    auto floor = [&](float x, float z) {
      for (int j = 23; j >= 16; j--) {
        float y = (j - 20) * CELL;
        float v = sample(den.data(), {x, y, z});
        if (v >= 0) {
          float surface = y + v * CELL / (v - sample(den.data(), {x, y + CELL, z}) + .0001f);
          return sample(den.data(), {x, surface - .35f, z}) > 0 ? surface : Rift;
        }
      }
      return Rift;
    };
    auto piece = [&](Vec3 pos, Vec3 half, u8 mat, int shape, int support) {
      Block b;
      pos.x *= mirror;
      b.pos = pos;
      b.half = half;
      b.mat = mat;
      b.shape = u8(shape);
      b.group = u8(group);
      b.hp = b.maxHp = mat == MT_LEAVES ? .22f : mat == MT_WOOD ? .55f : mat == MT_CRYSTAL ? .72f : 1;
      b.state = BS_INTACT;
      int id = int(blocks.size());
      blocks.push_back(b);
      parent.push_back(support);
      float w = std::max(half.x, half.z);
      for (int k = bz(pos.z - w); k <= bz(pos.z + w); k++)
        for (int i = bx(pos.x - w); i <= bx(pos.x + w); i++) bins[i + k * BX].push_back(u16(id));
      return id;
    };
    // Twin stepped archivolts, buttresses and a suspended central keystone.
    auto arch = [&](float x, float z, float span, int courses) {
      group++;
      float base = std::max(floor(x, z - span), floor(x, z + span));
      if (std::min(floor(x, z - span), floor(x, z + span)) < -3) return;
      int crown = -1;
      for (int s : {-1, 1}) {
        float p = z + span * s, foot = floor(x, p) - .16f;
        int last = piece({x, (foot + base + .38f) / 2, p}, {.88f, (base + .38f - foot) / 2, .84f}, masonry, 0, -1);
        for (int j = 0; j < courses; j++) {
          float r = (j == 0 || j == courses - 1) ? .73f : .55f;
          last = piece({x, base + .72f + j * .68f, p}, {r, .337f, r}, j == courses - 2 ? MT_METAL : masonry, 2, last);
        }
        float y = base + .38f + courses * .68f;
        float step = (span - .44f) / 5;
        for (int j = 0; j < 6; j++) {
          float rise = 1.65f * (1 - (5 - j) * (5 - j) / 25.f);
          last =
              piece({x, y + rise + .42f, p - s * j * step}, {.61f, .46f, step * .54f}, masonry, j == 0 ? 0 : 1, last);
          if (j % 2 == 0) piece({x, y + rise + 1.09f, p - s * j * step}, {.72f, .22f, step * .54f}, masonry, 0, last);
        }
        crown = last;
      }
      int key = piece({x, base + courses * .68f + 2.46f, z}, {.77f, .75f, .44f}, MT_METAL, 0, crown);
      piece({x, base + courses * .68f + 3.68f, z}, {.38f, .75f, .37f}, MT_CRYSTAL, 3, key);
    };
    auto wall = [&](float x, float z, int len, int high, bool across = false) {
      group++;
      for (int j = 0; j < len; j++) {
        float a = x + (across ? 0 : j * 1.08f), b = z + (across ? j * 1.08f : 0);
        float y = floor(a, b);
        if (y < -2) continue;
        int h = clamp(high - rng.below(3) - (j > len / 2 ? 1 : 0), 1, high), last = -1;
        for (int t = 0; t < h; t++) {
          float w = t == h - 1 ? .46f : .4f;
          last = piece({a, y + .16f + t * .53f, b}, across ? Vec3{w, .263f, .536f} : Vec3{.536f, .263f, w}, masonry,
                       t == h - 1 && rng.below(4) == 1 ? 1 : 0, last);
        }
      }
    };
    auto grove = [&](float x, float z) {
      group++;
      float y = floor(x, z);
      if (y < -2) return;
      int trunk = -1, n = 4 + rng.below(4);
      for (int j = 0; j < n; j++)
        trunk =
            piece({x + .07f * j, y + .36f + j * .77f, z}, {.39f - j * .027f, .4f, .38f - j * .026f}, MT_WOOD, 2, trunk);
      for (int s : {-1, 1}) {
        int limb = piece({x + .3f + .49f * s, y + n * .77f - .2f, z + .24f * s}, {.65f, .24f, .27f}, MT_WOOD, 0, trunk);
        if (ep == 0)
          for (int j = 0; j < 5; j++) {
            float r = rng.range(.72f, 1.22f);
            piece({x + .3f + s * (1.45f - .3f * j), y + n * .77f + .28f + j * .44f, z + rng.range(-.85f, .85f)},
                  {r, .82f * r, r}, MT_LEAVES, 4, limb);
          }
      }
    };
    auto cluster = [&](float x, float z, int count, float height, bool hover = false) {
      group++;
      for (int j = 0; j < count; j++) {
        float a = x + rng.range(-1.8f, 1.8f), b = z + rng.range(-1.6f, 1.6f);
        float y = hover ? rng.range(-8, 3) : floor(a, b);
        if (y < -20) continue;
        float h = height * rng.range(.35f, 1.1f), r = rng.range(.35f, .72f);
        int last = hover ? -2 : -1;
        for (int k = 0; k < 3; k++) {
          float w = r * (1 - .1f * k);
          last = piece({a, y + (k + .5f) * h / 3 - .15f, b}, {w, h / 6, w}, k == 2 ? MT_CRYSTAL : masonry,
                       k == 2 ? 3 : 2, last);
        }
      }
    };
    arch(76, 0, 7, 10);
    if (ep <= 1) arch(68, 0, 6, 8);
    arch(51.5f, 0, 5.9f, 7);
    if (ep != 3) arch(22.5f, 0, 5.9f, 6);
    for (int s : {-1, 1}) {
      wall(69, 9 * s, 7, 4);
      wall(79, 8.6f * s, 5, 5);
      wall(15, 5.35f * s, 5, 4);
      wall(36, 5.6f * s, 5, 4);
      wall(54, 4.7f * s, 5, 5);
      wall(30, s < 0 ? -5.8f : 3.6f, 3, 4, true);
      wall(62, s < 0 ? -5.2f : 3.2f, 3, 4, true);
      if (ep == 0) {
        for (float x : {5, 19, 34, 51, 63, 76}) {
          float gx = x + rng.range(-1, 1);
          grove(gx, s * rng.range(9.3f, 11.2f));
        }
        wall(3, 8 * s, 10, 4);
        wall(22, 9 * s, 9, 5);
        wall(41, 9 * s, 6, 3);
        wall(55, 9 * s, 8, 4);
      } else if (ep == 2 || ep == 3) {
        for (float x : {13, 23, 35, 46, 53, 62, 72, 81}) cluster(x, s * (ep == 2 ? 8.4f : 7.f), 7, rng.range(3, 9));
        if (ep == 3) {
          for (float x : {4, 18, 30, 42, 58, 67, 79}) {
            float gz = s * rng.range(15, 21);
            cluster(x, gz, 6, rng.range(5, 11), true);
          }
        } else {
          // Molten curtains descend from the outer basalt shelf.
          for (float x : {10, 32, 58, 75})
            for (int j = 0; j < 4; j++) {
              float a = x + j * .68f, z = 8;
              while (z < 14 && floor(a, s * z) > -2) z += .4f;
              z -= .6f;
              float y = floor(a, s * z);
              if (y < -2) continue;
              int end = piece({a, y - .16f, s * z}, {.43f, .36f, .52f}, MT_CRYSTAL, 0, -1);
              int layers = 3 + rng.below(5);
              for (int k = 0; k < layers; k++)
                end =
                    piece({a, y - 1.f - 1.53f * k, s * (z + .56f + k * .09f)}, {.35f, .77f, .29f}, MT_CRYSTAL, 2, end);
            }
        }
      }
    }
    if (ep == 0 || ep == 1) {
      for (auto p : spurs) {
        if (p.x != 40 && p.x != 73)
          arch(p.x, p.z, 2.8f, 4);
        else
          wall(p.x - 3, p.z - 1, 4, 6, true);
        grove(p.x + 3, p.z);
        wall(p.x - 3, p.z + std::copysign(3.f, p.z), 6, 4);
        if (ep == 1) {
          // Coping stones on both sides of each bridge. The deck itself is carveable SDF.
          for (int s : {-1, 1})
            for (int j = 0; j < 8; j++) {
              float z = std::copysign(5.8f + j * 1.04f, p.z), x = p.x + s * 1.92f;
              float y = floor(x, z);
              if (y < -2) continue;
              int id = piece({x, y + .06f, z}, {.4f, .22f, .515f}, masonry, 0, -1);
              if (j % 3 == 0) piece({x, y + .64f, z}, {.37f, .37f, .39f}, MT_METAL, 2, id);
            }
          cluster(p.x - 2, p.z, 5, 3);
        }
      }
    }
    if (ep == 2) {
      arch(3, 9, 3, 6);
      arch(3, -9, 3, 6);
    } else {
      arch(ep == 1 ? 2 : 7, 0, ep == 1 ? 4.6f : 5.2f, 5);
    }
    if (ep == 1) {
      for (float x : {7, 20, 32, 43, 54, 65})
        for (int s : {-1, 1}) wall(x - 1.5f, 2.87f * s, 4, 3);
    }
    if (ep != 2) {
      wall(3, -3.1f, 3, 4);
      wall(10, 3.6f, 2, 4);
    }
  }

  // Fingerprint the actual immutable blueprint, not just its generator inputs.
  fingerprint = hash32(seed) ^ hash32(u32(ep) + 1);
  for (int i = 0; i < N; i++) fingerprint = (fingerprint ^ (den[i] | (u32(mat[i]) << 8))) * 16777619u;
  for (auto& b : blocks) {
    for (float v : {b.pos.x, b.pos.y, b.pos.z, b.half.x, b.half.y, b.half.z})
      fingerprint = (fingerprint ^ std::bit_cast<u32>(v)) * 16777619u;
    fingerprint = (fingerprint ^ (b.mat | (u32(b.shape) << 8))) * 16777619u;
  }
}
} // namespace sg::land
