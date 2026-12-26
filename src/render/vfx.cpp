// Vfx front door plus the machinery every effect uses: spawning, timed pools, ribbons, lights, shake.
#include "render/vfx_internal.h"
#include <algorithm>
#include <cstring>

namespace sg {
const Pal kPal[NUM_HERO_KITS + 1] = {  // hot, mid, dark, light
  {{1.f, .42f, .07f}, {.95f, .10f, .005f}, {.075f, .065f, .06f}, {1.f, .42f, .12f}},     // Brakka: molten orange in charcoal
  {{.40f, .09f, 1.f}, {.16f, .01f, .60f}, {.018f, .010f, .032f}, {.50f, .20f, 1.f}},     // Nyx: violet on ink
  {{1.f, .56f, .11f}, {1.f, .15f, .008f}, {.07f, .06f, .055f}, {1.f, .55f, .18f}},        // Cinder-9: white-hot yellow
  {{.13f, .72f, 1.f}, {.02f, .22f, .85f}, {.10f, .13f, .20f}, {.35f, .85f, 1.f}},        // Odessa: cyan verdict (brass accents)
  {{.58f, 1.f, .10f}, {.10f, .50f, .03f}, {.14f, .10f, .05f}, {.62f, 1.f, .30f}},        // Thorne: gold-green
  {{.38f, .82f, 1.f}, {.03f, .38f, .95f}, {.09f, .12f, .14f}, {.50f, .85f, 1.f}},        // Volta: electric white-blue
  {{.10f, 1.f, .46f}, {.01f, .38f, .24f}, {.03f, .08f, .075f}, {.25f, 1.f, .60f}},       // Grimshaw: sea-green ghostfire
  {{.07f, .27f, 1.f}, {.80f, .015f, .03f}, {.12f, .02f, .03f}, {.40f, .60f, 1.f}},       // Kitsura: foxfire blue over crimson
  {{1.f, .62f, .05f}, {1.f, .19f, .01f}, {.10f, .09f, .08f}, {1.f, .70f, .25f}},         // Pip: hazard yellow (mint accents)
  {{1.f, .09f, .62f}, {.36f, .01f, .55f}, {.02f, .01f, .028f}, {1.f, .30f, .85f}},       // Seraph: event-horizon magenta (gold accents)
  {{1.f, .50f, .13f}, {1.f, .13f, .012f}, {.09f, .08f, .075f}, {1.f, .55f, .22f}}};
const Vec3 kTeamCol[3] = {{.06f, .55f, 1.f}, {1.f, .20f, .04f}, {.75f, 1.f, .35f}};

// ---------------------------------------------------------------- setup
void VfxImpl::setQuality(Quality n) {
  q = n; static const float d[4] = {.30f, .55f, 1.f, 1.2f}; dens = d[q]; if (pLit.id) initRings();
}
void VfxImpl::reset() {
  T = 0; frame++; world = nullptr; st = nullptr; me = -1; myTeam = BLUE; for (Ring& r : ring) { std::fill(r.dead.begin(), r.dead.end(), -1.f); r.head = r.dirtyFrom = r.dirtyN = 0; for (GpuParticle& p : r.cpu) p.birth = 1e9f; r.dirtyN = r.cap; }
  streaks.clear(); tmesh.clear(); decals.clear(); tlights.clear(); distorts.clear(); shakes.clear(); lights.clear(); rib.clear(); decalNow.clear(); distNow.clear(); for (auto& v : solid) v.clear(); for (auto& v : ghost) v.clear(); for (auto& v : now) v.clear();
  for (Runner& r : runners) r.live = 0; for (Trail& t : trails) t = {}; for (Trail& t : dying) t = {}; for (ZoneTrack& z : ztrack) z = {}; for (ActorLite& a : actors) a.frame = 0; for (Num& n : nums) n.t0 = -9; for (Recent& r : recent) r = {}; for (FlatPatch& f : flat) f.t = -9;
  for (int i = 0; i < MAX_HEROES; i++) flameUntil[i] = actAcc[i] = parryHit[i] = chargeUntil[i] = 0, lagHp[i] = losVis[i] = 1, combo[i] = 0; shakeOff = {}; shakeRoll = flash = shakeAmp = 0; lastSunder = 0;
}

// ---------------------------------------------------------------- particles
float VfxImpl::lod(Vec3 p) const { float d = distance(p, cam.pos); return clamp(1.25f - d * .011f, .3f, 1.f); }
int VfxImpl::count(Vec3 p, float n) { n *= dens * lod(p) * (.35f + .65f * voice); int k = int(n); return k + (rng.f() < n - float(k)); }
int VfxImpl::rate(Vec3 p, float perSec) { return count(p, perSec * dt); }
static void fill(GpuParticle& g, const P& p, float birth, float life) {
  g.p = p.pos; g.birth = birth; g.v = p.vel; g.life = life; g.s0 = p.s0; g.s1 = p.s1; g.drag = p.drag; g.grav = p.grav; g.rot = p.rot; g.spin = p.spin; g.turb = p.turb; g.floorY = p.floorY;
  packCol(g.c0, p.c0, p.a); packCol(g.c1, p.c1, 1); g.kind = p.kind; g.inten = u8(clamp(p.inten * 8.f, 0.f, 255.f)); g.flags = p.flags; g.stretch = u8(saturate(p.stretch * 4) * 255); g.soft = 0; g.fadeIn = u8(saturate(p.fadeIn) * 255); g.param = u8(saturate(p.param) * 255);
}
void VfxImpl::emit(const P& p) {
  Ring& r = ring[p.kind >= PK_FIRE]; if (!r.cap) return; GpuParticle& g = r.cpu[size_t(r.head)]; fill(g, p, T + p.delay, p.life); g.c0[3] = u8(float(g.c0[3]) * voice);
  if (p.kind == PK_SMOKE || p.kind == PK_FIRE) { // haze is what hides people: thinner everywhere, and gone sooner around the player
    float near = me >= 0 && me < MAX_HEROES ? 1 - smoothstep(3, 9, distance(p.pos, actors[me].pos)) : 0; g.life *= (.72f + .28f * voice) * (1 - .30f * near); if (p.kind == PK_SMOKE) { g.c0[3] = u8(float(g.c0[3]) * (.80f - .25f * near)); g.param = u8(float(g.param) * .8f); } else g.inten = u8(float(g.inten) * (1 - .25f * near)); }
  g.seed = u8(rng.next() >> 11);
  float& d = r.dead[size_t(r.head / 128)]; d = std::max(d, T + p.delay + p.life); r.head = (r.head + 1) % r.cap; r.dirtyN++;
  if (r.dirtyN > r.cap) { r.dirtyN = r.cap; r.dirtyFrom = r.head; }
}
void VfxImpl::sprite(const P& p) {  // body glow that follows something: rebuilt every frame, never ages
  auto& v = now[p.kind >= PK_FIRE]; if (v.size() >= v.capacity()) return; v.emplace_back(); fill(v.back(), p, T - std::fmod(T, 20.f) - .002f, 1000.f); v.back().c0[3] = u8(float(v.back().c0[3]) * voice); v.back().v = {}; v.back().turb = 0; v.back().fadeIn = 0; v.back().seed = u8(p.delay * 255);
}

// ---------------------------------------------------------------- timed pools
template <class A> static A& push(std::vector<A>& v) { if (v.size() >= v.capacity()) { v[0] = v.back(); v.pop_back(); } v.emplace_back(); return v.back(); }
Decal& VfxImpl::decal(u8 shape, Vec3 pos, float radius, float life, Vec3 c0, Vec3 c1, float inten, float delay) {
  Decal& d = push(decals); d.shape = shape; d.pos = pos; d.hx = d.hz = radius; d.life = life; d.c0 = c0; d.c1 = c1; d.inten = inten; d.t0 = T + delay; d.seed = rng.f(); d.yaw = rng.range(0, TAU); d.down = clamp(radius * .55f, 1.2f, 4.f); d.voice = voice; return d;
}
void VfxImpl::decalFrame(const Decal& d, float a, float time) {
  if (decalNow.size() >= decalNow.capacity()) return; float v = d.edge == E_ENEMY ? 1.f : d.voice * voice, soft = d.edge == E_ALLY ? .62f : 1.f; DecalInst i; i.pos = d.pos; i.yaw = d.yaw; i.hx = d.hx; i.hz = d.hz; i.up = d.up; i.down = d.down > 0 ? d.down : clamp(d.hx * .55f, 1.2f, 4.f);
  i.c0[0] = d.c0.x; i.c0[1] = d.c0.y; i.c0[2] = d.c0.z; i.c0[3] = d.inten * (.4f + .6f * v) * soft; i.c1[0] = d.c1.x; i.c1[1] = d.c1.y; i.c1[2] = d.c1.z; i.c1[3] = d.alpha * (.5f + .5f * v) * (.4f + .6f * soft); i.prm[0] = d.shape; i.prm[1] = a; i.prm[2] = d.progress; i.prm[3] = d.seed; i.ex[0] = d.edge; i.ex[1] = time; i.ex[2] = i.ex[3] = 0; decalNow.push_back(i);
}
Streak& VfxImpl::streak(u8 type, u8 style, Vec3 a, Vec3 b, float w, float life, Vec3 c0, Vec3 c1, float inten, float delay) {
  Streak& s = push(streaks); s.type = type; s.style = style; s.a = a; s.b = b; s.w0 = s.w1 = w; s.life = life; s.c0 = c0; s.c1 = c1; s.inten = inten * (.25f + .75f * voice); s.t0 = T + delay; s.seed = rng.f(); return s;
}
Streak& VfxImpl::slash(EntityId id, Vec3 c, float yaw, float pitch, float tilt, float r, float a0, float a1, float w, float life, u8 style, Vec3 c0, Vec3 c1, float inten, float delay) {
  Streak& s = streak(SK_ARC, style, c, {}, w, life, c0, c1, inten, delay); s.follow = id; const ActorLite* a = actor(id); if (a) s.a = c - a->pos; else s.follow = ID_NONE; s.yaw = yaw; s.pitch = pitch; s.tilt = tilt; s.r = r; s.ang0 = a0; s.ang1 = a1; return s;
}
TimedMesh& VfxImpl::mesh(u8 id, bool gh, u8 style, Vec3 pos, float life, float delay) { TimedMesh& m = push(tmesh); m.mesh = id; m.ghost = gh; m.style = style; m.pos = pos; m.life = life; m.t0 = T + delay; m.seed = rng.f(); m.voice = voice; return m; }
void VfxImpl::distort(Vec3 pos, float radius, float life, float strength, float delay) { if (q == Q_LOW) return; Distort& d = push(distorts); d = {pos, radius, T + delay, life, strength, 0}; }
void VfxImpl::addShake(Vec3 pos, float amp, float life, float radius) { Shake& s = push(shakes); s = {pos, amp * (.4f + .6f * voice), T, life, radius}; }
void VfxImpl::addLight(Vec3 pos, Vec3 col, float radius, float inten, float life, float delay) { TimedLight& l = push(tlights); l = {pos, col, radius, inten * (.4f + .6f * voice), T + delay, life}; }
void VfxImpl::frameLight(Vec3 pos, Vec3 col, float radius, float inten) { if (lights.size() < lights.capacity()) lights.push_back({pos, radius, col, inten * (.28f + .42f * voice)}); }
Runner& VfxImpl::runner(u8 kit, u8 slot, u8 team, Vec3 pos, Vec3 dir, float speed, float dist, float step, float delay) { Runner* b = &runners[0]; for (Runner& r : runners) if (!r.live) { b = &r; break; } *b = {}; b->live = 1; b->kit = kit; b->slot = slot; b->team = team; b->pos = pos; b->dir = flatDir(dir); b->speed = speed; b->max = dist; b->step = step; b->t0 = T + delay; b->lastY = pos.y; return *b; }
void VfxImpl::meshFrame(u8 id, bool gh, u8 style, Vec3 pos, Quat rot, Vec3 s, Vec3 col, float alpha, Vec3 emi, float inten, float power, float age, float seed) {
  auto& v = gh ? ghost[id] : solid[id]; if (v.size() >= v.capacity()) return; v.emplace_back(); MeshInst& i = v.back(); Mat4 m = trs(pos, rot, s); for (int r = 0; r < 3; r++) for (int c = 0; c < 4; c++) i.m[r * 4 + c] = m.at(c, r);
  i.col[0] = col.x; i.col[1] = col.y; i.col[2] = col.z; i.col[3] = alpha; i.emi[0] = emi.x; i.emi[1] = emi.y; i.emi[2] = emi.z; i.emi[3] = gh ? inten * (.25f + .75f * voice) : inten; if (gh) i.col[3] *= .4f + .6f * voice; i.prm[0] = style; i.prm[1] = age; i.prm[2] = seed; i.prm[3] = power;
}

// ---------------------------------------------------------------- lookups
float VfxImpl::ground(Vec3 p, float def) const { if (!world) return def; float y = world->groundY(p.x, p.z, p.y + 1.6f); return y < -900 ? def : y; }
Vec3 VfxImpl::edgeCol(u8 t) const { return t == myTeam ? Vec3{.05f, .72f, 1.f} : Vec3{1.f, .10f, .03f}; }
const ActorLite* VfxImpl::actor(EntityId id) const { if (id >= 320) return nullptr; const ActorLite& a = actors[id]; return a.frame && frame - a.frame < 20 ? &a : nullptr; }
Vec3 VfxImpl::chest(EntityId id, Vec3 def) const { const ActorLite* a = actor(id); return a ? a->pos + Vec3{0, a->height * .58f, 0} : def; }
void VfxImpl::setMuzzle(EntityId id, Vec3 w) { if (id >= 320) return; ActorLite& a = actors[id]; Vec3 d = w - a.pos; float c = std::cos(a.yaw), s = std::sin(a.yaw); a.hand = {d.x * c + d.z * s, d.y, -d.x * s + d.z * c}; a.handFrame = frame; }
bool VfxImpl::hand(const ActorLite& a, Vec3& at) const { if (!a.handFrame || frame - a.handFrame > 3) return false; Vec3 h = a.hand; float c = std::cos(a.yaw), s = std::sin(a.yaw); at = a.pos + Vec3{h.x * c - h.z * s, h.y, h.x * s + h.z * c}; return true; }
/// How loud an effect may be. My own stay crisp, enemies stay clear, allies step back; everybody steps back as the brawl fills up.
float VfxImpl::voiceOf(u8 team, EntityId src) const { if (me < 0) return 1 - .25f * crowd; if (src == heroId(me)) return .95f - .15f * crowd; return team == myTeam ? .72f - .32f * crowd : .95f - .30f * crowd; }
Vec3 VfxImpl::muzzle(const ActorLite& a, float fwd, float side, float h) const { Vec3 real; if (hand(a, real)) return real; Vec3 d = dirFromYawPitch(a.yaw, a.pitch * .6f), s = sideOf(dirFromYawPitch(a.yaw, 0)); return a.pos + Vec3{0, a.height * h, 0} + d * fwd + s * side; }
bool VfxImpl::fresh(Vec3 pos, float r, u8 kit) { for (const Recent& k : recent) if (T - k.t < .12f && T >= k.t && k.kit == kit && distance(k.pos, pos) < .8f + k.r * .35f && k.r >= r * .8f) return false; recent[recentAt] = {pos, T, r, kit}; recentAt = (recentAt + 1) % 24; return true; }

// ---------------------------------------------------------------- ribbons
namespace {
struct Strip { std::vector<RibbonVert>& v; bool first = true; void add(const RibbonVert& r) { if (first && !v.empty()) { v.push_back(v.back()); v.push_back(r); } first = false; v.push_back(r); } };
}
static RibbonVert rv(Vec3 c0, Vec3 c1, float inten, float age, float seed, u8 style) { RibbonVert r; packCol(r.c0, c0, 1); packCol(r.c1, c1, 1); r.age = age; r.style = style; r.seed = seed; r.inten = inten; r.u = r.v = 0; return r; }
void VfxImpl::pathVerts(const Vec3* p, const float* w, const float* al, int n, u8 style, Vec3 c0, Vec3 c1, float inten, float age, float seed, float uScale) {
  if (n < 2 || rib.size() + size_t(n) * 2 + 4 > rib.capacity()) return; inten *= .25f + .75f * voice; Strip s{rib}; RibbonVert r = rv(c0, c1, inten, age, seed, style); float u = 0;
  for (int i = 0; i < n; i++) { Vec3 t = p[std::min(n - 1, i + 1)] - p[std::max(0, i - 1)]; Vec3 d = normalize(cross(t, p[i] - cam.pos), {0, 1, 0}); if (i) u += distance(p[i], p[i - 1]) * uScale; r.u = u; r.c0[3] = u8(saturate(al ? al[i] : 1.f) * 255); r.p = p[i] - d * w[i]; r.v = -1; s.add(r); r.p = p[i] + d * w[i]; r.v = 1; s.add(r); }
}
void VfxImpl::beamVerts(Vec3 a, Vec3 b, float w0, float w1, u8 style, Vec3 c0, Vec3 c1, float inten, float age, float seed, float alpha) {
  Vec3 p[6]; float w[6], al[6]; for (int i = 0; i < 6; i++) { static const float k[6] = {0, .04f, .3f, .7f, .96f, 1}, ks[6] = {0, .18f, .38f, .60f, .82f, 1}, kw[6] = {.10f, .70f, 1.f, .94f, .58f, .06f}, ka[6] = {0, .9f, 1.f, 1.f, .65f, 0}; bool soft = style != RS_LASER && style != RS_CHAIN && style != RS_VINE; float u = soft ? ks[i] : k[i]; p[i] = lerp(a, b, u); w[i] = lerp(w0, w1, u) * (soft ? kw[i] : 1.f); al[i] = alpha * (soft ? ka[i] : 1.f); } pathVerts(p, w, al, 6, style, c0, c1, inten, age, seed, 1);
}
void VfxImpl::boltVerts(Vec3 a, Vec3 b, float w, Vec3 c0, Vec3 c1, float inten, float age, float seed, float jag, int depth) {
  constexpr int M = 18; Vec3 p[M]; float ws[M]; float len = distance(a, b); int n = clamp(int(len * 1.5f) + 4, 5, M); u32 k = u32(seed * 9999) * 7919u + u32(T * 17) * 104729u; Vec3 d = normalize(b - a), u = normalize(cross(d, std::fabs(d.y) > .9f ? Vec3{1, 0, 0} : Vec3{0, 1, 0})), v = cross(d, u);
  auto h = [&](int i, u32 o) { return float(hash32(k + u32(i) * 31u + o) & 0xffff) / 32768.f - 1.f; }; float amp = std::min(1.6f, len * .085f + .06f) * jag;
  for (int i = 0; i < n; i++) { float t = float(i) / float(n - 1), e = std::min(1.f, std::min(t, 1 - t) * 5); float bow = std::sin(t * PI) * amp * .8f; p[i] = lerp(a, b, t) + (u * (h(i, 1) * amp + h(99, 3) * bow) + v * (h(i, 2) * amp + h(98, 4) * bow)) * e; ws[i] = w * (.75f + .35f * h(i, 9)) * (depth ? 1 : 1 - t * .8f); }
  pathVerts(p, ws, nullptr, n, RS_BOLT, c0, c1, inten, age, seed, 1);
  if (depth > 0) { int br = clamp(int(len * .25f) + 1, 1, 4); for (int i = 0; i < br; i++) { int at = 1 + int(hash32(k + 77u * u32(i)) % u32(std::max(1, n - 2))); Vec3 o = normalize(d * .8f + u * h(i, 21) + v * h(i, 22)); float l = std::min(len * .3f, 3.f) * (.5f + .5f * std::fabs(h(i, 23))); boltVerts(p[at], p[at] + o * l, w * .55f, c0, c1, inten * .7f, age, seed + .13f * float(i + 1), 1.2f, depth - 2); } }
}
void VfxImpl::curtain(Vec3 a, Vec3 b, float h, Vec3 c0, Vec3 c1, float inten, float age, float seed) {
  constexpr int N = 12; if (rib.size() + N * 2 + 4 > rib.capacity()) return; Strip s{rib}; RibbonVert r = rv(c0, c1, inten, age, seed, RS_CURTAIN); float len = distance(a, b);
  for (int i = 0; i < N; i++) { float t = float(i) / (N - 1); Vec3 p = lerp(a, b, t); r.c0[3] = u8(255 * std::min(1.f, std::min(t, 1 - t) * 6)); r.u = t * len; r.p = p; r.v = -1; s.add(r); r.p = p + Vec3{0, h, 0}; r.v = 1; s.add(r); }
}
void VfxImpl::buildStreaks() {
  for (size_t i = 0; i < streaks.size();) { Streak& s = streaks[i]; float t = (T - s.t0) / s.life; if (t >= 1) { streaks[i] = streaks.back(); streaks.pop_back(); continue; } i++; if (t < 0) continue;
    if (s.type == SK_BEAM) beamVerts(s.a, s.b, s.w0, s.w1, s.style, s.c0, s.c1, s.inten, t, s.seed); else if (s.type == SK_BOLT) boltVerts(s.a, s.b, s.w0, s.c0, s.c1, s.inten, t, s.seed, 1, q == Q_LOW ? 0 : 2);
    else if (s.type == SK_RISE) { float k = 1 - (1 - t) * (1 - t); beamVerts(s.a, lerp(s.a, s.b, .25f + .75f * k), s.w0 * (1 - .6f * t), s.w1 * (1 - .6f * t), s.style, s.c0, s.c1, s.inten * (1 - t), t, s.seed); }
    else { constexpr int N = 22; if (rib.size() + N * 2 + 4 > rib.capacity()) continue; Vec3 c = s.a; if (s.follow != ID_NONE) { const ActorLite* a = actor(s.follow); if (a) c = a->pos + s.a; else continue; } float sw = std::min(1.f, t / s.sweep); sw = 1 - (1 - sw) * (1 - sw); float hd = lerp(s.ang0, s.ang1, sw), tl = lerp(s.ang0, s.ang1, saturate((t - s.sweep * .6f) * .9f) * .85f);
      Vec3 F = dirFromYawPitch(s.yaw, s.pitch), S = sideOf(dirFromYawPitch(s.yaw, 0)), U = cross(S, F); S = S * std::cos(s.tilt) + U * std::sin(s.tilt); Strip st_{rib}; RibbonVert r = rv(s.c0, s.c1, s.inten, t, s.seed, s.style); r.c0[3] = u8(s.w1 >= 0 ? 255 : 160);
      for (int k = 0; k < N; k++) { float u = float(k) / (N - 1), a = lerp(tl, hd, u); Vec3 o = F * std::cos(a) + S * std::sin(a); float w = s.w0 * std::pow(std::sin(PI * clamp(u * .82f + .08f, 0.f, 1.f)), .6f); r.u = u; r.p = c + o * (s.r - w); r.v = -1; st_.add(r); r.p = c + o * (s.r + w * .04f); r.v = 1; st_.add(r); } } }
}
void VfxImpl::buildTrails() {
  auto draw = [&](Trail& t) { Vec3 p[TRAIL_N]; float w[TRAIL_N], a[TRAIL_N]; int n = 0; for (int i = 0; i < t.n; i++) { float g = (T - t.t[i]) / t.life; if (g >= 1) continue; p[n] = t.p[i]; w[n] = t.w * (t.style == RS_SMOKE ? .5f + 1.4f * g : t.style == RS_CHAIN ? 1.f : 1 - g * .8f); a[n] = 1 - g; n++; } if (n > 1) pathVerts(p, w, a, n, t.style, t.c0, t.c1, t.inten, .12f, t.seed, 1); return n; };
  for (Trail& t : trails) if (t.live && t.n > 1) draw(t); for (Trail& t : dying) if (t.live && !draw(t)) t.live = 0;
}

// ---------------------------------------------------------------- keeping people visible
/// A coarse screen map of where effects must thin out: an ellipse per living hero and one round the crosshair.
void VfxImpl::buildClear() {
  memset(clearPx, 0, sizeof clearPx); if (me < 0) return; float th = std::tan(cam.fovY * .5f);
  auto spot = [&](float cx, float cy, float rx, float ry, float k, float z, int ch) {
    int x0 = std::max(0, int((cx - rx * 1.2f) * CLEAR_W)), x1 = std::min(CLEAR_W - 1, int((cx + rx * 1.2f) * CLEAR_W)), y0 = std::max(0, int((cy - ry * 1.2f) * CLEAR_H)), y1 = std::min(CLEAR_H - 1, int((cy + ry * 1.2f) * CLEAR_H));
    for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) { float dx = ((float(x) + .5f) / CLEAR_W - cx) / rx, dy = ((float(y) + .5f) / CLEAR_H - cy) / ry, v = k * (1 - smoothstep(.55f, 1.2f, std::sqrt(dx * dx + dy * dy))); u8 b = u8(v * 255); u8* p = &clearPx[(y * CLEAR_W + x) * 4]; if (b <= p[ch]) continue; p[ch] = b; if (ch == 0) p[1] = u8(saturate(z / 64) * 255); } };
  for (int i = 0; i < MAX_HEROES; i++) { const ActorLite* a = actor(heroId(i)); if (!a || a->frame != frame || (a->flags & AF_DEAD) || ((a->flags & AF_STEALTH) && (a->flags & AF_ENEMY))) continue; Vec3 d = a->pos + Vec3{0, a->height * .52f, 0} - cam.pos; float z = dot(d, cam.forward); if (z < 1.2f || z > 46) continue;
    float s = 1 / (z * th), cx = .5f + .5f * dot(d, cam.right) * s / cam.aspect, cy = .5f + .5f * dot(d, cam.up) * s, k = i == me ? .80f : a->flags & AF_ENEMY ? .78f : .5f; spot(cx, cy, (.45f + a->height * .28f) * s * .5f / cam.aspect + .012f, (a->height * .66f + .15f) * s * .5f + .02f, k * (1 - .5f * smoothstep(16, 46, z)), z, 0); }
  spot(.5f, .5f, .17f / cam.aspect, .17f, .5f, 0, 2);
}

// ---------------------------------------------------------------- frame
void VfxImpl::buildFrame() {
  for (size_t i = 0; i < decals.size();) { Decal& d = decals[i]; float t = (T - d.t0) / d.life; if (t >= 1) { decals[i] = decals.back(); decals.pop_back(); continue; } i++; if (t < 0) continue; decalFrame(d, t, T); }
  for (size_t i = 0; i < tlights.size();) { TimedLight& l = tlights[i]; float t = (T - l.t0) / l.life; if (t >= 1) { tlights[i] = tlights.back(); tlights.pop_back(); continue; } i++; if (t < 0) continue; frameLight(l.pos, l.col, l.radius, l.inten * (1 - t) * (1 - t)); }
  for (size_t i = 0; i < distorts.size();) { if (T >= distorts[i].t0 + distorts[i].life) { distorts[i] = distorts.back(); distorts.pop_back(); continue; } if (T >= distorts[i].t0 && distNow.size() < distNow.capacity()) distNow.push_back(distorts[i]); i++; }
  for (size_t i = 0; i < tmesh.size();) { TimedMesh& m = tmesh[i]; float age = T - m.t0, t = age / m.life; if (t >= 1) { tmesh[i] = tmesh.back(); tmesh.pop_back(); continue; } i++; if (t < 0) continue;
    Vec3 p = m.pos + m.vel * age - Vec3{0, .5f * m.grav * age * age, 0}, s; float e = m.ease == ME_OUT ? 1 - (1 - t) * (1 - t) * (1 - t) : m.ease == ME_IN ? t * t : t, in = m.inten, al = m.alpha;
    if (m.ease == ME_SPIKE) { float k = saturate(age / .13f), b = 1 + 2.2f * std::pow(k - 1, 3.f) + 1.2f * (k - 1) * (k - 1); s = {m.s1.x, m.s1.y * std::max(.02f, b), m.s1.z}; float sink = smoothstep(.72f, 1.f, t); p.y -= sink * m.s1.y * 1.1f; in *= std::pow(1 - t, 1.5f); } else s = lerp(m.s0, m.s1, e); if (m.ghost) { in *= .25f + .75f * m.voice; al *= .4f + .6f * m.voice; }
    float ageOut = t; if (m.ghost && m.style != GS_SHELL && m.style != GS_PILLAR && m.style != GS_GHOST) { float f = smoothstep(0, .08f, t) * (1 - smoothstep(.6f, 1.f, t)); in *= f; al *= f; }
    meshFrame(m.mesh, m.ghost, m.style, p, m.spin != 0 ? quatAxisAngle(m.axis, m.spin * age) * m.rot : m.rot, s, m.col, al, m.emi, in, m.power, ageOut, m.seed); }
  buildStreaks(); buildTrails();
  // Shake: three detuned sines per axis, trauma falls off with distance and time.
  float amp = 0; for (size_t i = 0; i < shakes.size();) { Shake& s = shakes[i]; float t = (T - s.t0) / s.life; if (t >= 1) { shakes[i] = shakes.back(); shakes.pop_back(); continue; } i++; float f = 1 - saturate(distance(s.pos, cam.pos) / s.radius); amp += s.amp * f * f * (1 - t) * (1 - t); }
  amp = std::min(amp + shakeAmp, 1.2f); amp = amp / (1 + amp * .5f); auto w = [&](float a, float b, float c) { return std::sin(T * a) * .5f + std::sin(T * b + 1.3f) * .3f + std::sin(T * c + 4.1f) * .2f; }; shakeOff = Vec3{w(47, 71, 113), w(53, 83, 127) * 1.1f, w(43, 67, 109)} * (amp * .34f); shakeRoll = w(37, 59, 97) * amp * .022f; flash = std::max(0.f, flash - dt * (1.6f + flash * 9)); shakeAmp = 0;
  // Keep the lights that matter most to this camera.
  static const size_t maxL[4] = {6, 12, 24, 32}; size_t k = maxL[q]; if (lights.size() > k) { auto sc = [&](const PointLight& l) { return l.intensity * l.radius * l.radius / (30 + lengthSq(l.pos - cam.pos)); }; std::nth_element(lights.begin(), lights.begin() + long(k), lights.end(), [&](const PointLight& a, const PointLight& b) { return sc(a) > sc(b); }); lights.resize(k); }
}
void VfxImpl::update(const FrameInput& f, float d) {
  dt = clamp(d, 0.f, .1f); T += dt; frame++; cam = f.cam; world = f.world; st = f.state; tickF = f.tickF; lights.clear(); rib.clear(); decalNow.clear(); distNow.clear(); for (auto& v : solid) v.clear(); for (auto& v : ghost) v.clear(); for (auto& v : now) v.clear();
  if (lengthSq(cam.right) < .5f) { cam.right = {0, 0, 1}; cam.up = {0, 1, 0}; }
  for (const ActorView& a : f.actors) { if (a.team < 2 && !(a.flags & AF_ENEMY)) myTeam = a.team; else if (a.team < 2) myTeam = u8(1 - a.team); if ((a.flags & AF_LOCAL) && a.id < MAX_HEROES) me = a.id; if (a.id >= 320) continue;
    ActorLite& l = actors[a.id]; l.pos = a.pos; l.yaw = a.yaw; l.pitch = a.pitch; l.height = a.height * a.scale; l.hp = a.hp; l.shield = a.shield; l.speed = a.moveSpeed; l.moveYaw = a.moveYaw; l.flags = a.flags; l.frame = frame; l.team = a.team; l.model = a.model; l.anim = a.anim; }
  worldBudget = std::min(worldBudget + dt * 260, 60.f); voice = 1;
  Vec3 at = me >= 0 && me < MAX_HEROES ? actors[me].pos : f.localPos; float near = 0; for (int i = 0; i < MAX_HEROES; i++) if (const ActorLite* a = actor(heroId(i))) if (i != me && !(a->flags & AF_DEAD)) near += (a->team == myTeam ? .4f : 1.f) * (1 - smoothstep(9, 17, distance(a->pos, at))); crowd += (saturate((near - .6f) / 3.4f) - crowd) * damp(4, dt);
  if (st) { projectiles(); zones(); statuses(); structuresFx(); } runnersStep(); sundering(f); ambience(); buildFrame(); overlayUpdate();
}

// ---------------------------------------------------------------- public shell
bool Vfx::init(Quality q) {
  if (!d) d = new Impl; Impl& i = *d; i.q = q; i.forgetGl(); i.streaks.reserve(320); i.tmesh.reserve(260); i.decals.reserve(120); i.tlights.reserve(64); i.distorts.reserve(16); i.shakes.reserve(24); i.lights.reserve(120); i.decalNow.reserve(220); i.distNow.reserve(32); i.rib.reserve(16000);
  for (auto& v : i.solid) v.reserve(160); for (auto& v : i.ghost) v.reserve(96); i.ghost[M_FOX].reserve(32); for (auto& v : i.now) v.reserve(1500); i.setQuality(q); bool ok = i.initGl(); i.initOverlay(); i.reset(); return ok;
}
void Vfx::setQuality(Quality q) { if (d && d->q != q) d->setQuality(q); }
void Vfx::reset() { if (d) d->reset(); }
void Vfx::onEvent(const GameEvent& e, const MatchState& s, int local) { if (d) d->onEvent(e, s, local); }
void Vfx::onWorldEvent(const WorldEvent& e) { if (d) d->onWorldEvent(e); }
void Vfx::update(const FrameInput& f, float dt) { if (d) d->update(f, dt); }
void Vfx::drawOpaque(const RenderContext& c) { if (d) d->drawOpaque(c); }
void Vfx::drawTransparent(const RenderContext& c) { if (d) d->drawTransparent(c); }
void Vfx::drawOverlay(const RenderContext& c) { if (d) d->drawOverlay(c); }
const std::vector<PointLight>& Vfx::lights() const { static const std::vector<PointLight> none; return d ? d->lights : none; }
Vec3 Vfx::shakeOffset() const { return d ? d->shakeOff : Vec3{}; }
float Vfx::shakeRoll() const { return d ? d->shakeRoll : 0; }
const float* Vfx::seen() const { static const float all[MAX_HEROES] = {}; return d ? d->seenHeroes() : all; }
void Vfx::setMuzzle(EntityId id, Vec3 w) { if (d) d->setMuzzle(id, w); }
float Vfx::flash() const { return d ? d->flash : 0; }
}  // namespace sg
