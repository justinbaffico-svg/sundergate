// Thin GL ES 3.0 helpers: programs with cached uniforms, textures, targets, static meshes.
#pragma once
#include <GLES3/gl3.h>
#include "core/math.h"

namespace sg::gfx {
struct Caps { bool floatColor = false, halfColor = false, timer = false; int maxSamples = 0; bool contextLost = false; };
Caps& caps();
void detectCaps();

/// Compiles in two phases so drivers can work in parallel: begin() issues, finish() checks.
struct Program {
  GLuint id = 0; const char* name = "";
  void begin(const char* name, const char* defines, const char* vsCommon, const char* vs, const char* fsCommon, const char* fs);
  bool finish();
  void destroy(); void forget() { id = 0; n_ = 0; }   ///< forget() after context loss: the object no longer exists
  void use() const { glUseProgram(id); }
  GLint loc(const char* u);                    ///< cached; pass string literals
  void set(const char* u, float a) { glUniform1f(loc(u), a); }
  void set(const char* u, float a, float b) { glUniform2f(loc(u), a, b); }
  void set(const char* u, float a, float b, float c, float d) { glUniform4f(loc(u), a, b, c, d); }
  void set(const char* u, Vec3 v, float w) { glUniform4f(loc(u), v.x, v.y, v.z, w); }
  void set(const char* u, const Mat4& m) { glUniformMatrix4fv(loc(u), 1, GL_FALSE, m.m); }
  void seti(const char* u, int a) { glUniform1i(loc(u), a); }
private:
  static constexpr int MAXU = 40; const char* keys_[MAXU]; GLint locs_[MAXU]; int n_ = 0; GLuint vs_ = 0, fs_ = 0;
};

// Fixed texture units, assigned to samplers of the same meaning in every program.
enum Unit { U_MATA, U_MATB, U_NOISE, U_SHADOW, U_BONES, U_COLOR, U_DEPTH, U_AUX0, U_AUX1, U_AUX2 };

GLuint makeTex2D(GLenum internal, int w, int h, GLenum filter, GLenum wrap = GL_CLAMP_TO_EDGE, int levels = 1);
void bindTex(Unit u, GLenum target, GLuint tex);
GLuint makeFbo(GLuint color, GLuint depth);    ///< either may be 0
GLuint makeRenderbuffer(GLenum fmt, int w, int h, int samples);
void deleteTex(GLuint& t); void deleteFbo(GLuint& f); void deleteRb(GLuint& r); void deleteBuf(GLuint& b); void deleteVao(GLuint& v);
void fullscreen();                             ///< draws one triangle; vertex shader derives it from gl_VertexID
void checkError(const char* where);            ///< prints GL errors, compiled out unless SG_GLDEBUG
void baselineState();                          ///< depth test+write on, blend off, cull back, no VAO
void invalidateHelpers();                      ///< forget objects after context loss

struct Frustum { Vec4 p[6]; void from(const Mat4& vp); bool box(Vec3 lo, Vec3 hi) const; bool sphere(Vec3 c, float r) const; };
inline u8 snorm(float v) { return u8(i8(std::lround(clamp(v, -1.f, 1.f) * 127.f))); }
inline u8 unorm(float v) { return u8(std::lround(saturate(v) * 255.f)); }
}  // namespace sg::gfx
