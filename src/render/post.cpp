#include "render/post.h"
#include <cstdio>
#include "render/glsl.h"

namespace sg {
using namespace gfx;
namespace {
const char* kHead = "precision highp float; in vec2 vUv; out vec4 o; uniform sampler2D uColor; uniform vec4 uPx;\n";
const char* kDown = R"(
uniform float uFirst; vec3 T(float x, float y) { return min(texture(uColor, vUv + uPx.xy * vec2(x, y)).rgb, vec3(60.)); }
void main() {
#if Q == 0
  vec3 c = (T(-1., -1.) + T(1., -1.) + T(-1., 1.) + T(1., 1.)) * .25;
#else
  vec3 a = T(-1., -1.) + T(1., -1.) + T(-1., 1.) + T(1., 1.), e = T(-2., -2.) + T(2., -2.) + T(-2., 2.) + T(2., 2.), b = T(0., -2.) + T(0., 2.) + T(-2., 0.) + T(2., 0.); vec3 c = a * .125 + e * .03125 + b * .0625 + T(0., 0.) * .125;
#endif
  if (uFirst > 0.) { float l = max(c.r, max(c.g, c.b)), k = max(l - 1.15, 0.); k = k * k / (k + .9); c *= k / max(l, 1e-4); c = c / (1. + l * .085); }   // only emissives and glints survive
  o = vec4(c, 1.);
}
)";
const char* kUp = R"(
void main() { vec2 d = uPx.xy; vec3 c = texture(uColor, vUv).rgb * 4.; c += (texture(uColor, vUv + vec2(d.x, 0.)).rgb + texture(uColor, vUv - vec2(d.x, 0.)).rgb + texture(uColor, vUv + vec2(0., d.y)).rgb + texture(uColor, vUv - vec2(0., d.y)).rgb) * 2.;
  c += texture(uColor, vUv + d).rgb + texture(uColor, vUv - d).rgb + texture(uColor, vUv + vec2(d.x, -d.y)).rgb + texture(uColor, vUv + vec2(-d.x, d.y)).rgb; o = vec4(c / 16., 1.); }
)";
const char* kCopy = "void main() { o = vec4(texture(uColor, vUv).rgb, 1.); }\n";
const char* kSsao = R"(
uniform sampler2D uDepth; uniform vec4 uProj; // tan half fov x,y, near-far terms
float lin(float z) { return uProj.w / (z * 2. - 1. + uProj.z); }
vec3 pos(vec2 uv) { float z = lin(textureLod(uDepth, uv, 0.).r); return vec3((uv * 2. - 1.) * uProj.xy * z, z); }
float ign(vec2 p) { return fract(52.9829189 * fract(dot(p, vec2(.06711056, .00583715)))); }
void main() {
  vec3 p = pos(vUv); if (p.z > 120.) { o = vec4(1., 1., 0., 1.); return; }
  vec3 r = pos(vUv + vec2(uPx.x, 0.)) - p, l = p - pos(vUv - vec2(uPx.x, 0.)), t = pos(vUv + vec2(0., uPx.y)) - p, b = p - pos(vUv - vec2(0., uPx.y)); vec3 n = normalize(cross(abs(r.z) < abs(l.z) ? r : l, abs(t.z) < abs(b.z) ? t : b)); if (dot(n, p) > 0.) n = -n;
  float R = .95, sr = clamp(R / (p.z * uProj.y * 2.), .006, .16), a = ign(gl_FragCoord.xy) * 6.2831853, occ = 0.; const int N = Q >= 3 ? 14 : 9;
  for (int i = 0; i < N; i++) { float k = (float(i) + .6) / float(N), th = a + float(i) * 2.39996; vec2 uv = vUv + vec2(cos(th) * uPx.x / uPx.y, sin(th)) * sr * k; vec3 v = pos(uv) - p; float d2 = dot(v, v), nv = dot(v, n) - .02 - p.z * .0012; occ += max(nv, 0.) * inversesqrt(d2 + .001) * smoothstep(1., 0., d2 / (R * R * 1.6)); }
  o = vec4(clamp(1. - occ * 1.75 / float(N) , 0., 1.), clamp(p.z / 120., 0., 1.), 0., 1.);
}
)";
const char* kBlur = R"(
uniform vec4 uDir; void main() { vec2 c = texture(uColor, vUv).rg; float s = c.r, w = 1.; for (int i = -3; i <= 3; i++) { if (i == 0) continue; vec2 q = texture(uColor, vUv + uDir.xy * float(i)).rg; float k = exp(-float(i * i) * .14) * max(0., 1. - abs(q.g - c.g) * 120. / (.25 + c.g * 6.)); s += q.r * k; w += k; } o = vec4(s / w, c.g, 0., 1.); }
)";
const char* kAoMul = R"(
uniform sampler2D uAux0; void main() { float a = texture(uAux0, vUv).r; o = vec4(mix(vec3(.10, .075, .12), vec3(1.), a), 1.); }
)";
const char* kShaft = R"(
uniform sampler2D uDepth; uniform vec4 uSunUv; uniform float uPass;
float ign(vec2 p) { return fract(52.9829189 * fract(dot(p, vec2(.06711056, .00583715)))); }
void main() { vec2 d = (uSunUv.xy - vUv); float j = ign(gl_FragCoord.xy), s = 0.; 
  if (uPass < .5) { d *= .9 / 20.; for (int i = 0; i < 20; i++) { vec2 uv = vUv + d * (float(i) + j); vec2 e = (uv - uSunUv.xy) * vec2(uSunUv.z, 1.); s += step(.99999, textureLod(uDepth, uv, 0.).r) * smoothstep(.75, .0, length(e)) * (1. - float(i) / 24.); } o = vec4(s / 13.); }
  else { for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) s += texture(uColor, vUv + vec2(float(x), float(y)) * uPx.xy).r; o = vec4(s / 9.); } }
)";
// The smallest bloom level is the picture's average glare. When a blast fills the frame both glare and exposure back off at once.
const char* kCompVs = R"(
out vec2 vUv; flat out vec2 vHot; uniform sampler2D uAux2;
void main() { vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2)); vUv = p; gl_Position = vec4(p * 2. - 1., 0., 1.);
  vec3 s = textureLod(uAux2, vec2(.5), 0.).rgb * 2.; for (int i = 0; i < 6; i++) { float a = float(i) * 1.0472; s += textureLod(uAux2, .5 + vec2(cos(a), sin(a)) * .27, 0.).rgb; }
  float l = max(dot(s, vec3(.3, .5, .2)) / 8. - .22, 0.); vHot = vec2(1. / (1. + l * 1.6), 1. / (1. + l * .30)); }
)";
const char* kComp = R"(
flat in vec2 vHot; uniform sampler2D uAux0, uAux1; uniform vec4 uLift, uGain, uFx, uShaft, uFx2;
vec3 filmic(vec3 x) {   // Hill ACES fit, eased so saturated emissives keep their hue
  const mat3 A = mat3(.59719, .07600, .02840, .35458, .90834, .13383, .04823, .01566, .83777), B = mat3(1.60475, -.10208, -.00327, -.53108, 1.10813, -.07276, -.07367, -.00605, 1.07602);
  vec3 v = A * x; v = (v * (v + .0245786) - .000090537) / (v * (.983729 * v + .4329510) + .238081); v = clamp(B * v, 0., 1.);
  float l = max(x.r, max(x.g, x.b)); vec3 hue = x / max(l, 1e-4) * (1. - exp(-l * 1.35)); return mix(v, hue, mix(.46, .86, smoothstep(1.6, 8., l) * (1. - smoothstep(26., 60., l))));   // stacked light goes to its own colour, not to cream; only the sun's disc is hot enough to go white
}
float ign(vec2 p) { return fract(52.9829189 * fract(dot(p, vec2(.06711056, .00583715)))); }
void main() {
  vec2 uv = vUv, q = uv - .5; float r2 = dot(q, q);
#if Q >= 2
  float ca = (.0012 + .010 * uFx.y + .012 * uFx.x) * r2 * 4.; vec3 c = vec3(texture(uColor, uv - q * ca).r, texture(uColor, uv).g, texture(uColor, uv + q * ca).b);
#else
  vec3 c = texture(uColor, uv).rgb;
#endif
  c = max(c, 0.) + texture(uAux0, uv).rgb * uLift.w * vHot.x;
#if Q >= 2
  c += uShaft.rgb * texture(uAux1, uv).r * uShaft.w;
#endif
  c *= uGain.w * vHot.y * (1. + uFx.x * 1.1); c = filmic(c * 1.05); c = c * uGain.rgb + uLift.rgb * (1. - c);
  float l = dot(c, vec3(.2126, .7152, .0722)); c = mix(vec3(l), c, uFx2.x * (1. - .92 * uFx.z)); c = max(mix(vec3(.18), c, uFx2.y + .10 * uFx.z), 0.);
  c *= 1. - .34 * smoothstep(.16, .62, r2) - .25 * uFx.z * smoothstep(.05, .5, r2) - uFx.w * .28 * smoothstep(.05, .5, r2);
  float edge = smoothstep(.15, .58, r2 + .02 * sin(uFx2.z * 9.)); c = mix(c, vec3(.55, .02, .015) * (.35 + c), edge * uFx.y * .80);
  c = mix(c, vec3(1., .97, .91), sat01(uFx.x * uFx.x * uFx.x * .55));
  c = pow(max(c, 0.), vec3(1. / 2.2)); c += (ign(gl_FragCoord.xy + 3.) - .5) / 255.; o = vec4(c, dot(c, vec3(.299, .587, .114)));
}
)";
const char* kFxaa = R"(
float L(vec2 p) { return texture(uColor, p).a; }
void main() {
  vec2 d = uPx.xy; vec4 m = texture(uColor, vUv); float n = L(vUv + vec2(0., d.y)), s = L(vUv - vec2(0., d.y)), e = L(vUv + vec2(d.x, 0.)), w = L(vUv - vec2(d.x, 0.)), lo = min(m.a, min(min(n, s), min(e, w))), hi = max(m.a, max(max(n, s), max(e, w))), rng = hi - lo; vec3 c = m.rgb;
  if (rng > max(.035, hi * .10)) {
    float ne = L(vUv + d), sw = L(vUv - d), nw = L(vUv + vec2(-d.x, d.y)), se = L(vUv + vec2(d.x, -d.y)); vec2 dir = vec2(-((nw + ne) - (sw + se)) - 2. * (n - s), (nw + sw) - (ne + se) + 2. * (w - e));
    float hz = abs(nw + ne - 2. * n) + 2. * abs(w + e - 2. * m.a) + abs(sw + se - 2. * s), vt = abs(nw + sw - 2. * w) + 2. * abs(n + s - 2. * m.a) + abs(ne + se - 2. * e); bool h = hz >= vt;
    float a = h ? n : e, b = h ? s : w; vec2 stp = h ? vec2(0., d.y) : vec2(d.x, 0.); float ga = abs(a - m.a), gb = abs(b - m.a), g = max(ga, gb) * .25; if (gb > ga) { stp = -stp; a = b; } float mid = (a + m.a) * .5;
    vec2 p = vUv + stp * .5, al = h ? vec2(d.x, 0.) : vec2(0., d.y), p0 = p, p1 = p; float e0 = 0., e1 = 0.; bool d0 = false, d1 = false; float st = 1.;
    for (int i = 0; i < 9; i++) { if (!d0) { p0 -= al * st; e0 = L(p0) - mid; d0 = abs(e0) >= g; } if (!d1) { p1 += al * st; e1 = L(p1) - mid; d1 = abs(e1) >= g; } if (d0 && d1) break; if (i > 2) st = 2.; if (i > 6) st = 4.; }
    float t0 = h ? vUv.x - p0.x : vUv.y - p0.y, t1 = h ? p1.x - vUv.x : p1.y - vUv.y; bool near0 = t0 < t1; float off = ((near0 ? e0 : e1) < 0.) != (m.a - mid < 0.) ? .5 - min(t0, t1) / (t0 + t1) : 0.;
    float avg = (2. * (n + s + e + w) + ne + nw + se + sw) / 12., sub = clamp(abs(avg - m.a) / rng, 0., 1.); sub = sub * sub * (3. - 2. * sub); off = max(off, sub * sub * .55); c = texture(uColor, vUv + stp * off).rgb;
  }
  vec3 bl = (texture(uColor, vUv + d * .75).rgb + texture(uColor, vUv - d * .75).rgb + texture(uColor, vUv + vec2(d.x, -d.y) * .75).rgb + texture(uColor, vUv + vec2(-d.x, d.y) * .75).rgb) * .25; c = clamp(c + clamp((c - bl) * uPx.z, -.06, .06), 0., 1.);   // restore bite lost to filtering and upscaling
  o = vec4(c, 1.);
}
)";
// Edge-directed upscale from the internal to the output resolution: a Lanczos-like kernel over 12 texels, turned and stretched
// along the local edge and clamped to its four nearest texels so it cannot ring. Same idea as AMD's EASU.
const char* kScale = R"(
vec3 F(vec2 p) { return texelFetch(uColor, ivec2(clamp(p, vec2(0.), uPx.xy - 1.)), 0).rgb; }
float Y(vec3 c) { return c.g + .5 * (c.r + c.b); }
void edge(inout vec2 dir, inout float len, float w, float a, float b, float c, float d, float e) {
  vec2 g = vec2(d - b, e - a), m = max(vec2(max(abs(d - c), abs(c - b)), max(abs(e - c), abs(c - a))), 1e-4), l = clamp(abs(g) / m, 0., 1.); dir += g * w; len += dot(l * l, vec2(w)); }
void tap(inout vec4 s, vec2 off, vec2 dir, vec2 len, float lob, float clp, vec3 c) {
  vec2 v = vec2(dot(off, dir), dot(off, vec2(-dir.y, dir.x))) * len; float d2 = min(dot(v, v), clp), b = .4 * d2 - 1., a = lob * d2 - 1.; b = 1.5625 * b * b - .5625; s += vec4(c, 1.) * (b * a * a); }
void main() {
  vec2 p = vUv * uPx.xy - .5, q = floor(p); p -= q;
  vec3 b = F(q + vec2(0., -1.)), c = F(q + vec2(1., -1.)), e = F(q + vec2(-1., 0.)), f = F(q), g = F(q + vec2(1., 0.)), h = F(q + vec2(2., 0.)), i = F(q + vec2(-1., 1.)), j = F(q + vec2(0., 1.)), k = F(q + 1.), l = F(q + vec2(2., 1.)), n = F(q + vec2(0., 2.)), r = F(q + vec2(1., 2.));
  float yf = Y(f), yg = Y(g), yj = Y(j), yk = Y(k); vec2 dir = vec2(0.); float len = 0.;
  edge(dir, len, (1. - p.x) * (1. - p.y), Y(b), Y(e), yf, yg, yj); edge(dir, len, p.x * (1. - p.y), Y(c), yf, yg, Y(h), yk); edge(dir, len, (1. - p.x) * p.y, yf, Y(i), yj, yk, Y(n)); edge(dir, len, p.x * p.y, yg, yj, yk, Y(l), Y(r));
  float d2 = dot(dir, dir); dir = d2 < 3e-5 ? vec2(1., 0.) : dir * inversesqrt(d2); len = len * .5; len *= len; float st = 1. / max(abs(dir.x), abs(dir.y)); vec2 sc = vec2(1. + (st - 1.) * len, 1. - .5 * len); float lob = .5 - .29 * len, clp = 1. / lob; vec4 s = vec4(0.);
  tap(s, vec2(0., -1.) - p, dir, sc, lob, clp, b); tap(s, vec2(1., -1.) - p, dir, sc, lob, clp, c); tap(s, vec2(-1., 0.) - p, dir, sc, lob, clp, e); tap(s, -p, dir, sc, lob, clp, f); tap(s, vec2(1., 0.) - p, dir, sc, lob, clp, g); tap(s, vec2(2., 0.) - p, dir, sc, lob, clp, h);
  tap(s, vec2(-1., 1.) - p, dir, sc, lob, clp, i); tap(s, vec2(0., 1.) - p, dir, sc, lob, clp, j); tap(s, 1. - p, dir, sc, lob, clp, k); tap(s, vec2(2., 1.) - p, dir, sc, lob, clp, l); tap(s, vec2(0., 2.) - p, dir, sc, lob, clp, n); tap(s, vec2(1., 2.) - p, dir, sc, lob, clp, r);
  o = vec4(clamp(s.rgb / s.w, min(min(f, g), min(j, k)), max(max(f, g), max(j, k))), 1.);
}
)";
}  // namespace

bool Post::init(Quality q) {
  if (caps().contextLost) for (Program* p : {&down_, &up_, &comp_, &fxaa_, &copyP_, &ssao_, &blur_, &aoMul_, &shaftP_, &scaleP_}) p->forget();
  q_ = q; hdr_ = caps().halfColor; fmt_ = !hdr_ ? GL_RGBA8 : (q == Q_LOW && caps().floatColor) ? GL_R11F_G11F_B10F : GL_RGBA16F; maxMs_ = hdr_ && caps().maxSamples > 1 ? std::min(4, caps().maxSamples) : 0; ms_ = q >= Q_HIGH ? maxMs_ : 0;
  char def[64]; snprintf(def, sizeof def, "#define Q %d\n#define sat01(x) clamp(x, 0., 1.)\n", int(q)); const char* fsVs = glsl::kFullscreenVs;
  struct { Program* p; const char *n, *f; } L[] = {{&down_, "bloom down", kDown}, {&up_, "bloom up", kUp}, {&comp_, "composite", kComp}, {&fxaa_, "fxaa", kFxaa}, {&scaleP_, "upscale", kScale}, {&copyP_, "copy", kCopy}, {&ssao_, "ssao", kSsao}, {&blur_, "ao blur", kBlur}, {&aoMul_, "ao apply", kAoMul}, {&shaftP_, "shafts", kShaft}};
  int n = q >= Q_HIGH ? 10 : 6; for (int i = 0; i < n; i++) L[i].p->begin(L[i].n, def, "", L[i].p == &comp_ ? kCompVs : fsVs, kHead, L[i].f); bool ok = true; for (int i = 0; i < n; i++) ok &= L[i].p->finish(); w_ = h_ = 0; return ok;
}
void Post::destroy(bool lost) {
  GLuint* t[] = {&color_, &depth_, &depthCopy_, &copy_, &ldr_, &ao_[0], &ao_[1], &shaft_[0], &shaft_[1], &haze_, &aa_}; GLuint* f[] = {&fbo_, &depthFbo_, &copyFbo_, &msFbo_, &ldrFbo_, &aoFbo_[0], &aoFbo_[1], &shaftFbo_[0], &shaftFbo_[1], &hazeFbo_, &aaFbo_};
  for (GLuint* x : t) { if (lost) *x = 0; deleteTex(*x); } for (GLuint* x : f) { if (lost) *x = 0; deleteFbo(*x); } for (int i = 0; i < LEVELS; i++) { if (lost) bloom_[i] = bloomFbo_[i] = 0; deleteTex(bloom_[i]); deleteFbo(bloomFbo_[i]); } if (lost) msColor_ = msDepth_ = 0; deleteRb(msColor_); deleteRb(msDepth_); w_ = h_ = 0;
}
void Post::resize(int ow, int oh, float s, bool smooth) {
  int w = std::max(16, int(ow * s + .5f) & ~1), h = std::max(16, int(oh * s + .5f) & ~1); const int ms = smooth || q_ >= Q_HIGH ? maxMs_ : 0; if (w == w_ && h == h_ && ms == ms_ && (aa_ != 0) == (w < ow * .97f)) return; destroy(false); w_ = w; h_ = h; ms_ = ms;
  color_ = makeTex2D(fmt_, w, h, GL_LINEAR); depth_ = makeTex2D(GL_DEPTH_COMPONENT24, w, h, GL_NEAREST); fbo_ = makeFbo(color_, depth_);
  if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE && fmt_ != GL_RGBA8) { fmt_ = GL_RGBA8; hdr_ = false; maxMs_ = 0; w_ = 0; resize(ow, oh, s, smooth); return; }
  if (ms_) { msColor_ = makeRenderbuffer(fmt_, w, h, ms_); msDepth_ = makeRenderbuffer(GL_DEPTH_COMPONENT24, w, h, ms_); glGenFramebuffers(1, &msFbo_); glBindFramebuffer(GL_FRAMEBUFFER, msFbo_); glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, msColor_); glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, msDepth_);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) { maxMs_ = 0; w_ = 0; resize(ow, oh, s, smooth); return; } }
  if (q_ >= Q_MEDIUM) { depthCopy_ = makeTex2D(GL_DEPTH_COMPONENT24, w, h, GL_NEAREST); depthFbo_ = makeFbo(0, depthCopy_); copy_ = makeTex2D(fmt_, w / 2, h / 2, GL_LINEAR); copyFbo_ = makeFbo(copy_, 0); haze_ = makeTex2D(fmt_, w / 4, h / 4, GL_LINEAR); hazeFbo_ = makeFbo(haze_, 0); }
  if (q_ >= Q_HIGH) for (int i = 0; i < 2; i++) { ao_[i] = makeTex2D(GL_RG8, w / 2, h / 2, GL_LINEAR); aoFbo_[i] = makeFbo(ao_[i], 0); shaft_[i] = makeTex2D(GL_R8, w / 4, h / 4, GL_LINEAR); shaftFbo_[i] = makeFbo(shaft_[i], 0); }
  ldr_ = makeTex2D(GL_RGBA8, w, h, GL_LINEAR); ldrFbo_ = makeFbo(ldr_, 0); if (w < ow * .97f) { aa_ = makeTex2D(GL_RGBA8, w, h, GL_LINEAR); aaFbo_ = makeFbo(aa_, 0); } int bw = q_ == Q_LOW ? w / 4 : w / 2, bh = q_ == Q_LOW ? h / 4 : h / 2; levels_ = 0;
  for (int i = 0; i < (q_ == Q_LOW ? 4 : LEVELS) && bw > 5 && bh > 5; i++) { bw_[i] = bw; bh_[i] = bh; bloom_[i] = makeTex2D(fmt_, bw, bh, GL_LINEAR); bloomFbo_[i] = makeFbo(bloom_[i], 0); levels_++; bw /= 2; bh /= 2; }
}
void Post::quad(GLuint f, int w, int h) { glBindFramebuffer(GL_FRAMEBUFFER, f); glViewport(0, 0, w, h); fullscreen(); }
void Post::resolveOpaque() {
  if (ms_) { glBindFramebuffer(GL_READ_FRAMEBUFFER, msFbo_); glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo_); glBlitFramebuffer(0, 0, w_, h_, 0, 0, w_, h_, GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT, GL_NEAREST); GLenum a[2] = {GL_COLOR_ATTACHMENT0, GL_DEPTH_ATTACHMENT}; glInvalidateFramebuffer(GL_READ_FRAMEBUFFER, 2, a); }
  if (depthCopy_) { glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo_); glBindFramebuffer(GL_DRAW_FRAMEBUFFER, depthFbo_); glBlitFramebuffer(0, 0, w_, h_, 0, 0, w_, h_, GL_DEPTH_BUFFER_BIT, GL_NEAREST); }
  glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
}
void Post::ambientOcclusion(const Mat4& pr) {
  if (q_ < Q_HIGH) return; glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); int w = w_ / 2, h = h_ / 2; bindTex(U_DEPTH, GL_TEXTURE_2D, depthCopy_);
  ssao_.use(); ssao_.set("uPx", 1.f / w, 1.f / h, 0, 0); ssao_.set("uProj", 1 / pr.m[0], 1 / pr.m[5], pr.m[10], pr.m[14]); quad(aoFbo_[0], w, h);
  blur_.use(); bindTex(U_COLOR, GL_TEXTURE_2D, ao_[0]); blur_.set("uDir", 1.f / w, 0, 0, 0); quad(aoFbo_[1], w, h); bindTex(U_COLOR, GL_TEXTURE_2D, ao_[1]); blur_.set("uDir", 0, 1.f / h, 0, 0); quad(aoFbo_[0], w, h);
  aoMul_.use(); bindTex(U_AUX0, GL_TEXTURE_2D, ao_[0]); glEnable(GL_BLEND); glBlendFunc(GL_DST_COLOR, GL_ZERO); quad(fbo_, w_, h_); glDisable(GL_BLEND);
}
void Post::copyColor() {
  if (!copy_) return; glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); copyP_.use(); bindTex(U_COLOR, GL_TEXTURE_2D, color_); quad(copyFbo_, w_ / 2, h_ / 2); glBindFramebuffer(GL_FRAMEBUFFER, fbo_); glViewport(0, 0, w_, h_);
}
void Post::copyHaze() {
  if (!haze_) return; glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); glDisable(GL_BLEND); copyP_.use(); bindTex(U_COLOR, GL_TEXTURE_2D, color_); quad(hazeFbo_, w_ / 4, h_ / 4);
}
void Post::finish(const Params& p, int ow, int oh) {
  glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); glDisable(GL_BLEND); glDepthMask(GL_FALSE); const Look& l = *p.look;
  down_.use(); GLuint src = color_; int sw = w_, sh = h_;
  for (int i = 0; i < levels_; i++) { bindTex(U_COLOR, GL_TEXTURE_2D, src); down_.set("uPx", 1.f / sw, 1.f / sh, 0, 0); down_.set("uFirst", i ? 0.f : 1.f); quad(bloomFbo_[i], bw_[i], bh_[i]); src = bloom_[i]; sw = bw_[i]; sh = bh_[i]; }
  up_.use(); glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE); for (int i = levels_ - 1; i > 0; i--) { bindTex(U_COLOR, GL_TEXTURE_2D, bloom_[i]); up_.set("uPx", 1.f / bw_[i], 1.f / bh_[i], 0, 0); quad(bloomFbo_[i - 1], bw_[i - 1], bh_[i - 1]); } glDisable(GL_BLEND);
  float shaft = 0;
  if (q_ >= Q_HIGH && p.sunVisible > .01f) { shaft = p.sunVisible * l.shafts; shaftP_.use(); bindTex(U_DEPTH, GL_TEXTURE_2D, depthCopy_); shaftP_.set("uSunUv", p.sunScreen.x, p.sunScreen.y, float(w_) / float(h_), 0); shaftP_.set("uPx", 4.f / w_, 4.f / h_, 0, 0); shaftP_.set("uPass", 0.f); quad(shaftFbo_[0], w_ / 4, h_ / 4); bindTex(U_COLOR, GL_TEXTURE_2D, shaft_[0]); shaftP_.set("uPass", 1.f); quad(shaftFbo_[1], w_ / 4, h_ / 4); }
  comp_.use(); bindTex(U_COLOR, GL_TEXTURE_2D, color_); bindTex(U_AUX0, GL_TEXTURE_2D, bloom_[0]); bindTex(U_AUX2, GL_TEXTURE_2D, bloom_[levels_ - 1]); if (q_ >= Q_HIGH) bindTex(U_AUX1, GL_TEXTURE_2D, shaft_[1]);
  comp_.set("uLift", l.lift, l.bloom * (1 + p.flash * .7f)); comp_.set("uGain", l.gain, l.exposure * (1 - .12f * p.dread)); comp_.set("uFx", p.flash, p.hurt, p.grey, p.dread); comp_.set("uFx2", l.sat, l.contrast, p.time, 0); comp_.set("uShaft", l.fogSun, shaft * .42f); quad(ldrFbo_, w_, h_);
  fxaa_.use(); bindTex(U_COLOR, GL_TEXTURE_2D, ldr_); fxaa_.set("uPx", 1.f / w_, 1.f / h_, aa_ ? .75f : .30f, 0); quad(aaFbo_, aa_ ? w_ : ow, aa_ ? h_ : oh);
  if (aa_) { scaleP_.use(); bindTex(U_COLOR, GL_TEXTURE_2D, aa_); scaleP_.set("uPx", float(w_), float(h_), 0, 0); quad(0, ow, oh); } glDepthMask(GL_TRUE);
}
}  // namespace sg
