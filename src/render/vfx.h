// Particles, projectiles, beams, decals, shockwaves, dynamic lights, camera shake, in-world bars and damage numbers.
#pragma once
#include "render/frame.h"

namespace sg {
struct RenderContext; enum Quality : u8;
class Vfx {
public:
  bool init(Quality q);
  void setQuality(Quality q);
  void reset();
  void onEvent(const GameEvent& e, const MatchState& s, int localHero);
  void onWorldEvent(const WorldEvent& e);
  void update(const FrameInput& f, float dt);  ///< simulate; also spawns continuous effects from projectiles/zones/statuses/epoch ambience
  void drawOpaque(const RenderContext& c);     ///< projectile meshes, solid effect geometry
  void drawTransparent(const RenderContext& c);///< particles, beams, rings, domes, telegraphs, refraction
  void drawOverlay(const RenderContext& c);    ///< after tone mapping, LDR: health bars, nameplates, damage numbers
  const std::vector<PointLight>& lights() const;
  Vec3 shakeOffset() const; float shakeRoll() const;   ///< applied to the camera by the client
  const float* seen() const;                   ///< 0..1 line of sight from the lens to each hero
  void setMuzzle(EntityId id, Vec3 world);     ///< the renderer reports where the `muzzle` bone ended up after animation
  float flash() const;                         ///< 0..1 full-screen exposure kick (nukes, Sunderings)
private:
  struct Impl; Impl* d = nullptr;
};
}  // namespace sg
