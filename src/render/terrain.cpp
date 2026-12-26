#include "render/terrain.h"
#include <cstddef>
#include <emscripten.h>

namespace sg {
using namespace gfx;

void Terrain::makeVao(GLuint& vao, GLuint& vbo, GLuint& ibo) {
  glGenVertexArrays(1, &vao); glGenBuffers(1, &vbo); glGenBuffers(1, &ibo); glBindVertexArray(vao); glBindBuffer(GL_ARRAY_BUFFER, vbo); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo);
  const GLsizei S = sizeof(TerrainVertex); glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, S, nullptr);
  glEnableVertexAttribArray(1); glVertexAttribPointer(1, 4, GL_BYTE, GL_TRUE, S, (void*)offsetof(TerrainVertex, n));
  glEnableVertexAttribArray(2); glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, S, (void*)offsetof(TerrainVertex, w0));
  glEnableVertexAttribArray(3); glVertexAttribPointer(3, 4, GL_UNSIGNED_BYTE, GL_TRUE, S, (void*)offsetof(TerrainVertex, w1)); glBindVertexArray(0);
}
void Terrain::init(Quality q) {
  int want = q == Q_ULTRA ? 6 : q == Q_HIGH ? 4 : q == Q_MEDIUM ? 2 : 0; if (want != tuftsPerCell_) { tuftsPerCell_ = want; for (Chunk& c : chunks_) c.dirty = true; fresh_ = true; }
  // One tuft: blades fanned round the root. x = side, y = height 0..1, z = blade number.
  const int blades = q >= Q_HIGH ? 7 : 5; static float bv[7 * 5 * 3]; static u16 bi[7 * 9]; int nv = 0, ni = 0;
  for (int b = 0; b < blades; b++) { int o = nv / 3; const float pts[5][2] = {{-1, 0}, {1, 0}, {-.72f, .5f}, {.72f, .5f}, {0, 1}}; for (auto& p : pts) { bv[nv++] = p[0]; bv[nv++] = p[1]; bv[nv++] = float(b); } for (int k : {0, 1, 2, 2, 1, 3, 2, 3, 4}) bi[ni++] = u16(o + k); }
  tuftIndices_ = ni; glGenBuffers(1, &tuftVbo_); glBindVertexArray(0); glBindBuffer(GL_ARRAY_BUFFER, tuftVbo_); glBufferData(GL_ARRAY_BUFFER, nv * 4, bv, GL_STATIC_DRAW);
  glGenBuffers(1, &tuftIbo_); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, tuftIbo_); glBufferData(GL_ELEMENT_ARRAY_BUFFER, ni * 2, bi, GL_STATIC_DRAW);
  for (Slab& s : slabs_) {
    makeVao(s.vao, s.vbo, s.ibo); glGenVertexArrays(1, &s.tvao); glGenBuffers(1, &s.tvbo); glBindVertexArray(s.tvao); const GLsizei S = sizeof(TuftInstance);
    glBindBuffer(GL_ARRAY_BUFFER, tuftVbo_); glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 12, nullptr); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, tuftIbo_);
    glBindBuffer(GL_ARRAY_BUFFER, s.tvbo); glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, S, nullptr); glVertexAttribDivisor(1, 1);
    glEnableVertexAttribArray(2); glVertexAttribPointer(2, 4, GL_BYTE, GL_TRUE, S, (void*)offsetof(TuftInstance, n)); glVertexAttribDivisor(2, 1);
    glEnableVertexAttribArray(3); glVertexAttribPointer(3, 4, GL_UNSIGNED_BYTE, GL_FALSE, S, (void*)offsetof(TuftInstance, misc)); glVertexAttribDivisor(3, 1); glBindVertexArray(0); s.stale = true;
  }
  if (!sceneryBuilt_) { buildScenery(); sceneryBuilt_ = true; }
  for (Mesh& m : far_) uploadMesh(m);
}
void Terrain::destroy(bool lost) {
  auto del = [&](GLuint& vao, GLuint& a, GLuint& b) { if (lost) { vao = a = b = 0; } else { deleteVao(vao); deleteBuf(a); deleteBuf(b); } }; GLuint none = 0;
  for (Slab& s : slabs_) { del(s.vao, s.vbo, s.ibo); del(s.tvao, s.tvbo, none); } for (Mesh& m : far_) del(m.vao, m.vbo, m.ibo); GLuint v = 0; del(v, tuftVbo_, tuftIbo_);
}
void Terrain::reset() { for (Chunk& c : chunks_) { c.v.clear(); c.i.clear(); c.t.clear(); c.dirty = true; c.age = 0; } for (Slab& s : slabs_) { s.indices = s.tufts = 0; s.stale = true; } fresh_ = true; }

void Terrain::update(World& w, Vec3 eye, float budget, Renderer::Stats& st) {
  for (u32 c : w.dirtyChunks()) if (c < u32(NUM_CHUNKS)) chunks_[c].dirty = true; w.dirtyChunks().clear();
  struct Job { float key; int c; }; static Job jobs[NUM_CHUNKS]; int n = 0;
  for (int i = 0; i < NUM_CHUNKS; i++) if (chunks_[i].dirty) {
    int cx = i % CNX, cz = i / CNX % CNZ, cy = i / (CNX * CNZ); Vec3 c = GRID_ORIGIN + Vec3{cx + .5f, cy + .5f, cz + .5f} * (CHUNK * CELL); if (chunks_[i].age < 255) chunks_[i].age++;
    jobs[n++] = {distance(c, eye) / float(1 + chunks_[i].age), i};   // nearest first, but nobody starves
  }
  if (!n) { st.chunksMeshed = 0; st.meshMs = 0; return; }
  std::sort(jobs, jobs + n, [](const Job& a, const Job& b) { return a.key < b.key; });
  GridView g{w.densityGrid(), w.materialGrid(), w.heatGrid(), GNX, GNY, GNZ}; MeshOptions o; o.origin = GRID_ORIGIN; o.cell = CELL; o.rugged = .42f; o.tuftsPerCell = tuftsPerCell_;
  double t0 = emscripten_get_now(); int k = 0;
  for (; k < n; k++) {
    if (!fresh_ && (k & 3) == 3 && emscripten_get_now() - t0 > budget) break;
    int i = jobs[k].c, cx = i % CNX; Chunk& c = chunks_[i]; bool had = !c.i.empty(); c.v.clear(); c.i.clear(); c.t.clear();
    meshCells(g, cx, i / (CNX * CNZ), i / CNX % CNZ, o, c.v, c.i, tuftsPerCell_ ? &c.t : nullptr); c.dirty = false; c.age = 0; if (had || !c.i.empty()) slabs_[cx / 2].stale = true;
  }
  fresh_ = false; for (int i = 0; i < SLABS; i++) if (slabs_[i].stale) upload(i);
  st.chunksMeshed = k; st.meshMs = float(emscripten_get_now() - t0);
}
void Terrain::upload(int si) {
  Slab& s = slabs_[si]; packV_.clear(); packI_.clear(); packT_.clear(); s.lo = {1e9f, 1e9f, 1e9f}; s.hi = {-1e9f, -1e9f, -1e9f};
  for (int cy = 0; cy < CNY; cy++) for (int cz = 0; cz < CNZ; cz++) for (int cx = si * 2; cx < si * 2 + 2; cx++) {
    const Chunk& c = chunks_[chunkIndex(cx, cy, cz)]; if (c.i.empty() || packV_.size() + c.v.size() > 65535) continue;
    u16 b = u16(packV_.size()); packV_.insert(packV_.end(), c.v.begin(), c.v.end()); size_t at = packI_.size(); packI_.resize(at + c.i.size()); for (size_t q = 0; q < c.i.size(); q++) packI_[at + q] = u16(c.i[q] + b);
    packT_.insert(packT_.end(), c.t.begin(), c.t.end());
    for (const TerrainVertex& v : c.v) { s.lo = {std::min(s.lo.x, v.pos.x), std::min(s.lo.y, v.pos.y), std::min(s.lo.z, v.pos.z)}; s.hi = {std::max(s.hi.x, v.pos.x), std::max(s.hi.y, v.pos.y), std::max(s.hi.z, v.pos.z)}; }
  }
  glBindVertexArray(0); glBindBuffer(GL_ARRAY_BUFFER, s.vbo); glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(packV_.size() * sizeof(TerrainVertex)), packV_.data(), GL_DYNAMIC_DRAW);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, s.ibo); glBufferData(GL_ELEMENT_ARRAY_BUFFER, GLsizeiptr(packI_.size() * 2), packI_.data(), GL_DYNAMIC_DRAW);
  if (tuftsPerCell_) { glBindBuffer(GL_ARRAY_BUFFER, s.tvbo); glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(packT_.size() * sizeof(TuftInstance)), packT_.data(), GL_DYNAMIC_DRAW); }
  s.indices = int(packI_.size()); s.tufts = int(packT_.size()); s.stale = false;
}
void Terrain::drawGround(Program& p, const Frustum& f, Renderer::Stats& st) {
  static const Mat4 I; p.set("uModel", I); p.set("uTexScale", 1.f);
  for (Slab& s : slabs_) if (s.indices && f.box(s.lo, s.hi)) { glBindVertexArray(s.vao); glDrawElements(GL_TRIANGLES, s.indices, GL_UNSIGNED_SHORT, nullptr); st.drawCalls++; st.triangles += s.indices / 3; }
}
void Terrain::drawGrass(Program& p, const Frustum& f, Vec3 eye, float range, Renderer::Stats& st) {
  if (!tuftsPerCell_) return; p.set("uRange", range); glDisable(GL_CULL_FACE);
  for (Slab& s : slabs_) if (s.tufts && f.box(s.lo, s.hi + Vec3{0, 1, 0})) {
    float dx = std::max({s.lo.x - eye.x, 0.f, eye.x - s.hi.x}); if (dx > range) continue;
    glBindVertexArray(s.tvao); glDrawElementsInstanced(GL_TRIANGLES, tuftIndices_, GL_UNSIGNED_SHORT, nullptr, s.tufts); st.drawCalls++; st.triangles += tuftIndices_ / 3 * s.tufts;
  }
  glEnable(GL_CULL_FACE);
}

// ---------- Far scenery: floating islands and the colossal broken ring the arena is named after ----------
void Terrain::uploadMesh(Mesh& m) {
  makeVao(m.vao, m.vbo, m.ibo); glBindBuffer(GL_ARRAY_BUFFER, m.vbo); glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(m.v.size() * sizeof(TerrainVertex)), m.v.data(), GL_STATIC_DRAW);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m.ibo); glBufferData(GL_ELEMENT_ARRAY_BUFFER, GLsizeiptr(m.i.size() * 2), m.i.data(), GL_STATIC_DRAW); m.indices = int(m.i.size());
}
void Terrain::buildScenery() {
  std::vector<u8> den, mat;
  auto build = [&](Mesh& m, int nx, int ny, int nz, auto field) {
    den.assign(size_t(nx) * ny * nz, 0); mat.assign(den.size(), MT_ROCK); Vec3 c{nx * .5f, ny * .5f, nz * .5f}; m.radius = length(c);
    for (int y = 1; y < ny - 1; y++) for (int z = 1; z < nz - 1; z++) for (int x = 1; x < nx - 1; x++) { u8 mt = MT_ROCK; float d = field(Vec3{float(x), float(y), float(z)} - c, mt); size_t i = size_t(x + nx * (z + nz * y)); den[i] = u8(clamp(128 + d * 42, 0.f, 255.f)); mat[i] = mt; }
    GridView g{den.data(), mat.data(), nullptr, nx, ny, nz}; MeshOptions o; o.origin = -c; o.rugged = .5f; m.v.clear(); m.i.clear();
    for (int a = 0; a * 10 < ny; a++) for (int b = 0; b * 10 < nz; b++) for (int e = 0; e * 10 < nx; e++) meshCells(g, e, a, b, o, m.v, m.i, nullptr);
  };
  for (int k = 0; k < 3; k++) build(far_[k], 40, 40, 40, [k](Vec3 p, u8& mt) {
    float r = std::sqrt(p.x * p.x * (k == 1 ? .55f : 1.f) + p.z * p.z), a = std::atan2(p.z, p.x), n = valueNoise(p * .16f, u32(40 + k)) - .5f, n2 = valueNoise(p * .42f, u32(50 + k)) - .5f, lobes = 1.6f * std::sin(a * 3 + float(k) * 2) + 1.2f * std::sin(a * 5 + float(k));
    float top = 5.f + 5.f * n + (k == 2 ? 7.f * smoothstep(8, 1, length(Vec3{p.x - 4, 0, p.z + 2})) : 2.5f * smoothstep(9, 3, r)), h = top - p.y, R = 14.5f + lobes + 5 * n;
    float side = R - std::pow(std::max(0.f, h), .85f) * (.62f + .45f * valueNoise({p.x * .22f, 0, p.z * .22f}, 9)) - r; mt = h < 1.3f ? MT_GRASS : h < 2.6f ? MT_DIRT : MT_ROCK; return std::min(h, side * .8f) + n2 * 1.4f; });
  auto ring = [](Vec3 p, u8& mt, float gapA, float gapB) {
    float r = std::sqrt(p.x * p.x + p.y * p.y), a = std::atan2(p.y, p.x), R = 28; float seg = std::fabs(std::fmod(a + 20.f, .2617994f) - .1309f) * R;    // 24 voussoirs
    float half = 3.6f + (std::fmod(std::floor((a + 20.f) / .2617994f), 3.f) < .5f ? 1.1f : 0.f); float dr = std::fabs(r - R) - half, dz = std::fabs(p.z) - 3.f, d = std::max(dr, dz); d = std::max(d, .55f - seg - .0f > 0 ? (.55f - seg) * .55f + std::max(dr, dz) + .35f : d);
    float band = std::max(std::fabs(r - R - 1.2f) - .5f, std::fabs(std::fabs(p.z) - 3.4f) - .7f); d = std::min(d, band); auto gap = [&](float c, float w) { return (w - std::fabs(wrapAngle(a - c))) * R * .5f + (valueNoise(p * .35f, 5) - .5f) * 5; };
    d = std::max(d, std::max(gap(gapA, .30f), gap(gapB, .16f))); mt = band < .2f ? MT_CRYSTAL : MT_ROCK; return -(d + (valueNoise(p * .45f, 6) - .5f) * .45f); };
  build(far_[3], 70, 70, 12, [ring](Vec3 p, u8& mt) { return ring(p, mt, .95f, 3.9f); });
  build(far_[4], 24, 24, 24, [](Vec3 p, u8& mt) { float n = valueNoise(p * .2f, 71) - .5f; mt = MT_CRYSTAL; float a = std::fabs(p.x) + std::fabs(p.z) * 1.2f + std::fabs(p.y) * .42f; return 4.2f + 3 * n - a * .8f; });  // Ascension shard
  build(far_[5], 40, 30, 40, [](Vec3 p, u8& mt) { float r = std::sqrt(p.x * p.x + p.z * p.z), h = 9 - p.y, a = std::atan2(p.z, p.x), step = h < 2.2f ? 12.5f : h < 4.6f ? 15.f : 15.f - (h - 4.6f) * .85f + 3.2f * (valueNoise(p * .4f, 91) - .5f); float notch = h > 2.2f && h < 4.6f && std::fabs(std::fmod(a + 20.f, PI / 6) - PI / 12) < .05f ? .8f : 0.f; mt = r > 9.6f && r < 11.f && h < 1.2f ? MT_CRYSTAL : MT_ROCK; return std::min(h, step - notch - r); });
}
void Terrain::drawDais(Program& p, Vec3 feet, Renderer::Stats& st) {
  const float s = .125f; const Mesh& m = far_[5]; p.set("uModel", trs(feet - Vec3{0, 9 * s, 0}, {}, {s, s, s})); p.set("uTexScale", .24f); glBindVertexArray(m.vao); glDrawElements(GL_TRIANGLES, m.indices, GL_UNSIGNED_SHORT, nullptr); st.drawCalls++; st.triangles += m.indices / 3;
}
void Terrain::drawScenery(Program& p, const Frustum& f, Vec3 eye, float time, const float ep[4], int budget, Renderer::Stats& st) {
  struct Place { u8 mesh; Vec3 pos; float scale, yaw, bob; };
  static const Place L[] = {
    {3, {205, 26, 6}, 2.1f, PI / 2, .3f}, {3, {-205, 26, -6}, 2.1f, -PI / 2, .3f},
    {2, {138, 2, 74}, 1.5f, .4f, 1.1f}, {0, {-128, -8, -82}, 1.6f, 2.f, 1.3f}, {1, {44, -16, -96}, 1.3f, 1.f, .9f}, {0, {-40, 0, 104}, 1.4f, 3.f, 1.f}, {2, {-140, 14, 72}, 2.2f, 5.f, 1.4f}, {1, {132, -14, -74}, 1.8f, .2f, 1.2f},
    {0, {70, 22, 118}, 1.7f, 1.4f, 1.2f}, {2, {-64, 18, -122}, 2.0f, 4.f, 1.f}, {1, {10, 34, -168}, 2.8f, 2.7f, 1.6f}, {0, {-8, 26, 176}, 3.0f, .8f, 1.6f}, {2, {176, 40, -140}, 2.6f, 3.3f, 1.8f}, {0, {-186, 44, 138}, 2.4f, 5.5f, 1.8f},
    {1, {96, -26, 40}, .55f, 2.2f, .7f}, {0, {-92, -24, -40}, .5f, 1.2f, .7f}, {0, {24, -24, 44}, .42f, .2f, .6f}, {2, {-22, -26, -44}, .45f, 4.4f, .6f}};
  int n = std::min(budget, int(sizeof L / sizeof *L));
  for (int i = 0; i < n; i++) {
    const Place& q = L[i]; Vec3 pos = q.pos + Vec3{0, std::sin(time * .11f + float(i) * 1.7f) * q.bob * 1.4f, 0}; int mesh = q.mesh; Quat r = quatYaw(q.yaw); float s = q.scale;
    if (mesh == 3) r = r * quatAxisAngle({0, 0, 1}, .1f + .012f * time * (i ? 1 : -1)); else if (ep[3] > .5f && (i & 1)) { mesh = 4; s *= 1.5f; r = r * quatAxisAngle({0, 0, 1}, .5f * std::sin(float(i) * 3)); }
    const Mesh& m = far_[mesh]; if (!f.sphere(pos, m.radius * s)) continue; (void)eye;
    p.set("uModel", trs(pos, r, {s, s, s})); p.set("uTexScale", std::max(1.01f, std::sqrt(s) * .8f)); glBindVertexArray(m.vao); glDrawElements(GL_TRIANGLES, m.indices, GL_UNSIGNED_SHORT, nullptr); st.drawCalls++; st.triangles += m.indices / 3;
  }
}

// ---------- Shaders ----------
const char* Terrain::kVs = R"(
layout(location=0) in vec3 aPos; layout(location=1) in vec4 aN; layout(location=2) in vec4 aW0; layout(location=3) in vec4 aW1;
uniform mat4 uModel; uniform float uTexScale; out vec3 vP; out vec3 vT; out vec4 vN; out vec4 vW0; out vec4 vW1;
void main() { vec4 p = uModel * vec4(aPos, 1.); vP = p.xyz; vT = aPos * uTexScale; vN = vec4(mat3(uModel) * aN.xyz, aN.w); vW0 = aW0; vW1 = aW1; gl_Position = uVP * p; }
)";
const char* Terrain::kDepthVs = R"(
layout(location=0) in vec3 aPos; uniform mat4 uModel; uniform mat4 uLight; void main() { gl_Position = uLight * (uModel * vec4(aPos, 1.)); }
)";
const char* Terrain::kDepthFs = "void main() {}\n";
const char* Terrain::kFs = R"(
in vec3 vP; in vec3 vT; in vec4 vN; in vec4 vW0; in vec4 vW1; layout(location=0) out vec4 oCol; uniform highp float uTexScale;
const float SCALE[7] = float[7](.30, .27, .19, .17, .24, .15, .24);
void main() {
  vec3 n = normalize(vN.xyz), v = normalize(uCam.xyz - vP); float ao = vN.w, heat = vW1.w;
  vec3 dx = dFdx(vT), dy = dFdy(vT), bw = triWeights(n);
  vec4 m0 = texture(uNoise, vT.xz * .013 + vT.y * .004), m1 = texture(uNoise, vT.xz * .071 + vT.yy * .05); float macro = m0.r * .65 + m1.g * .35;
  float w[7]; w[0] = vW0.x; w[1] = vW0.y; w[2] = vW0.z; w[3] = vW0.w; w[4] = vW1.x; w[5] = vW1.y; w[6] = vW1.z;
  // Turf slides off slopes into soil, soil into rock.
  float flat_ = smoothstep(.62, .80, n.y + (m1.g - .5) * .35), keep = w[0] * flat_, soil = w[0] - keep, steep = smoothstep(.62, .25, n.y); w[0] = keep; w[1] += soil * (1. - steep); w[2] += soil * steep;
  float sl = smoothstep(.45, .15, n.y) * .8; w[2] += (w[1] + w[6]) * sl; w[1] *= 1. - sl; w[6] *= 1. - sl;
  int a = 0, b = 0; float wa = -1., wb = -1.; for (int i = 0; i < 7; i++) { if (w[i] > wa) { b = a; wb = wa; a = i; wa = w[i]; } else if (w[i] > wb) { b = i; wb = w[i]; } }
  Mat A = triplanar(float(a), vT * SCALE[a], n, dx * SCALE[a], dy * SCALE[a], bw); float ka = 1., kb = 0.; Mat B = A;
  if (wb > .04) { B = triplanar(float(b), vT * SCALE[b], n, dx * SCALE[b], dy * SCALE[b], bw); float ha = A.h * .6 + wa * 1.4, hb = B.h * .6 + wb * 1.4, top = max(ha, hb) - .22; ka = max(ha - top, 0.); kb = max(hb - top, 0.); float s = ka + kb; ka /= s; kb /= s; }
  else b = a;
  Surf s; s.p = vP; s.metal = 0.; s.thin = 0.; s.emi = vec3(0.); s.alb = A.alb * ka + B.alb * kb; s.rough = A.rough * ka + B.rough * kb; s.n = normalize(A.n * ka + B.n * kb);
  float h = A.h * ka + B.h * kb, k[7]; for (int i = 0; i < 7; i++) k[i] = 0.; k[a] += ka; k[b] += kb;
  s.ao = ao * mix(.62, 1., sat(h * 1.5)); s.alb *= .72 + .56 * macro;
  // Turf: epoch tint, sunlit tips, a dark skirt where it meets soil.
  if (k[0] > 0.) { vec3 g = mix(s.alb, vec3(lum(s.alb)) * uGrass.rgb * 2.2, uGrass.w); g *= mix(vec3(.80, .92, .75), vec3(1.22, 1.08, .82), smoothstep(.35, .65, m0.g)); s.alb = mix(s.alb, g, k[0]); s.thin = .35 * k[0]; }
  // Rock: sediment bands that wander with the cliff, tinted by epoch.
  float rk = k[2] + k[1] * .35; if (rk > 0.) {
    float band = texture(uNoise, vec2(vT.y * .055 + m1.r * .035, .37)).r, fine = texture(uNoise, vec2(vT.y * .31 + m1.g * .05, .71)).g;
    vec3 tint = mix(vec3(.74, .78, .92), vec3(1.30, 1.00, .72), smoothstep(.38, .62, band)) * mix(.88, 1.10, smoothstep(.36, .6, fine));
    tint *= uEpoch.x + uEpoch.y * vec3(1.12, .84, .64) + uEpoch.z * vec3(.42, .34, .33) + uEpoch.w * vec3(.44, .38, .74); s.alb *= mix(vec3(1.), tint, rk * (1. - .6 * flat_)); }
  float pulse = .75 + .25 * sin(uCam.w * 1.3 + m0.b * 14.), vein = smoothstep(.46, .60, m0.r);
  if (k[3] > 0.) { float c = (a == 3 ? A.mask * ka : 0.) + (b == 3 && b != a ? B.mask * kb : 0.); s.emi += molten(sat(c * c * (.25 + .75 * vein)) * .8) * uHot.w * pulse * k[3]; }
  float split = uEpoch.y + uMisc.x * 2.5 * step(uTexScale, 1.); if (split > .01 && k[3] < .5) { float c = textureGrad(uMatB, vec3(vT.xz * .11, 3.), dx.xz * .11, dy.xz * .11).w; float g = c * c * smoothstep(.53 - .10 * uMisc.x, .64, m0.r) * bw.y * step(.2, n.y); s.alb *= 1. - g * .8; s.emi += molten(g * .75) * uHot.w * split * pulse; }
  float gl = k[4] + k[5]; if (gl > 0.) {   // Crystal and void glass: light held under the surface
    s.alb *= mix(1., .34, k[4]);
    vec3 rd = refract(-v, s.n, .66); vec2 q = vT.xz + rd.xz / (abs(rd.y) + .3) * 1.7; vec4 in1 = texture(uNoise, q * .045 + uCam.w * .004), in2 = texture(uNoise, q * .16 - uCam.w * .006);
    float fr = pow5(1. - sat(dot(s.n, v))), mask = (a == 4 || a == 5 ? A.mask * ka : 0.) + ((b == 4 || b == 5) && b != a ? B.mask * kb : 0.); vec3 lit = mix(vec3(.85, .12, .95), vec3(.15, .55, 1.25), smoothstep(.40, .60, in1.g));
    s.emi += lit * (pow(sat(in1.r * 1.5 - .42), 3.) * 1.1 + pow(sat(in2.r * 1.5 - .5), 3.) * .7) * mix(.55, .5, k[4]) * gl + lit * mask * mask * (1.1 * pulse) * gl + lit * fr * .25 * gl; s.metal = .0; }
  if (heat > .004) {   // Scorch first, then crust splitting over molten ground
    float cr = textureGrad(uMatB, vec3(vT.xz * .16 + vT.y * .05, 3.), dx.xz * .16, dy.xz * .16).w, x = heat * heat, pool = sat(heat * 1.1 - .62 + (.62 - ao) * .5 + (m1.r - .5) * 2.2 + (texture(uNoise, vT.xz * .21 + vT.y * .1).b - .6) * .8); s.alb *= mix(1., .16, smoothstep(.0, .30, heat)); s.rough = mix(s.rough, .5, heat);
    s.emi += (molten(sat(cr * (.2 + x * .7))) * .7 + molten(sat(pool * (1.2 - .5 * h))) * .50) * smoothstep(.03, .5, heat); }
  s.rough = clamp(s.rough, .06, 1.);
  oCol = vec4(fogged(shade(s), vP), 1.);
}
)";
const char* Terrain::kGrassVs = R"(
layout(location=0) in vec3 aV; layout(location=1) in vec3 aPos; layout(location=2) in vec4 aN; layout(location=3) in vec4 aM;
uniform float uRange; uniform sampler2D uNoise; out vec3 vP; out vec3 vN; out vec4 vC; out float vH; flat out float vKind;
void main() {
  float seed = aN.w * 97.3, d = distance(uCam.xyz, aPos), keep = 1. - smoothstep(uRange * .35, uRange, d); vKind = aM.y;
  if (hash1(seed + aM.z) > keep + .02) { gl_Position = vec4(2., 2., 2., 1.); vP = aPos; vN = vec3(0., 1., 0.); vC = vec4(0.); vH = 0.; return; }
  vec3 n = normalize(aN.xyz); float b = aV.z, r1 = hash1(seed + b * 7.1), r2 = hash1(seed * 1.7 + b * 3.3), ang = r1 * 6.283 + b * 2.4, size = aM.x / 255.; vec2 dir = vec2(cos(ang), sin(ang));
  float tall = (.16 + .38 * size) * (.65 + .6 * r2), wide = .016 + .012 * r2, lean = .28 + .5 * r1; if (vKind == 1.) { tall *= .85; wide *= .7; lean *= 1.4; } if (vKind == 2.) { tall = (.15 + .5 * r2) * (.6 + size); wide = .06 + .05 * r1; lean = .35 * r1; }
  wide *= 1. + d * .035; float t = aV.y; vec2 root = dir * (.05 + .16 * r2); vec3 p = aPos; p.xz += root; p.y -= (n.x * root.x + n.z * root.y) / n.y;
  float gust = texture(uNoise, p.xz * .018 - uCam.w * vec2(.05, .03)).r - .42; vec2 wind = vec2(.85, .5) * (gust * 1.1 + .10 * sin(uCam.w * 3.1 + seed)) * uSunCol.w; if (vKind == 2.) wind = vec2(0.);
  vec2 away = aPos.xz - uFocus.xz; float push = sat(1. - length(away) / 1.1) * step(abs(aPos.y - uFocus.y), 1.); wind += normalize(away + .001) * push * 1.3;
  vec2 bend = (dir * lean + wind) * t * t * tall; p.xz += bend; p.y += tall * t * (1. - .28 * dot(bend, bend) / (tall * tall)) * (1. - .5 * push);
  vec3 side = vec3(-dir.y, 0., dir.x); vec3 toCam = normalize(uCam.xyz - p); side = normalize(mix(side, normalize(cross(vec3(0., 1., 0.), toCam)), .6)); p += side * aV.x * wide * (vKind == 2. ? 1. - t : 1.);
  vP = p; vN = normalize(n * 1.6 + vec3(dir.x, 0., dir.y) * .45 + side * aV.x * .5); vH = t; vC = vec4(aM.z / 255., r2, aM.w / 255., size); gl_Position = uVP * vec4(p, 1.);
}
)";
const char* Terrain::kGrassFs = R"(
in vec3 vP; in vec3 vN; in vec4 vC; in float vH; flat in float vKind; layout(location=0) out vec4 oCol;
void main() {
  Surf s; s.p = vP; s.n = normalize(vN); s.metal = 0.; s.rough = .85; s.emi = vec3(0.); s.ao = vC.z * mix(.30, .92, vH); s.thin = .55 * vH;
  if (vKind == 2.) { s.alb = vec3(.32, .14, .6); s.rough = .12; s.thin = 0.; s.emi = mix(vec3(.9, .15, 1.1), vec3(.2, .7, 1.6), vC.x) * (.15 + vH * vH * 1.4); s.n = normalize(vN + .4 * cross(dFdx(vP), dFdy(vP)) / (length(cross(dFdx(vP), dFdy(vP))) + 1e-6)); }
  else {
    float m = texture(uNoise, vP.xz * .013).g; vec3 root = vec3(.030, .068, .012), tip = mix(vec3(.125, .245, .035), vec3(.270, .310, .060), vC.x * .8); s.alb = mix(root, tip, vH * vH * .7 + vH * .3) * mix(vec3(.80, .92, .75), vec3(1.22, 1.08, .82), smoothstep(.35, .65, m));
    s.alb = mix(s.alb, vec3(lum(s.alb)) * uGrass.rgb * 2.2, uGrass.w);
    // One tuft in twenty flowers.
    if (vKind == 0. && vC.x > .955 && vC.y > .5) s.alb = mix(s.alb, vC.x > .975 ? vec3(.85, .62, .95) : vec3(1., .82, .28), smoothstep(.62, .8, vH) * (1. - uGrass.w));
  }
  oCol = vec4(fogged(shade(s), vP), 1.);
}
)";
}  // namespace sg
