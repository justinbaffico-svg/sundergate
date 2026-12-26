#include "render/mesher.h"
#include <cstring>
#include "render/gl_util.h"
#include "sim/world.h"

namespace sg {
namespace {
constexpr int P = 14;                       // samples -2 .. 11 around a 10-cell chunk
constexpr float kDen = 1.f / 52.f;          // metres per density step (cosmetic use only: AO)
inline int pi(int i, int j, int k) { return (i + 2) + P * ((k + 2) + P * (j + 2)); }
struct Pad { u8 den[P * P * P], mat[P * P * P], heat[P * P * P]; };

float lattice(int x, int y, int z, u32 s) { return float(hash32(u32(x) * 73856093u ^ u32(y) * 19349663u ^ u32(z) * 83492791u ^ s) & 0xffff) / 65535.f; }

bool load(const GridView& g, int ox, int oy, int oz, Pad& p) {
  int solid = 0, total = 0;
  for (int j = -2; j < 12; j++) for (int k = -2; k < 12; k++) {
    int y = oy + j, z = oz + k, at = pi(-2, j, k); u8 *d = p.den + at, *m = p.mat + at, *h = p.heat + at;
    if (y < 0 || z < 0 || y >= g.ny || z >= g.nz) { memset(d, 0, P); memset(m, 0, P); memset(h, 0, P); total += P; continue; }
    int row = g.nx * (z + g.nz * y);
    for (int i = -2; i < 12; i++) { int x = ox + i; bool in = x >= 0 && x < g.nx; d[i + 2] = in ? g.den[row + x] : 0; m[i + 2] = in ? g.mat[row + x] : 0; h[i + 2] = in && g.heat ? g.heat[row + x] : 0; solid += d[i + 2] > 128; }
    total += P;
  }
  return solid > 0 && solid < total;
}
float airAt(const GridView& g, Vec3 q) {   // trilinear density in grid space
  int x = int(std::floor(q.x)), y = int(std::floor(q.y)), z = int(std::floor(q.z)); if (x < 0 || y < 0 || z < 0 || x >= g.nx - 1 || y >= g.ny - 1 || z >= g.nz - 1) return 0;
  float fx = q.x - x, fy = q.y - y, fz = q.z - z; const u8* a = g.den + x + g.nx * (z + g.nz * y); int Z = g.nx, Y = g.nx * g.nz;
  auto r = [&](int o) { return a[o] + (float(a[o + 1]) - a[o]) * fx; }; return lerp(lerp(r(0), r(Z), fz), lerp(r(Y), r(Y + Z), fz), fy);
}
int matSlot(u8 m) { return m <= MT_SAND ? m : m == MT_WOOD || m == MT_LEAVES ? int(MT_DIRT) : int(MT_ROCK); }
}  // namespace

float valueNoise(Vec3 p, u32 s) {
  int x = int(std::floor(p.x)), y = int(std::floor(p.y)), z = int(std::floor(p.z)); float u = p.x - x, v = p.y - y, w = p.z - z; u = u * u * (3 - 2 * u); v = v * v * (3 - 2 * v); w = w * w * (3 - 2 * w);
  auto f = [&](int a, int b, int c) { return lattice(x + a, y + b, z + c, s); };
  return lerp(lerp(lerp(f(0,0,0), f(1,0,0), u), lerp(f(0,0,1), f(1,0,1), u), w), lerp(lerp(f(0,1,0), f(1,1,0), u), lerp(f(0,1,1), f(1,1,1), u), w), v);
}

void meshCells(const GridView& g, int cx, int cy, int cz, const MeshOptions& o, std::vector<TerrainVertex>& out, std::vector<u16>& idx, std::vector<TuftInstance>* tufts) {
  static Pad p; const int ox = cx * 10, oy = cy * 10, oz = cz * 10; if (!load(g, ox, oy, oz, p)) return;
  static u16 vid[11 * 11 * 11]; auto vi = [](int i, int j, int k) { return (i + 1) + 11 * ((k + 1) + 11 * (j + 1)); };
  static const int C[8][3] = {{0,0,0},{1,0,0},{0,1,0},{1,1,0},{0,0,1},{1,0,1},{0,1,1},{1,1,1}};
  static const u8 E[12][2] = {{0,1},{2,3},{4,5},{6,7},{0,2},{1,3},{4,6},{5,7},{0,4},{1,5},{2,6},{3,7}};
  int off[8]; for (int c = 0; c < 8; c++) off[c] = pi(C[c][0], C[c][1], C[c][2]) - pi(0, 0, 0);
  bool any = false;
  for (int j = -1; j < 10; j++) for (int k = -1; k < 10; k++) for (int i = -1; i < 10; i++) {
    const int at = pi(i, j, k); const u8* d = p.den + at; int mask = 0; for (int c = 0; c < 8; c++) mask |= (d[off[c]] > 128) << c;
    if (mask == 0 || mask == 255) continue;
    Vec3 q; int n = 0;
    for (auto& e : E) { int a = e[0], b = e[1]; if (((mask >> a) ^ (mask >> b)) & 1) { float da = d[off[a]] - 128.f, db = d[off[b]] - 128.f, t = da / (da - db); q += Vec3{lerp(float(C[a][0]), float(C[b][0]), t), lerp(float(C[a][1]), float(C[b][1]), t), lerp(float(C[a][2]), float(C[b][2]), t)}; n++; } }
    q = q / float(n);
    // Gradient: central differences at the corners, interpolated to the vertex. Points out of the ground.
    Vec3 grad; for (int c = 0; c < 8; c++) { const u8* s = d + off[c]; float w = (C[c][0] ? q.x : 1 - q.x) * (C[c][1] ? q.y : 1 - q.y) * (C[c][2] ? q.z : 1 - q.z); grad += Vec3{float(s[-1]) - s[1], float(s[-P * P]) - s[P * P], float(s[-P]) - s[P]} * w; }
    Vec3 nr = normalize(grad);
    float wt[8] = {}, sum = 0, heat = 0; for (int c = 0; c < 8; c++) if (mask >> c & 1) { int m = matSlot(p.mat[at + off[c]]); float w = m == MT_GRASS ? 1.4f : 1.f; wt[m] += w; sum += w; heat = std::max(heat, float(p.heat[at + off[c]])); }
    Vec3 cellPos{float(ox + i), float(oy + j), float(oz + k)}, gp = cellPos + q, pos = o.origin + gp * o.cell;
    float occ = 0; static const float T[3] = {1.0f, 2.1f, 3.9f}, W[3] = {.30f, .34f, .36f};
    for (int t = 0; t < 3; t++) { float air = (128.f - airAt(g, gp + nr * (T[t] / CELL))) * kDen; occ += W[t] * saturate(1 - air / std::min(T[t], 2.2f)); }
    if (o.rugged > 0) {   // Cliffs and undersides get chiselled relief the collision field does not need to know about.
      float steep = 1 - smoothstep(.25f, .7f, nr.y);
      if (steep > .01f) {
        Vec3 np = pos * .52f; const float e = .35f; float a = valueNoise(np, 1), k1 = a + .5f * valueNoise(np * 2.3f, 2) - .75f, amp = o.rugged * steep;
        Vec3 gn{valueNoise(np + Vec3{e, 0, 0}, 1) - a, valueNoise(np + Vec3{0, e, 0}, 1) - a, valueNoise(np + Vec3{0, 0, e}, 1) - a};
        pos += nr * (k1 * amp); nr = normalize(nr - (gn - nr * dot(gn, nr)) * (amp * .52f / e)); occ = saturate(occ - k1 * .3f * steep);
        float under = smoothstep(.45f, .95f, -nr.y);
        if (under > 0) { float r = 1 - std::fabs(valueNoise({pos.x * .38f, 0, pos.z * .38f}, 7) * 2 - 1); pos.y -= under * o.rugged * (r * r * r * 5.f + valueNoise({pos.x * .9f, 0, pos.z * .9f}, 8) * 1.2f); }
      }
    }
    TerrainVertex v; v.pos = pos; v.n[0] = gfx::snorm(nr.x); v.n[1] = gfx::snorm(nr.y); v.n[2] = gfx::snorm(nr.z); v.n[3] = gfx::snorm(1 - .82f * occ);
    for (int m = 0; m < 4; m++) { v.w0[m] = gfx::unorm(wt[m] / sum); v.w1[m] = gfx::unorm(m < 3 ? wt[m + 4] / sum : heat / 255.f); }
    vid[vi(i, j, k)] = u16(out.size()); out.push_back(v); any = true;
    if (tufts && o.tuftsPerCell && i >= 0 && j >= 0 && k >= 0 && nr.y > .8f && heat < 6) {
      int kind = -1, count = o.tuftsPerCell; float gw = wt[MT_GRASS] / sum; u32 h = hash32(u32(ox + i) * 7919u ^ u32(oz + k) * 104729u);
      if (gw > .55f) kind = 0; else if (wt[MT_SAND] / sum > .6f) { kind = 1; count = (h & 7) < 3 ? 1 + (count > 3) : 0; } else if (wt[MT_VOIDGLASS] / sum > .6f || wt[MT_CRYSTAL] / sum > .6f) { kind = 2; count = (h & 31) < 3 ? 1 : 0; }
      if (kind >= 0) for (int t = 0; t < count; t++) {
        h = hash32(h + 0x9E37u + u32(t)); float dx = (float(h & 255) / 255 - .5f) * 1.1f * o.cell, dz = (float(h >> 8 & 255) / 255 - .5f) * 1.1f * o.cell; TuftInstance f;
        Vec3 c = o.origin + Vec3{cellPos.x + .5f, gp.y, cellPos.z + .5f} * o.cell, rel{c.x + dx - pos.x, 0, c.z + dz - pos.z}; if (nr.y < .92f && (h >> 24 & 1)) continue;
        f.pos = {pos.x + rel.x, pos.y - (nr.x * rel.x + nr.z * rel.z) / nr.y - .02f, pos.z + rel.z}; f.n[0] = v.n[0]; f.n[1] = v.n[1]; f.n[2] = v.n[2]; f.n[3] = u8(h >> 16 & 127);
        float patch = valueNoise({f.pos.x * .16f, 0, f.pos.z * .16f}, 21); f.misc[0] = gfx::unorm(.25f + .75f * patch * (.6f + .4f * float(h >> 23 & 15) / 15)); f.misc[1] = u8(kind); f.misc[2] = u8(h >> 5); f.misc[3] = u8(255 - 200 * occ); tufts->push_back(f);
      }
    }
  }
  if (!any) return;
  // One quad per sign-changing edge, owned by the chunk that holds the edge's lower sample.
  auto quad = [&](int a, int b, int c, int e, bool flip) {
    u16 A = vid[a], B = vid[b], D = vid[c], F = vid[e]; if (flip) std::swap(B, F);
    // Split along the shorter diagonal.
    if (lengthSq(out[A].pos - out[D].pos) < lengthSq(out[B].pos - out[F].pos)) idx.insert(idx.end(), {A, B, D, A, D, F}); else idx.insert(idx.end(), {A, B, F, B, D, F});
  };
  const int lx = cx == 0 ? -1 : 0, ly = cy == 0 ? -1 : 0, lz = cz == 0 ? -1 : 0;
  for (int j = ly; j < 10; j++) for (int k = lz; k < 10; k++) for (int i = lx; i < 10; i++) {
    int at = pi(i, j, k); bool s = p.den[at] > 128;
    if (j >= 0 && k >= 0) { bool t = p.den[at + 1] > 128; if (s != t) quad(vi(i, j - 1, k - 1), vi(i, j, k - 1), vi(i, j, k), vi(i, j - 1, k), !s); }
    if (i >= 0 && k >= 0) { bool t = p.den[at + P * P] > 128; if (s != t) quad(vi(i - 1, j, k - 1), vi(i - 1, j, k), vi(i, j, k), vi(i, j, k - 1), !s); }
    if (i >= 0 && j >= 0) { bool t = p.den[at + P] > 128; if (s != t) quad(vi(i - 1, j - 1, k), vi(i, j - 1, k), vi(i, j, k), vi(i - 1, j, k), !s); }
  }
}
}  // namespace sg
