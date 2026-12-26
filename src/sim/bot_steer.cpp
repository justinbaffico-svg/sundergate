// Footwork: where to stand, how to get there, and how not to fall into the rift.
#include "sim/bot_internal.h"

namespace sg::bot {
namespace {
constexpr float NO_FLOOR = -13.f;
Vec3 flat(Vec3 v) { v.y = 0; return v; }
Vec3 turn(Vec3 d, float a) { float s = std::sin(a), k = std::cos(a); return {d.x * k - d.z * s, 0, d.x * s + d.z * k}; }
bool dashReady(const Ctx& c) { return ready(c, SLOT_DASH) && c.me.castUntil <= c.tick; }
float len2(Vec3 v) { return std::sqrt(v.x * v.x + v.z * v.z); }

bool inHazard(const Hazard& h, Vec3 p, float pad) {
  Vec3 d = flat(p - h.p); if (h.len > 0) d = d - h.dir * clamp(dot(d, h.dir), 0.f, h.len);
  return len2(d) < h.r + pad;
}

enum Block : u8 { CLEAR, HOLE, WALL };
struct Look { Block kind = CLEAR; float d = 9; bool hopUp = false; };
/// Walk the floor ahead a couple of metres.
Look look(const Ctx& c, Vec3 dir, float maxD) {
  Look r; float y = c.pos.y;
  // Near a drop the 1.6 m nav columns are too coarse: feel for the real floor one step ahead.
  if (c.m.edgeX || c.m.edgeZ) for (float d : {.6f, 1.2f}) {
    float h = c.w.groundY(c.pos.x + dir.x * d, c.pos.z + dir.z * d, y + 1.2f);
    if (h < y - .5f - d && h < c.r.pitY && !(h > NO_FLOOR && c.pos.y < c.r.pitY)) { r.kind = HOLE; r.d = d; return r; }
  }
  for (float d = .9f; d <= maxD + .01f; d += .85f) {
    float h = c.w.navHeight(c.pos.x + dir.x * d, c.pos.z + dir.z * d);
    if (h < NO_FLOOR) { r.kind = c.w.groundY(c.pos.x + dir.x * d, c.pos.z + dir.z * d, y + 2) > NO_FLOOR ? WALL : HOLE; r.d = d; return r; }   // blocked columns also read as no floor
    if (h < c.r.pitY && h < y - 1.5f && !c.m.trapped) { r.kind = HOLE; r.d = d; return r; }   // falls are free, pits are not
    if (h > y + c.r.jumpUp && h < y + 12) { r.kind = WALL; r.d = d; return r; }
    if (h > y + .7f && d < 2) r.hopUp = true;
    y = h > y + 12 ? y : h;                                    // an overhead roof is not a floor
  }
  for (int n = 0; n < c.hazards; n++) if (inHazard(c.haz[n], c.pos + dir * 1.8f, .3f) && !inHazard(c.haz[n], c.pos, .3f)) { r.kind = HOLE; r.d = 1; return r; }
  return r;
}
bool nearestGround(const Ctx& c, Vec3 p, Vec3& dir, float& dist) {
  for (float d = 1.2f; d < 9; d += 1.3f)
    for (int n = 0; n < 12; n++) {
      Vec3 q = dirFromYawPitch(n * TAU / 12, 0); float h = c.w.navHeight(p.x + q.x * d, p.z + q.z * d);
      if (h > std::max(-2.5f, std::min(p.y - 3, -1.f)) && h < p.y + 3.2f && c.w.groundY(p.x + q.x * d, p.z + q.z * d, h + .4f) > h - .7f) { dir = q; dist = d; return true; }
    }
  return false;
}

/// Turn a wish into a direction that keeps feet on the ground. Prefers small detours and sticks to one side.
Vec3 safeDir(Ctx& c, Vec3 want, bool urgent, bool& jump, bool& run) {
  Mem& m = c.m; float l = len2(want); if (l < .05f) return {};
  Vec3 d = flat(want) / l; float speed = len2(c.me.mv.vel), ahead = speed > 9 ? 3.5f : 2.6f;
  Look a = look(c, d, ahead);
  // Only hop up a step if there is somewhere to come down.
  auto hopOk = [&](Vec3 q) { for (float g = 1.8f; g < 4.6f; g += .9f) if (c.w.navHeight(c.pos.x + q.x * g, c.pos.z + q.z * g) < NO_FLOOR) return false; return true; };
  if (a.kind == CLEAR) { jump |= a.hopUp && hopOk(d); return want; }
  // A gap with a far side, and the way there leads across: run at it and jump late. Otherwise look for a way round first.
  auto gapDir = [&](Vec3& out) {
    float along = dot(c.me.mv.vel, d);
    if (a.kind != HOLE || !urgent || !c.me.mv.grounded || a.d > 2.7f) return false;
    for (float g = a.d + 1.2f; g <= a.d + c.r.hopMax; g += .7f) {
      float h = c.w.navHeight(c.pos.x + d.x * g, c.pos.z + d.z * g);
      if (h < c.r.pitY || h > c.pos.y + 1.1f) continue;
      if (c.w.navHeight(c.pos.x + d.x * (g + 1), c.pos.z + d.z * (g + 1)) < c.r.pitY) continue;
      if (along < 4.5f && a.d < 1.5f) { out = d * -.7f; m.sideUntil = 0; return true; }   // too slow to clear it: back up for a run
      run = true; out = d;
      if (a.d < 1.3f) { jump = true; m.hopUntil = c.tick + secs(1.1f); m.hopX = d.x; m.hopZ = d.z; }
      return true;
    }
    return false;
  };
  Vec3 over; if (d.x * m.pathX + d.z * m.pathZ > .8f && gapDir(over)) return over;
  Vec3 prev{m.moveX, 0, m.moveZ}; float pl = len2(prev);       // already going round it and that still works: carry on
  if (pl > .35f && dot(prev, d) > -.35f * pl) { Vec3 q = prev / pl; Look b = look(c, q, ahead); if (b.kind == CLEAR && dot(q, d) > (c.tick < m.sideUntil ? -.35f : .3f)) { jump |= b.hopUp && hopOk(q); return q * l; } }
  static const float swing[] = {.45f, .9f, 1.3f, 1.8f, 2.4f};
  Vec3 best; float bestD = a.d; bool found = false; float used = 9;
  if (c.tick >= m.sideUntil) { m.side = c.rng.below(2) ? 1 : -1; }
  for (float g : swing) {
    for (int k = 0; k < 2 && !found; k++) {
      i8 side = k ? i8(-m.side) : m.side; Vec3 q = turn(d, g * side); Look b = look(c, q, ahead);
      if (b.kind == CLEAR) { best = q; found = true; used = g; jump |= b.hopUp && hopOk(q); if (k) m.side = side; m.sideUntil = c.tick + secs(1.2f); }
      else if (b.d > bestD) { bestD = b.d; best = q; }
    }
    if (found) break;
  }
  if (used > .95f && gapDir(over)) return over;
  if (!found && bestD < 1.f) {   // on a crumbling pillar: get to anything solid, else stand still
    float dist; if (c.w.navHeight(c.pos.x, c.pos.z) < NO_FLOOR && nearestGround(c, c.pos, best, dist)) { jump |= dist > 2; return best; }
    return {};
  }
  return best * (found ? l : .4f);
}

struct Goal { Vec3 at; float keep = 0; bool combat = false, regroup = false; };

Vec3 onFloor(const Ctx& c, Vec3 p) {
  static const float zs[] = {1, .5f, 0}, xs[] = {0, -3, -6};
  for (float x : xs) for (float z : zs) { Vec3 q{p.x + x * c.f, p.y, p.z * z}; if (c.w.navHeight(q.x, q.z) > NO_FLOOR) return q; }
  return p;
}

Goal formation(const Ctx& c) {
  int n = c.i % TEAM_SIZE; float hurt = (1 - c.hpF) * 7 * c.sk.judgement, back = c.k.depth + hurt;
  if (c.m.stance == STANCE_PUSH) back *= .7f;
  float z = (n - 2) * 3.3f + std::sin(c.tick * .011f + c.i * 2.1f) * 1.8f, x = c.m.anchor - back + std::sin(c.tick * .017f + c.i) * 1.3f;
  if (c.me.kit == NYX) z = (c.m.quirk & 1 ? 9.f : -9.f);       // wait in the wings
  if (c.me.kit == THORNE) for (int a = 0; a < TEAM_SIZE; a++) { // walk with the player
    const Hero& h = c.s.heroes[c.ally0 + a]; if (h.alive && !h.isBot && std::fabs(c.lane(h.mv.pos) - c.m.anchor) < 22) { z = h.mv.pos.z * .7f; x = c.lane(h.mv.pos) - 6; }
  }
  Goal g; g.at = onFloor(c, {clamp(x, -80.f, 76.f) * c.f, c.pos.y, z}); return g;
}

Goal goalFor(const Ctx& c) {
  const Mem& m = c.m; const MatchState& s = c.s; Goal g;
  // A marker on a foe calls focus. Open ground calls a regroup, including
  // falling back toward our Gate. Never abandon a needed heal to follow.
  if (auto ping = rally(c); ping && m.mode != MODE_HOME && m.mode != MODE_RELIC &&
      !foesNear(c, ping->pos, 4) && !isVoid(c.w, ping->pos)) {
    bool back = c.lane(ping->pos) < c.lane(c.pos) - 3;
    if (back || (c.hpF > .35f && m.mode != MODE_RETREAT && m.mode != MODE_SIEGE)) {
      g.at = ping->pos;
      g.keep = 2; g.regroup = true;
      return g;
    }
  }
  switch (m.mode) {
    case MODE_FIGHT: {
      if (!isHero(m.target)) return formation(c);
      const Hero& t = s.heroes[m.target]; int e = m.target - c.foe0;
      g.at = t.mv.pos; g.combat = true; g.keep = c.k.melee ? c.k.ideal + heroDef(t.kit).radius : c.k.ideal * c.r.spacing;
      if (!c.k.melee && !c.los(e)) g.keep = 5;                 // walk round until there is a shot
      if (!c.k.melee && hpFrac(t) < .25f && c.adv > .5f) g.keep *= .75f;
      if (c.me.kit == NYX && c.ed[e] < 14 && c.sk.discipline > .4f) { g.at = t.mv.pos - dirFromYawPitch(t.mv.yaw, 0) * 1.6f; g.keep = .8f; }
      if (c.k.pusher && unit8(m.ringLove) > .3f) {             // stand on the inside so the push goes out
        Vec3 out; float d; bool armed = c.me.kit == SERAPH ? ready(c, SLOT_2) : true;
        if (armed && c.ed[e] < 13 && nearestVoid(c.w, t.mv.pos, 6.5f, out, d)) {
          Vec3 in = t.mv.pos - out * (c.k.melee ? g.keep : 4.2f); if (!isVoid(c.w, in)) { g.at = in; g.keep = 0; }
        }
      }
      return g;
    }
    case MODE_SIEGE: for (int n = 0; n < 3; n++) {
        const Structure& x = s.structures[(1 - c.team) * 3 + n]; if (!x.alive) continue;
        g.at = x.pos; g.keep = c.k.melee ? 3.6f : std::min(c.k.ab[0].range * .85f + 1, c.k.ideal + 4); g.combat = true; return g;
      } break;
    case MODE_FARM: {
      float best = 99;
      for (const Minion& mn : s.minions) if (mn.alive && mn.team != c.team && (m.dive || c.lane(mn.pos) < m.anchor + 8)) { float d = distXZ(mn.pos, c.pos); if (d < best) { best = d; g.at = mn.pos; } }
      if (best < 99) { g.keep = c.k.melee ? 1.8f : c.k.ideal * .8f; g.combat = true; return g; }
      break;
    }
    case MODE_HOME: g.at = {-80 * c.f, c.pos.y, (c.i % TEAM_SIZE - 2) * 1.5f}; return g;
    case MODE_RELIC: g.at = s.pickups[m.relic % MAX_PICKUPS].pos; return g;
    case MODE_TITAN: g.at = s.titan.pos; g.keep = c.k.melee ? 4.2f : std::max(8.f, c.k.ideal); g.combat = true; return g;
    default: break;
  }
  return formation(c);
}

void refreshPath(Ctx& c, Vec3 to) {
  Vec3 out, d = flat(to - c.pos); float ahead = d.x * c.f;
  bool ok = std::fabs(ahead) <= 14 && c.w.pathStep(c.pos, to, out);
  if (!ok) out = c.w.flowDir(ahead > 0 ? c.team : 1 - c.team, c.pos);
  if (len2(out) < .1f) out = normalize(d, {c.f, 0, 0});
  c.m.pathX = out.x; c.m.pathZ = out.z;
  Vec3 edge; float dist; c.m.edgeX = c.m.edgeZ = 0;
  if (nearestVoid(c.w, c.pos, 3.9f, edge, dist)) { float k = dist < 2 ? 120.f : dist < 3 ? 70.f : 25.f; c.m.edgeX = i8(-edge.x * k); c.m.edgeZ = i8(-edge.z * k); if (!c.m.edgeX && !c.m.edgeZ) c.m.edgeX = 1; }
}

/// Marooned: the nearest other ground, with nothing but air (or a pit) between.
bool farShore(const Ctx& c, Vec3 want, Vec3& dir, float& dist) {
  float best = 99;
  for (int n = 0; n < 16; n++) {
    Vec3 q = dirFromYawPitch(n * TAU / 16, 0); bool gap = false;
    for (float d = 1.f; d < 10; d += .8f) {
      float h = c.w.navHeight(c.pos.x + q.x * d, c.pos.z + q.z * d); bool floor = h > c.r.pitY && h < c.pos.y + 1.2f;
      if (!floor) { gap = true; continue; }
      if (!gap) continue;
      float cost = d - dot(q, want) * 3; if (cost < best && landingSafe(c.w, c.pos, q, d + .8f)) { best = cost; dir = q; dist = d + .8f; }
      break;
    }
  }
  return best < 90;
}
/// Launch a movement ability toward a direction, if this kit has one ready.
bool mobility(Ctx& c, Vec3 dir) {
  static const u8 slot[NUM_HERO_KITS] = {SLOT_3, SLOT_1, SLOT_3, SLOT_3, NONE8, SLOT_2, NONE8, SLOT_1, SLOT_2, NONE8};
  u8 k = slot[c.me.kit % NUM_HERO_KITS]; if (k == NONE8 || !ready(c, k)) return false;
  Vec3 aim = c.me.kit == ODESSA ? -dir : dir;                 // her recoil throws her backwards
  c.m.pendSlot = k; c.m.pendFlags = PF_POINT; c.m.pendTgt = ID_NONE; c.m.pendUntil = c.tick + secs(.6f); c.m.pendAt = c.eye + aim * 8;
  return true;
}
/// In a crater: is there a way to walk out, and if not, which side is the lowest? Sets m.trapped and the path.
void checkPit(Ctx& c) {
  Mem& m = c.m; m.trapped = 0;
  if (c.pos.y > c.r.pitY + .3f || isVoid(c.w, c.pos)) return;
  float best = 99; Vec3 dir, exit; bool walk = false; Vec3 want{m.pathX, 0, m.pathZ};
  for (int n = 0; n < 12; n++) {
    Vec3 q = dirFromYawPitch(n * TAU / 12, 0);
    for (float d = 1.6f; d < 9; d += 1.6f) {
      Vec3 p = c.pos + q * d; float h = c.w.navHeight(p.x, p.z); if (h < NO_FLOOR) break;   // no digging toward the rift
      if (h < c.r.pitY + .5f) continue;
      float cost = d + std::max(0.f, h - c.pos.y - 1.5f) * 2 - dot(q, want) * 2;
      if (cost < best) { best = cost; dir = q; exit = {p.x, h, p.z}; }
      break;
    }
  }
  if (best > 90) return;
  Vec3 step; walk = m.stuck < 3 && c.w.navHeight(c.pos.x, c.pos.z) < c.pos.y + 1.5f && c.w.pathStep(c.pos, exit, step);   // the nav grid knows nothing of caves
  if (walk) { m.pathX = step.x; m.pathZ = step.z; } else { m.trapped = 1; m.pathX = dir.x; m.pathZ = dir.z; }
}
/// Leave a crater the hard way: leap with whatever goes up, else cut a ramp, and keep jumping.
void climbOut(Ctx& c, Vec3 dir) {
  Mem& m = c.m; if (m.pendSlot != NONE8 || c.tick < m.nextCast) return;
  struct Tool { u8 slot; float up; };   // up = metres above the eye to aim at, 6 m out
  static const Tool tool[NUM_HERO_KITS][2] = {{{SLOT_3, 0}, {SLOT_1, 0}}, {{SLOT_1, 0}, {NONE8, 0}}, {{SLOT_3, 0}, {SLOT_1, 0}}, {{SLOT_3, 0}, {SLOT_1, 2.2f}}, {{SLOT_3, -9}, {NONE8, 0}},
                                              {{SLOT_ULT, -9}, {NONE8, 0}}, {{SLOT_2, 1.5f}, {NONE8, 0}}, {{SLOT_ULT, 0}, {SLOT_1, 0}}, {{SLOT_2, 0}, {SLOT_1, 0}}, {{SLOT_1, 1.5f}, {NONE8, 0}}};
  for (const Tool& q : tool[c.me.kit % NUM_HERO_KITS]) {
    if (q.slot == NONE8 || !ready(c, q.slot)) continue;
    Vec3 aim = c.me.kit == ODESSA && q.slot == SLOT_3 ? -dir : dir;
    m.pendSlot = q.slot; m.pendTgt = ID_NONE; m.pendFlags = PF_POINT; m.pendUntil = c.tick + secs(.8f); m.pendAt = q.up < -5 ? c.pos + dir * 1.5f : c.eye + aim * 6 + Vec3{0, q.up, 0};
    return;
  }
}
}  // namespace

bool isVoid(const World& w, Vec3 p) { return w.navHeight(p.x, p.z) < NO_FLOOR && w.groundY(p.x, p.z, std::max(p.y, -4.f) + 2) < NO_FLOOR; }
float voidDistance(const World& w, Vec3 p, Vec3 dir, float maxD) {
  for (float d = 1.f; d < maxD; d += 1.1f) if (isVoid(w, p + dir * d)) return d;
  return maxD;
}
bool nearestVoid(const World& w, Vec3 p, float maxD, Vec3& dir, float& dist) {
  for (float d = 1.2f; d <= maxD; d += 1.3f)
    for (int n = 0; n < 8; n++) { Vec3 q = dirFromYawPitch(n * TAU / 8 + PI / 2, 0); if (isVoid(w, p + q * d)) { dir = q; dist = d; return true; } }
  return false;
}
bool landingSafe(const World& w, Vec3 p, Vec3 dir, float dist) {
  for (float o : {-1.4f, 0.f, 1.2f}) { float h = w.navHeight(p.x + dir.x * (dist + o), p.z + dir.z * (dist + o)); if (h < -2.2f || h > p.y + 3 || w.groundY(p.x + dir.x * (dist + o), p.z + dir.z * (dist + o), h + .4f) < h - .8f) return false; }
  return true;
}
bool safeEscape(const Ctx& c, Vec3 want, float dist, Vec3& out) {
  Vec3 d = normalize(flat(want), {-c.f, 0, 0});
  for (float a : {0.f, .5f, -.5f, 1.f, -1.f, 1.5f, -1.5f}) { Vec3 q = turn(d, a); if (landingSafe(c.w, c.pos, q, dist)) { out = q; return true; } }
  return false;
}
float travelOf(int kit, int slot) {
  switch (kit * 8 + slot) {
    case BRAKKA * 8 + SLOT_3: return 12; case NYX * 8 + SLOT_1: return 9; case CINDER9 * 8 + SLOT_3: return 10; case ODESSA * 8 + SLOT_3: return -9;
    case VOLTA * 8 + SLOT_2: return 8; case KITSURA * 8 + SLOT_1: return 7; case PIP * 8 + SLOT_2: return 10; default: return 0;
  }
}
Vec3 retreatDir(const Ctx& c) {
  Vec3 d = c.w.flowDir(1 - c.team, c.pos), away;
  for (int e = 0; e < TEAM_SIZE; e++) if (c.vis[e] && c.ed[e] < 14) away += normalize(flat(c.pos - c.epos[e]), {}) * (1 - c.ed[e] / 14);
  if (len2(d) < .1f) d = {-c.f, 0, 0};
  return normalize(d + away * .55f, d);
}

void senseThreats(Ctx& c) {
  const MatchState& s = c.s; Threat& th = c.threat; const u32 seen = secs(c.sk.reaction); Vec3 sum;
  auto cares = [&](u32 id) { return float(hash32(id * 2654435761u + u32(c.i) * 97u) % 1000u) * .001f < c.sk.dodge; };
  for (int n = 0; n < MAX_ZONES; n++) {
    const Zone& z = s.zones[n]; if (!z.alive || z.team == c.team || c.tick < z.bornTick + seen) continue;
    float r = z.radius; bool big = z.slot == SLOT_ULT;
    if (z.kit < NUM_HERO_KITS) {
      if ((z.kit == THORNE && z.slot != SLOT_1) || (z.kit == BRAKKA && z.slot == SLOT_2) || (z.kit == PIP && z.slot == SLOT_3) || (z.kit == GRIMSHAW && z.slot == SLOT_3)) continue;   // harmless to stand in
      if (big) r = std::max(r, kKit[z.kit].ab[SLOT_ULT].radius);                                      // a small fuse with a large promise
    }
    if (distXZ(z.pos, c.pos) > r + z.length + 8 || !cares(z.serial * 64u + u32(n))) continue;
    Hazard h{z.pos, normalize(flat(z.dir), {1, 0, 0}), z.length, r + .5f};
    if (c.hazards < 8) c.haz[c.hazards++] = h;
    if (!inHazard(h, c.pos + flat(c.me.mv.vel) * .15f, .5f)) continue;
    Vec3 d = flat(c.pos - z.pos); if (z.length > 0) d = d - h.dir * clamp(dot(d, h.dir), 0.f, z.length);
    sum += normalize(d, dirFromYawPitch(c.i * 1.3f, 0)); th.any = true; th.big |= big; th.eta = std::min(th.eta, .5f);
  }
  for (int n = 0; n < MAX_PROJECTILES; n++) {
    const Projectile& p = s.projectiles[n]; if (!p.alive || p.team == c.team || c.tick < p.bornTick + seen) continue;
    Vec3 rel = c.pos + Vec3{0, 1, 0} - p.pos; float v2 = p.vel.x * p.vel.x + p.vel.z * p.vel.z; if (v2 < 1 || lengthSq(rel) > 28 * 28) continue;
    float eta = (rel.x * p.vel.x + rel.z * p.vel.z) / v2; if (eta < 0 || eta > .85f) continue;
    if (p.gravity > 0) {   // lobbed: what matters is where it lands
      float vy = p.vel.y, drop = p.pos.y - c.pos.y, disc = vy * vy + 2 * p.gravity * std::max(0.f, drop); eta = (vy + std::sqrt(disc)) / p.gravity; if (eta > 1.3f) continue;
    }
    Vec3 miss = flat(rel - p.vel * eta); float r = std::max(p.radius + .7f, p.carve + .8f) + .3f;
    if (len2(miss) > r) continue;
    th.incoming++; th.eta = std::min(th.eta, eta);
    if (!cares(p.serial * 256u + u32(n))) continue;
    Vec3 side = normalize(Vec3{-p.vel.z, 0, p.vel.x}); if (dot(side, miss) < 0 || (len2(miss) < .15f && c.m.side < 0)) side = -side;
    sum += p.gravity > 0 ? normalize(miss, side) : side; th.any = true; th.big |= p.carve > 2.5f || p.slot == SLOT_ULT;
  }
  if (th.any) { th.away = normalize(flat(sum), {}); if (len2(th.away) < .1f) th.any = false; }
}

void steer(Ctx& c, InputCmd& cmd) {
  Mem& m = c.m; const MatchState& s = c.s; const u32 t = c.tick; const MoveState& mv = c.me.mv;
  Vec3 want, dash; bool jump = false, urgent = false, travel = false;
  if (hasStatus(c.me, ST_ROOT, t) || hasStatus(c.me, ST_AIRBORNE, t)) { m.wantTicks = 0; return; }
  if (sundering(s) && t >= s.sunderStart + SUNDER_WARN) {     // floating while the world is remade: drift to the spine
    want = {0, 0, clamp(-c.pos.z * .25f, -1.f, 1.f)}; cmd.moveZ = want.z; m.wantTicks = 0; m.stuck = 0; m.hopUntil = 0; return;
  }

  // Airborne over nothing: everything else can wait.
  if (!mv.grounded) {
    auto floorAt = [&](Vec3 p) { return c.w.groundY(p.x, p.z, c.pos.y + .5f) > -6; };
    Vec3 to = c.pos + flat(mv.vel) * .3f; bool under = floorAt(c.pos), ahead = floorAt(to);
    if (t < m.hopUntil && c.pos.y > -6) { cmd.moveX = m.hopX; cmd.moveZ = m.hopZ; if (mv.vel.y < (m.stuck >= 3 ? 1.f : -3.f) && !under && !ahead) cmd.buttons |= dashReady(c) ? BTN_DASH : BTN_JUMP; return; }
    if (!under || !ahead) {
      Vec3 d; float dist;
      if (nearestGround(c, c.pos, d, dist)) {
        cmd.moveX = d.x; cmd.moveZ = d.z;
        if (!under && mv.vel.y < 1) {
          if (!mv.jumps && mv.coyoteTick && t <= mv.coyoteTick + secs(.3f)) {
            cmd.buttons |= BTN_JUMP;
            m.hopX = d.x; m.hopZ = d.z; m.hopUntil = t + secs(.45f);
            return;
          }
          cmd.buttons |= BTN_JUMP;
          if (mv.vel.y < -2.5f && dashReady(c)) cmd.buttons |= BTN_DASH;
          else if (m.pendSlot == NONE8 && mv.vel.y < -2) mobility(c, d);
        }
        return;
      }
    }
  } else if (t < m.hopUntil && m.stuck >= 3) {   // taking off for the far shore
    cmd.moveX = m.hopX; cmd.moveZ = m.hopZ; if (m.hopUntil - t < secs(1.15f)) cmd.buttons |= BTN_JUMP; return;
  } else m.hopUntil = 0;

  Goal g = goalFor(c); Vec3 to = flat(g.at - c.pos); float d = len2(to), side = 0;
  if (m.trapped ? (t + u32(c.i)) % TICK_HZ == 0 : (t + u32(c.i)) % PATH_TICKS == 0 || (m.pathX == 0 && m.pathZ == 0)) {
    refreshPath(c, g.at);
    if (c.pos.y < c.r.pitY + .3f) checkPit(c); else m.trapped = 0;
  } else if (m.trapped && c.pos.y > c.r.pitY + 1) m.trapped = 0;
  Vec3 path{m.pathX, 0, m.pathZ}, straight = d > .01f ? to / d : Vec3{};

  if (t >= m.strafeUntil) {   // irregular direction changes; better players change more often and less predictably
    float hold = lerp(1.5f, .55f, c.sk.strafe); m.strafeUntil = t + secs(hold * c.rng.range(.55f, 1.6f)); m.strafe = -m.strafe * c.rng.range(.6f, 1.f);
    if (std::fabs(m.strafe) < .5f) m.strafe = m.strafe < 0 ? -1.f : 1.f;
    if (m.mode == MODE_FIGHT && mv.grounded && c.rng.f() < .22f * c.sk.strafe && !m.edgeX && !m.edgeZ) jump = true;
  }

  float nearest = 99; int near = -1; for (int e = 0; e < TEAM_SIZE; e++) if (c.vis[e] && c.ed[e] < nearest) { nearest = c.ed[e]; near = e; }
  if (m.mode == MODE_RETREAT && !g.regroup) {
    want = retreatDir(c); urgent = true; travel = true;
    if (nearest < 20) want = want + Vec3{-want.z, 0, want.x} * (m.strafe * .35f * c.sk.strafe);   // weave
    if (nearest < 9 && dashReady(c) && c.me.lastHitTick && t - c.me.lastHitTick < secs(1)) dash = want;
  } else {
    float gap = d - g.keep;
    if (d > g.keep + (g.combat ? 3.5f : 1.4f)) { want = path; travel = urgent = true; }
    else {
      float slack = c.k.melee ? .35f : .9f, r = clamp((std::fabs(gap) - slack) / 1.5f, 0.f, 1.f) * (gap < 0 ? -1.f : 1.f);
      want = straight * r;
    }
    bool dueling = m.mode == MODE_FIGHT || (near >= 0 && nearest < c.k.ab[0].range * 1.25f + 4);
    if (dueling && near >= 0) {
      Vec3 ref = m.mode == MODE_FIGHT && isHero(m.target) ? flat(c.epos[m.target - c.foe0] - c.pos) : flat(c.epos[near] - c.pos);
      ref = normalize(ref, {c.f, 0, 0}); side = m.strafe * lerp(.25f, 1.f, c.sk.strafe) * (c.k.melee ? .4f : .85f) * (travel ? .3f : 1.f);
      want += Vec3{-ref.z, 0, ref.x} * side;
      // Kite: anyone closer than I like, not just my target, pushes me back.
      if (!c.k.melee && nearest < c.k.ideal * .62f * c.r.spacing) want += normalize(flat(c.pos - c.epos[near]), {-c.f, 0, 0}) * (1.3f * c.sk.judgement);
    }
    if (m.mode == MODE_FIGHT && isHero(m.target) && c.k.melee) {
      float td = c.ed[m.target - c.foe0];
      if (td > 5 && td < 10.5f && m.stance == STANCE_ENGAGE && c.hpF > .45f && dashReady(c) && unit8(m.aggression) > .25f) dash = flat(c.epos[m.target - c.foe0] - c.pos);
    }
  }

  // Tower leash.
  if (!m.dive && m.mode != MODE_RETREAT) for (int n = 0; n < 3; n++) {
    const Structure& x = s.structures[(1 - c.team) * 3 + n]; if (!x.alive) continue;
    float in = c.r.towerRange + .5f - distXZ(x.pos, c.pos);
    if (in > 0 && c.sk.judgement > .4f) { Vec3 out = normalize(flat(c.pos - x.pos), {-c.f, 0, 0}); float fwd = dot(want, out); if (fwd < 0) want = want - out * fwd; want += out * std::min(1.f, in * .4f); }
    break;
  }
  for (int a = 0; a < TEAM_SIZE; a++) {   // elbow room, so one crater does not take the whole team
    const Hero& h = s.heroes[c.ally0 + a]; if (c.ally0 + a == c.i || !h.alive) continue;
    Vec3 o = flat(c.pos - h.mv.pos); float l = len2(o); if (l < 2.6f) want += normalize(o, dirFromYawPitch(c.i * 1.1f, 0)) * (.7f * (1 - l / 2.6f));
  }
  if (m.mode != MODE_RELIC && m.mode != MODE_HOME) want += Vec3{m.edgeX * .01f, 0, m.edgeZ * .01f} * (travel && !g.combat ? .35f : .5f + .5f * c.sk.judgement);
  if (c.threat.any) {
    want = c.threat.away * 1.3f + want * .35f; urgent = true;
    if ((c.threat.big || c.threat.eta < .4f) && dashReady(c) && (c.threat.big || c.hpF < .7f)) dash = c.threat.away;
  }

  // Cover and the underside of a bridge can share an XZ column. Commit
  // to an actual landing on the lane instead of steering back onto the
  // same block when the coarse flow field becomes valid for one tick.
  if (mv.grounded && (c.pos.y > 1 || m.stuck >= 2) && c.w.navHeight(c.pos.x, c.pos.z) < NO_FLOOR) {
    Vec3 inward{0, 0, c.pos.z > 0 ? -1.f : 1.f};
    for (float angle : {0.f, .6f, -.6f, 1.2f, -1.2f, 2.f, -2.f, PI}) {
      auto toward = turn(inward, angle);
      for (float distance : {4.f, 6.f, 8.f}) {
        auto q = c.pos + toward * distance;
        float y = c.w.groundY(q.x, q.z, 4);
        if (y < -1.5f || y > 1 || c.w.navHeight(q.x, q.z) < -1.5f) continue;
        cmd.moveX = m.hopX = toward.x;
        cmd.moveZ = m.hopZ = toward.z;
        cmd.buttons |= BTN_JUMP;
        m.hopUntil = t + secs(.85f);
        return;
      }
    }
  }
  if (m.trapped) { want = path; jump = t % 10 == 0; urgent = travel = true; dash = {}; if (nearest > 9 || t % 90 < 45) climbOut(c, path); }

  // Unstick: hop, then sidestep and shoot, then burn a movement skill.
  if (t - m.stuckTick >= TICK_HZ) {
    float moved = std::hypot(c.pos.x - m.stuckX, c.pos.z - m.stuckZ);
    if (m.wantTicks > 20 && moved < 1) m.stuck = u8(std::min(m.stuck + 1, 8)); else if (moved > 2.5f || !m.wantTicks) m.stuck = 0;
    m.stuckTick = t; m.stuckX = c.pos.x; m.stuckZ = c.pos.z; m.wantTicks = 0;
    if (m.stuck >= 2) m.side = -m.side;
    Vec3 shore; float far;
    if (m.stuck >= 3 && mv.grounded && !m.trapped && farShore(c, path, shore, far)) {   // running jump, dash at the top
      if (far > 6.5f || !dashReady(c)) mobility(c, shore);
      if (m.pendSlot == NONE8 && far < (dashReady(c) ? 8.5f : 4.2f)) { m.hopUntil = t + secs(1.3f); m.hopX = shore.x; m.hopZ = shore.z; }
    } else if (m.stuck == 4 || m.stuck == 7) { Vec3 e; if (safeEscape(c, path, 7, e) && !mobility(c, e)) dash = e; }
  }
  if (m.stuck) { jump |= t % 12 == 0; if (m.stuck >= 2) want = turn(normalize(want, path), (m.stuck >= 5 ? 2.1f : 1.1f) * m.side); }

  Vec3 dir = want; bool run = false;
  if (!m.trapped) dir = safeDir(c, want, urgent, jump, run);
  else if (mv.grounded) for (float a : {0.f, .6f, -.6f, 1.2f, -1.2f, 2.2f, -2.2f, PI}) {   // down here only the open rift matters
    dir = turn(want, a); Vec3 p = c.pos + dir * .8f, q = c.pos + dir * 1.5f; if (c.w.groundY(p.x, p.z, c.pos.y + 1.8f) > NO_FLOOR && c.w.groundY(q.x, q.z, c.pos.y + 1.8f) > NO_FLOOR) break;
  }
  float l = len2(dir); if (l > 1) dir = dir / l;
  // Legs have weight: ease into a new direction, quicker when it matters.
  if (!m.trapped && !run) dir = lerp(Vec3{m.moveX, 0, m.moveZ}, dir, c.threat.any ? .8f : m.edgeX || m.edgeZ ? .5f : .3f);
  // Brake if momentum is about to carry us off an edge the wish itself would not cross.
  if (mv.grounded && !jump && !run) {
    Vec3 slide = c.pos + flat(mv.vel) * .28f;
    if ((m.edgeX || m.edgeZ) && c.w.groundY(slide.x, slide.z, c.pos.y + 1.2f) < std::min(c.r.pitY, c.pos.y - 1.5f) && dot(dir, flat(mv.vel)) > 0) { Vec3 b = normalize(flat(mv.vel), {}); dir = dir - b * (dot(dir, b) + .8f); }
  }
  m.moveX = dir.x; m.moveZ = dir.z;
  cmd.moveX = dir.x; cmd.moveZ = dir.z;
  if (len2(dash) > .1f && mv.grounded) {
    Vec3 q = normalize(flat(dash));
    if (landingSafe(c.w, c.pos, q, c.r.dashDist)) { cmd.moveX = q.x; cmd.moveZ = q.z; cmd.buttons |= BTN_DASH; }
  }
  if (jump && mv.grounded) cmd.buttons |= BTN_JUMP;
  if (travel && len2(want) > .3f) m.wantTicks++;
}
}  // namespace sg::bot
