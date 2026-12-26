// STAND-IN (net lane replaces this).
#include "client/session.h"
namespace sg {
namespace { class NetSession final : public NetSessionBase { public: explicit NetSession(int h) : h_(h) { w_.init(1); } void setInput(const InputCmd&) override {} void update(double) override {} int localHero() const override { return h_; } World& world() override { return w_; } void receive(const u8*, size_t) override {} private: int h_; World w_; }; }
std::unique_ptr<NetSessionBase> makeNetSession(int h, void (*)(const u8*, size_t)) { return std::make_unique<NetSession>(h); }
}  // namespace sg
