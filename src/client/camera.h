// Third-person shoulder camera with world collision, aim ray and aim assist, plus attract and showcase cameras.
#pragma once
#include "render/frame.h"
namespace sg {
struct AimResult { Vec3 point; EntityId target = ID_NONE; float dist = 0; };
class CameraRig {
public:
  float yaw = 0, pitch = -.12f, fov = 1.13f;
  void snapTo(float yaw_) { yaw = yaw_; pitch = -.12f; first_ = true; }
  void look(float dx, float dy) { yaw = wrapAngle(yaw + dx); pitch = clamp(pitch + dy, -1.2f, 1.05f); }
  void follow(Vec3 feet, float height, const World& w, const MatchState& s, float dt, float speed01);
  void attract(const MatchState& s, const World& w, float time, float dt);
  void showcase(Vec3 feet, float height, float time);
  void finish(float aspect, Vec3 shake, float roll);
  /// Crosshair ray against the world and enemies. assist widens the acceptance cone and bends the aim point.
  AimResult aim(const std::vector<ActorView>& actors, const World& w, Vec3 heroFeet, float assist) const;
  /// How strongly the crosshair is over/near an enemy; used to slow stick and touch look.
  float friction = 0;
  Camera cam;
private:
  Vec3 pivot_, eye_, focus_; float dist_ = 5; bool first_ = true;
};
}  // namespace sg
