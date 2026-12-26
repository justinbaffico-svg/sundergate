#include "client/session.h"
namespace sg {
namespace {
class LocalSession final : public Session {
public:
  LocalSession(const MatchConfig& cfg, int hero) : hero_(hero) {
    sim_.init(cfg); a_ = b_ = sim_.s; scale_ = cfg.timeScale;
  }
  void setInput(const InputCmd& in) override { pressed_ |= in.buttons & ~in_.buttons; in_ = in; }
  void update(double now) override {
    if (last_ < 0) last_ = now;
    if (paused_) { pressed_ = 0; last_ = now; return; }
    acc_ += std::min((now - last_) * .001 * scale_, .2); last_ = now;
    // Bounded catch-up: a slow device runs in slow motion rather than spiralling.
    for (int n = 0; acc_ >= DT && n < 4; n++) {
      acc_ -= DT; a_ = sim_.s;
      if (hero_ >= 0 && !auto_) {
        InputCmd cmd = in_;
        cmd.seq = ++seq_;
        cmd.buttons |= pressed_;
        sim_.setInput(hero_, cmd);
      }
      pressed_ = 0;
      sim_.step(); b_ = sim_.s;
      events.insert(events.end(), sim_.events().begin(), sim_.events().end());
    }
    if (acc_ > DT) acc_ = DT;
    alpha_ = float(acc_ / DT);
  }
  void setPaused(bool p) override { paused_ = p; }
  void testDrive(bool autopilot, float skip) override {
    if (hero_ < 0) return;
    sim_.setBot(hero_, autopilot || skip > 0);
    for (int n = int(skip * TICK_HZ); n > 0 && sim_.s.phase == PH_PLAYING; n--) { sim_.step(); sim_.world.events().clear(); }
    if (!autopilot) sim_.setBot(hero_, false);
    auto_ = autopilot; a_ = b_ = sim_.s; events.clear(); last_ = -1;
  }
  int localHero() const override { return hero_; }
  MoveState localMove() const override {
    const MoveState &p = a_.heroes[std::max(0, hero_)].mv, &c = b_.heroes[std::max(0, hero_)].mv; MoveState m = c;
    if (distance(p.pos, c.pos) < 5.f) m.pos = lerp(p.pos, c.pos, alpha_);
    return m;
  }
  World& world() override { return sim_.world; }
private:
  Sim sim_; InputCmd in_; u16 pressed_ = 0; u32 seq_ = 0; int hero_; double last_ = -1, acc_ = 0; float scale_ = 1; bool paused_ = false, auto_ = false;
};
}  // namespace
std::unique_ptr<Session> makeLocalSession(const MatchConfig& cfg, int hero) { return std::make_unique<LocalSession>(cfg, hero); }
}  // namespace sg
