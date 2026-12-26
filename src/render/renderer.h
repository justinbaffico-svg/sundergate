// WebGL2 (GLES 3.0) HDR renderer.
#pragma once
#include "render/frame.h"

namespace sg {
class Vfx;
enum Quality : u8 { Q_LOW, Q_MEDIUM, Q_HIGH, Q_ULTRA };  // LOW: old phones at 30+ fps. ULTRA: desktop GPUs

/// Passed to Vfx draw hooks. While a hook runs the HDR scene target is bound with depth test on.
struct RenderContext {
  const FrameInput* frame; u32 sceneDepthTex = 0;  ///< linear-izable depth copy for soft particles (0 if unavailable)
  u32 sceneColorTex = 0;                           ///< opaque colour copy for refraction (0 on LOW)
  int width = 0, height = 0; Quality quality = Q_HIGH;
  Vec3 sunDir, sunColor, ambient; float exposure = 1;
};

class Renderer {
public:
  bool init(int w, int h, Quality q);         ///< GL context is already current
  void resize(int w, int h);
  void setQuality(Quality q);
  bool loadModel(int modelId, const u8* glb, size_t len);  ///< missing models draw as a decent procedural stand-in
  void render(const FrameInput& f, Vfx& vfx);
  void resetWorld();                          ///< new match: drop every terrain chunk mesh
  struct Stats { int drawCalls = 0, triangles = 0, chunksMeshed = 0; float meshMs = 0, cpuMs = 0, gpuMs = 0, scale = 1; } stats;  ///< gpuMs is 0 without timer queries; scale = internal / output resolution
  struct Impl;
private:
  Impl* d = nullptr;
};
}  // namespace sg
