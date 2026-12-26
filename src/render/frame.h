// What the client hands the renderer each frame. The renderer never touches Sim.
#pragma once
#include <vector>
#include "sim/types.h"
#include "sim/world.h"

namespace sg {
struct Camera { Vec3 pos, forward{1, 0, 0}, right{0, 0, 1}, up{0, 1, 0}; float fovY = 1.05f, aspect = 1.6f, zNear = .15f, zFar = 420.f; Mat4 view, proj, viewProj; };

enum ModelId : u8 {  // 0..9 are the hero kits in HeroKit order
  MDL_HERO0 = 0, MDL_MINION_MELEE = 10, MDL_MINION_RANGED, MDL_MINION_SIEGE, MDL_TOWER_OUTER, MDL_TOWER_INNER, MDL_GATE, MDL_TITAN,
  MDL_TURRET, MDL_RELIC, MDL_COUNT
};
enum ActorFlags : u32 { AF_LOCAL = 1, AF_STEALTH = 2, AF_ENEMY = 4, AF_STUNNED = 8, AF_BURNING = 16, AF_PARRY = 32, AF_DEAD = 64, AF_INVULNERABLE = 128, AF_HOVER = 256, AF_ALLY_HUMAN = 512 };
/// Fully interpolated instance of a skinned or static model.
struct ActorView {
  EntityId id = ID_NONE; u8 model = 0, team = NEUTRAL, anim = AN_IDLE; u32 flags = 0;
  Vec3 pos; float yaw = 0, pitch = 0;
  float animTime = 0;       ///< seconds since anim began
  float moveSpeed = 0;      ///< horizontal speed, drives run cycle rate
  float moveYaw = 0;        ///< world yaw of travel, for strafe/lean blending
  float hp = 1, shield = 0; ///< fractions of max
  float hitFlash = 0;       ///< 0..1
  float scale = 1; float height = 1.8f;
  u8 level = 0; const char* label = nullptr;  ///< nameplate, heroes only
};
struct PointLight { Vec3 pos; float radius = 8; Vec3 color{1, 1, 1}; float intensity = 1; };
/// One instanced block of rubble, intact masonry, or a block flying home.
struct BlockInstance { Vec3 pos; Quat rot; Vec3 half; u8 mat = 0, shape = 0, heat = 0, fade = 255; };

struct FrameInput {
  Camera cam; const MatchState* state = nullptr; World* world = nullptr;
  float time = 0, dt = 0; float tickF = 0;    ///< fractional render tick
  std::vector<ActorView> actors;
  const std::vector<BlockInstance>* debris = nullptr;
  float sunder = 0;         ///< 0..1 progress of the current Sundering, 0 when none
  float hurt = 0;           ///< 0..1 local damage vignette
  float deathGrey = 0;      ///< 0..1 local player is dead
  Vec3 localPos;
};
}  // namespace sg
