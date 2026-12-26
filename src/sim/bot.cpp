// Bot entry point: perception, aim and buttons. Team judgement, footwork and kit brains live in the sibling files.
#include "sim/bot_internal.h"
#include <cstring>

namespace sg {
namespace bot {
// ---------- Shared helpers ----------
bool hasStatus(const Hero& h, u8 type, u32 tick) {
  for (const Status& st : h.status) if (st.type == type && st.until > tick) return true;
  return false;
}
bool isCcd(const Hero& h, u32 tick) {
  for (const Status& st : h.status)
    if (st.until > tick + 5 && (st.type == ST_STUN || st.type == ST_ROOT || st.type == ST_AIRBORNE || (st.type == ST_SLOW && st.mag > .45f))) return true;
  return false;
}
bool ready(const Ctx& c, int slot) { return c.tick >= c.me.readyAt[slot] && (slot != SLOT_ULT || c.me.level >= 5); }
float unit8(u8 v) { return v / 255.f; }

Vec3 entityPos(const MatchState& s, EntityId e, bool* alive) {
  bool ok = false; Vec3 p;
  if (isHero(e)) { ok = s.heroes[e].alive; p = s.heroes[e].mv.pos; }
  else if (isMinion(e)) { ok = s.minions[e - ID_MINION].alive; p = s.minions[e - ID_MINION].pos; }
  else if (isStructure(e)) { ok = s.structures[e - ID_STRUCTURE].alive; p = s.structures[e - ID_STRUCTURE].pos; }
  else if (e == ID_TITAN) { ok = s.titan.alive; p = s.titan.pos; }
  else if (e >= ID_TURRET && e < ID_TURRET + MAX_ZONES) { ok = s.zones[e - ID_TURRET].alive; p = s.zones[e - ID_TURRET].pos; }
  if (alive) *alive = ok;
  return p;
}
float entityHeight(const MatchState& s, EntityId e) {
  if (isHero(e)) return heroDef(s.heroes[e].kit).height;
  if (isMinion(e)) return s.minions[e - ID_MINION].type == MN_SIEGE ? 1.8f : 1.1f;
  return isStructure(e) ? 4.f : e == ID_TITAN ? 6.f : 1.2f;
}
float entityRadius(const MatchState& s, EntityId e) {
  if (isHero(e)) return heroDef(s.heroes[e].kit).radius;
  if (isMinion(e)) return s.minions[e - ID_MINION].type == MN_SIEGE ? .8f : .45f;
  return isStructure(e) ? 2.2f : e == ID_TITAN ? 2.5f : .5f;
}
Vec3 entityVel(const MatchState& s, EntityId e) {
  if (isHero(e)) return s.heroes[e].mv.vel;
  if (isMinion(e)) return s.minions[e - ID_MINION].vel;
  return e == ID_TITAN ? s.titan.vel : Vec3{};
}

Vec3 leadPoint(const Ctx& c, EntityId e, const AbHint& h, bool ground) {
  Vec3 p = entityPos(c.s, e), v = e == c.m.track ? c.m.trackVel : entityVel(c.s, e) * .6f;
  if (!ground) p.y += entityHeight(c.s, e) * .55f;
  float t = h.windup;
  for (int n = 0; n < 2; n++) if (h.speed > 0) t = h.windup + distance(p + v * t, c.eye) / h.speed;
  t = std::min(t, 1.8f);
  // Nobody runs in a straight line for long: trust the velocity less the further ahead we look.
  float trust = c.sk.lead * (t < .8f ? 1.f : .8f / t + .2f * (1 - .8f / t));
  if (e == c.m.track) { Vec3 now = entityVel(c.s, e); float v2 = now.x * now.x + now.z * now.z; if (v2 > 1) trust *= clamp((now.x * v.x + now.z * v.z) / v2, .35f, 1.f); }   // and less if it has been weaving
  Vec3 q = p + Vec3{v.x, 0, v.z} * (t * trust);
  bool air = isHero(e) && !c.s.heroes[e].mv.grounded;
  if (air) {
    float floor = c.w.groundY(q.x, q.z, p.y + 1);
    q.y = p.y + v.y * t - .5f * 24.f * t * t;
    if (floor > -900) q.y = std::max(q.y, floor + (ground ? 0 : entityHeight(c.s, e) * .55f));
    if (ground && floor > -900) q.y = floor;
  }
  return q;
}
int foesNear(const Ctx& c, Vec3 p, float r) {
  int n = 0;
  for (int e = 0; e < TEAM_SIZE; e++) n += c.vis[e] && distXZ(c.epos[e], p) < r;
  return n;
}
int minionsNear(const Ctx& c, Vec3 p, float r, u8 team) {
  int n = 0;
  for (const Minion& mn : c.s.minions) n += mn.alive && mn.team == team && distXZ(mn.pos, p) < r;
  return n;
}

namespace {
float strength(const Hero& h) { return (.35f + .65f * hpFrac(h)) * (1 + .06f * h.level); }

void perceive(Ctx& c) {
  Mem& m = c.m;
  u32 delay = secs(c.sk.reaction * (.85f + .3f * unit8(m.quirk)));
  float mine = strength(c.me), theirs = 0;
  for (int e = 0; e < TEAM_SIZE; e++) {
    const Hero& h = c.foe(e); Sighting& g = m.sight[e];
    float d = distance(h.mv.pos, c.pos);
    bool see = h.alive && d < 50 && (d < 2.5f || !hasStatus(h, ST_INVISIBLE, c.tick));
    if (see) {
      if (!g.seen) { g.seen = 1; g.since = u16(c.tick); g.known = 0; }
      if (u16(u16(c.tick) - g.since) >= delay) g.known = 1;
      if (g.known) { g.x = i16(h.mv.pos.x * 64); g.y = i16(clamp(h.mv.pos.y, -400.f, 400.f) * 64); g.z = i16(h.mv.pos.z * 64); }
    } else {
      if (g.seen) { g.seen = 0; g.since = u16(c.tick); }
      if (!h.alive || u16(u16(c.tick) - g.since) > secs(3)) g.known = 0;   // forgotten
    }
    c.vis[e] = see && g.known;
    // Rank by proximity with a stable tie-break. All teammates see the
    // same positions before movement, even across staggered think ticks.
    if (c.vis[e] && !h.isBot && c.difficulty <= DF_VETERAN) {
      int rank = 0;
      for (int i = c.ally0; i < c.ally0 + TEAM_SIZE; ++i) {
        const auto& ally = c.s.heroes[i];
        if (i == c.i || !ally.alive || !ally.isBot) continue;
        float other = distance(ally.mv.pos, h.mv.pos);
        rank += other < d || (other == d && i < c.i);
      }
      if (rank >= (c.difficulty == DF_RECRUIT ? 2 : 3)) c.vis[e] = false;
    }
    c.epos[e] = c.vis[e] ? h.mv.pos : Vec3{g.x / 64.f, g.y / 64.f, g.z / 64.f};
    c.ed[e] = distance(c.epos[e], c.pos);
    if (c.vis[e] && c.ed[e] < 16) { c.foes++; theirs += strength(h); }
  }
  for (int a = 0; a < TEAM_SIZE; a++) {
    const Hero& h = c.s.heroes[c.ally0 + a];
    if (!h.alive || distance(h.mv.pos, c.pos) > 16) continue;
    c.friends++; if (c.ally0 + a != c.i) mine += strength(h);
  }
  c.adv = mine / (mine + theirs);
  // One sight line per tick, round robin.
  int e = int((c.tick + u32(c.i)) % TEAM_SIZE);
  bool clear = false;
  if (c.vis[e]) {
    Vec3 to = c.epos[e] + Vec3{0, heroDef(c.foe(e).kit).height * .6f, 0} - c.eye; float d = length(to);
    RayHit hit = d > .5f ? c.w.raycast(c.eye, to / d, d - .4f) : RayHit{};
    clear = !hit.hit;
  }
  m.los = u8((m.los & ~(1 << e)) | (clear << e));
}

/// Averaged target velocity. Someone running gets led in full; someone dancing on the spot averages out to little,
/// which is right: a snappy estimate chases every sidestep and misses (self-play agrees).
void trackTarget(Ctx& c, EntityId e) {
  Mem& m = c.m; Vec3 v = entityVel(c.s, e);
  if (m.track != e) { m.track = e; m.trackTick = c.tick; m.trackVel = v * (.35f * c.sk.lead); }
  m.trackVel += (v - m.trackVel) * damp(std::min(3.f, 1.4f / c.sk.reaction), DT);
}

bool canAct(const Hero& h, u32 tick) { return !hasStatus(h, ST_STUN, tick); }

/// Turn the view toward a point like a hand on a mouse: rate and acceleration limited, with error that settles.
float aimAt(Ctx& c, Vec3 goal, bool tracking) {
  Mem& m = c.m; Vec3 to = goal - c.eye; float flat = std::sqrt(to.x * to.x + to.z * to.z);
  float gy = flat > .05f ? yawOf(to) : m.yaw, gp = clamp(std::atan2(to.y, std::max(flat, .3f)), -1.45f, 1.45f);
  float on = tracking ? (c.tick - m.trackTick) * DT : 0.f;
  float amp = tracking ? c.sk.aimErr * (PI / 180) * (c.sk.aimFloor + (1 - c.sk.aimFloor) * std::exp(-on / c.sk.aimSettle)) : 0.f;
  if (c.tick >= m.errTick) {
    m.errTick = c.tick + secs(c.rng.range(.2f, .55f));
    m.errGY = c.rng.range(-1, 1); m.errGP = c.rng.range(-.5f, .5f);
  }
  float k = damp(5, DT); m.errY += (m.errGY * amp - m.errY) * k; m.errP += (m.errGP * amp - m.errP) * k;
  float ff = clamp(wrapAngle(gy - m.goalYaw) / DT, -3.f, 3.f) * c.sk.lead; m.goalYaw = gy;   // feed-forward follows steady motion
  float ey = wrapAngle(gy + m.errY - m.yaw), ep = gp + m.errP - m.pitch;
  const float gain = 14;
  float wy = clamp(ey * gain + ff, -c.sk.turnRate, c.sk.turnRate), wp = clamp(ep * gain, -c.sk.turnRate * .7f, c.sk.turnRate * .7f), a = c.sk.turnAccel * DT;
  m.yawV += clamp(wy - m.yawV, -a, a); m.pitchV += clamp(wp - m.pitchV, -a, a);
  m.yaw = wrapAngle(m.yaw + m.yawV * DT); m.pitch = clamp(m.pitch + m.pitchV * DT, -1.5f, 1.5f);
  // Difference between view and what the bot believes is right: it cannot see its own error.
  float dy = std::fabs(wrapAngle(gy + m.errY - m.yaw)) * std::cos(gp), dp = std::fabs(gp + m.errP - m.pitch);
  return std::sqrt(dy * dy + dp * dp);
}

Vec3 idleLook(const Ctx& c, const InputCmd& cmd) {
  int best = -1; float bd = 34;
  for (int e = 0; e < TEAM_SIZE; e++) if (c.m.sight[e].known && c.foe(e).alive && c.ed[e] < bd) { bd = c.ed[e]; best = e; }
  if (best >= 0 && c.m.mode != MODE_RETREAT) return c.epos[best] + Vec3{0, 1, 0};
  Vec3 d{cmd.moveX, 0, cmd.moveZ};
  if (length(d) < .3f) { float sway = std::sin(c.tick * .021f + c.i * 1.7f) * .45f; d = dirFromYawPitch((c.f > 0 ? 0 : PI) + sway, 0); }
  return c.eye + normalize(d) * 12 + Vec3{0, -.6f, 0};
}

void cardChoice(Ctx& c, InputCmd& cmd) {
  if (c.me.offer[0] == NONE8) { c.m.offerTick = 0; return; }
  if (!c.m.offerTick) { c.m.offerTick = c.tick + secs(.6f + 2.f * unit8(c.m.quirk)); return; }
  if (c.tick < c.m.offerTick) return;
  cmd.buttons |= u16(BTN_AUG1 << pickAugment(c.me)); c.m.offerTick = c.tick + secs(.6f);
}

void fireBasic(Ctx& c, InputCmd& cmd, Vec3 goal, float off) {
  const AbHint& b = c.k.ab[SLOT_BASIC];
  EntityId e = c.m.shoot; bool alive; Vec3 p = entityPos(c.s, e, &alive);
  if (!alive) return;
  float r = entityRadius(c.s, e), d = std::max(.1f, distXZ(p, c.pos) - r), reach = b.range + (c.k.melee ? .4f : 0.f);
  if (d > reach) return;
  if (isHero(e) && c.s.heroes[e].team != c.team) {
    if (!c.los(e - c.foe0) && !c.k.melee) return;
    if (c.sk.discipline > .5f && hasStatus(c.s.heroes[e], ST_PARRY, c.tick)) return;   // do not feed a parry
  }
  float tol = c.k.melee || c.me.kit == CINDER9 ? .45f : std::atan((r + b.radius) / distance(goal, c.eye)) * 1.3f + .015f;
  if (off > tol) return;
  // Weaker players let go of the trigger now and then.
  if (float(hash32((c.tick / 24) * 31 + u32(c.i)) % 1000) * .001f > c.sk.uptime) return;
  cmd.buttons |= BTN_BASIC;
}

void think(Ctx& c, InputCmd& cmd) {
  Mem& m = c.m; const u32 t = c.tick, id = u32(c.i);
  perceive(c); senseThreats(c);
  if ((t + c.team * 3u) % PLAN_TICKS == 0 || !m.stanceTick) teamPlan(c);

  bool alive = true;
  if (m.target != ID_NONE) entityPos(c.s, m.target, &alive);
  if (isHero(m.target) && !c.vis[m.target - c.foe0]) alive = false;
  u32 every = std::max(2u, secs(c.sk.thinkEvery));
  if (!alive || (t + id * 7) % every == 0) { chooseTarget(c); chooseMode(c); }
  if (m.shoot != ID_NONE) {
    bool ok; entityPos(c.s, m.shoot, &ok);
    if (isHero(m.shoot) && c.s.heroes[m.shoot].team != c.team && !c.vis[m.shoot - c.foe0]) ok = false;
    if (!ok) m.shoot = ID_NONE;
  }

  // Abilities: queue one, turn to it, press it.
  bool busy = c.me.castUntil > t && c.me.castSlot != SLOT_BASIC;   // a held basic is not a commitment
  if (m.pendSlot != NONE8) {
    bool ok = t < m.pendUntil && ready(c, m.pendSlot);
    if (m.pendTgt != ID_NONE && ok) { entityPos(c.s, m.pendTgt, &ok); if (isHero(m.pendTgt) && c.s.heroes[m.pendTgt].team != c.team && !c.vis[m.pendTgt - c.foe0]) ok = false; }
    if (!ok) m.pendSlot = NONE8;
  }
  u32 castEvery = std::max(1u, secs(c.sk.castEvery));
  if (m.pendSlot == NONE8 && !busy && t >= m.nextCast && (t + id * 3) % castEvery == 0) {
    Cast best; considerAbilities(c, best);
    // Low discipline misjudges how good an idea is, in both directions.
    if (best.slot != NONE8 && best.u + c.rng.range(-.35f, .3f) * (1 - c.sk.discipline) > c.r.castThreshold) {
      m.pendSlot = best.slot; m.pendFlags = best.flags; m.pendTgt = best.tgt; m.pendAt = best.at; m.pendUntil = t + secs(.9f);
    }
  }

  if (m.pendTgt != ID_NONE && m.pendSlot != NONE8) trackTarget(c, m.pendTgt);
  else if (m.shoot != ID_NONE) trackTarget(c, m.shoot);
  else m.track = ID_NONE;

  steer(c, cmd);

  bool casting = m.pendSlot != NONE8, ground = false; Vec3 goal;
  const AbHint& basic = c.k.ab[SLOT_BASIC];
  if (casting) {
    ground = m.pendFlags & PF_GROUND;
    goal = m.pendTgt != ID_NONE ? leadPoint(c, m.pendTgt, c.k.ab[m.pendSlot], ground) : (m.pendFlags & PF_SELF) ? c.eye + dirFromYawPitch(m.yaw, 0) * 5 : m.pendAt;
  } else if (m.shoot != ID_NONE) goal = leadPoint(c, m.shoot, busy && c.me.castSlot <= SLOT_ULT ? c.k.ab[c.me.castSlot] : basic, c.me.kit == PIP);
  else if (m.stuck >= 2) goal = c.eye + normalize(Vec3{cmd.moveX, .05f, cmd.moveZ}, {c.f, 0, 0}) * 4;
  else goal = idleLook(c, cmd);

  float off = aimAt(c, goal, casting ? m.pendTgt != ID_NONE : m.shoot != ID_NONE), dist = std::max(.5f, distance(goal, c.eye));
  cmd.aim = c.eye + dirFromYawPitch(m.yaw, m.pitch) * dist;
  if (ground) {   // the crosshair rests on the floor, so error slides the point about rather than lifting it
    float flat = distXZ(goal, c.eye) * (1 + m.errP * 1.5f); Vec3 d = dirFromYawPitch(m.yaw, 0);
    cmd.aim = {c.eye.x + d.x * flat, goal.y, c.eye.z + d.z * flat};
  }

  int again;
  if (casting) {
    const AbHint& h = c.k.ab[m.pendSlot];
    float slack = m.pendTgt != ID_NONE ? h.radius * .8f + entityRadius(c.s, m.pendTgt) : std::max(1.f, h.radius * .5f);
    float go = travelOf(c.me.kit, m.pendSlot);
    if (go != 0 && off < .3f && c.pos.y > -2 && c.sk.judgement > .2f && !landingSafe(c.w, c.pos, dirFromYawPitch(go > 0 ? m.yaw : m.yaw + PI, 0), std::fabs(go))) m.pendSlot = NONE8;   // the floor has changed since I had this idea
    else if ((m.pendFlags & PF_SELF) || off < clamp(std::atan(slack / dist), .035f, .5f)) {
      cmd.buttons |= u16(1 << m.pendSlot);
      m.pendSlot = NONE8; m.nextCast = t + secs(c.sk.castGap * c.rng.range(.7f, 1.3f));
    }
  } else if (recastNow(c, again)) cmd.buttons |= u16(1 << again);
  else if (!busy) {
    if (m.shoot != ID_NONE) fireBasic(c, cmd, goal, off);
    else if (m.stuck >= 2 && off < .3f) cmd.buttons |= BTN_BASIC;   // shoot the way open
  }
}
}  // namespace
}  // namespace bot

InputCmd botThink(const MatchState& s, const World& w, int hero, int difficulty, BotMemory& mem, Rng& rng) {
  using namespace bot;
  InputCmd cmd; if (hero < 0 || hero >= MAX_HEROES) return cmd;
  const Hero& me = s.heroes[hero];
  Mem m; std::memcpy(static_cast<void*>(&m), mem.data, sizeof m);
  if (!m.inited || s.tick < m.lastTick) {   // fresh hero, or memory left over from another match
    m = Mem{}; m.inited = 1; m.yaw = m.goalYaw = me.mv.yaw; m.stuckX = me.mv.pos.x; m.stuckZ = me.mv.pos.z; m.stuckTick = s.tick;
    // Personality: slot gives each lobby position a leaning, the match seed gives it a mood.
    static const u8 lean[TEAM_SIZE][3] = {{170, 60, 120}, {90, 170, 60}, {200, 40, 200}, {120, 120, 90}, {60, 200, 150}};
    const u8* l = lean[hero % TEAM_SIZE];
    auto mood = [&](u8 v) { return u8(clamp(int(v) + rng.below(111) - 55, 0, 255)); };
    m.aggression = mood(l[0]); m.patience = mood(l[1]); m.ringLove = mood(l[2]); m.quirk = u8(rng.below(256));
    m.side = m.strafe = rng.below(2) ? 1 : -1;
  }
  m.lastTick = s.tick;
  const u8 team = me.team == RED ? RED : BLUE;
  const int kit = me.kit < NUM_HERO_KITS ? me.kit : 0;
  difficulty = clamp(difficulty, 0, 3);
  Skill skill = kSkill[difficulty];
  // Teammates respond faster to a nearby player's engage. This only
  // changes decision cadence, not the human's stats or enemy targeting.
  if (me.isBot && (difficulty == DF_VETERAN || difficulty == DF_WARLORD)) {
    for (const auto& ally : s.heroes) {
      if (ally.isBot || ally.team != team || !ally.alive || distXZ(ally.mv.pos, me.mv.pos) > 24) continue;
      skill.castGap *= .8f;
      skill.thinkEvery *= .8f;
      skill.uptime = std::min(1.f, skill.uptime + (difficulty == DF_VETERAN ? .14f : .08f));
      break;
    }
  }
  Ctx c{s, w, m, rng, hero, me, skill, kRules[difficulty], kKit[kit], s.tick, team, teamDir(team), team == BLUE ? 0 : TEAM_SIZE, team == BLUE ? TEAM_SIZE : 0,
        me.mv.pos, me.mv.pos + Vec3{0, heroDef(kit).height * .8f, 0}, hpFrac(me)};

  c.difficulty = difficulty;
  cardChoice(c, cmd);
  if (!me.alive || s.phase == PH_ENDED) {
    m.target = m.shoot = m.track = ID_NONE; m.pendSlot = NONE8; m.mode = MODE_HOLD; m.stuck = 0; m.wantTicks = 0; m.hopUntil = 0;
    m.yaw = m.goalYaw = me.alive ? m.yaw : (team == BLUE ? 0 : PI); m.pitch = 0; m.yawV = m.pitchV = 0;
    if (me.alive && s.winner == team && (s.tick + u32(hero) * 11) % 47 == 0) cmd.buttons |= BTN_JUMP;   // victory hops
    cmd.aim = c.eye + dirFromYawPitch(m.yaw, 0) * 10;
  } else if (canAct(me, s.tick)) {
    think(c, cmd);
  } else {
    m.pendSlot = NONE8; m.yawV = m.pitchV = 0; m.wantTicks = 0;
    cmd.aim = c.eye + dirFromYawPitch(m.yaw, m.pitch) * 10;
  }
  // The sim triggers abilities on the press, so never hold anything but the basic attack.
  cmd.buttons &= u16(~(m.prevButtons & ~BTN_BASIC));
  m.prevButtons = cmd.buttons;
  cmd.yaw = m.yaw; cmd.pitch = m.pitch; cmd.seq = s.tick;
  float l = std::sqrt(cmd.moveX * cmd.moveX + cmd.moveZ * cmd.moveZ);
  if (l > 1) { cmd.moveX /= l; cmd.moveZ /= l; }
  std::memcpy(mem.data, static_cast<const void*>(&m), sizeof m);
  return cmd;
}
}  // namespace sg
