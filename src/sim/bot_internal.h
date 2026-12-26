// Private to the bots lane (bot*.cpp, tests/test_bots.cpp, tools/headless.cpp).
// Flow each tick: perceive -> (plan | think | cast on staggered ticks) -> aim -> steer -> buttons.
#pragma once
#include "sim/sim.h"

namespace sg::bot {
// ---------- Tunables (bot_tuning.cpp). Everything worth balancing lives in these three tables. ----------
/// One row per Difficulty.
struct Skill {
  float reaction;      ///< s before a new enemy, projectile or zone is acted on
  float thinkEvery;    ///< s between target/mode decisions
  float castEvery;     ///< s between looks at the ability bar
  float castGap;       ///< s pause after a cast, so combos are finger-speed
  float aimErr;        ///< degrees of error on acquiring a target
  float aimFloor;      ///< fraction of aimErr that never goes away
  float aimSettle;     ///< s time constant of the error shrinking
  float lead;          ///< 0..1 how much of the correct lead is applied
  float turnRate;      ///< rad/s
  float turnAccel;     ///< rad/s^2
  float discipline;    ///< 0..1 ability judgement: low = noisy, wasteful, early ultimates
  float dodge;         ///< 0..1 chance to respond to each avoidable threat
  float focus;         ///< 0..1 weight on the team's shared target
  float judgement;     ///< 0..1 how well it knows when to leave
  float strafe;        ///< 0..1 footwork while fighting
  float uptime;        ///< 0..1 fraction of time the trigger is held when it could be
};
extern Skill kSkill[4];   ///< constant in the game; only tools/headless.cpp --set writes it, before any match

/// What the bot assumes about an ability. speed 0 = instant; windup = s from press to effect at the target.
struct AbHint { float range, radius, speed, windup; };
struct KitHint {
  float ideal;         ///< distance it likes to fight from
  float depth;         ///< metres behind the team's front in formation
  bool melee;
  bool pusher;         ///< has a knockback worth positioning for
  float squish;        ///< 0..1 how attractive a target this kit is
  float dive;          ///< 0..1 how far past the front it may go
  AbHint ab[5];
};
extern const KitHint kKit[NUM_HERO_KITS];

/// Team and world judgement. One copy per difficulty so self-play can pit two rule sets against each other.
struct Rules {
  float towerRange = 16, towerStrength = .9f, dashDist = 5.f, hopMax = 3.3f, jumpUp = 1.6f, pitY = -1.7f, contactRange = 28;
  float engageAt = .53f, engageDrop = .08f, retreatAt = .38f, retreatDrop = .08f, boldPerSec = .012f;
  float retreatHp = .40f, reliefHp = .62f, homeHp = .30f, castThreshold = .5f, spacing = 1.1f;   ///< spacing scales the ranged kits' ideal distance
  float experiment = 0;   ///< spare knob: gate a code change on it, then A/B it in self-play with --set D.experiment=1
};
constexpr u32 PLAN_TICKS = 6, PATH_TICKS = 5;
extern Rules kRules[4];
/// name = "focus" or "towerRange"; value or nullptr if there is no such knob.
float* knob(int difficulty, const char* name);

/// Optional per-augment override: extra score by role. Fill in once ids exist; anything absent uses keywords + rarity.
struct AugHint { const char* id; float tank, melee, ranged, support; };
extern const AugHint kAug[];
extern const int kAugCount;

// ---------- Memory: must fit BotMemory ----------
enum Stance : u8 { STANCE_HOLD, STANCE_ENGAGE, STANCE_RETREAT, STANCE_PUSH, STANCE_DEFEND, STANCE_TITAN };
enum Mode : u8 { MODE_HOLD, MODE_FIGHT, MODE_RETREAT, MODE_SIEGE, MODE_FARM, MODE_RELIC, MODE_TITAN, MODE_HOME, MODE_COUNT };
enum PendFlag : u8 { PF_GROUND = 1, PF_POINT = 2, PF_SELF = 4 };
constexpr u8 NONE8 = 255;

struct Sighting { i16 x = 0, y = 0, z = 0; u16 since = 0; u8 seen = 0, known = 0; };
struct Mem {
  u32 lastTick = 0;
  u8 inited = 0, stance = STANCE_HOLD, focus = NONE8, dive = 0;
  u32 stanceTick = 0; float anchor = 0, adv = .5f;                ///< team plan, equal across the team
  u8 mode = MODE_HOLD, los = 0, stuck = 0, relic = 0; u32 modeTick = 0;
  u8 aggression = 0, patience = 0, ringLove = 0, quirk = 0;    ///< personality, 0..255
  float yaw = 0, pitch = 0, yawV = 0, pitchV = 0, goalYaw = 0;
  float errY = 0, errP = 0, errGY = 0, errGP = 0; u32 errTick = 0;
  EntityId target = ID_NONE, shoot = ID_NONE, track = ID_NONE, pendTgt = ID_NONE;
  u32 trackTick = 0; Vec3 trackVel;
  u8 pendSlot = NONE8, pendFlags = 0, trapped = 0; i8 side = 1; u32 pendUntil = 0, nextCast = 0; Vec3 pendAt;
  u32 strafeUntil = 0; float strafe = 1;
  u32 hopUntil = 0; float hopX = 0, hopZ = 0, moveX = 0, moveZ = 0;               ///< last footing, so detours and wobbles do not flicker
  float pathX = 0, pathZ = 0; i8 edgeX = 0, edgeZ = 0;           ///< cached path step, and push away from nearby drops
  float stuckX = 0, stuckZ = 0; u32 stuckTick = 0; u16 wantTicks = 0, prevButtons = 0;
  u32 offerTick = 0, sideUntil = 0, relicOff = 0;
  Sighting sight[TEAM_SIZE];
};
static_assert(sizeof(Mem) <= sizeof(BotMemory), "bot memory overflow");

// ---------- Per-call context ----------
struct Threat { bool any = false, big = false; float eta = 9; Vec3 away; int incoming = 0; };  ///< incoming = projectiles about to hit me
struct Hazard { Vec3 p, dir; float len, r; };                                                 ///< circle, or capsule when len > 0
struct Cast { float u = 0; u8 slot = NONE8, flags = 0; EntityId tgt = ID_NONE; Vec3 at; };

struct Ctx {
  const MatchState& s; const World& w; Mem& m; Rng& rng;
  int i; const Hero& me; const Skill& sk; const Rules& r; const KitHint& k;
  u32 tick; u8 team; float f; int ally0, foe0;      ///< f = lane sign, ally0/foe0 = first hero index of each side
  Vec3 pos, eye; float hpF;
  bool vis[TEAM_SIZE] = {}; Vec3 epos[TEAM_SIZE]; float ed[TEAM_SIZE] = {};  ///< noticed enemies, where they are believed to be
  int difficulty = DF_VETERAN;
  int foes = 0, friends = 0; float adv = .5f;       ///< within 16 m; friends includes me
  Threat threat; Hazard haz[8]; int hazards = 0;
  bool los(int e) const { return m.los >> e & 1; }
  float lane(Vec3 p) const { return p.x * f; }      ///< metres toward the enemy Gate
  const Hero& foe(int e) const { return s.heroes[foe0 + e]; }
};

// ---------- Helpers (bot.cpp) ----------
inline const TeamPing* rally(const Ctx& c) {
  const auto& p = c.s.pings[c.team];
  return p.tick && c.tick - p.tick < secs(5) && std::abs(p.pos.x) < 85 && std::abs(p.pos.z) < 22 ? &p : nullptr;
}
inline float hpFrac(const Hero& h) { return saturate(h.hp / std::max(1.f, h.maxHp)); }
bool hasStatus(const Hero& h, u8 type, u32 tick);
bool isCcd(const Hero& h, u32 tick);
bool ready(const Ctx& c, int slot);
float unit8(u8 v);
Vec3 entityPos(const MatchState& s, EntityId e, bool* alive = nullptr);
float entityHeight(const MatchState& s, EntityId e);
float entityRadius(const MatchState& s, EntityId e);
Vec3 entityVel(const MatchState& s, EntityId e);
/// Where to aim now so an effect with this hint meets the target. ground = aim at its feet.
Vec3 leadPoint(const Ctx& c, EntityId e, const AbHint& h, bool ground);
int foesNear(const Ctx& c, Vec3 p, float r);
int minionsNear(const Ctx& c, Vec3 p, float r, u8 team);

// ---------- Team (bot_team.cpp) ----------
/// Same inputs, same ticks, same answer for every bot on the team.
void teamPlan(Ctx& c);
void chooseTarget(Ctx& c);
void chooseMode(Ctx& c);

// ---------- Steering (bot_steer.cpp) ----------
bool isVoid(const World& w, Vec3 p);                                          ///< open rift here (blocked by masonry does not count)
float voidDistance(const World& w, Vec3 p, Vec3 dir, float maxD);              ///< metres until the floor ends, or maxD
bool nearestVoid(const World& w, Vec3 p, float maxD, Vec3& dir, float& dist);  ///< direction to the closest drop
bool landingSafe(const World& w, Vec3 p, Vec3 dir, float dist);
bool safeEscape(const Ctx& c, Vec3 want, float dist, Vec3& out);               ///< safe landing closest to `want`
Vec3 retreatDir(const Ctx& c);
float travelOf(int kit, int slot);                                             ///< metres a cast moves its caster along the view, negative = backwards
void senseThreats(Ctx& c);
void steer(Ctx& c, InputCmd& cmd);

// ---------- Kits (bot_kits.cpp) ----------
void considerAbilities(Ctx& c, Cast& best);
bool recastNow(const Ctx& c, int& slot);                                      ///< detonate a flying ability by pressing again
int pickAugment(const Hero& h);
}  // namespace sg::bot
