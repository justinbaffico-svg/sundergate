#include "render/blocks.h"
#include <cstddef>

namespace sg {
using namespace gfx;
namespace {
// A vertex is base * (half - bevel) + off * bevel, so bevels keep their width whatever the block's size.
struct Vert { Vec3 base, off, n; float u, v; };
struct Build {
  std::vector<Vert> v; std::vector<u16> i;
  int add(Vec3 b, Vec3 o, Vec3 n, float u = 0, float w = 0) { v.push_back({b, o, n, u, w}); return int(v.size()) - 1; }
  void tri(int a, int b, int c) {   // orient outward using the average normal, so shapes can be written without minding order
    Vec3 pa = v[size_t(a)].base * 1.f + v[size_t(a)].off * .1f, pb = v[size_t(b)].base + v[size_t(b)].off * .1f, pc = v[size_t(c)].base + v[size_t(c)].off * .1f, n = v[size_t(a)].n + v[size_t(b)].n + v[size_t(c)].n;
    if (dot(cross(pb - pa, pc - pa), n) < 0) std::swap(b, c); i.push_back(u16(a)); i.push_back(u16(b)); i.push_back(u16(c));
  }
  void quad(int a, int b, int c, int d) { tri(a, b, c); tri(a, c, d); }
};
// Chamfered hexahedron: `taper` shrinks the top in x, which turns a brick into a voussoir or coping stone.
void hexa(Build& m, float taper) {
  int id[8][3]; float tx = 1 - taper; Vec3 slope = normalize(Vec3{1, taper * .5f, 0});
  for (int c = 0; c < 8; c++) { Vec3 s{c & 1 ? 1.f : -1.f, c & 2 ? 1.f : -1.f, c & 4 ? 1.f : -1.f}, b = s; if (s.y > 0) b.x *= tx;
    Vec3 n[3] = {{s.x * slope.x, slope.y, 0}, {0, s.y, 0}, {0, 0, s.z}}; for (int a = 0; a < 3; a++) id[c][a] = m.add(b, a == 0 ? Vec3{s.x, 0, 0} : n[a], n[a]); }
  auto face = [&](int a, int c0, int c1, int c2, int c3) { m.quad(id[c0][a], id[c1][a], id[c2][a], id[c3][a]); };
  face(0, 0, 2, 6, 4); face(0, 1, 3, 7, 5); face(1, 0, 1, 5, 4); face(1, 2, 3, 7, 6); face(2, 0, 1, 3, 2); face(2, 4, 5, 7, 6);
  for (int c = 0; c < 8; c++) { m.tri(id[c][0], id[c][1], id[c][2]); for (int a = 0; a < 3; a++) { int o = c ^ (1 << a); if (o < c) continue; int p = (a + 1) % 3, q = (a + 2) % 3; m.quad(id[c][p], id[o][p], id[o][q], id[c][q]); } }
}
void column(Build& m, int sides) {
  int ring[4][24]; for (int k = 0; k < sides; k++) { float a = TAU * k / sides; Vec3 d{std::cos(a), 0, std::sin(a)}, up{0, 1, 0};
    ring[0][k] = m.add(d - up, -up, -up); ring[1][k] = m.add(d - up, d, d); ring[2][k] = m.add(d + up, d, d); ring[3][k] = m.add(d + up, up, up); }
  int lo = m.add({0, -1, 0}, {0, -1, 0}, {0, -1, 0}), hi = m.add({0, 1, 0}, {0, 1, 0}, {0, 1, 0});
  for (int k = 0; k < sides; k++) { int n = (k + 1) % sides; for (int r = 0; r < 3; r++) m.quad(ring[r][k], ring[r][n], ring[r + 1][n], ring[r + 1][k]); m.tri(lo, ring[0][k], ring[0][n]); m.tri(hi, ring[3][k], ring[3][n]); }
}
void crystal(Build& m) {
  const int S = 6; Vec3 lo[S], mid[S], tip{.12f, 1, -.08f}; for (int k = 0; k < S; k++) { float a = TAU * (k + .3f) / S, r = .82f + .18f * float((k * 5) % 3) * .5f; lo[k] = {std::cos(a) * .72f, -1, std::sin(a) * .72f}; mid[k] = {std::cos(a) * r, .22f + .16f * float((k * 7) % 4) - .2f, std::sin(a) * r}; }
  auto flat = [&](std::initializer_list<Vec3> p) { const Vec3* q = p.begin(); Vec3 n = normalize(cross(q[1] - q[0], q[2] - q[0])), c; for (Vec3 x : p) c += x; if (dot(n, c) < 0) n = -n; int f = int(m.v.size()); for (Vec3 x : p) m.add(x, {}, n); for (int k = 2; k < int(p.size()); k++) m.tri(f, f + k - 1, f + k); };
  for (int k = 0; k < S; k++) { int n = (k + 1) % S; flat({lo[k], lo[n], mid[n], mid[k]}); flat({mid[k], mid[n], tip}); flat({lo[k], lo[n], {0, -1, 0}}); }
}
void foliage(Build& m, int cards) {
  Rng r(77); for (int k = 0; k < cards; k++) {   // cards tangent to an ellipsoid shell; lighting uses the shell normal so the clump shades as one volume
    float y = 1 - 2 * (k + .5f) / cards, a = k * 2.39996f, q = std::sqrt(1 - y * y); Vec3 d{q * std::cos(a), y, q * std::sin(a)}; Vec3 f = normalize(d + r.unit() * .75f), t = normalize(cross(f, normalize(r.unit()))), b = cross(f, t); float s = r.range(.50f, .74f); Vec3 c = d * r.range(.50f, .78f);
    int v[4]; for (int j = 0; j < 4; j++) { float u = j == 1 || j == 2 ? 1.f : 0.f, w = j >= 2 ? 1.f : 0.f; Vec3 off = (t * (u * 2 - 1) + b * (w * 2 - 1)) * s; v[j] = m.add(c, off, normalize(d * .8f + off * .5f + Vec3{0, .25f, 0}), u, w); }
    for (int j : {0, 1, 2, 0, 2, 3}) m.i.push_back(u16(v[j])); }
}
}  // namespace

void Blocks::buildShapes() {
  Build m; auto part = [&](int s, auto fn) { shapes_[s].first = int(m.i.size()); fn(); shapes_[s].count = int(m.i.size()) - shapes_[s].first; };
  part(0, [&] { hexa(m, 0); }); part(1, [&] { hexa(m, .34f); }); part(2, [&] { column(m, q_ == Q_LOW ? 8 : 14); }); part(3, [&] { crystal(m); }); part(4, [&] { foliage(m, q_ == Q_LOW ? 18 : q_ == Q_MEDIUM ? 30 : 46); });
  glBindVertexArray(0); glGenBuffers(1, &mesh_); glBindBuffer(GL_ARRAY_BUFFER, mesh_); glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(m.v.size() * sizeof(Vert)), m.v.data(), GL_STATIC_DRAW);
  glGenBuffers(1, &index_); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, index_); glBufferData(GL_ELEMENT_ARRAY_BUFFER, GLsizeiptr(m.i.size() * 2), m.i.data(), GL_STATIC_DRAW);
}
void Blocks::init(Quality q) {
  q_ = q; buildShapes();
  for (Batch* b : {&still_, &moving_}) {
    glGenBuffers(1, &b->vbo); for (int s = 0; s < SHAPES; s++) { b->bucket[s].reserve(1024); glGenVertexArrays(1, &b->vao[s]); glBindVertexArray(b->vao[s]); glBindBuffer(GL_ARRAY_BUFFER, mesh_); const GLsizei V = sizeof(Vert);
      for (int k = 0; k < 3; k++) { glEnableVertexAttribArray(GLuint(k)); glVertexAttribPointer(GLuint(k), 3, GL_FLOAT, GL_FALSE, V, (void*)size_t(k * 12)); } glEnableVertexAttribArray(3); glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, V, (void*)offsetof(Vert, u));
      glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, index_); for (GLuint k = 4; k < 8; k++) { glEnableVertexAttribArray(k); glVertexAttribDivisor(k, 1); } }
  }
  glBindVertexArray(0); sig_ = 0;
}
void Blocks::destroy(bool lost) {
  for (Batch* b : {&still_, &moving_}) { if (!lost) { deleteBuf(b->vbo); for (GLuint& v : b->vao) deleteVao(v); } b->vbo = 0; for (GLuint& v : b->vao) v = 0; }
  if (!lost) { deleteBuf(mesh_); deleteBuf(index_); } mesh_ = index_ = 0;
}
void Blocks::push(Batch& b, Vec3 pos, Quat r, Vec3 half, u8 mat, u8 shape, u8 heat, u8 fade, u8 seed) {
  auto q = [](float v) { return i16(clamp(v, -1.f, 1.f) * 32767); }; b.bucket[std::min<int>(shape, SHAPES - 1)].push_back({pos, {q(r.x), q(r.y), q(r.z), q(r.w)}, half, mat, seed, heat, fade});
}
void Blocks::upload(Batch& b, GLenum usage) {
  pack_.clear(); for (int s = 0; s < SHAPES; s++) { b.offset[s] = int(pack_.size()); b.count[s] = int(b.bucket[s].size()); pack_.insert(pack_.end(), b.bucket[s].begin(), b.bucket[s].end()); }
  if (pack_.empty()) return; glBindVertexArray(0); glBindBuffer(GL_ARRAY_BUFFER, b.vbo); glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(pack_.size() * sizeof(Gpu)), pack_.data(), usage); const GLsizei S = sizeof(Gpu);
  for (int s = 0; s < SHAPES; s++) if (b.count[s]) { size_t o = size_t(b.offset[s]) * sizeof(Gpu); glBindVertexArray(b.vao[s]);
    glVertexAttribPointer(4, 3, GL_FLOAT, GL_FALSE, S, (void*)(o + offsetof(Gpu, pos))); glVertexAttribPointer(5, 4, GL_SHORT, GL_TRUE, S, (void*)(o + offsetof(Gpu, rot))); glVertexAttribPointer(6, 3, GL_FLOAT, GL_FALSE, S, (void*)(o + offsetof(Gpu, half))); glVertexAttribPointer(7, 4, GL_UNSIGNED_BYTE, GL_FALSE, S, (void*)(o + offsetof(Gpu, mat))); }
  glBindVertexArray(0);
}
void Blocks::update(const World& w, const std::vector<BlockInstance>* debris) {
  const auto& bl = w.blocks(); u32 sig = u32(bl.size()) * 31 + 1 + u32(w.epoch()) * 77777u; for (size_t i = 0; i < bl.size(); i++) if (bl[i].state == BS_INTACT) sig = (sig ^ u32(i + 1)) * 16777619u;
  if (sig != sig_) { sig_ = sig; for (auto& b : still_.bucket) b.clear(); for (size_t i = 0; i < bl.size(); i++) { const Block& b = bl[i]; if (b.state == BS_INTACT) push(still_, b.pos, b.rot, b.half, b.mat, b.shape, 0, 255, u8(hash32(u32(i)))); } upload(still_, GL_DYNAMIC_DRAW); }
  for (auto& b : moving_.bucket) b.clear(); if (debris) for (size_t i = 0; i < debris->size(); i++) { const BlockInstance& b = (*debris)[i]; push(moving_, b.pos, b.rot, b.half, b.mat, b.shape, b.heat, b.fade, u8(hash32(u32(b.half.x * 4096) ^ u32(b.half.y * 8192) * 3u))); } upload(moving_, GL_STREAM_DRAW);
}
void Blocks::draw(Program& p, bool foliage, Renderer::Stats* st) {
  if (foliage) glDisable(GL_CULL_FACE);
  for (Batch* b : {&still_, &moving_}) { if (st) p.set("uLoose", b == &moving_ ? 1.f : 0.f); for (int s = foliage ? 4 : 0; s < (foliage ? 5 : 4); s++) if (b->count[s]) { glBindVertexArray(b->vao[s]); glDrawElementsInstanced(GL_TRIANGLES, shapes_[s].count, GL_UNSIGNED_SHORT, (void*)(size_t(shapes_[s].first) * 2), b->count[s]); if (st) { st->drawCalls++; st->triangles += shapes_[s].count / 3 * b->count[s]; } } }
  if (foliage) glEnable(GL_CULL_FACE);
}

// ---------- Shaders. CUT = foliage cards ----------
#define BLOCK_VS_COMMON R"(
layout(location=0) in vec3 aBase; layout(location=1) in vec3 aOff; layout(location=2) in vec3 aNor; layout(location=3) in vec2 aUv;
layout(location=4) in vec3 iPos; layout(location=5) in vec4 iRot; layout(location=6) in vec3 iHalf; layout(location=7) in vec4 iMisc;
vec3 qrot(vec4 q, vec3 v) { return v + 2. * cross(q.xyz, cross(q.xyz, v) + q.w * v); }
vec3 blockLocal() {
#ifdef CUT
  float k = (iHalf.x + iHalf.y + iHalf.z) / 3.; return aBase * iHalf + aOff * k;
#else
  vec3 h = iHalf; float b = min(min(h.x, min(h.y, h.z)) * .22, .07); if (iMisc.x == 8.) { b *= .3; h.y += .03; } return aBase * (h - b) + aOff * b;   // timber courses butt together into one trunk
#endif
}
)"
const char* Blocks::kVs = BLOCK_VS_COMMON R"(
out vec3 vP; out vec3 vN; out vec3 vL; out vec3 vLn; out vec2 vUv; flat out vec4 vMisc; flat out vec3 vHalf; flat out vec4 vRot;
void main() {
  vec3 l = blockLocal(); vec4 r = normalize(iRot); vec3 p = iPos + qrot(r, l);
#ifdef CUT
  float ph = iPos.x * .7 + iPos.z * .9; p += vec3(sin(uCam.w * 1.4 + ph + aUv.x * 3.), .35 * sin(uCam.w * 2.1 + ph * 1.3 + aUv.y * 4.), cos(uCam.w * 1.1 + ph)) * .045 * uSunCol.w;
#endif
  vP = p; vN = qrot(r, aNor); vL = l; vLn = aNor; vUv = aUv; vMisc = iMisc; vHalf = iHalf; vRot = r; gl_Position = uVP * vec4(p, 1.);
}
)";
const char* Blocks::kDepthVs = BLOCK_VS_COMMON R"(
uniform mat4 uLight; out vec2 vUv; void main() { vUv = aUv; vec4 r = normalize(iRot); gl_Position = uLight * vec4(iPos + qrot(r, blockLocal()), 1.); }
)";
const char* Blocks::kDepthFs = R"(
precision highp float; precision highp sampler2DArray; in vec2 vUv;
#ifdef CUT
uniform sampler2DArray uMatB; void main() { if (texture(uMatB, vec3(vUv, 10.), -1.).w < .45) discard; }
#else
void main() {}
#endif
)";
const char* Blocks::kFs = R"(
in vec3 vP; in vec3 vN; in vec3 vL; in vec3 vLn; in vec2 vUv; flat in vec4 vMisc; flat in vec3 vHalf; flat in vec4 vRot; layout(location=0) out vec4 oCol; uniform float uLoose;
vec3 qr(vec4 q, vec3 v) { return v + 2. * cross(q.xyz, cross(q.xyz, v) + q.w * v); }
void main() {
  float seed = vMisc.y / 255., fade = vMisc.w / 255.; int mat = int(vMisc.x + .5); if (fade < .99 && texture(uNoise, vL.xz * .8 + vL.y * .55 + seed).r > .12 + fade * .78) discard;
  if (uLoose > .5) { float open = openView(vP, 1.3, 3.4); if (open < .995 && ign(gl_FragCoord.xy) >= open) discard; }
  Surf s; s.p = vP; s.metal = 0.; s.thin = 0.; s.emi = vec3(0.); s.ao = 1.; vec4 m0 = texture(uNoise, vP.xz * .013 + vP.y * .004);
#ifdef CUT
  vec4 b = texture(uMatB, vec3(vUv, 10.), -.6); float al = (b.w - .42) / max(fwidth(b.w), .02) + .5; if (al < .5) discard; vec4 a = texture(uMatA, vec3(vUv, 10.));
  float up = sat(vL.y / vHalf.y * .5 + .5), rim = sat(length(vL / vHalf) - .25); s.n = normalize(vN + vec3(b.x - .5, 0., b.y - .5) * .7); s.alb = a.rgb * a.rgb * mix(vec3(.80, .95, .8), vec3(1.25, 1.02, .7), seed) * (.6 + .7 * up); s.rough = .62; s.ao = mix(.30, 1., rim) * mix(.6, 1., up); s.thin = .8;
  vec3 dead = uEpoch.y * vec3(1.9, .85, .28) + uEpoch.z * vec3(.42, .22, .18) + uEpoch.w * vec3(1.25, .45, 2.2) + uEpoch.x * vec3(1.); s.alb = mix(vec3(lum(s.alb)), s.alb, uEpoch.x) * dead;
#else
  // Grain runs along the longest side; each stone samples its own patch.
  vec3 q = vL, ln = normalize(vLn), hf = vHalf; if (mat == 8) { if (hf.y >= hf.x && hf.y >= hf.z) { q = q.yxz; ln = ln.yxz; hf = hf.yxz; } else if (hf.z > hf.x) { q = q.zyx; ln = ln.zyx; hf = hf.zyx; } }
  float sc = mat == 8 ? .55 : mat == 4 || mat == 5 ? .5 : .42; vec3 t = q * sc + vec3(seed * 7.3, seed * 3.1, seed * 5.7); vec3 bw = triWeights(ln); Mat m = triplanar(float(mat), t, ln, dFdx(t), dFdy(t), bw);
  vec3 lnn = normalize(m.n); if (mat == 8) { if (vHalf.y >= vHalf.x && vHalf.y >= vHalf.z) lnn = lnn.yxz; else if (vHalf.z > vHalf.x) lnn = lnn.zyx; } vec3 gn = normalize(vN); s.n = normalize(qr(vRot, lnn)); if (dot(s.n, gn) < .1) s.n = gn; s.alb = m.alb; s.rough = m.rough;
  s.alb *= mix(vec3(.80, .84, .94), vec3(1.16, 1.05, .90), fract(seed * 5.3)) * (.82 + .36 * fract(seed * 13.7));
  // Worn, lighter arrises; dirt gathers low and in the hollows.
  vec3 e = vHalf - abs(vL); float edge = max(min(e.x, e.y), min(max(e.x, e.y), e.z)); edge = 1. - smoothstep(.015, .10, edge + (m.h - .5) * .06);
  if (mat == 7 || mat == 2) { s.alb = mix(s.alb, s.alb * 1.55 + .025, edge * .75); s.alb *= mix(vec3(1.), uEpoch.x + uEpoch.y * vec3(1.02, .88, .74) + uEpoch.z * vec3(.4) + uEpoch.w * vec3(.6, .5, .95), .85);
    float mn = texture(uNoise, vP.xz * .16 + vP.y * .07).r, moss = smoothstep(.35, .9, gn.y) * smoothstep(.50, .62, mn + (m.h - .5) * .25 + (seed - .5) * .16) + smoothstep(.55, .75, mn) * smoothstep(-.2, -.9, vL.y / vHalf.y) * .5 * step(abs(gn.y), .5); s.alb = mix(s.alb, mix(vec3(.055, .068, .022), vec3(.150, .165, .055), m.h), sat(moss) * .62 * (uEpoch.x + uEpoch.y * .35)); }
  if (mat == 9) { s.metal = m.mask * .9; s.alb = mix(s.alb, mix(vec3(.75, .52, .24), vec3(.62, .6, .58), step(.5, seed)) * (.6 + .6 * m.h), m.mask * .8); s.rough = mix(s.rough, .25, edge * .6); }
  s.ao = mix(.6, 1., sat(m.h * 1.6)); float pulse = .75 + .25 * sin(uCam.w * 1.3 + seed * 20.);
  if (mat == 3) { s.alb = mix(s.alb, s.alb * 1.8 + .02, edge * .6); s.emi += molten(sat(m.mask * m.mask * smoothstep(.35, .6, m0.r + seed * .2) * .7)) * uHot.w * pulse; }
  if (mat == 4 || mat == 5) { vec3 v = normalize(uCam.xyz - vP), rd = refract(-v, s.n, .66); vec3 lit = mix(vec3(.95, .15, 1.05), vec3(.18, .65, 1.4), fract(seed * 3.7)); if (uEpoch.x > .5) lit = vec3(.25, .85, 1.3); if (uEpoch.z > .5) lit = vec3(1.6, .42, .08);
    if (mat == 4) s.alb = mix(vec3(lum(s.alb)), lit, .55) * .55; float inner = texture(uNoise, (vL.xy + rd.xy * .6) * .35 + seed).r; float fr = pow5(1. - sat(dot(s.n, v))); s.emi += lit * (pow(sat(inner * 1.5 - .4), 2.) * .8 + m.mask * m.mask * .8 + fr * .6 + edge * .35) * (mat == 4 ? 1.1 : .5) * pulse; }
  // Thrown stone: one piece in four left the blast core. Its seams and arrises glow and die within a second; the faces stay stone.
  float heat = vMisc.z / 255.; if (heat > .01) { float core = smoothstep(.72, .80, fract(seed * 9.7)), h2 = heat * heat, x = sat(1.15 * (1. - m.h * 1.7) + edge * .55 - .25 + (m0.b - .5) * .3); s.alb *= 1. - .45 * core * heat; s.emi += molten(sat(x * h2 * core * .62)); }
#endif
  oCol = vec4(fogged(shade(s), vP), 1.);
}
)";
}  // namespace sg
