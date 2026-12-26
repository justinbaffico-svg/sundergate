// Epoch looks: one flat struct of floats per epoch, blended by weight, so a Sundering cross-fades everything at once.
#pragma once
#include "render/frame.h"
#include "render/gl_util.h"

namespace sg {
struct Look {   // floats only: mixed member-wise
  Vec3 sunDir, sunCol; Vec3 ambUp, ambHz, ambDn; Vec3 fogCol; float fogDen; Vec3 fogSun; float fogFall; Vec3 fogLow; float lowDen;
  Vec3 zenith, mid, horizon; Vec3 cloudLit, cloudDark; float cover, aurora, tear, stars;
  Vec3 riftDeep, riftHot; float riftGlow, riftMist; Vec3 mist;
  Vec3 grass; float grassDead; Vec3 hot; float hotAmt;
  Vec3 lift, gain; float sat, contrast, exposure, bloom, shafts, cloudShadow, wind, envGain;
};
class Atmosphere {
public:
  void reset() { fresh_ = true; }
  void update(const FrameInput& f);
  const Look& look() const { return look_; } const float* weights() const { return w_; }
  float dread() const { return dread_; }   ///< 0..1 darkness and tremor while a Sundering builds
  void drawSky(gfx::Program& p) const;     ///< fullscreen at the far plane
  static const char *kSkyVs, *kSkyFs;
private:
  Look look_{}; float w_[4] = {1, 0, 0, 0}, dread_ = 0; bool fresh_ = true;
};
}  // namespace sg
