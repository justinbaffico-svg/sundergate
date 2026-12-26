// Instanced masonry, timber, crystal and foliage: World::blocks() that stand, plus rubble in flight.
#pragma once
#include "render/frame.h"
#include "render/gl_util.h"
#include "render/renderer.h"

namespace sg {
class Blocks {
public:
  void init(Quality q);
  void destroy(bool contextLost);
  void reset() { sig_ = 0; }
  void update(const World& w, const std::vector<BlockInstance>* debris);
  /// foliage: draw only shape 4 (needs the cut-out program) or only everything else.
  void draw(gfx::Program& p, bool foliage, Renderer::Stats* st);
  static const char *kVs, *kFs, *kDepthVs, *kDepthFs;
private:
  static constexpr int SHAPES = 5;
  struct Gpu { Vec3 pos; i16 rot[4]; Vec3 half; u8 mat, seed, heat, fade; };
  struct Shape { int first = 0, count = 0; };
  struct Batch { GLuint vbo = 0, vao[SHAPES] = {}; std::vector<Gpu> bucket[SHAPES]; int offset[SHAPES] = {}, count[SHAPES] = {}; };
  void buildShapes(); void push(Batch& b, Vec3 pos, Quat rot, Vec3 half, u8 mat, u8 shape, u8 heat, u8 fade, u8 seed); void upload(Batch& b, GLenum usage);
  Shape shapes_[SHAPES]; GLuint mesh_ = 0, index_ = 0; Batch still_, moving_; std::vector<Gpu> pack_; u32 sig_ = 0; Quality q_ = Q_HIGH;
};
}  // namespace sg
