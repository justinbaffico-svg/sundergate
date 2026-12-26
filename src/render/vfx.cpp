// STAND-IN (vfx lane replaces this).
#include "render/vfx.h"
#include "render/renderer.h"
namespace sg {
static std::vector<PointLight> gNone;
bool Vfx::init(Quality) { return true; } void Vfx::setQuality(Quality) {} void Vfx::reset() {}
void Vfx::onEvent(const GameEvent&, const MatchState&, int) {} void Vfx::onWorldEvent(const WorldEvent&) {} void Vfx::update(const FrameInput&, float) {}
void Vfx::drawOpaque(const RenderContext&) {} void Vfx::drawTransparent(const RenderContext&) {} void Vfx::drawOverlay(const RenderContext&) {}
const std::vector<PointLight>& Vfx::lights() const { return gNone; } Vec3 Vfx::shakeOffset() const { return {}; } float Vfx::shakeRoll() const { return 0; } float Vfx::flash() const { return 0; }
}  // namespace sg
