// STAND-IN (world lane replaces this): a static slab whose cells can be carved.
#include "sim/world.h"
#include <cstring>
namespace sg {
struct World::Impl { std::vector<u8> den, mat, heat; std::vector<Block> blocks; std::vector<u32> dirty; std::vector<WorldEvent> ev; int epoch = 0; };
World::World() : d(new Impl) {} World::~World() { delete d; }
void World::init(u32) {
  d->den.assign(size_t(GNX) * GNY * GNZ, 0); d->mat.assign(d->den.size(), MT_GRASS); d->heat.assign(d->den.size(), 0); d->dirty.clear();
  for (int y = 0; y < GNY; y++) for (int z = 0; z < GNZ; z++) for (int x = 0; x < GNX; x++) {
    Vec3 p = GRID_ORIGIN + Vec3{x * CELL, y * CELL, z * CELL}; float top = std::min(-p.y, p.y + 5), side = std::min(13 - std::fabs(p.z), 85 - std::fabs(p.x));
    d->den[size_t(cellIndex(x, y, z))] = u8(clamp(128 + std::min(top, side) * 60, 0.f, 255.f)); }
  for (int i = 0; i < NUM_CHUNKS; i++) d->dirty.push_back(u32(i));
}
void World::apply(const TerrainOp& o) {
  if (o.kind != OP_CARVE) return;
  for (int y = 0; y < GNY; y++) for (int z = 0; z < GNZ; z++) for (int x = 0; x < GNX; x++) {
    Vec3 p = GRID_ORIGIN + Vec3{x * CELL, y * CELL, z * CELL}; float k = distance(p, o.pos) - o.radius; u8& c = d->den[size_t(cellIndex(x, y, z))]; c = std::min(c, u8(clamp(128 + k * 60, 0.f, 255.f))); }
  d->ev.push_back({WE_CARVED, MT_ROCK, 0, o.pos, {0, 1, 0}, o.radius});
}
void World::beginSundering(int e, u32) { d->epoch = e; }
void World::step(u32) {}
float World::density(Vec3 p) const {
  Vec3 q = (p - GRID_ORIGIN) / CELL; int x = int(std::floor(q.x)), y = int(std::floor(q.y)), z = int(std::floor(q.z));
  if (x < 0 || y < 0 || z < 0 || x >= GNX - 1 || y >= GNY - 1 || z >= GNZ - 1) return -4;
  float fx = q.x - x, fy = q.y - y, fz = q.z - z; auto g = [&](int a, int b, int c) { return float(d->den[size_t(cellIndex(x + a, y + b, z + c))]) - 128.f; };
  float v = lerp(lerp(lerp(g(0,0,0), g(1,0,0), fx), lerp(g(0,0,1), g(1,0,1), fx), fz), lerp(lerp(g(0,1,0), g(1,1,0), fx), lerp(g(0,1,1), g(1,1,1), fx), fz), fy); return v / 60;
}
Vec3 World::normal(Vec3 p) const { float e = .4f; return normalize(Vec3{density(p - Vec3{e,0,0}) - density(p + Vec3{e,0,0}), density(p - Vec3{0,e,0}) - density(p + Vec3{0,e,0}), density(p - Vec3{0,0,e}) - density(p + Vec3{0,0,e})}); }
bool World::solid(Vec3 p) const { return density(p) > 0; }
RayHit World::raycast(Vec3 o, Vec3 dir, float maxT) const { RayHit h; for (float t = 0; t < maxT; t += .3f) if (density(o + dir * t) > 0) { h.hit = true; h.t = t; h.pos = o + dir * t; h.normal = normal(h.pos); return h; } return h; }
float World::groundY(float x, float z, float fy) const { for (float y = fy; y > -16; y -= .1f) if (density({x, y, z}) > 0) return y; return -1000; }
bool World::resolveCapsule(Vec3& pos, float, float, Vec3& n, bool& g) const { float y = groundY(pos.x, pos.z, pos.y + .8f); g = false; if (pos.y <= y + .05f) { pos.y = y; n = {0, 1, 0}; g = true; return true; } return false; }
float World::navHeight(float x, float z) const { return groundY(x, z, 4); }
Vec3 World::flowDir(int t, Vec3) const { return {teamDir(u8(t)), 0, 0}; }
bool World::pathStep(Vec3 a, Vec3 b, Vec3& o) const { Vec3 v = b - a; v.y = 0; o = normalize(v, {1, 0, 0}); return true; }
const u8* World::densityGrid() const { return d->den.data(); } const u8* World::materialGrid() const { return d->mat.data(); } const u8* World::heatGrid() const { return d->heat.data(); }
const std::vector<Block>& World::blocks() const { return d->blocks; } std::vector<u32>& World::dirtyChunks() { return d->dirty; } std::vector<WorldEvent>& World::events() { return d->ev; }
int World::epoch() const { return d->epoch; } u32 World::hash() const { return 0; }
void World::serialize(std::vector<u8>&) const {} bool World::deserialize(const u8*, size_t) { return false; }
}  // namespace sg
