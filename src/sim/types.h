// Shared gameplay data. MatchState is plain-old-data: copy it, diff it, interpolate it.
// The renderer, VFX, audio, HUD, bots and netcode all read these types. Append, do not reorder.
#pragma once
#include "core/math.h"

namespace sg {
// ---------- Time ----------
constexpr int TICK_HZ = 30;
constexpr float DT = 1.f / TICK_HZ;
constexpr u32 secs(float s) { return u32(s * TICK_HZ + .5f); }

// ---------- Limits ----------
constexpr int TEAM_SIZE = 5, MAX_HEROES = 10, NUM_HERO_KITS = 10;
constexpr int MAX_MINIONS = 56, MAX_PROJECTILES = 192, MAX_ZONES = 64, MAX_STRUCTURES = 6, MAX_PICKUPS = 4;
constexpr int MAX_STATUS = 10, MAX_AUGMENTS = 5;
constexpr float RIFT_KILL_Y = -14.f;

enum Team : u8 { BLUE = 0, RED = 1, NEUTRAL = 2 };
inline float teamDir(u8 t) { return t == BLUE ? 1.f : -1.f; }

enum HeroKit : u8 { BRAKKA, NYX, CINDER9, ODESSA, THORNE, VOLTA, GRIMSHAW, KITSURA, PIP, SERAPH, KIT_NONE = 255 };
enum Slot : u8 { SLOT_BASIC, SLOT_1, SLOT_2, SLOT_3, SLOT_ULT, SLOT_DASH, SLOT_COUNT };

// ---------- Entity ids: a flat u16 space so events and targets can name anything ----------
using EntityId = u16;
constexpr EntityId ID_NONE = 0xFFFF;
constexpr EntityId ID_HERO = 0, ID_MINION = 100, ID_STRUCTURE = 200, ID_TITAN = 220, ID_TURRET = 230;  // turret id = ID_TURRET + zone index
inline EntityId heroId(int i) { return EntityId(ID_HERO + i); }
inline EntityId minionId(int i) { return EntityId(ID_MINION + i); }
inline EntityId structureId(int i) { return EntityId(ID_STRUCTURE + i); }
inline bool isHero(EntityId e) { return e < MAX_HEROES; }
inline bool isMinion(EntityId e) { return e >= ID_MINION && e < ID_MINION + MAX_MINIONS; }
inline bool isStructure(EntityId e) { return e >= ID_STRUCTURE && e < ID_STRUCTURE + MAX_STRUCTURES; }

// ---------- Input ----------
enum Button : u16 {
  BTN_BASIC = 1, BTN_1 = 2, BTN_2 = 4, BTN_3 = 8, BTN_ULT = 16, BTN_JUMP = 32, BTN_DASH = 64,
  BTN_AUG1 = 128, BTN_AUG2 = 256, BTN_AUG3 = 512, BTN_PING = 1024
};
/// One tick of intent. Humans and bots both drive heroes only through this.
struct InputCmd {
  u32 seq = 0;             ///< client tick counter, echoed back for prediction reconciliation
  float moveX = 0, moveZ = 0;  ///< WORLD-space desired move, length <= 1
  float yaw = 0, pitch = 0;    ///< view direction, see dirFromYawPitch
  Vec3 aim;                ///< world point under the crosshair
  u16 buttons = 0;         ///< held buttons; the sim edge-detects abilities
};

// ---------- Status effects ----------
enum StatusType : u8 {
  ST_NONE, ST_STUN, ST_ROOT, ST_SLOW, ST_HASTE, ST_BURN, ST_ARMOR, ST_INVISIBLE, ST_UNTARGETABLE, ST_AIRBORNE,
  ST_REGEN, ST_ATTACK_SPEED, ST_PARRY, ST_LOW_GRAVITY, ST_EMPOWER, ST_SHIELDED
};
struct Status { u8 type = ST_NONE; EntityId src = ID_NONE; float mag = 0; u32 until = 0; };

// ---------- Movement: everything stepMovement needs, so the client can predict its own hero ----------
struct MoveState {
  Vec3 pos, vel;
  float yaw = 0, pitch = 0;
  u8 grounded = 0;
  u8 jumps = 0;
  u32 dashUntil = 0;   ///< forced-motion window (dash, charge, leap); velocity is driven by dashVel
  Vec3 dashVel;
  u32 coyoteTick = 0;  ///< last grounded tick
  u32 jumpUntil = 0;   ///< pending jump press, including presses just before landing
  u8 jumpHeld = 0, dashHeld = 0;
};

// ---------- Animation: set by the sim, consumed by the renderer ----------
enum Anim : u8 {
  AN_IDLE, AN_RUN, AN_JUMP, AN_FALL, AN_DASH, AN_BASIC_A, AN_BASIC_B, AN_BASIC_C, AN_CAST_1, AN_CAST_2, AN_CAST_3, AN_ULT,
  AN_HIT, AN_STUN, AN_DEATH, AN_VICTORY, AN_COUNT
};

struct Hero {
  u8 kit = KIT_NONE, team = BLUE, isBot = 1, alive = 0;
  u8 anim = AN_IDLE; u32 animTick = 0;   ///< tick the current anim began
  MoveState mv;
  Vec3 aim;
  float hp = 0, maxHp = 1, shield = 0;
  float moveSpeed = 6.5f, power = 0, armor = 0, attackSpeed = 1;
  u8 level = 1; float xp = 0, xpNext = 100;
  u32 readyAt[SLOT_COUNT] = {};          ///< tick the slot is next usable
  u32 cdTicks[SLOT_COUNT] = {};          ///< full length of the current cooldown, for HUD sweeps
  u8 charges[SLOT_COUNT] = {1, 1, 1, 1, 1, 1};
  Status status[MAX_STATUS];
  float passive = 0;                     ///< kit meter: tails, overheat, static charge... HUD shows it
  u32 castUntil = 0; u8 castSlot = 0;    ///< channelled/wind-up casts
  u8 comboStep = 0;
  u8 augments[MAX_AUGMENTS] = {255, 255, 255, 255, 255}; u8 augmentCount = 0;
  u8 offer[3] = {255, 255, 255};         ///< current augment cards, 255 = none
  u8 offersQueued = 0;
  u32 respawnAt = 0;
  EntityId lastHitBy = ID_NONE; u32 lastHitTick = 0;
  u16 kills = 0, deaths = 0, assists = 0, ringOuts = 0;
  u8 streak = 0;
  float dmgDealt = 0, dmgTaken = 0, healed = 0, terrainBroken = 0;
  u32 lastSeq = 0;                       ///< last InputCmd.seq applied
};

enum MinionType : u8 { MN_MELEE, MN_RANGED, MN_SIEGE };
struct Minion {
  u8 alive = 0, team = BLUE, type = MN_MELEE, anim = AN_IDLE;
  u32 animTick = 0; Vec3 pos, vel; float yaw = 0, hp = 0, maxHp = 1; u8 grounded = 1;
  EntityId target = ID_NONE; u32 nextAttack = 0; u32 slowUntil = 0, stunUntil = 0;
};

/// Projectiles fly deterministically from (pos, vel, gravity); homing ones chase target.
struct Projectile {
  u8 alive = 0, team = BLUE, kit = KIT_NONE, slot = 0;  ///< kit/slot pick the look. KIT_NONE: slot is a MiscProjectile
  u8 sub = 0;                                           ///< variant within an ability (returning glaive, bomblet...)
  EntityId owner = ID_NONE, target = ID_NONE;
  Vec3 pos, vel; float gravity = 0, radius = .3f, carve = 0, damage = 0; u32 bornTick = 0, dieTick = 0;
  u32 hitMask = 0; u16 serial = 0;                      ///< serial distinguishes reuse of a slot
};
enum MiscProjectile : u8 { MP_MINION_BOLT, MP_SIEGE_SHELL, MP_TOWER_BOLT, MP_TITAN_ROCK, MP_TURRET_SHOT };

/// Persistent area: fire pools, heal zones, domes, traps, walls' lifetimes, turrets, black holes, channelled beams.
struct Zone {
  u8 alive = 0, team = BLUE, kit = KIT_NONE, slot = 0, sub = 0;
  EntityId owner = ID_NONE; Vec3 pos, dir; float radius = 1, length = 0, hp = 0; u32 bornTick = 0, dieTick = 0, nextPulse = 0; u16 serial = 0;
};

enum StructureType : u8 { SX_OUTER, SX_INNER, SX_GATE };
/// index: 0 blue outer, 1 blue inner, 2 blue gate, 3 red outer, 4 red inner, 5 red gate
struct Structure { u8 alive = 0, team = BLUE, type = SX_OUTER, vulnerable = 0; Vec3 pos; float hp = 0, maxHp = 1; EntityId target = ID_NONE; u32 nextAttack = 0; float yaw = 0; };
struct Pickup { u8 active = 0; Vec3 pos; u32 respawnAt = 0; };
struct Titan { u8 alive = 0, team = NEUTRAL, anim = AN_IDLE; u32 animTick = 0; Vec3 pos, vel; float yaw = 0, hp = 0, maxHp = 1; EntityId target = ID_NONE; u32 nextAttack = 0; };

enum Phase : u8 { PH_WARMUP, PH_PLAYING, PH_ENDED };
struct TeamPing { Vec3 pos; u32 tick = 0; EntityId hero = ID_NONE; };
struct MatchState {
  u32 tick = 0; u8 phase = PH_WARMUP; u8 winner = NEUTRAL; u8 suddenDeath = 0;
  u32 startTick = 0, endTick = 0;
  float depth = 0;
  u8 epoch = 0;                 ///< layout in force, or being built during a Sundering
  u32 sunderStart = 0;          ///< tick the current/last Sundering began, 0 = none yet. Lasts SUNDER_TICKS
  u16 teamKills[2] = {};
  Hero heroes[MAX_HEROES];      ///< 0..4 blue, 5..9 red
  Minion minions[MAX_MINIONS];
  Projectile projectiles[MAX_PROJECTILES];
  Zone zones[MAX_ZONES];
  Structure structures[MAX_STRUCTURES];
  Pickup pickups[MAX_PICKUPS];
  Titan titan;
  TeamPing pings[2];
  float seconds() const { return tick > startTick ? (tick - startTick) * DT : 0.f; }
};
constexpr u32 SUNDER_WARN = secs(3), SUNDER_BLAST = secs(2), SUNDER_REBUILD = secs(5), SUNDER_TICKS = SUNDER_WARN + SUNDER_BLAST + SUNDER_REBUILD;
inline bool sundering(const MatchState& s) { return s.sunderStart && s.tick < s.sunderStart + SUNDER_TICKS; }

// ---------- Events: one-shot facts for VFX, audio, HUD, camera shake. Networked. ----------
enum EventType : u8 {
  EV_CAST,          ///< src casts (kit, slot, sub) at pos toward dir; dst = target if any
  EV_IMPACT,        ///< (kit, slot, sub) hits at pos, normal/dir = dir, dst = victim or ID_NONE for terrain, radius = value
  EV_EXPLOSION,     ///< pos, radius = value, (kit, slot) for style; KIT_NONE = generic
  EV_BEAM,          ///< hitscan/chain segment from pos to pos2, (kit, slot)
  EV_DAMAGE,        ///< dst took value from src at pos. sub: 1 = crit/bonus
  EV_HEAL,          ///< dst healed value
  EV_STATUS,        ///< dst gained status `sub` for value seconds
  EV_DEATH,         ///< dst died, src killer, sub: 1 = ring-out
  EV_RESPAWN, EV_LEVEL_UP, EV_AUGMENT,  ///< dst; AUGMENT sub = augment id
  EV_JUMP, EV_LAND, EV_DASH,            ///< src; LAND value = fall speed
  EV_STRUCTURE_DOWN,  ///< dst = structure id
  EV_SUNDER_WARN, EV_SUNDER_BLAST, EV_SUNDER_REBUILD, EV_EPOCH,  ///< sub = epoch being entered
  EV_TITAN_SPAWN, EV_TITAN_SLAM, EV_TITAN_CAPTURED,
  EV_PICKUP, EV_WAVE, EV_SUDDEN_DEATH, EV_STREAK, EV_MATCH_START, EV_MATCH_END, EV_PING
};
struct GameEvent {
  u8 type = 0, kit = KIT_NONE, slot = 0, sub = 0, team = NEUTRAL;
  EntityId src = ID_NONE, dst = ID_NONE;
  Vec3 pos, pos2, dir; float value = 0; u32 tick = 0;
};
}  // namespace sg
