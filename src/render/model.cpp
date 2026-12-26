#include "render/model.h"
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string_view>

namespace sg {
using namespace gfx;
namespace {
// ---------- Minimal JSON DOM: enough for glTF, tolerant of anything ----------
struct Json {
  enum Kind : u8 { Null, Num, Str, Arr, Obj, Bool } kind = Null; double num = 0; std::string_view str; std::vector<Json> items; std::vector<std::string_view> keys;
  const Json& operator[](const char* k) const { static const Json none; for (size_t i = 0; i < keys.size(); i++) if (keys[i] == k) return items[i]; return none; }
  const Json& at(int i) const { static const Json none; return i >= 0 && size_t(i) < items.size() ? items[size_t(i)] : none; }
  int i(int d = -1) const { return kind == Num ? int(num) : d; } float f(float d = 0) const { return kind == Num ? float(num) : d; } int size() const { return int(items.size()); } explicit operator bool() const { return kind != Null; }
};
struct Parser {
  const char *p, *end; int depth = 0;
  void ws() { while (p < end && (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t' || *p == ',' || *p == ':')) p++; }
  std::string_view string() { const char* s = ++p; while (p < end && *p != '"') p += *p == '\\' ? 2 : 1; const char* e = std::min(p, end); if (p < end) p++; return {s, size_t(e - s)}; }
  Json value() {
    Json j; ws(); if (p >= end || depth > 60) { p = end; return j; }
    if (*p == '{' || *p == '[') { bool obj = *p == '{'; char close = obj ? '}' : ']'; j.kind = obj ? Json::Obj : Json::Arr; p++; depth++; for (ws(); p < end && *p != close; ws()) { if (obj) { if (*p != '"') { p = end; break; } j.keys.push_back(string()); } const char* was = p; j.items.push_back(value()); if (p == was) { p = end; break; } } if (p < end) p++; depth--; return j; }
    if (*p == '"') { j.kind = Json::Str; j.str = string(); return j; }
    if (*p == 't' || *p == 'f' || *p == 'n') { j.kind = *p == 'n' ? Json::Null : Json::Bool; j.num = *p == 't'; while (p < end && *p >= 'a' && *p <= 'z') p++; return j; }
    char b[40]; int n = 0; while (p < end && n < 39 && (strchr("+-.eE", *p) || (*p >= '0' && *p <= '9'))) b[n++] = *p++; b[n] = 0; if (n) { j.kind = Json::Num; j.num = strtod(b, nullptr); } return j;
  }
};
/// Bounds-checked view of any accessor, read as floats.
struct Accessor {
  const u8* p = nullptr; int count = 0, comps = 0, type = 0, stride = 0; bool norm = false;
  float get(int i, int c) const {
    if (!p || c >= comps || i < 0 || i >= count) return 0; const u8* q = p + size_t(i) * size_t(stride);
    switch (type) { case 5126: { float f; memcpy(&f, q + c * 4, 4); return f == f ? f : 0; } case 5121: return norm ? q[c] / 255.f : q[c]; case 5120: return norm ? std::max(-1.f, i8(q[c]) / 127.f) : i8(q[c]);
      case 5123: { u16 s; memcpy(&s, q + c * 2, 2); return norm ? s / 65535.f : s; } case 5122: { i16 s; memcpy(&s, q + c * 2, 2); return norm ? std::max(-1.f, s / 32767.f) : s; } case 5125: { u32 s; memcpy(&s, q + c * 4, 4); return float(s); } } return 0;
  }
  u32 index(int i) const { if (!p || i >= count) return 0; const u8* q = p + size_t(i) * size_t(stride); if (type == 5125) { u32 s; memcpy(&s, q, 4); return s; } if (type == 5123) { u16 s; memcpy(&s, q, 2); return s; } return *q; }
  Vec3 v3(int i) const { return {get(i, 0), get(i, 1), get(i, 2)}; }
};
Accessor accessor(const Json& g, int id, const u8* bin, size_t binLen) {
  Accessor a; const Json& j = g["accessors"].at(id); if (!j) return a; const Json& bv = g["bufferViews"].at(j["bufferView"].i()); if (!bv) return a;
  std::string_view t = j["type"].str; a.comps = t == "SCALAR" ? 1 : t == "VEC2" ? 2 : t == "VEC3" ? 3 : t == "VEC4" ? 4 : t == "MAT4" ? 16 : 0; a.type = j["componentType"].i(0); a.norm = j["normalized"].num > 0; int cs = a.type == 5126 || a.type == 5125 ? 4 : a.type == 5123 || a.type == 5122 ? 2 : 1;
  a.stride = bv["byteStride"].i(a.comps * cs); a.count = j["count"].i(0); double off = bv["byteOffset"].i(0) + double(j["byteOffset"].i(0)); if (!a.comps || a.count <= 0 || off < 0 || off + double(a.count - 1) * a.stride + a.comps * cs > double(binLen)) return Accessor{}; a.p = bin + size_t(off); return a;
}
Aff affInverse(const Aff& a) {
  Vec3 c0 = cross(a.y, a.z), c1 = cross(a.z, a.x), c2 = cross(a.x, a.y); float d = dot(a.x, c0); d = std::fabs(d) > 1e-9f ? 1 / d : 0; Aff r; r.x = Vec3{c0.x, c1.x, c2.x} * d; r.y = Vec3{c0.y, c1.y, c2.y} * d; r.z = Vec3{c0.z, c1.z, c2.z} * d; r.t = -xv(r, a.t); return r;
}
const char* kClipNames[AN_COUNT] = {"idle", "run", "jump", "fall", "dash", "basic_a", "basic_b", "basic_c", "cast_1", "cast_2", "cast_3", "ult", "hit", "stun", "death", "victory"};
}  // namespace

bool loadGlb(Model& out, const u8* d, size_t len) {
  auto u = [&](size_t o) { u32 v = 0; if (o + 4 <= len) memcpy(&v, d + o, 4); return v; };
  if (!d || len < 28 || u(0) != 0x46546C67u || u(4) != 2) return false; const char* js = nullptr; size_t jl = 0; const u8* bin = nullptr; size_t bl = 0;
  for (size_t o = 12; o + 8 <= len;) { size_t n = u(o); u32 t = u(o + 4); if (o + 8 + n > len) break; if (t == 0x4E4F534Au) { js = reinterpret_cast<const char*>(d + o + 8); jl = n; } else if (t == 0x004E4942u) { bin = d + o + 8; bl = n; } o += 8 + ((n + 3) & ~size_t(3)); }
  if (!js || !bin) return false; Parser ps{js, js + jl}; const Json g = ps.value(); const Json &nodes = g["nodes"], &meshes = g["meshes"]; int N = std::min(nodes.size(), 512); if (!N || !meshes.size()) return false;
  auto mp = std::make_unique<Model>(); Model& m = *mp; std::vector<int> up(size_t(N), -1), order, slot(size_t(N), -1); for (int i = 0; i < N; i++) for (const Json& c : nodes.at(i)["children"].items) if (c.i() >= 0 && c.i() < N && c.i() != i) up[size_t(c.i())] = i;
  // Parents first. Nodes beyond the limit are dropped with their children.
  for (int i = 0; i < N; i++) if (up[size_t(i)] < 0) order.push_back(i);
  for (size_t k = 0; k < order.size() && order.size() < size_t(N) + 1; k++) for (const Json& c : nodes.at(order[k])["children"].items) if (c.i() >= 0 && c.i() < N && up[size_t(c.i())] == order[k]) order.push_back(c.i());
  Aff global[MAX_NODES];
  for (int i : order) {
    if (m.nodes >= MAX_NODES) break; const Json& n = nodes.at(i); int s = m.nodes++; slot[size_t(i)] = s; int p = up[size_t(i)]; m.parent[s] = p >= 0 ? slot[size_t(p)] : -1; Trs& t = m.rest[s]; m.names[s] = std::string(n["name"].str);
    if (const Json& a = n["translation"]) t.t = {a.at(0).f(), a.at(1).f(), a.at(2).f()}; if (const Json& a = n["rotation"]) t.r = normalize(Quat{a.at(0).f(), a.at(1).f(), a.at(2).f(), a.at(3).f(1)}); if (const Json& a = n["scale"]) t.s = {a.at(0).f(1), a.at(1).f(1), a.at(2).f(1)};
    if (const Json& a = n["matrix"]) { Aff q; q.x = {a.at(0).f(), a.at(1).f(), a.at(2).f()}; q.y = {a.at(4).f(), a.at(5).f(), a.at(6).f()}; q.z = {a.at(8).f(), a.at(9).f(), a.at(10).f()}; t.t = {a.at(12).f(), a.at(13).f(), a.at(14).f()}; t.s = {length(q.x), length(q.y), length(q.z)}; q.x = normalize(q.x); q.y = normalize(q.y); q.z = normalize(q.z);
      float w = std::sqrt(std::max(0.f, 1 + q.x.x + q.y.y + q.z.z)) * .5f; if (w > .01f) t.r = normalize(Quat{(q.y.z - q.z.y) / (4 * w), (q.z.x - q.x.z) / (4 * w), (q.x.y - q.y.x) / (4 * w), w}); }
    Aff l = toAff(t); global[s] = m.parent[s] >= 0 ? global[m.parent[s]] * l : l;
  }
  // The first skin supplies the joints; rigid parts ride on extra joints appended after it.
  int skinId = -1; for (int i = 0; i < N && skinId < 0; i++) if (nodes.at(i)["mesh"]) skinId = nodes.at(i)["skin"].i(); const Json& skin = g["skins"].at(skinId); int skinJoints = 0;
  if (skin) { Accessor ib = accessor(g, skin["inverseBindMatrices"].i(), bin, bl); for (const Json& j : skin["joints"].items) { if (m.joints >= MAX_JOINTS) break; int n = j.i(); int s = n >= 0 && n < N ? slot[size_t(n)] : 0; if (s < 0) s = 0; int k = m.joints++; m.jointNode[k] = s; Aff& a = m.invBind[k];
      if (ib.p && ib.comps == 16) { a.x = {ib.get(k, 0), ib.get(k, 1), ib.get(k, 2)}; a.y = {ib.get(k, 4), ib.get(k, 5), ib.get(k, 6)}; a.z = {ib.get(k, 8), ib.get(k, 9), ib.get(k, 10)}; a.t = {ib.get(k, 12), ib.get(k, 13), ib.get(k, 14)}; } else a = affInverse(global[s]); } skinJoints = m.joints; }
  float top = 0, rad = 0;
  for (int i = 0; i < N; i++) {
    int s = slot[size_t(i)]; const Json& mesh = meshes.at(nodes.at(i)["mesh"].i()); if (s < 0 || !mesh) continue; bool skinned = nodes.at(i)["skin"].i() >= 0 && skinJoints > 0; int rigid = 0;
    if (!skinned) { rigid = -1; for (int k = skinJoints; k < m.joints; k++) if (m.jointNode[k] == s) rigid = k; if (rigid < 0) { if (m.joints < MAX_JOINTS) { rigid = m.joints++; m.jointNode[rigid] = s; m.invBind[rigid] = Aff{}; } else rigid = 0; } }
    for (const Json& pr : mesh["primitives"].items) {
      if (pr["mode"].i(4) != 4) continue; const Json& at = pr["attributes"]; auto A = [&](const char* k) { return accessor(g, at[k].i(), bin, bl); }; Accessor P = A("POSITION"), Nn = A("NORMAL"), C = A("COLOR_0"), T0 = A("TEXCOORD_0"), T1 = A("TEXCOORD_1"), J = A("JOINTS_0"), W = A("WEIGHTS_0"); if (!P.p || P.comps != 3) continue;
      const Json& mat = g["materials"].at(pr["material"].i())["pbrMetallicRoughness"]; Vec3 base{1, 1, 1}; if (const Json& f = mat["baseColorFactor"]) base = {f.at(0).f(1), f.at(1).f(1), f.at(2).f(1)}; float mr = mat["roughnessFactor"].f(.75f), mm = mat["metallicFactor"].f(0); u32 first = u32(m.v.size());
      for (int k = 0; k < P.count; k++) {
        SkinVertex v{}; v.pos = P.v3(k); Vec3 n = Nn.p ? normalize(Nn.v3(k)) : normalize(v.pos); v.n[0] = snorm(n.x); v.n[1] = snorm(n.y); v.n[2] = snorm(n.z); Vec3 c = C.p ? C.v3(k) : base; float ao = C.p && C.comps == 4 ? C.get(k, 3) : 1;
        v.col[0] = unorm(std::sqrt(std::max(0.f, c.x))); v.col[1] = unorm(std::sqrt(std::max(0.f, c.y))); v.col[2] = unorm(std::sqrt(std::max(0.f, c.z))); v.col[3] = unorm(ao); v.mat[0] = unorm(T0.p ? T0.get(k, 0) : mr); v.mat[1] = unorm(T0.p ? T0.get(k, 1) : mm); v.mat[2] = unorm(T1.p ? T1.get(k, 0) : 0); v.mat[3] = unorm(T1.p ? T1.get(k, 1) : 0);
        if (skinned && J.p && W.p) { float w[4], sum = 0; for (int q = 0; q < 4; q++) { w[q] = std::max(0.f, W.get(k, q)); int jn = int(J.get(k, q)); if (jn >= skinJoints) { jn = 0; w[q] = 0; } v.joint[q] = u8(jn); sum += w[q]; } int left = 255; for (int q = 3; q > 0; q--) { int x = sum > 0 ? int(w[q] / sum * 255 + .5f) : 0; x = std::min(x, left); v.weight[q] = u8(x); left -= x; } v.weight[0] = u8(left); }
        else { v.joint[0] = u8(rigid); v.weight[0] = 255; }
        Vec3 wp = skinned ? v.pos : xf(global[s], v.pos); top = std::max(top, wp.y); rad = std::max(rad, length(wp)); m.v.push_back(v);
      }
      Accessor I = accessor(g, pr["indices"].i(), bin, bl); int n = I.p ? I.count : P.count; for (int k = 0; k + 2 < n; k += 3) { u32 t[3]; bool ok = true; for (int q = 0; q < 3; q++) { t[q] = I.p ? I.index(k + q) : u32(k + q); ok &= t[q] < u32(P.count); } if (ok) for (u32 q : t) m.idx.push_back(first + q); }
      if (!Nn.p) { std::vector<Vec3> acc(m.v.size() - first); for (size_t k = m.idx.size() - size_t(n / 3 * 3); k + 2 < m.idx.size(); k += 3) { Vec3 a = m.v[m.idx[k]].pos, f = cross(m.v[m.idx[k + 1]].pos - a, m.v[m.idx[k + 2]].pos - a); for (int q = 0; q < 3; q++) acc[m.idx[k + size_t(q)] - first] += f; } for (size_t k = 0; k < acc.size(); k++) { Vec3 f = normalize(acc[k]); m.v[first + k].n[0] = snorm(f.x); m.v[first + k].n[1] = snorm(f.y); m.v[first + k].n[2] = snorm(f.z); } }
    }
  }
  if (m.idx.empty() || !m.joints) return false; m.height = std::max(.2f, top); m.radius = std::max(.5f, rad);
  for (const Json& an : g["animations"].items) {
    int id = -1; std::string_view nm = an["name"].str; for (int k = 0; k < AN_COUNT; k++) if (nm == kClipNames[k] || (nm.size() > strlen(kClipNames[k]) && nm.substr(nm.size() - strlen(kClipNames[k])) == kClipNames[k] && strchr("|_./", nm[nm.size() - strlen(kClipNames[k]) - 1]))) id = k; if (id < 0 || m.clips[id].frames) continue;
    Clip& c = m.clips[id]; for (const Json& s : an["samplers"].items) { Accessor t = accessor(g, s["input"].i(), bin, bl); if (t.p) c.length = std::max(c.length, t.get(t.count - 1, 0)); } c.length = clamp(c.length, .05f, 20.f); c.frames = int(c.length * 30 + .5f) + 1; c.pose.resize(size_t(c.frames * m.nodes));
    for (int f = 0; f < c.frames; f++) std::copy(m.rest, m.rest + m.nodes, c.pose.begin() + f * m.nodes);
    for (const Json& ch : an["channels"].items) {
      int n = ch["target"]["node"].i(); int s = n >= 0 && n < N ? slot[size_t(n)] : -1; if (s < 0) continue; const Json& sm = an["samplers"].at(ch["sampler"].i()); Accessor t = accessor(g, sm["input"].i(), bin, bl), v = accessor(g, sm["output"].i(), bin, bl); if (!t.p || !v.p) continue;
      std::string_view path = ch["target"]["path"].str, ip = sm["interpolation"].str; int mul = ip == "CUBICSPLINE" ? 3 : 1, add = mul == 3 ? 1 : 0, k = 0;
      for (int f = 0; f < c.frames; f++) { float x = c.length * f / float(std::max(1, c.frames - 1)); while (k + 1 < t.count && t.get(k + 1, 0) <= x) k++; int k1 = std::min(k + 1, t.count - 1); float a = t.get(k, 0), b = t.get(k1, 0), w = b > a ? saturate((x - a) / (b - a)) : 0; if (ip == "STEP") w = 0; int i0 = k * mul + add, i1 = k1 * mul + add; Trs& o = c.pose[size_t(f * m.nodes + s)];
        if (path == "rotation") { Quat q0{v.get(i0, 0), v.get(i0, 1), v.get(i0, 2), v.get(i0, 3)}, q1{v.get(i1, 0), v.get(i1, 1), v.get(i1, 2), v.get(i1, 3)}; o.r = nlerp(q0, q1, w); } else if (path == "translation") o.t = lerp(v.v3(i0), v.v3(i1), w); else if (path == "scale") o.s = lerp(v.v3(i0), v.v3(i1), w); }
    }
  }
  m.findBones(); m.vao = out.vao; m.vbo = out.vbo; m.ibo = out.ibo; out = std::move(m); return true;
}
void Model::findBones() {
  auto low = [](const std::string& s) { std::string r; for (char c : s) r += char(c >= 'A' && c <= 'Z' ? c + 32 : c); return r; }; spine = chest = head = hips = muzzle = -1;
  for (int i = 0; i < nodes; i++) { std::string n = low(names[i]); auto has = [&](const char* k) { return n.find(k) != std::string::npos; }; if (muzzle < 0 && has("muzzle")) muzzle = i; if (hips < 0 && (has("hips") || has("pelvis"))) hips = i; if (spine < 0 && (has("spine") || has("torso") || has("waist"))) spine = i; if (has("chest") || has("spine2") || has("spine_2") || has("spine.002") || has("upperchest")) chest = i; if (head < 0 && has("head") && !has("lamp")) head = i; }
  if (spine < 0) spine = chest; if (chest == spine) chest = -1; for (int i = 0; i < nodes; i++) upper[i] = i == spine || (spine >= 0 && parent[i] >= 0 && upper[parent[i]]);
  // Tail fans: from the shoulder camera an upright fan covers the crosshair, so remember how to lay each tail low behind the hips.
  tailCount = 0; Vec3 at[MAX_NODES]; Quat turn[MAX_NODES]; for (int i = 0; i < nodes; i++) { int p = parent[i]; turn[i] = p < 0 ? rest[i].r : turn[p] * rest[i].r; at[i] = p < 0 ? rest[i].t : at[p] + rotate(turn[p], rest[i].t); }
  auto isTail = [&](int i) { return i >= 0 && names[i].size() > 1 && names[i][0] == 't' && names[i][1] >= '0' && names[i][1] <= '9'; };   // t00 = first joint of the first tail
  for (int i = 0; i < nodes && tailCount < 12; i++) if (isTail(i) && !isTail(parent[i])) {
    int tip = i; for (int k = i + 1; k < nodes; k++) if (parent[k] == tip && isTail(k)) tip = k; if (tip == i) continue; Vec3 d = normalize(at[tip] - at[i]), low_ = normalize(Vec3{std::min(d.x, 0.f) - .55f, d.y * .30f - .42f, d.z * .85f}), ax = cross(d, low_);
    tails[tailCount++] = {i, lengthSq(ax) > 1e-6f ? quatAxisAngle(normalize(ax), std::acos(clamp(dot(d, low_), -1.f, 1.f))) : Quat{}}; }
}
int clipFallback(const Model& m, int a) {
  if (m.procedural) return a; static const i8 F[AN_COUNT][4] = {{-1}, {AN_IDLE, -1}, {AN_FALL, AN_RUN, AN_IDLE, -1}, {AN_JUMP, AN_RUN, AN_IDLE, -1}, {AN_RUN, AN_CAST_1, AN_IDLE, -1}, {AN_BASIC_B, AN_CAST_1, AN_IDLE, -1}, {AN_BASIC_A, AN_CAST_1, AN_IDLE, -1}, {AN_BASIC_A, AN_BASIC_B, AN_IDLE, -1}, {AN_CAST_2, AN_BASIC_A, AN_IDLE, -1}, {AN_CAST_1, AN_BASIC_A, AN_IDLE, -1}, {AN_CAST_1, AN_BASIC_A, AN_IDLE, -1}, {AN_CAST_1, AN_BASIC_A, AN_IDLE, -1}, {AN_STUN, AN_IDLE, -1}, {AN_HIT, AN_IDLE, -1}, {AN_STUN, AN_HIT, AN_IDLE, -1}, {AN_IDLE, -1}};
  a = clamp(a, 0, AN_COUNT - 1); if (m.clips[a].frames) return a; for (int k = 0; k < 4 && F[a][k] >= 0; k++) if (m.clips[F[a][k]].frames) return F[a][k]; return -1;
}
float Model::length(int a) const { if (procedural) return standInLength(a); int c = clipFallback(*this, a); return c < 0 ? 1.f : clips[c].length; }
void Model::sample(int a, float t, bool loop, Trs* out) const {
  if (procedural) { standInPose(*this, a, loop ? std::fmod(std::max(0.f, t), standInLength(a)) : std::min(t, standInLength(a)), out); return; }
  int k = clipFallback(*this, a); if (k < 0) { std::copy(rest, rest + nodes, out); return; }
  const Clip& c = clips[k]; t = std::max(0.f, t); t = loop ? std::fmod(t, c.length) : std::min(t, c.length); float f = t / c.length * float(c.frames - 1); int i = std::min(int(f), c.frames - 1), j = std::min(i + 1, c.frames - 1); f -= float(i); const Trs *p = &c.pose[size_t(i * nodes)], *q = &c.pose[size_t(j * nodes)];
  for (int n = 0; n < nodes; n++) { out[n].t = lerp(p[n].t, q[n].t, f); out[n].r = nlerp(p[n].r, q[n].r, f); out[n].s = lerp(p[n].s, q[n].s, f); }
}
void Model::upload() {
  if (idx.empty()) return; if (!vao) { glGenVertexArrays(1, &vao); glGenBuffers(1, &vbo); glGenBuffers(1, &ibo); } glBindVertexArray(vao); glBindBuffer(GL_ARRAY_BUFFER, vbo); glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(v.size() * sizeof(SkinVertex)), v.data(), GL_STATIC_DRAW); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo); glBufferData(GL_ELEMENT_ARRAY_BUFFER, GLsizeiptr(idx.size() * 4), idx.data(), GL_STATIC_DRAW);
  const GLsizei S = sizeof(SkinVertex); glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, S, nullptr); auto a = [&](GLuint i, GLenum t, GLboolean n, size_t o) { glEnableVertexAttribArray(i); glVertexAttribPointer(i, 4, t, n, S, (void*)o); };
  a(1, GL_BYTE, GL_TRUE, offsetof(SkinVertex, n)); a(2, GL_UNSIGNED_BYTE, GL_TRUE, offsetof(SkinVertex, col)); a(3, GL_UNSIGNED_BYTE, GL_TRUE, offsetof(SkinVertex, mat)); glEnableVertexAttribArray(4); glVertexAttribIPointer(4, 4, GL_UNSIGNED_BYTE, S, (void*)offsetof(SkinVertex, joint)); a(5, GL_UNSIGNED_BYTE, GL_TRUE, offsetof(SkinVertex, weight)); glBindVertexArray(0);
}
void Model::release(bool lost) { if (!lost) { deleteVao(vao); deleteBuf(vbo); deleteBuf(ibo); } vao = vbo = ibo = 0; }
}  // namespace sg
