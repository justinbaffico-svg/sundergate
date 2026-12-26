// VFX lab: a tiny lit scene and a scripted fake match that triggers any effect on demand, stepped deterministically so
// captures are repeatable. Page: tools/vfx_lab.html. Capture: tools/vfx_lab_shot.mjs.
#include <emscripten.h>
#include <emscripten/html5.h>
#include <GLES3/gl3.h>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include "render/renderer.h"
#include "render/vfx.h"
#include "sim/sim.h"
using namespace sg;

namespace {
struct Params { int kit = -1, slot = 0, sub = -1, ground = 0, epoch = 0, foe = 0, quality = 2, level = 9; float boom = 0; int zone = 0, sunder = 0, status = 0, overlay = 0, pile = 0, misc = -1, ev = -1; float cx = -99, cy = 0, cz = 0, tx = 0, ty = 0, tz = 0; };
struct Lab {
  Vfx vfx; World world; MatchState prev, cur; FrameInput f; std::vector<GameEvent> ev; Params p; Rng rng{5}; int w = 1280, h = 720; float t = 0; double acc = 0; int tk = 0; u16 serial = 1; bool groundDirty = true;
  GLuint prog = 0, vao = 0, vbo = 0, fbo = 0, col = 0, dep = 0, cfbo = 0, ccol = 0, cdep = 0, post = 0, down = 0, up = 0, evao = 0, bt[5] = {}, bf[5] = {}; std::vector<float> gv, av; int gcount = 0; Vec3 camPos, camAt; double msU = 0, msD = 0; int msN = 0;
} L;

GLuint sh(GLenum t, const std::string& s) { GLuint o = glCreateShader(t); const char* c = s.c_str(); glShaderSource(o, 1, &c, nullptr); glCompileShader(o); GLint ok; glGetShaderiv(o, GL_COMPILE_STATUS, &ok); if (!ok) { char b[1024]; glGetShaderInfoLog(o, 1024, nullptr, b); printf("lab shader error: %s\n", b); } return o; }
GLuint pr(const char* v, const char* f) { GLuint p = glCreateProgram(); std::string h = "#version 300 es\nprecision highp float;precision highp int;\n"; glAttachShader(p, sh(GL_VERTEX_SHADER, h + v)); glAttachShader(p, sh(GL_FRAGMENT_SHADER, h + f)); glLinkProgram(p); return p; }
GLint u(GLuint p, const char* n) { return glGetUniformLocation(p, n); }
GLuint tex(int w, int h, GLenum in, GLenum fm, GLenum ty, GLenum fl) { GLuint t; glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t); glTexImage2D(GL_TEXTURE_2D, 0, GLint(in), w, h, 0, fm, ty, nullptr); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GLint(fl)); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GLint(fl)); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE); return t; }
const char* kFsq = "out vec2 v;void main(){v=vec2(float((gl_VertexID<<1)&2),float(gl_VertexID&2));gl_Position=vec4(v*2.-1.,0.,1.);}";

void initGl() {
  L.prog = pr("layout(location=0) in vec3 p;layout(location=1) in vec3 n;layout(location=2) in vec3 c;uniform mat4 m;out vec3 q,vn,vc;void main(){q=p;vn=n;vc=c;gl_Position=m*vec4(p,1.);}",
    "in vec3 q,vn,vc;uniform vec3 sun,sc,am,cam;uniform int nl;uniform vec4 lp[24];uniform vec3 lc[24];uniform vec3 fogc;out vec4 o;float h(vec2 p){return fract(sin(dot(p,vec2(127.1,311.7)))*43758.5);}float ns(vec2 p){vec2 i=floor(p),f=fract(p);f=f*f*(3.-2.*f);return mix(mix(h(i),h(i+vec2(1,0)),f.x),mix(h(i+vec2(0,1)),h(i+vec2(1,1)),f.x),f.y);}"
    "void main(){vec3 N=normalize(vn);float g=ns(q.xz*1.3)*.5+ns(q.xz*5.)*.3+ns(q.xz*17.)*.2;vec3 a=vc*(.65+.7*g);vec3 c=a*(am*(.75+.25*N.y)+sc*max(0.,dot(N,sun)));for(int i=0;i<nl;i++){vec3 d=lp[i].xyz-q;float r=length(d);float f=clamp(1.-pow(r/lp[i].w,4.),0.,1.);c+=a*lc[i]*f*f/(1.+r*r*.35)*max(0.,dot(N,d/max(r,.01))*.8+.2);}float z=length(q-cam);c=mix(fogc,c,exp(-z*.006));o=vec4(c,1.);}");
  L.post = pr(kFsq, "in vec2 v;uniform sampler2D s,b;uniform float fl;out vec4 o;void main(){vec3 c=texture(s,v).rgb+texture(b,v).rgb*.11;c*=.62*(1.+fl*2.5);c=(c*(2.51*c+.03))/(c*(2.43*c+.59)+.14);o=vec4(pow(clamp(c,0.,1.),vec3(1./2.2)),1.);}");
  L.down = pr(kFsq, "in vec2 v;uniform sampler2D s;uniform vec2 px;uniform float th;out vec4 o;void main(){vec3 c=vec3(0.);for(int y=-1;y<=1;y++)for(int x=-1;x<=1;x++){vec3 k=min(texture(s,v+vec2(x,y)*px).rgb,vec3(40.));k*=smoothstep(th,th*2.+.001,max(k.r,max(k.g,k.b)));c+=k*(x==0?2.:1.)*(y==0?2.:1.);}o=vec4(c/16.,1.);}");
  L.up = pr(kFsq, "in vec2 v;uniform sampler2D s;uniform vec2 px;out vec4 o;void main(){vec3 c=vec3(0.);for(int y=-1;y<=1;y++)for(int x=-1;x<=1;x++)c+=texture(s,v+vec2(x,y)*px).rgb*(x==0?2.:1.)*(y==0?2.:1.);o=vec4(c/16.,1.);}");
  glGenVertexArrays(1, &L.evao); glGenVertexArrays(1, &L.vao); glGenBuffers(1, &L.vbo); glBindVertexArray(L.vao); glBindBuffer(GL_ARRAY_BUFFER, L.vbo); for (GLuint i = 0; i < 3; i++) { glEnableVertexAttribArray(i); glVertexAttribPointer(i, 3, GL_FLOAT, 0, 36, (void*)(size_t(i) * 12)); } glBindVertexArray(0);
  auto mk = [&](GLuint& fb, GLuint& c, GLuint& d, GLenum fl) { c = tex(L.w, L.h, GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT, fl); d = tex(L.w, L.h, GL_DEPTH_COMPONENT24, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, GL_NEAREST); glGenFramebuffers(1, &fb); glBindFramebuffer(GL_FRAMEBUFFER, fb); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, c, 0); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, d, 0); if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) printf("lab error: framebuffer incomplete\n"); };
  mk(L.fbo, L.col, L.dep, GL_LINEAR); mk(L.cfbo, L.ccol, L.cdep, GL_LINEAR); for (int i = 0; i < 5; i++) { L.bt[i] = tex(std::max(1, L.w >> (i + 1)), std::max(1, L.h >> (i + 1)), GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT, GL_LINEAR); glGenFramebuffers(1, &L.bf[i]); glBindFramebuffer(GL_FRAMEBUFFER, L.bf[i]); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, L.bt[i], 0); } glBindFramebuffer(GL_FRAMEBUFFER, 0);
}
Vec3 groundCol() { static const Vec3 c[4] = {{.13f, .19f, .05f}, {.72f, .74f, .78f}, {.045f, .042f, .042f}, {.42f, .33f, .19f}}; return c[L.p.ground & 3]; }
void meshGround() {
  L.gv.clear(); constexpr int NX = 90, NZ = 34; static float hgt[NX + 1][NZ + 1]; auto X = [](int i) { return -30 + float(i) * .9f; }; auto Z = [](int j) { return -15.3f + float(j) * .9f; }; for (int i = 0; i <= NX; i++) for (int j = 0; j <= NZ; j++) { float y = L.world.groundY(X(i), Z(j), 5); hgt[i][j] = y < -100 ? -20 : y; }
  auto nrm = [&](int i, int j) { int a = std::max(0, i - 1), b = std::min(NX, i + 1), c = std::max(0, j - 1), d = std::min(NZ, j + 1); return normalize(Vec3{hgt[a][j] - hgt[b][j], .9f * 2, hgt[i][c] - hgt[i][d]}); }; Vec3 g = groundCol(), rock = lerp(g, {.20f, .17f, .14f}, .75f);
  for (int i = 0; i < NX; i++) for (int j = 0; j < NZ; j++) for (auto k : {std::pair{0, 0}, {1, 0}, {1, 1}, {0, 0}, {1, 1}, {0, 1}}) { int a = i + k.first, b = j + k.second; Vec3 n = nrm(a, b), c = lerp(rock, g, smoothstep(.75f, .95f, n.y)); for (float v : {X(a), hgt[a][b], Z(b), n.x, n.y, n.z, c.x, c.y, c.z}) L.gv.push_back(v); } L.groundDirty = false;
}
void box(Vec3 c, Vec3 h, float yaw, Vec3 col) { Quat q = quatYaw(yaw); for (int ax = 0; ax < 3; ax++) for (float s : {-1.f, 1.f}) { Vec3 n = ax == 0 ? Vec3{s, 0, 0} : ax == 1 ? Vec3{0, s, 0} : Vec3{0, 0, s}, a = ax == 0 ? Vec3{0, 1, 0} : ax == 1 ? Vec3{0, 0, 1} : Vec3{1, 0, 0}, b = cross(n, a); Vec3 wn = rotate(q, n); for (auto k : {std::pair{-1.f, -1.f}, {1.f, -1.f}, {1.f, 1.f}, {-1.f, -1.f}, {1.f, 1.f}, {-1.f, 1.f}}) { Vec3 p = c + rotate(q, (n + a * k.first + b * k.second) * h); for (float v : {p.x, p.y, p.z, wn.x, wn.y, wn.z, col.x, col.y, col.z}) L.av.push_back(v); } } }

// ---------------------------------------------------------------- fake sim
struct Later { int at; std::function<void()> fn; }; std::vector<Later> later; std::function<void(int)> each; std::function<void(const Projectile&)> onDie;
void at(float s, std::function<void()> f) { later.push_back({int(s * 30 + .5f), std::move(f)}); }
GameEvent& emit(u8 type, int kit, int slot, Vec3 pos, Vec3 dir = {1, 0, 0}, float value = 0, Vec3 pos2 = {}, EntityId src = 0, EntityId dst = ID_NONE, int sub = 0) { GameEvent e; e.type = type; e.kit = u8(kit); e.slot = u8(slot); e.sub = u8(sub); e.team = L.p.foe ? RED : BLUE; e.src = src; e.dst = dst; e.pos = pos; e.pos2 = pos2; e.dir = dir; e.value = value; L.ev.push_back(e); return L.ev.back(); }
Projectile& shoot(int kit, int slot, int sub, Vec3 pos, Vec3 vel, float grav, float life, float rad = .3f, float carve = 0) { for (auto& q : L.cur.projectiles) if (!q.alive) { q = {}; q.alive = 1; q.team = L.p.foe ? RED : BLUE; q.kit = u8(kit); q.slot = u8(slot); q.sub = u8(sub); q.owner = 0; q.pos = pos; q.vel = vel; q.gravity = grav; q.radius = rad; q.carve = carve; q.bornTick = L.cur.tick; q.dieTick = L.cur.tick + secs(life); q.serial = L.serial++; return q; } return L.cur.projectiles[0]; }
Zone& area(int kit, int slot, Vec3 pos, Vec3 dir, float r, float len, float life) { for (auto& z : L.cur.zones) if (!z.alive) { z = {}; z.alive = 1; z.team = L.p.foe ? RED : BLUE; z.kit = u8(kit); z.slot = u8(slot); z.owner = 0; z.pos = pos; z.dir = dir; z.radius = r; z.length = len; z.bornTick = L.cur.tick; z.dieTick = L.cur.tick + secs(life); z.serial = L.serial++; return z; } return L.cur.zones[0]; }
void carve(Vec3 p, float r) { if (r > 0) { L.world.apply({OP_CARVE, MT_ROCK, p, r}); L.groundDirty = true; } }
void boom(int kit, int slot, Vec3 p, float r, float cr) { emit(EV_EXPLOSION, kit, slot, p, {0, 1, 0}, r); carve(p, cr); }
void status(int h, u8 t, float s, float mag = 1) { for (Status& x : L.cur.heroes[h].status) if (x.type == ST_NONE) { x = {t, 0, mag, L.cur.tick + secs(s)}; return; } }
void setHero(int i, int kit, Vec3 p, float yaw) { Hero& h = L.cur.heroes[i]; h = {}; h.kit = u8(kit); h.team = i < 5 ? BLUE : RED; h.alive = 1; h.level = u8(3 + i); h.maxHp = 900 + 130.f * float(i); h.hp = h.maxHp * (i ? .35f + .1f * float(i % 6) : 1); h.mv.pos = p; h.mv.yaw = yaw; h.mv.grounded = 1; }
void hits(int kit, int slot, float t, std::initializer_list<int> who, float v = 80) { for (int i : who) at(t, [=] { Vec3 q = L.cur.heroes[i].mv.pos + Vec3{0, 1, 0}; emit(EV_IMPACT, kit, slot, q, {1, .2f, 0}, 0, {}, 0, heroId(i)); emit(EV_DAMAGE, kit, slot, q, {1, 0, 0}, v + float(i) * 7, {}, 0, heroId(i), i == 6); }); }

void ability(int kit, int slot, Vec3 o, float t0) { // what the gameplay lane is expected to emit, near enough
  Vec3 X{1, 0, 0}, ch = o + Vec3{0, 1.2f, 0}; int cs = L.p.sub; auto castAt = [=](float t, Vec3 p2 = {}, int sub = 0) { at(t0 + t, [=] { emit(EV_CAST, kit, slot, ch, X, 0, p2, 0, ID_NONE, sub); }); };
  switch (kit * 10 + slot) {
    case 0: case 10: case 60: case 70: for (int i = 0; i < 3; i++) { castAt(.55f * float(i), {}, cs >= 0 ? cs : i); hits(kit, slot, t0 + .55f * float(i) + .1f, {5}); } if (kit == KITSURA) at(t0 + 1.14f, [=] { shoot(7, 0, 0, ch + X * 1.5f, X * 22.f, 0, .36f); }); break;
    case 1: castAt(0); for (int i = 0; i < 9; i++) at(t0 + .06f * float(i), [=] { carve(o + X * (2.2f + float(i) * 1.5f), 1.2f); }); hits(0, 1, t0 + .3f, {5, 6}); break;
    case 2: castAt(0); at(t0, [=] { area(0, 2, o + X * 3.6f, X, 4, 8, 3); }); break;
    case 3: castAt(0); at(t0, [=] { L.cur.heroes[0].mv.vel = X * 20.f; }); at(t0 + .6f, [=] { L.cur.heroes[0].mv.vel = {}; emit(EV_IMPACT, 0, 3, L.cur.heroes[0].mv.pos + Vec3{1, 1, 0}, X, 0, {}, 0, heroId(5)); }); break;
    case 4: castAt(0, o + X * 12.f); at(t0 + .1f, [=] { L.cur.heroes[0].mv.vel = {18, 9, 0}; }); at(t0 + .4f, [=] { L.cur.heroes[0].mv.vel = {18, -9, 0}; }); at(t0 + .72f, [=] { Hero& h = L.cur.heroes[0]; h.mv.vel = {}; h.mv.pos.y = 0; boom(0, 4, h.mv.pos, 7, 5); }); break;
    case 11: castAt(0); at(t0, [=] { L.cur.heroes[0].mv.vel = X * 50.f; }); at(t0 + .2f, [=] { L.cur.heroes[0].mv.vel = {}; }); hits(1, 1, t0 + .15f, {5}); break;
    case 12: castAt(0); at(t0, [=] { for (int i = 0; i < 5; i++) shoot(1, 2, 0, ch, dirFromYawPitch((float(i) - 2) * .2f, 0) * 24.f, 0, .5f); }); at(t0 + .5f, [=] { for (int i = 0; i < 5; i++) { Vec3 d = dirFromYawPitch((float(i) - 2) * .2f, 0); shoot(1, 2, 1, ch + d * 12.f, d * -24.f, 0, .5f); } }); hits(1, 2, t0 + .25f, {5, 6}); break;
    case 13: castAt(0); at(t0 + .1f, [=] { status(0, ST_INVISIBLE, 2.5f); status(0, ST_HASTE, 2.5f); }); break;
    case 14: castAt(0); at(t0, [=] { status(0, ST_UNTARGETABLE, 1.6f); }); for (int i = 0; i < 6; i++) hits(1, 4, t0 + .2f + .2f * float(i), {5 + i % 3}, 150); break;
    case 20: for (int i = 0; i < 12; i++) castAt(.17f * float(i)); hits(2, 0, t0 + .5f, {5}); hits(2, 0, t0 + .7f, {5}); at(t0 + .5f, [=] { status(5, ST_BURN, 2); }); break;
    case 21: castAt(0); at(t0 + .03f, [=] { shoot(2, 1, 0, ch + Vec3{0, 1.2f, 0}, {14, 10, 0}, 20, 3, .4f, 3); }); break;
    case 22: castAt(0); hits(2, 2, t0 + .12f, {5}); at(t0 + .15f, [=] { status(5, ST_BURN, 2); status(5, ST_SLOW, 2); }); break;
    case 23: castAt(0); at(t0, [=] { area(2, 3, o, X, 2.2f, 0, 2); L.cur.heroes[0].mv.vel = {15, 8, 0}; }); at(t0 + .35f, [=] { L.cur.heroes[0].mv.vel = {15, -8, 0}; }); at(t0 + .7f, [=] { L.cur.heroes[0].mv.vel = {}; }); break;
    case 24: castAt(0); at(t0 + .15f, [=] { area(2, 4, o, X, 1.6f, 24, 3); }); each = [=](int t) { for (Zone& z : L.cur.zones) if (z.alive && z.kit == 2 && z.slot == 4) { float a = (float(t) * DT - t0 - .15f) / 3; z.dir = dirFromYawPitch(lerp(-.5f, .5f, a), -.09f); if (t % 3 == 0) { float y = lerp(-.5f, .5f, a); carve(o + dirFromYawPitch(y, 0) * 13.f, 1.3f); } } }; break;
    case 30: for (int i = 0; i < 3; i++) { castAt(.5f * float(i)); at(t0 + .5f * float(i), [=] { emit(EV_BEAM, 3, 0, ch + X, X, 0, L.cur.heroes[5].mv.pos + Vec3{0, 1.1f, 0}); }); hits(3, 0, t0 + .5f * float(i), {5}); } break;
    case 31: castAt(0); at(t0 + .06f, [=] { emit(EV_BEAM, 3, 1, ch + X, X, 0, ch + X * 40.f); }); hits(3, 1, t0 + .1f, {5, 6}); break;
    case 32: castAt(0); at(t0, [=] { shoot(3, 2, 0, ch, {16, 5, 0}, 18, .62f); }); at(t0 + .62f, [=] { area(3, 2, {o.x + 10, 0, 0}, X, 4, 0, 2); }); break;
    case 33: castAt(0); at(t0, [=] { carve(o, 1.5f); L.cur.heroes[0].mv.vel = {-16, 5, 0}; }); at(t0 + .5f, [=] { L.cur.heroes[0].mv.vel = {}; }); break;
    case 34: { Vec3 g = o + X * 13.f; castAt(0, g); at(t0, [=] { area(3, 4, g, X, 5, 0, 1.2f); }); at(t0 + 1.2f, [=] { boom(3, 4, g, 5, 4); }); break; }
    case 40: for (int i = 0; i < 4; i++) { castAt(.3f * float(i)); at(t0 + .3f * float(i), [=] { shoot(4, 0, 0, ch, {17, 0, (float(i) - 1.5f) * 1.6f}, 0, .85f); }); } hits(4, 0, t0 + .8f, {5}); break;
    case 41: castAt(0); hits(4, 1, t0 + .4f, {5}); at(t0 + .4f, [=] { status(5, ST_ROOT, 1.4f); }); break;
    case 42: castAt(0, o + X * 5.f); at(t0, [=] { area(4, 2, o + X * 5.f, X, 5, 0, 4); }); at(t0 + .6f, [=] { emit(EV_HEAL, 4, 2, o, X, 120, {}, 0, 1); }); break;
    case 43: castAt(0, o + X * 6.f); at(t0, [=] { area(4, 3, o + X * 6.f, X, 3.5f, 7, 3); }); break;
    case 44: castAt(0); at(t0, [=] { area(4, 4, o, X, 12, 0, 1.8f); for (int i : {5, 6, 7}) status(i, ST_ROOT, 1.5f); }); break;
    case 50: for (int i = 0; i < 4; i++) { castAt(.45f * float(i)); at(t0 + .45f * float(i), [=] { Vec3 a = L.cur.heroes[5].mv.pos + Vec3{0, 1.1f, 0}, b = L.cur.heroes[6].mv.pos + Vec3{0, 1.1f, 0}, c = L.cur.heroes[7].mv.pos + Vec3{0, 1.1f, 0}; emit(EV_BEAM, 5, 0, ch + X, X, 0, a); emit(EV_BEAM, 5, 0, a, X, 0, b, 0, ID_NONE, 1); emit(EV_BEAM, 5, 0, b, X, 0, c, 0, ID_NONE, 2); }); } break;
    case 51: castAt(0); at(t0, [=] { shoot(5, 1, 0, ch, {7, 0, 0}, 0, 2.6f, 2.5f); }); break;
    case 52: castAt(0, o + X * 8.f); at(t0 + .02f, [=] { L.cur.heroes[0].mv.pos = o + X * 8.f; }); break;
    case 53: castAt(0); at(t0, [=] { status(0, ST_ATTACK_SPEED, 4); status(0, ST_HASTE, 4); L.cur.heroes[0].mv.vel = X * 3.f; }); break;
    case 54: { Vec3 g = o + X * 10.f; castAt(0, g); at(t0, [=] { area(5, 4, g, X, 9, 0, 3.5f); }); for (int i = 0; i < 6; i++) at(t0 + .35f + .5f * float(i), [=] { float a = float(i) * 2.4f; boom(5, 4, g + Vec3{std::cos(a) * 5, 0, std::sin(a) * 5}, 2, 1.2f); }); break; }
    case 61: castAt(0); at(t0, [=] { shoot(6, 1, 0, ch, {30, 0, 0}, 0, .45f); }); at(t0 + .45f, [=] { shoot(6, 1, 1, ch + X * 13.f, {-26, 0, 0}, 0, .4f); }); hits(6, 1, t0 + .44f, {5}); break;
    case 62: castAt(0); for (int i = 0; i < 5; i++) at(t0 + .06f * float(i), [=] { Vec3 d = dirFromYawPitch((float(i) - 2) * .11f, .06f); shoot(6, 2, 0, ch + Vec3{0, .6f, (float(i) - 2) * 1.1f}, d * 21.f, 7, 2, .35f, 1.6f); }); break;
    case 63: castAt(0); at(t0, [=] { status(0, ST_ARMOR, 3); status(0, ST_REGEN, 3); emit(EV_HEAL, 6, 3, o, X, 240, {}, 0, 0); }); break;
    case 64: castAt(0); at(t0 + .1f, [=] { area(6, 4, o - X * 5.f, X, 3.2f, 40, 2.4f); }); for (int i = 0; i < 16; i++) at(t0 + .25f + .13f * float(i), [=] { carve(o + X * (-1 + 2.2f * float(i)), 2.4f); }); break;
    case 71: castAt(0); at(t0, [=] { L.cur.heroes[0].mv.vel = X * 38.f; }); at(t0 + .2f, [=] { L.cur.heroes[0].mv.vel = {}; }); hits(7, 1, t0 + .12f, {5}); hits(7, 1, t0 + .22f, {5}); break;
    case 72: castAt(0); at(t0, [=] { status(0, ST_PARRY, 1.4f); }); at(t0 + .3f, [=] { shoot(8, 0, 0, ch + X * 9.f, X * -24.f, 0, .33f); }); at(t0 + .64f, [=] { emit(EV_IMPACT, 7, 2, ch + X, X, 0, {}, 0, 0); shoot(8, 0, 0, ch + X, X * 24.f, 0, .5f); }); break;
    case 73: castAt(0); at(t0, [=] { L.cur.heroes[0].passive = 5; for (int i = 0; i < 3; i++) shoot(7, 3, 0, ch, dirFromYawPitch((float(i) - 1) * .45f, .15f) * 12.f, 0, 1.1f); }); hits(7, 3, t0 + 1.1f, {5}); break;
    case 74: castAt(0); hits(7, 4, t0 + .35f, {5, 6, 7}, 160); for (int i = 0; i < 4; i++) at(t0 + .15f + .12f * float(i), [=] { carve(o + X * (3 + 2 * float(i)), .9f); }); break;
    case 80: for (int i = 0; i < 3; i++) { castAt(.6f * float(i)); at(t0 + .6f * float(i), [=] { shoot(8, 0, 0, ch, {18, 4.5f, (float(i) - 1) * 1.5f}, 12, 3, .3f, 1.2f); }); } break;
    case 81: castAt(0); at(t0, [=] { shoot(8, 1, 0, ch, {13, 6, 0}, 18, .72f); }); at(t0 + .72f, [=] { Vec3 g{o.x + 9.5f, .3f, 0}; boom(8, 1, g, 2, 1.6f); for (int i = 0; i < 5; i++) { float a = float(i) * 1.257f; shoot(8, 1, 1, g + Vec3{0, .4f, 0}, {std::cos(a) * 5, 7, std::sin(a) * 5}, 18, 3, .2f, 1); } }); break;
    case 82: castAt(0); at(t0, [=] { carve(o, 2); L.cur.heroes[0].mv.vel = {9, 13, 0}; }); at(t0 + .5f, [=] { L.cur.heroes[0].mv.vel = {9, -11, 0}; }); at(t0 + 1.05f, [=] { L.cur.heroes[0].mv.vel = {}; }); break;
    case 83: castAt(0); at(t0 + .1f, [=] { area(8, 3, o + X * 2.f, X, 1, 0, 6); }); for (int i = 0; i < 10; i++) at(t0 + .4f + .2f * float(i), [=] { shoot(8, 3, 0, o + Vec3{2.6f, 1.05f, 0}, {30, 0, .4f}, 0, .35f, .1f); emit(EV_CAST, KIT_NONE, MP_TURRET_SHOT, o + Vec3{2.6f, 1.05f, 0}, X, 0, {}, ID_TURRET); }); break;
    case 84: { Vec3 g = o + X * 14.f; castAt(0, g); at(t0, [=] { area(8, 4, g, X, 9, 0, 2.2f); }); at(t0 + 2.2f, [=] { boom(8, 4, g, 9, 7); }); break; }
    case 90: for (int i = 0; i < 4; i++) { castAt(.35f * float(i)); at(t0 + .35f * float(i), [=] { shoot(9, 0, 0, ch, {12, 0, 0}, 0, .7f); }); } each = [](int) { for (Projectile& q : L.cur.projectiles) if (q.alive && q.kit == 9 && q.slot == 0) q.vel = q.vel * 1.05f; }; break;
    case 91: castAt(0); at(t0, [=] { shoot(9, 1, 0, ch, {7.5f, 0, 0}, 0, 1.5f, 3); }); at(t0 + 1.5f, [=] { boom(9, 1, ch + X * 11.f, 3, 0); }); break;
    case 92: castAt(0); hits(9, 2, t0 + .1f, {5}); break;
    case 93: { Vec3 g = o + X * 8.f; castAt(0, g); at(t0, [=] { area(9, 3, g, X, 4, 0, 1.1f); status(5, ST_AIRBORNE, 1); L.cur.heroes[5].mv.vel = {0, 2, 0}; }); at(t0 + 1, [=] { L.cur.heroes[5].mv.vel = {0, -4, 0}; }); break; }
    case 94: { Vec3 g = o + X * 13.f; castAt(0, g); at(t0, [=] { area(9, 4, g, X, 9, 0, 3.5f); }); for (int i = 0; i < 5; i++) at(t0 + .5f + .5f * float(i), [=] { carve(g, 2 + .6f * float(i)); }); at(t0 + 3.5f, [=] { boom(9, 4, g + Vec3{0, 2, 0}, 6, 0); }); break; }
    default: castAt(0); break;
  }
}

void setup() {
  later.clear(); each = nullptr; L.world.init(1); L.world.events().clear(); L.vfx.reset(); L.cur = MatchState{}; L.cur.phase = PH_PLAYING; L.cur.tick = 100; L.cur.epoch = u8(L.p.epoch); L.ev.clear(); L.tk = 0; L.t = 0; L.acc = 0; L.serial = 1; L.groundDirty = true; L.rng = Rng(5); Params& p = L.p;
  int kit = p.kit < 0 ? 0 : p.kit; setHero(0, kit, {-6, 0, 0}, 0); setHero(5, (kit + 3) % 10, {4.5f, 0, -.4f}, PI); setHero(6, (kit + 5) % 10, {7.5f, 0, 3.4f}, PI); setHero(7, (kit + 8) % 10, {9, 0, -4}, PI); setHero(1, (kit + 1) % 10, {-7.f, 0, -5.f}, 0);
  L.camPos = {-10.5f, 4.4f, 5.4f}; L.camAt = {1.2f, .5f, -.6f};
  if (p.boom > 0) { L.camPos = {-6 - p.boom * 2.2f, 3 + p.boom * .8f, 4 + p.boom * .9f}; L.camAt = {2, p.boom * .45f, 0}; at(.02f, [=] { boom(kit == 0 && p.kit < 0 ? KIT_NONE : kit, p.slot, {2, 0, 0}, p.boom, p.boom * .8f); }); if (p.boom >= 5) L.cur.heroes[0].mv.pos.x -= 6; }
  else if (p.ev >= 0) at(.05f, [=] { int d = p.ev == EV_STRUCTURE_DOWN ? 203 : p.ev == EV_DEATH ? 5 : 0; Vec3 q = p.ev == EV_DEATH ? L.cur.heroes[5].mv.pos : p.ev == EV_STRUCTURE_DOWN || p.ev >= EV_TITAN_SPAWN ? Vec3{8, 0, 0} : L.cur.heroes[0].mv.pos; emit(u8(p.ev), KIT_NONE, 0, q, {1, 0, 0}, 6, {}, 0, EntityId(d)); });
  else if (p.misc >= 0) { for (int i = 0; i < 4; i++) at(.1f + .5f * float(i), [=] { float g = p.misc == MP_SIEGE_SHELL || p.misc == MP_TITAN_ROCK ? 14.f : 0.f; shoot(KIT_NONE, p.misc, 0, {-6, 2.5f, float(i) - 1.5f}, {17, g > 0 ? 6.f : -1.5f, 0}, g, 2, p.misc == MP_TITAN_ROCK ? 1.1f : .3f, p.misc == MP_TITAN_ROCK ? 2.f : 0.f); }); }
  else if (p.sunder) { L.cur.sunderStart = L.cur.tick; emit(EV_SUNDER_WARN, KIT_NONE, 0, {}); at(3, [] { emit(EV_SUNDER_BLAST, KIT_NONE, 0, {}); }); at(5, [] { emit(EV_SUNDER_REBUILD, KIT_NONE, 0, {}); }); each = [](int t) { if (t > 150 && t < 285) for (int i = 0; i < 3; i++) { WorldEvent e; e.type = t % 3 ? WE_BLOCK_RETURNING : WE_BLOCK_SET; e.mat = MT_MASONRY; e.block = 65535; e.pos = {L.rng.range(-20, 30), L.rng.range(-1, 5), L.rng.range(-12, 12)}; L.vfx.onWorldEvent(e); } }; }
  else if (p.status) { static const u8 st[] = {ST_BURN, ST_STUN, ST_ROOT, ST_HASTE, ST_SHIELDED, ST_PARRY, ST_ARMOR, ST_ATTACK_SPEED, ST_SLOW, ST_REGEN}; for (int i = 0; i < 10; i++) { setHero(i, i, {-4.f + float(i % 5) * 2.7f, 0, i < 5 ? 2.2f : -2.2f}, -PI * .5f + PI); L.cur.heroes[i].mv.yaw = PI; at(.05f, [=] { status(i, st[i], 30); if (st[i] == ST_SHIELDED) L.cur.heroes[i].shield = 300; if (st[i] == ST_HASTE) L.cur.heroes[i].mv.vel = {-2.2f, 0, 0}; }); } L.cur.heroes[7].passive = 9; L.camPos = {-9.5f, 3.6f, 7.5f}; L.camAt = {1.2f, 1, -.2f}; }
  else if (p.overlay) { for (int i = 0; i < 10; i++) setHero(i, i, {i < 5 ? -4.f - float(i) * 1.f : 3.f + float(i - 5) * 4.f, 0, float(i % 5) * 2.6f - 5.2f}, 0); L.cur.heroes[0].mv.pos = {-7, 0, 1}; L.cur.heroes[6].shield = 260; L.cur.heroes[2].shield = 400; for (int i = 0; i < 8; i++) { Minion& m = L.cur.minions[i]; m.alive = 1; m.team = u8(i & 1); m.type = u8(i % 3); m.maxHp = 100; m.hp = 30 + 9.f * float(i); m.pos = {float(i) * 1.6f - 2, 0, i & 1 ? 5.f : -6.f}; } for (int i : {0, 3, 4}) { Structure& s = L.cur.structures[i]; s.alive = 1; s.team = i < 3 ? BLUE : RED; s.type = u8(i % 3); s.vulnerable = i != 4; s.pos = {i == 0 ? -20.f : i == 3 ? 20.f : 42.f, 0, 0}; s.maxHp = 3000; s.hp = i == 3 ? 700.f : 3000.f; s.target = i == 3 ? heroId(0) : ID_NONE; } L.cur.pickups[0] = {1, {0, .4f, 6.5f}, 0};
    for (int i = 0; i < 40; i++) at(.1f + .13f * float(i), [=] { int d = 5 + i % 4; emit(EV_DAMAGE, 0, i % 5, L.cur.heroes[d].mv.pos + Vec3{0, 1.6f, 0}, {}, 40 + float(i * 37 % 300), {}, 0, heroId(d), i % 5 == 0); if (i % 6 == 0) emit(EV_HEAL, 4, 2, {}, {}, 85, {}, 0, 1); if (i % 7 == 0) emit(EV_DAMAGE, 3, 1, {}, {}, 66, {}, 5, 0); }); }
  else if (p.pile) { Vec3 c{3, 0, 0}; for (int i = 0; i < 10; i++) setHero(i, i, c + Vec3{std::cos(float(i) * .63f) * 6, 0, std::sin(float(i) * .63f) * 5}, float(i) * .63f + PI); for (int i = 0; i < 24; i++) { Minion& m = L.cur.minions[i]; m.alive = 1; m.team = u8(i & 1); m.type = u8(i % 3); m.maxHp = m.hp = 100; m.pos = {float(i) - 8, 0, i & 1 ? 7.f : -7.f}; } L.camPos = {-13, 6.5f, 7}; auto e0 = each; ability(9, 4, {-8, 0, 0}, .1f); ability(5, 4, {-6, 0, -1}, .2f); ability(6, 4, {-7, 0, 2}, .3f); ability(4, 4, {2, 0, 0}, .4f); ability(8, 4, {-10, 0, 1}, .1f); ability(2, 4, {-8, 0, 0}, .5f); ability(7, 4, {-3, 0, 0}, 1.6f); ability(0, 4, {-6, 0, 0}, 1.7f); for (int i = 0; i < 12; i++) ability(8, 0, {-6, 0, float(i % 5) - 2}, .3f * float(i)); }
  else ability(kit, p.slot, L.cur.heroes[0].mv.pos, .1f);
  if (p.cx > -90) { L.camPos = {p.cx, p.cy, p.cz}; L.camAt = {p.tx, p.ty, p.tz}; } L.prev = L.cur;
}

void tick() {
  L.prev = L.cur; L.cur.tick++; L.tk++; for (size_t i = 0; i < later.size(); i++) if (later[i].at == L.tk) later[i].fn(); if (each) each(L.tk);
  for (Hero& h : L.cur.heroes) if (h.kit != KIT_NONE) { h.mv.pos += h.mv.vel * DT; if (h.mv.pos.y < 0 && h.mv.vel.y < 0) { h.mv.pos.y = 0; h.mv.vel.y = 0; } if (h.mv.vel.y == 0 && L.world.groundY(h.mv.pos.x, h.mv.pos.z, 3) > -8) h.mv.pos.y = std::max(-5.f, L.world.groundY(h.mv.pos.x, h.mv.pos.z, 3)); }
  for (Projectile& q : L.cur.projectiles) if (q.alive && q.bornTick != L.cur.tick) { q.pos += q.vel * DT; q.vel.y -= q.gravity * DT; bool g = L.world.density(q.pos) > 0; if (g || L.cur.tick >= q.dieTick) { q.alive = 0; if (q.carve > 0) boom(q.kit, q.slot, q.pos, std::max(1.f, q.carve), q.carve); else if (g) emit(EV_IMPACT, q.kit, q.slot, q.pos, {0, 1, 0}); } }
  for (Zone& z : L.cur.zones) if (z.alive && L.cur.tick >= z.dieTick) z.alive = 0;
}
void actors() {
  auto& out = L.f.actors; out.clear(); float a = float(L.acc / DT); u8 mine = L.p.foe ? RED : BLUE; static const char* nm[2] = {"Barc", "Zoë K."}; (void)mine;
  for (int i = 0; i < MAX_HEROES; i++) { Hero &h = L.cur.heroes[i], &q = L.prev.heroes[i]; if (h.kit == KIT_NONE) continue; ActorView v; v.id = heroId(i); v.model = h.kit; bool foe = L.p.foe ? i < 5 : i >= 5; v.team = u8(i < 5 ? (L.p.foe ? RED : BLUE) : (L.p.foe ? BLUE : RED)); v.pos = distance(q.mv.pos, h.mv.pos) > 3 ? h.mv.pos : lerp(q.mv.pos, h.mv.pos, a); v.yaw = h.mv.yaw; v.hp = h.hp / h.maxHp; v.shield = h.shield / h.maxHp; v.height = heroDef(h.kit).height; v.level = h.level; v.label = i == 1 ? nm[1] : heroDef(h.kit).name; Vec3 m = h.mv.vel; m.y = 0; v.moveSpeed = length(m); v.moveYaw = v.moveSpeed > .1f ? yawOf(m) : v.yaw; if (foe) v.flags |= AF_ENEMY; if (i == (L.p.foe ? 5 : 0)) v.flags |= AF_LOCAL; if (i == 1) v.flags |= AF_ALLY_HUMAN; for (Status& s : h.status) if (s.until > L.cur.tick) { if (s.type == ST_INVISIBLE) v.flags |= AF_STEALTH; } out.push_back(v); }
  for (int i = 0; i < MAX_MINIONS; i++) { Minion& m = L.cur.minions[i]; if (!m.alive) continue; ActorView v; v.id = minionId(i); v.model = u8(MDL_MINION_MELEE + m.type); v.team = m.team; v.pos = m.pos; v.hp = m.hp / m.maxHp; v.height = 1.25f; if (m.team == RED) v.flags |= AF_ENEMY; out.push_back(v); }
  for (int i = 0; i < 6; i++) { Structure& s = L.cur.structures[i]; if (!s.alive) continue; ActorView v; v.id = structureId(i); v.model = u8(MDL_TOWER_OUTER + s.type); v.team = s.team; v.pos = s.pos; v.hp = s.hp / s.maxHp; v.height = 8; if (s.team == RED) v.flags |= AF_ENEMY; if (!s.vulnerable) v.flags |= AF_INVULNERABLE; out.push_back(v); }
}
void frame(float dt, bool draw) {
  L.t += dt; L.acc += dt; while (L.acc >= DT) { L.acc -= DT; tick(); } int me = L.p.foe ? 5 : 0; for (const GameEvent& e : L.ev) L.vfx.onEvent(e, L.cur, me); L.ev.clear(); for (const WorldEvent& e : L.world.events()) L.vfx.onWorldEvent(e); L.world.events().clear(); actors();
  FrameInput& F = L.f; F.state = &L.cur; F.world = &L.world; F.time = L.t; F.dt = dt; F.tickF = float(L.prev.tick) + float(L.acc / DT); F.sunder = sundering(L.cur) ? saturate((F.tickF - float(L.cur.sunderStart)) / float(SUNDER_TICKS)) : 0; F.localPos = L.cur.heroes[0].mv.pos;
  double a = emscripten_get_now(); L.vfx.update(F, dt); L.msU += emscripten_get_now() - a; L.msN++;
  Camera& c = F.cam; c.pos = L.camPos + L.vfx.shakeOffset(); c.forward = normalize(L.camAt - L.camPos); c.right = normalize(cross(c.forward, {0, 1, 0})); c.up = cross(c.right, c.forward); c.aspect = float(L.w) / float(L.h); c.view = lookAt(c.pos, c.pos + c.forward, c.up); c.proj = perspective(c.fovY, c.aspect, c.zNear, c.zFar); c.viewProj = c.proj * c.view; if (!draw) return;
  static const Vec3 sc[4] = {{2.3f, 2.0f, 1.55f}, {2.1f, 1.5f, .9f}, {.9f, .42f, .25f}, {.55f, .5f, .95f}}, am[4] = {{.34f, .44f, .60f}, {.36f, .32f, .30f}, {.20f, .12f, .11f}, {.20f, .16f, .36f}}, sky[4] = {{.20f, .38f, .72f}, {.55f, .32f, .15f}, {.16f, .045f, .03f}, {.06f, .035f, .16f}}; int e = L.p.epoch & 3; Vec3 sun = normalize(Vec3{-.45f, .62f, .5f});
  if (L.groundDirty) meshGround(); L.av.clear(); for (const ActorView& v : F.actors) { if (v.flags & AF_STEALTH) continue; Vec3 k = v.team == BLUE ? Vec3{.10f, .30f, .55f} : Vec3{.55f, .16f, .08f}; float r = v.model <= 9 ? .17f * v.height : v.model < 13 ? .32f : 1.5f; float s = std::sin(v.yaw), co = std::cos(v.yaw); (void)s; (void)co; box(v.pos + Vec3{0, v.height * .28f, 0}, {r * .6f, v.height * .28f, r * .7f}, v.yaw, k * .5f); box(v.pos + Vec3{0, v.height * .68f, 0}, {r * .8f, v.height * .17f, r * 1.25f}, v.yaw, k); box(v.pos + Vec3{0, v.height * .93f, 0}, {r * .5f, v.height * .075f, r * .5f}, v.yaw, {.55f, .42f, .34f}); }
  box({11, 1.2f, -9}, {1.2f, 1.2f, 3}, .3f, {.32f, .30f, .27f}); box({-1, .8f, -8.5f}, {2, .8f, .8f}, -.2f, {.32f, .30f, .27f});
  glBindFramebuffer(GL_FRAMEBUFFER, L.fbo); glViewport(0, 0, L.w, L.h); glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL); glDepthMask(GL_TRUE); glEnable(GL_CULL_FACE); glDisable(GL_CULL_FACE); glDisable(GL_BLEND); glClearColor(sky[e].x, sky[e].y, sky[e].z, 1); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
  glUseProgram(L.prog); glUniformMatrix4fv(u(L.prog, "m"), 1, 0, c.viewProj.m); auto v3 = [&](const char* n, Vec3 v) { glUniform3f(u(L.prog, n), v.x, v.y, v.z); }; v3("sun", sun); v3("sc", sc[e]); v3("am", am[e]); v3("cam", c.pos); v3("fogc", sky[e]); const auto& ls = L.vfx.lights(); int nl = std::min(24, int(ls.size())); float lp[96], lc[72]; for (int i = 0; i < nl; i++) { const PointLight& l = ls[size_t(i)]; lp[i * 4] = l.pos.x; lp[i * 4 + 1] = l.pos.y; lp[i * 4 + 2] = l.pos.z; lp[i * 4 + 3] = l.radius; Vec3 k = l.color * l.intensity; lc[i * 3] = k.x; lc[i * 3 + 1] = k.y; lc[i * 3 + 2] = k.z; } glUniform1i(u(L.prog, "nl"), nl); if (nl) { glUniform4fv(u(L.prog, "lp"), nl, lp); glUniform3fv(u(L.prog, "lc"), nl, lc); }
  glBindVertexArray(L.vao); glBindBuffer(GL_ARRAY_BUFFER, L.vbo); for (auto* v : {&L.gv, &L.av}) { if (v->empty()) continue; glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(v->size() * 4), v->data(), GL_STREAM_DRAW); glDrawArrays(GL_TRIANGLES, 0, GLsizei(v->size() / 9)); } glBindVertexArray(0);
  RenderContext rc; rc.frame = &F; rc.width = L.w; rc.height = L.h; rc.quality = Quality(L.p.quality); rc.sunDir = sun; rc.sunColor = sc[e]; rc.ambient = am[e]; a = emscripten_get_now(); L.vfx.drawOpaque(rc); double b = emscripten_get_now(); L.msD += b - a;
  bool low = L.p.quality == Q_LOW; if (!low) { glBindFramebuffer(GL_READ_FRAMEBUFFER, L.fbo); glBindFramebuffer(GL_DRAW_FRAMEBUFFER, L.cfbo); glBlitFramebuffer(0, 0, L.w, L.h, 0, 0, L.w, L.h, GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT, GL_NEAREST); glBindFramebuffer(GL_FRAMEBUFFER, L.fbo); rc.sceneDepthTex = L.cdep; rc.sceneColorTex = L.ccol; }
  a = emscripten_get_now(); L.vfx.drawTransparent(rc); L.msD += emscripten_get_now() - a;
  GLboolean dm; glGetBooleanv(GL_DEPTH_WRITEMASK, &dm); if (!glIsEnabled(GL_DEPTH_TEST) || glIsEnabled(GL_BLEND) || !dm) printf("lab error: GL state leaked by drawTransparent\n");
  glDisable(GL_DEPTH_TEST); glBindVertexArray(L.evao); glActiveTexture(GL_TEXTURE0); glUseProgram(L.down); for (int i = 0; i < 5; i++) { glBindFramebuffer(GL_FRAMEBUFFER, L.bf[i]); int w = std::max(1, L.w >> (i + 1)), h = std::max(1, L.h >> (i + 1)); glViewport(0, 0, w, h); glBindTexture(GL_TEXTURE_2D, i ? L.bt[i - 1] : L.col); glUniform2f(u(L.down, "px"), .5f / float(w), .5f / float(h)); glUniform1f(u(L.down, "th"), i ? 0.f : 1.1f); glDrawArrays(GL_TRIANGLES, 0, 3); }
  glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE); glUseProgram(L.up); for (int i = 3; i >= 0; i--) { glBindFramebuffer(GL_FRAMEBUFFER, L.bf[i]); int w = std::max(1, L.w >> (i + 1)), h = std::max(1, L.h >> (i + 1)); glViewport(0, 0, w, h); glBindTexture(GL_TEXTURE_2D, L.bt[i + 1]); glUniform2f(u(L.up, "px"), 1.f / float(w), 1.f / float(h)); glDrawArrays(GL_TRIANGLES, 0, 3); } glDisable(GL_BLEND);
  glBindFramebuffer(GL_FRAMEBUFFER, 0); glViewport(0, 0, L.w, L.h); glUseProgram(L.post); glUniform1i(u(L.post, "s"), 0); glUniform1i(u(L.post, "b"), 1); glUniform1f(u(L.post, "fl"), L.vfx.flash()); glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, L.bt[0]); glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, L.col); glDrawArrays(GL_TRIANGLES, 0, 3); glBindVertexArray(0);
  a = emscripten_get_now(); L.vfx.drawOverlay(rc); L.msD += emscripten_get_now() - a; glEnable(GL_DEPTH_TEST);
  for (GLenum g = glGetError(); g; g = glGetError()) printf("lab GL_ error 0x%x\n", g);
}
}  // namespace

extern "C" {
EMSCRIPTEN_KEEPALIVE int lab_init(int w, int h, int quality) {
  EmscriptenWebGLContextAttributes a; emscripten_webgl_init_context_attributes(&a); a.majorVersion = 2; a.antialias = false; a.alpha = false; a.depth = false; a.powerPreference = EM_WEBGL_POWER_PREFERENCE_HIGH_PERFORMANCE; auto ctx = emscripten_webgl_create_context("#game", &a); if (ctx <= 0) return 0; emscripten_webgl_make_context_current(ctx); L.w = w; L.h = h; L.p.quality = quality; initGl(); return L.vfx.init(Quality(quality));
}
EMSCRIPTEN_KEEPALIVE void lab_param(const char* k, float v) { Params& p = L.p; std::string s(k); struct { const char* n; int* i; } I[] = {{"kit", &p.kit}, {"slot", &p.slot}, {"sub", &p.sub}, {"ground", &p.ground}, {"epoch", &p.epoch}, {"foe", &p.foe}, {"zone", &p.zone}, {"sunder", &p.sunder}, {"status", &p.status}, {"overlay", &p.overlay}, {"pile", &p.pile}, {"misc", &p.misc}, {"ev", &p.ev}, {"quality", &p.quality}}; struct { const char* n; float* f; } R[] = {{"boom", &p.boom}, {"cx", &p.cx}, {"cy", &p.cy}, {"cz", &p.cz}, {"tx", &p.tx}, {"ty", &p.ty}, {"tz", &p.tz}}; for (auto& x : I) if (s == x.n) *x.i = int(v); for (auto& x : R) if (s == x.n) *x.f = v; if (s == "reset") { int q = p.quality; p = {}; p.quality = q; } if (s == "quality") L.vfx.setQuality(Quality(int(v))); }
EMSCRIPTEN_KEEPALIVE void lab_setup() { setup(); }
EMSCRIPTEN_KEEPALIVE void lab_to(float t) { while (L.t + 1.f / 60 < t) frame(1.f / 60, false); frame(1.f / 60, true); }
EMSCRIPTEN_KEEPALIVE void lab_step(float dt) { frame(dt, true); }
EMSCRIPTEN_KEEPALIVE void lab_ms(int which) { if (which == 0) { L.msU = L.msD = 0; L.msN = 0; } else printf("vfx ms/frame: update %.3f draw %.3f over %d frames, lights %d\n", L.msU / std::max(1, L.msN), L.msD / std::max(1, L.msN), L.msN, int(L.vfx.lights().size())); }
}
int main() { return 0; }
