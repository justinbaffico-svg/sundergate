// A match as seen by this browser: solo (sim in-process) or net (snapshots from the Durable Object).
#pragma once
#include <memory>
#include <vector>
#include "sim/sim.h"
namespace sg {
class Session {
public:
  virtual ~Session() = default;
  virtual void setInput(const InputCmd& in) = 0;            ///< latest intent; session stamps seq and paces it to ticks
  virtual void update(double nowMs) = 0;                    ///< advance; fills prev/cur/alpha, world, events
  virtual int localHero() const = 0;                        ///< 0..9, or -1 when spectating
  const MatchState& prev() const { return a_; }
  const MatchState& cur() const { return b_; }
  float alpha() const { return alpha_; }                    ///< blend prev -> cur for this frame
  virtual MoveState localMove() const { return b_.heroes[std::max(0, localHero())].mv; }  ///< predicted, smoothed; render the local hero here
  virtual World& world() = 0;
  std::vector<GameEvent> events;                            ///< appended by update(), cleared by the client each frame
  virtual void setPaused(bool) {}                           ///< solo only; net matches ignore it
  virtual void testDrive(bool autopilot, float skipSeconds) {}  ///< solo test tooling: let a bot play the local hero, fast-forward
  virtual int pingMs() const { return 0; }
protected:
  MatchState a_, b_; float alpha_ = 1;
};
std::unique_ptr<Session> makeLocalSession(const MatchConfig& cfg, int localHero);
/// Net session: bytes arrive via receive(); outgoing bytes go through the callback.
class NetSessionBase : public Session { public: virtual void receive(const u8* data, size_t len) = 0; };
std::unique_ptr<NetSessionBase> makeNetSession(int localHero, void (*send)(const u8*, size_t));
}  // namespace sg
