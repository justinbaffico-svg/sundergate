// Authoritative match simulation. Runs identically in the browser (solo), in the Durable Object (co-op) and natively (tests).
#pragma once
#include <vector>
#include "sim/types.h"
#include "sim/world.h"
#include "sim/sim_state.h"

namespace sg {
enum Difficulty : u8 { DF_RECRUIT, DF_VETERAN, DF_WARLORD, DF_NIGHTMARE };
struct SlotConfig { u8 kit = KIT_NONE; u8 isBot = 1; };  ///< KIT_NONE = random unique
struct MatchConfig { u32 seed = 1; u8 difficulty = DF_VETERAN; SlotConfig slots[MAX_HEROES]; float timeScale = 1; bool standIn = true; /* bots cover idle players */ };

// ---------- Static data (heroes.cpp / augments.cpp) ----------
struct AbilityDef { const char* name; const char* desc; float cooldown; float range; float radius; u8 charges; };
struct HeroDef {
  const char* id;      // "brakka": asset and icon key
  const char* name; const char* title; const char* role; const char* blurb;
  float hp, hpPerLevel, armor, moveSpeed, power, powerPerLevel, radius, height; bool ranged; u8 difficulty;  // 1..3
  AbilityDef ability[5];  // B, 1, 2, 3, U
  const char* passiveName; const char* passiveDesc;
  u32 color, accent;      // 0xRRGGBB
};
const HeroDef& heroDef(int kit);
struct AugmentDef { const char* id; const char* name; const char* desc; u8 rarity; };  // 0 common, 1 rare, 2 epic
int augmentCount();
const AugmentDef& augmentDef(int i);

// ---------- Movement (movement.cpp): pure and shared by server sim and client prediction ----------
struct MoveParams { float speed = 6.5f, gravity = 24.f, jumpSpeed = 9.5f, radius = .45f, height = 1.8f; bool canMove = true, canJump = true, hover = false, canDash = false, doubleJump = false; };
MoveParams moveParamsFor(const Hero& h, u32 tick);
/// Towers are solid and Gates have solid pillars with an open portal. Slides bodies round them. Call after moving.
void slideRoundStructures(Vec3& pos, Vec3& vel, float radius, const MatchState& s);
void stepMovement(MoveState& m, const InputCmd& in, const MoveParams& p, const World& w, u32 tick, float dt);

struct BotMemory { u32 data[64] = {}; };
class Sim {
public:
  MatchState s;
  World world;
  void init(const MatchConfig& cfg);
  void setInput(int hero, const InputCmd& in);
  void setBot(int hero, bool isBot);            ///< human left / joined mid-match
  static constexpr float IDLE_SECONDS = 20;     ///< then a bot plays until the player touches something
  void step(bool thinkBots = true);                                  ///< one tick, bots included. Budget: < 2 ms average in WASM, < 5 ms worst
  const std::vector<GameEvent>& events() const { return events_; }     ///< from the last step
  const std::vector<TerrainOp>& ops() const { return ops_; }           ///< from the last step, already applied, in order
  const MatchConfig& config() const { return cfg_; }

  // Used by ability code
  void emit(GameEvent e) { e.tick = s.tick; events_.push_back(e); }
  void terrain(const TerrainOp& op) { ops_.push_back(op); world.apply(op); }
  Rng rng{1};

private:
  Runtime runtime_; BotMemory memory_[MAX_HEROES];
  MatchConfig cfg_; InputCmd in_[MAX_HEROES]; u16 prevButtons_[MAX_HEROES] = {};
  // A player who stops touching the controls hands over to a bot until they return, so the team is not a body down.
  struct Idle { u32 since = 0; InputCmd last; bool away = false; } idle_[MAX_HEROES];
  std::vector<GameEvent> events_; std::vector<TerrainOp> ops_;
  friend struct SimOps;                         ///< gameplay .cpp files put helpers here instead of growing this header
};

// ---------- Bots (bot.cpp) ----------
/// Must only read state/world and return intent: bots obey the same rules as players.
InputCmd botThink(const MatchState& s, const World& w, int hero, int difficulty, BotMemory& mem, Rng& rng);
}  // namespace sg
