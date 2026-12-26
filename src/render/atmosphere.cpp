#include "render/atmosphere.h"

namespace sg {
using namespace gfx;
static const Look kLooks[4] = {
  { // GENESIS: long warm sun, clean blue air, a sea of cloud over embers
    {.42f, .50f, -.76f}, {4.9f, 3.75f, 2.45f}, {.42f, .64f, 1.02f}, {.60f, .66f, .74f}, {.95f, .48f, .22f}, {.46f, .69f, .98f}, .0019f, {1.45f, 1.10f, .74f}, .030f, {.50f, .58f, .82f}, .026f,
    {.075f, .215f, .56f}, {.27f, .52f, .90f}, {.78f, .86f, .96f}, {1.75f, 1.52f, 1.26f}, {.42f, .50f, .70f}, .46f, 0, 0, 0,
    {.20f, .045f, .050f}, {3.4f, .92f, .16f}, .85f, 1.0f, {.42f, .56f, .88f}, {.36f, .42f, .12f}, 0, {2.6f, .72f, .12f}, .55f,
    {.004f, .006f, .014f}, {1.03f, 1.f, .965f}, 1.10f, 1.16f, 1.f, .055f, .75f, .42f, 1.f, 1.f },
  { // FRACTURE: low amber sun through dust
    {.56f, .36f, -.74f}, {5.2f, 3.05f, 1.50f}, {.34f, .47f, .78f}, {.50f, .46f, .50f}, {1.15f, .40f, .12f}, {.56f, .42f, .35f}, .0036f, {1.75f, .92f, .42f}, .034f, {.92f, .36f, .12f}, .05f,
    {.060f, .135f, .310f}, {.32f, .34f, .43f}, {1.10f, .62f, .34f}, {1.85f, 1.12f, .64f}, {.36f, .27f, .29f}, .58f, 0, .10f, 0,
    {.45f, .07f, .02f}, {4.2f, 1.20f, .22f}, 1.1f, .74f, {.52f, .33f, .27f}, {.62f, .40f, .15f}, .85f, {3.2f, .85f, .13f}, .9f,
    {.004f, .003f, .006f}, {1.02f, .995f, .96f}, 1.02f, 1.18f, .98f, .065f, 1.f, .30f, 1.5f, .8f },
  { // INFERNO: smothered red star, ember fog
    {.44f, .42f, -.79f}, {5.4f, 2.55f, 1.35f}, {.34f, .30f, .42f}, {.44f, .26f, .24f}, {1.60f, .42f, .09f}, {.085f, .032f, .028f}, .0062f, {.60f, .150f, .040f}, .036f, {.55f, .090f, .018f}, .055f,
    {.014f, .011f, .019f}, {.040f, .020f, .025f}, {.27f, .070f, .030f}, {.50f, .135f, .050f}, {.018f, .013f, .019f}, .86f, 0, .30f, 0,
    {.34f, .030f, .010f}, {4.6f, .92f, .10f}, .95f, .92f, {.050f, .016f, .018f}, {.22f, .13f, .10f}, 1.f, {4.0f, .82f, .10f}, 1.35f,
    {.006f, .004f, .007f}, {1.02f, .99f, .96f}, .95f, 1.12f, 1.16f, .085f, .8f, .22f, 1.7f, .75f },
  { // ASCENSION: indigo void, aurora, the sky torn open
    {-.34f, .56f, -.75f}, {1.75f, 1.75f, 2.6f}, {.17f, .27f, .66f}, {.22f, .17f, .50f}, {.85f, .14f, 1.05f}, {.060f, .055f, .200f}, .0040f, {.55f, .30f, 1.05f}, .026f, {.20f, .045f, .38f}, .045f,
    {.006f, .008f, .034f}, {.018f, .022f, .095f}, {.115f, .062f, .270f}, {.32f, .24f, .72f}, {.020f, .016f, .070f}, .38f, 1.f, 1.f, 1.f,
    {.050f, .012f, .16f}, {1.45f, .24f, 2.7f}, .95f, .92f, {.045f, .035f, .150f}, {.42f, .26f, .70f}, 1.f, {2.3f, .34f, 3.0f}, 1.15f,
    {.006f, .002f, .016f}, {.97f, .99f, 1.05f}, 1.0f, 1.20f, 1.12f, .085f, .55f, .0f, 1.2f, 1.1f }};

void Atmosphere::update(const FrameInput& f) {
  int target = clamp(f.state ? int(f.state->epoch) : f.world->epoch(), 0, 3); float s = f.sunder;
  if (fresh_) { for (int i = 0; i < 4; i++) w_[i] = i == target; fresh_ = false; dread_ = 0; }
  // Hold the old look while the warning plays; the new one arrives with the blast.
  float rate = s > 0 && s < .28f ? 0.f : s > 0 ? .85f : .6f, k = damp(rate, f.dt), sum = 0;
  for (int i = 0; i < 4; i++) { w_[i] += ((i == target ? 1.f : 0.f) - w_[i]) * k; if (std::fabs(w_[i] - float(i == target)) < .002f) w_[i] = i == target; sum += w_[i]; } for (float& w : w_) w /= std::max(sum, 1e-4f);
  float want = s <= 0 ? 0.f : s < .3f ? smoothstep(0, .28f, s) : 1 - smoothstep(.34f, .85f, s); dread_ += (want - dread_) * damp(6, f.dt);
  float* o = reinterpret_cast<float*>(&look_); constexpr int N = sizeof(Look) / 4; for (int i = 0; i < N; i++) { o[i] = 0; for (int e = 0; e < 4; e++) o[i] += w_[e] * reinterpret_cast<const float*>(&kLooks[e])[i]; }
  look_.sunDir = normalize(look_.sunDir); float d = dread_; look_.sunCol *= 1 - .62f * d; look_.ambUp *= 1 - .5f * d; look_.ambHz *= 1 - .45f * d; look_.zenith *= 1 - .6f * d; look_.mid *= 1 - .55f * d; look_.horizon *= 1 - .4f * d;
  look_.cloudLit *= 1 - .6f * d; look_.riftGlow *= 1 + 2.2f * d; look_.ambDn *= 1 + 1.2f * d; look_.hotAmt *= 1 + 1.5f * d; look_.fogCol *= 1 - .45f * d; look_.fogSun *= 1 - .4f * d; look_.cover = saturate(look_.cover + .22f * d); look_.wind *= 1 + 2.5f * d; look_.tear = saturate(look_.tear + .5f * d);
}
void Atmosphere::drawSky(Program& p) const {
  const Look& l = look_; p.use(); p.set("uZenith", l.zenith, l.stars); p.set("uMid", l.mid, l.aurora); p.set("uHorizon", l.horizon, l.tear); p.set("uCloudLit", l.cloudLit, l.cover); p.set("uCloudDark", l.cloudDark, 0);
  p.set("uRiftDeep", l.riftDeep, l.riftGlow); p.set("uRiftHot", l.riftHot, l.riftMist); p.set("uMist", l.mist, 0); glDepthMask(GL_FALSE); fullscreen(); glDepthMask(GL_TRUE);
}

const char* Atmosphere::kSkyVs = R"(
out vec3 vD; void main() { vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2)) * 2. - 1.; vec4 a = uInvVP * vec4(p, 1., 1.); vD = a.xyz / a.w - uCam.xyz; gl_Position = vec4(p, 1., 1.); }
)";
const char* Atmosphere::kSkyFs = R"(
in vec3 vD; layout(location=0) out vec4 oCol; uniform sampler2D uNoise; uniform vec4 uZenith, uMid, uHorizon, uCloudLit, uCloudDark, uRiftDeep, uRiftHot, uMist;
float n0(vec2 p) { return textureLod(uNoise, p, 0.).r; }
float cloudField(vec2 q, float t) { vec2 w = vec2(n0(q * .31 + t * .004), n0(q * .31 + .37 - t * .003)) - .5; float a = textureLod(uNoise, q * .22 + w * .22 + vec2(t * .0035, 0.), 0.).r, b = textureLod(uNoise, q * .75 + w * .25 + vec2(t * .008, .1), 0.).b; return a * .72 + b * .34 - .10; }
vec3 rift(vec3 d, vec3 ro) {
  float t = uCam.w, dy = min(d.y, -.004), tb = (-50. - ro.y) / dy, tm = (-27. - ro.y) / dy; vec2 g = (ro.xz + d.xz * tb) * .0042, m = (ro.xz + d.xz * tm) * .0052;
  // Incandescent veins under a crust, domain warped so the flow never repeats.
  vec2 w = vec2(n0(g * .7 + t * .006), n0(g * .7 + .5 - t * .005)) - .5; float a = n0(g * 1.4 + w * .9 + t * .004), b = n0(g * 3.1 - w * 1.2 - t * .009); float ridge = 1. - abs(a * 2. - 1.) * 2.2, vein = pow(sat(ridge), 3.8) + .35 * pow(sat(1. - abs(b * 2. - 1.) * 2.4), 4.) * sat(ridge + .55);
  vein *= .25 + .75 * exp(-tb * .0055);   // calm toward the horizon, where detail would only shimmer
  float core = exp(-dot(g, g) * .30); vec3 c = uRiftDeep.rgb * (.35 + .9 * smoothstep(.35, .75, n0(g * .55 - w * .3))) + uRiftHot.rgb * vein * (.45 + .55 * core); c *= uRiftDeep.w;
  // Mist rides above it and catches the glow from below.
  float c1 = cloudField(m * 1.7 + 3.1, t * 2.), cov = smoothstep(.66 - .42 * uRiftHot.w, 1.02 - .42 * uRiftHot.w, c1); vec3 mist = uMist.rgb * (.55 + .75 * smoothstep(.35, .85, c1)) + uRiftHot.rgb * .10 * (1. - cov) * uRiftDeep.w;
  c = mix(c, mist, cov * .94); float far = 1. - exp(-tm * .0062); return mix(c, mix(uMist.rgb, uHorizon.rgb, .7) , far * far);
}
void main() {
  vec3 d = normalize(vD), ro = uCam.xyz; float y = d.y, t = uCam.w; vec3 c;
  float sun = sat(dot(d, uSun.xyz)); vec3 glow = uFogSun.rgb * (pow(sun, 6.) * .28 + pow(sun, 48.) * .55);
  if (y < .012) c = rift(d, ro);
  if (y > -.012) {
    float h = sat(y); vec3 s = mix(uHorizon.rgb, uMid.rgb, smoothstep(0., .26, h)); s = mix(s, uZenith.rgb, smoothstep(.16, .85, h)); s += glow;
    if (uZenith.w > .01) { vec2 q = d.xz / (1. + abs(y)) * 60.; vec2 ip = floor(q), f = fract(q) - .5; float r = hash1(dot(ip, vec2(1., 57.3))); vec2 o = vec2(hash1(r * 91.), hash1(r * 47.)) - .5; float st = smoothstep(.02 + .06 * r * r, .0, length(f - o * .7)) * step(.45, r); s += st * uZenith.w * (.5 + 1.6 * r * r) * (.7 + .3 * sin(t * 2. + r * 40.)) * mix(vec3(.7, .8, 1.), vec3(1., .75, .9), hash1(r * 7.)) * smoothstep(.02, .25, y); }
    if (uMid.w > .01) {   // Aurora curtains: a few stacked slices of a warped ridge
      vec3 au = vec3(0.); for (int i = 0; i < 7; i++) { float hgt = 1. + float(i) * .13; vec2 p = d.xz / (y + .16) * hgt * .10; float w = n0(p * .55 + t * .003) - .5, r = n0(vec2(p.x * .5 + w * .5, p.y * .22 + w * .9) + vec2(t * .0025, 0.)); float b = pow(sat(1. - abs(r * 2. - 1.) * 3.6), 2.2) * (.45 + .9 * textureLod(uNoise, p * vec2(5., .6) + t * .01, 0.).g); au += b * mix(vec3(.10, 1.15, .75), vec3(1.05, .16, 1.25), float(i) / 6.); }
      s += au * uMid.w * .22 * smoothstep(.03, .30, y); }
    if (uHorizon.w > .01) {   // The wound in the sky
      vec3 q = vec3(dot(d, normalize(vec3(.15, 0., 1.))), y - .56, d.x); float along = d.x * .9 + d.z * .25, w = (n0(vec2(along * .32 + .2, .3)) - .5) * .85 + (n0(vec2(along * 1.3, .7)) - .5) * .16; float dist = abs(q.y - w * .8 + d.z * .22), wid = .062 * uHorizon.w * smoothstep(1.05, .1, abs(along)) * (.45 + 1.1 * n0(vec2(along * .8 + t * .004, .1)));
      float in_ = smoothstep(wid, wid * .35, dist), halo = exp(-max(dist - wid * .5, 0.) * 11.); vec2 iq = d.xz / (y + .4); float inner = n0(iq * .4 + t * .01) + .5 * n0(iq * 1.3 - t * .02); vec3 hot = uRiftHot.rgb * .55; float front = smoothstep(.05, .2, y); s += hot * halo * .55 * uHorizon.w * front; s = mix(s, hot * (.35 + 2.2 * pow(sat(inner - .35), 2.)) + vec3(.9, .8, 1.) * smoothstep(.35, .9, dist / wid) * .9, in_ * front); }
    float k = 1. / (max(y, .0) + .085); vec2 cq = d.xz * k * .55 + ro.xz * .0012; float f = cloudField(cq, t), cov = smoothstep(.80 - uCloudLit.w * .52, 1.06 - uCloudLit.w * .52, f) * smoothstep(.0, .13, y); 
    if (cov > .004) { float f2 = cloudField(cq + uSun.xz * .16 * k * .3, t), lit = sat(.55 + (f - f2) * 3.6), edge = 1. - cov; vec3 cl = mix(uCloudDark.rgb, uCloudLit.rgb, lit * .8 + .12); cl += glow * edge * 1.8; cl = mix(uHorizon.rgb, cl, smoothstep(.0, .22, y)); s = mix(s, cl, cov * .92); }
    float disc = smoothstep(.99935, .99965, dot(d, uSun.xyz)); s += uSunCol.rgb * disc * 7. * (1. - .85 * cov);
    c = y < .012 ? mix(c, s, smoothstep(-.012, .012, y)) : s;
  }
  c = mix(c, uFogCol.rgb * .9 + uFogSun.rgb * pow(sun, 8.) * .4, exp(-abs(y) * 16.) * .55);
  oCol = vec4(c, 1.);
}
)";
}  // namespace sg
