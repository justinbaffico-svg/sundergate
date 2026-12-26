#pragma once
#include "sim/sim.h"
#include "sim/augments.h"
namespace sg {
inline Vec3 up(float y) { return {0, y, 0}; }
inline Vec3 flat(Vec3 v) { return {v.x, 0, v.z}; }
inline Vec3 heading(Vec3 v) { return normalize(flat(v), {1, 0, 0}); }
inline bool active(const Hero& h, u8 type, u32 tick) {
  for (auto& st : h.status)
    if (st.type == type && st.until > tick) return true;
  return false;
}
struct Attack {
  EntityId src = ID_NONE;
  u8 kit = KIT_NONE, slot = 0, sub = 0;
};
struct Body {
  Vec3 pos;
  float r = .4f, height = 1.3f;
  Vec3 center() const { return pos + up(height * .55f); }
  float distanceTo(Vec3 p) const { return distance(p, pos + up(clamp(p.y - pos.y, r, height - r))) - r; }
};
struct SimOps {
  Sim& sim;
  MatchState& s;
  World& w;
  Runtime& rt;
  const u32 now;
  explicit SimOps(Sim& a) : sim(a), s(a.s), w(a.world), rt(a.runtime_), now(s.tick) {}
  Attack from(EntityId i, u8 slot = 0, u8 sub = 0) const {
    return {i, isHero(i) ? s.heroes[i].kit : u8(KIT_NONE), slot, sub};
  }
  u8 team(EntityId i) const;
  bool alive(EntityId i) const;
  Body body(EntityId i) const;
  bool visible(EntityId i) const {
    return alive(i) &&
           (!isHero(i) || (!active(s.heroes[i], ST_INVISIBLE, now) && !active(s.heroes[i], ST_UNTARGETABLE, now)));
  }
  template <class F> void each(F f) const {
    for (int i = 0; i < MAX_HEROES; i++)
      if (s.heroes[i].alive && !active(s.heroes[i], ST_UNTARGETABLE, now)) f(heroId(i));
    for (int i = 0; i < MAX_MINIONS; i++)
      if (s.minions[i].alive) f(minionId(i));
    for (int i = 0; i < MAX_STRUCTURES; i++)
      if (s.structures[i].alive) f(structureId(i));
    if (s.titan.alive) f(ID_TITAN);
    for (int i = 0; i < MAX_ZONES; i++)
      if (s.zones[i].alive && s.zones[i].hp > 0) f(EntityId(ID_TURRET + i));
  }
  template <class F> void area(Attack a, Vec3 p, float radius, F f) const {
    auto t = team(a.src);
    each([&](EntityId j) {
      if (team(j) != t && body(j).distanceTo(p) <= radius) f(j);
    });
  }
  void event(u8 type, Attack a = {}, Vec3 p = {}, float value = 0, EntityId dst = ID_NONE, Vec3 dir = {},
             Vec3 end = {}) {
    sim.emit({type, a.kit, a.slot, a.sub, team(a.src), a.src, dst, p, end, dir, value});
  }
  void beam(Attack a, Vec3 p, Vec3 end, EntityId dst = ID_NONE) {
    event(EV_BEAM, a, p, distance(p, end), dst, normalize(end - p), end);
  }
  void status(Attack a, EntityId j, u8 type, float seconds, float mag = 1);
  void heal(Attack a, EntityId j, float amount);
  void shield(Attack a, EntityId j, float amount, float duration);
  void push(Attack a, EntityId j, Vec3 velocity, float stun = 0);
  bool damage(Attack a, EntityId j, float amount, bool proc = true, bool melee = false);
  void die(EntityId i, Attack killer, bool ring);
  void xp(EntityId i, float amount);
  void reward(u8 t, Vec3 p, float amount);
  void offer(EntityId i, u16 pressed);
  void carve(Attack a, Vec3 pos, float radius, Vec3 dir = {0, 1, 0});
  void blast(Attack a, Vec3 pos, float radius, float damage, float carveRadius = 0, float force = 0,
             bool proc = true);
  void respawn(EntityId i, bool initial = false);
  void heroStep(EntityId i);
  void cast(EntityId i, u8 slot);
  void dashHit(EntityId i, Vec3 start);
  void wall(Attack a, Vec3 pos, Vec3 dir, float width);
  void line(Attack a, Vec3 origin, Vec3 dir, float reach, float width, float amount, float dig = 0);
  void cone(Attack a, Vec3 pos, Vec3 dir, float range, float cosine, float damage);
  void arc(Attack a, Vec3 pos, Vec3 dir);
  EntityId trace(Attack a, Vec3 pos, Vec3 dir, float& reach, float width, const HitSet* skip = nullptr,
                 bool allies = false);
  EntityId nearest(u8 team, Vec3 pos, float range, const HitSet* skip = nullptr, bool los = true) const;
  Projectile* fire(Attack a, Vec3 p, Vec3 velocity, float seconds, float amount, float radius, float dig = 0,
                   EntityId target = ID_NONE, float gravity = 0);
  void missiles();
  void impact(Projectile& q, EntityId victim, Vec3 n);
  Zone* zone(Attack a, Vec3 p, float radius, float seconds, Vec3 dir = {}, EntityId attached = ID_NONE);
  void zones();
  void pulse(Zone& z, int index);
  void wave();
  void minions();
  void towers();
  void titan();
  void timeline();
  void finish(u8 winner);
};
} // namespace sg
