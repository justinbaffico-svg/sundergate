#include "render/materials.h"
#include "render/glsl.h"
#include "sim/world.h"

namespace sg {
using namespace gfx;
// Height drives everything: normals are its slope, colour and roughness follow it, so chips, cracks and grain always agree.
static const char* kBakeFs = R"(
in vec2 vUv; layout(location=0) out vec4 o0; layout(location=1) out vec4 o1; uniform int uLayer; uniform float uPx;
// Chiselled planes: each cell is a randomly tilted facet, three scales deep.
float facets(vec2 uv, float f, uint seed, float tilt, float gap) {
  vec2 w = vec2(fbm(uv, 4., 3, seed + 50u), fbm(uv, 4., 3, seed + 60u)); float h = 0., a = .55;
  for (int i = 0; i < 3; i++) { Vor v = vor((uv + w * .09) * f, f, seed + uint(i) * 7u); vec2 g = rnd2(v.id) - .5; h += a * (dot(g, v.d) * tilt + rnd(hsh(v.id + 5u)) * .55 - gap * (1. - smoothstep(0., .09, v.f2 - v.f1))); a *= .42; f *= 2.; }
  return h;
}
float crackLine(vec2 uv, float f, uint seed, float w) { vec2 q = uv + .05 * vec2(fbm(uv, 5., 4, seed + 11u), fbm(uv, 5., 4, seed + 12u)); Vor v = vor(q * f, f, seed); return 1. - smoothstep(0., w, v.f2 - v.f1); }
// Overlapping leaf blades of random heading, the tallest on top: reads as turf rather than weave.
float blades(vec2 uv) {
  float h = 0.; for (int s = 0; s < 3; s++) { float f = 13. + float(s) * 5.; vec2 p = uv * f, i = floor(p); for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) { vec2 o = i + vec2(float(x), float(y)); uint k = cell(o, f, 201u + uint(s)); vec2 d = p - o - rnd2(k); float a = rnd(hsh(k + 1u)) * 6.2831853, c = cos(a), n = sin(a); d = vec2(d.x * c + d.y * n, -d.x * n + d.y * c); d.y += d.x * d.x * (rnd(hsh(k + 2u)) - .5) * .5;
    float t = d.x / .95, w = .15 * (1. - t * t) * (1.15 - .5 * t); if (abs(t) < 1. && abs(d.y) < w) h = max(h, (.35 + .65 * rnd(hsh(k + 3u))) * (.62 + .38 * t) * (1. - .55 * abs(d.y) / w)); } } return h;
}
float height(vec2 uv) {
  if (uLayer == 0) return blades(uv) * .78 + .16 + .22 * fbm(uv, 5., 3, 1u);
  if (uLayer == 1) { Vor v = vor((uv + .02 * fbm(uv, 8., 2, 9u)) * 14., 14., 21u); float st = rnd(v.id) > .80 ? sat(1. - v.f1 / (.12 + .30 * rnd(hsh(v.id)))) : 0.; return .4 + .55 * fbm(uv, 5., 6, 20u) + .34 * sqrt(st) - .12 * crackLine(uv, 5., 23u, .035); }
  if (uLayer == 2) return .42 + .62 * facets(uv, 4., 31u, 1.5, .34) + .05 * fbm(uv, 24., 3, 37u);
  if (uLayer == 3) { Vor v = vor((uv + .03 * vec2(fbm(uv, 6., 3, 41u), fbm(uv, 6., 3, 42u))) * 5., 5., 40u); float e = v.f2 - v.f1; vec2 g = rnd2(v.id) - .5; return .55 + dot(g, v.d) * .3 + .16 * fbm(uv, 12., 4, 44u) - .62 * (1. - smoothstep(.0, .13, e)) - .16 * crackLine(uv, 13., 46u, .05); }
  if (uLayer == 4) return .4 + .75 * facets(uv, 3., 51u, 1.9, .12);
  if (uLayer == 5) return .55 + .32 * facets(uv, 2., 61u, 1.0, .1) + .10 * vor(uv * 4., 4., 63u).f1;
  if (uLayer == 6) { float w = fbm(uv, 4., 3, 71u); return .5 + .13 * sin((uv.y * 9. + w * 1.1) * 6.2831853) + .2 * w + .1 * gn(uv * 90., 90., 74u); }
  if (uLayer == 7) { Vor v = vor((uv + .03 * fbm(uv, 7., 3, 81u)) * 7., 7., 82u); vec2 g = rnd2(v.id) - .5; return .6 + .2 * dot(g, v.d) + .15 * fbm(uv, 8., 5, 84u) - .3 * smoothstep(.22, .5, fbm(uv, 9., 3, 86u)) - .1 * crackLine(uv, 3., 87u, .025); }
  if (uLayer == 8) { float w = fbm(vec2(uv.x, uv.y), 3., 3, 91u); float g = gn(vec2(uv.x * 4., uv.y * 40. + w * 3.), 40., 92u) * .5 + gn(vec2(uv.x * 8., uv.y * 96.), 96., 93u) * .3; return .55 + .35 * g - .4 * pow(sat(gn(vec2(uv.x * 3., uv.y * 16. + w * 2.), 48., 95u) * 1.6), 3.); }
  if (uLayer == 9) { Vor v = vor(uv * 11., 11., 101u); return .6 + .14 * v.f1 + .04 * fbm(uv, 32., 2, 103u) - .22 * smoothstep(.2, .45, fbm(uv, 5., 4, 104u)); }
  return .5;
}
void main() {
  vec2 uv = vUv; float h = height(uv); vec3 alb = vec3(.5), n; float rough = .8, mask = 0., alpha = h;
  float hx = height(uv + vec2(uPx, 0.)), hy = height(uv + vec2(0., uPx)); float amp[11] = float[11](.022, .055, .085, .080, .060, .030, .026, .036, .022, .016, .0);
  n = normalize(vec3((h - hx) / uPx * amp[uLayer], (h - hy) / uPx * amp[uLayer], 1.)); float big = fbm(uv, 2., 4, 7u), mid = fbm(uv, 7., 3, 8u);
  if (uLayer == 0) { float t = sat(h * 1.2 - .12); alb = mix(vec3(.026, .062, .011), vec3(.145, .250, .038), t); alb = mix(alb, vec3(.235, .245, .060), smoothstep(.05, .5, big + mid * .5) * .55); rough = .86; }
  if (uLayer == 1) { alb = mix(vec3(.050, .031, .019), vec3(.200, .128, .075), sat(h)); alb = mix(alb, vec3(.135, .115, .060), smoothstep(.0, .5, big) * .5); alb = mix(alb, vec3(.24, .20, .155), smoothstep(.72, .95, h) * .7); rough = .95 - .15 * h; }
  if (uLayer == 2) { alb = mix(vec3(.105, .098, .098), vec3(.350, .315, .275), sat(h * 1.1)); alb = mix(alb, vec3(.33, .235, .155), sat(big * 1.2 + .1) * .5); alb *= .86 + .35 * mid; rough = .82; }
  if (uLayer == 3) { alb = mix(vec3(.013, .012, .014), vec3(.082, .074, .076), sat(h)); alb = mix(alb, vec3(.12, .085, .07), sat(mid) * .5); rough = .68 - .2 * sat(h - .5); Vor v = vor((uv + .03 * vec2(fbm(uv, 6., 3, 41u), fbm(uv, 6., 3, 42u))) * 5., 5., 40u); float e = v.f2 - v.f1, run = smoothstep(-.05, .30, fbm(uv, 3., 4, 48u)); mask = (1. - smoothstep(.0, .03 + .11 * run, e)) * run * (.55 + .45 * sat(.5 + mid * 2.)); mask = max(mask, .8 * crackLine(uv, 11., 46u, .035) * smoothstep(.12, .42, fbm(uv, 4., 3, 49u))); }
  if (uLayer == 4) { alb = mix(vec3(.10, .035, .26), vec3(.46, .28, .86), sat(h * 1.1)); alb = mix(alb, vec3(.70, .78, 1.), pow(sat(h), 4.) * .6); rough = .16 + .2 * sat(-mid); mask = crackLine(uv, 3., 55u, .06) * .8 + .2 * sat(h - .3); }
  if (uLayer == 5) { alb = mix(vec3(.010, .008, .022), vec3(.050, .034, .100), sat(h)); rough = .10 + .22 * smoothstep(.0, .5, mid); mask = crackLine(uv, 3., 66u, .022) + .35 * crackLine(uv, 7., 67u, .02); }
  if (uLayer == 6) { alb = mix(vec3(.235, .160, .090), vec3(.520, .390, .235), sat(h)); alb = mix(alb, vec3(.42, .27, .13), sat(big) * .6); rough = .93; }
  if (uLayer == 7) { alb = mix(vec3(.165, .155, .150), vec3(.470, .435, .380), sat(h * 1.25 - .1)); alb = mix(alb, vec3(.40, .32, .23), sat(big + .15) * .5); alb *= .9 + .3 * mid; rough = .80; mask = smoothstep(.0, .35, mid + big); }
  if (uLayer == 8) { alb = mix(vec3(.055, .028, .014), vec3(.300, .170, .085), sat(h)); alb *= .85 + .5 * sat(big + .3); rough = .82; }
  if (uLayer == 9) { float rust = smoothstep(.10, .4, fbm(uv, 5., 4, 104u)); alb = mix(vec3(.36, .33, .30), vec3(.22, .095, .038), rust * .85); rough = mix(.34 + .2 * sat(mid), .85, rust); mask = 1. - rust; }
  if (uLayer == 10) {  // A card of overlapping leaves; mask is the cut-out.
    alb = vec3(.05, .10, .02); mask = 0.; n = vec3(0., 0., 1.); float best = 0.;
    for (int i = 0; i < 34; i++) { uint k = hsh(uint(i) + 900u); vec2 r = rnd2(k); float a = r.x * 6.2831853, rad = sqrt(r.y) * .34; vec2 c = .5 + rad * vec2(cos(a), sin(a)); float la = a + (rnd(hsh(k + 3u)) - .5) * 1.5; vec2 d = uv - c; d = vec2(d.x * cos(la) + d.y * sin(la), -d.x * sin(la) + d.y * cos(la));
      float len = .10 + .055 * rnd(hsh(k + 4u)), x = d.x / len, w = .40 * (1. - x * x) * (1. - .35 * x), e = w * len - abs(d.y); if (abs(x) < 1. && e > 0.) { float m = smoothstep(0., .006, e); mask = max(mask, m); float shade = .35 + .65 * float(i) / 34.; vec3 lc = mix(vec3(.070, .150, .022), vec3(.270, .400, .070), shade * (.6 + .4 * rnd(hsh(k + 6u))));
        lc *= .72 + .28 * smoothstep(.0, .008, abs(d.y)); alb = lc; h = shade; float s = d.y / (w * len + 1e-4); n = normalize(vec3(-sin(la) * s, cos(la) * s, 1.4)); best = shade; } }
    alpha = best; rough = .62; }
  o0 = vec4(sqrt(clamp(alb, 0., 1.)), sat(alpha)); o1 = vec4(n.xy * .5 + .5, rough, sat(mask));
}
)";
static const char* kNoiseFs = R"(
in vec2 vUv; out vec4 o;
void main() { vec2 w = vec2(fbm(vUv, 4., 4, 5u), fbm(vUv, 4., 4, 6u)); float bill = 0., a = .5, f = 5.; for (int i = 0; i < 4; i++) { bill += a * (1. - vor((vUv + w * .06) * f, f, 31u + uint(i)).f1); a *= .5; f *= 2.; }
  o = vec4(sat(.5 + .75 * fbm(vUv + w * .05, 4., 6, 1u)), sat(.5 + .75 * fbm(vUv, 6., 5, 2u)), sat(bill * 1.05), rnd(cell(floor(vUv * 256.), 256., 9u))); }
)";

static GLuint makeArray(int size, int levels) {
  GLuint t; glGenTextures(1, &t); glActiveTexture(GL_TEXTURE0 + U_AUX2); glBindTexture(GL_TEXTURE_2D_ARRAY, t); glTexStorage3D(GL_TEXTURE_2D_ARRAY, levels, GL_RGBA8, size, size, MT_COUNT);
  glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_REPEAT); glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_REPEAT); return t;
}
void MaterialLibrary::bake(int size) {
  destroy(); int levels = 1; while ((size >> levels) > 0) levels++;
  Program p, q; p.begin("bake", "", "", glsl::kFullscreenVs, glsl::kNoiseLib, kBakeFs); q.begin("noise", "", "", glsl::kFullscreenVs, glsl::kNoiseLib, kNoiseFs);
  albedo = makeArray(size, levels); detail = makeArray(size, levels); noise = makeTex2D(GL_RGBA8, 256, 256, GL_LINEAR, GL_REPEAT, 9);
  GLuint fbo; glGenFramebuffers(1, &fbo); glBindFramebuffer(GL_FRAMEBUFFER, fbo); glDisable(GL_DEPTH_TEST); glDisable(GL_BLEND); glDisable(GL_CULL_FACE);
  GLenum bufs[2] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
  if (p.finish()) {
    p.set("uPx", 1.f / float(size)); glViewport(0, 0, size, size);
    for (int i = 0; i < MT_COUNT; i++) {
      glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, albedo, 0, i); glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, detail, 0, i); glDrawBuffers(2, bufs);
      p.seti("uLayer", i); fullscreen();
    }
  }
  glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, 0, 0, 0); glDrawBuffers(1, bufs);
  if (q.finish()) { glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, noise, 0); glViewport(0, 0, 256, 256); fullscreen(); }
  glBindFramebuffer(GL_FRAMEBUFFER, 0); glDeleteFramebuffers(1, &fbo); p.destroy(); q.destroy();
  glActiveTexture(GL_TEXTURE0 + U_AUX2);
  for (GLuint t : {albedo, detail}) { glBindTexture(GL_TEXTURE_2D_ARRAY, t); glGenerateMipmap(GL_TEXTURE_2D_ARRAY); }
  glBindTexture(GL_TEXTURE_2D, noise); glGenerateMipmap(GL_TEXTURE_2D);
}
void MaterialLibrary::destroy() { deleteTex(albedo); deleteTex(detail); deleteTex(noise); }
void MaterialLibrary::bind() const { bindTex(U_MATA, GL_TEXTURE_2D_ARRAY, albedo); bindTex(U_MATB, GL_TEXTURE_2D_ARRAY, detail); bindTex(U_NOISE, GL_TEXTURE_2D, noise); }
}  // namespace sg
