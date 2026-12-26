#include "test.h"
#include "sim/world.h"
#include "client/debris.h"
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <algorithm>
using namespace sg;
namespace {
constexpr int cells = GNX * GNY * GNZ;
void step(World& w, u32 tick) {
  w.step(tick);
  w.events().clear();
  w.dirtyChunks().clear();
}
void compare(World& a, World& b) {
  CHECK(a.hash() == b.hash());
  CHECK(std::memcmp(a.densityGrid(), b.densityGrid(), cells) == 0);
  CHECK(std::memcmp(a.materialGrid(), b.materialGrid(), cells) == 0);
  CHECK(std::memcmp(a.heatGrid(), b.heatGrid(), cells) == 0);
  CHECK(a.blocks().size() == b.blocks().size());
  if (a.blocks().size() == b.blocks().size())
    for (size_t i = 0; i < a.blocks().size(); i++) {
      auto& ba = a.blocks()[i];
      auto& bb = b.blocks()[i];
      if (ba.hp != bb.hp || ba.state != bb.state || ba.changedTick != bb.changedTick) {
        CHECK(false);
        break;
      }
    }
  for (int x = -80; x <= 80; x += 2) {
    Vec3 p{float(x), 0, 0};
    CHECK(lengthSq(a.flowDir(0, p) - b.flowDir(0, p)) < .0001f);
  }
}
bool syncWorld(World& a, World& b) {
  std::vector<u8> bytes;
  a.serialize(bytes);
  printf("  snapshot %zu bytes, hash %08x\n", bytes.size(), a.hash());
  CHECK(bytes.size() < 60000);
  if (!b.deserialize(bytes.data(), bytes.size())) {
    CHECK(false);
    return false;
  }
  compare(a, b);
  bytes[4] ^= 8;
  CHECK(!b.deserialize(bytes.data(), bytes.size()));
  CHECK(b.hash() == a.hash());
  return true;
}
TerrainOp randomOp(Rng& rng, u32 t) {
  auto kind = rng.below(10);
  return {u8(kind < 6    ? OP_CARVE
             : kind < 8  ? OP_FILL
             : kind == 8 ? OP_HEAL
                         : OP_SCORCH),
          MT_ROCK,
          {rng.range(-77, 77), rng.range(-2, 3), rng.range(-10, 10)},
          rng.range(.6f, 5),
          rng.range(.3f, 2),
          {},
          t + secs(6)};
}
bool traverse(World& w, int team) {
  Vec3 p{-80 * teamDir(team), 0, 0}, n{};
  bool ground = false;
  float vy = 0;
  for (int i = 0; i < 1300; i++) {
    if (distXZ(p, {72 * teamDir(team), 0, 0}) < 1.25f) return true;
    Vec3 v = w.flowDir(team, p), prev = p;
    vy -= 24 * DT;
    p += v * .19f;
    p.y += vy * DT;
    w.resolveCapsule(prev, p, .4f, 1.7f, n, ground);
    if (ground) vy = 0;
    if (p.y < RIFT_KILL_Y) break;
    if (lengthSq(v) < .9f) break;
  }
  printf("  stopped e%d team %d at %.2f %.2f\n", w.epoch(), team, p.x, p.z);
  return false;
}
int broken(World& w) {
  int n = 0;
  for (auto& b : w.blocks()) n += b.state == BS_BROKEN;
  return n;
}
} // namespace
TEST(world_replay) {
  World a, b;
  a.init(0x32776);
  b.init(0x32776);
  Rng rng(12);
  for (u32 t = 1; t <= 1800; t++) {
    if (t < 1100) {
      auto op = randomOp(rng, t);
      a.apply(op);
      b.apply(op);
      if (t == 490 && !syncWorld(a, b)) return;
    }
    step(a, t);
    step(b, t);
    if (a.hash() != b.hash()) {
      printf("  drift tick %u\n", t);
      CHECK(false);
      return;
    }
    if (t == 900 || t == 1200 || t == 1750)
      if (!syncWorld(a, b)) return;
  }
  compare(a, b);
  a.beginSundering(1, 1801);
  b.beginSundering(1, 1801);
  for (u32 t = 1801; t < 2110; t++) {
    step(a, t);
    step(b, t);
    if (t == 1835 || t == 1913 || t == 1951 || t == 2060 || t == 2102)
      if (!syncWorld(a, b)) return;
    if (t == 1920) {
      CHECK(!a.solid({0, -1, 0}));
      CHECK(a.solid({75, -1, 0}));
    }
    if (t == 1951) CHECK(!a.solid({75, -1, 0}));
  }
  compare(a, b);
}
TEST(world_restoration) {
  World w;
  w.init(45);
  u32 initial = w.hash();
  std::vector<u8> pristine(w.densityGrid(), w.densityGrid() + cells);
  w.dirtyChunks().clear();
  w.apply({OP_CARVE, MT_ROCK, {26, 0, 0}, 3, 1, {}});
  CHECK(w.dirtyChunks().size() >= 4 && w.dirtyChunks().size() < 28);
  CHECK(w.groundY(26, 0, 1) < -2.7f);
  CHECK(*std::max_element(w.heatGrid(), w.heatGrid() + cells) > 0);
  w.apply({OP_FILL, MT_WOOD, {26, 0, 0}, 2, 1, {}, 60});
  CHECK(w.solid({26, 1, 0}));
  for (int i = 1; i < 60; i++) step(w, i);
  CHECK(w.solid({26, 1, 0}));
  step(w, 60);
  CHECK(!w.solid({26, 1, 0}));
  CHECK(w.groundY(26, 0, 1) < -2.7f);
  w.apply({OP_CARVE, MT_ROCK, {51.5f, 0, 5.9f}, 1.25f, 5, {}});
  int prev = broken(w), cascades = 0;
  CHECK(prev > 0);
  for (int i = 61; i <= 950; i++) {
    step(w, i);
    int n = broken(w);
    cascades += n > prev;
    prev = n;
    if (i == 350) CHECK(w.groundY(26, 0, 1) < -2.7f);
  }
  CHECK(cascades > 3);
  CHECK(!std::memcmp(w.densityGrid(), pristine.data(), cells));
  CHECK(w.hash() == initial);
  CHECK(!broken(w));
  CHECK(*std::max_element(w.heatGrid(), w.heatGrid() + cells) == 0);
}
TEST(world_routes) {
  World w;
  w.init(321);
  Rng rng(56);
  u32 tick = 0;
  for (int ep = 0; ep < 4; ep++) {
    if (ep) {
      w.beginSundering(ep, tick);
      for (int j = 0; j < 301; j++) step(w, ++tick);
    }
    CHECK(w.epoch() == ep);
    printf("  epoch %d, %zu blocks\n", ep, w.blocks().size());
    CHECK(w.blocks().size() >= 1200 && w.blocks().size() <= 2600);
    CHECK(broken(w) == 0);
    for (int s : {-1, 1})
      for (int x : {14, 26, 38, 48, 72, 80}) {
        CHECK(std::fabs(w.groundY(s * x, 0, 5)) < .15f);
        CHECK(!w.solid({float(s * x), 1, 0}));
      }
    for (int t : {0, 1}) CHECK(traverse(w, t));
    Vec3 v;
    CHECK(w.pathStep({-10, 0, 0}, {10, 0, 0}, v));
    CHECK(!w.pathStep({2, 0, 0}, {0, 0, 27}, v));
    for (int j = 0; j < 300; j++) {
      w.apply({OP_CARVE, MT_ROCK, {rng.range(-80, 80), 0, rng.range(-10, 10)}, rng.range(.75f, 5), 2, {}});
      step(w, ++tick);
    }
    World joined;
    if (!syncWorld(w, joined)) return;
    for (int j = 0; j < 1150; j++) step(w, ++tick);
    for (int t : {0, 1}) CHECK(traverse(w, t));
    if (ep == 3) {
      w.apply({OP_CARVE, MT_BASALT, {38, 0, 5}, 2, 1, {}});
      for (int j = 0; j < 700; j++) step(w, ++tick);
      CHECK(!w.solid({38, -.5f, 5}));
      w.apply({OP_HEAL, MT_ROCK, {38, 0, 5}, 4, 1, {}});
      for (int j = 0; j < 260; j++) step(w, ++tick);
      CHECK(w.solid({38, -.5f, 5}));
    }
  }
}
TEST(world_queries) {
  World w;
  w.init(57);
  auto h = w.raycast({26, 8, 0}, {0, -1, 0}, 12);
  CHECK(h.hit && h.block < 0 && std::fabs(h.t - 8) < .02f && h.normal.y > .98f);
  CHECK(!w.raycast({26, 8, 0}, {0, -1, 0}, 7).hit);
  h = w.raycast({51.5f, 2, 0}, {0, 0, 1}, 12);
  CHECK(h.hit && h.block >= 0 && h.normal.z < -.99f);
  CHECK(!w.raycast({0, 8, 26}, {0, -1, 0}, 30).hit);
  w.apply({OP_CARVE, MT_ROCK, {26, 0, 0}, 3.5f, 1, {}});
  Rng rng(3127);
  int misses = 0;
  for (int i = 0; i < 3000; i++) {
    float x = rng.range(-84, 84), z = rng.range(-15, 15);
    h = w.raycast({x, 20, z}, {0, -1, 0}, 36);
    float g = w.groundY(x, z, 20);
    if (h.hit != (g > -100) || (h.hit && std::fabs(g - h.pos.y) > .005f)) misses++;
  }
  printf("  vertical ray discrepancies %d\n", misses);
  CHECK(misses == 0);
  // Compare oblique entry distances against an independent fine-step reference.
  for (int i = 0; i < 400; i++) {
    Vec3 origin{rng.range(-60, 60), rng.range(-6, 10), rng.range(-18, 18)}, v = rng.unit();
    h = w.raycast(origin, v, 30);
    for (float t = 0; t < 30; t += .025f)
      if (w.solid(origin + v * t)) {
        CHECK(h.hit && h.t <= t + .002f);
        break;
      }
  }
  Vec3 n{}, p{51.5f, 0, 0};
  bool ground = false;
  for (int i = 0; i < 15; i++) {
    Vec3 prev = p;
    p += Vec3{0, -.03f, 1};
    w.resolveCapsule(prev, p, .45f, 1.8f, n, ground);
    CHECK(p.z < 5.1f);
    CHECK(ground);
  }
  Vec3 prev{51.5f, 2, 0};
  p = {51.5f, 8, 0};
  w.resolveCapsule(prev, p, .45f, 1.8f, n, ground);
  CHECK(p.y < 6);
  p = {26, -3.5f, 0};
  for (int i = 1; i <= 650; i++) {
    step(w, i);
    p.y -= .025f;
    w.resolveCapsule(p, .45f, 1.8f, n, ground);
    CHECK(!w.solid(p + Vec3{0, .45f, 0}));
  }
  CHECK(ground && std::fabs(p.y) < .025f);
  int embedded = 0;
  for (int i = 0; i < 100; i++) {
    p = {rng.range(-78, 78), 4, rng.range(-6, 6)};
    Vec3 vel = rng.unit();
    vel.y = -.45f;
    for (int j = 0; j < 32; j++) {
      Vec3 start = p;
      p += vel;
      w.resolveCapsule(start, p, .38f, 1.7f, n, ground);
      CHECK(std::isfinite(p.x + p.y + p.z));
      if (w.solid(p + Vec3{0, .45f, 0}) || w.solid(p + Vec3{0, 1.25f, 0})) embedded++;
    }
  }
  printf("  embedded after sweep %d\n", embedded);
  CHECK(embedded == 0);
}
TEST(world_debris_return) {
  World w;
  w.init(341);
  Debris d;
  d.setBudget(250);
  w.apply({OP_CARVE, MT_ROCK, {51.5f, 0, 5.9f}, 1.5f, 5, {}});
  for (auto& e : w.events()) d.onWorldEvent(e, w);
  d.step(DT, w, 0);
  CHECK(!d.instances().empty());
  d.impulse({51.5f, 1, 5.9f}, 5, 12);
  d.attract({51.5f, 3, 5.9f}, 8, 1);
  d.step(DT, w, 1);
  CHECK(!d.instances().empty());
  w.beginSundering(1, 1);
  for (u32 t = 1; t <= 301; t++) {
    step(w, t);
    if (t == 210) d.reset();
    if (t > 210) d.step(DT, w, t);
    if (t == 247) {
      CHECK(!d.instances().empty());
      for (auto& b : d.instances()) {
        CHECK(std::isfinite(b.pos.y));
        CHECK(std::fabs(length(rotate(b.rot, {1, 0, 0})) - 1) < .001f);
      }
    }
  }
  CHECK(d.instances().empty());
}
TEST(world_long_barrage) {
  // Eight minutes at fifteen craters a second, with a moving front and no idle reset.
  World a, b;
  a.init(45);
  Rng rng(43);
  for (int t = 1; t <= 14400; t++) {
    if (t % 2 == 1) {
      float x = t / 180.f - 40;
      a.apply({OP_CARVE,
               MT_ROCK,
               {rng.range(-14, 14) + x, rng.range(-.5f, 1), rng.range(-10, 10)},
               rng.range(.6f, 3.5f),
               2,
               {}});
    }
    step(a, t);
  }
  if (!syncWorld(a, b)) return;
  for (int t = 14401; t <= 15100; t++) {
    step(a, t);
    step(b, t);
  }
  compare(a, b);
}
TEST(world_timing) {
  using Clock = std::chrono::steady_clock;
  World w;
  w.init(327);
  Rng rng(34);
  double total = 0, peak = 0;
  u32 worst = 0;
  for (u32 tick = 1; tick <= 3600; tick++) {
    if (tick % 900 == 600) w.beginSundering(tick / 900 + 1 == 4 ? 0 : tick / 900 + 1, tick);
    if (tick % 900 < 590 && tick % 2 == 0) w.apply(randomOp(rng, tick));
    auto t = Clock::now();
    w.step(tick);
    double ms = std::chrono::duration<double, std::milli>(Clock::now() - t).count();
    total += ms;
    if (ms > peak) {
      peak = ms;
      worst = tick;
    }
    w.events().clear();
    w.dirtyChunks().clear();
  }
  printf("  step mean %.4f ms max %.4f ms tick %u\n", total / 3600, peak, worst);
  CHECK(total / 3600 < .7);
  Debris rubble;
  rubble.setBudget(2000);
  auto launch = [&]() {
    rubble.onWorldEvent({WE_CARVED, MT_ROCK, 0, {rng.range(-75, 75), 1, rng.range(-5, 5)}, {}, 8}, w);
  };
  for (int i = 0; i < 50; i++) launch();
  total = peak = 0;
  for (int i = 0; i < 360; i++) {
    if (i == 90) rubble.impulse({0, 1, 0}, 60, 10);
    if (i > 120 && i < 180) rubble.attract({5, 3, 0}, 15, .4f);
    if (i > 60) launch();
    auto t = Clock::now();
    rubble.step(1.f / 60, w, 3600 + i / 2);
    double ms = std::chrono::duration<double, std::milli>(Clock::now() - t).count();
    total += ms;
    peak = std::max(peak, ms);
    if (!i) CHECK(rubble.instances().size() == 2000);
    CHECK(rubble.instances().size() <= 2000);
  }
  printf("  debris mean %.4f ms max %.4f ms\n", total / 360, peak);
  CHECK(total / 360 < 3);
  rubble.setBudget(250);
  rubble.step(.02f, w, 3900);
  CHECK(rubble.instances().size() <= 250);
  rubble.reset();
  CHECK(rubble.instances().empty());
}

#ifndef __EMSCRIPTEN__
// SG_WORLD_VIEW=1 build-native/sg_tests world_view
// Optional contact sheets. Stream RGB to Pillow only when requested, never in the game.
TEST(world_view) {
  if (!std::getenv("SG_WORLD_VIEW")) return;
  constexpr int width = 1408, height = 704;
  constexpr u32 palette[] = {0x89b573, 0xad7258, 0x76788c, 0x564757, 0xff874a, 0x6659ab,
                             0xc39058, 0xd0b89d, 0x845237, 0xffc56d, 0x61a852};
  World w;
  w.init(321);
  u32 tick = 0;
  for (int ep = 0; ep < 4; ep++) {
    if (ep) {
      w.beginSundering(ep, tick);
      for (int j = 0; j < 301; j++) step(w, ++tick);
    }
    char command[256];
    std::snprintf(command, sizeof command,
                  "python3 -c \"from PIL import Image; import sys; "
                  "Image.frombytes('RGB',(%d,%d),sys.stdin.buffer.read()).save('/tmp/sg-world-%d.png')\"",
                  width, height, ep);
    FILE* file = popen(command, "w");
    CHECK(file);
    if (!file) return;
    std::vector<u8> rgb(width * height * 3);
    int i = 0;
    for (int y = 0; y < height; y++)
      for (int x = 0; x < width; x++) {
        float px = (x + .5f) / 8 - 88;
        bool top = y < 448;
        auto hit = top ? w.raycast({px, 22, (y + .5f) / 8 - 28}, {0, -1, 0}, 38)
                       : w.raycast({px, 16 - (y - 447.5f) / 8, -28}, {0, 0, 1}, 56);
        u32 c = 0x101424;
        float light = 1;
        if (hit.hit) {
          c = palette[hit.mat];
          if (hit.mat == MT_CRYSTAL && ep == 3) c = 0x91eaff;
          if (hit.block >= 0) {
            auto& b = w.blocks()[hit.block];
            Vec3 v = hit.pos - b.pos;
            float edge =
                std::min(b.half.x - std::fabs(v.x), top ? b.half.z - std::fabs(v.z) : b.half.y - std::fabs(v.y));
            light = (edge < .0625f ? .62f : 1.04f) + .015f * hit.pos.y;
          } else {
            light = top ? .68f + .32f * dot(hit.normal, normalize(Vec3{-.6f, 1, -.4f})) + .06f * hit.pos.y
                        : .63f + .34f * dot(hit.normal, normalize(Vec3{-.3f, .4f, -1})) - .012f * hit.pos.z;
          }
        }
        for (int s : {16, 8, 0}) rgb[i++] = u8(clamp(float((c >> s) & 255) * light, 0.f, 255.f));
      }
    CHECK(fwrite(rgb.data(), 1, rgb.size(), file) == rgb.size());
    CHECK(pclose(file) == 0);
  }
}
#endif
