#include "render/glsl.h"
namespace sg::glsl {
// Mirrors struct FrameUbo in renderer.cpp.
const char* kFrame = R"(
precision highp float; precision highp int; precision highp sampler2D; precision highp sampler2DArray; precision highp sampler2DArrayShadow;
layout(std140) uniform Frame {
  mat4 uVP; mat4 uView; mat4 uInvVP; mat4 uShadow[3];
  vec4 uCam;        // xyz eye, w time
  vec4 uSun;        // xyz toward sun, w cloud shadow strength
  vec4 uSunCol;     // rgb, w wind
  vec4 uAmbUp; vec4 uAmbHz; vec4 uAmbDn;   // ambient cube: sky, horizon, rift bounce. Up.w = env reflection gain
  vec4 uFogCol;     // rgb, w density
  vec4 uFogSun;     // in-scatter toward the sun, w height falloff
  vec4 uFogLow;     // colour of the abyss haze, w density
  vec4 uTexel;      // world size of a shadow texel per cascade, w = 1/shadow resolution
  vec4 uEpoch;      // weights of the four epochs
  vec4 uMisc;       // x sunder glow, y light count, z cascades, w pulse
  vec4 uScreen;     // w, h, 1/w, 1/h
  vec4 uFocus;      // local hero's chest xyz, w = its distance from the lens (0 = nobody to keep in view)
  vec4 uGrass;      // grass tint rgb, w deadness
  vec4 uHot;        // colour of cracks and molten ground, w strength
  vec4 uLightPos[16]; vec4 uLightCol[16];
};
#define PI 3.14159265
float sat(float x) { return clamp(x, 0., 1.); }
float sq(float x) { return x * x; }
float pow5(float x) { float y = x * x; return y * y * x; }
float lum(vec3 c) { return dot(c, vec3(.2126, .7152, .0722)); }
float ign(vec2 p) { return fract(52.9829189 * fract(dot(p, vec2(.06711056, .00583715)))); }
float hash1(float n) { return fract(sin(n * 12.9898) * 43758.5453); }
)";

const char* kLighting = R"(
uniform sampler2DArrayShadow uShadowTex; uniform sampler2D uNoise;
struct Surf { vec3 p, n, alb; float rough, metal, ao; vec3 emi; float thin; };
// All sun colours are pre-divided by PI, so diffuse is simply albedo * nl * colour.
float shadowTap(vec2 uv, float l, float z) { return texture(uShadowTex, vec4(uv, l, z)); }
float shadowSoft(vec3 sc, float l) {
#if Q == 0
  return shadowTap(sc.xy, l, sc.z);
#elif Q == 1
  float t = uTexel.w * .75;
  return .25 * (shadowTap(sc.xy + vec2(-t, -t), l, sc.z) + shadowTap(sc.xy + vec2(t, -t), l, sc.z) + shadowTap(sc.xy + vec2(-t, t), l, sc.z) + shadowTap(sc.xy + vec2(t, t), l, sc.z));
#else
  // 5x5 tent from nine bilinear comparisons.
  float inv = 1. / uTexel.w; vec2 uv = sc.xy * inv, base = floor(uv + .5); float s = uv.x + .5 - base.x, t = uv.y + .5 - base.y; base = (base - .5) * uTexel.w;
  vec3 uw = vec3(4. - 3. * s, 7., 1. + 3. * s), vw = vec3(4. - 3. * t, 7., 1. + 3. * t);
  vec3 u = vec3((3. - 2. * s) / uw.x - 2., (3. + s) / uw.y, s / uw.z + 2.) * uTexel.w, v = vec3((3. - 2. * t) / vw.x - 2., (3. + t) / vw.y, t / vw.z + 2.) * uTexel.w;
  float r = 0.;
  r += uw.x * vw.x * shadowTap(base + vec2(u.x, v.x), l, sc.z) + uw.y * vw.x * shadowTap(base + vec2(u.y, v.x), l, sc.z) + uw.z * vw.x * shadowTap(base + vec2(u.z, v.x), l, sc.z);
  r += uw.x * vw.y * shadowTap(base + vec2(u.x, v.y), l, sc.z) + uw.y * vw.y * shadowTap(base + vec2(u.y, v.y), l, sc.z) + uw.z * vw.y * shadowTap(base + vec2(u.z, v.y), l, sc.z);
  r += uw.x * vw.z * shadowTap(base + vec2(u.x, v.z), l, sc.z) + uw.y * vw.z * shadowTap(base + vec2(u.y, v.z), l, sc.z) + uw.z * vw.z * shadowTap(base + vec2(u.z, v.z), l, sc.z);
  return r / 144.;
#endif
}
float cloudShade(vec3 p) { vec2 q = p.xz - uSun.xz * (p.y / max(uSun.y, .2)); return 1. - uSun.w * smoothstep(.42, .62, texture(uNoise, q * .0065 + uCam.w * vec2(.0022, .0009)).r); }
float sunShadow(vec3 p, vec3 n) {
  float nl = sat(dot(n, uSun.xyz)), r = 1.; int count = int(uMisc.z);
  for (int i = 0; i < count; i++) {
    float tx = i == 0 ? uTexel.x : i == 1 ? uTexel.y : uTexel.z;
    vec3 q = p + n * tx * (1.1 + 1.9 * (1. - nl)); vec3 sc = (uShadow[i] * vec4(q, 1.)).xyz; vec2 e = abs(sc.xy - .5); float m = max(e.x, e.y);
    if (m < .485) { r = shadowSoft(sc, float(i)); if (i == count - 1) r = mix(r, 1., smoothstep(.40, .485, m)); break; }
  }
  return r * cloudShade(p);
}
vec3 ambient(vec3 n, float y) {
  vec3 w = n * n; float depth = smoothstep(1., -12., y);   // above the deck the bounce comes off the ground, below it off the rift
  vec3 dn = uAmbDn.rgb * (.10 + 1.8 * depth) + uAmbHz.rgb * .26 * (1. - depth), side = mix(uAmbHz.rgb, uAmbDn.rgb, .06 + .54 * depth);
  side += uFogSun.rgb * .12 * sq(sat(dot(n, normalize(vec3(uSun.x, 0., uSun.z))) * .5 + .5));
  return side * (w.x + w.z) + (n.y > 0. ? uAmbUp.rgb : dn) * w.y;
}
vec3 envSpec(vec3 r, float rough, float y) {
  float t = smoothstep(0., .25 + rough * .9, abs(r.y)); vec3 c = mix(uAmbHz.rgb * 1.25, r.y > 0. ? uAmbUp.rgb : mix(uAmbHz.rgb * .3, uAmbDn.rgb * 1.3, smoothstep(2., -8., y)), t);
#if Q >= 1
  float cl = texture(uNoise, r.xz / (abs(r.y) + .35) * .11).r; c *= mix(1., .55 + cl * 1.0, (1. - rough) * .8);
#endif
  c += uFogSun.rgb * pow(sat(dot(r, uSun.xyz)), mix(48., 4., rough)) * mix(1.2, .25, rough); return c * uAmbUp.w;
}
vec3 envBrdf(vec3 f0, float rough, float nv) {
  vec4 r = rough * vec4(-1., -.0275, -.572, .022) + vec4(1., .0425, 1.04, -.04); float a = min(r.x * r.x, exp2(-9.28 * nv)) * r.x + r.y; vec2 ab = vec2(-1.04, 1.04) * a + r.zw; return f0 * ab.x + ab.y;
}
vec3 brdf(vec3 dif, vec3 f0, float rough, vec3 n, vec3 v, vec3 l, float nv) {
  float nl = sat(dot(n, l)); if (nl <= 0.) return vec3(0.);
  vec3 h = normalize(l + v); float nh = sat(dot(n, h)), a = max(rough * rough, .015), a2 = a * a, d = nh * nh * (a2 - 1.) + 1., k = a * .5;
  float D = a2 / (d * d), V = .25 / (mix(nv, 1., k) * mix(nl, 1., k)); vec3 F = f0 + (1. - f0) * pow5(1. - sat(dot(v, h)));
  return (dif + min(D * V, 24.) * F) * nl;
}
vec3 pointLights(Surf s, vec3 dif, vec3 f0, vec3 v, float nv) {
  vec3 c = vec3(0.); int n = int(uMisc.y);
  for (int i = 0; i < n; i++) {
    vec3 l = uLightPos[i].xyz - s.p; float d2 = dot(l, l), r = uLightPos[i].w, x = d2 / (r * r); if (x >= 1.) continue;
    float att = sq(1. - x) / (1. + d2 * .18); l *= inversesqrt(d2 + 1e-4);
#if Q == 0
    c += dif * sat(dot(s.n, l) * .8 + .2) * uLightCol[i].rgb * att;
#else
    c += (brdf(dif, f0, max(s.rough, .25), s.n, v, l, nv) + dif * .12) * uLightCol[i].rgb * att;
#endif
  }
  float m = max(c.r, max(c.g, c.b)); c *= 1. / (1. + max(m - .5, 0.) * .42);   // a dozen blasts at once still leave form and hue in the ground
  return c * mix(.5, 1., s.ao);
}
vec3 fogged(vec3 c, vec3 p) {
  vec3 d = p - uCam.xyz; float l = length(d); d /= max(l, 1e-3);
  float b = uFogSun.w, dy = d.y * l * b, k = abs(dy) > 1e-3 ? (1. - exp(-dy)) / dy : 1.;
  float amt = uFogCol.w * l * exp(-b * max(uCam.y + 2., -10.)) * clamp(k, 0., 12.), f = 1. - exp(-amt);
  vec3 fc = mix(uFogCol.rgb, uFogSun.rgb, pow(sat(dot(d, uSun.xyz)), 6.) * .85);
  // Haze that pools in the rift.
  float low = 1. - exp(-uFogLow.w * max(0., -4. - p.y) * min(1., l * .04));
  c = mix(c, uFogLow.rgb, sat(low)); return mix(c, fc, sat(f));
}
#ifdef FRAG
// How solid loose matter may be here: it thins on the lens, on the sight line to the local hero and round the aim ray.
float openView(vec3 p, float lo, float hi) {
  vec3 d = p - uCam.xyz; float l = length(d), k = smoothstep(lo, hi, l); if (uFocus.w <= 0.) return k;
  vec3 h = (uFocus.xyz - uCam.xyz) / uFocus.w, f = -vec3(uView[0].z, uView[1].z, uView[2].z); float t = dot(d, h), u = dot(d, f);
  if (t < uFocus.w - .6) k = min(k, mix(.12, 1., smoothstep(.55, 1.5, length(d - h * t)))); if (u < uFocus.w + 2.) k = min(k, mix(.12, 1., smoothstep(.4, 1.2, length(d - f * u)))); return k;
}
#endif
vec3 shade(Surf s) {
  vec3 v = normalize(uCam.xyz - s.p); float nv = max(dot(s.n, v), .04); vec3 dif = s.alb * (1. - s.metal), f0 = mix(vec3(.04), s.alb, s.metal);
  float sh = sunShadow(s.p, s.n); vec3 c = brdf(dif, f0, s.rough, s.n, v, uSun.xyz, nv) * uSunCol.rgb * sh;
  c += dif * s.thin * uSunCol.rgb * sh * (.35 * sat(-dot(s.n, uSun.xyz) * .6 + .4) + .5 * pow(sat(dot(-v, uSun.xyz)), 4.));
  float ao2 = s.ao * s.ao; vec3 amb = ambient(s.n, s.p.y) * dif * mix(s.ao, ao2, .5);
  vec3 r = reflect(-v, s.n); amb += envSpec(r, s.rough, s.p.y) * envBrdf(f0, s.rough, nv) * sat(ao2 * 1.2 - .1);
  c += amb + pointLights(s, dif, f0, v, nv) + s.emi; return c;
}
)";

const char* kMaterials = R"(
uniform sampler2DArray uMatA; uniform sampler2DArray uMatB;
struct Mat { vec3 alb; float h; vec3 n; float rough, mask; };
// Triplanar fetch with explicit gradients, so planes and layers can be skipped inside branches. Whiteout normal blend.
Mat triplanar(float layer, vec3 q, vec3 n, vec3 dx, vec3 dy, vec3 bw) {
  Mat m; m.alb = vec3(0.); m.h = 0.; m.n = vec3(0.); m.rough = 0.; m.mask = 0.; vec4 a, b; vec3 t;
  if (bw.x > .01) { a = textureGrad(uMatA, vec3(q.zy, layer), dx.zy, dy.zy); b = textureGrad(uMatB, vec3(q.zy, layer), dx.zy, dy.zy); t = vec3(b.xy * 2. - 1., 1.);
    m.alb += a.rgb * a.rgb * bw.x; m.h += a.a * bw.x; m.rough += b.z * bw.x; m.mask += b.w * bw.x; m.n += vec3(n.x * t.z, n.y + t.y, n.z + t.x) * bw.x; }
  if (bw.y > .01) { a = textureGrad(uMatA, vec3(q.xz, layer), dx.xz, dy.xz); b = textureGrad(uMatB, vec3(q.xz, layer), dx.xz, dy.xz); t = vec3(b.xy * 2. - 1., 1.);
    m.alb += a.rgb * a.rgb * bw.y; m.h += a.a * bw.y; m.rough += b.z * bw.y; m.mask += b.w * bw.y; m.n += vec3(n.x + t.x, n.y * t.z, n.z + t.y) * bw.y; }
  if (bw.z > .01) { a = textureGrad(uMatA, vec3(q.xy, layer), dx.xy, dy.xy); b = textureGrad(uMatB, vec3(q.xy, layer), dx.xy, dy.xy); t = vec3(b.xy * 2. - 1., 1.);
    m.alb += a.rgb * a.rgb * bw.z; m.h += a.a * bw.z; m.rough += b.z * bw.z; m.mask += b.w * bw.z; m.n += vec3(n.x + t.x, n.y + t.y, n.z * t.z) * bw.z; }
  return m;
}
vec3 triWeights(vec3 n) {
  vec3 w = pow(abs(n), vec3(5.));
#if Q == 0
  w = step(w.yzx, w) * step(w.zxy, w); 
#else
  w = max(w / (w.x + w.y + w.z) - .12, 0.);
#endif
  return w / max(w.x + w.y + w.z, 1e-4);
}
vec3 molten(float t) { return uHot.rgb * (t * 1.4 + t * t * 3.2) + vec3(1., .75, .35) * pow(t, 5.) * 3.; }
)";

const char* kFullscreenVs = R"(
out vec2 vUv; void main() { vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2)); vUv = p; gl_Position = vec4(p * 2. - 1., 0., 1.); }
)";

const char* kNoiseLib = R"(
precision highp float; precision highp int;
#define PI 3.14159265
float sat(float x) { return clamp(x, 0., 1.); }
uint hsh(uint x) { x ^= x >> 16u; x *= 0x7feb352du; x ^= x >> 15u; x *= 0x846ca68bu; return x ^ (x >> 16u); }
uint cell(vec2 i, float per, uint seed) { ivec2 c = ivec2(mod(i, per)); return hsh(uint(c.x) + hsh(uint(c.y) + hsh(seed))); }
float rnd(uint h) { return float(h & 0xffffffu) / 16777216.; }
vec2 rnd2(uint h) { return vec2(rnd(h), rnd(hsh(h + 77u))); }
float gn(vec2 p, float per, uint seed) {
  vec2 i = floor(p), f = p - i, u = f * f * f * (f * (f * 6. - 15.) + 10.); float v[4];
  for (int k = 0; k < 4; k++) { vec2 o = vec2(float(k & 1), float(k >> 1)); float a = rnd(cell(i + o, per, seed)) * 6.2831853; v[k] = dot(vec2(cos(a), sin(a)), f - o); }
  return mix(mix(v[0], v[1], u.x), mix(v[2], v[3], u.x), u.y) * 1.5;
}
float fbm(vec2 uv, float f, int oct, uint seed) { float s = 0., a = .5; for (int i = 0; i < oct; i++) { s += a * gn(uv * f, f, seed + uint(i)); f *= 2.; a *= .5; } return s; }
struct Vor { float f1, f2; vec2 d; uint id; };
Vor vor(vec2 p, float per, uint seed) {
  vec2 i = floor(p), f = p - i; Vor r; r.f1 = 9.; r.f2 = 9.; r.d = vec2(0.); r.id = 0u;
  for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) { vec2 o = vec2(float(x), float(y)); uint h = cell(i + o, per, seed); vec2 d = o + .12 + .76 * rnd2(h) - f; float l = length(d);
    if (l < r.f1) { r.f2 = r.f1; r.f1 = l; r.d = d; r.id = h; } else if (l < r.f2) r.f2 = l; }
  return r;
}
)";
}  // namespace sg::glsl
