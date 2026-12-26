// Kit brains: when each hero wants each button. Every idea is offered with a utility; the best one above
// Rules::castThreshold (blurred by low discipline) gets cast. Rough scale: .5 fine, .7 good, 1 do it now.
#include "sim/bot_internal.h"
#include <cstring>

namespace sg::bot {
namespace {
struct Brain {
  Ctx& c; Cast& best; const MatchState& s; const u32 t;
  int e = -1; const Hero* T = nullptr; EntityId tid = ID_NONE; float d = 99; bool los = false, fight = false, flee = false, engage = false, siege = false;
  float bias = 0, ultBias = 0, cc = 0; int minions = 0;

  Brain(Ctx& ctx, Cast& b) : c(ctx), best(b), s(ctx.s), t(ctx.tick) {
    const Mem& m = c.m; flee = m.mode == MODE_RETREAT; engage = m.stance == STANCE_ENGAGE || m.stance == STANCE_DEFEND; siege = m.mode == MODE_SIEGE || m.mode == MODE_TITAN;
    if (isHero(m.target) && c.vis[m.target - c.foe0]) {
      e = m.target - c.foe0; T = &c.foe(e); tid = m.target; d = distXZ(c.epos[e], c.pos); los = c.los(e);
      cc = isCcd(*T, t) ? .2f * c.sk.discipline : 0.f;
      bias = (engage ? .08f : -.05f) + (hpFrac(*T) < .3f ? .08f : 0.f);
      if (c.sk.discipline > .5f && hasStatus(*T, ST_PARRY, t)) bias -= .5f;
    }
    fight = T && !flee;
    ultBias = (engage ? .12f : -.22f * c.sk.discipline) + (c.adv > .8f && c.foes <= 1 ? -.3f * c.sk.discipline : 0.f) + (c.hpF < .3f && c.foes ? .15f : 0.f);
    minions = minionsNear(c, c.pos, 16, u8(1 - c.team));
  }

  void offer(int slot, float u, EntityId tgt, Vec3 at, u8 flags) {
    if (slot == SLOT_ULT) u += ultBias;
    if (u > best.u && ready(c, slot)) { best.u = u; best.slot = u8(slot); best.tgt = tgt; best.at = at; best.flags = flags; }
  }
  void atTarget(int slot, float u, bool ground = false) { if (T) offer(slot, u + bias + cc, tid, {}, ground ? PF_GROUND : 0); }
  void atPoint(int slot, float u, Vec3 p, bool ground = true) { offer(slot, u, ID_NONE, p, u8(PF_POINT | (ground ? PF_GROUND : 0))); }
  void now(int slot, float u) { offer(slot, u, ID_NONE, {}, PF_SELF); }
  void go(int slot, float u, Vec3 dir) { atPoint(slot, u, c.eye + dir * 8, false); }

  const AbHint& ab(int slot) const { return c.k.ab[slot]; }
  Vec3 lead(int foe, int slot) const { return leadPoint(c, heroId(c.foe0 + foe), ab(slot), true); }

  /// Best place to drop a circle: centred on whichever enemy has most company.
  int cluster(int slot, float range, float r, Vec3& at, float& worth) const {
    int bn = 0; worth = 0;
    for (int a = 0; a < TEAM_SIZE; a++) {
      if (!c.vis[a] || distXZ(c.epos[a], c.pos) > range) continue;
      Vec3 p = lead(a, slot), sum = p; int n = 1; float w = 1 + (1 - hpFrac(c.foe(a))) * .3f + (isCcd(c.foe(a), t) ? .5f : 0.f);
      for (int b = 0; b < TEAM_SIZE; b++) if (b != a && c.vis[b]) { Vec3 q = lead(b, slot); if (distXZ(p, q) < r * 1.2f) { sum += q; n++; w += 1 + (isCcd(c.foe(b), t) ? .4f : 0.f); } }
      if (w > worth) { worth = w; bn = n; at = sum / float(n); at.y = p.y; }
    }
    return bn;
  }
  int onLine(Vec3 dir, float len, float half) const {
    int n = 0;
    for (int a = 0; a < TEAM_SIZE; a++) if (c.vis[a]) { Vec3 v = c.epos[a] - c.pos; float al = v.x * dir.x + v.z * dir.z, off = std::fabs(v.x * dir.z - v.z * dir.x); n += al > 0 && al < len && off < half; }
    return n;
  }
  int inCone(float len, float cosHalf) const {
    if (!T) return 0;
    Vec3 dir = normalize(Vec3{c.epos[e].x - c.pos.x, 0, c.epos[e].z - c.pos.z}); int n = 0;
    for (int a = 0; a < TEAM_SIZE; a++) if (c.vis[a]) { Vec3 v = c.epos[a] - c.pos; v.y = 0; float l = length(v); n += l < len && dot(v, dir) > cosHalf * l; }
    return n;
  }
  Vec3 dirTo() const { return normalize(Vec3{c.epos[e].x - c.pos.x, 0, c.epos[e].z - c.pos.z}, {c.f, 0, 0}); }
  bool minionInWay(float half) const {
    Vec3 dir = dirTo();
    for (const Minion& mn : s.minions) if (mn.alive && mn.team != c.team) { Vec3 v = mn.pos - c.pos; float al = v.x * dir.x + v.z * dir.z; if (al > 0 && al < d - 1 && std::fabs(v.x * dir.z - v.z * dir.x) < half + .5f) return true; }
    return false;
  }
  /// How good a push from `from` through the enemy would be: 1 when they go over, 0 when they just slide.
  float ringOut(Vec3 from, Vec3 victim, float push) const {
    Vec3 dir = normalize(Vec3{victim.x - from.x, 0, victim.z - from.z}, {0, 0, 1}); float v = voidDistance(c.w, victim, dir, push + 1.2f);
    return v > push ? 0.f : (1 - .4f * v / push) * (.7f + .3f * unit8(c.m.ringLove));
  }
  /// Would digging r metres here open a hole to the rift?
  bool thin(Vec3 p, float r) const { return !c.w.solid(p - Vec3{0, r * 1.05f, 0}) || s.epoch == 3; }
  bool chasing() const { return T && dot(T->mv.vel, dirTo()) > 3.f; }
  /// An ally's trap with enemies in it is an invitation to throw everything there.
  float allyTrap(Vec3& at) const {
    for (const Zone& z : s.zones) {
      if (!z.alive || z.team != c.team || z.dieTick < t + 12) continue;
      bool holds = (z.kit == SERAPH && (z.slot == SLOT_ULT || z.slot == SLOT_3)) || (z.kit == ODESSA && z.slot == SLOT_2) || (z.kit == THORNE && z.slot == SLOT_ULT) || (z.kit == VOLTA && z.slot == SLOT_ULT);
      if (!holds) continue;
      if (int n = foesNear(c, z.pos, std::max(3.f, z.radius))) { at = z.pos; return .25f + .15f * n; }
    }
    return 0;
  }
  /// Our big area ults do not stack usefully on the same spot unless one of them holds people still.
  float crowded(Vec3 p) const {
    for (const Zone& z : s.zones) if (z.alive && z.team == c.team && z.slot == SLOT_ULT && z.kit != SERAPH && distXZ(z.pos, p) < 7) return .3f * c.sk.discipline;
    return 0;
  }
  void bigCircle(int slot, float range, float r, float base, float per) {
    Vec3 at; float w; int n = cluster(slot, range, r, at, w), a = 0; if (!n) return;
    float u = base + per * w - crowded(at); a = n;
    if (thin(at, ab(slot).radius)) u += .15f;
    Vec3 trap; if (float v = allyTrap(trap); v > 0 && distXZ(trap, c.pos) < range) { at = trap; u += v; }
    if (a == 1 && T && hpFrac(*T) < .15f) u -= .3f * c.sk.discipline;   // overkill
    atPoint(slot, u, at);
  }
  void escape(int slot, float dist, float u) { Vec3 q; if (flee && nearestFoe() < 10 && safeEscape(c, retreatDir(c), dist, q)) go(slot, u, c.me.kit == ODESSA ? -q : q); }
  float nearestFoe() const { float n = 99; for (int a = 0; a < TEAM_SIZE; a++) if (c.vis[a]) n = std::min(n, c.ed[a]); return n; }
  /// The friend most in need within reach: low, recently hit, players first.
  const Hero* needy(float range, float below, Vec3* attacker = nullptr) const {
    const Hero* r = nullptr; float bv = 0;
    for (int a = 0; a < TEAM_SIZE; a++) {
      int n = c.ally0 + a; const Hero& h = s.heroes[n]; if (n == c.i || !h.alive || hpFrac(h) > below || distXZ(h.mv.pos, c.pos) > range) continue;
      if (!h.lastHitTick || t - h.lastHitTick > secs(1.5f)) continue;
      int by = isHero(h.lastHitBy) ? h.lastHitBy - c.foe0 : -1;
      if (attacker && (by < 0 || by >= TEAM_SIZE || !c.vis[by])) continue;
      float v = 1 - hpFrac(h) + (h.isBot ? 0.f : .4f); if (v > bv) { bv = v; r = &h; if (attacker) *attacker = c.epos[by]; }
    }
    return r;
  }
  /// Walls: behind me when chased, between a friend and their attacker, or across a fleeing kill.
  void wall(int slot, float range) {
    if (flee) {
      int w = -1; float b = 14; for (int a = 0; a < TEAM_SIZE; a++) if (c.vis[a] && c.ed[a] < b && c.ed[a] > 3.5f) { b = c.ed[a]; w = a; }
      if (w >= 0) { Vec3 v = normalize(c.epos[w] - c.pos); v.y = 0; atPoint(slot, .8f, c.pos + v * std::min(3.f, b * .5f)); }
    }
    Vec3 by; if (const Hero* h = needy(range + 4, .45f, &by)) { float gap = distXZ(by, h->mv.pos); if (gap > 3 && gap < 18) { Vec3 at = lerp(h->mv.pos, by, .45f); if (distXZ(at, c.pos) < range + 2) atPoint(slot, .78f, at); } }
    if (fight && chasing() && hpFrac(*T) < .45f && d > 2.5f && d < range) atPoint(slot, .62f + .1f * c.sk.discipline, c.epos[e] + normalize(Vec3{T->mv.vel.x, 0, T->mv.vel.z}) * 3.2f);
  }

  void brakka() {
    if (fight && d < 13) atTarget(SLOT_1, .55f + .16f * (onLine(dirTo(), 14, 1.8f) - 1), true);
    else if (!flee && minions >= 3) wave(SLOT_1, 12);
    wall(SLOT_2, 7);
    if (fight && d > 4 && d < 11.5f && c.hpF > .3f && landingSafe(c.w, c.pos, dirTo(), std::min(12.f, d + 2))) atTarget(SLOT_3, .62f + (chasing() ? .12f : 0.f) + (engage ? .06f : -.2f));
    escape(SLOT_3, 11, .7f);
    if (!flee) bigCircle(SLOT_ULT, 18, 7, .08f, .27f);
  }
  void nyx() {
    bool kill = T && hpFrac(*T) < .4f, covered = c.friends >= 2 || c.foes <= 1;
    if (fight && d > 2.2f && d < 9 && (covered || kill)) atTarget(SLOT_1, .56f + (kill ? .25f : 0.f) + (engage ? .06f : -.12f));
    escape(SLOT_1, 9, .85f);
    if (fight && d < 11) atTarget(SLOT_2, .52f + .12f * (inCone(12, .8f) - 1));
    else if (!flee && minions >= 3) wave(SLOT_2, 10);
    if (flee && c.foes) now(SLOT_3, .9f);
    if (fight && engage && d > 9 && d < 24) now(SLOT_3, .6f);
    int n = foesNear(c, c.pos, 8.5f);
    if (n) now(SLOT_ULT, .1f + .2f * n + (kill && d < 8 ? .3f : 0.f) + (c.threat.big ? .5f * c.sk.dodge : 0.f));
  }
  void cinder() {
    if (T && d > 5 && d < 23) atTarget(SLOT_1, .52f + .1f * (foesNear(c, c.epos[e], 3.5f) - 1), true);
    else if (minions >= 3) wave(SLOT_1, 20);
    structures(SLOT_1, 22, .56f);
    if (int n = foesNear(c, c.pos, 4.6f)) now(SLOT_2, .5f + .18f * (n - 1) + (flee ? .25f : 0.f));
    if (fight && engage && d > 8 && d < 15 && c.hpF > .4f && landingSafe(c.w, c.pos, dirTo(), 10)) go(SLOT_3, .55f + (hpFrac(*T) < .4f ? .15f : 0.f), dirTo());
    escape(SLOT_3, 10, .85f);
    if (fight && d < 20 && los) atTarget(SLOT_ULT, .08f + .24f * inCone(23, .9f) + cc);
  }
  void odessa() {
    if (T && d < 38) {
      bool snareNext = ready(c, SLOT_2) && d < 17 && !cc;
      atTarget(SLOT_1, .56f + .2f * (onLine(dirTo(), 40, 1.3f) - 1) + (cc > 0 ? .25f : 0.f) - (snareNext ? .2f * c.sk.discipline : 0.f));
    } else if (minions >= 4 && !engage) wave(SLOT_1, 30);
    float close = nearestFoe();
    if (T && d > 4 && d < 19) atTarget(SLOT_2, .6f + (chasing() ? .1f : 0.f), true);
    if (close < 9) for (int a = 0; a < TEAM_SIZE; a++) if (c.vis[a] && c.ed[a] == close) offer(SLOT_2, .72f, heroId(c.foe0 + a), {}, PF_GROUND);
    if (close < 5.2f || flee) for (int a = 0; a < TEAM_SIZE; a++) if (c.vis[a] && c.ed[a] == close && close < 9) {
      Vec3 q; if (safeEscape(c, c.pos - c.epos[a], 9, q)) go(SLOT_3, .8f, -q);   // she flies opposite to the shot
    }
    bigCircle(SLOT_ULT, 44, 5, .08f, .27f);
  }
  void thorne() {
    if (T && d < 15) atTarget(SLOT_1, .55f + .12f * (onLine(dirTo(), 16, 1.6f) - 1) + (chasing() ? .1f : 0.f), true);
    if (Vec3 by; needy(16, .7f, &by) && distXZ(by, c.pos) < 15) atPoint(SLOT_1, .7f, by);
    // Bloom where it mends the most.
    float bv = 0, all = 0; Vec3 bp; bool hot = c.foes > 0;
    for (int a = 0; a < TEAM_SIZE; a++) {
      const Hero& h = s.heroes[c.ally0 + a]; if (!h.alive || distXZ(h.mv.pos, c.pos) > 17) continue;
      if (distXZ(h.mv.pos, c.pos) < 12) all += 1 - hpFrac(h);
      float v = 0; for (int b = 0; b < TEAM_SIZE; b++) { const Hero& o = s.heroes[c.ally0 + b]; if (o.alive && distXZ(o.mv.pos, h.mv.pos) < 4.5f) v += (1 - hpFrac(o)) * (o.isBot ? 1.f : 1.3f); }
      if (v > bv) { bv = v; bp = h.mv.pos + Vec3{h.mv.vel.x, 0, h.mv.vel.z} * .3f; }
    }
    if (bv > .3f) atPoint(SLOT_2, .3f + bv * .6f, bp);
    // Someone is falling: grow ground under them.
    for (int a = 0; a < TEAM_SIZE; a++) {
      const Hero& h = s.heroes[c.ally0 + a]; if (!h.alive || h.mv.grounded || h.mv.vel.y > -3 || h.mv.pos.y < -9 || distXZ(h.mv.pos, c.pos) > 17) continue;
      if (isVoid(c.w, h.mv.pos)) atPoint(SLOT_3, 1.2f * std::max(.5f, c.sk.dodge), h.mv.pos + h.mv.vel * .25f - Vec3{0, 1.5f, 0});
    }
    wall(SLOT_3, 14);
    now(SLOT_ULT, .28f * foesNear(c, c.pos, 11) * (hot ? 1.f : 0.f) * .6f + all * .42f - (hot ? 0.f : .5f));
  }
  void volta() {
    if (T && d < 18) atTarget(SLOT_1, .54f + .12f * (foesNear(c, c.epos[e], 4) - 1));
    else if (minions >= 3) wave(SLOT_1, 16);
    escape(SLOT_2, 8, .9f);
    if (fight && nearestFoe() < 4 && c.hpF < .6f) { Vec3 q; if (safeEscape(c, retreatDir(c), 8, q)) go(SLOT_2, .75f, q); }
    if (fight && engage && hpFrac(*T) < .3f && d > 14 && d < 24 && landingSafe(c.w, c.pos, dirTo(), 8)) go(SLOT_2, .6f, dirTo());
    if (c.foes || siege) {   // overcharge whoever is doing the hurting
      const Hero* who = nullptr; int wi = 0; float bv = .5f;
      for (int a = 0; a < TEAM_SIZE; a++) {
        int n = c.ally0 + a; const Hero& h = s.heroes[n]; if (n == c.i || !h.alive || distXZ(h.mv.pos, c.pos) > 17 || hpFrac(h) < .3f || !foesNear(c, h.mv.pos, 14)) continue;
        float v = (h.kit == ODESSA || h.kit == KITSURA || h.kit == CINDER9 || h.kit == NYX ? .8f : .55f) + (h.isBot ? 0.f : .4f); if (v > bv) { bv = v; who = &h; wi = n; }
      }
      if (who) offer(SLOT_3, engage ? .66f : .5f, heroId(wi), {}, 0); else now(SLOT_3, flee ? .7f : .55f);
    }
    bigCircle(SLOT_ULT, 15, 9, .02f, .28f);
  }
  void grimshaw() {
    bool backup = c.friends >= 2 || c.foes <= 1;
    if (fight && los && d > 4 && d < 17 && !minionInWay(ab(SLOT_1).radius)) atTarget(SLOT_1, .58f + kKit[T->kit % NUM_HERO_KITS].squish * .18f + (backup ? .05f : -.25f * c.sk.discipline));
    if (T && d < 20) atTarget(SLOT_2, .52f + .12f * (inCone(20, .92f) - 1) + (d < 6 ? .12f : 0.f));
    else if (minions >= 3) wave(SLOT_2, 18);
    structures(SLOT_2, 20, .55f);
    if (c.hpF < .6f) now(SLOT_3, .42f + (.6f - c.hpF) * 1.3f + (c.foes ? .08f : -.1f));
    if (fight && d < 34) { int n = onLine(dirTo(), 38, 4); atTarget(SLOT_ULT, .02f + .22f * n + (d < 14 ? .5f * ringOut(c.pos, c.epos[e], 8) : 0.f)); }
  }
  void kitsura() {
    float tails = saturate(c.me.passive / 9); bool covered = c.friends >= 2 || c.foes <= 1;
    if (fight && d > 1.5f && d < 7.6f && landingSafe(c.w, c.pos, dirTo(), 7)) atTarget(SLOT_1, .58f + (hpFrac(*T) < .35f ? .15f : 0.f) + (covered ? 0.f : -.12f));
    escape(SLOT_1, 7, .8f);
    int melee = 0; for (int a = 0; a < TEAM_SIZE; a++) if (c.vis[a] && c.ed[a] < 3.6f && kKit[c.foe(a).kit % NUM_HERO_KITS].melee && c.foe(a).anim >= AN_BASIC_A && c.foe(a).anim <= AN_BASIC_C && t - c.foe(a).animTick >= secs(c.sk.reaction) / 2) melee++;
    float guard = c.threat.incoming * .33f + melee * .4f + (c.threat.big && c.threat.eta < .7f ? .4f : 0.f);
    if (guard > 0) now(SLOT_2, (.25f + guard) * lerp(.5f, 1.f, c.sk.dodge));
    if (T && d < 18) atTarget(SLOT_3, .55f + (flee ? .1f : 0.f));
    else if (!flee && minions >= 3) wave(SLOT_3, 16);
    if (fight && d < 9) atTarget(SLOT_ULT, .02f + .22f * inCone(10, .75f) + .28f * tails + (hpFrac(*T) < .4f ? .15f : 0.f));
  }
  void pip() {
    Vec3 trap; float v = allyTrap(trap);
    if (T && d > 3 && d < 19) atTarget(SLOT_1, .55f + .1f * (foesNear(c, c.epos[e], 4) - 1) + (T && thin(c.epos[e], 2.5f) ? .1f : 0.f), true);
    else if (minions >= 3) wave(SLOT_1, 18);
    structures(SLOT_1, 19, .58f);
    escape(SLOT_2, 10, .9f);
    if (nearestFoe() < 4.5f && !flee) { Vec3 q; if (safeEscape(c, retreatDir(c), 10, q)) go(SLOT_2, .72f, q); }
    if ((T && d < 20) || siege) { Vec3 dir = T ? dirTo() : Vec3{c.f, 0, 0}; if (!isVoid(c.w, c.pos + dir * 3)) atPoint(SLOT_3, .6f, c.pos + dir * 3); }
    if (v > 0 && distXZ(trap, c.pos) > 9 && distXZ(trap, c.pos) < 30) atPoint(SLOT_ULT, .6f + v, trap);
    if (!T || d > 10) bigCircle(SLOT_ULT, 28, 8, .0f, .26f);
    structures(SLOT_ULT, 28, .5f);
  }
  void seraph() {
    if (T && d < 20) atTarget(SLOT_1, .54f + .14f * (foesNear(c, c.epos[e], 4.5f) - 1));
    else if (minions >= 3) wave(SLOT_1, 18);
    // Repulse: over the edge if at all possible, otherwise get them off me.
    for (int a = 0; a < TEAM_SIZE; a++) {
      if (!c.vis[a] || c.ed[a] > 6 || c.foe(a).kit == SERAPH) continue;
      float ro = ringOut(c.pos, c.epos[a], 7);
      float u = ro > 0 ? .5f + .6f * ro * c.sk.judgement : c.ed[a] < 4 ? (kKit[c.foe(a).kit % NUM_HERO_KITS].melee ? .6f : .45f) + (flee ? .25f : 0.f) - .12f * unit8(c.m.patience) : 0.f;
      if (u > 0) offer(SLOT_2, u, heroId(c.foe0 + a), {}, 0);
    }
    if (T && d < 17) atTarget(SLOT_3, .55f + (T->castUntil > t + secs(c.sk.reaction) && T->castSlot == SLOT_ULT ? .35f : 0.f) + (chasing() ? .08f : 0.f), true);
    bigCircle(SLOT_ULT, 21, 9, .04f, .27f);
  }

  void wave(int slot, float range) {   // clear minions with cheap buttons, never hold a fight's tools for them
    if (engage && c.foes) return;
    const Minion* b = nullptr; int bn = 2;
    for (const Minion& mn : s.minions) if (mn.alive && mn.team != c.team && distXZ(mn.pos, c.pos) < range) { int n = minionsNear(c, mn.pos, 3.5f, mn.team); if (n > bn) { bn = n; b = &mn; } }
    if (b) atPoint(slot, .48f + .04f * bn, b->pos);
  }
  void structures(int slot, float range, float u) {
    for (int n = 0; n < 3; n++) { const Structure& x = s.structures[(1 - c.team) * 3 + n]; if (x.alive && x.vulnerable && c.m.mode == MODE_SIEGE && distXZ(x.pos, c.pos) < range) atPoint(slot, u, x.pos + normalize(c.pos - x.pos) * 2); }
    if (s.titan.alive && s.titan.team != c.team && c.m.mode == MODE_TITAN && distXZ(s.titan.pos, c.pos) < range) atPoint(slot, u + (s.titan.hp < s.titan.maxHp * .15f ? .3f : 0.f), s.titan.pos);
  }
};

bool has(const char* text, const char* word) {   // case-insensitive find
  size_t n = std::strlen(word);
  for (; *text; text++) { size_t k = 0; while (k < n && text[k] && (text[k] | 32) == word[k]) k++; if (k == n) return true; }
  return false;
}
}  // namespace

void considerAbilities(Ctx& c, Cast& best) {
  Brain b(c, best);
  switch (c.me.kit) {
    case BRAKKA: b.brakka(); break; case NYX: b.nyx(); break; case CINDER9: b.cinder(); break; case ODESSA: b.odessa(); break;
    case THORNE: b.thorne(); break; case VOLTA: b.volta(); break; case GRIMSHAW: b.grimshaw(); break; case KITSURA: b.kitsura(); break;
    case PIP: b.pip(); break; case SERAPH: b.seraph(); break; default: break;
  }
}

bool recastNow(const Ctx& c, int& slot) {
  if (c.me.kit != SERAPH) return false;
  slot = SLOT_1;
  auto good = [&](Vec3 p, u32 born, u32 die) {
    if (c.tick < born + secs(.35f)) return false;
    int in = foesNear(c, p, 2.6f), about = foesNear(c, p, 6);
    return in > 0 && (in >= about || die < c.tick + 6 || c.sk.discipline < .5f);   // wait for the pull to gather the rest
  };
  for (const Projectile& p : c.s.projectiles) if (p.alive && p.owner == heroId(c.i) && p.kit == SERAPH && p.slot == SLOT_1 && good(p.pos, p.bornTick, p.dieTick)) return true;
  for (const Zone& z : c.s.zones) if (z.alive && z.owner == heroId(c.i) && z.kit == SERAPH && z.slot == SLOT_1 && good(z.pos, z.bornTick, z.dieTick)) return true;
  return false;
}

int pickAugment(const Hero& h) {
  struct Word { const char* w; float tank, melee, ranged, support; };
  static const Word words[] = {
      {"health", 1.0f, .5f, .3f, .5f}, {"armor", 1.0f, .5f, .2f, .3f}, {"armour", 1.0f, .5f, .2f, .3f}, {"shield", .8f, .5f, .4f, .6f}, {"knock", .7f, .3f, .3f, .1f},
      {"attack speed", .2f, .9f, .9f, .1f}, {"basic", .2f, .8f, .8f, .1f}, {"power", .3f, .8f, 1.f, .5f}, {"damage", .4f, .8f, .9f, .3f}, {"crit", .1f, .7f, .8f, 0.f},
      {"cooldown", .6f, .7f, .7f, 1.f}, {"heal", .5f, .4f, .2f, 1.1f}, {"lifesteal", .5f, .9f, .4f, .1f}, {"range", 0.f, .1f, .8f, .5f}, {"radius", .5f, .4f, .8f, .7f},
      {"dash", .4f, .7f, .5f, .3f}, {"speed", .3f, .5f, .4f, .4f}, {"crater", .7f, .3f, .6f, .1f}, {"carve", .7f, .3f, .6f, .1f}, {"minion", .2f, .2f, .3f, .2f}, {"ally", .3f, .1f, .1f, 1.f}, {"allies", .3f, .1f, .1f, 1.f}};
  bool tank = h.kit == BRAKKA || h.kit == GRIMSHAW || h.kit == CINDER9, support = h.kit == THORNE, melee = h.kit == NYX || h.kit == KITSURA;
  auto weigh = [&](float t, float m, float r, float s) { return tank ? t : support ? s : melee ? m : r; };
  int best = 0; float bv = -1;
  for (int n = 0; n < 3; n++) {
    int id = h.offer[n]; if (id >= augmentCount()) continue;
    const AugmentDef& a = augmentDef(id); float v = .8f * a.rarity + float(hash32(u32(id) * 77 + h.kit) % 100) * .002f, words_ = 0;
    for (const Word& w : words) if (has(a.name, w.w) || has(a.desc, w.w)) words_ = std::max(words_, weigh(w.tank, w.melee, w.ranged, w.support)) + .1f * weigh(w.tank, w.melee, w.ranged, w.support);
    v += words_;
    for (int k = 0; k < kAugCount; k++) if (!std::strcmp(kAug[k].id, a.id)) v += weigh(kAug[k].tank, kAug[k].melee, kAug[k].ranged, kAug[k].support);
    for (int k = 0; k < h.augmentCount && k < MAX_AUGMENTS; k++) if (h.augments[k] == id) v -= .5f;   // variety over stacking
    if (v > bv) { bv = v; best = n; }
  }
  return best;
}
}  // namespace sg::bot
