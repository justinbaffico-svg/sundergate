// Team judgement. teamPlan() reads only shared state on shared ticks, so five bots reach one decision without talking.
#include "sim/bot_internal.h"

namespace sg::bot {
namespace {
float power(const MatchState& s, const Hero& h) {
  float v = (.35f + .65f * hpFrac(h)) * (1 + .06f * h.level) + .15f * saturate(h.shield / std::max(1.f, h.maxHp));
  if (isCcd(h, s.tick)) v *= .7f;
  return v;
}
const Structure* front(const MatchState& s, u8 team) {
  for (int i = 0; i < 3; i++) { const Structure& x = s.structures[team * 3 + i]; if (x.alive) return &x; }
  return nullptr;
}
bool hitBySide(const MatchState& s, const Hero& h, int base, float within) {
  return h.lastHitTick && isHero(h.lastHitBy) && h.lastHitBy >= base && h.lastHitBy < base + TEAM_SIZE && s.tick - h.lastHitTick < secs(within);
}
void go(Mem& m, u8 st, u32 tick) { if (m.stance != st) { m.stance = st; m.stanceTick = tick; } }
}  // namespace

void teamPlan(Ctx& c) {
  const MatchState& s = c.s; Mem& m = c.m; const u32 t = c.tick;
  if (!m.stanceTick) m.stanceTick = std::max(1u, t);
  const Structure *ours = front(s, c.team), *theirs = front(s, u8(1 - c.team));
  float oursX = ours ? c.lane(ours->pos) : -72, theirsX = theirs ? c.lane(theirs->pos) : 72;

  // Where the lines touch.
  Vec3 mid; float pairs = 0; int aliveO = 0, aliveT = 0; bool human = false; float mostForward = -90;
  for (int a = 0; a < TEAM_SIZE; a++) {
    const Hero& h = s.heroes[c.ally0 + a]; if (!h.alive) continue;
    aliveO++; mostForward = std::max(mostForward, c.lane(h.mv.pos));
    for (int e = 0; e < TEAM_SIZE; e++) {
      const Hero& o = s.heroes[c.foe0 + e]; if (!o.alive || hasStatus(o, ST_INVISIBLE, t)) continue;
      float d = distXZ(h.mv.pos, o.mv.pos); if (d > c.r.contactRange) continue;
      float w = 1.2f - d / c.r.contactRange; mid += (h.mv.pos + o.mv.pos) * (.5f * w); pairs += w;
      if (!h.isBot && d < 14 && (hitBySide(s, o, c.ally0, 2) || hitBySide(s, h, c.foe0, 2))) human = true;
    }
  }
  for (int e = 0; e < TEAM_SIZE; e++) aliveT += s.heroes[c.foe0 + e].alive;
  bool contact = pairs > 0; if (contact) mid = mid / pairs;

  // Waves.
  float waveO = -99, waveT = 99; int nO = 0, nT = 0, atTower = 0, atUs = 0;
  for (const Minion& mn : s.minions) {
    if (!mn.alive) continue;
    float x = c.lane(mn.pos);
    if (mn.team == c.team) { nO++; waveO = std::max(waveO, x); atTower += theirs && x > theirsX - c.r.towerRange + 1; }
    else { nT++; waveT = std::min(waveT, x); atUs += x < oursX + c.r.towerRange - 1; }
  }

  float sO = .001f, sT = .001f, foeX = 0, foeW = 0, foeFront = 90;
  for (int n = 0; n < MAX_HEROES; n++) {
    const Hero& h = s.heroes[n]; if (!h.alive) continue;
    bool us = h.team == c.team; float w = contact ? 1 - smoothstep(20, 36, distXZ(h.mv.pos, mid)) : 1;
    (us ? sO : sT) += power(s, h) * w;
    if (!us) { foeX += c.lane(h.mv.pos) * w; foeW += w; if (w > .1f) foeFront = std::min(foeFront, c.lane(h.mv.pos)); }
  }
  foeX = foeW > 0 ? foeX / foeW : 40;
  if (contact) {
    float x = c.lane(mid);
    if (theirs && x > theirsX - c.r.towerRange && atTower < 2) sT += c.r.towerStrength;
    if (ours && x < oursX + c.r.towerRange && atUs < 2) sO += c.r.towerStrength;
  }
  m.adv = contact ? lerp(m.adv, sO / (sO + sT), .4f) : sO / (sO + sT);   // smoothed: one hit should not flip the plan
  const float adv = m.adv;

  // May we walk under their tower?
  float towerHp = theirs ? theirs->hp / std::max(1.f, theirs->maxHp) : 0;
  bool dive = !theirs || atTower >= 2 || (aliveT <= 1 && aliveO >= 3) || (aliveO - aliveT >= 3) || (towerHp < .12f && adv > .45f) || (contact && adv > .70f && aliveO >= 3);
  if (theirs && theirs->vulnerable) dive = dive || (atTower >= 1 && adv > .48f) || (s.suddenDeath && aliveO >= aliveT) || aliveO - aliveT >= 2 || (s.epoch == 3 && aliveO >= aliveT && adv >= .48f);
  m.dive = dive;

  // Focus: who can we all reach, who dies fastest, who is hurting our friends.
  float best = .4f; int focus = NONE8;
  for (int e = 0; e < TEAM_SIZE; e++) {
    const Hero& o = s.heroes[c.foe0 + e];
    if (!o.alive || hasStatus(o, ST_INVISIBLE, t) || hasStatus(o, ST_UNTARGETABLE, t)) continue;
    float reach = 0, v = 0;
    for (int a = 0; a < TEAM_SIZE; a++) {
      const Hero& h = s.heroes[c.ally0 + a]; if (!h.alive || h.kit >= NUM_HERO_KITS) continue;
      float r = std::max(9.f, kKit[h.kit].ab[SLOT_BASIC].range);
      reach += (h.isBot ? 1.f : 1.6f) * (1 - smoothstep(r, r + 9, distXZ(h.mv.pos, o.mv.pos)));
      if (h.lastHitBy == heroId(c.foe0 + e) && t - h.lastHitTick < secs(1.5f) && hpFrac(h) < .5f) v += h.isBot ? .25f : .5f;   // peel
    }
    if (reach < .2f) continue;
    v += std::min(reach, 4.f) * .3f + (1 - hpFrac(o)) * 1.2f + (o.kit < NUM_HERO_KITS ? kKit[o.kit].squish * .35f : 0);
    if (isCcd(o, t)) v += .5f;
    if (hitBySide(s, o, c.ally0, 1.5f)) v += s.heroes[o.lastHitBy].isBot ? .25f : .55f;   // follow the player's lead
    if (theirs && !dive && c.lane(o.mv.pos) > theirsX - 8) v -= .6f;
    if (hasStatus(o, ST_PARRY, t)) v -= .5f;
    if (m.focus == e) v += .35f;
    if (v > best) { best = v; focus = e; }
  }
  m.focus = u8(focus);

  // Stance, with hysteresis and growing impatience so nobody stares across the lane for long.
  float waiting = m.stance == STANCE_HOLD ? std::min((t - m.stanceTick) * DT, 8.f) : 0;
  float at = c.r.engageAt - c.r.boldPerSec * waiting - (human ? .08f : 0.f) - (s.suddenDeath ? .03f : 0.f);
  const Structure& gate = s.structures[c.team * 3 + 2];
  bool lastStand = gate.alive && gate.vulnerable && contact && c.lane(mid) < -52;
  bool defend = ours && ours->vulnerable && ((contact && c.lane(mid) < oursX + 14) || atUs >= 3);
  bool titan = s.titan.alive && s.titan.team != c.team;
  u8 was = m.stance, want;
  // Kills are only worth what they knock down: with the numbers and a structure in reach, stop chasing.
  bool cash = theirs && theirs->vulnerable && dive && (aliveO - aliveT >= 2 || (s.epoch == 3 && atTower)) && mostForward > theirsX - 30 && !lastStand;
  if (cash) want = STANCE_PUSH;
  else if (contact) {
    if (adv > (was == STANCE_ENGAGE ? at - c.r.engageDrop : at)) want = STANCE_ENGAGE;
    else if (defend || lastStand) want = STANCE_DEFEND;
    else if (adv < (was == STANCE_RETREAT ? c.r.retreatAt + c.r.retreatDrop : c.r.retreatAt)) want = STANCE_RETREAT;
    else want = STANCE_HOLD;
  } else if (defend) want = STANCE_DEFEND;
  else if (titan && aliveO >= 3 && std::fabs(s.titan.pos.x) < 60 && (s.titan.team == NEUTRAL ? c.lane(s.titan.pos) < theirsX - 6 : c.lane(s.titan.pos) < 30)) want = STANCE_TITAN;
  else if (aliveO + 1 >= aliveT || s.suddenDeath) want = STANCE_PUSH;
  else want = STANCE_HOLD;
  if (want == was || t - m.stanceTick > secs(1.6f) || want == STANCE_DEFEND || (want == STANCE_ENGAGE && adv > at + .12f) || (want == STANCE_RETREAT && adv < c.r.retreatAt - .08f)) go(m, want, t);

  // Front line the formation hangs from, in lane metres.
  float limit = theirsX - c.r.towerRange - 1.5f, meet;
  if (nO && nT) meet = (waveO + waveT) * .5f; else if (nO) meet = waveO + 1; else if (nT) meet = waveT - 4; else meet = (oursX + theirsX) * .5f;
  float a;
  switch (m.stance) {
    case STANCE_ENGAGE: a = foeX - 4; break;
    case STANCE_RETREAT: a = std::max(oursX + 2, std::min(foeFront - 26, mostForward - 6)); break;
    case STANCE_DEFEND: a = std::max(oursX + 3, contact ? foeFront - 8 : oursX + 3); break;
    case STANCE_TITAN: a = c.lane(s.titan.pos) - 6; break;
    case STANCE_PUSH: a = dive && (atTower >= 1 || cash || aliveO - aliveT >= 2) ? theirsX - 5 : nO ? waveO + 1 : dive ? theirsX - 5 : meet; break;
    default: a = contact ? std::min(meet - 2, foeFront - 11) : meet - 3; break;
  }
  if (!dive) a = std::min(a, limit);
  m.anchor = clamp(a, -76.f, 74.f);
}

void chooseTarget(Ctx& c) {
  Mem& m = c.m; const MatchState& s = c.s; const float reach = std::max(c.k.ab[SLOT_BASIC].range, 9.f);
  const Structure* tower = front(s, u8(1 - c.team));
  float best = .15f; EntityId pick = ID_NONE;
  for (int e = 0; e < TEAM_SIZE; e++) {
    if (!c.vis[e]) continue;
    const Hero& o = c.foe(e); float d = c.ed[e];
    if (hasStatus(o, ST_UNTARGETABLE, c.tick)) continue;
    float v = 1 - smoothstep(reach * .6f, reach + 14, d);
    if (m.focus == e) v += c.sk.focus * (d < reach + 5 ? .45f : .15f);     // help with the called target when I can reach it
    v += (1 - c.sk.focus) * .5f * (float(hash32(c.tick / 100 * 40 + u32(c.i) * 7 + u32(e)) % 100) * .01f - .5f);   // everyone has their own idea of who matters
    v += c.sk.judgement * ((1 - hpFrac(o)) * .5f + c.k.dive * c.k.ab[0].range / std::max(4.f, d) * kKit[o.kit % NUM_HERO_KITS].squish * .4f);
    if (isCcd(o, c.tick)) v += .3f * c.sk.discipline;
    if (c.los(e)) v += .2f;
    if (d < 5) v += .3f;                                                // cannot ignore the one in my face
    if (tower && !m.dive && c.lane(c.epos[e]) > c.lane(tower->pos) - 9) v -= .7f * c.sk.judgement;
    if (m.target == heroId(c.foe0 + e)) v += .25f;
    if (auto ping = rally(c); ping && distXZ(ping->pos, c.epos[e]) < 4) v += 2;
    if (d > reach + 16) v -= .5f;
    if (v > best) { best = v; pick = heroId(c.foe0 + e); }
  }
  if (pick != m.target) { m.target = pick; }

  // What the trigger finger points at: my target if I can hit it, else the best thing in range.
  float range = c.k.ab[SLOT_BASIC].range + (c.k.melee ? 1.f : 0.f); float sb = 0; EntityId shoot = ID_NONE;
  auto offer = [&](EntityId e, Vec3 p, float v) {
    float d = distXZ(p, c.pos) - entityRadius(s, e); if (d > range) return;
    if (auto ping = rally(c); ping && distXZ(ping->pos, p) < 3) v += 3;
    v += .3f * (1 - d / range) + (m.shoot == e ? .2f : 0.f); if (v > sb) { sb = v; shoot = e; }
  };
  for (int e = 0; e < TEAM_SIZE; e++) {
    if (!c.vis[e] || hasStatus(c.foe(e), ST_UNTARGETABLE, c.tick)) continue;
    if (!c.los(e) && !c.k.melee) continue;
    EntityId id = heroId(c.foe0 + e); offer(id, c.epos[e], 2.f + (id == m.target ? 1.f : 0.f) + (1 - hpFrac(c.foe(e))) * .5f);
  }
  for (int n = 0; n < MAX_MINIONS; n++) {
    const Minion& mn = s.minions[n]; if (!mn.alive || mn.team == c.team) continue;
    offer(minionId(n), mn.pos, .8f + .5f * (1 - mn.hp / std::max(1.f, mn.maxHp)) + (mn.type == MN_SIEGE ? .2f : 0.f));
  }
  for (int n = 0; n < MAX_ZONES; n++) {
    const Zone& z = s.zones[n]; if (z.alive && z.team != c.team && z.kit == PIP && z.slot == SLOT_3) offer(EntityId(ID_TURRET + n), z.pos, 1.2f);
  }
  for (int n = 0; n < MAX_STRUCTURES; n++) {
    const Structure& x = s.structures[n]; if (x.alive && x.vulnerable && x.team != c.team) offer(structureId(n), x.pos, m.mode == MODE_SIEGE ? 4.f : 1.1f);
  }
  if (s.titan.alive && s.titan.team != c.team) offer(ID_TITAN, s.titan.pos, m.mode == MODE_TITAN ? 1.9f : 1.f);
  if (c.me.kit == THORNE) {   // seeds heal friends
    for (int a = 0; a < TEAM_SIZE; a++) {
      int n = c.ally0 + a; const Hero& h = s.heroes[n]; if (n == c.i || !h.alive) continue;
      float miss = 1 - hpFrac(h); if (miss > .35f) offer(heroId(n), h.mv.pos, .9f + miss * 2.4f * c.sk.judgement + (h.isBot ? 0.f : .3f));
    }
  }
  m.shoot = shoot;
}

void chooseMode(Ctx& c) {
  Mem& m = c.m; const MatchState& s = c.s; const float J = c.sk.judgement, agg = unit8(m.aggression) - .5f;
  float u[MODE_COUNT] = {};
  bool engage = m.stance == STANCE_ENGAGE, hasT = isHero(m.target);
  u[MODE_HOLD] = engage ? .30f : m.stance == STANCE_RETREAT ? .55f : .45f;

  // Leave when hurt, sooner if outnumbered, never forever: pressure off means back to work.
  float need = saturate((c.r.retreatHp + .15f * unit8(m.patience) - c.hpF) / c.r.retreatHp), press = 0;
  for (int e = 0; e < TEAM_SIZE; e++) if (c.vis[e]) press = std::max(press, 1 - smoothstep(12, 24, c.ed[e]));
  if (c.tick - c.me.lastHitTick < secs(1.5f) && c.me.lastHitTick) press = std::max(press, .8f);

  if (hasT) {
    static const float base[] = {.42f, .85f, .22f, .50f, .78f, .40f};
    const Hero& o = s.heroes[m.target]; float d = distXZ(o.mv.pos, c.pos), reach = std::max(8.f, c.k.ideal + 3);
    float v = base[m.stance] + agg * .22f - unit8(m.patience) * (engage ? 0.f : .08f);
    v += .22f * (1 - smoothstep(reach, reach + 12, d)) + (hpFrac(o) < .3f ? .22f : 0.f);
    v += (c.adv - .5f) * .7f * J;
    if (!m.dive && c.lane(o.mv.pos) > m.anchor + 10 && !engage) v -= .15f;
    v -= need * .5f * J * (hpFrac(o) < c.hpF * .7f ? .4f : 1.f);     // hurt, but not if they are worse off
    {   // walk in with the others, not ahead of them
      int crowd = foesNear(c, o.mv.pos, 9) - 1; for (int a = 0; a < TEAM_SIZE; a++) { const Hero& h = s.heroes[c.ally0 + a]; crowd -= c.ally0 + a != c.i && h.alive && distXZ(h.mv.pos, o.mv.pos) < (c.k.melee ? 12.f : 24.f); }
      if (crowd > 0 && d > 5) v -= (c.k.melee ? .16f : .08f) * std::min(crowd, 3) * J;
    }
    u[MODE_FIGHT] = v;
  }

  float back = need * 1.15f + std::max(0.f, .46f - c.adv) * 2.2f + (m.stance == STANCE_RETREAT ? .45f : 0.f) - agg * .2f;
  if (m.mode == MODE_RETREAT && c.hpF < c.r.reliefHp) back += .18f;
  u[MODE_RETREAT] = back * lerp(.4f, 1.15f, J) * (.25f + .75f * press);
  if (m.stance == STANCE_DEFEND && c.lane(c.pos) < -58) u[MODE_RETREAT] *= .5f;   // nowhere left to run

  if (const Structure* x = front(s, u8(1 - c.team)); x && x->vulnerable && m.dive) {
    float d = distXZ(x->pos, c.pos);
    int close = foesNear(c, c.pos, 11);
    u[MODE_SIEGE] = (1.05f + .25f * (1 - x->hp / std::max(1.f, x->maxHp))) * (1 - smoothstep(24, 44, d)) + (m.stance == STANCE_PUSH ? .1f : 0.f) - .13f * close - need * .4f * J;
  }

  int near = 0; for (const Minion& mn : s.minions) near += mn.alive && mn.team != c.team && distXZ(mn.pos, c.pos) < 15 && (m.dive || c.lane(mn.pos) < m.anchor + 7);
  if (near) u[MODE_FARM] = .44f + .025f * std::min(near, 6) + (c.k.squish < .4f && c.k.melee ? -.03f : 0.f) + (m.stance == STANCE_PUSH ? .08f : 0.f) - (c.foes && engage ? .25f : 0.f);

  float miss = 1 - c.hpF;
  if (m.mode == MODE_RELIC && m.stuck >= 2) m.relicOff = c.tick + secs(12);      // cannot reach it: stop trying
  if (miss > .25f && c.tick >= m.relicOff) for (int n = 0; n < MAX_PICKUPS; n++) {
    const Pickup& p = s.pickups[n]; if (!p.active || isVoid(c.w, p.pos)) continue;
    float v = .15f + miss * 1.15f - distXZ(p.pos, c.pos) / 42 - .22f * foesNear(c, p.pos, 9) * J;
    for (int a = 0; a < TEAM_SIZE; a++) {   // leave it for whoever needs it more, players first
      const Hero& h = s.heroes[c.ally0 + a]; if (c.ally0 + a == c.i || !h.alive || distXZ(h.mv.pos, p.pos) > 18) continue;
      if (hpFrac(h) < c.hpF - (h.isBot ? .1f : -.15f)) v -= h.isBot ? .25f : .5f;
    }
    if (v > u[MODE_RELIC]) { u[MODE_RELIC] = v; m.relic = u8(n); }
  }

  // The spawn platform heals. Worth the walk only when badly hurt and nobody is on my heels; once there, finish the job.
  float base = distXZ(c.pos, {-80 * c.f, 0, 0});
  if (c.hpF < .92f && (base < 9 || c.hpF < c.r.homeHp || (m.mode == MODE_HOME && c.hpF < .6f)))
    u[MODE_HOME] = (base < 9 ? .95f : .35f + (c.r.homeHp + .3f - c.hpF) * 1.1f * J + (base < 34 ? .15f : 0.f)) - (m.stance == STANCE_ENGAGE && base > 40 ? .1f : 0.f);

  if (s.titan.alive && s.titan.team != c.team) {
    float d = distXZ(s.titan.pos, c.pos), last = 1 - s.titan.hp / std::max(1.f, s.titan.maxHp);
    u[MODE_TITAN] = (m.stance == STANCE_TITAN ? .72f : .35f) * (1 - smoothstep(30, 50, d)) + (d < 20 ? last * .35f : 0.f) - c.foes * .08f;
  }

  if (m.dive && m.stance == STANCE_PUSH && u[MODE_SIEGE] > .25f) u[MODE_SIEGE] += .55f;
  u[m.mode] += .12f;                                       // hysteresis
  if (c.tick - m.modeTick < secs(.7f)) u[m.mode] += .1f;
  int best = MODE_HOLD; for (int n = 1; n < MODE_COUNT; n++) if (u[n] > u[best]) best = n;
  if (best == MODE_FIGHT && !hasT) best = MODE_HOLD;
  if (best != m.mode) { m.mode = u8(best); m.modeTick = c.tick; }
}
}  // namespace sg::bot
