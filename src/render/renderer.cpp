// STAND-IN (renderer lane replaces this): raymarched density slice + boxes for actors.
#include "render/renderer.h"
#include "render/vfx.h"
#include <GLES3/gl3.h>
#include <cstdio>
namespace sg {
struct Renderer::Impl { GLuint prog = 0, vao = 0, vbo = 0; int w = 1, h = 1; std::vector<float> v; };
static GLuint sh(GLenum t, const char* s) { GLuint o = glCreateShader(t); glShaderSource(o, 1, &s, nullptr); glCompileShader(o); GLint ok; glGetShaderiv(o, GL_COMPILE_STATUS, &ok); if (!ok) { char b[1024]; glGetShaderInfoLog(o, 1024, nullptr, b); printf("shader: %s\n", b); } return o; }
bool Renderer::init(int w, int h, Quality) {
  d = new Impl; d->w = w; d->h = h; d->prog = glCreateProgram();
  glAttachShader(d->prog, sh(GL_VERTEX_SHADER, "#version 300 es\nlayout(location=0) in vec3 p;layout(location=1) in vec3 c;uniform mat4 m;out vec3 v;out vec3 q;void main(){gl_Position=m*vec4(p,1);v=c;q=p;}"));
  glAttachShader(d->prog, sh(GL_FRAGMENT_SHADER, "#version 300 es\nprecision highp float;in vec3 v;in vec3 q;out vec4 o;void main(){vec3 n=normalize(cross(dFdx(q),dFdy(q)));o=vec4(v*(.45+.55*max(0.,dot(n,normalize(vec3(.4,.8,.3))))),1);}"));
  glLinkProgram(d->prog); glGenVertexArrays(1, &d->vao); glGenBuffers(1, &d->vbo); return true;
}
void Renderer::resize(int w, int h) { d->w = w; d->h = h; } void Renderer::setQuality(Quality) {} bool Renderer::loadModel(int, const u8*, size_t) { return true; } void Renderer::resetWorld() {}
void Renderer::render(const FrameInput& f, Vfx&) {
  auto& v = d->v; v.clear();
  auto quad = [&](Vec3 a, Vec3 b, Vec3 c, Vec3 e, Vec3 k) { for (Vec3 p : {a, b, c, a, c, e}) { v.insert(v.end(), {p.x, p.y, p.z, k.x, k.y, k.z}); } };
  for (float x = -86; x < 86; x += 1.6f) for (float z = -16; z < 16; z += 1.6f) { auto g = [&](float a, float b) { float y = f.world->groundY(a, b, 3); return Vec3{a, y < -16 ? -16 : y, b}; }; float s = (int(x / 1.6f + 100) + int(z / 1.6f + 100)) & 1 ? 1.f : .85f; quad(g(x, z), g(x + 1.6f, z), g(x + 1.6f, z + 1.6f), g(x, z + 1.6f), Vec3{.3f, .5f, .25f} * s); }
  for (auto& a : f.actors) { float r = a.model < 13 ? .4f : 1.4f; Vec3 c = a.team == BLUE ? Vec3{.2f, .6f, 1} : a.team == RED ? Vec3{1, .4f, .15f} : Vec3{.7f, 1, .5f}, lo = a.pos - Vec3{r, 0, r}, hi = a.pos + Vec3{r, a.height, r};
    quad({lo.x, lo.y, lo.z}, {hi.x, lo.y, lo.z}, {hi.x, hi.y, lo.z}, {lo.x, hi.y, lo.z}, c); quad({lo.x, lo.y, hi.z}, {hi.x, lo.y, hi.z}, {hi.x, hi.y, hi.z}, {lo.x, hi.y, hi.z}, c); quad({lo.x, lo.y, lo.z}, {lo.x, lo.y, hi.z}, {lo.x, hi.y, hi.z}, {lo.x, hi.y, lo.z}, c); quad({hi.x, lo.y, lo.z}, {hi.x, lo.y, hi.z}, {hi.x, hi.y, hi.z}, {hi.x, hi.y, lo.z}, c); quad({lo.x, hi.y, lo.z}, {hi.x, hi.y, lo.z}, {hi.x, hi.y, hi.z}, {lo.x, hi.y, hi.z}, c); }
  glViewport(0, 0, d->w, d->h); glClearColor(.35f, .5f, .75f, 1); glClear(GL_COLOR_BUFFER_BIT); glUseProgram(d->prog); glUniformMatrix4fv(glGetUniformLocation(d->prog, "m"), 1, GL_FALSE, f.cam.viewProj.m);
  glBindVertexArray(d->vao); glBindBuffer(GL_ARRAY_BUFFER, d->vbo); glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(v.size() * 4), v.data(), GL_STREAM_DRAW);
  glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, 0, 24, nullptr); glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, 0, 24, (void*)12); glDrawArrays(GL_TRIANGLES, 0, GLsizei(v.size() / 6));
}
}  // namespace sg
