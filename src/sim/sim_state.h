#pragma once
#include "sim/types.h"
namespace sg {
// Server-only history. Kept out of snapshots and reset even when reusing a Sim.
struct HitSet {
  u64 bits[5] = {};
  bool contains(EntityId e) const { return e < 320 && (bits[e / 64] & (u64(1) << (e % 64))); }
  void add(EntityId e) {
    if (e < 320) bits[e / 64] |= u64(1) << (e % 64);
  }
};
struct HeroHistory {
  u32 hurtBy[MAX_HEROES] = {}, hurt = 0, lastBasic = 0, offerAt = 0, recharge = 0, quarryAt = 0;
  u8 tempest = 0, burnSlot = 0, lastHitSlot = 0;
  u32 controlReady = 0;
  bool saved = false;
  Vec3 safe;
  EntityId dragged = ID_NONE;
  HitSet struck;
};
struct TowerHistory {
  EntityId diver = ID_NONE, focus = ID_NONE;
  u32 anger = 0, launch = 0;
  int ramp = 0;
};
struct Crater {
  Vec3 pos;
  float radius = 0;
  u32 until = 0;
};
struct Runtime {
  HeroHistory heroes[MAX_HEROES];
  TowerHistory towers[MAX_STRUCTURES];
  Crater craters[128];
  u32 craterIndex = 0;
  HitSet projectileHits[MAX_PROJECTILES], zoneHits[MAX_ZONES];
  EntityId attached[MAX_ZONES] = {};
  u16 serial = 0;
  u32 wave = 0, nextWave = 1;
};
} // namespace sg
