// Bakes every procedural surface into two tiling texture arrays (one layer per Material) plus a shared noise texture.
#pragma once
#include "render/gl_util.h"
namespace sg {
struct MaterialLibrary {
  GLuint albedo = 0, detail = 0, noise = 0;   ///< albedo: rgb = sqrt(linear), a = height. detail: normal xy, roughness, mask
  void bake(int size);
  void destroy();
  void bind() const;
};
}  // namespace sg
