// In-world UI after tone mapping: health bars, nameplates, damage and heal numbers. Glyphs are rasterised once through a
// 2D canvas, turned into a signed distance field here, and added on demand so any player name works.
#include <emscripten.h>
#include <emscripten/html5.h>
#include <cstdio>
#include <cstring>
#include "render/vfx_internal.h"
#include "render/vfx_shaders.h"

EM_JS(float, vfxRasterGlyph, (int cp, unsigned char* out, int size, int px, int ox, int base), {
  const g = globalThis.__sgGlyph || (globalThis.__sgGlyph = (() => { const c = document.createElement('canvas'); c.width = c.height = size; return c.getContext('2d', { willReadFrequently: true }); })());
  g.clearRect(0, 0, size, size); g.font = '700 ' + px + 'px "Barlow Condensed","Oswald","Roboto Condensed","Avenir Next Condensed","Arial Narrow","Helvetica Neue",Arial,sans-serif'; g.textBaseline = 'alphabetic'; g.fillStyle = '#fff';
  const s = String.fromCodePoint(cp), w = g.measureText(s).width; g.save(); if (w > size - ox * 2) { g.translate(ox, 0); g.scale((size - ox * 2) / w, 1); g.fillText(s, 0, base); } else g.fillText(s, ox, base); g.restore();
  const d = g.getImageData(0, 0, size, size).data; for (let i = 0; i < size * size; i++) HEAPU8[out + i] = d[i * 4 + 3]; return Math.min(w, size - ox * 2) / px; });

namespace sg {
namespace {
constexpr int CELL_PX = 64, FONT_PX = 44, OX = 9, BASE = 47, COLS = 16, SLOTS = 256; constexpr float SPREAD = 8;
struct Quad { float x, y, w, h, u0, v0, u1, v1; u8 c0[4], c1[4]; float type, p0, p1, p2; };
struct Rgba { u8 r, g, b, a; };
const char* kVS = R"(
layout(location=0) in vec4 aR; layout(location=1) in vec4 aT; layout(location=2) in vec4 aA; layout(location=3) in vec4 aB; layout(location=4) in vec4 aP; out vec2 vU,vQ; flat out vec4 vT,vP; out vec4 vA,vB;
void main(){ vec2 c=vec2(float(gl_VertexID&1),float(gl_VertexID>>1)); vec2 px=aR.xy+c*aR.zw; if(aP.x>.5) px.x-=(c.y-.5)*aT.x; vU=mix(aT.xy,aT.zw,c); vQ=c; vT=aT; vP=aP; vA=aA; vB=aB; gl_Position=vec4(px.x/uRes.x*2.-1.,1.-px.y/uRes.y*2.,0.,1.); })";
const char* kFS = R"(
in vec2 vU,vQ; flat in vec4 vT,vP; in vec4 vA,vB; out vec4 o;
void main(){ if(vP.x<.5){ float d=texture(uNoise,vU).r; float w=max(fwidth(d)*.75,.004); float f=smoothstep(.5-w,.5+w,d); float e=.5-vP.y; float ol=smoothstep(e-w*1.6,e+w,d); vec3 c=mix(vA.rgb,vA.rgb*vP.z,vQ.y); float a=mix(ol*vB.a,1.,f); o=vec4(mix(vB.rgb,c,f)*a,a)*vA.a; return; }
  vec2 hs=vT.zw*.5; vec2 p=(vQ-.5)*vT.zw; float r=vT.y; vec2 q=abs(p)-hs+r; float d=length(max(q,0.))+min(max(q.x,q.y),0.)-r; float a=smoothstep(.6,-.6,d); vec4 c=mix(vA,vB,vQ.y); if(vP.x>1.5){ float s=fract((p.x+p.y)/6.); c.rgb*=.7+.5*smoothstep(.4,.6,s); } c.a*=a; o=vec4(c.rgb*c.a,c.a); })";
int decode(const char*& s) { const u8* p = reinterpret_cast<const u8*>(s); int c = *p, n = 0; if (c < 0x80) { s++; return c; } if (c >= 0xF0) { c &= 7; n = 3; } else if (c >= 0xE0) { c &= 15; n = 2; } else { c &= 31; n = 1; } p++; while (n-- && (*p & 0xC0) == 0x80) c = (c << 6) | (*p++ & 63); s = reinterpret_cast<const char*>(p); return c; }
void edt1(const float* f, float* d, int n) { int v[CELL_PX]; float z[CELL_PX + 1]; int k = 0; v[0] = 0; z[0] = -1e9f; z[1] = 1e9f; for (int q = 1; q < n; q++) { float s; do { int p = v[k]; s = ((f[q] + float(q * q)) - (f[p] + float(p * p))) / float(2 * (q - p)); } while (s <= z[k] && --k >= 0); if (k < 0) k = 0; else k++; v[k] = q; z[k] = k ? s : -1e9f; z[k + 1] = 1e9f; } k = 0; for (int q = 0; q < n; q++) { while (z[k + 1] < float(q)) k++; int p = v[k]; d[q] = float((q - p) * (q - p)) + f[p]; } }
void edt(float* g) { constexpr int S = CELL_PX; float a[S], b[S]; for (int x = 0; x < S; x++) { for (int y = 0; y < S; y++) a[y] = g[y * S + x]; edt1(a, b, S); for (int y = 0; y < S; y++) g[y * S + x] = b[y]; } for (int y = 0; y < S; y++) { edt1(g + y * S, b, S); memcpy(g + y * S, b, sizeof b); } }
}  // namespace

struct Overlay {
  Program prog; GLuint vao = 0, vbo = 0, tex = 0; std::vector<Quad> q; int cp[SLOTS]; float adv[SLOTS] = {}; int next = 96; float w = 1, h = 1; float lift[MAX_HEROES] = {}; float cssH = 0, cssFor = 0; int cssAge = 0;
  int glyph(int c) {
    if (c >= 32 && c < 127 && cp[c - 32] == c) return c - 32; for (int i = 96; i < SLOTS; i++) if (cp[i] == c) return i; int s = c >= 32 && c < 127 ? c - 32 : next; if (s == next) next = next + 1 < SLOTS ? next + 1 : 96;
    constexpr int S = CELL_PX; static u8 a[S * S], o[S * S]; static float in[S * S], ou[S * S]; adv[s] = vfxRasterGlyph(c, a, S, FONT_PX, OX, BASE); cp[s] = c;
    for (int i = 0; i < S * S; i++) { float v = float(a[i]) / 255.f; ou[i] = v >= 1 ? 0 : v <= 0 ? 1e8f : std::pow(std::max(0.f, .5f - v), 2.f); in[i] = v >= 1 ? 1e8f : v <= 0 ? 0 : std::pow(std::max(0.f, v - .5f), 2.f); } edt(in); edt(ou);
    for (int i = 0; i < S * S; i++) { float d = std::sqrt(in[i]) - std::sqrt(ou[i]); o[i] = u8(saturate(.5f + d / (2 * SPREAD)) * 255); }
    glBindTexture(GL_TEXTURE_2D, tex); glPixelStorei(GL_UNPACK_ALIGNMENT, 1); glTexSubImage2D(GL_TEXTURE_2D, 0, (s % COLS) * S, (s / COLS) * S, S, S, GL_RED, GL_UNSIGNED_BYTE, o); glPixelStorei(GL_UNPACK_ALIGNMENT, 4); return s;
  }
  float measure(const char* t, float size) { float x = 0; while (*t) x += adv[glyph(decode(t))] * size; return x; }
  /// (x, y) = centre of the text's cap height
  void text(const char* t, float x, float y, float size, Rgba c, float outline, float align = .5f, float shade = .82f, float alpha = 1) {
    x -= measure(t, size) * align; float k = size / FONT_PX, by = y + size * .35f; while (*t && q.size() < q.capacity()) { int g = glyph(decode(t)); if (cp[g] != 32) { Quad r{}; r.x = x - OX * k; r.y = by - BASE * k; r.w = r.h = CELL_PX * k; float u = float(g % COLS) / COLS, v = float(g / COLS) / COLS, e = 1.f / COLS; r.u0 = u; r.v0 = v; r.u1 = u + e; r.v1 = v + e; Rgba cc = c; cc.a = u8(float(c.a) * alpha); memcpy(r.c0, &cc, 4); r.c1[0] = 5; r.c1[1] = 5; r.c1[2] = 9; r.c1[3] = 235; r.p0 = std::min(.42f, outline / std::max(1.f, k * 2 * SPREAD)); r.p1 = shade; q.push_back(r); } x += adv[g] * size; }
  }
  void rect(float x, float y, float rw, float rh, float radius, float skew, Rgba a, Rgba b, float alpha, int type = 1) { if (rw < .5f || q.size() >= q.capacity()) return; Quad r{}; r.x = x; r.y = y; r.w = rw; r.h = rh; r.u0 = skew * rh; r.v0 = std::min(radius, std::min(rw, rh) * .5f); r.u1 = rw; r.v1 = rh; a.a = u8(float(a.a) * alpha); b.a = u8(float(b.a) * alpha); memcpy(r.c0, &a, 4); memcpy(r.c1, &b, 4); r.type = float(type); q.push_back(r); }
};

void VfxImpl::dropOverlay() { delete ov; ov = nullptr; }
void VfxImpl::initOverlay() {
  if (ov) return; ov = new Overlay; Overlay& o = *ov; o.q.reserve(2600); for (int& c : o.cp) c = -1; Program& p = o.prog; p.id = vfxProgram("overlay", kVS, kFS); p.res = glGetUniformLocation(p.id, "uRes"); p.noise = glGetUniformLocation(p.id, "uNoise");
  glGenTextures(1, &o.tex); glBindTexture(GL_TEXTURE_2D, o.tex); glTexStorage2D(GL_TEXTURE_2D, 1, GL_R8, COLS * CELL_PX, COLS * CELL_PX); for (GLenum e : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glTexParameteri(GL_TEXTURE_2D, e, GL_LINEAR); for (GLenum e : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) glTexParameteri(GL_TEXTURE_2D, e, GL_CLAMP_TO_EDGE);
  for (int c = 32; c < 127; c++) o.glyph(c); glBindTexture(GL_TEXTURE_2D, 0); glGenVertexArrays(1, &o.vao); glGenBuffers(1, &o.vbo); glBindVertexArray(o.vao); glBindBuffer(GL_ARRAY_BUFFER, o.vbo); glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(o.q.capacity() * sizeof(Quad)), nullptr, GL_DYNAMIC_DRAW);
  glVertexAttribPointer(0, 4, GL_FLOAT, 0, sizeof(Quad), nullptr); glVertexAttribPointer(1, 4, GL_FLOAT, 0, sizeof(Quad), (void*)16); glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, 1, sizeof(Quad), (void*)32); glVertexAttribPointer(3, 4, GL_UNSIGNED_BYTE, 1, sizeof(Quad), (void*)36); glVertexAttribPointer(4, 4, GL_FLOAT, 0, sizeof(Quad), (void*)40); for (GLuint i = 0; i < 5; i++) { glEnableVertexAttribArray(i); glVertexAttribDivisor(i, 1); } glBindVertexArray(0); glBindBuffer(GL_ARRAY_BUFFER, 0);
}

/// Only numbers about the local player: what I dealt, took or healed. Rapid ticks from one ability add up into one number.
void VfxImpl::addNumber(const GameEvent& e, const MatchState&) {
  if (me < 0 || e.value < .5f) return; bool heal = e.type == EV_HEAL, mine = e.src == heroId(me), taken = e.dst == heroId(me); if (!mine && !taken) return; u8 type = heal ? 2 : taken ? 1 : 0; bool crit = !heal && e.sub == 1;
  for (Num& n : nums) if (T - n.t0 < .34f && n.dst == e.dst && n.type == type && n.kit == e.kit && n.slot == e.slot && !crit && !n.crit) { n.value += e.value; n.t0 = std::max(n.t0, T - .1f); return; }
  const ActorLite* a = actor(e.dst); Num& n = nums[numAt]; numAt = (numAt + 1) % 40; n = {}; n.pos = a ? a->pos + Vec3{0, std::min(a->height, 4.f) * .86f, 0} : e.pos + Vec3{0, .5f, 0}; n.pos += cam.right * rng.range(-.35f, .35f) + cam.up * rng.range(-.1f, .2f); n.value = e.value; n.t0 = T; n.drift = rng.range(-1, 1); n.type = type; n.crit = crit; n.dst = e.dst; n.kit = e.kit; n.slot = e.slot;
}
void VfxImpl::overlayUpdate() {
  // Line of sight for nameplates: one ray per frame, round robin, smoothed.
  losAt = (losAt + 1) % MAX_HEROES; static float want[MAX_HEROES] = {1, 1, 1, 1, 1, 1, 1, 1, 1, 1}; if (world) if (const ActorLite* a = actor(heroId(losAt))) { Vec3 to = a->pos + Vec3{0, a->height * .9f, 0}, d = to - cam.pos; float l = length(d); want[losAt] = l < 2 || !world->raycast(cam.pos, d / l, l - .6f).hit ? 1.f : 0.f; }
  for (int i = 0; i < MAX_HEROES; i++) { losVis[i] += (want[i] - losVis[i]) * damp(10, dt); if (const ActorLite* a = actor(heroId(i))) { if (a->hp > lagHp[i]) lagHp[i] = a->hp; else lagHp[i] += (a->hp - lagHp[i]) * damp(3.2f, dt); } }
}

void VfxImpl::drawOverlay(const RenderContext& c) {
  if (!ov || me < 0 || !c.frame) return; Overlay& o = *ov; o.q.clear(); o.w = float(c.width); o.h = float(c.height); const Mat4& vp = c.frame->cam.viewProj; Vec3 eye = c.frame->cam.pos; if (o.cssAge-- <= 0 || o.cssFor != o.h) { double cw = 0, ch = 0; emscripten_get_element_css_size("#game", &cw, &ch); o.cssH = ch > 1 ? float(ch) : o.h; o.cssFor = o.h; o.cssAge = 90; }
  const float dpr = o.h / o.cssH, S = dpr * clamp(o.cssH / 760.f, .60f, 1.7f); const bool phone = o.cssH < 520;   // canvas pixels per CSS pixel: the canvas may be smaller than the screen
  GLboolean depth = glIsEnabled(GL_DEPTH_TEST), blend = glIsEnabled(GL_BLEND), cull = glIsEnabled(GL_CULL_FACE); glActiveTexture(GL_TEXTURE0);
  auto project = [&](Vec3 p, float& x, float& y) { Vec4 v = mul(vp, {p.x, p.y, p.z, 1}); if (v.w < .3f) return false; x = (v.x / v.w * .5f + .5f) * o.w; y = (.5f - v.y / v.w * .5f) * o.h; return x > -120 * S && x < o.w + 120 * S && y > -60 * S && y < o.h + 60 * S; };
  struct Item { const ActorView* a; float d, x, y; bool on, full = false; float pri = 0, dim = 1; }; static Item it[128]; int n = 0; for (const ActorView& a : c.frame->actors) { if (n >= 128 || a.id == ID_NONE || a.id >= 320 || (a.flags & (AF_DEAD | AF_LOCAL)) || a.model == MDL_RELIC) continue; if ((a.flags & AF_STEALTH) && (a.flags & AF_ENEMY)) continue; if (isHero(a.id) && a.id == heroId(me)) continue; float d = distance(a.pos, eye); if (d > (a.model <= 9 ? 62.f : a.model <= MDL_MINION_SIEGE ? 34.f : a.flags & AF_INVULNERABLE ? 42.f : a.model == MDL_TITAN ? 85.f : 62.f)) continue; it[n++] = {&a, d, 0, 0, false}; }
  std::sort(it, it + n, [](const Item& a, const Item& b) { return a.d > b.d; });
  // The crosshair box is taken before anything else. Heroes are placed by what the player cares about: the one under the
  // crosshair, then the near and the central. The first few get a full plate, the rest a slim bar; clashes slide up, eased.
  struct Box { float x, y, w, h; bool hits(const Box& b) const { return x < b.x + b.w && x + w > b.x && y < b.y + b.h && y + h > b.y; } }; const float cx = o.w * .5f, cy = o.h * .5f, rx = (phone ? 30.f : 40.f) * dpr, ry = (phone ? 24.f : 32.f) * dpr; const Box cross{cx - rx, cy - ry, rx * 2, ry * 2}; Box placed[MAX_HEROES + 1]; int np = 0; placed[np++] = cross;
  static int order[MAX_HEROES]; int heroes = 0; auto small = [](const ActorView& a) { return a.model >= MDL_MINION_MELEE && a.model <= MDL_MINION_SIEGE; };
  for (int i = 0; i < n; i++) { Item& m = it[i]; const ActorView& a = *m.a; bool hero = a.model <= 9; float tx, ty; m.on = project(a.pos + Vec3{0, a.height * a.scale + (hero ? .42f : small(a) ? .28f : .6f), 0}, m.x, m.y); if (!m.on || !hero || a.id >= MAX_HEROES || heroes >= MAX_HEROES) continue;
    float off = project(a.pos + Vec3{0, a.height * .55f, 0}, tx, ty) ? std::sqrt((tx - cx) * (tx - cx) + (ty - cy) * (ty - cy)) / o.h : 1.f; m.pri = off + m.d * .008f - (a.flags & AF_ENEMY ? .10f : 0) - (a.flags & AF_ALLY_HUMAN ? .12f : 0) + (losVis[a.id] < .5f ? .5f : 0.f) - ((a.flags & AF_ENEMY) && off < .075f ? 2.f : 0.f); order[heroes++] = i; }
  std::sort(order, order + heroes, [](int a, int b) { return it[a].pri < it[b].pri; });
  for (int r = 0; r < heroes; r++) { Item& m = it[order[r]]; const ActorView& a = *m.a; float k = S * clamp(17.f / m.d, .66f, 1.1f); m.full = r < (phone ? 3 : 6) && m.d < 48; float hw = (m.full ? 66.f : 34.f) * k, up30 = (m.full ? 30.f : 8.f) * k; Box b{m.x - hw, m.y - up30, hw * 2, up30 + k}; float up = 0;
    for (int t = 0; t < 6; t++) { bool hit = false; for (int j = 0; j < np; j++) { Box c = b; c.y -= up; if (c.hits(placed[j])) { up = b.y + b.h - placed[j].y + 1; hit = true; } } if (!hit) break; }
    if (up > 96 * k + ry * 2) { m.dim = 0; continue; } float& l = o.lift[a.id]; l += (up - l) * damp(16, dt); m.dim = 1 - .75f * saturate(std::fabs(up - l) / (16 * k)); b.y -= up; if (np <= MAX_HEROES) placed[np++] = b; m.y -= l; }
  for (int i = 0; i < n; i++) { Item& m = it[i]; if (!m.on || m.a->model <= 9) continue; float w = (small(*m.a) ? 20.f : 70.f) * S, h = (small(*m.a) ? 4.f : 24.f) * S; Box b{m.x - w, m.y - h, w * 2, h * 1.4f}; for (int j = 0; j < np; j++) if (b.hits(placed[j])) m.dim = small(*m.a) || j ? .30f : .45f; }
  std::stable_sort(it, it + n, [](const Item& a, const Item& b) { bool x = a.a->model <= 9, y = b.a->model <= 9; return x != y ? !x : x && a.pri > b.pri; });
  const Rgba glass{7, 9, 14, 215}, glass2{16, 19, 27, 215}, ally{74, 196, 255, 255}, ally2{18, 104, 214, 255}, foe{255, 104, 62, 255}, foe2{198, 28, 22, 255}, neu{196, 240, 110, 255}, neu2{92, 150, 40, 255}, white{246, 243, 234, 255}, gold{255, 206, 104, 255};
  for (int i = 0; i < n; i++) { const ActorView& a = *it[i].a; float d = it[i].d, x = it[i].x, y = it[i].y; bool hero = a.model <= 9, mini = a.model >= MDL_MINION_MELEE && a.model <= MDL_MINION_SIEGE, enemy = a.flags & AF_ENEMY; if (!it[i].on || it[i].dim <= 0) continue; const float dim = it[i].dim; Rgba c0 = a.team == NEUTRAL ? neu : enemy ? foe : ally, c1 = a.team == NEUTRAL ? neu2 : enemy ? foe2 : ally2; float k = S * clamp(17.f / d, .66f, 1.1f), hp = saturate(a.hp);
    if (mini) { float al = (1 - smoothstep(26, 34, d)) * (a.hp < .999f ? .9f : .45f) * dim; float w = (a.model == MDL_MINION_SIEGE ? 40 : 28) * k, h = std::max(2.f * dpr, 3.6f * k); x = std::round(x - w * .5f); y = std::round(y); float b = std::max(1.f, dpr * .8f); o.rect(x - b, y - b, w + 2 * b, h + 2 * b, b, .3f, {5, 6, 9, 200}, {5, 6, 9, 200}, al); o.rect(x, y, w * hp, h, 0, .3f, c0, c1, al); continue; }
    if (hero) { float al = lerp(enemy ? 0.f : .35f, 1.f, losVis[a.id]) * (1 - smoothstep(50, 62, d)); if (a.flags & AF_STEALTH) al *= .55f; if (al < .02f) continue;
      if (!it[i].full) { float w = 60 * k, h = std::max(2.5f * dpr, 5 * k), b = std::max(1.f, dpr * .8f); al *= .8f; x -= w * .5f; y -= h; o.rect(x - b, y - b, w + 2 * b, h + 2 * b, b, .34f, glass, glass2, al); o.rect(x, y, w * saturate(lagHp[a.id]), h, 0, .34f, {255, 240, 205, 235}, {255, 214, 150, 235}, al); o.rect(x, y, w * hp, h, 0, .34f, c0, c1, al); continue; }
      float w = 108 * k, h = 9.5f * k, b = std::max(1.f, 1.3f * k), lv = 19 * k; x -= (w - lv) * .5f; y -= h; float skew = .34f, tot = std::max(1.f, hp + a.shield), lag = saturate(lagHp[a.id]);
      o.rect(x - b, y - b, w + 2 * b, h + 2 * b, 1.5f * k, skew, glass, glass2, al); o.rect(x, y, w * lag / tot, h, 0, skew, {255, 240, 205, 235}, {255, 214, 150, 235}, al); o.rect(x, y, w * hp / tot, h, 0, skew, c0, c1, al); if (a.shield > .005f) o.rect(x + w * hp / tot, y, w * std::min(a.shield, tot - hp) / tot, h, 0, skew, {236, 248, 255, 255}, {150, 186, 214, 255}, al, 2); o.rect(x, y, w * std::min(1.f, (hp + a.shield) / tot), h * .34f, 0, skew, {255, 255, 255, 70}, {255, 255, 255, 18}, al);
      float mx = st && a.id < MAX_HEROES ? st->heroes[a.id].maxHp : 1000; for (float v = 250; v < mx * tot && w * 250 / (mx * tot) > 5 * dpr; v += 250) { bool big = std::fmod(v, 1000.f) < 1; o.rect(std::round(x + w * v / (mx * tot)), y, std::max(1.f, (big ? 1.7f : 1.f) * dpr * .8f), h * (big ? 1.f : .55f), 0, skew, {4, 5, 8, 190}, {4, 5, 8, 190}, al); }
      float bx = x - lv - 2.5f * k, by = y + h * .5f - lv * .5f; o.rect(bx - b, by - b, lv + 2 * b, lv + 2 * b, 4 * k, .12f, c0, c1, al); o.rect(bx, by, lv, lv, 3.2f * k, .12f, {12, 14, 21, 255}, {24, 27, 38, 255}, al); char s[8]; snprintf(s, sizeof s, "%d", a.level); o.text(s, bx + lv * .5f, by + lv * .5f, 14.5f * k, white, 0, .5f, 1, al);
      if (a.label && *a.label) o.text(a.label, x + w * .5f - 2 * k, y - 11.5f * k, 16.5f * k, (a.flags & AF_ALLY_HUMAN) ? gold : enemy ? Rgba{255, 206, 190, 255} : Rgba{206, 236, 255, 255}, 1.9f * k, .5f, .9f, al); continue; }
    if (a.model == MDL_TURRET) { float w = 40 * k, h = 4.5f * k; o.rect(x - w * .5f - dpr, y - dpr, w + 2 * dpr, h + 2 * dpr, dpr, .3f, glass, glass, 1); o.rect(x - w * .5f, y, w * hp, h, 0, .3f, c0, c1, 1); continue; }
    { bool titan = a.model == MDL_TITAN, gate = a.model == MDL_GATE, lock = a.flags & AF_INVULNERABLE; float kk = S * clamp(26.f / d, .7f, 1.1f), w = (gate || titan ? 190 : 150) * kk, h = 11 * kk, b = std::max(1.f, 1.5f * kk), al = 1 - smoothstep(lock ? 34.f : titan ? 70.f : 50.f, lock ? 42.f : titan ? 85.f : 62.f, d); al *= dim; y = clamp(y, 74 * S, o.h - 60 * S); x -= w * .5f; o.rect(x - b * 2, y - b * 2, w + 4 * b, h + 4 * b, 2 * kk, .34f, {196, 158, 84, 210}, {110, 82, 36, 210}, al * (gate || titan ? 1.f : .75f)); o.rect(x - b, y - b, w + 2 * b, h + 2 * b, 1.5f * kk, .34f, glass, glass2, al); if (lock) { c0 = {122, 130, 146, 255}; c1 = {74, 80, 94, 255}; } o.rect(x, y, w * hp, h, 0, .34f, c0, c1, al, lock ? 2 : 1); for (int s = 1; s < 4; s++) o.rect(x + w * .25f * float(s), y, dpr, h, 0, .34f, {4, 5, 8, 170}, {4, 5, 8, 170}, al);
      const char* nm = titan ? "RIFT TITAN" : gate ? (enemy ? "EMBER GATE" : "AZURE GATE") : a.model == MDL_TOWER_OUTER ? "OUTER TOWER" : "INNER TOWER"; if (gate) nm = a.team == BLUE ? "AZURE GATE" : "EMBER GATE"; if (dim < 1) continue; o.text(nm, x + w * .5f, y - 11 * kk, 15.5f * kk, lock ? Rgba{190, 196, 208, 255} : white, 1.8f * kk, .5f, .86f, al); if (lock) o.text("SEALED", x + w * .5f, y + h * .5f, 11 * kk, white, 1.4f * kk, .5f, 1, al); } }
  for (int j = 0; j < 40; j++) { const Num& m = nums[(numAt + j) % 40]; float t = T - m.t0, life = m.crit ? 1.05f : .85f; if (t < 0 || t > life) continue; float x, y; if (!project(m.pos, x, y)) continue; float d = distance(m.pos, eye), k = S * clamp(20.f / d, .72f, 1.15f), pop = t < .07f ? lerp(.5f, m.crit ? 1.55f : 1.25f, t / .07f) : lerp(m.crit ? 1.55f : 1.25f, 1, smoothstep(.07f, .2f, t)), al = 1 - smoothstep(life * .62f, life, t); float rise = 1 - (1 - t / life) * (1 - t / life); x += m.drift * 26 * k * rise; y -= (m.type == 1 ? -18.f : 44.f) * k * rise; if (std::fabs(x - cx) < rx && std::fabs(y - cy) < ry) x = cx + (m.drift < 0 ? -rx : rx); char s[16]; int v = std::max(1, int(m.value + .5f)); snprintf(s, sizeof s, m.type == 2 ? "+%d" : "%d", v); float size = (m.crit ? 37 : m.type == 1 ? 25 : clamp(20 + float(v) * .035f, 21.f, 31.f)) * k * pop * (phone ? 1.12f : 1.f); Rgba col = m.type == 2 ? Rgba{132, 255, 122, 255} : m.type == 1 ? Rgba{255, 92, 72, 255} : m.crit ? Rgba{255, 214, 74, 255} : Rgba{255, 250, 238, 255}; o.text(s, x, y, size, col, 2.6f * k, .5f, m.crit ? .62f : .84f, al); }
  if (!o.q.empty()) { glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA); glUseProgram(o.prog.id); glUniform2f(o.prog.res, o.w, o.h); glUniform1i(o.prog.noise, 0); glBindTexture(GL_TEXTURE_2D, o.tex); glBindVertexArray(o.vao); glBindBuffer(GL_ARRAY_BUFFER, o.vbo); glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(o.q.capacity() * sizeof(Quad)), nullptr, GL_DYNAMIC_DRAW); glBufferSubData(GL_ARRAY_BUFFER, 0, GLsizeiptr(o.q.size() * sizeof(Quad)), o.q.data()); glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, GLsizei(o.q.size())); glBindVertexArray(0); glBindBuffer(GL_ARRAY_BUFFER, 0); }
  glBindTexture(GL_TEXTURE_2D, 0); if (depth) glEnable(GL_DEPTH_TEST); if (!blend) glDisable(GL_BLEND); if (cull) glEnable(GL_CULL_FACE);
}
}  // namespace sg
