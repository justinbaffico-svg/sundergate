#include "sim/combat.h"

namespace sg {
namespace {
// Prefer the original shelf. When it is lost, search outward along the lane
// and inward toward the spine. Never put a relic on cover or in a void.
void placeRelics(MatchState& s, const World& w) {
  for (int i = 0; i < MAX_PICKUPS; ++i) {
    auto& r = s.pickups[i];
    if (s.tick < r.respawnAt || (sundering(s) && s.tick >= s.sunderStart + SUNDER_WARN)) {
      r.active = 0;
      continue;
    }
    auto place = [&](Vec3 p) {
      if (!w.onLane(p.x, p.z)) return false;
      float y = w.groundY(p.x, p.z, 4);
      if (y < -1 || y > 1 || std::abs(y - w.navHeight(p.x, p.z)) > .65f) return false;
      if (w.groundY(p.x, p.z + .7f, 3) < y - 1 || w.groundY(p.x, p.z - .7f, 3) < y - 1) return false;
      p.y = y + .7f;
      if (w.solid(p) || w.solid(p + up(1))) return false;
      r.pos = p;
      r.active = 1;
      return true;
    };
    if (r.active && place(r.pos)) continue;
    r.active = 0;
    float side = i < 2 ? -1.f : 1.f;
    for (int dx = 0; dx <= (i % 2 ? 32 : 22) && !r.active; ++dx) {
      float x = ((i % 2 ? 38 : 14) + dx) * side;
      for (int z = 5; z >= -5; --z)
        if (place({x, 0, i % 2 ? float(z) : -float(z)})) break;
    }
  }
}
} // namespace
void Sim::init(const MatchConfig& cfg) {
  cfg_ = cfg;
  rng = Rng(cfg.seed);
  s = MatchState{};
  runtime_ = Runtime{};
  events_.clear();
  ops_.clear();
  events_.reserve(4096);
  ops_.reserve(1024);
  world.init(cfg.seed);
  s.phase = PH_PLAYING;
  bool taken[NUM_HERO_KITS] = {};
  for (auto& slot : cfg.slots)
    if (slot.kit < NUM_HERO_KITS) taken[slot.kit] = true;
  SimOps op(*this);
  for (int i = 0; i < MAX_HEROES; i++) {
    memory_[i] = {};
    prevButtons_[i] = 0;
    in_[i] = {};
    idle_[i] = {};
    auto& h = s.heroes[i];
    h.team = i < TEAM_SIZE ? BLUE : RED;
    h.isBot = cfg.slots[i].isBot;
    h.kit = cfg.slots[i].kit;
    if (h.kit >= NUM_HERO_KITS) {
      int available[NUM_HERO_KITS], n = 0;
      for (int k = 0; k < NUM_HERO_KITS; k++)
        if (!taken[k]) available[n++] = k;
      h.kit = u8(available[rng.below(n)]);
      taken[h.kit] = true;
    }
    auto& d = heroDef(h.kit);
    h.maxHp = d.hp;
    h.moveSpeed = d.moveSpeed;
    h.power = d.power;
    h.armor = d.armor;
    op.respawn(i, true);
    in_[i].yaw = h.mv.yaw;
    in_[i].aim = h.aim;
  }
  constexpr float xs[] = {26, 48, 72}, health[] = {5200, 6100, 7400};
  for (int i = 0; i < MAX_STRUCTURES; i++) {
    auto& x = s.structures[i];
    x.alive = 1;
    x.team = i < 3 ? BLUE : RED;
    x.type = i % 3;
    x.vulnerable = x.type == SX_OUTER;
    x.pos = {-teamDir(x.team) * xs[x.type], 0, 0};
    x.pos.y = std::max(-1.f, world.groundY(x.pos.x, 0, 4));
    x.hp = x.maxHp = health[x.type];
    x.yaw = x.team == BLUE ? 0 : PI;
  }
  placeRelics(s, world);
}
void Sim::setInput(int i, const InputCmd& in) {
  if (i < 0 || i >= MAX_HEROES) return;
  InputCmd c = in;
  auto sane = [](float x, float limit) { return std::isfinite(x) ? clamp(x, -limit, limit) : 0.f; };
  c.moveX = sane(c.moveX, 1);
  c.moveZ = sane(c.moveZ, 1);
  c.yaw = sane(c.yaw, 100000);
  c.pitch = sane(c.pitch, PI / 2);
  c.aim = {sane(c.aim.x, 200), sane(c.aim.y, 200), sane(c.aim.z, 200)};
  Idle& idle = idle_[i];
  if (!s.heroes[i].isBot || idle.away) {
    const InputCmd& p = idle.last;
    bool touched = c.buttons != p.buttons || std::fabs(c.moveX) + std::fabs(c.moveZ) > .05f ||
                   std::fabs(c.yaw - p.yaw) + std::fabs(c.pitch - p.pitch) > .002f;
    idle.last = c;
    if (touched) {
      if (idle.away) setBot(i, false);
      idle.since = s.tick;
    }
    if (idle.away) return;  // the bot is driving
  }
  in_[i] = c;
}
void Sim::setBot(int i, bool b) {
  if (i < 0 || i >= MAX_HEROES || s.heroes[i].isBot == b) return;
  s.heroes[i].isBot = b;
  idle_[i].away = false;
  idle_[i].since = s.tick;
  memory_[i] = {};
  in_[i] = {};
  prevButtons_[i] = 0;
}
void SimOps::respawn(EntityId i, bool initial) {
  auto& h = s.heroes[i];
  auto& hist = rt.heroes[i];
  h.alive = 1;
  h.hp = h.maxHp;
  h.shield = 0;
  h.mv = {};
  h.anim = AN_IDLE;
  h.animTick = now;
  h.respawnAt = 0;
  h.passive = 0;
  h.comboStep = 0;
  h.lastHitBy = ID_NONE;
  h.lastHitTick = 0;
  hist.controlReady = hist.hurt = hist.lastBasic = 0;
  hist.dragged = ID_NONE;
  hist.struck = {};
  for (auto& tick : hist.hurtBy) tick = 0;
  for (auto& st : h.status) st = {};
  h.mv.pos = {-80 * teamDir(h.team), 0, (float(i % TEAM_SIZE) - 2) * 1.65f};
  float ground = w.groundY(h.mv.pos.x, h.mv.pos.z, 5);
  if (ground < -3) {
    sim.terrain({OP_HEAL, MT_GRASS, h.mv.pos, 5});
    ground = 0;
  }
  h.mv.pos.y = ground + (h.kit == SERAPH ? .4f : 0) + .1f;
  h.mv.yaw = h.team == BLUE ? 0 : PI;
  h.aim = h.mv.pos + dirFromYawPitch(h.mv.yaw, 0) * 20;
  hist.safe = h.mv.pos;
  if (initial)
    for (int k = 0; k < SLOT_COUNT; k++) {
      h.cdTicks[k] = secs(k == SLOT_DASH ? 7 : heroDef(h.kit).ability[k].cooldown);
      h.charges[k] = k == SLOT_DASH ? 1 : heroDef(h.kit).ability[k].charges;
    }
  if (!initial) {
    event(EV_RESPAWN, from(i), h.mv.pos, 0, i);
    if (has(h, FORTIFY)) shield(from(i), i, h.maxHp * .2f, 1200);
  }
}
void SimOps::heroStep(EntityId i) {
  auto& h = s.heroes[i];
  auto& hist = rt.heroes[i];
  auto& m = h.mv;
  auto& input = sim.in_[i];
  h.lastSeq = input.seq;
  u16 pressed = input.buttons & ~sim.prevButtons_[i];
  sim.prevButtons_[i] = input.buttons;
  if (now % TICK_HZ == 0) xp(i, 1.68f);
  offer(i, pressed);
  for (int k = 0; k < SLOT_COUNT; k++)
    if (now >= h.readyAt[k] && !h.charges[k] && !(k == 1 && hist.recharge)) h.charges[k] = 1;
  if (hist.recharge && now >= hist.recharge) {
    h.charges[1]++;
    hist.recharge = h.charges[1] < 2 ? now + secs(8) : 0;
    h.readyAt[1] = now;
  }
  if (!h.alive) {
    if (h.respawnAt && now >= h.respawnAt)
      respawn(i);
    else
      return;
  }
  for (auto& st : h.status) {
    if (st.type == ST_NONE) continue;
    if (st.until <= now) {
      if (st.type == ST_SHIELDED) h.shield = 0;
      st = {};
      continue;
    }
    if (now % 15 == 0) {
      if (st.type == ST_BURN) damage(from(st.src, hist.burnSlot), i, st.mag, false);
      if (st.type == ST_REGEN) heal(from(st.src), i, st.mag);
      if (!h.alive) return;
    }
  }
  if (now % 15 == 0) {
    if (distXZ(m.pos, {-80 * teamDir(h.team), 0, 0}) < 6) heal(from(i), i, h.maxHp * .14f);
    if (h.kit == THORNE && m.grounded) {
      auto soil = w.raycast(m.pos + up(.25f), -up(1), .65f);
      if (soil.hit && soil.block < 0 && soil.mat != MT_WOOD && soil.mat != MT_MASONRY)
        heal(from(i), i, h.maxHp * .012f);
    }
    if (now >= hist.hurt + secs(5)) heal(from(i), i, h.maxHp * .016f);
    if (has(h, SECOND_WIND) && now >= hist.hurt + secs(5)) heal(from(i), i, h.maxHp * .02f);
    if (h.kit == BRAKKA && m.grounded)
      for (auto& c : rt.craters)
        if (c.until > now && distance(m.pos, c.pos) < c.radius + 3) {
          status(from(i), i, ST_ARMOR, .8f, 25);
          break;
        }
  }
  if (now > hist.lastBasic + secs(1.6f)) h.comboStep = 0;
  if (h.kit == CINDER9 && now > hist.lastBasic + secs(.35f)) h.passive = std::max(0.f, h.passive - DT);
  if (sundering(s) && !active(h, ST_LOW_GRAVITY, now))
    status(from(i), i, ST_LOW_GRAVITY, (s.sunderStart + SUNDER_TICKS - now) * DT);
  h.aim = input.aim;
  m.yaw = input.yaw;
  m.pitch = input.pitch;
  if (pressed & BTN_PING) {
    s.pings[h.team] = {h.aim, now, i};
    event(EV_PING, from(i), h.aim);
  }
  bool stunned = active(h, ST_STUN, now) || active(h, ST_AIRBORNE, now);
  bool rooted = active(h, ST_ROOT, now);
  if (!stunned && now >= h.castUntil && now >= m.dashUntil) {
    for (int k = 4; k >= 0; k--) {
      if (k == 0 ? !(input.buttons & BTN_BASIC) : !(pressed & (1 << k))) continue;
      if (k == 4 && h.level < 5) continue;
      if (rooted && ((h.kit == BRAKKA && k >= 3) || (h.kit == NYX && (k == 1 || k == 4)) ||
                     ((h.kit == ODESSA || h.kit == CINDER9) && k == 3) ||
                     ((h.kit == VOLTA || h.kit == PIP) && k == 2) || (h.kit == KITSURA && k == 1)))
        continue;
      if (h.kit == SERAPH && k == 1 && h.readyAt[k] > now) {
        for (auto& q : s.projectiles)
          if (q.alive && q.owner == i && q.kit == SERAPH && q.slot == 1) {
            event(EV_CAST, from(i, 1, 1), m.pos, 4, ID_NONE, normalize(q.vel));
            q.dieTick = now;
            break;
          }
        continue;
      }
      if (now >= h.readyAt[k] && h.charges[k]) {
        cast(i, u8(k));
        break;
      }
    }
  }
  if (!h.alive) return;
  auto p = moveParamsFor(h, now);
  bool dash = p.canDash && (input.buttons & BTN_DASH) && !m.dashHeld && now >= m.dashUntil;
  Vec3 start = m.pos;
  float falling = -m.vel.y;
  bool grounded = m.grounded;
  int jumps = m.jumps;
  if (h.kit == BRAKKA && h.castSlot == 3 && now < h.castUntil && now < m.dashUntil && now % 2 == 0)
    carve(from(i, 3), m.pos + up(1.55f) + m.dashVel * DT, 1.55f, normalize(m.dashVel));
  stepMovement(m, input, p, w, now, DT);
  slideRoundStructures(m.pos, m.vel, p.radius, s);
  if (dash) {
    auto a = from(i, SLOT_DASH);
    h.readyAt[SLOT_DASH] = now + secs(7);
    h.charges[SLOT_DASH] = 0;
    if (!heroDef(h.kit).ranged) status(a, i, ST_ARMOR, 2, 55);
    event(EV_DASH, a, start, 5, ID_NONE, normalize(m.dashVel));
    if (has(h, AFTERBURNER)) blast(a, start, 3, h.power, 1.4f, 8);
    if (has(h, QUICKDRAW)) {
      h.readyAt[0] = now;
      h.charges[0] = 1;
      status(a, i, ST_ATTACK_SPEED, 2, .45f);
    }
    if (has(h, MASON)) sim.terrain({OP_HEAL, MT_GRASS, start + m.dashVel * .2f, 3});
    if (has(h, DEMOLITION)) wall(from(i, SLOT_DASH, 22), start - normalize(m.dashVel), normalize(m.dashVel), 1);
  }
  if (m.jumps > jumps) {
    event(EV_JUMP, from(i), start, m.vel.y, i, up(1));
    if (has(h, BLAST_BOOTS)) blast(from(i, SLOT_DASH, 23), start, 3, h.power * .4f, 0, 9);
  }
  if (!grounded && m.grounded) event(EV_LAND, from(i), m.pos, std::max(0.f, falling), i, up(1));
  dashHit(i, start);
  if (m.grounded && m.pos.y > -4) hist.safe = m.pos;
  if (sundering(s) && m.pos.y < -.5f) {
    // Keep feet clear of the surface as the replacement island assembles.
    m.pos.y = (now >= s.sunderStart + SUNDER_WARN + SUNDER_BLAST) ? 1.f : -.5f;
    m.vel.y = 4;
  } else if (m.pos.y < RIFT_KILL_Y) {
    if (has(h, LIFELINE) && !hist.saved) {
      hist.saved = true;
      m.pos = hist.safe + up(1);
      m.vel = up(13);
      m.dashUntil = h.castUntil = 0;
      blast(from(i, SLOT_DASH, 24), m.pos, 6, h.power * 2, 0, 18);
    } else {
      die(i, {}, true);
      return;
    }
  }
  for (auto& r : s.pickups)
    if (r.active && h.hp < h.maxHp && distance(m.pos, r.pos) < (has(h, MAGNET) ? 6 : 1.85f)) {
      r.active = 0;
      r.respawnAt = now + secs(40);
      event(EV_PICKUP, from(i), r.pos, .35f * h.maxHp, i);
      for (int j = 0; j < MAX_HEROES; j++)
        if (i == j || (has(h, POCKET_SUN) && team(i) == team(j) && distXZ(m.pos, body(j).pos) < 7))
          heal(from(i), j, s.heroes[j].maxHp * .35f);
    }
  if (stunned || (now >= h.castUntil && (h.anim < AN_BASIC_A || h.anim > AN_ULT || now >= h.animTick + secs(.31f)))) {
    u8 anim = stunned                        ? AN_STUN
              : now < m.dashUntil            ? AN_DASH
              : !m.grounded                  ? (m.vel.y > 0 ? AN_JUMP : AN_FALL)
              : lengthSq(flat(m.vel)) > .25f ? AN_RUN
                                             : AN_IDLE;
    if (anim != h.anim) {
      h.anim = anim;
      h.animTick = now;
    }
  }
}
void Sim::step(bool thinkBots) {
  events_.clear();
  ops_.clear();
  if (s.phase != PH_PLAYING) return;
  s.tick++;
  SimOps op(*this);
  op.timeline();
  if (s.phase == PH_PLAYING) {
    for (int i = 0; thinkBots && i < MAX_HEROES; i++) {
      if (cfg_.standIn && !s.heroes[i].isBot && s.tick > idle_[i].since + secs(IDLE_SECONDS)) {
        setBot(i, true);
        idle_[i].away = true;
      }
      if (!s.heroes[i].isBot) continue;
      InputCmd bot = botThink(s, world, i, cfg_.difficulty, memory_[i], rng);
      if (idle_[i].away) {
        bot.seq = idle_[i].last.seq;  // keep acknowledging the client's own inputs
        in_[i] = bot;
      } else
        setInput(i, bot);
    }
    for (int i = 0; i < MAX_HEROES && s.phase == PH_PLAYING; i++) op.heroStep(i);
    if (s.phase == PH_PLAYING) op.minions();
    if (s.phase == PH_PLAYING) op.towers();
    if (s.phase == PH_PLAYING) op.titan();
    if (s.phase == PH_PLAYING) op.missiles();
    if (s.phase == PH_PLAYING) op.zones();
  }
  world.step(s.tick);
  placeRelics(s, world);
}
} // namespace sg
