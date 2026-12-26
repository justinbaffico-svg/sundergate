// Cosmetic rigid-body rubble. Collides with the World SDF. Never affects gameplay.
#pragma once
#include "render/frame.h"
namespace sg {
class Debris {
public:
  Debris(); ~Debris();
  void reset();
  void setBudget(int maxBodies);              ///< 250 on phones, 2000 on desktop
  void onWorldEvent(const WorldEvent& e, const World& w);  ///< blocks become bodies, carves throw chunks of the carved material
  void impulse(Vec3 pos, float radius, float strength);    ///< explosions kick rubble that is already lying around
  void attract(Vec3 pos, float radius, float strength);    ///< singularities; call per frame
  void step(float dt, const World& w, u32 tick);
  const std::vector<BlockInstance>& instances() const;     ///< bodies plus BS_RETURNING blocks flying home. Intact blocks are drawn by the renderer from World::blocks()
private:
  struct Impl; Impl* d; Debris(const Debris&) = delete;
};
}  // namespace sg
