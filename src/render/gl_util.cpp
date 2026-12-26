#include "render/gl_util.h"
#include <cstdio>
#include <cstring>
#include <emscripten/html5.h>

namespace sg::gfx {
static Caps gCaps; static GLuint gEmptyVao = 0;
Caps& caps() { return gCaps; }
void detectCaps() {
  auto ctx = emscripten_webgl_get_current_context(); auto ext = [&](const char* n) { return bool(emscripten_webgl_enable_extension(ctx, n)); };
  gCaps.floatColor = ext("EXT_color_buffer_float"); gCaps.halfColor = gCaps.floatColor || ext("EXT_color_buffer_half_float");
  gCaps.timer = ext("EXT_disjoint_timer_query_webgl2"); ext("OES_texture_float_linear"); ext("KHR_parallel_shader_compile");
  GLint s = 0; glGetIntegerv(GL_MAX_SAMPLES, &s); gCaps.maxSamples = s;
}

static GLuint compile(GLenum type, const char* const* src, int n) {
  GLuint s = glCreateShader(type); glShaderSource(s, n, src, nullptr); glCompileShader(s); return s;
}
void Program::begin(const char* nm, const char* defines, const char* vc, const char* vs, const char* fc, const char* fs) {
  destroy(); name = nm; n_ = 0; const char* head = "#version 300 es\n";
  const char* v[] = {head, defines, "#define VERT 1\n", vc, vs}; const char* f[] = {head, defines, "#define FRAG 1\n", fc, fs};
  vs_ = compile(GL_VERTEX_SHADER, v, 5); fs_ = compile(GL_FRAGMENT_SHADER, f, 5);
  id = glCreateProgram(); glAttachShader(id, vs_); glAttachShader(id, fs_); glLinkProgram(id);
}
bool Program::finish() {
  GLint ok = 0; glGetProgramiv(id, GL_LINK_STATUS, &ok);
  if (!ok) {
    static char log[4096];
    for (GLuint s : {vs_, fs_}) { GLint c = 0; glGetShaderiv(s, GL_COMPILE_STATUS, &c); if (!c) { glGetShaderInfoLog(s, sizeof log, nullptr, log); printf("shader error in %s: %s\n", name, log); } }
    glGetProgramInfoLog(id, sizeof log, nullptr, log); printf("shader link error in %s: %s\n", name, log);
  }
  glDeleteShader(vs_); glDeleteShader(fs_); vs_ = fs_ = 0; if (!ok) return false;
  use(); GLuint b = glGetUniformBlockIndex(id, "Frame"); if (b != GL_INVALID_INDEX) glUniformBlockBinding(id, b, 0);
  static const struct { const char* n; Unit u; } S[] = {{"uMatA", U_MATA}, {"uMatB", U_MATB}, {"uNoise", U_NOISE}, {"uShadowTex", U_SHADOW}, {"uBones", U_BONES},
    {"uColor", U_COLOR}, {"uDepth", U_DEPTH}, {"uAux0", U_AUX0}, {"uAux1", U_AUX1}, {"uAux2", U_AUX2}};
  for (auto& s : S) { GLint l = glGetUniformLocation(id, s.n); if (l >= 0) glUniform1i(l, s.u); }
  return true;
}
void Program::destroy() { if (id) glDeleteProgram(id); id = 0; n_ = 0; }
GLint Program::loc(const char* u) {
  for (int i = 0; i < n_; i++) if (keys_[i] == u || !strcmp(keys_[i], u)) return locs_[i];
  GLint l = glGetUniformLocation(id, u); if (n_ < MAXU) { keys_[n_] = u; locs_[n_++] = l; } return l;
}

GLuint makeTex2D(GLenum fmt, int w, int h, GLenum filter, GLenum wrap, int levels) {
  GLuint t; glGenTextures(1, &t); glActiveTexture(GL_TEXTURE0 + U_AUX2); glBindTexture(GL_TEXTURE_2D, t); glTexStorage2D(GL_TEXTURE_2D, levels, fmt, w, h);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GLint(filter)); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GLint(levels > 1 ? GL_LINEAR_MIPMAP_LINEAR : filter));
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GLint(wrap)); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GLint(wrap)); return t;
}
void bindTex(Unit u, GLenum target, GLuint tex) { glActiveTexture(GLenum(GL_TEXTURE0 + u)); glBindTexture(target, tex); }
GLuint makeFbo(GLuint color, GLuint depth) {
  GLuint f; glGenFramebuffers(1, &f); glBindFramebuffer(GL_FRAMEBUFFER, f);
  if (color) glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color, 0);
  if (depth) glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depth, 0);
  return f;
}
GLuint makeRenderbuffer(GLenum fmt, int w, int h, int samples) {
  GLuint r; glGenRenderbuffers(1, &r); glBindRenderbuffer(GL_RENDERBUFFER, r); glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, fmt, w, h); return r;
}
void deleteTex(GLuint& t) { if (t) glDeleteTextures(1, &t); t = 0; } void deleteFbo(GLuint& f) { if (f) glDeleteFramebuffers(1, &f); f = 0; }
void deleteRb(GLuint& r) { if (r) glDeleteRenderbuffers(1, &r); r = 0; } void deleteBuf(GLuint& b) { if (b) glDeleteBuffers(1, &b); b = 0; }
void deleteVao(GLuint& v) { if (v) glDeleteVertexArrays(1, &v); v = 0; }
void fullscreen() { if (!gEmptyVao) glGenVertexArrays(1, &gEmptyVao); glBindVertexArray(gEmptyVao); glDrawArrays(GL_TRIANGLES, 0, 3); }
void invalidateHelpers() { gEmptyVao = 0; }
void checkError([[maybe_unused]] const char* where) {
#ifdef SG_GLDEBUG
  for (GLenum e; (e = glGetError());) printf("GL_error %x at %s\n", e, where);
#endif
}
void baselineState() {
  glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL); glDepthMask(GL_TRUE); glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE); glDisable(GL_BLEND);
  glEnable(GL_CULL_FACE); glCullFace(GL_BACK); glFrontFace(GL_CCW); glDisable(GL_POLYGON_OFFSET_FILL); glDisable(GL_SCISSOR_TEST); glBindVertexArray(0);
}
void Frustum::from(const Mat4& m) {
  auto row = [&](int r) { return Vec4{m.m[r], m.m[4 + r], m.m[8 + r], m.m[12 + r]}; }; Vec4 w = row(3);
  for (int i = 0; i < 3; i++) { Vec4 a = row(i); p[i * 2] = {w.x + a.x, w.y + a.y, w.z + a.z, w.w + a.w}; p[i * 2 + 1] = {w.x - a.x, w.y - a.y, w.z - a.z, w.w - a.w}; }
  for (Vec4& q : p) { float l = 1 / std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + 1e-12f); q = {q.x * l, q.y * l, q.z * l, q.w * l}; }
}
bool Frustum::box(Vec3 lo, Vec3 hi) const { for (const Vec4& q : p) if (q.x * (q.x > 0 ? hi.x : lo.x) + q.y * (q.y > 0 ? hi.y : lo.y) + q.z * (q.z > 0 ? hi.z : lo.z) + q.w < 0) return false; return true; }
bool Frustum::sphere(Vec3 c, float r) const { for (const Vec4& q : p) if (q.x * c.x + q.y * c.y + q.z * c.z + q.w < -r) return false; return true; }
}  // namespace sg::gfx
