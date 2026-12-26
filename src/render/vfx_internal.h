// Private to the vfx*.cpp files. One VfxImpl owns every pool; nothing here allocates after init.
//
// How it works:
//  * Particles are stateless. The CPU writes 80 bytes at birth into a ring buffer and the vertex shader evaluates the
//    motion (drag, gravity, turbulence, bounce, implosion) from the age. Births may be delayed, which is how layered
//    explosions are sequenced without a scheduler.
//  * Decals (telegraphs, shock rings, scorch, pools) are boxes projected through the scene depth copy, or a small ground
//    conforming grid when the renderer has no depth copy (LOW).
//  * Ribbons (beams, lightning, slashes, trails) are rebuilt each frame into one vertex stream.
//  * Everything blends premultiplied (ONE, ONE_MINUS_SRC_ALPHA): additive is just alpha 0.
#pragma once
#include <GLES3/gl3.h>
#include <vector>
#include "render/renderer.h"
#include "render/vfx.h"
#include "sim/sim.h"

namespace sg {
// ---------- Particles ----------
enum PKind : u8 {
  // Lit, alpha blended
  PK_SMOKE, PK_LEAF, PK_CHIP, PK_DROP, PK_LIT_COUNT,
  // Emissive
  PK_FIRE = 16, PK_SPARK, PK_EMBER, PK_GLOW, PK_STAR, PK_RING, PK_ARC, PK_RUNE, PK_SHARD, PK_BUBBLE, PK_WISP
};
enum PFlag : u8 { PF_CONVERGE = 1, PF_BOUNCE = 2, PF_FLAT = 4, PF_EASE = 8, PF_FLUTTER = 16 };
struct GpuParticle {
  Vec3 p; float birth; Vec3 v; float life; float s0, s1, drag, grav; float rot, spin, turb, floorY;
  u8 c0[4], c1[4]; u8 kind, inten, flags, seed; u8 stretch, soft, fadeIn, param;
};
static_assert(sizeof(GpuParticle) == 80);
struct P {  ///< spawn description with sane defaults
  u8 kind = PK_GLOW, flags = 0; Vec3 pos, vel; float life = 1, s0 = .3f, s1 = .3f, drag = 0, grav = 0, rot = 0, spin = 0, turb = 0, floorY = -1000;
  Vec3 c0{1, 1, 1}, c1{1, 1, 1}; float a = 1, inten = 1, stretch = 0, fadeIn = .08f, param = 0, delay = 0;
};

// ---------- Meshes ----------
enum MeshId : u8 { M_SPHERE, M_ROCK, M_SPIKE, M_ROCKET, M_BOMB, M_NUKE, M_GLAIVE, M_ANCHOR, M_SHELL, M_SHIP, M_TORUS, M_DART, M_FOX, M_SEED, M_DISK, M_CYL, M_THORN, M_CANNON, M_SNARE, M_CRESCENT, M_COUNT };
enum GhostStyle : u8 { GS_RIM, GS_SHIELD, GS_ELECTRIC, GS_GHOST, GS_ACCRETION, GS_SHELL, GS_PILLAR, GS_INKDOME, GS_FLAME };
struct MeshInst { float m[12]; float col[4]; float emi[4]; float prm[4]; };  // emi.w = intensity; prm = style, age01, seed, power

// ---------- Decals ----------
enum DecalShape : u8 { DS_SHOCK, DS_TELE, DS_LINE, DS_CRACKS, DS_SCORCH, DS_LAVA, DS_BLOOM, DS_ASTRO, DS_HAZARD, DS_GLYPH, DS_INK, DS_ELECTRIC, DS_VINES, DS_CONE, DS_SPIRAL, DS_GLOW, DS_GASH, DS_WATER, DS_MOLTENLINE };
enum Edge : u8 { E_NONE, E_ALLY, E_ENEMY };
struct DecalInst { Vec3 pos; float yaw; float hx, hz, up, down; float c0[4]; float c1[4]; float prm[4]; float ex[4]; };  // c0.w intensity, c1.w opacity; prm = shape, age01, progress, seed; ex = edge, time
struct Decal {
  u8 shape = DS_SHOCK, edge = E_NONE; Vec3 pos; float yaw = 0, hx = 1, hz = 1; Vec3 c0{1, 1, 1}, c1{1, 1, 1};
  float inten = 1, alpha = 1, progress = 0, seed = 0, t0 = 0, life = 1, up = .45f, down = 0, voice = 1; bool fade = true;
};

// ---------- Ribbons ----------
enum RibbonStyle : u8 { RS_ENERGY, RS_BOLT, RS_SLASH, RS_SMOKE, RS_LASER, RS_CHAIN, RS_VINE, RS_DARK, RS_CURTAIN, RS_FLAME, RS_CUT };
struct RibbonVert { Vec3 p; float u, v; u8 c0[4]; u8 c1[4]; float age, style, seed, inten; };
static_assert(sizeof(RibbonVert) == 44);
enum StreakType : u8 { SK_BEAM, SK_BOLT, SK_ARC, SK_RISE };
struct Streak {  ///< timed ribbon
  u8 type = SK_BEAM, style = RS_ENERGY; Vec3 a, b; float yaw = 0, pitch = 0, tilt = 0, r = 2, ang0 = -1.4f, ang1 = 1.4f, w0 = .2f, w1 = .2f;
  Vec3 c0{1, 1, 1}, c1{1, 1, 1}; float inten = 4, t0 = 0, life = .2f, seed = 0, sweep = .4f; EntityId follow = ID_NONE;
};
constexpr int TRAIL_N = 18;
struct Trail { Vec3 p[TRAIL_N]; float t[TRAIL_N]; int n = 0; u8 style = RS_ENERGY, live = 0; float w = .2f, life = .3f, inten = 3; Vec3 c0, c1; u16 serial = 0; u32 born = 0; float seed = 0, age = 0; Vec3 lead; };   // lead = from the simulated path to the muzzle it left, eased out in flight

// ---------- Other timed things ----------
enum MeshEase : u8 { ME_LINEAR, ME_OUT, ME_SPIKE, ME_IN };
struct TimedMesh { u8 mesh = M_SPHERE, ghost = 0, style = 0, ease = ME_OUT; Vec3 pos, vel; float grav = 0; Quat rot; Vec3 axis{0, 1, 0}; float spin = 0; Vec3 s0{1, 1, 1}, s1{1, 1, 1}; Vec3 col{1, 1, 1}; float alpha = 1; Vec3 emi{1, 1, 1}; float inten = 0, power = 2.5f, t0 = 0, life = 1, seed = 0, voice = 1; };
struct TimedLight { Vec3 pos, col; float radius, inten, t0, life; };
struct Distort { Vec3 pos; float radius; float t0, life, strength; u8 lens; };  // lens 1 = steady gravitational lens
struct Runner { u8 kit = 0, slot = 0, sub = 0, team = 0, live = 0; Vec3 pos, dir; float speed = 20, dist = 0, max = 10, step = 1, acc = 0, t0 = 0; float lastY = 0; int n = 0; };
struct Shake { Vec3 pos; float amp, t0, life, radius; };

enum ExStyle : u8 { EX_FIRE, EX_MOLTEN, EX_VOID, EX_GHOST, EX_VERDANT, EX_BOLT, EX_FOX, EX_ORBITAL, EX_NUKE, EX_DUST, EX_SHADOW, EX_CLUSTER, EX_ARCANE };
struct Pal { Vec3 hot, mid, dark, light; };       ///< hot core, body colour, matter/smoke albedo, light colour (linear)
extern const Pal kPal[NUM_HERO_KITS + 1];         ///< [10] = generic fire
extern const Vec3 kTeamCol[3];

struct ActorLite { Vec3 pos; float yaw = 0, pitch = 0, height = 1.8f, hp = 1, shield = 0, speed = 0, moveYaw = 0; u32 flags = 0, frame = 0; u8 team = NEUTRAL, model = 0, anim = 0; Vec3 hand; u32 handFrame = 0; };   // hand = muzzle bone relative to pos, in the yaw frame
struct ZoneTrack { u16 serial = 0; u8 seen = 0, moved = 0; u32 born = 0, tick = 0; Vec3 first, prev, cur; float acc = 0; float gy0 = 0, lift = 0; Vec3 lag; };  ///< gy0 = ground at birth: the effect must not sink as it carves

struct Program { GLuint id = 0; GLint vp = -1, cam = -1, right = -1, up = -1, fwd = -1, time = -1, nf = -1, res = -1, depth = -1, noise = -1, sun = -1, sunCol = -1, amb = -1, color = -1, flags = -1, clear = -1; };
struct StreamBuf { GLuint vao = 0, vbo = 0; size_t cap = 0; };

struct VfxImpl {
  // ----- clock, view, quality -----
  float T = 0, dt = 0; u32 frame = 1; Quality q = Q_HIGH; float dens = 1; Rng rng{77};
  Camera cam; const World* world = nullptr; const MatchState* st = nullptr; float tickF = 0; u8 myTeam = BLUE; int me = -1;
  ActorLite actors[320];
  // ----- readability: whose effect is being spawned, how crowded the fight is, and where the view must stay clear -----
  float voice = 1, crowd = 0;                       ///< 1 = full strength. Allies speak softer, everyone softer in a crowd
  static constexpr int CLEAR_W = 64, CLEAR_H = 36; u8 clearPx[CLEAR_W * CLEAR_H * 4] = {}; GLuint clearTex = 0;   ///< r thinning in front of a hero, g that hero's depth / 64 m, b thinning round the crosshair
  float voiceOf(u8 team, EntityId src) const; void buildClear(); const float* seenHeroes() const { return losVis; } void setMuzzle(EntityId id, Vec3 world); bool hand(const ActorLite& a, Vec3& at) const;
  // ----- particle rings: 0 lit, 1 emissive, plus per-frame sprites -----
  struct Ring { std::vector<GpuParticle> cpu; std::vector<float> dead; int cap = 0, head = 0, dirtyFrom = 0, dirtyN = 0; GLuint vao = 0, vbo = 0; } ring[2];
  std::vector<GpuParticle> now[2]; GLuint nowVao = 0, nowVbo = 0;
  // ----- pools (fixed capacity; reserve once) -----
  std::vector<Streak> streaks; std::vector<TimedMesh> tmesh; std::vector<Decal> decals; std::vector<TimedLight> tlights; std::vector<Distort> distorts; std::vector<Shake> shakes;
  Runner runners[24]; Trail trails[MAX_PROJECTILES], dying[48]; int dyingAt = 0; ZoneTrack ztrack[MAX_ZONES];
  // ----- per-frame draw lists -----
  std::vector<MeshInst> solid[M_COUNT], ghost[M_COUNT]; std::vector<DecalInst> decalNow; std::vector<RibbonVert> rib; std::vector<Distort> distNow; std::vector<PointLight> lights;
  // ----- hero bookkeeping -----
  float flameUntil[MAX_HEROES] = {}, actAcc[MAX_HEROES] = {}, lagHp[MAX_HEROES] = {}, losVis[MAX_HEROES] = {}, parryHit[MAX_HEROES] = {}, chargeUntil[MAX_HEROES] = {}; u8 combo[MAX_HEROES] = {}; bool subSeen[NUM_HERO_KITS] = {}; int losAt = 0;
  bool seenP[NUM_HERO_KITS][SLOT_COUNT] = {}, seenZ[NUM_HERO_KITS][SLOT_COUNT] = {};  ///< the sim uses a projectile/zone for this ability, so the cast must not fake one
  struct Recent { Vec3 pos; float t = -9, r = 0; u8 kit = 0; } recent[24]; int recentAt = 0;
  // ----- world state -----
  float shakeAmp = 0; Vec3 shakeOff; float shakeRoll = 0, flash = 0; float worldBudget = 0; u32 lastSunder = 0; float ambAcc = 0;
  // ----- overlay -----
  struct Num { Vec3 pos; float value = 0, t0 = -9, drift = 0; u8 type = 0, crit = 0; EntityId dst = ID_NONE; u8 kit = 0, slot = 0; } nums[40]; int numAt = 0;
  struct Overlay* ov = nullptr;
  // ----- GL -----
  Program pLit, pGlow, pMesh, pGhost, pDecal, pDecalFlat, pRibbon, pDistort; GLuint noise = 0, emptyVao = 0; StreamBuf bMesh, bDecal, bRibbon, bFlat; struct { int first = 0, count = 0; } mrange[M_COUNT]; GLuint meshVbo = 0, meshIbo = 0;
  static constexpr int FLAT_N = 7; struct FlatPatch { u32 key = 0; float t = -9; Vec3 v[FLAT_N * FLAT_N]; } flat[40]; GLuint flatIbo = 0;

  // vfx.cpp
  void setQuality(Quality q); void reset(); void update(const FrameInput& f, float dt); void buildFrame(); void buildStreaks(); void buildTrails();
  void addShake(Vec3 pos, float amp, float life, float radius); void addLight(Vec3 pos, Vec3 col, float radius, float inten, float life, float delay = 0);
  void frameLight(Vec3 pos, Vec3 col, float radius, float inten);
  void emit(const P& p); void sprite(const P& p);  ///< sprite = this frame only, age fixed at p.param2
  float lod(Vec3 pos) const; int count(Vec3 pos, float n); int rate(Vec3 pos, float perSec);
  Decal& decal(u8 shape, Vec3 pos, float radius, float life, Vec3 c0, Vec3 c1, float inten, float delay = 0);
  void decalFrame(const Decal& d, float age01, float time); Streak& streak(u8 type, u8 style, Vec3 a, Vec3 b, float width, float life, Vec3 c0, Vec3 c1, float inten, float delay = 0);
  Streak& slash(EntityId follow, Vec3 center, float yaw, float pitch, float tilt, float r, float ang0, float ang1, float width, float life, u8 style, Vec3 c0, Vec3 c1, float inten, float delay = 0);
  TimedMesh& mesh(u8 id, bool ghost, u8 style, Vec3 pos, float life, float delay = 0); void meshFrame(u8 id, bool ghost, u8 style, Vec3 pos, Quat rot, Vec3 scale, Vec3 col, float alpha, Vec3 emi, float inten, float power = 2.5f, float age = 0, float seed = 0);
  void distort(Vec3 pos, float radius, float life, float strength, float delay = 0); Runner& runner(u8 kit, u8 slot, u8 team, Vec3 pos, Vec3 dir, float speed, float dist, float step, float delay = 0);
  void beamVerts(Vec3 a, Vec3 b, float w0, float w1, u8 style, Vec3 c0, Vec3 c1, float inten, float age, float seed, float alpha = 1); void boltVerts(Vec3 a, Vec3 b, float w, Vec3 c0, Vec3 c1, float inten, float age, float seed, float jag, int depth);
  void pathVerts(const Vec3* p, const float* w, const float* a, int n, u8 style, Vec3 c0, Vec3 c1, float inten, float age, float seed, float uScale); void curtain(Vec3 a, Vec3 b, float h, Vec3 c0, Vec3 c1, float inten, float age, float seed);
  float ground(Vec3 p, float def) const; u8 edgeFor(u8 team) const { return team == myTeam ? E_ALLY : E_ENEMY; } Vec3 edgeCol(u8 team) const; const ActorLite* actor(EntityId id) const; Vec3 chest(EntityId id, Vec3 def) const; Vec3 muzzle(const ActorLite& a, float fwd = .8f, float side = .35f, float h = .62f) const;
  bool fresh(Vec3 pos, float r, u8 kit);  ///< false when an equal or larger blast just went off here
  // vfx_events.cpp
  void onEvent(const GameEvent& e, const MatchState& s, int local); void cast(const GameEvent& e, const MatchState& s); void impact(const GameEvent& e); void beam(const GameEvent& e); void explode(Vec3 pos, float r, u8 style, const Pal& pal, u8 team); void nuke(Vec3 pos, float r); void explosionEvent(const GameEvent& e); void wallRise(int kit, Vec3 c, Vec3 fd, float width); void overgrowth(Vec3 feet, u8 team, float r); void inversion(Vec3 c, u8 team, float r); void snareTrigger(Vec3 c, float r, u8 team); u8 styleFor(int kit, int slot, int sub = 0) const;
  void sparks(Vec3 pos, Vec3 dir, float n, float speed, float spread, Vec3 col, float size = .05f, float life = .5f, float grav = 14); void dustRing(Vec3 pos, float r, Vec3 col, float n, float alpha = .7f); void puff(Vec3 pos, float r, Vec3 col, float n, float alpha, float life); void chips(Vec3 pos, float r, Vec3 col, float n, float speed, Vec3 heat, float hot); void petals(Vec3 pos, float r, Vec3 a, Vec3 b, float n, float up); void implode(Vec3 pos, float r, Vec3 col, float n, float life, float delay = 0); void hit(Vec3 pos, Vec3 dir, const Pal& p, float s);
  void spikes(Vec3 pos, float r, int n, Vec3 col, Vec3 emi, float inten, float h, u8 meshId = M_SPIKE); void skyBolt(Vec3 pos, float h, const Pal& p, float s);
  // vfx_state.cpp
  void projectiles(); void projectile(const Projectile& p, Trail& t, Vec3 pos, bool born); void zones(); void zone(const Zone& z, int i, Vec3 pos, float age, float left, ZoneTrack& t); void statuses(); void runnersStep(); void runnerPuff(Runner& r, Vec3 p); void ship(Vec3 pos, float yaw, float grow, u8 team, float alpha); void flameJet(Vec3 from, Vec3 dir, float len, float power); void blackHole(Vec3 pos, float core, float r, float grow, u8 team); void structuresFx();
  // vfx_world.cpp
  void onWorldEvent(const WorldEvent& e); void sundering(const FrameInput& f); void ambience(); Vec3 matColor(u8 mat) const;
  // vfx_gl.cpp
  bool initGl(); void initRings(); void forgetGl();  ///< init() may run again after a lost context: old names are dead, make new ones
  void drawOpaque(const RenderContext& c); void drawTransparent(const RenderContext& c); void bindCommon(const Program& p, const RenderContext& c); void drawMeshes(const std::vector<MeshInst>* lists, const RenderContext& c, const Program& p); void drawParticles(int r, const RenderContext& c); void drawDecals(const RenderContext& c, bool danger); void drawFlatDecals(const RenderContext& c, bool danger);   ///< danger = enemy telegraphs, drawn last so nothing hides them
  // vfx_mesh.cpp
  void buildMeshes(std::vector<struct MeshVert>& v, std::vector<u16>& ix);
  // vfx_overlay.cpp
  void initOverlay(); void dropOverlay(); void drawOverlay(const RenderContext& c); void addNumber(const GameEvent& e, const MatchState& s); void overlayUpdate();
};
struct MeshVert { Vec3 p, n; u8 c[4]; };  // c.a = emissive mask
struct Vfx::Impl : VfxImpl {};

inline Vec3 hexCol(u32 h) { auto f = [](u32 v) { float c = float(v & 255) / 255.f; return c * c * (.3f + .7f * c); }; return {f(h >> 16), f(h >> 8), f(h)}; }
inline void packCol(u8* o, Vec3 c, float a) { auto e = [](float v) { return u8(std::sqrt(saturate(v)) * 255.f + .5f); }; o[0] = e(c.x); o[1] = e(c.y); o[2] = e(c.z); o[3] = u8(saturate(a) * 255.f + .5f); }
inline Vec3 flatDir(Vec3 d) { d.y = 0; return normalize(d, {1, 0, 0}); }
inline Vec3 sideOf(Vec3 d) { return {-d.z, 0, d.x}; }
GLuint vfxProgram(const char* name, const char* vs, const char* fs, const char* defs = "");
}  // namespace sg
