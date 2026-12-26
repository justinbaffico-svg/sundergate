// Heroes, minions, towers, Gates, the Titan: animation state, GPU skinning and status looks.
#pragma once
#include "render/model.h"
#include "render/renderer.h"

namespace sg {
class Actors {
public:
  void init(Quality q); void destroy(bool contextLost); void reset();
  bool load(int id, const u8* glb, size_t len);
  void update(const FrameInput& f, const gfx::Frustum& view, float reach);   ///< poses everything within view or `reach` of the camera, uploads bones
  enum Pass { SOLID, SHADOW, GHOST };                 ///< GHOST = stealthed, drawn after the opaque resolve
  void draw(gfx::Program& p, Pass pass, Renderer::Stats* st);
  bool hasGhosts() const { return ghosts_ > 0; }
  int glowCount() const { return glows_; } const PointLight& glow(int i) const { return glow_[i]; }   ///< lights from towers, Gates and relics
  static const char *kVs, *kFs, *kGhostFs, *kDepthVs, *kDepthFs;
private:
  static constexpr int ROW = 256, ROWS = 112, STATES = 128, PARAM = MAX_JOINTS * 3;
  struct State { u32 id = 0; bool used = false; u8 model = 0, anim = 255; float seen = 0, phase = 0, loco = 0, air = 0, hipYaw = 0, lean = 0, pitch = 0, back = 0; int act[2] = {-1, -1}; float actT[2] = {}, actW[2] = {}; float lastTime = 0, stealth = 0; };
  State& state(u32 id, u8 model, float now); void pose(const ActorView& a, const Model& m, State& s, float dt, float* row);
  struct Item { int actor; float key; bool ghost; }; struct Range { int first = 0, solid = 0, ghost = 0; };
  Model models_[MDL_COUNT]; State states_[STATES]; GLuint tex_ = 0; std::vector<float> data_; Range range_[MDL_COUNT]; int rows_ = 0, ghosts_ = 0, glows_ = 0; PointLight glow_[8]; float now_ = 0;
};
}  // namespace sg
