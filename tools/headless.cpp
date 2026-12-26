// Balancing tool: plays whole matches without graphics, many at once, and says what happened.
//   sg_headless [--matches 20] [--seed 1] [--threads auto] [--diff 1 | --blue 3 --red 0] [--kits 0,-,2,-,-,5,-,-,-,-]
//               [--minutes 21] [--set D.knob=value ...] [--timeline [index]] [--watch hero] [--probe] [--human] [--verify] [--sim-bots] [--json [file]] [--quiet] [--strict]
// Bots are driven from here through Sim::setInput, exactly like players. That gives each team its own difficulty, keeps
// bot memory per match (safe across threads) and lets us time thinking apart from simulation. --sim-bots uses the path
// inside Sim::step instead (one difficulty; one thread unless --threads says otherwise, in case the sim keeps bot memory in a global).
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>
#ifndef __EMSCRIPTEN__
#include <thread>
#endif
#include "sim/bot_internal.h"
#include "sim/combat.h"
using namespace sg;

namespace {
using Clock = std::chrono::steady_clock;
double msSince(Clock::time_point t) { return std::chrono::duration<double, std::milli>(Clock::now() - t).count(); }
const char* kDiff[4] = {"recruit", "veteran", "warlord", "nightmare"};
const char* kSlot[SLOT_COUNT] = {"B", "1", "2", "3", "U", "dash"};
const char* kEpoch[4] = {"GENESIS", "FRACTURE", "INFERNO", "ASCENSION"};

// A controlled pressure test, separate from bot win rates. Every ordered
// matchup starts 6 m apart at level eight, with basics held, no ultimates,
// and aimed non-disengage skills every half-second when ready.
float skirmish(int first, int victim, int count) {
  MatchConfig cfg;
  cfg.slots[0].kit = u8(first);
  cfg.slots[5].kit = u8(victim);
  cfg.seed = 1 + first * NUM_HERO_KITS + victim;
  Sim sim;
  sim.init(cfg);
  auto& s = sim.s;
  s.tick = secs(45); // past opening armour, before the first Sundering
  for (int i = 0; i < MAX_HEROES; ++i) {
    auto& h = s.heroes[i];
    h.alive = i < count || i == 5;
    h.mv.pos = {i == 5 ? 3.f : -3.f, 0, i == 1 ? -2.f : i == 2 ? 2.f : 0};
    h.mv.grounded = 1;
    SimOps(sim).xp(i, 700);
    h.offersQueued = 0;
  }
  for (u32 t = 0; t < secs(20); ++t) {
    int lead = 0;
    while (lead < count && !s.heroes[lead].alive) ++lead;
    if (!s.heroes[5].alive || lead == count) break;
    for (int i : {0, 1, 2, 5}) {
      auto& h = s.heroes[i];
      if (!h.alive) continue;
      auto& enemy = s.heroes[i == 5 ? lead : 5];
      Vec3 delta = enemy.mv.pos - h.mv.pos;
      float range = length(flat(delta));
      InputCmd c;
      c.buttons = BTN_BASIC;
      c.aim = enemy.mv.pos + up(heroDef(enemy.kit).height * .55f);
      c.yaw = yawOf(delta);
      if (range > std::min(9.f, heroDef(h.kit).ability[0].range - .8f)) {
        Vec3 dir = heading(delta);
        c.moveX = dir.x;
        c.moveZ = dir.z;
      }
      if (t % secs(.5f) == 1) {
        constexpr u16 rotation[] = {BTN_1, BTN_1 | BTN_2, BTN_1 | BTN_2, BTN_1 | BTN_2, BTN_1 | BTN_2,
                                    BTN_1 | BTN_3, BTN_1 | BTN_2 | BTN_3, BTN_1 | BTN_2 | BTN_3,
                                    BTN_1 | BTN_3, BTN_1 | BTN_3};
        for (int k = 1; k <= 3; ++k) {
          if (!(rotation[h.kit] & (1 << k)) || h.readyAt[k] > s.tick) continue;
          if (k == 1 && ((h.kit == KITSURA && range < 4) || (h.kit == NYX && range < 5))) continue;
          c.buttons |= u16(1 << k);
          break;
        }
      }
      sim.setInput(i, c);
    }
    sim.step(false);
    for (auto& m : s.minions) m.alive = 0;
    sim.world.events().clear();
    sim.world.dirtyChunks().clear();
  }
  return s.seconds() - 45;
}

void duels() {
  for (int n : {1, 3}) {
    std::vector<float> times;
    for (int a = 0; a < NUM_HERO_KITS; ++a)
      for (int b = 0; b < NUM_HERO_KITS; ++b)
        if (a != b) times.push_back(skirmish(a, b, n));
    std::sort(times.begin(), times.end());
    printf("%dv1, %zu matchups, 20s cap: p25 %.2fs, median %.2fs, p75 %.2fs\n", n, times.size(),
           times[times.size() / 4], times[times.size() / 2], times[3 * times.size() / 4]);
  }
}

struct Options {
  int matches = 20, threads = 0, diff[2] = {DF_VETERAN, DF_VETERAN}, timeline = -1, watch = -1; u32 seed = 1; float minutes = 21;
  std::array<u8, MAX_HEROES> kits; bool duels = false, human = false, probe = false, verify = false, simBots = false, json = false, quiet = false, strict = false; std::string jsonFile;
  Options() { kits.fill(KIT_NONE); }
};

enum Fall { FALL_ENEMY, FALL_DASH, FALL_ABILITY, FALL_JUMP, FALL_FLOOR, FALL_COUNT };
struct HeroResult {
  u8 kit = 0, team = 0; u32 kills = 0, deaths = 0, assists = 0, ringOuts = 0, ringDeaths = 0, level = 1; float dmg = 0, taken = 0, healed = 0, terrain = 0;
  u32 casts[SLOT_COUNT] = {}, presses[SLOT_COUNT] = {}, modeTicks[bot::MODE_COUNT] = {}, falls[FALL_COUNT] = {}; u32 aliveTicks = 0, fightTicks = 0; float walked = 0;
};
struct StuckSpot { u32 seed, tick; u8 hero, kit, mode, why; Vec3 pos; float vx, vz; float ring[8]; };
struct MatchResult {
  u32 seed = 0, ticks = 0, hash = 0; u8 winner = NEUTRAL, epoch = 0; bool finished = false; float seconds = 0, firstBlood = -1; u32 stance[6] = {}, twitch = 0, together[2] = {}, fighting[2] = {}, towers[2] = {}, titanSpawns = 0, titanCaptures[2] = {}, fights = 0;
  bool burned = false;
  float epochAt[4] = {};
  u8 firstTowerLostBy = NEUTRAL;
  u32 siegeHits = 0;
  HeroResult h[MAX_HEROES]; std::vector<StuckSpot> stuck, slips; std::string timeline;
  double botMs = 0, botMax = 0, simMs = 0, simMax = 0; std::array<u32, 64> simHist{};   // 0.125 ms buckets
};
struct Probe { u32 n = 0; float speed = 0, maxSpeed = 0, gravity = 0, carve = 0, life = 0; };
struct Probes { Probe shot[NUM_HERO_KITS][5]; Probe misc[5]; };

void addf(std::string& s, const char* f, ...) __attribute__((format(printf, 2, 3)));
void addf(std::string& s, const char* f, ...) { char b[512]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); s += b; }

std::string who(const MatchState& s, EntityId e) {
  std::string r;
  if (isHero(e)) addf(r, "%s:%s", s.heroes[e].team == BLUE ? "B" : "R", heroDef(s.heroes[e].kit).id);
  else if (isMinion(e)) r = "minion"; else if (isStructure(e)) { static const char* n[] = {"outer", "inner", "gate"}; addf(r, "%s %s", e - ID_STRUCTURE < 3 ? "blue" : "red", n[(e - ID_STRUCTURE) % 3]); }
  else if (e == ID_TITAN) r = "titan"; else if (e == ID_NONE) r = "the rift"; else r = "turret";
  return r;
}
void stamp(std::string& t, const MatchState& s) { int n = int(s.seconds()); addf(t, "[%02d:%02d] ", n / 60, n % 60); }

/// One text row of the lane: towers and gates, minions, heroes (upper case = blue initial, lower case = red).
void laneRow(std::string& out, const MatchState& s, const std::vector<BotMemory>* mem = nullptr) {
  char row[82]; std::memset(row, '.', 81); row[81] = 0;
  auto col = [](float x) { return clamp(int((x + 81) / 2), 0, 80); };
  for (const Minion& m : s.minions) if (m.alive) row[col(m.pos.x)] = m.team == BLUE ? '>' : '<';
  for (const Structure& x : s.structures) if (x.alive) row[col(x.pos.x)] = x.type == SX_GATE ? '#' : 'I';
  if (s.titan.alive) row[col(s.titan.pos.x)] = '@';
  for (const Hero& h : s.heroes) if (h.alive) { char c = heroDef(h.kit).id[0]; row[col(h.mv.pos.x)] = h.team == BLUE ? char(c - 32) : c; }
  int up[2] = {}; for (const Hero& h : s.heroes) up[h.team == RED] += h.alive;
  stamp(out, s); addf(out, "|%s| %dv%d  %u-%u", row, up[0], up[1], s.teamKills[0], s.teamKills[1]);
  if (mem) {
    static const char* sn[] = {"hold", "engage", "retreat", "push", "defend", "titan"}; bot::Mem b[2]; for (int t = 0; t < 2; t++) std::memcpy(static_cast<void*>(&b[t]), (*mem)[size_t(t * TEAM_SIZE)].data, sizeof b[t]);
    addf(out, "  %s %.0f%s / %s %.0f%s", sn[b[0].stance % 6], b[0].anchor, b[0].dive ? "!" : "", sn[b[1].stance % 6], -b[1].anchor, b[1].dive ? "!" : "");
  }
  out += "  towers"; for (int i : {2, 1, 0, 3, 4, 5}) addf(out, " %d", int(std::ceil(100 * std::max(0.f, s.structures[i].hp) / std::max(1.f, s.structures[i].maxHp))));
  addf(out, "  depth %.1f\n", s.depth);
}

void narrate(std::string& t, const MatchState& s, const GameEvent& e) {
  switch (e.type) {
    case EV_DEATH: if (!isHero(e.dst)) return; stamp(t, s); addf(t, "%s killed by %s%s\n", who(s, e.dst).c_str(), who(s, e.src).c_str(), e.sub == 1 ? "  RING-OUT" : ""); return;
    case EV_CAST: if (e.slot != SLOT_ULT || e.kit >= NUM_HERO_KITS) return; stamp(t, s); addf(t, "%s casts %s\n", who(s, e.src).c_str(), heroDef(e.kit).ability[4].name); return;
    case EV_STRUCTURE_DOWN: stamp(t, s); addf(t, "*** %s falls\n", who(s, e.dst).c_str()); return;
    case EV_SUNDER_WARN: stamp(t, s); t += "~~~ sundering\n"; return;
    case EV_EPOCH: stamp(t, s); addf(t, "=== %s\n", kEpoch[e.sub & 3]); return;
    case EV_TITAN_SPAWN: stamp(t, s); t += "@@@ titan rises\n"; return;
    case EV_TITAN_CAPTURED: stamp(t, s); addf(t, "@@@ titan taken by %s\n", e.team == BLUE ? "blue" : "red"); return;
    case EV_SUDDEN_DEATH: stamp(t, s); t += "!!! sudden death\n"; return;
    default: return;
  }
}

u32 mix(u32 h, float v) { u32 b; std::memcpy(&b, &v, 4); return hash32(h * 31 + b); }

// Use the same movement, terrain avoidance and card choices on every difficulty.
// Roll aim independently of both teams. One quarter of aim samples are on
// target. Spread, travel time, melee arcs and splash still affect actual hits.
struct ScriptedPlayer {
  Rng rng;
  u32 abilityAt = 0, sampleAt = 0;
  float error = 0;
  InputCmd play(const MatchState& s, const World& w, BotMemory& memory) {
    auto cmd = botThink(s, w, 0, DF_VETERAN, memory, rng);
    cmd.buttons &= BTN_DASH | BTN_JUMP | BTN_AUG1 | BTN_AUG2 | BTN_AUG3;
    const auto& h = s.heroes[0];
    if (!h.alive) return cmd;
    bot::Mem m;
    std::memcpy(static_cast<void*>(&m), memory.data, sizeof m);
    EntityId target = m.shoot != ID_NONE ? m.shoot : m.target;
    if (target == ID_NONE) return cmd;
    Vec3 eye = h.mv.pos + Vec3{0, heroDef(h.kit).height * .62f, 0};
    Vec3 aim = bot::entityPos(s, target) + Vec3{0, bot::entityHeight(s, target) * .55f, 0};
    float range = distance(aim, eye);
    if (range > 30) return cmd;
    if (s.tick >= sampleAt) {
      sampleAt = s.tick + secs(.25f);
      error = rng.below(4) == 0 ? 0 : (rng.below(2) ? 1 : -1) * rng.range(1.1f, 3.5f);
    }
    Vec3 delta = aim - eye;
    cmd.aim = aim + normalize(Vec3{-delta.z, 0, delta.x}, {0, 0, 1}) * error;
    cmd.yaw = yawOf(cmd.aim - eye);
    cmd.pitch = std::atan2(cmd.aim.y - eye.y, distXZ(cmd.aim, eye));
    if (m.shoot != ID_NONE) cmd.buttons |= BTN_BASIC;
    if (s.tick >= abilityAt && h.castUntil <= s.tick && h.mv.dashUntil <= s.tick) {
      for (int k : {4, 1, 2, 3}) {
        if ((k == 4 && h.level < 5) || h.readyAt[k] > s.tick || !h.charges[k]) continue;
        auto& a = heroDef(h.kit).ability[k];
        if (range > std::max(a.range + a.radius, 9.f)) continue;
        float travel = bot::travelOf(h.kit, k);
        if (travel && !bot::landingSafe(w, h.mv.pos, dirFromYawPitch(cmd.yaw + (travel < 0 ? PI : 0), 0), std::abs(travel))) continue;
        cmd.buttons |= u16(1 << k);
        abilityAt = s.tick + secs(4);
        break;
      }
    }
    return cmd;
  }
};

MatchResult play(const Options& o, u32 seed, bool timeline, Probes* probes) {
  auto sim = std::make_unique<Sim>(); MatchConfig cfg; cfg.seed = seed; cfg.difficulty = o.diff[0] == o.diff[1] ? u8(o.diff[0]) : u8(DF_VETERAN);  // neutral damage for skill A/B
  for (int i = 0; i < MAX_HEROES; i++) { cfg.slots[i].kit = o.kits[size_t(i)]; cfg.slots[i].isBot = 1; }
  if (o.human) cfg.slots[0].isBot = 0;
  ScriptedPlayer player{Rng(hash32(seed + 81) | 1)};
  sim->init(cfg);
  std::vector<BotMemory> mem(MAX_HEROES); Rng rng(hash32(seed) | 1); MatchState& s = sim->s; MatchResult r; r.seed = seed;
  StuckSpot edge[MAX_HEROES] = {}; Vec3 mark[MAX_HEROES]; u32 markTick[MAX_HEROES] = {}, want[MAX_HEROES] = {}, count[MAX_HEROES] = {}; bool sawStructs = false; Vec3 last[MAX_HEROES], wish[MAX_HEROES]; u16 prev[MAX_HEROES] = {}; u32 oldReady[MAX_HEROES][SLOT_COUNT] = {}, castAt[MAX_HEROES] = {}, jumpAt[MAX_HEROES] = {}, groundAt[MAX_HEROES] = {}; u8 why[MAX_HEROES] = {}; u8 castSlot[MAX_HEROES] = {};
  u8 structUp[MAX_STRUCTURES]; u32 lastFight = 0; std::vector<u16> serials(MAX_PROJECTILES, 0xFFFF);
  for (int i = 0; i < MAX_STRUCTURES; i++) structUp[i] = s.structures[i].alive;
  for (int i = 0; i < MAX_HEROES; i++) { r.h[i].kit = s.heroes[i].kit; r.h[i].team = s.heroes[i].team; last[i] = mark[i] = s.heroes[i].mv.pos; }
  const u32 cap = secs(o.minutes * 60);
  while (s.phase != PH_ENDED && r.ticks < cap) {
    InputCmd in[MAX_HEROES]; auto t0 = Clock::now();
    if (o.human) {
      in[0] = player.play(s, sim->world, mem[0]);
      sim->setInput(0, in[0]);
    }
    if (!o.simBots) {
      for (int i = o.human; i < MAX_HEROES; i++) in[i] = botThink(s, sim->world, i, o.diff[i >= TEAM_SIZE], mem[size_t(i)], rng);
      for (int i = 0; i < MAX_HEROES; i++) sim->setInput(i, in[i]);
    }
    double tb = msSince(t0); auto t1 = Clock::now();
    sim->step(o.simBots); sim->world.events().clear(); sim->world.dirtyChunks().clear();
    double ts = msSince(t1); r.ticks++;
    r.botMs += tb; r.simMs += ts; if (r.ticks > 90) { r.botMax = std::max(r.botMax, tb); r.simMax = std::max(r.simMax, ts); }   // ignore warm-up in the worst case
    r.simHist[size_t(std::min(63, int(ts * 8)))]++;

    for (const GameEvent& e : sim->events()) {
      if (e.type == EV_DEATH && isHero(e.dst)) { if (r.firstBlood < 0) r.firstBlood = s.seconds(); if (e.sub == 1) {   // whose fault was it?
          int v = e.dst; r.h[v].ringDeaths++;
          bool shoved = e.src != ID_NONE && e.src != e.dst; r.h[v].falls[shoved ? FALL_ENEMY : why[v]]++;
          if (!shoved) { edge[v].why = why[v]; r.slips.push_back(edge[v]); }
        } }
      if (e.type == EV_DAMAGE && isHero(e.src) && isHero(e.dst)) { if (s.tick - lastFight > secs(6)) r.fights++; lastFight = s.tick; }
      if (e.type == EV_TITAN_SPAWN) r.titanSpawns++;
      if (e.type == EV_TITAN_CAPTURED && e.team < 2) r.titanCaptures[e.team]++;
      if (e.type == EV_EPOCH && e.sub < 4) r.epochAt[e.sub] = s.seconds();
      if (e.type == EV_DAMAGE && isStructure(e.dst) && isMinion(e.src) && e.slot == MP_SIEGE_SHELL)
        ++r.siegeHits;
      if (e.type == EV_STRUCTURE_DOWN && isStructure(e.dst)) {
        if (r.firstTowerLostBy == NEUTRAL) r.firstTowerLostBy = s.structures[e.dst - ID_STRUCTURE].team;
        if (e.src == ID_NONE && s.structures[e.dst - ID_STRUCTURE].type == SX_GATE) r.burned = true;
      }
      sawStructs |= e.type == EV_STRUCTURE_DOWN;
      if (timeline) narrate(r.timeline, s, e);
    }
    for (int i = 0; i < MAX_STRUCTURES; i++) if (structUp[i] && !s.structures[i].alive) {
      structUp[i] = 0; r.towers[i < 3 ? 1 : 0]++;
      if (timeline && !sawStructs) { stamp(r.timeline, s); addf(r.timeline, "*** %s falls\n", who(s, structureId(i)).c_str()); }
    }
    if (timeline && r.ticks % secs(10) == 0) laneRow(r.timeline, s, o.simBots ? nullptr : &mem);
    if (timeline && o.watch >= 0 && r.ticks % 15 == 0 && s.heroes[o.watch].alive) {
      static const char* mn[] = {"hold", "fight", "retreat", "siege", "farm", "relic", "titan", "home"}; static const char* sn[] = {"HOLD", "ENGAGE", "RETREAT", "PUSH", "DEFEND", "TITAN"};
      bot::Mem m; std::memcpy(static_cast<void*>(&m), mem[size_t(o.watch)].data, sizeof m); const Hero& h = s.heroes[o.watch];
      stamp(r.timeline, s); addf(r.timeline, "  %-10s hp %3.0f%% at (%5.1f %4.1f %5.1f) %-7s team %-7s anchor %5.1f%s target %-10s shoot %-12s cast %s stuck %d move (%.1f %.1f) btn %x\n", who(s, heroId(o.watch)).c_str(), 100 * bot::hpFrac(h), h.mv.pos.x, h.mv.pos.y, h.mv.pos.z, mn[m.mode % bot::MODE_COUNT], sn[m.stance % 6], m.anchor, m.dive ? " dive" : "", m.target == ID_NONE ? "-" : who(s, m.target).c_str(), m.shoot == ID_NONE ? "-" : who(s, m.shoot).c_str(), m.pendSlot < SLOT_COUNT ? kSlot[m.pendSlot] : "-", m.stuck, in[o.watch].moveX, in[o.watch].moveZ, in[o.watch].buttons);
    }
    if (probes) for (int n = 0; n < MAX_PROJECTILES; n++) {
      const Projectile& p = s.projectiles[n]; if (!p.alive) { serials[size_t(n)] = 0xFFFF; continue; }
      if (serials[size_t(n)] == p.serial) continue;
      serials[size_t(n)] = p.serial;
      Probe* q = p.kit < NUM_HERO_KITS && p.slot < 5 ? &probes->shot[p.kit][p.slot] : p.kit == KIT_NONE && p.slot < 5 ? &probes->misc[p.slot] : nullptr; if (!q) continue;
      float v = length(p.vel); q->n++; q->speed += v; q->maxSpeed = std::max(q->maxSpeed, v); q->gravity += p.gravity; q->carve += p.carve; q->life += (p.dieTick - p.bornTick) * DT;
    }

    bool shaking = sundering(s);
    if (!o.simBots) for (int t = 0; t < 2; t++) {   // of the bots fighting, how many are on the most popular target?
      int on[TEAM_SIZE] = {}, n = 0, top = 0;
      for (int i = t * TEAM_SIZE; i < (t + 1) * TEAM_SIZE; i++) { bot::Mem m; std::memcpy(static_cast<void*>(&m), mem[size_t(i)].data, sizeof m); if (s.heroes[i].alive && m.mode == bot::MODE_FIGHT && isHero(m.target)) { n++; top = std::max(top, ++on[m.target % TEAM_SIZE]); } }
      if (n >= 3) { r.fighting[t] += u32(n); r.together[t] += u32(top); }
    }
    for (int i = 0; i < MAX_HEROES; i++) {
      const Hero& h = s.heroes[i]; HeroResult& q = r.h[i];
      for (int k = 0; k < SLOT_COUNT; k++) {
        if (h.readyAt[k] > s.tick && h.readyAt[k] > oldReady[i][k] + 3 && oldReady[i][k] <= s.tick) { q.casts[k]++; castAt[i] = s.tick; castSlot[i] = u8(k); }   // cooldown edges: counts real uses, not recasts or turret shots
        oldReady[i][k] = h.readyAt[k];
        static const u16 btn[SLOT_COUNT] = {BTN_BASIC, BTN_1, BTN_2, BTN_3, BTN_ULT, BTN_DASH};
        q.presses[k] += (in[i].buttons & btn[k]) && !(prev[i] & btn[k]);
      }
      if ((in[i].buttons & BTN_JUMP) && h.mv.grounded) jumpAt[i] = s.tick;
      if (h.mv.grounded) {
        groundAt[i] = s.tick; u8 mode; std::memcpy(&mode, &reinterpret_cast<const bot::Mem*>(mem[size_t(i)].data)->mode, 1);
        edge[i] = {seed, s.tick, u8(i), h.kit, mode, 0, h.mv.pos, in[i].moveX, in[i].moveZ, {h.mv.vel.x, h.mv.vel.y, h.mv.vel.z}};   // last footing
      }
      else if (s.tick - groundAt[i] == 4)   // feet left the floor: what were they doing just then? Later rescue attempts do not count.
        why[i] = castAt[i] && castAt[i] + secs(.6f) > groundAt[i] && castSlot[i] ? (castSlot[i] == SLOT_DASH ? FALL_DASH : FALL_ABILITY) : jumpAt[i] && jumpAt[i] + 8 > groundAt[i] ? FALL_JUMP : FALL_FLOOR;
      prev[i] = in[i].buttons;
      if (!h.alive) { mark[i] = last[i] = h.mv.pos; markTick[i] = r.ticks; want[i] = count[i] = 0; continue; }
      Vec3 now{in[i].moveX, 0, in[i].moveZ}; if (length(now) > .4f && length(wish[i]) > .4f && dot(now, wish[i]) < 0) r.twitch++;
      wish[i] = now; q.aliveTicks++; q.walked += std::min(distXZ(h.mv.pos, last[i]), 1.f); last[i] = h.mv.pos;
      if (h.lastHitTick && s.tick - h.lastHitTick < secs(3)) q.fightTicks++;
      const bot::Mem* bm = reinterpret_cast<const bot::Mem*>(mem[size_t(i)].data); u8 mode; std::memcpy(&mode, &bm->mode, 1); if (mode < bot::MODE_COUNT) q.modeTicks[mode]++;
      u8 st; std::memcpy(&st, &bm->stance, 1); if (st < 6) r.stance[st]++;
      // Stuck: eight seconds inside a one metre circle while trying to travel, far from the team's line, or frozen mid-fight.
      float anchor; std::memcpy(&anchor, &bm->anchor, 4);
      count[i]++; want[i] += mode != bot::MODE_FIGHT ? std::hypot(in[i].moveX, in[i].moveZ) > .5f || (mode == bot::MODE_HOLD && std::fabs(h.mv.pos.x * teamDir(h.team) - anchor) > 22) : std::hypot(in[i].moveX, in[i].moveZ) < .05f;
      if (shaking || distance(h.mv.pos, mark[i]) > 1) { mark[i] = h.mv.pos; markTick[i] = r.ticks; want[i] = count[i] = 0; }
      else if (r.ticks - markTick[i] >= secs(8)) {
        if (want[i] * 10 > count[i] * 6) {
          StuckSpot q{seed, s.tick, u8(i), h.kit, mode, 0, h.mv.pos, in[i].moveX, in[i].moveZ, {}};
          for (int k = 0; k < 8; k++) { Vec3 d = dirFromYawPitch(k * TAU / 8, 0); q.ring[k] = sim->world.navHeight(h.mv.pos.x + d.x * 1.7f, h.mv.pos.z + d.z * 1.7f) - h.mv.pos.y; }
          r.stuck.push_back(q);
        }
        markTick[i] = r.ticks; want[i] = count[i] = 0;
      }
      r.hash = mix(mix(r.hash, h.mv.pos.x + h.hp), h.mv.pos.z);
    }
  }
  r.finished = s.phase == PH_ENDED; r.winner = s.winner; r.epoch = s.epoch; r.seconds = s.seconds(); r.hash = hash32(r.hash ^ sim->world.hash());
  for (int i = 0; i < MAX_HEROES; i++) {
    const Hero& h = s.heroes[i]; HeroResult& q = r.h[i];
    q.kills = h.kills; q.deaths = h.deaths; q.assists = h.assists; q.ringOuts = h.ringOuts; q.level = h.level; q.dmg = h.dmgDealt; q.taken = h.dmgTaken; q.healed = h.healed; q.terrain = h.terrainBroken;
  }
  if (timeline) { laneRow(r.timeline, s); stamp(r.timeline, s); addf(r.timeline, "end: %s\n", !r.finished ? "time cap reached" : r.winner == BLUE ? "blue wins" : r.winner == RED ? "red wins" : "draw"); }
  return r;
}

/// 95% interval for a proportion (Wilson).
void wilson(double w, double n, double& lo, double& hi) {
  if (n <= 0) { lo = 0; hi = 1; return; }
  double z = 1.96, p = w / n, d = 1 + z * z / n, c = p + z * z / (2 * n), e = z * std::sqrt(p * (1 - p) / n + z * z / (4 * n * n)); lo = (c - e) / d; hi = (c + e) / d;
}

struct KitTotal { double n = 0, decided = 0, wins = 0, k = 0, d = 0, a = 0, dmg = 0, taken = 0, heal = 0, terrain = 0, ring = 0, ringD = 0, minutes = 0, fight = 0, alive = 0, casts[SLOT_COUNT] = {}, presses[SLOT_COUNT] = {}, falls[FALL_COUNT] = {}; };

int usage(const char* bad) {
  if (bad) fprintf(stderr, "unknown or incomplete option: %s\n", bad);
  fprintf(stderr,
          "sg_headless: play matches without graphics and report balance\n"
          "  --matches N      how many (20); seeds run from --seed upward\n"
          "  --seed S         first seed (1)\n"
          "  --threads T      worker threads (all cores)\n"
          "  --diff D         both teams: 0 recruit, 1 veteran, 2 warlord, 3 nightmare (1)\n"
          "  --blue D --red D per-team difficulty\n"
          "  --kits a,b,...   10 kit ids or names, blue first; '-' = random; fewer than 10 leaves the rest random\n"
          "  --minutes M      stop a match after M minutes (21)\n"
          "  --set D.knob=V   change a tunable of difficulty D (bot_tuning.cpp), or D=E to copy row E to D, for self-play A/B:\n"
          "                   --blue 3 --red 2 --set 2=3 --set 2.dodge=0   asks what dodging is worth at nightmare\n"
          "  --timeline [I]   print a text timeline of match I (0)\n"
          "  --watch H        add hero H's decisions (0-9) to the timeline, twice a second\n"
          "  --duels         run isolated 1v1 and 3v1 pressure tests instead of matches\n"
          "  --human         scripted slot 0, veteran footwork, 25%% on-target aim, one ability every 4s\n"
          "  --probe          print real projectile speeds and ability ranges against the bots' hint table\n"
          "  --verify         replay the first match and check it is identical\n"
          "  --sim-bots       use the sim's own bot loop (one difficulty, one thread)\n"
          "  --json [FILE]    machine-readable report to FILE, or to stdout instead of the tables\n"
          "  --strict         exit 1 on nondeterminism, stuck bots or a 5 ms step (time it with --threads 1)\n"
          "  --quiet          no progress\n");
  return 2;
}
bool number(const char* t, double& v) { char* e; v = strtod(t, &e); return e != t && !*e; }

bool parse(int argc, char** argv, Options& o, int& code) {
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i]; double v = 0; bool more = i + 1 < argc, num = more && number(argv[i + 1], v);
    auto need = [&](double lo, double hi) { if (!num || v < lo || v > hi) { code = usage(argv[i]); return false; } i++; return true; };
    if (a == "--matches") { if (!need(1, 1e6)) return false; o.matches = int(v); }
    else if (a == "--seed") { if (!need(0, 4294967295.)) return false; o.seed = u32(v); }
    else if (a == "--threads") { if (!need(1, 256)) return false; o.threads = int(v); }
    else if (a == "--diff") { if (!need(0, 3)) return false; o.diff[0] = o.diff[1] = int(v); }
    else if (a == "--blue") { if (!need(0, 3)) return false; o.diff[0] = int(v); }
    else if (a == "--red") { if (!need(0, 3)) return false; o.diff[1] = int(v); }
    else if (a == "--minutes") { if (!need(.05, 60)) return false; o.minutes = float(v); }
    else if (a == "--timeline") { o.timeline = 0; if (num) { o.timeline = int(v); i++; } }
    else if (a == "--watch") { if (!need(0, 9)) return false; o.watch = int(v); if (o.timeline < 0) o.timeline = 0; }
    else if (a == "--duels") o.duels = true;
    else if (a == "--human") o.human = true;
    else if (a == "--probe") o.probe = true;
    else if (a == "--verify") o.verify = true;
    else if (a == "--sim-bots") o.simBots = true;
    else if (a == "--quiet") o.quiet = true;
    else if (a == "--strict") o.strict = true;
    else if (a == "--json") { o.json = true; if (more && argv[i + 1][0] != '-') o.jsonFile = argv[++i]; }
    else if (a == "--set" && more) {
      std::string t = argv[++i]; size_t eq = t.find('='); int d = t[0] - '0'; double x; bool ok = eq != std::string::npos && d >= 0 && d < 4 && number(t.c_str() + eq + 1, x);
      if (ok && eq == 1) { ok = x >= 0 && x < 4; if (ok) { bot::kSkill[d] = bot::kSkill[int(x)]; bot::kRules[d] = bot::kRules[int(x)]; } }
      else if (ok) { float* k = t[1] == '.' ? bot::knob(d, t.substr(2, eq - 2).c_str()) : nullptr; ok = k; if (k) *k = float(x); }
      if (!ok) { code = usage(t.c_str()); return false; }
    }
    else if (a == "--kits" && more) {
      std::string list = argv[++i]; size_t at = 0; int slot = 0;
      while (at <= list.size() && slot < MAX_HEROES) {
        size_t end = std::min(list.find(',', at), list.size()); std::string one = list.substr(at, end - at); int kit = -1;
        if (one != "-" && !one.empty()) {
          double k; if (number(one.c_str(), k)) kit = int(k); else for (int n = 0; n < NUM_HERO_KITS; n++) if (one == heroDef(n).id) kit = n;
          if (kit < 0 || kit >= NUM_HERO_KITS) { code = usage(one.c_str()); return false; }
        }
        o.kits[size_t(slot++)] = kit < 0 ? u8(KIT_NONE) : u8(kit); at = end + 1;
      }
    } else { code = a == "--help" || a == "-h" ? (usage(nullptr), 0) : usage(argv[i]); return false; }
  }
  return true;
}
}  // namespace

int main(int argc, char** argv) {
  Options o; int code = 0; if (!parse(argc, argv, o, code)) return code;
  if (o.duels) { duels(); return 0; }
  if (o.simBots) { if (!o.threads) o.threads = 1; if (o.diff[0] != o.diff[1]) { fprintf(stderr, "--sim-bots plays both teams at the blue difficulty\n"); o.diff[1] = o.diff[0]; } }
#ifdef __EMSCRIPTEN__
  o.threads = 1;
#else
  if (!o.threads) o.threads = std::max(1, int(std::thread::hardware_concurrency()));
#endif
  o.threads = std::min(o.threads, o.matches);
  std::vector<MatchResult> res(size_t(o.matches)); std::vector<std::unique_ptr<Probes>> probes; std::atomic<int> next{0}, done{0}; auto start = Clock::now();
  for (int t = 0; t < o.threads; t++) probes.push_back(o.probe ? std::make_unique<Probes>() : nullptr);
  auto work = [&](int t) {
    for (int n; (n = next++) < o.matches;) {
      res[size_t(n)] = play(o, o.seed + u32(n), n == o.timeline, probes[size_t(t)].get()); int d = ++done;
      if (!o.quiet) fprintf(stderr, "\r%d/%d matches", d, o.matches);
    }
  };
#ifdef __EMSCRIPTEN__
  work(0);
#else
  std::vector<std::thread> pool; for (int t = 1; t < o.threads; t++) pool.emplace_back(work, t);
  work(0); for (auto& t : pool) t.join();
#endif
  double wall = msSince(start) / 1000; if (!o.quiet) fprintf(stderr, "\r                              \r");
  bool same = true; if (o.verify) same = play(o, o.seed, false, nullptr).hash == res[0].hash;

  // ---------- Totals ----------
  KitTotal kit[NUM_HERO_KITS], all; double wins[2] = {}, undecided = 0, len = 0, lenMin = 1e9, lenMax = 0, bot = 0, sim = 0, botMax = 0, simMax = 0, ticks = 0, kills = 0, ring = 0, fights = 0, blood = 0, bloodN = 0, towers[2] = {}, titans = 0, titanCap[2] = {};
  double teamK[2] = {}, teamDmg[2] = {}, epochs[4] = {}, modes[bot::MODE_COUNT] = {}, modeSum = 0, stances[6] = {}, twitch = 0, together[2] = {}, fighting[2] = {}; std::array<u32, 64> hist{}; std::vector<StuckSpot> stuck, slips; std::vector<double> lens;
  double inRange = 0, burned = 0, late = 0, comeback = 0, siegeHits = 0;
  double epochAt[4] = {}, reached[4] = {};
  for (const MatchResult& r : res) {
    inRange += r.finished && r.seconds >= 600 && r.seconds < 1080;
    burned += r.burned;
    late += r.seconds >= 1080;
    comeback += r.finished && r.winner < NEUTRAL && r.winner == r.firstTowerLostBy;
    siegeHits += r.siegeHits;
    for (int e = 1; e < 4; ++e) {
      epochAt[e] += r.epochAt[e];
      reached[e] += r.epochAt[e] > 0;
    }
    bool dec = r.finished && r.winner < 2; if (dec) wins[r.winner]++; else undecided++;
    len += r.seconds; lenMin = std::min(lenMin, double(r.seconds)); lenMax = std::max(lenMax, double(r.seconds)); lens.push_back(r.seconds); epochs[r.epoch & 3]++;
    bot += r.botMs; sim += r.simMs; botMax = std::max(botMax, r.botMax); simMax = std::max(simMax, r.simMax); ticks += r.ticks; fights += r.fights; titans += r.titanSpawns;
    if (r.firstBlood >= 0) { blood += r.firstBlood; bloodN++; }
    for (int n = 0; n < 6; n++) stances[n] += r.stance[n];
    twitch += r.twitch; for (int t = 0; t < 2; t++) { together[t] += r.together[t]; fighting[t] += r.fighting[t]; }
    for (int t = 0; t < 2; t++) { towers[t] += r.towers[t]; titanCap[t] += r.titanCaptures[t]; }
    for (size_t b = 0; b < 64; b++) hist[b] += r.simHist[b];
    stuck.insert(stuck.end(), r.stuck.begin(), r.stuck.end()); slips.insert(slips.end(), r.slips.begin(), r.slips.end());
    for (const HeroResult& h : r.h) {
      for (KitTotal* k : {&kit[h.kit % NUM_HERO_KITS], &all}) {
        k->n++; k->decided += dec; k->wins += dec && r.winner == h.team; k->k += h.kills; k->d += h.deaths; k->a += h.assists; k->dmg += h.dmg; k->taken += h.taken; k->heal += h.healed; k->terrain += h.terrain;
        k->ring += h.ringOuts; k->ringD += h.ringDeaths; k->minutes += r.seconds / 60.; k->fight += h.fightTicks; k->alive += h.aliveTicks;
        for (int s = 0; s < SLOT_COUNT; s++) { k->casts[s] += h.casts[s]; k->presses[s] += h.presses[s]; }
        for (int n = 0; n < FALL_COUNT; n++) k->falls[n] += h.falls[n];
      }
      kills += h.kills; ring += h.ringOuts; teamK[h.team == RED] += h.kills; teamDmg[h.team == RED] += h.dmg;
      for (int m = 0; m < bot::MODE_COUNT; m++) { modes[m] += h.modeTicks[m]; modeSum += h.modeTicks[m]; }
    }
  }
  std::sort(lens.begin(), lens.end()); double N = o.matches, p99 = 0; { u64 tot = 0, run = 0; for (u32 b : hist) tot += b; for (size_t b = 0; b < 64; b++) { run += hist[b]; if (double(run) >= double(tot) * .99) { p99 = double(b + 1) / 8; break; } } }
  double decided = wins[0] + wins[1], lo, hi; wilson(wins[0], decided, lo, hi); ticks = std::max(1., ticks);

  for (int e = 1; e < 4; ++e) epochAt[e] /= std::max(1., reached[e]);
  double playerK = 0, playerD = 0;
  for (auto& game : res) { playerK += game.h[0].kills; playerD += game.h[0].deaths; }
  // ---------- JSON ----------
  if (o.json) {
    std::string j; addf(j, "{\"matches\":%d,\"seed\":%u,\"difficulty\":[%d,%d],\"wallSeconds\":%.2f,\"deterministic\":%s,\n", o.matches, o.seed, o.diff[0], o.diff[1], wall, !o.verify ? "null" : same ? "true" : "false");
    if (o.human) addf(j, "\"human\":{\"kills\":%.2f,\"deaths\":%.2f,\"kd\":%.3f,\"teamWinRate\":%.4f},\n", playerK / N, playerD / N, playerK / std::max(1., playerD), wins[0] / N);
    addf(j, "\"objectives\":{\"inRange\":%.0f,\"at18\":%.0f,\"burnDecisions\":%.0f,\"comebacks\":%.0f,\"siegeHitsPerMatch\":%.2f,\"meanEpochSeconds\":[0,%.1f,%.1f,%.1f]},\n",
         inRange, late, burned, comeback, siegeHits / N, epochAt[1], epochAt[2], epochAt[3]);
    addf(j, "\"length\":{\"mean\":%.1f,\"min\":%.1f,\"median\":%.1f,\"max\":%.1f},\"wins\":{\"blue\":%.0f,\"red\":%.0f,\"undecided\":%.0f,\"blueCI\":[%.3f,%.3f]},\n", len / N, lenMin, lens[lens.size() / 2], lenMax, wins[0], wins[1], undecided, lo, hi);
    addf(j, "\"perMatch\":{\"kills\":%.2f,\"ringOuts\":%.2f,\"fights\":%.2f,\"firstBlood\":%.1f,\"unforcedFalls\":%.2f,\"teamKills\":[%.2f,%.2f],\"teamDamage\":[%.0f,%.0f],\"towers\":[%.2f,%.2f],\"titans\":%.2f,\"titanCaptures\":[%.2f,%.2f]},\"endEpoch\":[%.0f,%.0f,%.0f,%.0f],\n", kills / N, ring / N, fights / N, bloodN ? blood / bloodN : -1, (all.ringD - all.falls[0]) / N, teamK[0] / N, teamK[1] / N, teamDmg[0] / N, teamDmg[1] / N, towers[0] / N, towers[1] / N, titans / N, titanCap[0] / N, titanCap[1] / N, epochs[0], epochs[1], epochs[2], epochs[3]);
    addf(j, "\"timing\":{\"botMsPerTick\":%.4f,\"botMaxMs\":%.3f,\"simMsPerTick\":%.4f,\"simP99Ms\":%.3f,\"simMaxMs\":%.3f},\n\"heroes\":[", bot / ticks, botMax, sim / ticks, p99, simMax);
    for (int n = 0; n < NUM_HERO_KITS; n++) {
      const KitTotal& k = kit[n]; double g = std::max(1., k.n), m = std::max(.01, k.minutes), a, b; wilson(k.wins, k.decided, a, b);
      addf(j, "%s\n{\"kit\":\"%s\",\"games\":%.0f,\"winRate\":%.4f,\"winCI\":[%.3f,%.3f],\"kills\":%.2f,\"deaths\":%.2f,\"assists\":%.2f,\"dmgPerMin\":%.1f,\"takenPerMin\":%.1f,\"healPerMin\":%.1f,\"terrain\":%.1f,\"ringOuts\":%.3f,\"ringDeaths\":%.3f,\"castsPerMin\":{", n ? "," : "", heroDef(n).id, k.n, k.decided ? k.wins / k.decided : .5, a, b, k.k / g, k.d / g, k.a / g, k.dmg / m, k.taken / m, k.heal / m, k.terrain / g, k.ring / g, k.ringD / g);
      for (int s = 0; s < SLOT_COUNT; s++) addf(j, "%s\"%s\":%.2f", s ? "," : "", kSlot[s], k.casts[s] / m);
      j += "}}";
    }
    j += "],\n\"stuck\":["; for (size_t n = 0; n < stuck.size(); n++) { const StuckSpot& q = stuck[n]; addf(j, "%s\n{\"seed\":%u,\"tick\":%u,\"hero\":%d,\"kit\":\"%s\",\"mode\":%d,\"pos\":[%.1f,%.1f,%.1f]}", n ? "," : "", q.seed, q.tick, q.hero, heroDef(q.kit).id, q.mode, q.pos.x, q.pos.y, q.pos.z); }
    j += "],\n\"games\":["; for (size_t n = 0; n < res.size(); n++) {
      const MatchResult& r = res[n]; addf(j, "%s\n{\"seed\":%u,\"seconds\":%.1f,\"winner\":%d,\"finished\":%s,\"epoch\":%d,\"hash\":%u,\"heroes\":[", n ? "," : "", r.seed, r.seconds, r.winner, r.finished ? "true" : "false", r.epoch, r.hash);
      for (int i = 0; i < MAX_HEROES; i++) { const HeroResult& h = r.h[i]; addf(j, "%s[\"%s\",%u,%u,%u,%.0f]", i ? "," : "", heroDef(h.kit).id, h.kills, h.deaths, h.assists, h.dmg); }
      j += "]}";
    }
    j += "]}\n";
    if (o.jsonFile.empty()) fputs(j.c_str(), stdout);
    else if (FILE* f = fopen(o.jsonFile.c_str(), "w")) { fputs(j.c_str(), f); fclose(f); }
    else { fprintf(stderr, "cannot write %s\n", o.jsonFile.c_str()); return 2; }
  }

  // ---------- Tables ----------
  if (!o.json || !o.jsonFile.empty()) {
    if (o.timeline >= 0 && o.timeline < o.matches) printf("TIMELINE seed %u   (UPPER = blue, lower = red, > < minions, I tower, # gate, @ titan)\n%s\n", o.seed + u32(o.timeline), res[size_t(o.timeline)].timeline.c_str());
    printf("%d matches, seeds %u..%u, %s (blue) v %s (red), %.1f s on %d threads (%.0fx real time)\n", o.matches, o.seed, o.seed + u32(o.matches) - 1, kDiff[o.diff[0]], kDiff[o.diff[1]], wall, o.threads, len / std::max(.001, wall));
    printf("length   mean %.1f min  median %.1f  range %.1f-%.1f   ended in %s %.0f / %s %.0f / %s %.0f / %s %.0f\n", len / N / 60, lens[lens.size() / 2] / 60, lenMin / 60, lenMax / 60, kEpoch[0], epochs[0], kEpoch[1], epochs[1], kEpoch[2], epochs[2], kEpoch[3], epochs[3]);
    if (o.human) printf("human    %.2f kills, %.2f deaths, K/D %.2f, team win %.1f%%\n", playerK / N, playerD / N, playerK / std::max(1., playerD), 100 * wins[0] / N);
    printf("goals    %.1f%% in [10,18) min, %.0f reached 18, %.0f burn decisions, %.0f wins after losing first tower, %.1f siege hits/game, epoch starts %.0f/%.0f/%.0fs\n",
           100 * inRange / N, late, burned, comeback, siegeHits / N, epochAt[1], epochAt[2], epochAt[3]);
    printf("winner   blue %.0f  red %.0f  undecided %.0f   blue share %.0f%% (95%% %.0f-%.0f%%)%s\n", wins[0], wins[1], undecided, decided ? 100 * wins[0] / decided : 50., lo * 100, hi * 100, !o.human && o.diff[0] == o.diff[1] && decided > 0 && (lo > .5 || hi < .5) ? "  <-- side bias" : "");
    printf("a match  %.1f kills  %.1f ring-outs  %.1f fights  first blood %.0f s  structures lost: blue %.1f red %.1f  titans %.1f (blue %.1f, red %.1f)\n", kills / N, ring / N, fights / N, bloodN ? blood / bloodN : -1., towers[1] / N, towers[0] / N, titans / N, titanCap[0] / N, titanCap[1] / N);
    printf("team     blue %.1f kills, %.0f damage   red %.1f kills, %.0f damage   blue share of kills %.1f%%, damage %.1f%%\n", teamK[0] / N, teamDmg[0] / N, teamK[1] / N, teamDmg[1] / N, 100 * teamK[0] / std::max(1., teamK[0] + teamK[1]), 100 * teamDmg[0] / std::max(1., teamDmg[0] + teamDmg[1]));
    static const char* mn[] = {"hold", "fight", "retreat", "siege", "farm", "relic", "titan", "home"};
    if (modeSum > 0 && !o.simBots) { printf("time in  "); for (int m = 0; m < bot::MODE_COUNT; m++) printf("%s %.0f%%  ", mn[m], 100 * modes[m] / modeSum); static const char* sn[] = {"hold", "engage", "retreat", "push", "defend", "titan"}; printf("\nstance   "); for (int n = 0; n < 6; n++) printf("%s %.0f%%  ", sn[n], 100 * stances[n] / modeSum); printf("\n"); }
    if (!o.simBots) printf("style    focus: %.0f%% (blue) %.0f%% (red) of fighters on the same target   about-turns %.1f per hero-minute\n", 100 * together[0] / std::max(1., fighting[0]), 100 * together[1] / std::max(1., fighting[1]), twitch / std::max(1., all.alive / 1800));
    printf("falls    %.1f a match: %.1f credited to enemies, unforced: %.1f after a dash, %.1f after an ability, %.1f after a jump, %.1f lost the floor\n", all.ringD / N, all.falls[0] / N, all.falls[1] / N, all.falls[2] / N, all.falls[3] / N, all.falls[4] / N);
    printf("timing   10 bots %.3f ms/tick (max %.2f)   sim step %.3f ms (p99 %.2f, max %.2f)\n\n", bot / ticks, botMax, sim / ticks, p99, simMax);
    printf("%-9s %5s %14s %5s %5s %5s %5s %7s %7s %6s %7s %5s %5s | casts/min  %5s %5s %5s %5s %5s %5s | %s\n", "hero", "games", "win% (95%)", "K", "D", "A", "KDA", "dmg/m", "taken/m", "heal/m", "terrain", "ring", "fell", "B", "1", "2", "3", "U", "dash", "fight%");
    for (int n = 0; n <= NUM_HERO_KITS; n++) {
      const KitTotal& k = n < NUM_HERO_KITS ? kit[n] : all; if (!k.n) continue;
      double m = std::max(.01, k.minutes), a, b; wilson(k.wins, k.decided, a, b);
      printf("%-9s %5.0f %4.0f (%2.0f-%3.0f)%s %5.1f %5.1f %5.1f %5.2f %7.0f %7.0f %6.0f %7.0f %5.2f %5.2f |           ", n < NUM_HERO_KITS ? heroDef(n).id : "all", k.n, k.decided ? 100 * k.wins / k.decided : 50., a * 100, b * 100, n < NUM_HERO_KITS && k.decided > 0 && (a > .5 || b < .5) ? "*" : " ", k.k / k.n, k.d / k.n, k.a / k.n, (k.k + k.a) / std::max(1., k.d), k.dmg / m, k.taken / m, k.heal / m, k.terrain / k.n, k.ring / k.n, k.ringD / k.n);
      for (int s = 0; s < SLOT_COUNT; s++) printf(" %5.1f", k.casts[s] / m);
      printf(" | %4.0f\n", 100 * k.fight / std::max(1., k.alive));
    }
    printf("* = win rate away from 50%% at 95%% confidence\n");
    std::string waste; if (!o.simBots) for (int n = 0; n < NUM_HERO_KITS; n++) for (int s = 1; s < SLOT_COUNT; s++) if (!(n == SERAPH && s == SLOT_1) && kit[n].presses[s] >= 20 && kit[n].casts[s] < kit[n].presses[s] * .7) addf(waste, "  %s %s: %.0f presses, %.0f casts\n", heroDef(n).id, kSlot[s], kit[n].presses[s], kit[n].casts[s]);
    if (!waste.empty()) printf("\nPRESSES THAT DID NOT CAST (blocked, or the bots misjudge readiness)\n%s", waste.c_str());
    printf("\nSTUCK    %zu (%.2f per match)\n", stuck.size(), double(stuck.size()) / N);
    for (size_t n = 0; n < stuck.size() && n < 12; n++) { const StuckSpot& q = stuck[n]; printf("  seed %u tick %u (%u:%02u) hero %d %s %s at (%.1f, %.1f, %.1f) wanting (%.1f, %.1f), floor around", q.seed, q.tick, q.tick / 1800, q.tick / 30 % 60, q.hero, heroDef(q.kit).id, mn[q.mode % bot::MODE_COUNT], q.pos.x, q.pos.y, q.pos.z, q.vx, q.vz); for (float h : q.ring) { if (h < -20) printf(" void"); else printf(" %+.1f", h); } printf("\n"); }
    printf("\nUNFORCED FALLS %zu (%.2f per match), last footing:\n", slips.size(), double(slips.size()) / N); static const char* fn[] = {"pushed", "dash", "ability", "jump", "floor"};
    for (size_t n = 0; n < slips.size() && n < 16; n++) { const StuckSpot& q = slips[n]; printf("  seed %u (%u:%02u) hero %d %s %s after %s at (%.1f, %.1f, %.1f) moving (%.1f, %.1f) wanting (%.1f, %.1f)\n", q.seed, q.tick / 1800, q.tick / 30 % 60, q.hero, heroDef(q.kit).id, mn[q.mode % bot::MODE_COUNT], fn[q.why % 5], q.pos.x, q.pos.y, q.pos.z, q.ring[0], q.ring[2], q.vx, q.vz); }
    if (o.verify) printf("\nDETERMINISM %s\n", same ? "ok" : "FAILED: same seed, different match");
    if (o.probe) {
      Probes sum; for (auto& p : probes) for (int a = 0; a < NUM_HERO_KITS; a++) for (int b = 0; b < 5; b++) { Probe &x = sum.shot[a][b]; const Probe& y = p->shot[a][b]; x.n += y.n; x.speed += y.speed; x.maxSpeed = std::max(x.maxSpeed, y.maxSpeed); x.gravity += y.gravity; x.carve += y.carve; x.life += y.life; }
      for (auto& p : probes) for (int b = 0; b < 5; b++) { sum.misc[b].n += p->misc[b].n; sum.misc[b].speed += p->misc[b].speed; sum.misc[b].gravity += p->misc[b].gravity; }
      printf("\nPROBE    what the sim does            | what bot_tuning.cpp kKit assumes\n%-9s %-4s %6s %6s %6s %6s | %6s %6s %6s\n", "hero", "slot", "range", "radius", "speed", "grav", "range", "radius", "speed");
      for (int a = 0; a < NUM_HERO_KITS; a++) for (int b = 0; b < 5; b++) {
        const AbilityDef& d = heroDef(a).ability[b]; const Probe& q = sum.shot[a][b]; const bot::AbHint& h = bot::kKit[a].ab[b]; double sp = q.n ? q.speed / q.n : 0;
        bool off = std::fabs(d.range - h.range) > std::max(1.f, h.range * .15f) || std::fabs(d.radius - h.radius) > std::max(.5f, h.radius * .3f) || (q.n && std::fabs(sp - h.speed) > std::max(2.f, h.speed * .15f));
        printf("%-9s %-4s %6.1f %6.1f %6.1f %6.1f | %6.1f %6.1f %6.1f %s\n", heroDef(a).id, kSlot[b], d.range, d.radius, sp, q.n ? q.gravity / q.n : 0., h.range, h.radius, h.speed, off ? "<--" : "");
      }
      static const char* mp[] = {"minion bolt", "siege shell", "tower bolt", "titan rock", "turret shot"}; for (int b = 0; b < 5; b++) if (sum.misc[b].n) printf("%-14s speed %.1f gravity %.1f\n", mp[b], sum.misc[b].speed / sum.misc[b].n, sum.misc[b].gravity / sum.misc[b].n);
    }
  }
  return !same || (o.strict && (!stuck.empty() || simMax > 5)) ? 1 : 0;
}
