// STAND-IN (world lane replaces this).
#include "client/debris.h"
namespace sg {
struct Debris::Impl { std::vector<BlockInstance> out; };
Debris::Debris() : d(new Impl) {} Debris::~Debris() { delete d; }
void Debris::reset() { d->out.clear(); } void Debris::setBudget(int) {} void Debris::onWorldEvent(const WorldEvent&, const World&) {}
void Debris::impulse(Vec3, float, float) {} void Debris::attract(Vec3, float, float) {} void Debris::step(float, const World&, u32) {}
const std::vector<BlockInstance>& Debris::instances() const { return d->out; }
}  // namespace sg
