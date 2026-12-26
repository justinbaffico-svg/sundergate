#include "sim/world_internal.h"
namespace sg {
using namespace land;
namespace {
constexpr int Steps[] = {1, -1, NX, -NX, NX + 1, -NX - 1, NX - 1, 1 - NX};
bool valid(int n) {
  return n >= 0 && n < Nodes;
}
bool walk(float y) {
  return y > -12;
}
// A missing centre sample between two landings spans 1.6 m of air.
// A second absent sample would make the gap 3.2 m. Never jump through cover.
template <class F> void edges(const float* y, int i, F visit) {
  for (int s : Steps) {
    int j = i + s;
    if (!valid(j) || std::abs(i % NX - j % NX) > 1) continue;
    bool diagonal = std::abs(s) > 1 && std::abs(s) != NX;
    if (diagonal) {
      int k = i + (s > 0 ? NX : -NX);
      if (!walk(y[k]) || !walk(y[i + j - k])) continue;
    }
    if (walk(y[j])) {
      if (std::fabs(y[j] - y[i]) <= 1.15f) visit(j, diagonal ? 14 : 10);
    } else if (!diagonal && y[j] == Rift && valid(j + s) && std::abs(i % NX - (j + s) % NX) <= 2 &&
               std::fabs(y[j + s] - y[i]) < 1.35f)
      visit(j + s, 24);
  }
}
int landing(const float* y, int n, int range) {
  if (walk(y[n])) return n;
  int found = -1, best = range * range + 1;
  for (int z = -range; z <= range; z++)
    for (int x = -range; x <= range; x++) {
      int j = n + x + z * NX, v = x * x + z * z;
      if (v < best && valid(j) && n % NX + x >= 0 && n % NX + x < NX && walk(y[j])) {
        found = j;
        best = v;
      }
    }
  return found;
}
Vec3 steering(Vec3 p, Vec3 target) {
  target.y = p.y;
  return normalize(target - p, {});
}
} // namespace
void World::Impl::invalidate(Vec3 p, float r) {
  int a = node(p.x - r - .6f, p.z - r - .6f), b = node(p.x + r + .6f, p.z + r + .6f);
  for (int z = a / NX; z <= b / NX; z++)
    for (int x = a % NX; x <= b % NX; x++) stale[x + NX * z] = true;
  reroute = true;
}
void World::Impl::refresh(bool all) {
  if (!all && !reroute) return;
  reroute = false;
  bool changed = all;
  for (int i = 0; i < Nodes; i++) {
    if (!all && !stale[i]) continue;
    stale[i] = false;
    Vec3 p = at(i);
    int cell = cellIndex(2 * (i % NX), 26, 2 * (i / NX) + 1);
    float y = Rift;
    for (int j = 26; j >= 7; j--, cell -= Plane) {
      if (den[cell] <= 128) continue;
      y = (j - 20) * CELL;
      int v = den[cell], u = den[cell + Plane];
      if (u <= 128) y += CELL * (v - 128) / (v - u);
      break;
    }
    if (walk(y))
      nearby(p, .44f, [&](int, const Block& b) {
        if (std::fabs(p.x - b.pos.x) < b.half.x + .43f && std::fabs(p.z - b.pos.z) < b.half.z + .43f &&
            b.pos.y - b.half.y < y + 1.9f && b.pos.y + b.half.y > y + .48f)
          y = Rift - 1;
      });
    if (!all && y != height[i]) changed = true;
    height[i] = y;
  }
  if (changed) flood();
}
void World::Impl::flood() {
  // Dial's algorithm. A gap costs more than two ordinary strides, so a run of
  // jumps along a cliff can never undercut a safe walk down the central lane.
  constexpr int buckets = 16;
  i16 head[buckets], link[Nodes], prev[Nodes];
  u16 cost[Nodes];
  for (int t = 0; t < 2; t++) {
    auto& field = flow[t];
    field.fill(-1);
    int root = landing(height.data(), node(72 * teamDir(t), 0), 8);
    if (root < 0) continue;
    std::fill_n(cost, Nodes, u16(65535));
    std::fill_n(head, buckets, i16(-1));
    auto unlink = [&](int j) {
      int k = cost[j] % buckets;
      if (prev[j] >= 0)
        link[prev[j]] = link[j];
      else
        head[k] = link[j];
      if (link[j] >= 0) prev[link[j]] = prev[j];
    };
    int pending = 0;
    auto offer = [&](int j, int via, int value) {
      if (value >= cost[j]) return;
      if (cost[j] != 65535)
        unlink(j);
      else
        pending++;
      field[j] = i16(via);
      cost[j] = u16(value);
      int k = value % buckets;
      prev[j] = -1;
      link[j] = head[k];
      if (head[k] >= 0) prev[head[k]] = i16(j);
      head[k] = i16(j);
    };
    offer(root, root, 0);
    for (int distance = 0; pending;) {
      int i = head[distance % buckets];
      if (i < 0) {
        distance++;
        continue;
      }
      unlink(i);
      pending--;
      edges(height.data(), i, [&](int j, int step) {
        int weight = step == 10 ? 3 : step == 14 ? 4 : 9;
        offer(j, i, distance + weight + (std::abs(j / NX - 17) > 6));
      });
    }
  }
}
float World::navHeight(float x, float z) const {
  if (std::fabs(x) >= 88 || std::fabs(z) >= 28) return Rift;
  return std::max(Rift, d->height[node(x, z)]);
}
bool World::onLane(float x, float z) const {
  if (std::fabs(x) >= 88 || std::fabs(z) >= 28) return false;
  int i = node(x, z);
  return d->flow[BLUE][i] >= 0 || d->flow[RED][i] >= 0;
}
Vec3 World::flowDir(int team, Vec3 p) const {
  int i = node(p.x, p.z);
  int j = d->flow[team == RED][i];
  if (j < 0) {
    // While airborne seek the next reachable landing in the attack direction.
    float best = 1e6f;
    for (int z = -3; z <= 3; z++)
      for (int x = -3; x <= 3; x++) {
        int k = i + x + NX * z;
        if (!valid(k) || d->flow[team == RED][k] < 0) continue;
        float cost = distXZ(p, at(k)) - .8f * x * teamDir(team);
        if (cost < best) {
          j = k;
          best = cost;
        }
      }
  }
  return j < 0 ? Vec3{} : steering(p, at(j));
}
bool World::pathStep(Vec3 from, Vec3 to, Vec3& out) const {
  out = {};
  if (std::fabs(to.x) > 88 || std::fabs(to.z) > 28) return false;
  const float* y = d->height.data();
  int start = landing(y, node(from.x, from.z), 1), goal = landing(y, node(to.x, to.z), 1);
  if (start < 0 || goal < 0) return false;
  if (start == goal) {
    out = steering(from, to);
    return true;
  }
  // Local A* with no mutable scratch in World. A stale queue entry costs one expansion.
  constexpr int Budget = 320;
  struct Item {
    int i, g, f, first;
  };
  auto order = [](Item a, Item b) { return a.f != b.f ? a.f > b.f : a.g < b.g; };
  Item open[Budget * 4];
  u16 cost[Nodes];
  std::fill_n(cost, Nodes, u16(65535));
  int count = 1;
  open[0] = {start, 0, 0, -1};
  cost[start] = 0;
  for (int n = 0; n < Budget && count; n++) {
    std::pop_heap(open, open + count, order);
    Item a = open[--count];
    if (cost[a.i] != a.g) continue;
    if (a.i == goal) {
      out = steering(from, at(a.first));
      return true;
    }
    edges(y, a.i, [&](int j, int step) {
      int g = a.g + step;
      if (g >= cost[j] || count >= Budget * 4) return;
      cost[j] = u16(g);
      int x = std::abs(goal % NX - j % NX), z = std::abs(goal / NX - j / NX);
      open[count++] = {j, g, g + 10 * std::max(x, z) + 4 * std::min(x, z), a.first < 0 ? j : a.first};
      std::push_heap(open, open + count, order);
    });
  }
  return false;
}
} // namespace sg
