#pragma once
#include "sim/world.h"
#include <array>
#include <bit>
#include <cstring>

namespace sg::land {
constexpr int N = GNX * GNY * GNZ, Plane = GNX * GNZ;
constexpr int NX = GNX / 2, NZ = GNZ / 2, Nodes = NX * NZ;
constexpr int BX = 44, BZ = 14; // 4 m broadphase bins
constexpr float Scale = 52, Rift = -1000;
constexpr u32 Forever = 0xffffffffu;
constexpr u32 Delay[] = {secs(12), secs(25), secs(18), secs(10)};
constexpr u32 Blast = secs(3), Rebuild = secs(5), End = secs(10);
inline int bx(float x) {
  return clamp(int((x + 88) * .25f), 0, BX - 1);
}
inline int bz(float z) {
  return clamp(int((z + 28) * .25f), 0, BZ - 1);
}
inline int node(float x, float z) {
  return clamp(int(std::round(x / 1.6f)) + 55, 0, NX - 1) + NX * clamp(int(std::round(z / 1.6f)) + 17, 0, NZ - 1);
}
inline Vec3 at(int i) {
  return {float(i % NX - 55) * 1.6f, 0, float(i / NX - 17) * 1.6f};
}
inline u8 encode(float v) {
  return u8(clamp(128.5f + v * Scale, 0.f, 255.f));
}
inline float sample(const u8* g, Vec3 p) {
  Vec3 q = (p - GRID_ORIGIN) / CELL;
  if (q.x < 0 || q.y < 0 || q.z < 0 || q.x >= GNX - 1 || q.y >= GNY - 1 || q.z >= GNZ - 1) return -128 / Scale;
  int x = int(q.x), y = int(q.y), z = int(q.z);
  g += cellIndex(x, y, z);
  auto row = [&](int i) { return lerp(g[i], g[i + 1], q.x - x); };
  return (lerp(lerp(row(0), row(GNX), q.z - z), lerp(row(Plane), row(Plane + GNX), q.z - z), q.y - y) - 128) / Scale;
}
struct Layout {
  std::array<u8, N> den, mat;
  u32 fingerprint = 0;
  std::vector<Block> blocks;
  // Load paths are authored with each stack. -1 means bedrock, -2 free-floating.
  std::vector<int> parent;
  std::array<std::vector<u16>, BX * BZ> bins;
  void build(int epoch, u32 seed);
};
struct Edit {
  u32 start = 0, until = 0, hot = 0;
  u8 from = 0, fill = 0, mat = 0, fast = 0;
  bool operator==(const Edit&) const = default;
};
inline u32 cellHash(int i, const Edit& e, u8 den, u8 mat, u8 heat) {
  return hash32(i ^ (e.start * 733u) ^ (e.until * 1039u) ^ (e.hot * 3593u) ^ (e.from * 65537u) ^ (e.fill * 7951u) ^
                (e.mat * 100003u) ^ (e.fast * 7919u) ^ (den * 256u + mat + heat * 65536u));
}
inline u32 replayTime(int i, u32 tick, u32 last, const Edit& e) {
  u32 stripe = tick - ((tick - (i / 32)) & 7);
  return std::max({last, stripe <= tick ? stripe : 0u, e.until <= tick ? e.until : 0u});
}
constexpr int BrushScale = 64;

struct Brush {
  u32 tick, until;
  i16 x, y, z;
  u16 radius;
  u8 kind, mat;
};
constexpr int MaxOps = 16384;
} // namespace sg::land
namespace sg {
struct World::Impl {
  std::array<land::Layout, 4> layouts;
  int ep = 0, next = -1;
  u32 seed = 0, tick = 0, begin = 0, checksum = 0;
  std::array<u8, land::N> den, mat, heat;
  std::array<land::Edit, land::N> edit;
  std::array<u32, (land::N + 31) / 32> active{};
  std::array<u32, (land::N + 31) / 32> expiry{};
  std::vector<Block> blocks;
  std::vector<u32> dirty;
  std::array<bool, NUM_CHUNKS> marked{};
  std::vector<WorldEvent> ev;
  std::vector<land::Brush> journal;
  bool overflow = false;
  std::array<float, land::Nodes> height;
  std::array<std::array<i16, land::Nodes>, 2> flow;
  std::array<bool, land::Nodes> stale{};
  bool reroute = false;

  const land::Layout& home() const { return layouts[ep]; }
  template <class F> void nearby(Vec3 p, float r, F visit) const {
    int x0 = land::bx(p.x - r), z0 = land::bz(p.z - r);
    for (int z = z0; z <= land::bz(p.z + r); z++)
      for (int x = x0; x <= land::bx(p.x + r); x++)
        for (int i : home().bins[x + land::BX * z]) {
          const Block& b = blocks[i];
          if (b.state != BS_INTACT) continue;
          float w = std::max(b.half.x, b.half.z);
          if (x == std::max(x0, land::bx(b.pos.x - w)) && z == std::max(z0, land::bz(b.pos.z - w))) visit(i, b);
        }
  }
  void mark(int x, int y, int z);
  void invalidate(Vec3 p, float r);
  void refresh(bool all = false);
  void flood();
  void change(int i, u8 state, Vec3 impulse = {});
  void set(int i, u8 value, u8 material, u8 glow);
  void advance(int i, u32 now);
  bool paint(land::Brush b, u32* replay);
  void transition(u32 oldTime, u32 time);
  void load(int epoch);
};
} // namespace sg
