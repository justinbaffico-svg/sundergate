// Heroes, minions, towers, Gates, the Titan: animation state, GPU skinning and status looks.
#pragma once
#include "render/model.h"
#include "render/renderer.h"

namespace sg {
class Actors {
public:
  void init(Quality q); void destroy(bool contextLost); void reset();
  bool load(int id, const u8* glb, size_t len);
  /// Poses everything within view or `reach` of the camera, uploads bones. `seen` = 0..1 line of sight per hero.
  void update(const FrameInput& f, const gfx::Frustum& view, float reach, const float* seen);
  enum Pass { SOLID, SHADOW, GHOST, HULL, XRAY };     ///< GHOST = stealthed, drawn after the opaque resolve. HULL = hero outlines, XRAY = heroes behind rubble, both drawn over the effects
  bool muzzle(u32 id, Vec3& at) const;                ///< world position of the `muzzle` bone in the last pose
  void draw(gfx::Program& p, Pass pass, Renderer::Stats* st);
  bool hasGhosts() const { return ghosts_ > 0; }
  int glowCount() const { return glows_; } const PointLight& glow(int i) const { return glow_[i]; }   ///< lights from towers, Gates and relics
  static const char *kVs, *kFs, *kGhostFs, *kDepthVs, *kDepthFs, *kHullVs, *kHullFs;
private:
  static constexpr int ROW = 256, ROWS = 112, STATES = 128, PARAM = MAX_JOINTS * 3;
  struct State { u32 id = 0; bool used = false; u8 model = 0, anim = 255; float seen = 0, phase = 0, loco = 0, air = 0, hipYaw = 0, lean = 0, pitch = 0, back = 0; int act[2] = {-1, -1}; float actT[2] = {}, actW[2] = {}; float lastTime = 0, fade = -1, tuck = 0; Vec3 muzzle; bool hasMuzzle = false; };
  State& state(u32 id, u8 model, float now); void pose(const ActorView& a, const Model& m, State& s, float dt, float* row);
  struct Item { int actor; float key; bool ghost; }; struct Range { int first = 0, solid = 0, ghost = 0; bool hull = false, xray = false; };
  Model models_[MDL_COUNT]; State states_[STATES]; GLuint tex_ = 0; std::vector<float> data_; Range range_[MDL_COUNT]; int rows_ = 0, ghosts_ = 0, glows_ = 0; PointLight glow_[8]; float now_ = 0; float outline_ = 48;
};
}  // namespace sg
