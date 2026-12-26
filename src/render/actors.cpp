#include "render/actors.h"

namespace sg {
using namespace gfx;
void Actors::init(Quality q) {
  outline_ = q == Q_LOW ? 28.f : 48.f;
  data_.assign(size_t(ROW * ROWS * 4), 0); glGenTextures(1, &tex_); bindTex(U_BONES, GL_TEXTURE_2D, tex_); glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA32F, ROW, ROWS);
  for (GLenum p : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glTexParameteri(GL_TEXTURE_2D, p, GL_NEAREST); for (GLenum p : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) glTexParameteri(GL_TEXTURE_2D, p, GL_CLAMP_TO_EDGE);
  for (int i = 0; i < MDL_COUNT; i++) { if (!models_[i].ready()) buildStandIn(models_[i], i); models_[i].upload(); }
}
void Actors::destroy(bool lost) { if (lost) tex_ = 0; deleteTex(tex_); for (Model& m : models_) m.release(lost); }
void Actors::reset() { for (State& s : states_) s = State{}; }
bool Actors::load(int id, const u8* d, size_t len) {
  if (id < 0 || id >= MDL_COUNT) return false; if (!d || !len) return true;    // the stand-in stays
  if (!loadGlb(models_[id], d, len)) return false; models_[id].kit = id < NUM_HERO_KITS ? id : -1; models_[id].upload(); return true;
}
Actors::State& Actors::state(u32 id, u8 model, float now) {
  State* free = &states_[0]; for (State& s : states_) { if (s.used && s.id == id && s.model == model) return s; if (!s.used) { if (free->used) free = &s; } else if (free->used && s.seen < free->seen) free = &s; }
  *free = State{}; free->used = true; free->id = id; free->model = model; free->lastTime = now; free->phase = hash32(id * 31 + 7) % 100 * .01f; return *free;
}

namespace {
enum Layer { L_IDLE, L_MOVE, L_AIR, L_UPPER, L_FULL };
Layer layerOf(int a) { switch (a) { case AN_IDLE: return L_IDLE; case AN_RUN: return L_MOVE; case AN_JUMP: case AN_FALL: return L_AIR; case AN_DASH: case AN_STUN: case AN_DEATH: case AN_VICTORY: return L_FULL; default: return L_UPPER; } }
void mix(Trs* a, const Trs* b, int n, float w, const bool* mask = nullptr, float rest = 1) { if (w <= .001f && !mask) return; for (int i = 0; i < n; i++) { float k = mask && !mask[i] ? w * rest : w; if (k <= .001f) continue; a[i].t = lerp(a[i].t, b[i].t, k); a[i].r = nlerp(a[i].r, b[i].r, k); a[i].s = lerp(a[i].s, b[i].s, k); } }
}  // namespace

void Actors::pose(const ActorView& a, const Model& m, State& s, float dt, float* row) {
  static Trs P[MAX_NODES], Q[MAX_NODES]; static Aff G[MAX_NODES]; const Layer layer = layerOf(a.anim); const bool alive = !(a.flags & AF_DEAD), mobile = a.model <= MDL_MINION_SIEGE || a.model == MDL_TITAN;
  // Locomotion: idle and run cross-fade by speed, the cycle advances by distance so feet do not skate.
  float want = mobile && alive ? smoothstep(.4f, 2.4f, a.moveSpeed) : 0; s.loco += (want - s.loco) * damp(12, dt); s.air += ((layer == L_AIR ? 1.f : 0.f) - s.air) * damp(layer == L_AIR ? 18 : 14, dt);
  float rel = wrapAngle(a.moveYaw - a.yaw), back = std::fabs(rel) > 1.95f ? 1.f : 0.f; if (back > 0) rel = wrapAngle(rel + PI); bool strafes = a.model < NUM_HERO_KITS; s.back = back;
  s.hipYaw += ((strafes && layer != L_FULL ? clamp(rel, -1.25f, 1.25f) * want : 0) - s.hipYaw) * damp(11, dt); s.lean += ((strafes ? std::sin(rel) * want : 0) - s.lean) * damp(8, dt); s.pitch += ((strafes && alive ? clamp(a.pitch, -.9f, .9f) : 0) - s.pitch) * damp(16, dt);
  float len = m.length(AN_RUN), size = a.model == MDL_TITAN ? 3.2f : 6.5f; s.phase += dt * (a.moveSpeed / size) / std::max(.05f, len) * (back > 0 ? -1.f : 1.f); s.phase -= std::floor(s.phase);
  m.sample(AN_IDLE, a.id == 999 ? a.animTime : now_ + float(a.id % 17) * .37f, true, P);
  if (s.loco > .001f) { m.sample(AN_RUN, s.phase * len, true, Q); mix(P, Q, m.nodes, s.loco); }
  if (s.air > .001f) { m.sample(a.anim == AN_JUMP ? AN_JUMP : AN_FALL, a.anim == AN_JUMP ? a.animTime : now_, a.anim != AN_JUMP, Q); mix(P, Q, m.nodes, s.air); }
  // Actions: two slots so a new one cross-fades from the last. Attacks own the torso and share the legs with the run.
  bool acting = layer == L_UPPER || layer == L_FULL; if (acting && (a.anim != s.act[0] || a.animTime + .05f < s.lastTime)) { s.act[1] = s.act[0]; s.actT[1] = s.actT[0]; s.actW[1] = s.actW[0]; s.act[0] = a.anim; s.actW[0] = s.actW[1] > .5f ? .35f : 0; } s.lastTime = a.animTime;
  for (int k = 1; k >= 0; k--) {
    int c = s.act[k]; if (c < 0) continue; bool cur = k == 0 && acting && a.anim == c; float L = m.length(c); s.actT[k] = cur ? a.animTime : s.actT[k] + dt; bool loop = c == AN_STUN, done = !loop && c != AN_DEATH && c != AN_VICTORY && s.actT[k] > L * (layerOf(c) == L_FULL ? 1.f : .92f);
    s.actW[k] += ((cur && !done ? 1.f : 0.f) - s.actW[k]) * damp(cur && !done ? 26 : 9, dt); if (s.actW[k] < .004f) { if (!cur) s.act[k] = -1; continue; }
    m.sample(c, s.actT[k], loop, Q); if (layerOf(c) == L_FULL || m.spine < 0) mix(P, Q, m.nodes, s.actW[k]); else mix(P, Q, m.nodes, s.actW[k], m.upper, 1 - std::max(s.loco, s.air));
  }
  // Globals, with aim and strafe twist added about each joint in model space.
  auto turn = [&](int n, Quat q) { Aff& g = G[n]; Vec3 p = g.t; g.x = rotate(q, g.x); g.y = rotate(q, g.y); g.z = rotate(q, g.z); g.t = p; }; float split = m.chest >= 0 ? .5f : 1.f;
  for (int i = 0; i < m.nodes; i++) {
    Aff l = toAff(P[i]); G[i] = m.parent[i] >= 0 ? G[m.parent[i]] * l : l; if (!strafes) continue;
    if (i == m.hips && std::fabs(s.hipYaw) > .01f) turn(i, quatYaw(s.hipYaw) * quatAxisAngle({1, 0, 0}, s.lean * .10f));
    if (s.tuck > .01f) for (int t = 0; t < m.tailCount; t++) if (m.tails[t].node == i) turn(i, quatYaw(s.hipYaw) * nlerp(Quat{}, m.tails[t].fold, s.tuck) * quatYaw(-s.hipYaw));
    if (i == m.spine || i == m.chest) { Quat q = quatAxisAngle({0, 0, 1}, s.pitch * .55f * split); if (m.hips >= 0) q = quatYaw(-s.hipYaw * split) * q; turn(i, q); } else if (i == m.head) turn(i, quatAxisAngle({0, 0, 1}, s.pitch * .3f));
  }
  Aff W; { Quat q = quatYaw(a.yaw); if (strafes) q = q * quatAxisAngle({1, 0, 0}, s.lean * .07f) * quatAxisAngle({0, 0, 1}, -s.loco * .05f * (back > 0 ? -1.f : 1.f)); W = toAff({a.pos + Vec3{0, a.flags & AF_HOVER ? .18f + .08f * std::sin(now_ * 1.9f + float(a.id)) : 0, 0}, q, {a.scale, a.scale, a.scale}}); }
  s.tuck += ((a.flags & AF_LOCAL ? 1.f : 0.f) - s.tuck) * damp(10, dt); s.hasMuzzle = m.muzzle >= 0; if (s.hasMuzzle) s.muzzle = xf(W, G[m.muzzle].t);
  for (int j = 0; j < m.joints; j++) { Aff g = W * (G[m.jointNode[j]] * m.invBind[j]); float* o = row + j * 12; o[0] = g.x.x; o[1] = g.y.x; o[2] = g.z.x; o[3] = g.t.x; o[4] = g.x.y; o[5] = g.y.y; o[6] = g.z.y; o[7] = g.t.y; o[8] = g.x.z; o[9] = g.y.z; o[10] = g.z.z; o[11] = g.t.z; }
}

bool Actors::muzzle(u32 id, Vec3& at) const { for (const State& s : states_) if (s.used && s.id == id) { if (!s.hasMuzzle || s.seen != now_) return false; at = s.muzzle; return true; } return false; }

void Actors::update(const FrameInput& f, const Frustum& view, float reach, const float* seen_) {
  now_ = f.time; ghosts_ = glows_ = 0; static Item items[MDL_COUNT][ROWS]; static int count[MDL_COUNT]; for (int& c : count) c = 0;
  const Vec3 eye = f.cam.pos, fwd = f.cam.forward; Vec3 mine; float mineAt = 0; for (const ActorView& a : f.actors) if (a.flags & AF_LOCAL) { mine = a.pos + Vec3{0, a.height * .6f, 0}; mineAt = distance(mine, eye); }
  // Whoever stands on the lens or hides the local hero thins to a stipple (enemies keep a full outline), and so does an ally in the line of aim.
  auto openness = [&](const ActorView& a) {
    if (a.model > MDL_MINION_SIEGE && a.model != MDL_TURRET) return 1.f; float h = a.height * a.scale, body = .20f + .09f * h; auto gap = [&](Vec3 p) { return distance(p, {a.pos.x, clamp(p.y, a.pos.y + .2f, a.pos.y + h), a.pos.z}) - body; };
    float k = smoothstep(.20f, 1.45f, gap(eye)); if (mineAt <= 0 || (a.flags & AF_LOCAL)) return k; const bool foe = a.flags & AF_ENEMY; Vec3 to = (mine - eye) / mineAt, c = a.pos + Vec3{0, h * .5f, 0}; float t = dot(c - eye, fwd), u = dot(c - eye, to);
    if (!foe && t > 0 && t < mineAt + 1.5f) k = std::min(k, lerp(.30f, 1.f, smoothstep(0, .7f, gap(eye + fwd * t)))); if (u > 0 && u < mineAt - .25f) k = std::min(k, lerp(foe ? .42f : .30f, 1.f, smoothstep(0, .5f, gap(eye + to * u)))); return k; };
  for (size_t i = 0; i < f.actors.size(); i++) {
    const ActorView& a = f.actors[i]; if (a.model >= MDL_COUNT) continue; const Model& m = models_[a.model]; float r = m.radius * a.scale; bool seen = view.sphere(a.pos + Vec3{0, a.height * .5f, 0}, r + 1.5f); if (!seen && distance(a.pos, f.cam.pos) > reach + r) continue;
    if (a.model >= MDL_TOWER_OUTER && a.model != MDL_TITAN && glows_ < 8) { Vec3 c = a.team == BLUE ? Vec3{.25f, .65f, 1.f} : a.team == RED ? Vec3{1.f, .36f, .10f} : Vec3{.35f, 1.f, .5f}; if (seen || distance(a.pos, f.cam.pos) < 30) glow_[glows_++] = {a.pos + Vec3{0, a.model == MDL_RELIC ? .7f : a.height * (a.model == MDL_GATE ? .55f : .8f), 0}, a.model == MDL_RELIC ? 4.5f : a.model == MDL_GATE ? 17.f : 10.f, c, a.model == MDL_RELIC ? 1.4f : 3.2f}; }
    bool ghost = a.flags & AF_STEALTH; int& c = count[a.model]; if (c < ROWS) items[a.model][c++] = {int(i), distance(a.pos, f.cam.pos), ghost};
  }
  rows_ = 0;
  for (int k = 0; k < MDL_COUNT; k++) {
    std::sort(items[k], items[k] + count[k], [](const Item& a, const Item& b) { return a.ghost != b.ghost ? !a.ghost : a.key < b.key; }); Range& g = range_[k]; g = {rows_, 0, 0, false, false};
    for (int i = 0; i < count[k] && rows_ < ROWS; i++) {
      const ActorView& a = f.actors[size_t(items[k][i].actor)]; const Model& m = models_[k]; float* row = &data_[size_t(rows_ * ROW * 4)]; u32 id = a.id == ID_NONE ? 5000u + u32(a.pos.x * 4 + 400) : a.id; State& s = state(id, a.model, a.animTime); s.seen = f.time; pose(a, m, s, f.dt, row);
      float* q = row + PARAM * 4; Vec3 team = a.team == BLUE ? Vec3{.10f, .48f, 1.f} : a.team == RED ? Vec3{1.f, .13f, .022f} : a.model == MDL_TITAN ? Vec3{1.f, .45f, .1f} : Vec3{.35f, 1.f, .5f};
      float dissolve = 0; if (a.flags & AF_DEAD) dissolve = a.model < NUM_HERO_KITS ? smoothstep(1.1f, 2.7f, a.animTime) : a.model == MDL_TITAN ? smoothstep(2.f, 3.9f, a.animTime) : smoothstep(.35f, 1.15f, a.animTime);
      const float P[16] = {team.x, team.y, team.z, a.hitFlash, a.flags & AF_STUNNED ? 1.f : 0.f, a.flags & AF_BURNING ? 1.f : 0.f, a.flags & AF_PARRY ? 1.f : 0.f, dissolve, a.pos.x, a.pos.y, a.pos.z, a.flags & AF_ENEMY ? 0.f : 1.f, a.height, float(hash32(id) & 255) / 255.f, a.flags & AF_INVULNERABLE ? 1.f : 0.f, a.flags & AF_LOCAL ? .5f : a.model < NUM_HERO_KITS ? 1.f : a.model <= MDL_MINION_SIEGE ? .75f : .25f};
      std::copy(P, P + 16, q); float open = openness(a); s.fade = s.fade < 0 ? open : s.fade + (open - s.fade) * damp(16, f.dt); bool hero = a.model < NUM_HERO_KITS, big = !hero && a.model > MDL_MINION_SIEGE && a.model != MDL_TURRET;
      float kind = !hero || (a.flags & (AF_DEAD | AF_STEALTH)) || a.id == 999 || distance(a.pos, eye) > outline_ ? 0.f : a.flags & AF_LOCAL ? 1.f : a.flags & AF_ENEMY ? 3.f : 2.f;
      const float V[8] = {s.fade, big ? 1.1f : 0.f, big ? 2.6f : .01f, kind, a.flags & AF_LOCAL ? 1.f : hero && a.id < MAX_HEROES ? seen_[a.id] : 0.f, 0, 0, 0}; std::copy(V, V + 8, q + 16); g.hull |= kind > 0; g.xray |= kind == 1 || (kind == 3 && V[4] > .6f && distance(a.pos, eye) < 30); rows_++; if (items[k][i].ghost) { g.ghost++; ghosts_++; } else g.solid++;
    }
  }
  if (rows_) { bindTex(U_BONES, GL_TEXTURE_2D, tex_); glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, ROW, rows_, GL_RGBA, GL_FLOAT, data_.data()); }
}
void Actors::draw(Program& p, Pass pass, Renderer::Stats* st) {
  bindTex(U_BONES, GL_TEXTURE_2D, tex_); for (int k = 0; k < (pass >= HULL ? int(NUM_HERO_KITS) : int(MDL_COUNT)); k++) { const Range& r = range_[k]; int n = pass == GHOST ? r.ghost : r.solid; if (!n || (pass == HULL && !r.hull) || (pass == XRAY && !r.xray)) continue; const Model& m = models_[k]; if (!m.vao) continue; p.seti("uBase", r.first + (pass == GHOST ? r.solid : 0)); if (pass == SOLID || pass == GHOST) p.set("uDetail", k >= MDL_TOWER_OUTER && k != MDL_TURRET && k != MDL_RELIC ? 1.f : 0.f);
    glBindVertexArray(m.vao); glDrawElementsInstanced(GL_TRIANGLES, GLsizei(m.idx.size()), GL_UNSIGNED_INT, nullptr, n); if (st) { st->drawCalls++; st->triangles += int(m.idx.size() / 3) * n; } }
}

// ---------- Shaders ----------
#define SKIN_GLSL R"(
layout(location=0) in vec3 aPos; layout(location=1) in vec4 aN; layout(location=2) in vec4 aCol; layout(location=3) in vec4 aMat; layout(location=4) in uvec4 aJ; layout(location=5) in vec4 aW;
uniform highp sampler2D uBones; uniform int uBase;
vec4 bone(int t) { return texelFetch(uBones, ivec2(t, uBase + gl_InstanceID), 0); }
mat3x4 skin() { mat3x4 m = mat3x4(0.); for (int i = 0; i < 4; i++) { float w = aW[i]; if (w <= 0.) continue; int j = int(aJ[i]) * 3; m[0] += bone(j) * w; m[1] += bone(j + 1) * w; m[2] += bone(j + 2) * w; } return m; }
)"
const char* Actors::kVs = SKIN_GLSL R"(
out vec3 vP; out vec3 vN; out vec4 vC; out vec4 vM; out vec3 vT; flat out vec4 vTeam; flat out vec4 vFx; flat out vec4 vPos; flat out vec4 vMisc; flat out vec4 vOpen;
void main() { mat3x4 m = skin(); vOpen = bone(196); vec4 p = vec4(aPos, 1.); vP = p * m; vN = vec4(aN.xyz, 0.) * m; vC = vec4(aCol.rgb * aCol.rgb, aCol.a); vM = aMat; vT = aPos; vTeam = bone(192); vFx = bone(193); vPos = bone(194); vMisc = bone(195); gl_Position = uVP * vec4(vP, 1.); }
)";
const char* Actors::kDepthVs = SKIN_GLSL R"(
uniform mat4 uLight; out vec3 vT; flat out float vD; void main() { mat3x4 m = skin(); vT = aPos; vD = bone(193).w; gl_Position = uLight * vec4(vec4(aPos, 1.) * m, 1.); }
)";
const char* Actors::kDepthFs = R"(
precision highp float; in vec3 vT; flat in float vD; void main() { if (vD > .02 && fract(sin(dot(floor(vT * 14.), vec3(12.98, 78.23, 37.72))) * 43758.5) < vD) discard; }
)";
const char* Actors::kFs = R"(
in vec3 vP; in vec3 vN; in vec4 vC; in vec4 vM; in vec3 vT; flat in vec4 vTeam; flat in vec4 vFx; flat in vec4 vPos; flat in vec4 vMisc; flat in vec4 vOpen; layout(location=0) out vec4 oCol; uniform float uDetail;
void main() {
  float open = vOpen.x * smoothstep(vOpen.y, vOpen.z, distance(uCam.xyz, vP)); if (open < .995 && ign(gl_FragCoord.xy) >= open) discard;
  vec3 v = normalize(uCam.xyz - vP), n = normalize(vN); if (!gl_FrontFacing) n = -n; float y = sat((vP.y - vPos.y) / vMisc.x), t = uCam.w;
  float cut = texture(uNoise, vT.xy * .35 + vT.z * .23).r * .75 + texture(uNoise, vT.zy * 1.3).g * .35; if (vFx.w > .01 && cut < vFx.w * 1.15 + (1. - y) * vFx.w * .2) discard;
  Surf s; s.p = vP; s.alb = mix(vC.rgb, vTeam.rgb * (.35 + .65 * lum(vC.rgb)), vM.w * .9); s.rough = vM.x; s.metal = vM.y; s.ao = vC.a; s.thin = 0.; s.emi = mix(vC.rgb, vTeam.rgb, vM.w) * vM.z * 8.;
  if (uDetail > .5 && vM.z > .02) {   // energy inside structures drifts and burns instead of sitting as flat paint
    vec2 e = vT.zy * .16; float f1 = texture(uNoise, e + vec2(t * .021, -t * .034)).r, f2 = texture(uNoise, e * 2.3 + (f1 - .5) * .5 - vec2(t * .03, t * .05)).b, f = sat(f1 * 1.5 - .3) * f2 * 2.2; s.emi *= .20 + .75 * f * f + .30 * pow(1. - sat(abs(dot(n, v))), 2.); }
  s.alb *= 1. - .85 * sat(vM.z * 2.);   // glowing parts are light, not paint
  // Surface grain from the shared material library: stone on structures, brushed metal and weave on people.
  vec3 ln = normalize(cross(dFdx(vT), dFdy(vT)) + 1e-9), bw = triWeights(ln); float sc = uDetail > .5 ? .30 : 1.6; vec3 q = vT * sc, g = vec3(0.); float layer = vM.y > .5 ? 9. : uDetail > .5 ? 7. : 6.;
  vec4 a = textureGrad(uMatA, vec3(q.zy, layer), dFdx(q.zy), dFdy(q.zy)) * bw.x + textureGrad(uMatA, vec3(q.xz, layer), dFdx(q.xz), dFdy(q.xz)) * bw.y + textureGrad(uMatA, vec3(q.xy, layer), dFdx(q.xy), dFdy(q.xy)) * bw.z;
  float amt = uDetail > .5 ? .85 : .30; s.alb *= mix(1., .45 + a.a * .95, amt); s.rough = clamp(s.rough + (a.a - .5) * .25 * amt, .08, 1.);
#if Q >= 1
  vec3 dpx = dFdx(vP), dpy = dFdy(vP), r1 = cross(dpy, n), r2 = cross(n, dpx); float det = dot(dpx, r1); vec3 gr = sign(det) * (dFdx(a.a) * r1 + dFdy(a.a) * r2); float fade = 1. - smoothstep(8., 45., distance(uCam.xyz, vP)); n = normalize(abs(det) * n - gr * (uDetail > .5 ? .10 : .012) * fade + n * 1e-9);
#endif
  s.n = n; s.ao *= mix(.80, 1., sat(y * 3.));
  float nv = sat(dot(n, v)), fr = pow(1. - nv, 3.), up = .55 + .45 * n.y;
  // Status looks. Burning crawls upward, stun desaturates with sparks, parry sheathes the body in light.
  if (vFx.y > .5) { float fl = texture(uNoise, vec2(vT.x + vT.z, vT.y - t * .9) * .55).r * texture(uNoise, vec2(vT.z - vT.x, vT.y - t * 1.4) * .9).b; s.emi += vec3(3.4, .95, .12) * pow(sat(fl * 2.1 - .35), 2.) * 1.8 + vec3(1.2, .28, .02) * fr; s.alb *= .7; }
  if (vFx.x > .5) { s.alb = mix(s.alb, vec3(lum(s.alb)) * vec3(1.1, 1.05, .75), .6); s.emi += vec3(1.8, 1.5, .45) * (fr * .6 + step(.86, texture(uNoise, vT.xy * .8 + floor(t * 14.) * .37).a) * step(.55, texture(uNoise, vT.zy * .3 + floor(t * 9.) * .21).r) * .9); }
  if (vFx.z > .5) s.emi += vec3(.55, .95, 1.6) * (fr * 2.6 + .25 + .8 * smoothstep(.06, .0, abs(fract(vP.y * .8 - t * 1.6) - .5) - .02));
  if (vMisc.z > .5) s.emi += mix(vTeam.rgb, vec3(1.), .35) * fr * (.65 + .25 * sin(t * 2.2 + vP.y * 1.5));
  s.emi += vTeam.rgb * fr * up * vMisc.w * 1.15;
  // Characters carry a soft camera-side fill so dark heroes stay legible in any epoch.
  vec3 c = shade(s) + (s.alb * .8 + .03) * (uAmbHz.rgb + uAmbUp.rgb) * (.18 + .42 * nv) * s.ao * (uDetail > .5 ? .35 : 1.); c = mix(c, vec3(1.9, 1.75, 1.6) * (.45 + .75 * fr + .35 * lum(c)), sat(vTeam.w) * (.08 + .42 * fr));   // hits flash the silhouette, the body keeps its colours
  if (vFx.w > .01) { float e = smoothstep(.12, .0, cut - vFx.w * 1.15 - (1. - y) * vFx.w * .2); c += vTeam.rgb * e * 7.; }
  oCol = vec4(fogged(c, vP), 1.);
}
)";
// Heroes drawn once more over the effects: an expanded back-face shell leaves only a thin outline (uHull.x = pixels), or the
// body pulled towards the lens (uHull.y = metres; the shell is pushed back instead, so folds inside the body draw no lines) with a reversed depth test shows who stands behind rubble.
const char* Actors::kHullVs = SKIN_GLSL R"(
uniform vec4 uHull; out vec3 vN; out vec3 vP; flat out vec4 vKind;
void main() {
  vec4 k = bone(196); vKind = k; gl_Position = vec4(3., 3., 3., 1.); if (k.w < .5 || (uHull.y > 0. && (abs(k.w - 2.) < .5 || bone(197).x < .6))) return;
  float pull = uHull.y > 0. ? uHull.y + bone(195).x * .42 : -.32; if (uHull.y > 0. && distance(uCam.xyz, bone(194).xyz) < pull * 2.2) return;   // further than any part of the hero reaches past another, or it would draw its own insides
  mat3x4 m = skin(); vec3 p = vec4(aPos, 1.) * m, n = vec4(aN.xyz, 0.) * m; vP = p; vN = n; p += normalize(uCam.xyz - p) * pull; vec4 c = uVP * vec4(p, 1.); vec2 s = (uVP * vec4(n, 0.)).xy * uScreen.xy; s *= inversesqrt(dot(s, s) + 1e-9); c.xy += s * uHull.x * 2. * uScreen.zw * c.w; gl_Position = c;
}
)";
const char* Actors::kHullFs = R"(
in vec3 vN; in vec3 vP; flat in vec4 vKind; layout(location=0) out vec4 oCol; uniform vec4 uHull; uniform sampler2D uColor; uniform sampler2D uAux0;
void main() {
  vec3 c = vKind.w < 1.5 ? vec3(.62, .92, 1.) : vKind.w < 2.5 ? vec3(.05, .42, 1.) : vec3(1., .035, .02); float a;
  if (uHull.y > 0.) { float fr = 1. - abs(dot(normalize(vN), normalize(uCam.xyz - vP))); a = .22 + .70 * fr * fr; }
  else {
    vec2 uv = gl_FragCoord.xy * uScreen.zw; float haze = .45;
#if Q >= 1
    vec3 before = texture(uColor, uv).rgb, after = texture(uAux0, uv).rgb, d = abs(after - before); haze = sat(1.6 * (d.r + d.g + d.b) / (dot(before + after, vec3(.6)) + .06));   // how much the effects changed this spot
#endif
    a = vKind.w < 1.5 ? mix(.16, .85, haze) : vKind.w < 2.5 ? mix(.10, .55, haze) : mix(.38, 1., haze); }
  a *= vKind.w > 2.5 ? smoothstep(.05, .20, vKind.x) * mix(.30, 1., vKind.x) : vKind.x; oCol = vec4(c * uHull.z * a, a);
}
)";
const char* Actors::kGhostFs = R"(
in vec3 vP; in vec3 vN; in vec4 vC; in vec4 vM; in vec3 vT; flat in vec4 vTeam; flat in vec4 vFx; flat in vec4 vPos; flat in vec4 vMisc; layout(location=0) out vec4 oCol; uniform sampler2D uColor; uniform sampler2D uNoise; uniform float uDetail;
void main() {
  vec3 v = normalize(uCam.xyz - vP), n = normalize(vN); float fr = pow(1. - sat(dot(n, v)), 2.5), friendly = vPos.w, t = uCam.w, sm = texture(uNoise, vec2(vT.x + vT.z, vT.y - t * .25) * .5).r; vec3 rim = mix(vec3(.55, .28, 1.), vTeam.rgb, .4);
#if Q >= 1
  vec2 uv = gl_FragCoord.xy * uScreen.zw; vec2 off = (uView * vec4(n, 0.)).xy * (.012 + .012 * fr) + (sm - .5) * .012; vec3 bg = texture(uColor, uv + off).rgb; vec3 body = vC.rgb * .4 + rim * (.10 + .3 * smoothstep(.5, .7, sm));
  oCol = vec4(mix(bg, body, friendly * .42) + rim * fr * mix(.10, 1.5, friendly) * (.5 + sm), 1.);
#else
  float a = mix(.04, .40, friendly) + fr * mix(.10, .5, friendly); oCol = vec4(rim * (.3 + fr) * (.5 + sm), a);
#endif
  if (uDetail < -1.) discard;
}
)";
}  // namespace sg
