// Procedural meshes for projectiles and spell bodies. Model space: +X forward, unit-ish sizes, colour alpha = emissive mask.
#include "render/vfx_internal.h"

namespace sg {
namespace {
struct Col { Vec3 c; float e = 0; };
struct Build {
  std::vector<MeshVert>& v; std::vector<u16>& ix; int base = 0;
  int vert(Vec3 p, Col c) { MeshVert m; m.p = p; m.n = {0, 0, 0}; packCol(m.c, c.c, c.e); v.push_back(m); return int(v.size()) - 1; }
  void tri(int a, int b, int c) { if (a == b || b == c || a == c) return; ix.push_back(u16(a)); ix.push_back(u16(b)); ix.push_back(u16(c)); Vec3 n = cross(v[size_t(b)].p - v[size_t(a)].p, v[size_t(c)].p - v[size_t(a)].p); for (int i : {a, b, c}) v[size_t(i)].n += n; }
  void quad(int a, int b, int c, int d) { tri(a, b, c); tri(a, c, d); }
  void flatQuad(Vec3 a, Vec3 b, Vec3 c, Vec3 d, Col k) { quad(vert(a, k), vert(b, k), vert(c, k), vert(d, k)); }
  void flatTri(Vec3 a, Vec3 b, Vec3 c, Col k) { tri(vert(a, k), vert(b, k), vert(c, k)); }
  /// Surface of revolution about +X. Repeat a point for a hard edge.
  struct Pt { float x, r; Col c; };
  void lathe(std::initializer_list<Pt> pts, int seg, Vec3 off = {}, Quat q = {}) {
    const Pt* prev = nullptr; int pr = 0; for (const Pt& p : pts) { int row = int(v.size()); for (int i = 0; i <= seg; i++) { float a = TAU * float(i) / float(seg); vert(off + rotate(q, {p.x, p.r * std::cos(a), p.r * std::sin(a)}), p.c); }
      if (prev && !(prev->x == p.x && prev->r == p.r)) for (int i = 0; i < seg; i++) quad(pr + i, pr + i + 1, row + i + 1, row + i); prev = &p; pr = row; }
  }
  void box(Vec3 c, Vec3 h, Col k, Quat q = {}) {
    for (int ax = 0; ax < 3; ax++) for (float s : {-1.f, 1.f}) { Vec3 n = ax == 0 ? Vec3{s, 0, 0} : ax == 1 ? Vec3{0, s, 0} : Vec3{0, 0, s}, u = ax == 0 ? Vec3{0, 1, 0} : ax == 1 ? Vec3{0, 0, 1} : Vec3{1, 0, 0}, w = cross(n, u); auto P = [&](float a, float b) { return c + rotate(q, (n + u * a + w * b) * h); }; flatQuad(P(-1, -1), P(1, -1), P(1, 1), P(-1, 1), k); }
  }
  template <class F> void sphere(int seg, int rings, Col c, F f, Vec3 off = {}) {
    int st = int(v.size()); for (int j = 0; j <= rings; j++) for (int i = 0; i <= seg; i++) { float a = TAU * float(i) / float(seg), b = PI * float(j) / float(rings); Vec3 n{std::sin(b) * std::cos(a), std::cos(b), std::sin(b) * std::sin(a)}; vert(off + f(n), c); }
    for (int j = 0; j < rings; j++) for (int i = 0; i < seg; i++) { int a = st + j * (seg + 1) + i; quad(a, a + 1, a + seg + 2, a + seg + 1); }
  }
  template <class F> void tube(F path, int n, int seg, float r0, float r1, Col a, Col b) {  // path(t) -> centre
    int st = int(v.size()); for (int i = 0; i <= n; i++) { float t = float(i) / float(n); Vec3 p = path(t), d = normalize(path(std::min(1.f, t + .02f)) - path(std::max(0.f, t - .02f)), {1, 0, 0}), u = normalize(cross(d, std::fabs(d.y) > .9f ? Vec3{1, 0, 0} : Vec3{0, 1, 0})), w = cross(d, u); float r = lerp(r0, r1, t);
      for (int k = 0; k <= seg; k++) { float g = TAU * float(k) / float(seg); vert(p + (u * std::cos(g) + w * std::sin(g)) * r, {lerp(a.c, b.c, t), lerp(a.e, b.e, t)}); } }
    for (int i = 0; i < n; i++) for (int k = 0; k < seg; k++) { int a0 = st + i * (seg + 1) + k; quad(a0, a0 + 1, a0 + seg + 2, a0 + seg + 1); }
  }
  /// Crescent blade lying in XZ, bulging toward +X, with a bevelled cutting edge.
  void crescent(float R, float half, float width, float thick, Col body, Col edge) {
    int N = 18; auto ring = [&](float t, float k, float y) { float a = lerp(-half, half, t), w = width * std::pow(std::sin(PI * clamp(t, .02f, .98f)), .7f); float r = R - w * k; return Vec3{r * std::cos(a) - R * .55f, y, r * std::sin(a)}; };
    for (float s : {1.f, -1.f}) { int st = int(v.size()); for (int i = 0; i <= N; i++) { float t = float(i) / float(N); vert(ring(t, 0, 0), edge); vert(ring(t, .35f, s * thick), {lerp(body.c, edge.c, .4f), edge.e * .15f}); vert(ring(t, 1, s * thick * .5f), body); } for (int i = 0; i < N; i++) for (int k = 0; k < 2; k++) { int a = st + i * 3 + k; quad(a, a + 1, a + 4, a + 3); } }
  }
};
float vnoise(Vec3 p) { return std::sin(p.x * 3.1f + 1.7f) * std::cos(p.y * 2.7f + .4f) + .6f * std::sin(p.z * 4.3f + p.x * 2.1f) + .4f * std::sin(p.y * 7.7f + p.z * 5.3f); }
}  // namespace

void VfxImpl::buildMeshes(std::vector<MeshVert>& v, std::vector<u16>& ix) {
  Build b{v, ix}; const Vec3 W{1, 1, 1}, iron{.09f, .09f, .1f}, brass{.55f, .33f, .08f}, soot{.03f, .03f, .035f}; auto id = [](Vec3 n) { return n; };
  for (int m = 0; m < M_COUNT; m++) {
    int fi = int(ix.size()), v0 = int(v.size()); bool faceted = false;
    switch (m) {
      case M_SPHERE: b.sphere(28, 18, {W}, id); break;
      case M_ROCK: b.sphere(9, 6, {W, .0f}, [](Vec3 n) { return n * (1 + .16f * vnoise(n * 1.7f)); }); faceted = true; break;
      case M_SPIKE: { // leaning rock fang, base at the origin, tip up; glowing at the root
        Vec3 tip{.12f, 1, .05f}; int N = 6; for (int i = 0; i < N; i++) { float a = TAU * i / N, c = TAU * (i + 1) / N; auto P = [&](float g, float r, float y) { float k = r * (1 + .22f * std::sin(g * 2 + 1)); return Vec3{std::cos(g) * k + tip.x * y * .6f, y, std::sin(g) * k}; };
          b.flatQuad(P(a, .30f, -.25f), P(c, .30f, -.25f), P(c, .24f, .32f), P(a, .24f, .32f), {W * .8f, .55f}); b.flatQuad(P(a, .24f, .32f), P(c, .24f, .32f), P(c, .13f, .72f), P(a, .13f, .72f), {W, .06f}); b.flatTri(P(a, .13f, .72f), P(c, .13f, .72f), tip, {W * 1.1f}); } } break;
      case M_ROCKET: { Vec3 y{.95f, .55f, .03f}, red{.75f, .06f, .03f};
        b.lathe({{.62f, 0, {red}}, {.5f, .10f, {red}}, {.3f, .17f, {red}}, {.3f, .17f, {W * .8f}}, {.22f, .185f, {W * .8f}}, {.22f, .185f, {y}}, {-.1f, .185f, {y}}, {-.1f, .19f, {soot}}, {-.2f, .19f, {soot}}, {-.2f, .185f, {y}}, {-.42f, .17f, {y}}, {-.42f, .17f, {iron}}, {-.55f, .12f, {iron}}, {-.55f, .12f, {W, 1}}, {-.5f, 0, {W, 1}}}, 12);
        for (int i = 0; i < 4; i++) { Quat q = quatAxisAngle({1, 0, 0}, PI * .5f * i + .4f); auto P = [&](float x, float r, float t) { return rotate(q, {x, r, t}); }; for (float s : {-.012f, .012f}) b.flatQuad(P(-.18f, .16f, s), P(-.42f, .36f, s), P(-.6f, .36f, s), P(-.5f, .14f, s), {red}); } } break;
      case M_BOMB: b.sphere(16, 11, {soot * 1.6f}, [](Vec3 n) { return n * .8f; }); b.lathe({{-.16f, .815f, {{.95f, .6f, .04f}}}, {-.15f, .84f, {{.95f, .6f, .04f}}}, {.15f, .84f, {{.95f, .6f, .04f}}}, {.16f, .815f, {{.95f, .6f, .04f}}}}, 20, {}, quatAxisAngle({0, 0, 1}, PI * .5f)); b.lathe({{.72f, .26f, {iron}}, {.95f, .24f, {iron}}, {.95f, .18f, {W, 1}}, {.98f, 0, {W, 1}}}, 10, {}, quatAxisAngle({0, 0, 1}, PI * .5f)); break;
      case M_NUKE: { Vec3 y{.92f, .56f, .03f}, mint{.25f, .7f, .45f}; b.lathe({{1.35f, 0, {{.8f, .07f, .03f}}}, {1.28f, .16f, {{.8f, .07f, .03f}}}, {1.05f, .42f, {{.8f, .07f, .03f}}}, {1.05f, .42f, {y}}, {.6f, .66f, {y}}, {.2f, .72f, {y}}, {.2f, .74f, {soot}}, {-.05f, .74f, {soot}}, {-.05f, .72f, {y}}, {-.3f, .68f, {y}}, {-.3f, .69f, {mint}}, {-.42f, .66f, {mint}}, {-.42f, .64f, {y}}, {-.95f, .36f, {y}}, {-1.15f, .3f, {iron}}, {-1.4f, .42f, {iron}}, {-1.4f, .34f, {W, 1}}, {-1.2f, 0, {W, 1}}}, 20);
        for (int i = 0; i < 4; i++) { Quat q = quatAxisAngle({1, 0, 0}, PI * .5f * i + PI * .25f); b.box(rotate(q, {-1.12f, .58f, 0}), {.3f, .3f, .035f}, {soot * 2.f}, q); b.box(rotate(q, {-1.4f, .86f, 0}), {.12f, .05f, .06f}, {W, .8f}, q); } for (float s : {-1.f, 1.f}) b.sphere(10, 6, {mint, .5f}, [](Vec3 n) { return n * .13f; }, {.72f, .28f, s * .55f}); } break;
      case M_GLAIVE: b.crescent(.62f, 1.75f, .34f, .035f, {soot * 1.6f}, {W, .9f}); b.lathe({{-.36f, .045f, {{.5f, .45f, .36f}}}, {-.02f, .055f, {{.5f, .45f, .36f}}}}, 7, {-.08f, 0, 0}); break;
      case M_ANCHOR: { Vec3 rust{.16f, .13f, .1f}, gold{.4f, .28f, .07f}; b.lathe({{-.95f, .075f, {rust}}, {.55f, .10f, {rust}}, {.72f, .14f, {rust}}, {.86f, .02f, {rust}}}, 9);
        b.tube([](float t) { float a = lerp(-1.25f, 1.25f, t); return Vec3{.72f * std::cos(a) - .02f, 0, .72f * std::sin(a)}; }, 14, 7, .10f, .10f, {rust}, {rust});
        for (float s : {-1.f, 1.f}) { Vec3 e{.72f * std::cos(1.25f), 0, s * .72f * std::sin(1.25f)}; for (float h : {-1.f, 1.f}) { b.flatTri(e + Vec3{-.38f, 0, s * .06f}, e + Vec3{.1f, h * .05f, s * .2f}, e + Vec3{.12f, h * .2f, -s * .1f}, {rust * 1.4f, .15f}); b.flatTri(e + Vec3{-.38f, 0, s * .06f}, e + Vec3{.12f, h * .2f, -s * .1f}, e + Vec3{.05f, h * .02f, -s * .2f}, {rust * 1.4f, .15f}); } }
        b.tube([](float t) { return Vec3{-.68f, lerp(-.48f, .48f, t), 0}; }, 2, 7, .055f, .055f, {gold}, {gold}); b.tube([](float t) { return Vec3{-1.1f + .16f * std::cos(t * TAU), .16f * std::sin(t * TAU), 0}; }, 14, 6, .035f, .035f, {gold}, {gold}); } break;
      case M_SHELL: b.lathe({{.5f, 0, {W, .9f}}, {.42f, .17f, {W, .8f}}, {.22f, .3f, {W, .45f}}, {.22f, .31f, {iron}}, {-.02f, .34f, {iron}}, {-.02f, .32f, {W, 1}}, {-.1f, .32f, {W, 1}}, {-.1f, .34f, {brass}}, {-.34f, .28f, {brass}}, {-.45f, .12f, {iron}}, {-.45f, 0, {W, 1}}}, 14); break;
      case M_SHIP: { Vec3 hull{.10f, .17f, .16f}, plank{.16f, .24f, .21f}, sail{.42f, .62f, .55f}, gold{.55f, .42f, .12f}; constexpr int N = 16, K = 8; int st = int(v.size());
        for (int i = 0; i <= N; i++) { float t = float(i) / N, x = lerp(-6.f, 7.2f, t), w = 2.1f * std::pow(std::sin(PI * clamp(t * .72f + .24f, 0.f, 1.f)), .75f) * (t > .97f ? .12f : 1), deck = 2.3f + 2.2f * std::pow(1 - t, 3.f) + 1.4f * std::pow(t, 5.f), keel = -.4f + 1.9f * std::pow(t, 6.f); for (int k = 0; k <= K; k++) { float a = lerp(-1.f, 1.f, float(k) / K), s = std::fabs(a); b.vert({x, lerp(keel, deck, std::pow(s, 1.7f)), a * w * (1.08f - .18f * s * s)}, {s > .8f ? gold * .8f : (k & 1 ? hull : plank), s > .97f ? .25f : 0}); } }
        for (int i = 0; i < N; i++) for (int k = 0; k < K; k++) { int a = st + i * (K + 1) + k; b.quad(a, a + 1, a + K + 2, a + K + 1); }
        for (float s : {-1.f, 1.f}) for (int i = 0; i < 5; i++) b.box({-3.4f + i * 1.7f, 1.35f, s * 1.93f}, {.26f, .24f, .22f}, {W, .85f});  // glowing gun ports
        auto mast = [&](float x, float h, float w) { b.tube([=](float t) { return Vec3{x - t * .4f, 2 + t * h, 0}; }, 3, 6, .17f, .07f, {hull * 1.3f}, {hull * 1.3f}); for (int s = 0; s < 3; s++) { float y0 = 2.6f + h * (.10f + s * .29f), sh = h * .25f, sw = w * (1 - s * .24f); int q = int(v.size()); constexpr int A = 6, B = 5; for (int j = 0; j <= B; j++) for (int i = 0; i <= A; i++) { float u = float(i) / A * 2 - 1, t = float(j) / B; float tear = (j == 0) ? .28f * std::sin(i * 5.3f + s * 2 + x) : 0; b.vert({x - .3f + (1 - u * u * .7f) * std::sin(PI * clamp(t, .05f, .95f)) * 1.15f, y0 + sh * t + tear, u * sw * (1.06f - .12f * t)}, {sail, .05f + .1f * (1 - t)}); } for (int j = 0; j < B; j++) for (int i = 0; i < A; i++) { int a = q + j * (A + 1) + i; b.quad(a, a + 1, a + A + 2, a + A + 1); } b.tube([=](float t) { return Vec3{x - .2f, y0 + sh, lerp(-sw * 1.06f, sw * 1.06f, t)}; }, 1, 5, .07f, .07f, {hull * 1.4f}, {hull * 1.4f}); } };
        mast(3.4f, 7.2f, 2.3f); mast(.2f, 9.f, 2.9f); mast(-3.3f, 6.2f, 2.0f); b.tube([](float t) { return Vec3{6.4f + t * 3.6f, 3.4f + t * 1.5f, 0}; }, 2, 6, .16f, .05f, {gold}, {gold}); b.lathe({{6.6f, .1f, {gold}}, {7.3f, .42f, {W, .5f}}, {8.f, .3f, {W, .7f}}, {8.7f, 0, {gold}}}, 8, {0, 2.3f, 0}); b.sphere(8, 6, {W, 1}, [](Vec3 n) { return n * .42f; }, {-6.5f, 5.6f, 0}); } break;
      case M_TORUS: b.tube([](float t) { return Vec3{std::cos(t * TAU), 0, std::sin(t * TAU)}; }, 36, 7, .045f, .045f, {W, .8f}, {W, .8f}); break;
      case M_DART: { int N = 4; for (int i = 0; i < N; i++) { float a = TAU * i / N, c = TAU * (i + 1) / N; auto P = [](float g, float r, float x) { return Vec3{x, std::cos(g) * r, std::sin(g) * r}; }; b.flatTri({.85f, 0, 0}, P(a, .16f, .1f), P(c, .16f, .1f), {W * .9f, .1f}); b.flatTri(P(a, .16f, .1f), {-.7f, 0, 0}, P(c, .16f, .1f), {W * .9f, .75f}); } for (int i = 0; i < 3; i++) { Quat q = quatAxisAngle({1, 0, 0}, TAU / 3 * i); b.flatTri(rotate(q, {.2f, .14f, 0}), rotate(q, {-.75f, .5f, 0}), rotate(q, {-.35f, .10f, 0}), {brass * 1.5f, .3f}); } } break;
      case M_FOX: { // running spirit fox, all flame: head, ears, body, legs streaming back
        b.sphere(12, 8, {W, .05f}, [](Vec3 n) { return Vec3{n.x * .30f, n.y * .22f, n.z * .20f}; }, {.52f, .12f, 0}); b.lathe({{.62f, .15f, {W, .1f}}, {.95f, .055f, {W, .3f}}, {1.02f, 0, {W, .5f}}}, 8, {0, .05f, 0});
        for (float s : {-1.f, 1.f}) { b.tube([=](float t) { return Vec3{.46f - t * .16f, .24f + t * .36f, s * (.12f + t * .05f)}; }, 3, 5, .095f, .004f, {W, .1f}, {W, .6f}); b.sphere(6, 4, {W, 1}, [](Vec3 n) { return n * .045f; }, {.72f, .17f, s * .13f}); b.tube([=](float t) { return Vec3{.25f + t * .45f, -.12f - t * .26f + .1f * t * t, s * .12f}; }, 4, 5, .075f, .02f, {W, 0}, {W, .4f}); b.tube([=](float t) { return Vec3{-.45f - t * .5f, -.1f - t * .2f, s * .13f}; }, 4, 5, .085f, .02f, {W, 0}, {W, .4f}); }
        b.tube([](float t) { return Vec3{.42f - t * 1.0f, .04f + .06f * std::sin(t * 3), 0}; }, 8, 9, .19f, .15f, {W, 0}, {W, .05f}); for (int i = 0; i < 3; i++) b.tube([=](float t) { return Vec3{-.5f - t * (1.1f - .15f * i), .08f + t * (.14f + .22f * i) + .12f * std::sin(t * 5 + i), (i - 1) * .22f * t}; }, 8, 6, .13f, .01f, {W, .0f}, {W, .55f}); } break;
      case M_SEED: b.lathe({{.5f, 0, {W, 1}}, {.3f, .12f, {W, .9f}}, {0, .2f, {W, .6f}}, {-.3f, .13f, {{.35f, .5f, .15f}, .2f}}, {-.5f, 0, {{.3f, .4f, .1f}, .1f}}}, 9); for (int i = 0; i < 3; i++) { Quat q = quatAxisAngle({1, 0, 0}, TAU / 3 * i); b.flatTri(rotate(q, {-.1f, .15f, 0}), rotate(q, {-.75f, .4f, .1f}), rotate(q, {-.45f, .08f, -.05f}), {{.18f, .42f, .08f}, .15f}); } break;
      case M_DISK: { int st = int(v.size()); constexpr int N = 48; for (int k = 0; k < 4; k++) for (int i = 0; i <= N; i++) { float a = TAU * i / N, r = lerp(.34f, 1.f, k / 3.f); b.vert({r * std::cos(a), 0, r * std::sin(a)}, {W}); } for (int k = 0; k < 3; k++) for (int i = 0; i < N; i++) { int a = st + k * (N + 1) + i; b.quad(a, a + 1, a + N + 2, a + N + 1); } } break;
      case M_CYL: { int st = int(v.size()); constexpr int N = 24; for (int k = 0; k < 5; k++) for (int i = 0; i <= N; i++) { float a = TAU * i / N; b.vert({std::cos(a), k / 4.f, std::sin(a)}, {W}); } for (int k = 0; k < 4; k++) for (int i = 0; i < N; i++) { int a = st + k * (N + 1) + i; b.quad(a, a + 1, a + N + 2, a + N + 1); } } break;
      case M_THORN: b.tube([](float t) { return Vec3{.55f * std::sin(t * 1.9f) - .1f, t * 1.0f - .15f, .06f * std::sin(t * 6)}; }, 10, 7, .13f, .012f, {{.20f, .15f, .07f}, .1f}, {{.32f, .42f, .10f}, .35f}); for (int i = 0; i < 6; i++) { float t = .15f + i * .13f; Vec3 p{.55f * std::sin(t * 1.9f) - .1f, t - .15f, 0}; Vec3 d{std::cos(i * 2.4f), .35f, std::sin(i * 2.4f)}; Vec3 s = normalize(cross(d, Vec3{0, 1, 0})) * .045f; b.flatTri(p + s, p - s, p + d * .24f, {{.5f, .45f, .2f}, .2f}); b.flatTri(p + Vec3{0, .05f, 0}, p - Vec3{0, .05f, 0}, p + d * .24f, {{.5f, .45f, .2f}, .2f}); } break;
      case M_CANNON: b.lathe({{-.75f, 0, {iron}}, {-.68f, .12f, {iron}}, {-.6f, .1f, {iron}}, {-.55f, .3f, {iron}}, {-.1f, .27f, {iron}}, {-.1f, .3f, {brass}}, {0, .3f, {brass}}, {0, .25f, {iron}}, {.6f, .2f, {iron}}, {.62f, .27f, {brass}}, {.75f, .27f, {brass}}, {.75f, .16f, {W, 1}}, {.4f, 0, {W, 1}}}, 14); break;
      case M_SNARE: b.sphere(12, 8, {W, 1}, [](Vec3 n) { return n * .3f; }); for (int i = 0; i < 2; i++) b.tube([=](float t) { float a = t * TAU; return i ? Vec3{.62f * std::cos(a), .62f * std::sin(a), 0} : Vec3{0, .8f * std::cos(a), .8f * std::sin(a)}; }, 26, 6, .055f, .055f, {brass * 1.4f, .08f}, {brass * 1.4f, .08f}); for (int i = 0; i < 4; i++) { Quat q = quatAxisAngle({1, 0, 0}, PI * .5f * i); b.lathe({{0, .07f, {brass}}, {.28f, 0, {W, .6f}}}, 5, rotate(q, {0, .8f, 0}), q * quatAxisAngle({0, 0, 1}, PI * .5f)); } break;
      case M_CRESCENT: b.crescent(1.f, 1.2f, .5f, .02f, {W, .1f}, {W, 1}); break;
    }
    if (faceted) { std::vector<MeshVert> nv; std::vector<u16> t(ix.begin() + fi, ix.end()); for (size_t i = 0; i + 2 < t.size(); i += 3) { Vec3 a = v[t[i]].p, c = v[t[i + 1]].p, d = v[t[i + 2]].p, n = normalize(cross(c - a, d - a)); if (dot(n, a) < 0) n = -n; float k = .75f + .25f * float(hash32(u32(i)) & 255) / 255.f; for (Vec3 p : {a, c, d}) { MeshVert q; q.p = p; q.n = n; packCol(q.c, Vec3{1, 1, 1} * k, (hash32(u32(i) + 7) & 3) == 0 ? .5f : 0.f); nv.push_back(q); } }
      v.resize(size_t(v0)); ix.resize(size_t(fi)); for (const MeshVert& q : nv) { ix.push_back(u16(v.size())); v.push_back(q); } }
    for (size_t i = size_t(v0); i < v.size(); i++) v[i].n = normalize(v[i].n);
    if (m == M_SPHERE) for (size_t i = size_t(v0); i < v.size(); i++) v[i].n = normalize(v[i].p);
    mrange[m].first = fi; mrange[m].count = int(ix.size()) - fi;
  }
}
}  // namespace sg
