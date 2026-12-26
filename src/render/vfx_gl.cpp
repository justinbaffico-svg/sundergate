// GL side of the vfx pass: programs, buffers, draw order, state restore.
#include <cstdio>
#include <cstring>
#include <string>
#include "render/vfx_internal.h"
#include "render/vfx_shaders.h"

namespace sg {
GLuint vfxProgram(const char* name, const char* vs, const char* fs, const char* defs) {
  auto sh = [&](GLenum t, const std::string& src) {
    GLuint o = glCreateShader(t); const char* p = src.c_str(); glShaderSource(o, 1, &p, nullptr); glCompileShader(o); return o; };
  std::string head = std::string(glsl::kHead) + defs, frag = head; frag.insert(frag.find('\n') + 1, "#define FRAG\n"); GLuint v = sh(GL_VERTEX_SHADER, head + vs), f = sh(GL_FRAGMENT_SHADER, frag + fs), p = glCreateProgram();
  glAttachShader(p, v); glAttachShader(p, f); glLinkProgram(p); GLint ok = 0; glGetProgramiv(p, GL_LINK_STATUS, &ok);
  if (!ok) { char b[1500]; for (GLuint s : {v, f}) { GLint c = 0; glGetShaderiv(s, GL_COMPILE_STATUS, &c); if (!c) { glGetShaderInfoLog(s, sizeof b, nullptr, b); printf("vfx shader error %s: %s\n", name, b); } } glGetProgramInfoLog(p, sizeof b, nullptr, b); printf("vfx shader error (link) %s: %s\n", name, b); }
  glDeleteShader(v); glDeleteShader(f); return p;
}
static Program locate(GLuint id) {
  Program p; p.id = id; auto l = [&](const char* n) { return glGetUniformLocation(id, n); };
  p.vp = l("uVP"); p.cam = l("uCam"); p.right = l("uRight"); p.up = l("uUp"); p.fwd = l("uFwd"); p.time = l("uTime"); p.nf = l("uNF"); p.res = l("uRes"); p.depth = l("uDepth"); p.noise = l("uNoise"); p.color = l("uColor"); p.sun = l("uSun"); p.sunCol = l("uSunCol"); p.amb = l("uAmb"); p.flags = l("uFlags"); p.clear = l("uClear"); return p;
}

// Tiling noise: R, G = two fbm fields, B = distance to Voronoi cell borders, A = fine fbm.
static GLuint makeNoise() {
  constexpr int S = 256; std::vector<u8> px(S * S * 4);
  auto grad = [](int x, int y, int per, u32 seed) { x = ((x % per) + per) % per; y = ((y % per) + per) % per; float a = float(hash32(u32(x) * 73856093u ^ u32(y) * 19349663u ^ seed) & 0xffff) / 65536.f * TAU; return Vec2{std::cos(a), std::sin(a)}; };
  auto perlin = [&](float x, float y, int per, u32 seed) { int xi = int(std::floor(x)), yi = int(std::floor(y)); float fx = x - xi, fy = y - yi; auto fade = [](float t) { return t * t * t * (t * (t * 6 - 15) + 10); };
    auto g = [&](int i, int j) { Vec2 v = grad(xi + i, yi + j, per, seed); return v.x * (fx - i) + v.y * (fy - j); }; float u = fade(fx); return lerp(lerp(g(0, 0), g(1, 0), u), lerp(g(0, 1), g(1, 1), u), fade(fy)); };
  auto fbm = [&](float x, float y, int per, int oct, u32 seed) { float s = 0, a = 1; for (int o = 0; o < oct; o++) { s += a * perlin(x * per, y * per, per, seed + u32(o) * 101u); per *= 2; a *= .5f; } return s; };
  constexpr int C = 9; Vec2 pt[C][C]; Rng r(9); for (auto& row : pt) for (Vec2& p : row) p = {r.f(), r.f()};
  for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) {
    float u = float(x) / S, v = float(y) / S, f1 = 9, f2 = 9; float cx = u * C, cy = v * C; int ix = int(cx), iy = int(cy);
    for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) { Vec2 p = pt[(iy + j + C) % C][(ix + i + C) % C]; float dx = ix + i + p.x - cx, dy = iy + j + p.y - cy, d = std::sqrt(dx * dx + dy * dy); if (d < f1) { f2 = f1; f1 = d; } else if (d < f2) f2 = d; }
    auto b = [](float t) { return u8(saturate(t) * 255.f); }; u8* o = &px[size_t(y * S + x) * 4];
    o[0] = b(.5f + fbm(u, v, 4, 5, 11) * .72f); o[1] = b(.5f + fbm(u, v, 5, 4, 77) * .72f); o[2] = b((f2 - f1) * 1.3f + fbm(u, v, 16, 2, 5) * .16f); o[3] = b(.5f + fbm(u, v, 14, 3, 31) * .8f);
  }
  GLuint t; glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t); glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, S, S, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data()); glGenerateMipmap(GL_TEXTURE_2D);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR); glBindTexture(GL_TEXTURE_2D, 0); return t;
}

static void particleAttribs(size_t base) {
  auto f = [&](int i, size_t off) { glVertexAttribPointer(GLuint(i), 4, GL_FLOAT, GL_FALSE, 80, (void*)(base + off)); }; f(0, 0); f(1, 16); f(2, 32); f(3, 48);
  glVertexAttribPointer(4, 4, GL_UNSIGNED_BYTE, GL_TRUE, 80, (void*)(base + 64)); glVertexAttribPointer(5, 4, GL_UNSIGNED_BYTE, GL_TRUE, 80, (void*)(base + 68)); glVertexAttribIPointer(6, 4, GL_UNSIGNED_BYTE, 80, (void*)(base + 72)); glVertexAttribPointer(7, 4, GL_UNSIGNED_BYTE, GL_TRUE, 80, (void*)(base + 76));
}
static void makeParticleVao(GLuint& vao, GLuint& vbo, size_t n) {
  if (!vao) { glGenVertexArrays(1, &vao); glGenBuffers(1, &vbo); }
  glBindVertexArray(vao); glBindBuffer(GL_ARRAY_BUFFER, vbo); glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(n * sizeof(GpuParticle)), nullptr, GL_DYNAMIC_DRAW);
  particleAttribs(0); for (GLuint i = 0; i < 8; i++) { glEnableVertexAttribArray(i); glVertexAttribDivisor(i, 1); } glBindVertexArray(0);
}
constexpr int SPRITES = 1600;
void VfxImpl::initRings() {
  static const int cap[4] = {3000, 7000, 20000, 26000}; int total = cap[q];
  for (int i = 0; i < 2; i++) { Ring& r = ring[i]; r.cap = (i ? total * 7 / 10 : total * 3 / 10) / 128 * 128; r.cpu.assign(size_t(r.cap), {}); r.dead.assign(size_t(r.cap / 128), -1.f); r.head = r.dirtyFrom = r.dirtyN = 0; makeParticleVao(r.vao, r.vbo, size_t(r.cap)); }
}
static void stream(StreamBuf& b, const void* data, size_t bytes) {
  glBindBuffer(GL_ARRAY_BUFFER, b.vbo); if (bytes > b.cap) { b.cap = bytes * 3 / 2 + 4096; } glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(b.cap), nullptr, GL_STREAM_DRAW); glBufferSubData(GL_ARRAY_BUFFER, 0, GLsizeiptr(bytes), data);
}

void VfxImpl::forgetGl() { for (Ring& r : ring) r.vao = r.vbo = 0; nowVao = nowVbo = noise = clearTex = emptyVao = meshVbo = meshIbo = flatIbo = 0; bMesh = bDecal = bRibbon = bFlat = {}; pLit = {}; dropOverlay(); }
bool VfxImpl::initGl() {
  std::string lit = std::string(glsl::kFragIn) + glsl::kLitFS, glow = std::string(glsl::kFragIn) + glsl::kGlowFS;
  pLit = locate(vfxProgram("lit", glsl::kParticleVS, lit.c_str())); pGlow = locate(vfxProgram("glow", glsl::kParticleVS, glow.c_str()));
  pMesh = locate(vfxProgram("mesh", glsl::kMeshVS, glsl::kMeshFS)); pGhost = locate(vfxProgram("ghost", glsl::kMeshVS, glsl::kGhostFS));
  pDecal = locate(vfxProgram("decal", glsl::kDecalVS, glsl::kDecalFS)); pDecalFlat = locate(vfxProgram("decalflat", glsl::kDecalFlatVS, glsl::kDecalFS, "#define FLAT\n"));
  pRibbon = locate(vfxProgram("ribbon", glsl::kRibbonVS, glsl::kRibbonFS)); pDistort = locate(vfxProgram("distort", glsl::kDistortVS, glsl::kDistortFS));
  noise = makeNoise(); glGenTextures(1, &clearTex); glBindTexture(GL_TEXTURE_2D, clearTex); glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, CLEAR_W, CLEAR_H); for (GLenum e : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glTexParameteri(GL_TEXTURE_2D, e, GL_LINEAR); for (GLenum e : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) glTexParameteri(GL_TEXTURE_2D, e, GL_CLAMP_TO_EDGE);
  glGenVertexArrays(1, &emptyVao); initRings(); makeParticleVao(nowVao, nowVbo, SPRITES);
  std::vector<MeshVert> mv; std::vector<u16> mi; buildMeshes(mv, mi);
  glGenVertexArrays(1, &bMesh.vao); glGenBuffers(1, &bMesh.vbo); glGenBuffers(1, &meshVbo); glGenBuffers(1, &meshIbo); glBindVertexArray(bMesh.vao);
  glBindBuffer(GL_ARRAY_BUFFER, meshVbo); glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(mv.size() * sizeof(MeshVert)), mv.data(), GL_STATIC_DRAW); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, meshIbo); glBufferData(GL_ELEMENT_ARRAY_BUFFER, GLsizeiptr(mi.size() * 2), mi.data(), GL_STATIC_DRAW);
  glVertexAttribPointer(0, 3, GL_FLOAT, 0, 28, nullptr); glVertexAttribPointer(1, 3, GL_FLOAT, 0, 28, (void*)12); glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, 1, 28, (void*)24); for (GLuint i = 0; i < 9; i++) { glEnableVertexAttribArray(i); if (i > 2) glVertexAttribDivisor(i, 1); }
  glGenVertexArrays(1, &bDecal.vao); glGenBuffers(1, &bDecal.vbo); glBindVertexArray(bDecal.vao); glBindBuffer(GL_ARRAY_BUFFER, bDecal.vbo);
  for (GLuint i = 0; i < 6; i++) { glVertexAttribPointer(i, 4, GL_FLOAT, 0, sizeof(DecalInst), (void*)(size_t(i) * 16)); glEnableVertexAttribArray(i); glVertexAttribDivisor(i, 1); }
  glGenVertexArrays(1, &bRibbon.vao); glGenBuffers(1, &bRibbon.vbo); glBindVertexArray(bRibbon.vao); glBindBuffer(GL_ARRAY_BUFFER, bRibbon.vbo);
  glVertexAttribPointer(0, 3, GL_FLOAT, 0, 44, nullptr); glVertexAttribPointer(1, 2, GL_FLOAT, 0, 44, (void*)12); glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, 1, 44, (void*)20); glVertexAttribPointer(3, 4, GL_UNSIGNED_BYTE, 1, 44, (void*)24); glVertexAttribPointer(4, 4, GL_FLOAT, 0, 44, (void*)28); for (GLuint i = 0; i < 5; i++) glEnableVertexAttribArray(i);
  glGenVertexArrays(1, &bFlat.vao); glGenBuffers(1, &bFlat.vbo); glBindVertexArray(bFlat.vao); glBindBuffer(GL_ARRAY_BUFFER, bFlat.vbo); glVertexAttribPointer(6, 3, GL_FLOAT, 0, 12, nullptr); glEnableVertexAttribArray(6);
  std::vector<u16> fi; for (int y = 0; y < FLAT_N - 1; y++) for (int x = 0; x < FLAT_N - 1; x++) { u16 a = u16(y * FLAT_N + x), b = u16(a + 1), c = u16(a + FLAT_N), e = u16(c + 1); for (u16 k : {a, b, c, b, e, c}) fi.push_back(k); }
  glGenBuffers(1, &flatIbo); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, flatIbo); glBufferData(GL_ELEMENT_ARRAY_BUFFER, GLsizeiptr(fi.size() * 2), fi.data(), GL_STATIC_DRAW);
  glBindVertexArray(0); glBindBuffer(GL_ARRAY_BUFFER, 0); return pLit.id && pGlow.id && pDecal.id;
}

void VfxImpl::bindCommon(const Program& p, const RenderContext& c) {
  const Camera& k = c.frame->cam; glUseProgram(p.id); glUniformMatrix4fv(p.vp, 1, GL_FALSE, k.viewProj.m); glUniform3f(p.cam, k.pos.x, k.pos.y, k.pos.z); glUniform3f(p.right, k.right.x, k.right.y, k.right.z); glUniform3f(p.up, k.up.x, k.up.y, k.up.z); glUniform3f(p.fwd, k.forward.x, k.forward.y, k.forward.z);
  glUniform1f(p.time, T); glUniform2f(p.nf, k.zNear, k.zFar); glUniform2f(p.res, float(std::max(1, c.width)), float(std::max(1, c.height))); glUniform1i(p.depth, 0); glUniform1i(p.noise, 1); glUniform1i(p.color, 2); glUniform1i(p.clear, 3); glUniform2i(p.flags, c.sceneDepthTex ? 1 : 0, c.quality);
  Vec3 sun = lengthSq(c.sunDir) > .1f ? normalize(c.sunDir) : normalize(Vec3{.4f, .7f, .3f}), sc = c.sunColor, am = c.ambient; if (sc.x + sc.y + sc.z + am.x + am.y + am.z < 1e-3f) { sc = {1.6f, 1.4f, 1.1f}; am = {.35f, .42f, .55f}; }
  glUniform3f(p.sun, sun.x, sun.y, sun.z); glUniform3f(p.sunCol, sc.x, sc.y, sc.z); glUniform3f(p.amb, am.x, am.y, am.z);
}
static void bindTextures(const RenderContext& c, GLuint noise, GLuint clear) {
  glActiveTexture(GL_TEXTURE3); glBindTexture(GL_TEXTURE_2D, clear); glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, noise); glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, c.sceneColorTex ? c.sceneColorTex : noise); glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, c.sceneDepthTex ? c.sceneDepthTex : noise);
}

void VfxImpl::drawMeshes(const std::vector<MeshInst>* lists, const RenderContext& c, const Program& p) {
  size_t total = 0; for (int i = 0; i < M_COUNT; i++) total += lists[i].size(); if (!total) return;
  static std::vector<MeshInst> all; all.clear(); for (int i = 0; i < M_COUNT; i++) all.insert(all.end(), lists[i].begin(), lists[i].end());
  bindCommon(p, c); glBindVertexArray(bMesh.vao); stream(bMesh, all.data(), all.size() * sizeof(MeshInst)); size_t at = 0;
  for (int i = 0; i < M_COUNT; i++) { if (lists[i].empty()) continue; for (GLuint k = 0; k < 6; k++) glVertexAttribPointer(3 + k, 4, GL_FLOAT, 0, sizeof(MeshInst), (void*)(at * sizeof(MeshInst) + k * 16));
    glDrawElementsInstanced(GL_TRIANGLES, mrange[i].count, GL_UNSIGNED_SHORT, (void*)(size_t(mrange[i].first) * 2), GLsizei(lists[i].size())); at += lists[i].size(); }
}

void VfxImpl::drawParticles(int i, const RenderContext& c) {
  Ring& r = ring[i]; bool any = false;
  if (r.dirtyN) { // upload only what was born since the last frame
    glBindBuffer(GL_ARRAY_BUFFER, r.vbo); int n = std::min(r.dirtyN, r.cap), a = std::min(n, r.cap - r.dirtyFrom); glBufferSubData(GL_ARRAY_BUFFER, GLintptr(r.dirtyFrom) * 80, GLsizeiptr(a) * 80, &r.cpu[size_t(r.dirtyFrom)]); if (n > a) glBufferSubData(GL_ARRAY_BUFFER, 0, GLsizeiptr(n - a) * 80, r.cpu.data()); r.dirtyFrom = r.head; r.dirtyN = 0; }
  int blocks = int(r.dead.size());
  for (int b = 0; b < blocks;) { if (r.dead[size_t(b)] <= T) { b++; continue; } int e = b + 1, gap = 0; while (e + gap < blocks && gap < 3) { if (r.dead[size_t(e + gap)] > T) { e += gap + 1; gap = 0; } else gap++; }
    if (!any) { any = true; bindCommon(i ? pGlow : pLit, c); glBindVertexArray(r.vao); glBindBuffer(GL_ARRAY_BUFFER, r.vbo); } particleAttribs(size_t(b) * 128 * 80); glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, (e - b) * 128); b = e; }
  if (!now[i].empty()) { bindCommon(i ? pGlow : pLit, c); glBindVertexArray(nowVao); glBindBuffer(GL_ARRAY_BUFFER, nowVbo); glBufferData(GL_ARRAY_BUFFER, SPRITES * 80, nullptr, GL_DYNAMIC_DRAW); int n = std::min(int(now[i].size()), SPRITES); glBufferSubData(GL_ARRAY_BUFFER, 0, GLsizeiptr(n) * 80, now[i].data()); glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, n); }
}

void VfxImpl::drawFlatDecals(const RenderContext& c, bool danger) {
  bindCommon(pDecalFlat, c); glBindVertexArray(bFlat.vao); glBindBuffer(GL_ARRAY_BUFFER, bFlat.vbo); const World* w = c.frame->world; int fresh = 5;  // ground probes per frame are budgeted; late patches start flat and conform on the next frames
  for (const DecalInst& d : decalNow) {
    if ((d.ex[0] > 1.5f) != danger) continue;
    int s = int(d.prm[0] + .5f); bool line = s == DS_LINE || s == DS_VINES || s == DS_GASH || s == DS_MOLTENLINE; float hx = d.hx * 1.08f + .25f, hz = line ? d.hz * 1.08f + .25f : hx;
    // Patches are world space and shared between frames: snap the centre so moving effects reuse them.
    float snap = hx > 3 ? 1.f : .25f, yaw = line ? d.yaw : 0; Vec3 ctr{std::round(d.pos.x / snap) * snap, d.pos.y, std::round(d.pos.z / snap) * snap}; if (line) ctr = d.pos; else { hx += snap * .6f; hz = hx; }
    auto qz = [](float v) { return u32(i32(std::floor(v * 8 + .5f))); }; u32 key = hash32(qz(ctr.x) * 73856093u ^ qz(ctr.z) * 19349663u ^ qz(hx) * 83492791u ^ qz(hz) * 2971215073u ^ qz(yaw)) | 1u; FlatPatch& f = flat[key % 40u];
    if (f.key != key || T - f.t > .8f || T < f.t) { if (f.key == key && T - f.t < 2 && T >= f.t && fresh <= 0) goto draw; { bool probe = fresh-- > 0 && w; f.key = key; f.t = probe ? T : T - .81f; float cs = std::cos(yaw), sn = std::sin(yaw);
      for (int j = 0; j < FLAT_N; j++) for (int i = 0; i < FLAT_N; i++) { float lx = (float(i) / (FLAT_N - 1) * 2 - 1) * hx, lz = (float(j) / (FLAT_N - 1) * 2 - 1) * hz; Vec3 p{ctr.x + lx * cs - lz * sn, d.pos.y, ctr.z + lx * sn + lz * cs}; if (probe) { float y = w->groundY(p.x, p.z, d.pos.y + 1.6f); if (y > d.pos.y - d.down) p.y = y; } p.y += .07f; f.v[j * FLAT_N + i] = p; } } }
  draw:
    glBufferData(GL_ARRAY_BUFFER, sizeof f.v, f.v, GL_STREAM_DRAW); const float* a = &d.pos.x; for (GLuint i = 0; i < 6; i++) glVertexAttrib4fv(i, a + i * 4); glDrawElements(GL_TRIANGLES, (FLAT_N - 1) * (FLAT_N - 1) * 6, GL_UNSIGNED_SHORT, nullptr);
  }
}
void VfxImpl::drawDecals(const RenderContext& c, bool danger) {
  if (decalNow.empty()) return;
  if (!c.sceneDepthTex) { drawFlatDecals(c, danger); return; }
  static std::vector<DecalInst> pick; pick.clear(); for (const DecalInst& d : decalNow) if ((d.ex[0] > 1.5f) == danger) pick.push_back(d); if (pick.empty()) return;
  bindCommon(pDecal, c); glBindVertexArray(bDecal.vao); stream(bDecal, pick.data(), pick.size() * sizeof(DecalInst));
  // Back faces with no depth test: every covered pixel is shaded once, camera inside the box or not.
  glDisable(GL_DEPTH_TEST); glEnable(GL_CULL_FACE); glCullFace(GL_FRONT); glDrawArraysInstanced(GL_TRIANGLES, 0, 36, GLsizei(pick.size())); glCullFace(GL_BACK); glDisable(GL_CULL_FACE); glEnable(GL_DEPTH_TEST);
}

void VfxImpl::drawOpaque(const RenderContext& c) {
  GLboolean cull = glIsEnabled(GL_CULL_FACE); glDisable(GL_CULL_FACE); buildClear(); glActiveTexture(GL_TEXTURE3); glBindTexture(GL_TEXTURE_2D, clearTex); glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, CLEAR_W, CLEAR_H, GL_RGBA, GL_UNSIGNED_BYTE, clearPx); bindTextures(c, noise, clearTex);
  // The depth copy may not exist yet, or may be the bound target: never sample it here.
  RenderContext k = c; k.sceneDepthTex = 0; glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, noise); glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, noise); drawMeshes(solid, k, pMesh);
  for (GLenum t : {GL_TEXTURE3, GL_TEXTURE2, GL_TEXTURE1, GL_TEXTURE0}) { glActiveTexture(t); glBindTexture(GL_TEXTURE_2D, 0); }
  glBindVertexArray(0); glBindBuffer(GL_ARRAY_BUFFER, 0); if (cull) glEnable(GL_CULL_FACE);
}
void VfxImpl::drawTransparent(const RenderContext& c) {
  GLboolean cull = glIsEnabled(GL_CULL_FACE), blend = glIsEnabled(GL_BLEND), mask = GL_TRUE; glGetBooleanv(GL_DEPTH_WRITEMASK, &mask);
  glDisable(GL_CULL_FACE); glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA); glDepthMask(GL_FALSE); bindTextures(c, noise, clearTex);
  drawDecals(c, false);
  if (c.sceneColorTex && !distNow.empty()) { static std::vector<float> v; v.clear(); for (const Distort& d : distNow) { float a = d.lens ? 0 : saturate((T - d.t0) / d.life); v.insert(v.end(), {d.pos.x, d.pos.y, d.pos.z, d.radius, a, d.strength, float(d.lens), 0}); }
    bindCommon(pDistort, c); glBindVertexArray(emptyVao); stream(bFlat, v.data(), v.size() * 4); for (GLuint i = 0; i < 2; i++) { glEnableVertexAttribArray(i); glVertexAttribPointer(i, 4, GL_FLOAT, 0, 32, (void*)(size_t(i) * 16)); glVertexAttribDivisor(i, 1); } glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, GLsizei(v.size() / 8)); }
  drawParticles(0, c); drawMeshes(ghost, c, pGhost);
  if (rib.size() > 3) { bindCommon(pRibbon, c); glBindVertexArray(bRibbon.vao); stream(bRibbon, rib.data(), rib.size() * sizeof(RibbonVert)); glDrawArrays(GL_TRIANGLE_STRIP, 0, GLsizei(rib.size())); }
  drawParticles(1, c); drawDecals(c, true);
  for (GLenum t : {GL_TEXTURE3, GL_TEXTURE2, GL_TEXTURE1, GL_TEXTURE0}) { glActiveTexture(t); glBindTexture(GL_TEXTURE_2D, 0); }
  glBindVertexArray(0); glBindBuffer(GL_ARRAY_BUFFER, 0); glDepthMask(mask); if (!blend) glDisable(GL_BLEND); if (cull) glEnable(GL_CULL_FACE);
}
}  // namespace sg
