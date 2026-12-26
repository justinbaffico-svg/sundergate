// Browser client: owns the frame loop and wires session -> view -> renderer/VFX/HUD.
#include <emscripten.h>
#include <emscripten/html5.h>
#include <GLES3/gl3.h>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include "client/camera.h"
#include "client/debris.h"
#include "client/session.h"
#include "render/renderer.h"
#include "render/vfx.h"

using namespace sg;

EM_JS(void, jsHud, (const char* p), { if (globalThis.SG && SG.hud) SG.hud(JSON.parse(UTF8ToString(p))); });
EM_JS(void, jsData, (const char* p), { if (globalThis.SG && SG.data) SG.data(JSON.parse(UTF8ToString(p))); });
EM_JS(void, jsState, (const char* p), { if (globalThis.SG && SG.state) SG.state(UTF8ToString(p)); });
EM_JS(void, jsListener, (float x, float y, float z, float yaw), { if (globalThis.SG && SG.listener) SG.listener(x, y, z, yaw); });
EM_JS(void, jsEvent, (int type, int kit, int slot, int sub, int team, int src, int dst, float x, float y, float z, float v),
      { if (globalThis.SG && SG.event) SG.event(type, kit, slot, sub, team, src, dst, x, y, z, v); });
EM_JS(void, jsWorld, (int kind, int mat, float x, float y, float z, float size), { if (globalThis.SG && SG.world) SG.world(kind, mat, x, y, z, size); });
EM_JS(void, jsNetSend, (const u8* p, int n), { if (globalThis.SG && SG.netSend) SG.netSend(HEAPU8.slice(p, p + n)); });

namespace {
enum class Mode { Attract, Solo, Net };
struct Client {
  Renderer renderer; Vfx vfx; Debris debris; CameraRig rig; FrameInput frame;
  std::unique_ptr<Session> session; NetSessionBase* net = nullptr; Mode mode = Mode::Attract;
  int w = 1280, h = 720, preview = -1; Quality quality = Q_HIGH; bool ready = false, paused = false, autopilot = false, aimAssist = true, endedSent = false;
  float shake = 1, hurt = 0, grey = 0, fps = 60; double last = 0, time = 0, hudAt = 0;
  struct { Vec3 at; float volume = 0, weight = 0; double next = 0; } crumble[WE_FILLED + 1][MT_COUNT];  // see worldSounds()
  struct { float mx = 0, my = 0, lx = 0, ly = 0; int buttons = 0, device = 0; } in;
  float flash[MAX_HEROES + MAX_MINIONS] = {};
  std::string names[MAX_HEROES]; std::string json; double attractRestart = 0; AimResult aim;
} C;

const char* kModelFiles[MDL_COUNT] = {nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
  "minion_melee", "minion_ranged", "minion_siege", "tower_outer", "tower_inner", "gate", "titan", "turret", "relic"};
constexpr Vec3 kPreviewPos{0, 60, 0};

void loadModels() {
  for (int i = 0; i < MDL_COUNT; i++) {
    char path[96];
    if (i < NUM_HERO_KITS) snprintf(path, sizeof path, "/assets/hero_%s.glb", heroDef(i).id); else snprintf(path, sizeof path, "/assets/%s.glb", kModelFiles[i]);
    std::vector<u8> buf;
    if (FILE* f = fopen(path, "rb")) { fseek(f, 0, SEEK_END); buf.resize(size_t(ftell(f))); rewind(f); buf.resize(fread(buf.data(), 1, buf.size(), f)); fclose(f); }
    C.renderer.loadModel(i, buf.empty() ? nullptr : buf.data(), buf.size());
  }
}

void beginSession(std::unique_ptr<Session> s, Mode m) {
  C.session = std::move(s); C.mode = m; C.net = nullptr; C.autopilot = false; C.paused = false; C.endedSent = false; C.hurt = C.grey = 0; C.attractRestart = 0;
  C.renderer.resetWorld(); C.vfx.reset(); C.debris.reset(); C.in = {}; C.in.device = 0;
  int me = C.session->localHero(); C.rig.snapTo(me >= 5 ? PI : 0);
  jsState(m == Mode::Attract ? "attract" : "playing");
}

void startAttract() {
  MatchConfig cfg; cfg.seed = u32(emscripten_random() * 4e9f) | 1; cfg.difficulty = DF_WARLORD;
  beginSession(makeLocalSession(cfg, -1), Mode::Attract);
}

bool hasStatus(const Hero& h, u8 type, u32 tick) { for (const Status& s : h.status) if (s.type == type && s.until > tick) return true; return false; }

Vec3 blend(Vec3 a, Vec3 b, float t) { return distance(a, b) > 6 ? b : lerp(a, b, t); }

void buildActors() {
  const MatchState &p = C.session->prev(), &c = C.session->cur(); float t = C.session->alpha(); int me = C.session->localHero();
  u8 myTeam = me >= 0 ? c.heroes[me].team : u8(BLUE); auto& out = C.frame.actors; out.clear();
  float now = (p.tick + (c.tick - p.tick) * t);
  C.frame.tickF = now;
  auto age = [&](u32 start) { return std::max(0.f, (now - float(start)) * DT); };
  for (int i = 0; i < MAX_HEROES; i++) {
    const Hero &h = c.heroes[i], &q = p.heroes[i]; if (h.kit == KIT_NONE) continue;
    if (!h.alive && age(h.animTick) > 4.f) continue;
    ActorView a; a.id = heroId(i); a.model = h.kit; a.team = h.team; a.anim = h.anim; a.animTime = age(h.animTick);
    a.pos = blend(q.mv.pos, h.mv.pos, t); a.yaw = lerpAngle(q.mv.yaw, h.mv.yaw, t); a.pitch = h.mv.pitch; Vec3 v = h.mv.vel;
    if (i == me && h.alive) { MoveState m = C.session->localMove(); a.pos = m.pos; if (!h.isBot) { a.yaw = C.rig.yaw; a.pitch = C.rig.pitch; } v = m.vel; a.flags |= AF_LOCAL; }
    a.moveSpeed = std::sqrt(v.x * v.x + v.z * v.z); a.moveYaw = a.moveSpeed > .1f ? yawOf(v) : a.yaw;
    a.hp = h.hp / h.maxHp; a.shield = h.shield / h.maxHp; a.hitFlash = C.flash[i]; a.height = heroDef(h.kit).height; a.level = h.level;
    a.label = C.names[i].empty() ? heroDef(h.kit).name : C.names[i].c_str();
    if (h.team != myTeam) a.flags |= AF_ENEMY;
    if (!h.isBot && h.team == myTeam) a.flags |= AF_ALLY_HUMAN;
    if (!h.alive) a.flags |= AF_DEAD;
    if (hasStatus(h, ST_INVISIBLE, c.tick)) a.flags |= AF_STEALTH;
    if (hasStatus(h, ST_STUN, c.tick)) a.flags |= AF_STUNNED;
    if (hasStatus(h, ST_BURN, c.tick)) a.flags |= AF_BURNING;
    if (hasStatus(h, ST_PARRY, c.tick)) a.flags |= AF_PARRY;
    if (h.kit == SERAPH) a.flags |= AF_HOVER;
    if (hasStatus(h, ST_UNTARGETABLE, c.tick)) a.flags |= AF_INVULNERABLE;
    out.push_back(a);
  }
  for (int i = 0; i < MAX_MINIONS; i++) {
    const Minion &m = c.minions[i], &q = p.minions[i]; if (!m.alive && !(m.anim == AN_DEATH && age(m.animTick) < 1.2f)) continue;
    ActorView a; a.id = minionId(i); a.model = u8(MDL_MINION_MELEE + m.type); a.team = m.team; a.anim = m.anim; a.animTime = age(m.animTick);
    a.pos = q.alive ? blend(q.pos, m.pos, t) : m.pos; a.yaw = q.alive ? lerpAngle(q.yaw, m.yaw, t) : m.yaw;
    a.moveSpeed = std::sqrt(m.vel.x * m.vel.x + m.vel.z * m.vel.z); a.moveYaw = a.yaw; a.hp = m.hp / m.maxHp; a.hitFlash = C.flash[MAX_HEROES + i];
    a.height = m.type == MN_SIEGE ? 1.9f : 1.25f; if (m.team != myTeam) a.flags |= AF_ENEMY; if (!m.alive) a.flags |= AF_DEAD;
    out.push_back(a);
  }
  for (int i = 0; i < MAX_STRUCTURES; i++) {
    const Structure& x = c.structures[i]; if (!x.alive) continue;
    ActorView a; a.id = structureId(i); a.model = u8(MDL_TOWER_OUTER + x.type); a.team = x.team; a.pos = x.pos; a.yaw = x.yaw; a.hp = x.hp / x.maxHp;
    a.height = x.type == SX_GATE ? 11.f : 8.f; if (x.team != myTeam) a.flags |= AF_ENEMY; if (!x.vulnerable) a.flags |= AF_INVULNERABLE; out.push_back(a);
  }
  if (c.titan.alive || (c.titan.anim == AN_DEATH && age(c.titan.animTick) < 4)) {
    ActorView a; const Titan& x = c.titan; a.id = ID_TITAN; a.model = MDL_TITAN; a.team = x.team; a.anim = x.anim; a.animTime = age(x.animTick);
    a.pos = blend(p.titan.pos, x.pos, t); a.yaw = lerpAngle(p.titan.yaw, x.yaw, t); a.moveSpeed = length(x.vel); a.moveYaw = a.yaw; a.hp = x.hp / x.maxHp; a.height = 9;
    if (x.team != myTeam) a.flags |= AF_ENEMY; if (!x.alive) a.flags |= AF_DEAD; out.push_back(a);
  }
  for (int i = 0; i < MAX_ZONES; i++) { const Zone& z = c.zones[i]; if (z.alive && z.kit == PIP && z.slot == SLOT_3) {
    ActorView a; a.id = EntityId(ID_TURRET + i); a.model = MDL_TURRET; a.team = z.team; a.pos = z.pos; a.yaw = yawOf(z.dir); a.height = 1.2f; if (z.team != myTeam) a.flags |= AF_ENEMY; out.push_back(a); } }
  for (const Pickup& k : c.pickups) if (k.active) { ActorView a; a.model = MDL_RELIC; a.pos = k.pos + Vec3{0, .25f + .12f * std::sin(float(C.time) * 2), 0}; a.yaw = float(C.time) * 1.4f; a.height = 1; out.push_back(a); }
}

// Destruction for audio, merged per kind and material: at most one call per pair every 100 ms. Nearby pieces set the position.
void worldSounds(const std::vector<WorldEvent>& events) {
  Vec3 ear = C.rig.cam.pos;
  for (const WorldEvent& e : events) {
    float d2 = lengthSq(e.pos - ear); if (d2 > 80 * 80 || e.type > WE_FILLED || e.mat >= MT_COUNT) continue;
    auto& c = C.crumble[e.type][e.mat]; float v = e.radius * e.radius * e.radius, k = v / (1 + d2 * .004f);
    c.at += e.pos * k; c.weight += k; c.volume += v;
  }
  for (int t = 0; t <= WE_FILLED; t++) for (int m = 0; m < MT_COUNT; m++) {
    auto& c = C.crumble[t][m]; if (c.weight <= 0 || C.time < c.next) continue;
    Vec3 p = c.at * (1 / c.weight); if (C.mode != Mode::Attract) jsWorld(t, m, p.x, p.y, p.z, std::cbrt(c.volume));
    c = {}; c.next = C.time + .1;
  }
}

void handleEvents() {
  int me = C.session->localHero(); const MatchState& s = C.session->cur();
  for (const GameEvent& e : C.session->events) {
    C.vfx.onEvent(e, s, me);
    if (e.type == EV_EXPLOSION) C.debris.impulse(e.pos, e.value * 1.8f, 6 + e.value * 2);
    if (e.type == EV_DAMAGE) {
      if (isHero(e.dst)) C.flash[e.dst] = 1; else if (isMinion(e.dst)) C.flash[MAX_HEROES + e.dst - ID_MINION] = 1;
      if (me >= 0 && e.dst == heroId(me)) C.hurt = std::min(1.f, C.hurt + .12f + e.value / s.heroes[me].maxHp * 2.2f);
    }
    if (C.mode != Mode::Attract) jsEvent(e.type, e.kit, e.slot, e.sub, e.team, e.src, e.dst, e.pos.x, e.pos.y, e.pos.z, e.value);
  }
  C.session->events.clear();
  World& w = C.session->world();
  for (const WorldEvent& e : w.events()) { C.debris.onWorldEvent(e, w); C.vfx.onWorldEvent(e); }
  worldSounds(w.events()); w.events().clear();
}

void appendf(const char* f, ...) __attribute__((format(printf, 1, 2)));
void appendf(const char* f, ...) { char b[1024]; va_list a; va_start(a, f); int n = vsnprintf(b, sizeof b, f, a); va_end(a); C.json.append(b, size_t(clamp(n, 0, int(sizeof b) - 1))); }
void appendStr(const char* s) { C.json += '"'; for (; *s; s++) { if (*s == '"' || *s == '\\') C.json += '\\'; if (u8(*s) >= 32) C.json += *s; } C.json += '"'; }

void sendHud() {
  const MatchState& s = C.session->cur(); int me = C.session->localHero(); C.json.clear();
  auto left = [&](u32 at) { return at > s.tick ? (at - s.tick) * DT : 0.f; };
  appendf("{\"t\":%.2f,\"epoch\":%d,\"depth\":%.2f,\"sunder\":%.3f,\"suddenDeath\":%d,\"phase\":%d,\"winner\":%d,\"fps\":%.0f,\"ping\":%d,\"score\":[%d,%d]",
          s.seconds(), s.epoch, s.depth, C.frame.sunder, s.suddenDeath, s.phase, s.winner, C.fps, C.session->pingMs(), s.teamKills[0], s.teamKills[1]);
  if (me >= 0) {
    const Hero& h = s.heroes[me];
    appendf(",\"me\":{\"i\":%d,\"kit\":%d,\"team\":%d,\"auto\":%d,\"alive\":%d,\"respawn\":%.1f,\"hp\":%.0f,\"maxHp\":%.0f,\"shield\":%.0f,\"level\":%d,\"xp\":%.3f,\"passive\":%.2f,\"kills\":%d,\"deaths\":%d,\"assists\":%d,\"streak\":%d,\"cd\":[",
            me, h.kit, h.team, h.isBot, h.alive, left(h.respawnAt), h.hp, h.maxHp, h.shield, h.level, saturate(h.xp / std::max(1.f, h.xpNext)), h.passive, h.kills, h.deaths, h.assists, h.streak);
    for (int i = 0; i < SLOT_COUNT; i++) appendf("%s{\"left\":%.2f,\"total\":%.2f,\"charges\":%d}", i ? "," : "", left(h.readyAt[i]), (i == SLOT_ULT && h.level < 5) ? -1.f : h.cdTicks[i] * DT, h.charges[i]);
    appendf("],\"status\":["); bool f = true;
    for (const Status& st : h.status) if (st.type && st.until > s.tick) { appendf("%s[%d,%.1f]", f ? "" : ",", st.type, left(st.until)); f = false; }
    appendf("],\"augments\":["); for (int i = 0; i < h.augmentCount; i++) appendf("%s%d", i ? "," : "", h.augments[i]);
    if (h.offer[0] != 255) appendf("],\"offer\":[%d,%d,%d],\"offers\":%d}", h.offer[0], h.offer[1], h.offer[2], h.offersQueued); else appendf("],\"offer\":null,\"offers\":0}");
  }
  appendf(",\"heroes\":[");
  for (int i = 0; i < MAX_HEROES; i++) { const Hero& h = s.heroes[i];
    appendf("%s{\"kit\":%d,\"team\":%d,\"bot\":%d,\"alive\":%d,\"respawn\":%.1f,\"hp\":%.3f,\"level\":%d,\"k\":%d,\"d\":%d,\"a\":%d,\"dmg\":%.0f,\"terrain\":%.0f,\"healed\":%.0f,\"ringOuts\":%d,\"x\":%.1f,\"z\":%.1f,\"name\":",
            i ? "," : "", h.kit, h.team, h.isBot, h.alive, left(h.respawnAt), h.hp / h.maxHp, h.level, h.kills, h.deaths, h.assists, h.dmgDealt, h.terrainBroken, h.healed, h.ringOuts, h.mv.pos.x, h.mv.pos.z);
    appendStr(C.names[i].empty() ? (h.kit < NUM_HERO_KITS ? heroDef(h.kit).name : "") : C.names[i].c_str()); C.json += '}'; }
  appendf("],\"structs\":[");
  for (int i = 0; i < MAX_STRUCTURES; i++) { const Structure& x = s.structures[i]; appendf("%s{\"alive\":%d,\"vulnerable\":%d,\"hp\":%.3f,\"x\":%.0f}", i ? "," : "", x.alive, x.vulnerable, x.hp / x.maxHp, x.pos.x); }
  appendf("],\"minions\":["); bool f = true;
  for (const Minion& m : s.minions) if (m.alive) { appendf("%s[%.0f,%.0f,%d]", f ? "" : ",", m.pos.x, m.pos.z, m.team); f = false; }
  if (s.titan.alive) appendf("],\"titan\":{\"x\":%.0f,\"z\":%.0f,\"team\":%d,\"hp\":%.3f}", s.titan.pos.x, s.titan.pos.z, s.titan.team, s.titan.hp / s.titan.maxHp); else appendf("],\"titan\":null");
  appendf(",\"aim\":{\"enemy\":%s,\"dist\":%.1f}}", C.aim.target != ID_NONE ? "true" : "false", C.aim.dist);
  jsHud(C.json.c_str()); jsListener(C.rig.cam.pos.x, C.rig.cam.pos.y, C.rig.cam.pos.z, yawOf(C.rig.cam.forward));
}

void sendData() {
  C.json = "{\"heroes\":[";
  for (int i = 0; i < NUM_HERO_KITS; i++) { const HeroDef& h = heroDef(i); if (i) C.json += ',';
    const char* kv[][2] = {{"id", h.id}, {"name", h.name}, {"title", h.title}, {"role", h.role}, {"blurb", h.blurb}}; C.json += '{';
    for (auto& k : kv) { appendStr(k[0]); C.json += ':'; appendStr(k[1]); C.json += ','; }
    appendf("\"difficulty\":%d,\"ranged\":%s,\"color\":%u,\"accent\":%u,\"passive\":{\"name\":", h.difficulty, h.ranged ? "true" : "false", h.color, h.accent);
    appendStr(h.passiveName); C.json += ",\"desc\":"; appendStr(h.passiveDesc); C.json += "},\"abilities\":[";
    for (int k = 0; k < 5; k++) { if (k) C.json += ','; C.json += "{\"name\":"; appendStr(h.ability[k].name); C.json += ",\"desc\":"; appendStr(h.ability[k].desc); appendf(",\"cd\":%.1f}", h.ability[k].cooldown); }
    C.json += "]}"; }
  C.json += "],\"augments\":[";
  for (int i = 0; i < augmentCount(); i++) { const AugmentDef& a = augmentDef(i); if (i) C.json += ','; C.json += "{\"id\":"; appendStr(a.id); C.json += ",\"name\":"; appendStr(a.name); C.json += ",\"desc\":"; appendStr(a.desc); appendf(",\"rarity\":%d}", a.rarity); }
  C.json += "]}"; jsData(C.json.c_str());
}

EM_BOOL frameLoop(double now, void*) {
  if (!C.ready) return EM_TRUE;
  float dt = clamp(float((now - C.last) * .001), .0005f, .1f); C.last = now; C.time += dt; C.fps = lerp(C.fps, 1 / dt, .05f);
  Session& S = *C.session; int me = S.localHero();
  for (float& f : C.flash) f = std::max(0.f, f - dt * 6);
  C.hurt = std::max(0.f, C.hurt - dt * 1.4f);

  // Input -> intent. Sticks and touch slow down over targets; the mouse never does.
  bool assisted = C.aimAssist && C.in.device != 0; float slow = assisted ? 1 - .55f * C.rig.friction : 1;
  C.rig.look(C.in.lx * slow, C.in.ly * slow); C.in.lx = C.in.ly = 0;
  if (me >= 0 && C.autopilot) {  // follow the bot's eyes
    const MoveState& m = S.cur().heroes[me].mv; C.rig.yaw = lerpAngle(C.rig.yaw, m.yaw, damp(9, dt)); C.rig.pitch = lerp(C.rig.pitch, clamp(m.pitch, -.6f, .4f) - .1f, damp(6, dt));
  } else if (me >= 0) {
    Vec3 f{std::cos(C.rig.yaw), 0, std::sin(C.rig.yaw)}, r{-f.z, 0, f.x};
    float mx = C.in.mx, my = C.in.my, l = std::sqrt(mx * mx + my * my); if (l > 1) { mx /= l; my /= l; }
    InputCmd cmd; Vec3 mv = f * my + r * mx; cmd.moveX = mv.x; cmd.moveZ = mv.z; cmd.yaw = C.rig.yaw; cmd.pitch = C.rig.pitch; cmd.aim = C.aim.point; cmd.buttons = u16(C.in.buttons);
    S.setInput(cmd);
  }
  S.setPaused(C.paused); S.update(now);
  const MatchState& s = S.cur();
  handleEvents(); buildActors();

  FrameInput& F = C.frame; F.state = &s; F.world = &S.world(); F.time = float(C.time); F.dt = dt; F.debris = &C.debris.instances();
  F.sunder = sundering(s) ? saturate((F.tickF - float(s.sunderStart)) / float(SUNDER_TICKS)) : 0;
  bool dead = me >= 0 && !s.heroes[me].alive; C.grey += ((dead ? 1.f : 0.f) - C.grey) * damp(4, dt); F.hurt = C.hurt; F.deathGrey = C.grey;

  if (C.preview >= 0 && C.mode == Mode::Attract) {
    ActorView a; a.model = u8(C.preview); a.team = BLUE; a.anim = AN_IDLE; a.animTime = float(C.time); a.pos = kPreviewPos; a.yaw = 0; a.height = heroDef(C.preview).height; a.id = 999; a.label = nullptr;
    F.actors.push_back(a); C.rig.showcase(a.pos, a.height, float(C.time)); F.localPos = a.pos;
  } else if (me >= 0) {
    MoveState m = S.localMove(); float height = heroDef(s.heroes[me].kit).height; Vec3 feet = dead ? s.heroes[me].mv.pos : m.pos;
    if (dead) for (int i = 0; i < 5; i++) { int k = (me / 5) * 5 + (me + 1 + i) % 5; if (s.heroes[k].alive) { for (auto& a : F.actors) if (a.id == heroId(k)) feet = a.pos; break; } }  // spectate an ally
    C.rig.follow(feet, height, S.world(), s, dt, saturate(length(Vec3{m.vel.x, 0, m.vel.z}) / 9)); F.localPos = feet;
    AimResult wide = C.rig.aim(F.actors, S.world(), feet, 1); C.rig.friction += ((wide.target != ID_NONE ? 1.f : 0.f) - C.rig.friction) * damp(12, dt);
    C.aim = assisted ? wide : C.rig.aim(F.actors, S.world(), feet, .12f);
  } else { C.rig.attract(s, S.world(), float(C.time), dt); F.localPos = C.rig.cam.pos + C.rig.cam.forward * 15; }

  C.debris.step(dt, S.world(), s.tick); C.vfx.update(F, dt);
  C.rig.finish(float(C.w) / float(std::max(1, C.h)), C.vfx.shakeOffset() * C.shake, C.vfx.shakeRoll() * C.shake); F.cam = C.rig.cam;
  C.renderer.render(F, C.vfx);

  // The verdict and awards are captured synchronously by the ended callback.
  if (now - C.hudAt > 66 || (s.phase == PH_ENDED && !C.endedSent && me >= 0)) { C.hudAt = now; sendHud(); }
  if (s.phase == PH_ENDED) {
    if (C.mode == Mode::Attract) {
      // Simulation ticks stop at endTick. Run the victory pose timer on the frame clock.
      if (!C.attractRestart) C.attractRestart = now + 6000;
      if (now >= C.attractRestart) startAttract();
    } else if (!C.endedSent) { C.endedSent = true; jsState("ended"); }
  }
  return EM_TRUE;
}
int debrisBudget(Quality q) { return q == Q_LOW ? 220 : q == Q_MEDIUM ? 600 : q == Q_HIGH ? 1400 : 2200; }
}  // namespace

extern "C" {
EMSCRIPTEN_KEEPALIVE int sg_boot(int w, int h, int quality) {
  EmscriptenWebGLContextAttributes a; emscripten_webgl_init_context_attributes(&a); a.majorVersion = 2; a.antialias = false; a.alpha = false; a.depth = false; a.stencil = false;
  a.powerPreference = EM_WEBGL_POWER_PREFERENCE_HIGH_PERFORMANCE; a.enableExtensionsByDefault = true;
  auto ctx = emscripten_webgl_create_context("#game", &a); if (ctx <= 0) return 0; emscripten_webgl_make_context_current(ctx);
  C.w = w; C.h = h; C.quality = Quality(clamp(quality, 0, 3));
  if (!C.renderer.init(w, h, C.quality) || !C.vfx.init(C.quality)) return 0;
  C.debris.setBudget(debrisBudget(C.quality)); loadModels(); sendData(); startAttract();
  C.last = emscripten_get_now(); C.ready = true; emscripten_request_animation_frame_loop(frameLoop, nullptr); return 1;
}
EMSCRIPTEN_KEEPALIVE void sg_resize(int w, int h) { C.w = std::max(1, w); C.h = std::max(1, h); if (C.ready) C.renderer.resize(C.w, C.h); }
EMSCRIPTEN_KEEPALIVE void sg_start_solo(int kit, int difficulty, u32 seed) {
  MatchConfig cfg; cfg.seed = seed ? seed : 1; cfg.difficulty = u8(clamp(difficulty, 0, 3)); cfg.slots[0] = {u8(kit < 0 ? KIT_NONE : kit), 0};
  beginSession(makeLocalSession(cfg, 0), Mode::Solo);
}
EMSCRIPTEN_KEEPALIVE void sg_start_net(int slot) {
  auto n = makeNetSession(slot, [](const u8* p, size_t l) { jsNetSend(p, int(l)); }); NetSessionBase* raw = n.get(); beginSession(std::move(n), Mode::Net); C.net = raw;
}
EMSCRIPTEN_KEEPALIVE void sg_net_receive(const u8* p, int n) { if (C.net) C.net->receive(p, size_t(n)); }
EMSCRIPTEN_KEEPALIVE void sg_quit() { for (auto& n : C.names) n.clear(); startAttract(); }
EMSCRIPTEN_KEEPALIVE void sg_input(float mx, float my, float lx, float ly, int buttons, int device) { C.in.mx = mx; C.in.my = my; C.in.lx += lx; C.in.ly += ly; C.in.buttons = buttons; C.in.device = device; }
EMSCRIPTEN_KEEPALIVE void sg_option(const char* k, const char* v) {
  float f = float(atof(v)); std::string key(k);
  if (key == "quality") { C.quality = Quality(clamp(int(f), 0, 3)); if (C.ready) { C.renderer.setQuality(C.quality); C.vfx.setQuality(C.quality); C.debris.setBudget(debrisBudget(C.quality)); } }
  else if (key == "fov") C.rig.fov = clamp(f, 50.f, 95.f) * PI / 180; else if (key == "shake") C.shake = saturate(f); else if (key == "aimassist") C.aimAssist = f > 0;
  else if (key == "autopilot" && C.session) { C.autopilot = f > 0; C.session->testDrive(C.autopilot, 0); }
  else if (key == "skip" && C.session) { C.session->testDrive(C.autopilot, clamp(f, 0.f, 1200.f)); C.renderer.resetWorld(); C.vfx.reset(); C.debris.reset(); }
  else if (key == "pause") C.paused = f > 0 && C.mode == Mode::Solo; else if (key == "preview") C.preview = clamp(int(f), -1, NUM_HERO_KITS - 1);
  else if (key.rfind("name:", 0) == 0) { int i = atoi(k + 5); if (i >= 0 && i < MAX_HEROES) C.names[i] = std::string(v).substr(0, 20); }
}
}
int main() { return 0; }
