// Render targets and the screen-space chain: AO, bloom, sun shafts, grade, antialiasing.
#pragma once
#include "render/atmosphere.h"
#include "render/gl_util.h"
#include "render/renderer.h"

namespace sg {
class Post {
public:
  bool init(Quality q); void destroy(bool contextLost);
  void resize(int outW, int outH, float scale, bool smooth);     ///< reallocates targets when the internal size changes. smooth = MSAA whatever the tier (hero showcase)
  int width() const { return w_; } int height() const { return h_; }
  GLuint sceneFbo() const { return ms_ ? msFbo_ : fbo_; } GLuint resolvedFbo() const { return fbo_; }
  GLuint depthCopy() const { return depthCopy_; } GLuint colorCopy() const { return copy_; } GLuint haze() const { return haze_; } bool hdr() const { return hdr_; }
  void resolveOpaque();                              ///< MSAA resolve, depth copy
  void ambientOcclusion(const Mat4& proj);           ///< HIGH+: multiplies AO into the resolved colour
  void copyColor();                                  ///< for refraction, MEDIUM+
  void copyHaze();                                   ///< quarter-size picture with the effects in it; against colorCopy() it tells how much they hide. MEDIUM+
  struct Params { const Look* look; Vec3 sunScreen; float sunVisible = 0; float flash = 0, hurt = 0, grey = 0, dread = 0, time = 0; };
  void finish(const Params& p, int outW, int outH);  ///< leaves the default framebuffer bound
private:
  void quad(GLuint fbo, int w, int h);
  static constexpr int LEVELS = 6; Quality q_ = Q_HIGH; bool hdr_ = true; int ms_ = 0, maxMs_ = 0, w_ = 0, h_ = 0, levels_ = 0; GLenum fmt_ = GL_RGBA16F;
  GLuint color_ = 0, depth_ = 0, fbo_ = 0, depthCopy_ = 0, depthFbo_ = 0, copy_ = 0, copyFbo_ = 0, msColor_ = 0, msDepth_ = 0, msFbo_ = 0, ldr_ = 0, ldrFbo_ = 0, ao_[2] = {}, aoFbo_[2] = {}, shaft_[2] = {}, shaftFbo_[2] = {}, haze_ = 0, hazeFbo_ = 0, aa_ = 0, aaFbo_ = 0;
  GLuint bloom_[LEVELS] = {}, bloomFbo_[LEVELS] = {}; int bw_[LEVELS] = {}, bh_[LEVELS] = {};
  gfx::Program down_, up_, comp_, fxaa_, ssao_, blur_, aoMul_, shaftP_, copyP_, scaleP_;
};
}  // namespace sg
