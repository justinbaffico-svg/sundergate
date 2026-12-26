// Destructible ground: incremental chunk meshing, batched into slabs along the lane, plus grass and far scenery.
#pragma once
#include "render/frame.h"
#include "render/gl_util.h"
#include "render/mesher.h"
#include "render/renderer.h"

namespace sg {
class Terrain {
public:
  void init(Quality q);                       ///< (re)creates GL objects; keeps CPU meshes so a lost context recovers at once
  void destroy(bool contextLost);
  void reset();                               ///< new match
  void update(World& w, Vec3 eye, float budgetMs, Renderer::Stats& st);
  void drawGround(gfx::Program& p, const gfx::Frustum& f, Renderer::Stats& st);
  void drawGrass(gfx::Program& p, const gfx::Frustum& f, Vec3 eye, float range, Renderer::Stats& st);
  void drawScenery(gfx::Program& p, const gfx::Frustum& f, Vec3 eye, float time, const float epoch[4], int budget, Renderer::Stats& st);
  void drawDais(gfx::Program& p, Vec3 feet, Renderer::Stats& st);   ///< carved plinth for the hero showcase
  static const char *kVs, *kFs, *kDepthVs, *kDepthFs, *kGrassVs, *kGrassFs;
private:
  static constexpr int SLABS = CNX / 2, SLAB_CHUNKS = 2 * CNY * CNZ;
  struct Chunk { std::vector<TerrainVertex> v; std::vector<u16> i; std::vector<TuftInstance> t; bool dirty = true; u8 age = 0; };
  struct Slab { GLuint vao = 0, vbo = 0, ibo = 0, tvao = 0, tvbo = 0; int indices = 0, tufts = 0; bool stale = true; Vec3 lo, hi; };
  struct Mesh { GLuint vao = 0, vbo = 0, ibo = 0; int indices = 0; float radius = 1; std::vector<TerrainVertex> v; std::vector<u16> i; };
  void upload(int slab); void makeVao(GLuint& vao, GLuint& vbo, GLuint& ibo); void buildScenery(); void uploadMesh(Mesh& m);
  Chunk chunks_[NUM_CHUNKS]; Slab slabs_[SLABS]; Mesh far_[6]; GLuint tuftVbo_ = 0, tuftIbo_ = 0; int tuftIndices_ = 0; bool fresh_ = true, sceneryBuilt_ = false; int tuftsPerCell_ = 0;
  std::vector<TerrainVertex> packV_; std::vector<u16> packI_; std::vector<TuftInstance> packT_;
};
}  // namespace sg
