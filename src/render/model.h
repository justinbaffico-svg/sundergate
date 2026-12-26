// Skinned model data: GLB import (docs/CONTRACTS.md layout) and procedural stand-ins share one representation.
#pragma once
#include <string>
#include <vector>
#include "render/frame.h"
#include "render/gl_util.h"

namespace sg {
constexpr int MAX_JOINTS = 64, MAX_NODES = 96;
struct SkinVertex { Vec3 pos; u8 n[4]; u8 col[4]; u8 mat[4]; u8 joint[4]; u8 weight[4]; };   ///< col = sqrt(linear albedo), AO. mat = rough, metal, emissive, team tint
struct Trs { Vec3 t; Quat r; Vec3 s{1, 1, 1}; };
struct Aff { Vec3 x{1, 0, 0}, y{0, 1, 0}, z{0, 0, 1}, t; };   ///< columns
inline Vec3 xf(const Aff& a, Vec3 p) { return a.x * p.x + a.y * p.y + a.z * p.z + a.t; }
inline Vec3 xv(const Aff& a, Vec3 p) { return a.x * p.x + a.y * p.y + a.z * p.z; }
inline Aff operator*(const Aff& a, const Aff& b) { return {xv(a, b.x), xv(a, b.y), xv(a, b.z), xf(a, b.t)}; }
inline Aff toAff(const Trs& t) { return {rotate(t.r, {t.s.x, 0, 0}), rotate(t.r, {0, t.s.y, 0}), rotate(t.r, {0, 0, t.s.z}), t.t}; }

struct Clip { int frames = 0; float length = 0; std::vector<Trs> pose; };   ///< resampled at 30 Hz: frames * nodes
struct Model {
  std::vector<SkinVertex> v; std::vector<u32> idx;
  int nodes = 0, joints = 0; int parent[MAX_NODES]; Trs rest[MAX_NODES]; bool upper[MAX_NODES]; std::string names[MAX_NODES];   ///< parents precede children
  int jointNode[MAX_JOINTS]; Aff invBind[MAX_JOINTS];
  Clip clips[AN_COUNT]; bool procedural = false; int kit = -1;
  int spine = -1, chest = -1, head = -1, hips = -1, muzzle = -1; float height = 1.8f, radius = 2;
  struct Tail { int node = -1; Quat fold; } tails[12]; int tailCount = 0;   ///< roots of a tail fan and the turn that lowers each one out of the aim area
  GLuint vao = 0, vbo = 0, ibo = 0;
  bool ready() const { return !idx.empty(); }
  float length(int anim) const;                          ///< seconds
  void sample(int anim, float t, bool loop, Trs* out) const;   ///< falls back to a neighbouring clip
  void findBones();
  void upload(); void release(bool contextLost);
};
bool loadGlb(Model& m, const u8* data, size_t len);      ///< false leaves m untouched
void buildStandIn(Model& m, int modelId);
void standInPose(const Model& m, int anim, float t, Trs* out);
float standInLength(int anim);
int clipFallback(const Model& m, int anim);
}  // namespace sg
