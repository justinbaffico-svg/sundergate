// Frame orchestration: quality tiers, shadows, the shared uniform block, pass order, dynamic resolution, context loss.
#include "render/renderer.h"
#include <cstdio>
#include <cstring>
#include <emscripten.h>
#include <emscripten/html5.h>
#include "render/actors.h"
#include "render/atmosphere.h"
#include "render/blocks.h"
#include "render/glsl.h"
#include "render/materials.h"
#include "render/post.h"
#include "render/terrain.h"
#include "render/vfx.h"

namespace sg {
using namespace gfx;
namespace {
struct Tier { int texture, cascades, shadowRes; float cascadeR[3]; float scale, minScale; int maxPixels; int lights, scenery; float grass; float meshMs; };
const Tier kTiers[4] = {
  {256, 1, 1024, {30, 0, 0}, .85f, .45f, 560000, 4, 7, 0, 1.6f},
  {512, 2, 1536, {15, 62, 0}, .9f, .5f, 1500000, 8, 12, 34, 2.2f},
  {512, 3, 2048, {13, 38, 105}, 1.f, .6f, 3400000, 16, 18, 52, 3.f},
  {1024, 3, 3072, {13, 38, 110}, 1.f, .7f, 6000000, 16, 18, 74, 4.f}};
struct FrameUbo {   // std140, mirrors glsl::kFrame
  Mat4 vp, view, invVp, shadow[3]; Vec4 cam, sun, sunCol, ambUp, ambHz, ambDn, fogCol, fogSun, fogLow, texel, epoch, misc, screen, focus, grass, hot, lightPos[16], lightCol[16];
};
static_assert(sizeof(FrameUbo) == 6 * 64 + (16 + 32) * 16);
Vec4 v4(Vec3 v, float w) { return {v.x, v.y, v.z, w}; }
}  // namespace

struct Renderer::Impl {
  Quality q = Q_HIGH; int w = 1, h = 1; bool lost = false, ok = false, needVfxInit = false;
  MaterialLibrary mats; Terrain terrain; Blocks blocks; Actors actors; Atmosphere air; Post post;
  Program ground, groundZ, block, blockZ, leaf, leafZ, grass, actor, actorZ, ghost, hull, sky; GLuint ubo = 0, shadowTex = 0, shadowFbo[3] = {}; FrameUbo U; Mat4 lightVp[3]; u32 frame = 0; bool stale = false, farValid = false, showcase = false; Vec3 stage;
  // Dynamic resolution
  float scale = 1, avg = 16.6f, hold = 0, ceiling = 1; float calm = 0;
  GLuint query[4] = {}; int qHead = 0, qTail = 0; bool qOpen = false; float gpuMs = 0;

  bool create(); void destroy(bool contextLost); bool programs(); void lights(const FrameInput& f, const Vfx& vfx); void cascades(const Camera& c, Vec3 sun); void shadowPass(const Frustum& view); void adapt(float dt); void timer(bool begin);
};

bool Renderer::Impl::programs() {
  char def[96], cut[128]; snprintf(def, sizeof def, "#define Q %d\n", int(q)); snprintf(cut, sizeof cut, "#define Q %d\n#define CUT 1\n", int(q)); static std::string lit, surf, base; base = glsl::kFrame; lit = base + glsl::kLighting; surf = lit + glsl::kMaterials; const char *F = base.c_str(), *L = lit.c_str(), *S = surf.c_str();
  ground.begin("terrain", def, F, Terrain::kVs, S, Terrain::kFs); groundZ.begin("terrain depth", def, F, Terrain::kDepthVs, F, Terrain::kDepthFs); grass.begin("grass", def, F, Terrain::kGrassVs, L, Terrain::kGrassFs);
  block.begin("blocks", def, F, Blocks::kVs, S, Blocks::kFs); blockZ.begin("blocks depth", def, F, Blocks::kDepthVs, "", Blocks::kDepthFs); leaf.begin("foliage", cut, F, Blocks::kVs, S, Blocks::kFs); leafZ.begin("foliage depth", cut, F, Blocks::kDepthVs, "", Blocks::kDepthFs);
  actor.begin("actors", def, F, Actors::kVs, S, Actors::kFs); actorZ.begin("actors depth", def, F, Actors::kDepthVs, "", Actors::kDepthFs); ghost.begin("stealth", def, F, Actors::kVs, F, Actors::kGhostFs); hull.begin("outline", def, F, Actors::kHullVs, F, Actors::kHullFs); sky.begin("sky", def, F, Atmosphere::kSkyVs, F, Atmosphere::kSkyFs);
  bool good = true; for (Program* p : {&ground, &groundZ, &grass, &block, &blockZ, &leaf, &leafZ, &actor, &actorZ, &ghost, &hull, &sky}) good &= p->finish(); return good;
}
bool Renderer::Impl::create() {
  detectCaps(); const Tier& t = kTiers[q]; if (!programs()) return false; mats.bake(t.texture); terrain.init(q); blocks.init(q); actors.init(q); if (!post.init(q)) return false;
  glGenBuffers(1, &ubo); glBindBuffer(GL_UNIFORM_BUFFER, ubo); glBufferData(GL_UNIFORM_BUFFER, sizeof(FrameUbo), nullptr, GL_DYNAMIC_DRAW);
  glGenTextures(1, &shadowTex); bindTex(U_SHADOW, GL_TEXTURE_2D_ARRAY, shadowTex); glTexStorage3D(GL_TEXTURE_2D_ARRAY, 1, q == Q_LOW ? GL_DEPTH_COMPONENT16 : GL_DEPTH_COMPONENT24, t.shadowRes, t.shadowRes, t.cascades);
  glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE); glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
  for (int i = 0; i < t.cascades; i++) { glGenFramebuffers(1, &shadowFbo[i]); glBindFramebuffer(GL_FRAMEBUFFER, shadowFbo[i]); glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, shadowTex, 0, i); GLenum none = GL_NONE; glDrawBuffers(1, &none); glReadBuffer(GL_NONE); }
  if (caps().timer) glGenQueries(4, query); qHead = qTail = 0; qOpen = false; glBindFramebuffer(GL_FRAMEBUFFER, 0); scale = ceiling = 1; hold = 1.5f; farValid = false; checkError("create"); return true;
}
void Renderer::Impl::destroy(bool dead) {
  mats.albedo = dead ? 0 : mats.albedo; mats.detail = dead ? 0 : mats.detail; mats.noise = dead ? 0 : mats.noise; mats.destroy(); terrain.destroy(dead); blocks.destroy(dead); actors.destroy(dead); post.destroy(dead); if (dead) { ubo = shadowTex = 0; for (GLuint& f : shadowFbo) f = 0; for (GLuint& x : query) x = 0; invalidateHelpers(); }
  deleteBuf(ubo); deleteTex(shadowTex); for (GLuint& f : shadowFbo) deleteFbo(f); if (query[0]) { glDeleteQueries(4, query); for (GLuint& x : query) x = 0; }
  for (Program* p : {&ground, &groundZ, &grass, &block, &blockZ, &leaf, &leafZ, &actor, &actorZ, &ghost, &hull, &sky}) dead ? p->forget() : p->destroy();
}
void Renderer::Impl::timer(bool begin) {
  if (!caps().timer) return; constexpr GLenum ELAPSED = 0x88BF;
  if (begin) { if (qHead - qTail < 4) { glBeginQuery(ELAPSED, query[qHead & 3]); qOpen = true; } return; } if (qOpen) { glEndQuery(ELAPSED); qOpen = false; qHead++; }
  while (qTail < qHead) { GLuint r = 0; glGetQueryObjectuiv(query[qTail & 3], GL_QUERY_RESULT_AVAILABLE, &r); if (!r) break; glGetQueryObjectuiv(query[qTail & 3], GL_QUERY_RESULT, &r); if (r < 500000000u) gpuMs += (float(r) * 1e-6f - gpuMs) * .1f; qTail++; }
}
/// Lowers internal resolution when frames run long and probes back up when there is headroom, with a growing back-off.
void Renderer::Impl::adapt(float dt) {
  float ms = dt * 1000; if (ms > 90) return; avg += (ms - avg) * .06f; hold -= dt; if (hold > 0) return; const Tier& t = kTiers[q]; float lo = t.minScale / t.scale; bool gpuKnown = caps().timer && gpuMs > 0;
  if (avg > 18.6f && (!gpuKnown || gpuMs > 11.5f) && scale > lo) { ceiling = std::max(lo, scale * .97f); scale = std::max(lo, scale * (avg > 26 ? .78f : .88f)); hold = 1.2f; calm = 0; avg = 16.6f; }
  else if (avg < 17.4f && scale < 1 && (!gpuKnown || gpuMs < 9.5f)) { calm += dt; if (calm > (scale * 1.1f > ceiling ? 14.f : 3.f)) { scale = std::min(1.f, scale * 1.1f); calm = 0; hold = 1.2f; } } else calm = 0;
}
void Renderer::Impl::cascades(const Camera& c, Vec3 sun) {
  const Tier& t = kTiers[q]; Vec3 up = std::fabs(sun.y) > .95f ? Vec3{1, 0, 0} : Vec3{0, 1, 0}; Mat4 bias; for (int i : {0, 5, 10}) bias.m[i] = .5f; for (int i : {12, 13, 14}) bias.m[i] = .5f; Vec3 fw = normalize(Vec3{c.forward.x, c.forward.y * .4f, c.forward.z});
  stale = t.cascades > 1 && farValid && (frame & 1);   // the widest cascade refreshes every other frame and keeps its old matrix in between
  for (int i = 0; i < 3; i++) {
    int k = std::min(i, t.cascades - 1); if (stale && k == t.cascades - 1) continue; float R = t.cascadeR[k], tx = 2 * R / float(t.shadowRes); (&U.texel.x)[i] = tx; Vec3 at = c.pos + fw * (R * .78f); if (c.pos.y < 45) at.y = clamp(at.y, -8.f, 12.f); else at = c.pos + fw * std::min(R * .5f, 6.f);
    // Snap to whole texels in light space so edges never crawl as the camera moves.
    Mat4 v = lookAt({0, 0, 0}, -sun, up); Vec3 l = transformPoint(v, at); l.x = std::floor(l.x / tx) * tx; l.y = std::floor(l.y / tx) * tx; Mat4 p = ortho(l.x - R, l.x + R, l.y - R, l.y + R, -l.z - 110, -l.z + 110); lightVp[i] = p * v; U.shadow[i] = bias * lightVp[i];
  }
  farValid = true; U.texel.w = 1.f / float(t.shadowRes);
}
void Renderer::Impl::shadowPass(const Frustum&) {
  const Tier& t = kTiers[q]; baselineState(); glEnable(GL_POLYGON_OFFSET_FILL); glPolygonOffset(1.6f, 2.5f); Stats scratch;
  for (int i = 0; i < t.cascades; i++) {
    if (stale && i == t.cascades - 1) continue;
    glBindFramebuffer(GL_FRAMEBUFFER, shadowFbo[i]); glViewport(0, 0, t.shadowRes, t.shadowRes); glClear(GL_DEPTH_BUFFER_BIT); Frustum f; f.from(lightVp[i]); const Mat4& m = lightVp[i];
    groundZ.use(); groundZ.set("uLight", m); terrain.drawGround(groundZ, f, scratch); if (showcase) terrain.drawDais(groundZ, stage, scratch); blockZ.use(); blockZ.set("uLight", m); blocks.draw(blockZ, false, nullptr); if (q > Q_LOW || i == 0) { leafZ.use(); leafZ.set("uLight", m); blocks.draw(leafZ, true, nullptr); } actorZ.use(); actorZ.set("uLight", m); actors.draw(actorZ, Actors::SHADOW, nullptr);
  }
  glDisable(GL_POLYGON_OFFSET_FILL);
}
void Renderer::Impl::lights(const FrameInput& f, const Vfx& vfx) {
  struct Pick { float score; const PointLight* l; }; static Pick best[16]; int n = 0, cap = kTiers[q].lights; auto add = [&](const PointLight& l, float bias) {
    float d = distance(l.pos, f.cam.pos), s = l.intensity * (l.color.x + l.color.y + l.color.z) * l.radius / (8 + d) * bias; if (dot(l.pos - f.cam.pos, f.cam.forward) < -l.radius || s < .01f) return; if (n == cap) { if (best[n - 1].score >= s) return; n--; } int i = n++; for (; i > 0 && best[i - 1].score < s; i--) best[i] = best[i - 1]; best[i] = {s, &l}; };
  for (const PointLight& l : vfx.lights()) add(l, 1); for (int i = 0; i < actors.glowCount(); i++) add(actors.glow(i), .4f);
  for (int i = 0; i < n; i++) { U.lightPos[i] = v4(best[i].l->pos, best[i].l->radius); U.lightCol[i] = v4(best[i].l->color * best[i].l->intensity, 0); } U.misc.y = float(n);
}

static EM_BOOL onLost(int, const void*, void* p) { static_cast<Renderer::Impl*>(p)->lost = true; return EM_TRUE; }   // TRUE = preventDefault, so the browser may restore it
static EM_BOOL onRestored(int, const void*, void* p) { auto* d = static_cast<Renderer::Impl*>(p); d->destroy(true); caps().contextLost = true; d->ok = d->create(); caps().contextLost = false; d->lost = false; d->needVfxInit = true; return EM_TRUE; }

bool Renderer::init(int w, int h, Quality q) {
  if (!d) d = new Impl; d->w = w; d->h = h; d->q = q; emscripten_set_webglcontextlost_callback("#game", d, EM_FALSE, onLost); emscripten_set_webglcontextrestored_callback("#game", d, EM_FALSE, onRestored); d->ok = d->create(); return d->ok;
}
void Renderer::resize(int w, int h) { d->w = std::max(1, w); d->h = std::max(1, h); }
void Renderer::setQuality(Quality q) { if (q == d->q) return; if (d->lost) { d->q = q; return; } d->destroy(false); d->q = q; d->ok = d->create(); }
bool Renderer::loadModel(int id, const u8* glb, size_t len) { return d->actors.load(id, glb, len); }
void Renderer::resetWorld() { d->terrain.reset(); d->blocks.reset(); d->actors.reset(); d->air.reset(); }

void Renderer::render(const FrameInput& f, Vfx& vfx) {
  Impl& r = *d; if (r.lost || !r.ok || !f.world) return; if (r.needVfxInit) { r.needVfxInit = false; vfx.init(r.q); }
  double t0 = emscripten_get_now(); const Tier& t = kTiers[r.q]; stats = Stats{}; r.frame++; r.adapt(f.dt); float px = float(r.w) * float(r.h), base = std::min(t.scale, std::sqrt(float(t.maxPixels) / px));
  r.showcase = f.localPos.y > 45; if (r.showcase) base = std::min(1.f, std::sqrt(std::max(float(t.maxPixels), 2600000.f) / px));   // one hero on a dais: spend the frame on resolution
  r.post.resize(r.w, r.h, base * r.scale, r.showcase); const int W = r.post.width(), H = r.post.height();
  r.air.update(f); const Look& k = r.air.look(); const float* ew = r.air.weights(); const Camera& c = f.cam; Frustum view; view.from(c.viewProj);
  r.terrain.update(*f.world, f.localPos, t.meshMs, stats); r.blocks.update(*f.world, f.debris); r.actors.update(f, view, 34, vfx.seen());
  float mine = 0; Vec3 focus = f.localPos; for (const ActorView& a : f.actors) { Vec3 m; if (a.id < 320 && r.actors.muzzle(a.id, m)) vfx.setMuzzle(a.id, m); if (a.flags & AF_LOCAL) { focus = a.pos + Vec3{0, a.height * .6f, 0}; mine = distance(focus, c.pos); } }

  FrameUbo& U = r.U; U.vp = c.viewProj; U.view = c.view; U.invVp = inverse(c.viewProj); U.cam = v4(c.pos, f.time); U.sun = v4(k.sunDir, k.cloudShadow); U.sunCol = v4(k.sunCol, k.wind); U.ambUp = v4(k.ambUp, k.envGain); U.ambHz = v4(k.ambHz, 0); U.ambDn = v4(k.ambDn, 0);
  U.fogCol = v4(k.fogCol, k.fogDen); U.fogSun = v4(k.fogSun, k.fogFall); U.fogLow = v4(k.fogLow, k.lowDen); U.epoch = {ew[0], ew[1], ew[2], ew[3]}; U.misc = {r.air.dread(), 0, float(t.cascades), std::sin(f.time * 2)}; U.screen = {float(W), float(H), 1.f / W, 1.f / H}; U.focus = v4(focus, mine); U.grass = v4(k.grass, k.grassDead); U.hot = v4(k.hot, k.hotAmt);
  r.stage = f.localPos; r.cascades(c, k.sunDir); r.lights(f, vfx); glBindBuffer(GL_UNIFORM_BUFFER, r.ubo); glBufferData(GL_UNIFORM_BUFFER, sizeof U, &U, GL_DYNAMIC_DRAW); glBindBufferBase(GL_UNIFORM_BUFFER, 0, r.ubo);

  r.timer(true); r.mats.bind(); bindTex(U_SHADOW, GL_TEXTURE_2D_ARRAY, r.shadowTex); r.shadowPass(view);
  auto scene = [&](GLuint fbo) { baselineState(); glBindFramebuffer(GL_FRAMEBUFFER, fbo); glViewport(0, 0, W, H); r.mats.bind(); bindTex(U_SHADOW, GL_TEXTURE_2D_ARRAY, r.shadowTex); glBindBufferBase(GL_UNIFORM_BUFFER, 0, r.ubo); };
  scene(r.post.sceneFbo()); glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
  r.actor.use(); r.actors.draw(r.actor, Actors::SOLID, &stats); r.block.use(); r.blocks.draw(r.block, false, &stats); r.ground.use(); r.terrain.drawGround(r.ground, view, stats); r.terrain.drawScenery(r.ground, view, c.pos, f.time, ew, t.scenery, stats); if (r.showcase) r.terrain.drawDais(r.ground, f.localPos, stats);
  r.leaf.use(); r.blocks.draw(r.leaf, true, &stats); if (t.grass > 0) { r.grass.use(); r.terrain.drawGrass(r.grass, view, c.pos, t.grass, stats); }
  RenderContext rc{}; rc.frame = &f; rc.width = W; rc.height = H; rc.quality = r.q; rc.sunDir = k.sunDir; rc.sunColor = k.sunCol; rc.ambient = k.ambHz * .6f + k.ambUp * .4f; rc.exposure = k.exposure;
  vfx.drawOpaque(rc); scene(r.post.sceneFbo()); r.air.drawSky(r.sky); checkError("opaque");

  r.post.resolveOpaque(); r.post.ambientOcclusion(c.proj); r.post.copyColor(); scene(r.post.resolvedFbo());
  if (r.actors.hasGhosts()) { r.ghost.use(); bindTex(U_COLOR, GL_TEXTURE_2D, r.post.colorCopy()); if (r.q == Q_LOW) { glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); } r.actors.draw(r.ghost, Actors::GHOST, &stats); scene(r.post.resolvedFbo()); }
  rc.sceneDepthTex = r.post.depthCopy(); rc.sceneColorTex = r.post.colorCopy(); vfx.drawTransparent(rc);
  // Heroes read through all of it: outlines go over the effects, stronger the more the effects changed the picture there.
  if (!r.showcase) { r.post.copyHaze(); scene(r.post.resolvedFbo()); glDepthMask(GL_FALSE); glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA); r.hull.use(); if (r.post.colorCopy()) { bindTex(U_COLOR, GL_TEXTURE_2D, r.post.colorCopy()); bindTex(U_AUX0, GL_TEXTURE_2D, r.post.haze()); } float lit = 1.35f / k.exposure;
    r.hull.set("uHull", std::max(1.1f, float(H) / 620.f), 0, lit, 0); glCullFace(GL_FRONT); r.actors.draw(r.hull, Actors::HULL, &stats); r.hull.set("uHull", 0, .5f, lit, 0); glCullFace(GL_BACK); glDepthFunc(GL_GREATER); r.actors.draw(r.hull, Actors::HULL, &stats); }
  baselineState(); checkError("transparent");

  Post::Params pp; pp.look = &k; pp.flash = vfx.flash(); pp.hurt = f.hurt; pp.grey = f.deathGrey; pp.dread = r.air.dread(); pp.time = f.time; Vec4 s = mul(c.viewProj, v4(k.sunDir, 0));
  if (s.w > .01f) { Vec2 n{s.x / s.w, s.y / s.w}; pp.sunScreen = {n.x * .5f + .5f, n.y * .5f + .5f, 0}; pp.sunVisible = (1 - smoothstep(1.f, 1.7f, std::max(std::fabs(n.x), std::fabs(n.y)))) * smoothstep(0, .35f, s.w); }
  r.post.finish(pp, r.w, r.h); r.timer(false); baselineState(); glBindFramebuffer(GL_FRAMEBUFFER, 0); glViewport(0, 0, r.w, r.h); glDisable(GL_DEPTH_TEST); rc.width = r.w; rc.height = r.h; rc.sceneDepthTex = r.post.depthCopy(); rc.sceneColorTex = 0; vfx.drawOverlay(rc); baselineState(); checkError("post");
  stats.cpuMs = float(emscripten_get_now() - t0); stats.gpuMs = r.gpuMs; stats.scale = base * r.scale;
}
}  // namespace sg
