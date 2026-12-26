#include "sim/world_internal.h"

namespace sg {
using namespace land;
namespace {
float smoothMax(float a, float b) {
  float w = std::max(.38f - std::fabs(a - b), 0.f);
  return std::max(a, b) + w * w / (4 * .38f);
}
bool heals(int ep, float z) {
  return ep != 3 || std::fabs(z) <= 4.8f;
}
} // namespace
World::World() : d(new Impl) {
  d->ev.reserve(MAX_BLOCKS * 3);
  d->blocks.reserve(MAX_BLOCKS);
  d->dirty.reserve(NUM_CHUNKS);
  d->journal.reserve(MaxOps);
}
World::~World() {
  delete d;
}
void World::Impl::load(int epoch) {
  ep = epoch;
  den = home().den;
  mat = home().mat;
  heat.fill(0);
  blocks = home().blocks;
  edit.fill({});
  active.fill(0);
  expiry.fill(0);
  checksum = 0;
  journal.clear();
  overflow = false;
  ev.clear();
  marked.fill(true);
  dirty.clear();
  for (int i = 0; i < NUM_CHUNKS; i++) dirty.push_back(i);
}
void World::init(u32 seed) {
  d->seed = seed;
  d->tick = d->begin = 0;
  d->next = -1;
  // Front-load the four immutable blueprints. No generation on a match tick.
  for (int e = 0; e < 4; e++) d->layouts[e].build(e, seed);
  d->load(0);
  d->refresh(true);
}
void World::Impl::mark(int x, int y, int z) {
  if (dirty.empty()) marked.fill(false);
  auto lo = [](int v) { return std::max(0, (v - 2) / CHUNK); };
  for (int j = lo(y); j <= std::min((y + 1) / CHUNK, CNY - 1); j++)
    for (int k = lo(z); k <= std::min((z + 1) / CHUNK, CNZ - 1); k++)
      for (int i = lo(x); i <= std::min((x + 1) / CHUNK, CNX - 1); i++) {
        int c = chunkIndex(i, j, k);
        if (!marked[c]) {
          marked[c] = true;
          dirty.push_back(c);
        }
      }
}
void World::Impl::set(int i, u8 value, u8 material, u8 glow) {
  if (value == den[i] && material == mat[i] && glow == heat[i]) return;
  int x = i % GNX, z = i / GNX % GNZ, y = i / Plane;
  if (value != den[i] && y <= 26 && y >= 7 && (x % 2 == 0) && z % 2 == 1) {
    stale[x / 2 + NX * (z / 2)] = true;
    reroute = true;
  }
  den[i] = value;
  mat[i] = material;
  heat[i] = glow;
  mark(x, y, z);
}
// Advance a cell analytically. The same routine can jump directly between brush times at join.
// Eight interleaved stripes divide cooling and regrowth work across ticks.
void World::Impl::advance(int i, u32 now) {
  Edit& e = edit[i];
  const u8 base = home().den[i];
  u8 v = base, m = home().mat[i], h = 0;
  if (e.start) {
    v = e.from;
    if (now >= e.start) {
      // A rising front carries the floor upward before the roof can close.
      int y = i / Plane;
      u32 lag = u32(clamp(y - 9, 0, 11)) * (e.fast ? 3 : 8);
      float f = smoothstep(float(lag), float(lag + (e.fast ? 30 : 152)), float(now - e.start));
      v = u8(lerp(e.from, base, f) + .5f);
      if (f >= 1) {
        e.from = e.fast = 0;
        e.start = 0;
      }
    }
  }
  if (e.until) {
    if (now >= e.until) {
      e.until = 0;
      e.fill = e.mat = 0;
    } else if (e.fill > v) {
      v = e.fill;
      m = e.mat;
    }
  }
  if (e.hot) {
    if (now >= e.hot)
      e.hot = 0;
    else
      h = u8(std::min(255u, (e.hot - now) * 2));
  }
  set(i, v, m, h);
  if (!e.until && !e.start && !e.hot)
    active[i / 32] &= ~(1u << (i % 32));
  else
    checksum ^= cellHash(i, e, v, m, h);
}
bool World::Impl::paint(Brush b, u32* replay) {
  bool touched = false;
  Vec3 p = Vec3{float(b.x), float(b.y), float(b.z)} / BrushScale;
  float r = float(b.radius) / BrushScale;
  Vec3 q = (p - GRID_ORIGIN) / CELL;
  float bound = (r + 2.9f) / CELL;
  auto low = [&](float a) { return std::max(0, int(a - bound)); };
  for (int y = low(q.y); y < GNY - 1 && y <= q.y + bound; y++)
    for (int z = std::max(1, low(q.z)); z < GNZ - 1 && z <= q.z + bound; z++)
      for (int x = std::max(1, low(q.x)); x < GNX - 1 && x <= q.x + bound; x++) {
        float dx = x - q.x, dy = y - q.y, dz = z - q.z;
        float ds = dx * dx + dy * dy + dz * dz;
        if (ds > bound * bound) continue;
        float dist = std::sqrt(ds) * CELL - r;
        int i = cellIndex(x, y, z);
        u32 bit = 1u << (i % 32);
        Edit& e = edit[i];
        if (replay && (active[i / 32] & bit)) {
          checksum ^= cellHash(i, e, den[i], mat[i], heat[i]);
          replay[i] = replayTime(i, b.tick, replay[i], e);
          advance(i, replay[i]);
        }
        Edit old = e;
        u8 base = home().den[i];
        if (b.kind == OP_HEAL) {
          if (dist > 0 || !(active[i / 32] & bit)) continue;
          // Explicit restoration also repairs the permanently damaged outer arena.
          e.hot = 0;
          e.until = 0;
          e.fill = e.mat = 0;
          if (e.start && !e.fast) {
            if (!old.until) e.from = den[i];
            e.start = b.tick + 1;
            e.fast = 1;
          }
        } else if (b.kind == OP_FILL) {
          u8 v = encode(smoothMax((int(den[i]) - 128) / Scale, -dist));
          if (v <= den[i] && !(e.until && dist < 0)) continue;
          e.fill = std::max(v, e.fill);
          e.mat = b.mat;
          e.until = std::max(b.until, e.until);
        } else {
          if (b.kind == OP_CARVE) {
            u8 v = encode(-smoothMax((128 - int(den[i])) / Scale, -dist));
            if (v < den[i]) {
              if (e.until) e.fill = std::min(e.fill, v);
              if (v < base && (!e.start || v < e.from || b.tick >= e.start)) {
                e.fast = 0;
                e.from = v;
                e.start = heals(ep, (z - 35) * CELL) ? b.tick + Delay[ep] : Forever;
              }
            }
          }
          if (dist < .95f && dist > (b.kind == OP_SCORCH ? -r - 1 : -1.1f) && den[i] > 40) e.hot = b.tick + 128;
          if (e == old) continue;
        }
        if (active[i / 32] & bit) checksum ^= cellHash(i, old, den[i], mat[i], heat[i]);
        touched = true;
        active[i / 32] |= bit;
        if (e.until && (!expiry[i / 32] || e.until < expiry[i / 32])) expiry[i / 32] = e.until;
        advance(i, b.tick);
        if (replay) replay[i] = b.tick;
      }
  return touched;
}
void World::Impl::change(int i, u8 state, Vec3 impulse) {
  Block& b = blocks[i];
  b.state = state;
  b.changedTick = tick;
  b.hp = state == BS_BROKEN ? 0 : b.maxHp;
  invalidate(b.pos, std::max(b.half.x, b.half.z));
  u8 type = state == BS_BROKEN ? WE_BLOCK_BROKEN : state == BS_RETURNING ? WE_BLOCK_RETURNING : WE_BLOCK_SET;
  if (ev.size() < ev.capacity()) ev.push_back({type, b.mat, u16(i), b.pos, impulse, length(b.half)});
}
void World::apply(const TerrainOp& o) {
  auto& w = *d;
  if (o.kind > OP_HEAL || !(o.radius > 0) ||
      !(std::fabs(o.pos.x) < 120 && std::fabs(o.pos.y) < 60 && std::fabs(o.pos.z) < 60))
    return;
  if (w.next >= 0 && w.tick >= w.begin + Blast) return;
  auto quant = [](float x) { return i16(std::round(x * BrushScale)); };
  float r = std::min(32.f, o.radius);
  u32 until = o.kind == OP_FILL ? (o.until ? o.until : w.tick + secs(6)) : 0;
  if (o.kind == OP_FILL && until <= w.tick) return;
  Brush b{w.tick, until, quant(o.pos.x), quant(o.pos.y), quant(o.pos.z), u16(quant(r)), o.kind, u8(o.mat % MT_COUNT)};

  int idx = cellIndex(clamp(int(std::round(o.pos.x / CELL)) + 110, 0, GNX - 1),
                      clamp(int(std::round(o.pos.y / CELL)) + 20, 0, GNY - 1),
                      clamp(int(std::round(o.pos.z / CELL)) + 35, 0, GNZ - 1));
  u8 material = w.mat[idx];
  if (w.paint(b, nullptr)) {
    if (w.journal.size() < MaxOps)
      w.journal.push_back(b);
    else
      w.overflow = true;
  }
  if (o.kind == OP_FILL || o.kind == OP_CARVE) {
    if (w.ev.size() < w.ev.capacity())
      w.ev.push_back({u8(o.kind == OP_FILL ? WE_FILLED : WE_CARVED), u8(o.kind == OP_FILL ? b.mat : material), 0, o.pos,
                      o.dir, r});
  }
  if (o.kind == OP_HEAL) {
    for (int i = 0; i < int(w.blocks.size()); i++) {
      Block& a = w.blocks[i];
      if (distance(a.pos, o.pos) <= r) {
        if (a.state == BS_BROKEN)
          w.change(i, BS_RETURNING, {});
        else
          a.hp = a.maxHp;
      }
    }
    return;
  }
  w.nearby(o.pos, r, [&](int i, const Block& a) {
    Vec3 v = a.pos - o.pos;
    Vec3 gap{std::max(0.f, std::fabs(v.x) - a.half.x), std::max(0.f, std::fabs(v.y) - a.half.y),
             std::max(0.f, std::fabs(v.z) - a.half.z)};
    float f = 1 - length(gap) / r;
    if (f <= 0) return;
    Block& block = w.blocks[i];
    block.hp -= std::max(o.power, 0.f) * (.65f + f) * (o.kind == OP_SCORCH ? .25f : 1);
    block.changedTick = w.tick;
    if (block.hp <= 0) w.change(i, BS_BROKEN, normalize(v) * lerp(3, 14, f) + Vec3{0, 5, 0} + o.dir * 3);
  });
}
void World::beginSundering(int next, u32 tick) {
  if (d->next < 0 && next >= 0 && next < 4) {
    d->next = next;
    d->begin = tick;
  }
}
void World::Impl::transition(u32 old, u32 time) {
  // Blast strips are ordered centre out. Reconstruction strips are ordered bottom up.
  auto width = [](u32 t) { return int((clamp(t, Blast, Rebuild) - Blast) * 110 / (Rebuild - Blast)); };
  int w = width(time);
  for (int k = width(old); k < w; k++)
    for (int x : {109 - k, 110 + k})
      for (int y = 0; y < GNY; y++)
        for (int z = 0; z < GNZ; z++) {
          int i = cellIndex(x, y, z);
          if (active[i / 32] & (1u << (i % 32))) {
            checksum ^= cellHash(i, edit[i], den[i], mat[i], heat[i]);
            edit[i] = {};
            active[i / 32] &= ~(1u << (i % 32));
          }
          if (den[i] || heat[i])
            set(i, 0, MT_ROCK, 0);
          else
            mat[i] = MT_ROCK;
        }
  if (time < Rebuild) {
    for (int i = 0; i < int(blocks.size()); i++) {
      const Block& b = blocks[i];
      if (b.state != BS_BROKEN && std::fabs(b.pos.x) <= w * CELL)
        change(i, BS_BROKEN, {std::copysign(9.f, b.pos.x), 12 + b.pos.y, b.pos.z * .55f});
    }
    return;
  }
  if (old < Rebuild) {
    ep = next;
    blocks = home().blocks;
    journal.clear();
    overflow = false;
    for (auto& b : blocks) {
      b.state = BS_BROKEN;
      b.hp = 0;
      b.changedTick = begin + Rebuild;
    }
  }
  // Most of the grid above y=3 is empty. Spread its material reset over the same frames.
  auto rows = [](u32 t) { return int((clamp(t, Rebuild, End) - Rebuild) * GNZ * 26 / (End - Rebuild)); };
  int start = rows(old) * GNX, stop = rows(time) * GNX;
  for (int i = start; i < stop; i++) {
    if (home().den[i])
      set(i, home().den[i], home().mat[i], 0);
    else
      mat[i] = home().mat[i];
  }
  std::copy(home().mat.begin() + 26 * Plane + start * 24 / 26, home().mat.begin() + 26 * Plane + stop * 24 / 26,
            mat.begin() + 26 * Plane + start * 24 / 26);
  for (int i = 0; i < int(blocks.size()); i++) {
    auto& b = blocks[i];
    u32 arrival = begin + Rebuild + u32(clamp(102.f + 3 * b.pos.y + std::fabs(b.pos.x) * .18f, 60.f, 149.f));
    if (tick >= arrival && b.state != BS_INTACT)
      change(i, BS_INTACT, {});
    else if (tick >= arrival - BLOCK_RETURN && b.state == BS_BROKEN)
      change(i, BS_RETURNING, {});
  }
  if (time >= End) {
    next = -1;
    begin = 0;
  }
}
void World::step(u32 now) {
  Impl& a = *d;
  u32 prev = a.tick;
  a.tick = now;
  if (a.next >= 0 && now >= a.begin + Blast) {
    a.transition(prev > a.begin ? prev - a.begin : 0, now - a.begin);
    a.refresh();
    return;
  }
  bool any = false;
  for (int j = 0; j < int(a.active.size()); j++) {
    if (!a.active[j]) continue;
    any = true;
    bool stripe = (u32(j) & 7) == (now & 7);
    bool due = a.expiry[j] && now >= a.expiry[j];
    if (!stripe && !due) continue;
    if (due) a.expiry[j] = 0;
    for (u32 bits = a.active[j]; bits; bits &= bits - 1) {
      int i = j * 32 + std::countr_zero(bits);
      Edit& e = a.edit[i];
      if (due && e.until > now && (!a.expiry[j] || e.until < a.expiry[j])) a.expiry[j] = e.until;
      if (!stripe && (!e.until || now < e.until)) continue;
      if (!e.hot && (!e.start || now < e.start) && (!e.until || now < e.until)) continue;
      a.checksum ^= cellHash(i, e, a.den[i], a.mat[i], a.heat[i]);
      a.advance(i, now);
    }
  }
  if (!any) {
    a.journal.clear();
    a.overflow = false;
  }
  // Children have larger indices. Reverse traversal allows only one load-path link to fail per tick.
  for (int i = int(a.blocks.size()) - 1; i >= 0; i--) {
    Block& b = a.blocks[i];
    int parent = a.home().parent[i];
    bool stable = parent == -2 || (parent >= 0 ? a.blocks[parent].state == BS_INTACT
                                               : density(b.pos - Vec3{0, b.half.y + .14f, 0}) > -.06f);
    bool heal = heals(a.ep, b.pos.z) && now - b.changedTick >= Delay[a.ep];
    if (b.state == BS_INTACT) {
      if (!stable)
        a.change(i, BS_BROKEN, {b.pos.z * .14f, 1.6f, b.pos.x * .024f});
      else if (heal)
        b.hp = b.maxHp;
    } else if (b.state == BS_RETURNING) {
      if (now - b.changedTick >= BLOCK_RETURN && stable) a.change(i, BS_INTACT, {});
    } else if (heal && (stable || (parent >= 0 && a.blocks[parent].state == BS_RETURNING)))
      a.change(i, BS_RETURNING, {});
  }
  a.refresh();
}
float World::density(Vec3 p) const {
  return sample(d->den.data(), p);
}
const u8* World::densityGrid() const {
  return d->den.data();
}
const u8* World::materialGrid() const {
  return d->mat.data();
}
const u8* World::heatGrid() const {
  return d->heat.data();
}
const std::vector<Block>& World::blocks() const {
  return d->blocks;
}
std::vector<u32>& World::dirtyChunks() {
  return d->dirty;
}
std::vector<WorldEvent>& World::events() {
  return d->ev;
}
int World::epoch() const {
  return d->ep;
}
} // namespace sg
