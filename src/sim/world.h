// The destructible world: a voxel density field (smooth terrain) plus stacked blocks (masonry, trees, bridges).
// DETERMINISM CONTRACT: World state is a pure function of (seed, ordered ops, ticks stepped). The server and every client
// run identical code and only exchange ops, so never read wall-clock, never use unseeded randomness, never let cosmetic
// code mutate it. WASM floats are deterministic; keep it that way (no threads, no fast-math).
#pragma once
#include <vector>
#include "sim/types.h"

namespace sg {
// Grid spans x [-88, 88], y [-16, 24], z [-28, 28].
constexpr float CELL = 0.8f;
constexpr int GNX = 220, GNY = 50, GNZ = 70;
constexpr Vec3 GRID_ORIGIN{-88.f, -16.f, -28.f};
constexpr int CHUNK = 10;                       // cells per chunk edge
constexpr int CNX = GNX / CHUNK, CNY = GNY / CHUNK, CNZ = GNZ / CHUNK;  // 22 x 5 x 7 = 770 chunks
constexpr int NUM_CHUNKS = CNX * CNY * CNZ;
inline int cellIndex(int x, int y, int z) { return x + GNX * (z + GNZ * y); }
inline int chunkIndex(int cx, int cy, int cz) { return cx + CNX * (cz + CNZ * cy); }

enum Material : u8 { MT_GRASS, MT_DIRT, MT_ROCK, MT_BASALT, MT_CRYSTAL, MT_VOIDGLASS, MT_SAND, MT_MASONRY, MT_WOOD, MT_METAL, MT_LEAVES, MT_COUNT };

enum OpKind : u8 { OP_CARVE, OP_FILL, OP_SCORCH, OP_HEAL };
/// Replicated terrain edit. FILL creates temporary ground (walls) that decays at `until`; HEAL restores the pristine layout.
struct TerrainOp { u8 kind = OP_CARVE, mat = MT_ROCK; Vec3 pos; float radius = 1, power = 1; Vec3 dir; u32 until = 0; };

enum BlockState : u8 { BS_INTACT, BS_BROKEN, BS_RETURNING };
struct Block {
  Vec3 pos; Quat rot; Vec3 half;     // home transform
  u8 mat = MT_MASONRY, state = BS_BROKEN, group = 0, shape = 0;  // shape: 0 box, 1 wedge, 2 column, 3 crystal, 4 foliage clump
  float hp = 0, maxHp = 1;
  u32 changedTick = 0;               // when state last changed; RETURNING animates over BLOCK_RETURN ticks
};
constexpr u32 BLOCK_RETURN = secs(1.4f);
constexpr int MAX_BLOCKS = 3000;

/// Cosmetic consequences for debris/VFX/audio. Produced by World, drained each tick by the client.
enum WorldEventType : u8 { WE_BLOCK_BROKEN, WE_BLOCK_RETURNING, WE_BLOCK_SET, WE_CARVED, WE_FILLED };
struct WorldEvent { u8 type = 0, mat = 0; u16 block = 0; Vec3 pos, impulse; float radius = 0; };

struct RayHit { bool hit = false; float t = 0; Vec3 pos, normal; int block = -1; u8 mat = 0; };

class World {
public:
  World(); ~World();
  void init(u32 seed);                        ///< build epoch 0, fully intact
  void apply(const TerrainOp& op);            ///< deterministic; also damages blocks in range
  void beginSundering(int nextEpoch, u32 tick);
  void step(u32 tick);                        ///< healing, decay, collapse, Sundering progress. Budget: < 0.7 ms average, < 3 ms worst

  // Queries (const, cheap; solid means density > 0 or an INTACT block)
  float density(Vec3 p) const;                ///< trilinear, roughly signed distance in metres, > 0 inside ground
  Vec3 normal(Vec3 p) const;                  ///< outward surface normal
  bool solid(Vec3 p) const;
  RayHit raycast(Vec3 from, Vec3 dir, float maxT) const;
  float groundY(float x, float z, float fromY) const;  ///< first surface at or below fromY, or -1000 if it is open rift
  bool resolveCapsule(Vec3& pos, float radius, float height, Vec3& outNormal, bool& grounded) const;  ///< pos = feet
  bool resolveCapsule(Vec3 previous, Vec3& pos, float radius, float height, Vec3& outNormal, bool& grounded) const;  ///< swept motion, including thin obstacles

  // Navigation over the live terrain. 1.6 m columns; refreshed incrementally as the world changes.
  float navHeight(float x, float z) const;    ///< walkable height or -1000
  bool onLane(float x, float z) const;  ///< connected to at least one Gate by the current walk/jump graph
  Vec3 flowDir(int team, Vec3 pos) const;     ///< unit XZ direction toward the enemy Gate around holes
  bool pathStep(Vec3 from, Vec3 to, Vec3& outDir) const;  ///< local steering toward an arbitrary point; false if unreachable

  // Render access
  const u8* densityGrid() const;              ///< GNX*GNY*GNZ, 128 = surface, > 128 solid
  const u8* materialGrid() const;
  const u8* heatGrid() const;                 ///< 0..255 scorch/molten glow, fades over time
  const std::vector<Block>& blocks() const;
  std::vector<u32>& dirtyChunks();            ///< chunk indices changed since last cleared by the reader
  std::vector<WorldEvent>& events();          ///< cleared by the reader (server clears each tick)
  int epoch() const;

  // Replication
  u32 hash() const;                           ///< cheap rolling hash for desync detection
  void serialize(std::vector<u8>& out) const; ///< full compressed state for joins and resyncs (aim < 60 KB)
  bool deserialize(const u8* data, size_t len);

private:
  struct Impl; Impl* d;
  World(const World&) = delete; World& operator=(const World&) = delete;
};
}  // namespace sg
