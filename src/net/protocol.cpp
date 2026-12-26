#include "net/protocol.h"
#include <bit>
#include <cstring>

namespace sg::net {
namespace {
u16 quant(float v, float scale) {
  return u16(i16(std::round(clamp(v * scale, -32767.f, 32767.f))));
}
float unquant(u16 n, float scale) {
  return i16(n) / scale;
}
void vec(Writer w, Vec3 v, float scale) {
  w.word(quant(v.x, scale));
  w.word(quant(v.y, scale));
  w.word(quant(v.z, scale));
}
Vec3 vec(Reader& r, float scale) {
  return {unquant(r.word(), scale), unquant(r.word(), scale), unquant(r.word(), scale)};
}
void real(Writer w, float f) {
  w.number(std::bit_cast<u32>(f));
}
float real(Reader& r) {
  float v = std::bit_cast<float>(r.number());
  if (!std::isfinite(v) || std::abs(v) > 1e9f)
    r.ok = false;
  return v;
}
} // namespace

void encodeInput(Bytes& bytes, const Input& in) {
  bytes.clear();
  Writer w{bytes};
  const auto& c = in.cmd;
  w.byte(VERSION);
  w.byte(INPUT);
  w.byte(in.resync);
  w.number(c.seq);
  w.number(in.ack);
  w.byte(u8(quant(clamp(c.moveX, -1.f, 1.f), 127)));
  w.byte(u8(quant(clamp(c.moveZ, -1.f, 1.f), 127)));
  w.word(quant(wrapAngle(c.yaw), 10000));
  w.word(quant(clamp(c.pitch, -PI / 2, PI / 2), 10000));
  vec(w, c.aim, 128);
  w.word(c.buttons);
}
bool decodeInput(Reader r, Input& in) {
  if (r.b.size() != INPUT_SIZE || r.byte() != VERSION || r.byte() != INPUT)
    return false;
  u8 flags = r.byte();
  in.resync = flags == 1;
  auto& c = in.cmd;
  c.seq = r.number();
  in.ack = r.number();
  c.moveX = i8(r.byte()) / 127.f;
  c.moveZ = i8(r.byte()) / 127.f;
  float d = std::sqrt(c.moveX * c.moveX + c.moveZ * c.moveZ);
  if (d > 1) {
    c.moveX /= d;
    c.moveZ /= d;
  }
  c.yaw = unquant(r.word(), 10000);
  c.pitch = unquant(r.word(), 10000);
  c.aim = vec(r, 128);
  c.buttons = r.word();
  return r.done() && flags <= 1 && c.seq && std::abs(c.yaw) <= 3.142f && std::abs(c.pitch) <= 1.571f &&
         c.buttons < 2048;
}

namespace {
// A record is a mask followed by changed groups in declaration order. Masks
// are one byte for small entities and four for heroes. Only changed records
// appear in each array, in increasing index order, terminated with 255.
// Compare original values (before rounding) against the acknowledged state.
// Pointers always refer to fields in the same MatchState, never temporaries.
struct Output {
  Writer w;
  const MatchState &current, &base;
  size_t maskPos = 0;
  u32 mask = 0, bit = 0;
  bool force = false;
  void start(int width) {
    force = false;
    mask = bit = 0;
    maskPos = w.b.size();
    w.b.resize(maskPos + width);
  }
  void finish(int width) {
    for (int i = 0; i < width; ++i)
      w.b[maskPos + i] = u8(mask >> (8 * i));
  }
  template <class T> bool changed(const T& x) const {
    size_t offset = reinterpret_cast<uintptr_t>(&x) - reinterpret_cast<uintptr_t>(&current);
    return std::memcmp(&x, reinterpret_cast<const u8*>(&base) + offset, sizeof(x)) != 0;
  }
  void put(u8 x) { w.byte(x); }
  void put(u16 x) { w.word(x); }
  void put(u32 x) { w.number(x); }
  void put(float x) { real(w, x); }
  void put(Vec3 x) { vec(w, x, 128); }
  template <class T, size_t N> void put(const T (&a)[N]) {
    for (auto& x : a)
      put(x);
  }
  template <class... T> void operator()(const T&... x) {
    u32 flag = 1u << bit++;
    if (force || (changed(x) || ...)) {
      mask |= flag;
      (put(x), ...);
    }
  }
  void active(const u8& x) {
    (*this)(x);
    force = changed(x);
  }
  void angle(const float& x) {
    u32 flag = 1u << bit++;
    if (changed(x)) {
      mask |= flag;
      w.word(quant(wrapAngle(x), 10000));
    }
  }
  template <class T, size_t N, class F> void array(const T (&a)[N], F record, int width = 1) {
    static_assert(N < 255);
    for (size_t i = 0; i < N; i++) {
      if (!changed(a[i]))
        continue;
      w.byte(u8(i));
      start(width);
      record(a[i], int(i));
      finish(width);
      if (!mask)
        w.b.resize(maskPos - 1);
    }
    w.byte(255);
  }
};
struct Patch {
  Reader& r;
  u32 mask = 0, bit = 0;
  void start(int width) {
    bit = 0;
    mask = width == 1 ? r.byte() : r.number();
  }
  void finish(int) {
    if (bit < 32 && (mask >> bit))
      r.ok = false;
  }
  void get(u8& x) { x = r.byte(); }
  void get(u16& x) { x = r.word(); }
  void get(u32& x) { x = r.number(); }
  void get(float& x) { x = real(r); }
  void get(Vec3& x) { x = vec(r, 128); }
  template <class T, size_t N> void get(T (&a)[N]) {
    for (auto& x : a)
      get(x);
  }
  template <class... T> void operator()(T&... x) {
    if (mask & (1u << bit++))
      (get(x), ...);
  }
  void active(u8& x) { (*this)(x); }
  void angle(float& x) {
    if (mask & (1u << bit++))
      x = unquant(r.word(), 10000);
  }
  template <class T, size_t N, class F> void array(T (&a)[N], F record, int width = 1) {
    int last = -1;
    while (r.ok) {
      u8 i = r.byte();
      if (i == 255)
        break;
      if (i >= N || i <= last) {
        r.ok = false;
        break;
      }
      last = i;
      start(width);
      record(a[i], int(i));
      finish(width);
    }
  }
};

// Structured bindings deliberately fail compilation when a field is added,
// even when it fits in padding. Unvisited bindings are simulation-only.
template <class IO, class State> void schema(IO& io, State& s, int owner) {
  auto& [tick, phase, winner, sudden, start, end, depth, epoch, sunder, kills, heroes, minions, projectiles, zones,
         structures, pickups, titan, pings] = s;
  io.start(1);
  io(tick);
  io(phase, winner, sudden);
  io(start, end);
  io(depth);
  io(epoch, sunder);
  io(kills);
  // Use the two remaining header mask bits. Unpinged frames stay byte-identical.
  for (auto& ping : pings) {
    auto& [pos, when, sender] = ping;
    io(pos, when, sender);
  }
  io.finish(1);
  io.array(
      heroes,
      [&](auto& h, int i) {
        auto& [kit, team, bot, alive, anim, at, mv, aim, hp, maxHp, shield, speed, power, armor, attackSpeed, level, xp,
               xpNext, ready, cd, charges, status, passive, cast, slot, combo, aug, count, offer, queued, respawn,
               lastHit, lastHitTick, k, d, a, outs, streak, dmg, taken, healed, terrain, seq] = h;

        io(kit, team, bot, alive);
        io(anim, at);
        io(mv.pos);
        io(mv.vel);
        io.angle(mv.yaw);
        io.angle(mv.pitch);
        io(hp);
        io(maxHp, shield);
        io(level);
        io(cast, slot);
        io(respawn);
        io(k, d, a, outs, streak);
        io(dmg, healed, terrain);
        for (auto& st : status) {
          auto& [type, src, mag, until] = st;
          io(type, mag, until);
        }
        if (i == owner) {
          // Both the base and the shared movement implementation are buildable.
          if constexpr (requires { mv.jumpUntil; }) {
            auto& [pos, vel, yaw, pitch, ground, jumps, dash, dashVel, coyote, until, jumpHeld, dashHeld] = mv;
            io(ground, jumps, coyote, until, jumpHeld, dashHeld);
            io(dash, dashVel);
          } else {
            auto& [pos, vel, yaw, pitch, ground, jumps, dash, dashVel, coyote] = mv;
            io(ground, jumps, coyote);
            io(dash, dashVel);
          }
          io(speed, attackSpeed);
          io(xp, xpNext);
          io(ready);
          io(cd, charges);
          io(passive);
          io(aug, count, offer, queued);
          io(seq);
        }
      },
      4);
  io.array(minions, [&](auto& m, int) {
    auto& [alive, team, type, anim, at, pos, vel, yaw, hp, maxHp, ground, target, attack, slow, stun] = m;
    io(alive, team, type);
    io(anim, at);
    io(pos);
    io(vel);
    io.angle(yaw);
    io(hp);
    io(maxHp);
  });
  io.array(projectiles, [&](auto& p, int) {
    auto& [alive, team, kit, slot, sub, source, target, pos, vel, gravity, radius, carve, damage, born, die, hits,
           serial] = p;
    io.active(alive);
    if (alive) {
      io(team, kit, slot, sub, source, target, serial);
      io(pos);
      io(vel);
      io(gravity, radius);
      io(born, die);
    }
  });
  io.array(zones, [&](auto& z, int) {
    auto& [alive, team, kit, slot, sub, source, pos, dir, radius, len, hp, born, die, pulse, serial] = z;
    io.active(alive);
    if (alive) {
      io(team, kit, slot, sub, source, serial);
      io(pos);
      io(dir);
      io(radius, len);
      io(hp);
      io(born, die);
    }
  });
  io.array(structures, [&](auto& x, int) {
    auto& [alive, team, type, vulnerable, pos, hp, maxHp, target, attack, yaw] = x;
    io(alive, team, type, vulnerable);
    io(pos);
    io(hp);
    io(maxHp);
    io(target);
    io.angle(yaw);
  });
  io.array(pickups, [&](auto& p, int) {
    auto& [active, pos, respawn] = p;
    io(active, respawn);
    io(pos);
  });
  auto& [alive, team, anim, at, pos, vel, yaw, hp, maxHp, target, attack] = titan;
  io.start(1);
  io(alive, team);
  io(anim, at);
  io(pos);
  io(vel);
  io.angle(yaw);
  io(hp);
  io(maxHp);
  io(target);
  io.finish(1);
}
} // namespace

void encodeSnapshot(Writer w, const MatchState& s, const MatchState& base, int owner) {
  Output out{w, s, base};
  schema(out, s, owner);
}
bool decodeSnapshot(Reader& r, MatchState& s, int owner) {
  Patch patch{r};
  schema(patch, s, owner);
  if (!r.ok || s.phase > PH_ENDED || s.winner > NEUTRAL || s.epoch > 3)
    return false;
  for (int t = 0; t < 2; ++t) {
    auto& ping = s.pings[t];
    if (ping.tick > s.tick || (ping.tick ? !isHero(ping.hero) || ping.hero / TEAM_SIZE != t : ping.hero != ID_NONE))
      return false;
  }
  for (auto& h : s.heroes) {
    if ((h.kit >= NUM_HERO_KITS && h.kit != KIT_NONE) || h.team > RED || h.anim >= AN_COUNT ||
        h.augmentCount > MAX_AUGMENTS || !(h.maxHp > 0))
      return false;
    for (auto& st : h.status)
      if (st.type > ST_SHIELDED)
        return false;
  }
  for (auto& m : s.minions)
    if (m.type > MN_SIEGE || m.team > RED || m.anim >= AN_COUNT)
      return false;
  for (auto& x : s.structures)
    if (x.type > SX_GATE || x.team > RED)
      return false;
  return s.titan.anim < AN_COUNT && s.titan.team <= NEUTRAL;
}

// Terrain is lossless, unlike presentation data. Even rounding the direction
// slightly could select a different voxel on a chunk boundary.
void encodeOp(Writer w, const TerrainOp& op) {
  auto& [kind, mat, p, radius, power, d, until] = op;
  w.byte(kind);
  w.byte(mat);
  for (float f : {p.x, p.y, p.z, radius, power, d.x, d.y, d.z})
    real(w, f);
  w.number(until);
}
bool decodeOp(Reader& r, TerrainOp& op) {
  op.kind = r.byte();
  op.mat = r.byte();
  op.pos = {real(r), real(r), real(r)};
  op.radius = real(r);
  op.power = real(r);
  op.dir = {real(r), real(r), real(r)};
  op.until = r.number();
  return r.ok && op.kind <= OP_HEAL && op.mat < MT_COUNT;
}
void encodeEvent(Writer w, const GameEvent& e) {
  auto& [type, kit, slot, sub, team, src, dst, p, q, d, value, tick] = e;
  w.byte(type);
  w.byte(kit);
  w.byte(slot);
  w.byte(sub);
  w.byte(team);
  w.word(src);
  w.word(dst);
  vec(w, p, 128);
  u8 flags = (lengthSq(q) > 0 ? 1 : 0) | (lengthSq(d) > 0 ? 2 : 0);
  w.byte(flags);
  if (flags & 1)
    vec(w, q, 128);
  if (flags & 2)
    vec(w, d, 1024);
  real(w, value);
  w.number(tick);
}
bool decodeEvent(Reader& r, GameEvent& e) {
  e.type = r.byte();
  e.kit = r.byte();
  e.slot = r.byte();
  e.sub = r.byte();
  e.team = r.byte();
  e.src = r.word();
  e.dst = r.word();
  e.pos = vec(r, 128);
  u8 flags = r.byte();
  e.pos2 = flags & 1 ? vec(r, 128) : Vec3{};
  e.dir = flags & 2 ? vec(r, 1024) : Vec3{};
  e.value = real(r);
  e.tick = r.number();
  return r.ok && flags <= 3 && e.type <= EV_PING && e.team <= NEUTRAL;
}
} // namespace sg::net
