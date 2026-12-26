#include "client/session.h"
#include "net/protocol.h"

namespace sg {
namespace {
using namespace net;
constexpr double MS = 1000. / TICK_HZ;
constexpr size_t QUEUE = MAX_SAVE / CHUNK_SIZE + 128;
const MatchState blank;
struct Tick {
  std::vector<TerrainOp> ops;
  std::vector<GameEvent> events;
  u32 hash = 0;
  u8 epoch = 0;
  bool check = false;

  bool edits(Reader& r, bool sunder) {
    epoch = sunder ? r.byte() : 0;
    size_t count = r.word();
    if (!r.ok || count > r.b.size() / 38 || epoch > 3)
      return false;
    ops.resize(count);
    for (auto& op : ops)
      if (!decodeOp(r, op))
        return false;
    return true;
  }
  void apply(World& w, u32 tick) {
    if (epoch)
      w.beginSundering(epoch, tick);
    for (auto& op : ops)
      w.apply(op);
    w.step(tick);
  }
};
struct Sent {
  InputCmd cmd;
  double at = 0;
};

class NetSession final : public NetSessionBase {
  int me;
  void (*send)(const u8*, size_t);
  World w;
  MatchState snapshots[HISTORY], scratch;
  Tick queue[QUEUE];
  InputCmd intent;
  u16 pressed = 0;
  u8 castAnim = AN_IDLE;
  u32 castAt = 0, castSeq = 0;
  bool releaseJoinEvents = false;
  Sent inputs[64];
  Bytes tx, save;
  MoveState predicted, previous;
  Vec3 correction;
  double last = -1, acc = 0, render = 0, arrival = -1, jitter = 0, ping = 0;
  u32 seq = 0, echoed = 0, latest = 0, received = 0, applied = 0, join = 0, seed = 0;
  size_t total = 0;
  bool needSync = false, loading = false, fallback = false, predicting = false;
  MatchState& state(u32 tick) { return snapshots[tick / 2 % HISTORY]; }

  bool restore() {
    if (!fallback)
      return w.deserialize(save.data(), save.size());
    w.init(seed);
    Reader r{save};
    u32 tick = 0;
    Tick batch;
    while (!r.b.empty()) {
      u32 at = r.number();
      if (at <= tick || at > join || !batch.edits(r, r.byte() != 0))
        return false;
      while (++tick < at)
        w.step(tick);
      batch.apply(w, tick);
    }
    while (tick < join)
      w.step(++tick);
    return r.done();
  }

  bool read(Reader r) {
    if (r.byte() != VERSION || r.byte() != FRAME)
      return false;
    u8 flags = r.byte();
    u32 tick = r.number(), base = r.number(), ack = r.number();
    if (!r.ok || !tick || tick > 100000 || flags >= 32)
      return false;
    if (flags & BEGIN) {
      if (!(flags & SAVE_PART))
        return false;
      seed = r.number();
      fallback = r.byte() != 0;
      total = r.number();
      if (!r.ok || total > MAX_SAVE)
        return false;
      save.clear();
      save.reserve(total);
      join = tick;
      received = tick - 1;
      applied = tick - 1;
      latest = 0;
      needSync = false;
      loading = true;
      predicting = false;
      arrival = -1;
      render = tick;
      castAnim = AN_IDLE;
      releaseJoinEvents = true;
    }
    const bool tail =
        loading && tick == received && flags == SAVE_PART && latest == tick && state(latest).phase == PH_ENDED;
    if (needSync || !join || (!tail && tick != received + 1) || tick - applied >= QUEUE)
      return false;
    if (flags & SAVE_PART) {
      size_t n = r.word();
      if (!loading || n > CHUNK_SIZE || n > total - save.size())
        return false;
      auto bytes = r.take(n);
      if (!r.ok)
        return false;
      save.insert(save.end(), bytes.begin(), bytes.end());
    } else if (loading)
      return false;
    if (tail) {
      if (!r.done())
        return false;
      if (save.size() == total) {
        if (!restore())
          return false;
        w.events().clear();
        applied = join;
        loading = false;
      }
      return true;
    }
    Tick& item = queue[tick % QUEUE];
    if (!item.edits(r, flags & SUNDER))
      return false;
    size_t count = r.word();
    if (count > r.b.size() / 24)
      return false;
    item.events.resize(count);
    for (auto& e : item.events)
      if (!decodeEvent(r, e) || e.tick > tick)
        return false;
    item.check = flags & HASH;
    if (item.check)
      item.hash = r.number();
    if (flags & SNAP) {
      if (base && (base < join || base >= tick || state(base).tick != base))
        return false;
      scratch = base ? state(base) : blank;
      if (!decodeSnapshot(r, scratch, me) || scratch.tick != tick)
        return false;
    }
    if (!r.done())
      return false;
    if (loading && total == save.size()) {
      if (!restore())
        return false;
      w.events().clear();
      applied = join;
      loading = false;
      if (tick == join && item.check && item.hash != w.hash())
        return false;
    }
    if (flags & SNAP) {
      state(tick) = scratch;
      latest = tick;
    }
    received = tick;
    if (arrival >= 0)
      jitter += .08 * (std::abs(last - arrival - MS) - jitter);
    arrival = last;
    const auto& sent = inputs[ack % 64];
    if (ack > echoed && sent.cmd.seq == ack) {
      double sample = std::max(0., last - sent.at + MS * .5);
      ping = ping ? ping + .15 * (sample - ping) : sample;
      echoed = ack;
    }
    return true;
  }

  // Track the server timeline at packet arrival. Vary playout by jitter and
  // slew the clock toward the target without ever rewinding the World.
  void present(double now, double dt) {
    double delay = clamp(2.25 + 2 * jitter / MS, 2.25, 7.);
    double target = received + clamp((now - arrival) / MS, 0., 3.) - delay;
    double delta = dt / MS;
    double rate = clamp(1. + (target - render) * .12, .8, 1.2);
    bool ended = state(latest).phase == PH_ENDED;
    if (target > render + 8 || ended)
      render = ended ? latest : target;
    else
      render += delta * rate;
    render = std::min(render, double(latest));
    // Spread remeshing and edit playback over frames on recovery.
    render = std::min(render, double(applied + 4));
    if (releaseJoinEvents) {
      const auto& first = queue[join % QUEUE].events;
      if (join + 12 >= latest)
        events.insert(events.end(), first.begin(), first.end());
      releaseJoinEvents = false;
    }
    while (applied < u32(render)) {
      ++applied;
      auto& batch = queue[applied % QUEUE];
      batch.apply(w, applied);
      if (batch.check && batch.hash != w.hash()) {
        needSync = true;
        return;
      }
      if (applied + 12 >= latest)
        events.insert(events.end(), batch.events.begin(), batch.events.end());
      else
        w.events().clear();
    }
    u32 hi = latest;
    while (hi >= join + 2 && hi - 2 >= render && state(hi - 2).tick == hi - 2)
      hi -= 2;
    u32 lo = hi;
    if (hi > join && state(hi - 1).tick == hi - 1)
      lo = hi - 1;
    else if (hi >= join + 2 && state(hi - 2).tick == hi - 2)
      lo = hi - 2;
    // A long join can outrun the snapshot ring. Keep the prior view until
    // the World catches up to the oldest pair still available.
    if (render + 2 < lo)
      return;
    a_ = state(lo);
    b_ = state(hi);
    alpha_ = hi == lo ? 1.f : saturate(float((render - lo) / (hi - lo)));
  }

  // Visual anticipation only. Damage, cooldowns, VFX and audio are authoritative.
  void previewCast() {
    auto& h = b_.heroes[me];
    if (!h.alive || h.anim == AN_STUN || h.anim == AN_DASH || b_.phase != PH_PLAYING ||
        (h.anim >= AN_BASIC_A && h.anim <= AN_ULT) || h.lastSeq >= castSeq || seq > castSeq + 8)
      castAnim = AN_IDLE;
    if (castAnim != AN_IDLE) {
      h.anim = castAnim;
      h.animTick = castAt;
    }
  }

  void predict(double dt, bool advanced) {
    const auto& h = state(latest).heroes[me];
    if (!h.alive || !b_.heroes[me].alive || h.isBot || state(latest).phase == PH_ENDED) {
      predicting = false;
      return;
    }
    // Always replay from authoritative velocity, including knockback. Forced
    // motion stays in stepMovement. Smooth only the displayed error.
    MoveState old = predicted;
    predicted = previous = h.mv;
    u32 first = std::max(h.lastSeq, seq > 10 ? seq - 10 : 0);
    for (u32 n = first; n < seq; ++n) {
      previous = predicted;
      const InputCmd& cmd = inputs[(n + 1) % 64].cmd;
      u32 t = latest + n - first + 1;
      stepMovement(predicted, cmd, moveParamsFor(h, t), w, t, DT);
      slideRoundStructures(predicted.pos, predicted.vel, moveParamsFor(h, t).radius, b_);
    }
    correction *= std::exp(-float(dt) * .018f);
    if (predicting && advanced) {
      Vec3 error = old.pos - previous.pos;
      if (lengthSq(error) < 9.f)
        correction += error;
      else
        correction = {};
    } else if (predicting) {
      Vec3 error = old.pos - predicted.pos;
      if (lengthSq(error) < 9.f)
        correction += error;
      else
        correction = {};
    } else
      correction = {};
    if (lengthSq(correction) > 2.25f)
      correction = normalize(correction) * 1.5f;
    predicting = true;
  }

public:
  NetSession(int slot, void (*callback)(const u8*, size_t)) : me(clamp(slot, 0, TEAM_SIZE - 1)), send(callback) {
    w.init(1);
    tx.reserve(INPUT_SIZE);
    events.reserve(128);
    // The camera queries heroDef even before the first snapshot.
    b_.heroes[me].kit = a_.heroes[me].kit = BRAKKA;
  }
  World& world() override { return w; }
  int localHero() const override { return me; }
  int pingMs() const override { return int(std::round(ping)); }
  MoveState localMove() const override {
    if (!predicting)
      return b_.heroes[me].mv;
    MoveState m = predicted;
    m.pos = lerp(previous.pos, predicted.pos, saturate(float(acc / MS))) + correction;
    return m;
  }
  void setInput(const InputCmd& in) override {
    u16 edge = in.buttons & ~intent.buttons;
    pressed |= edge;
    intent = in;
    if (!latest || loading || needSync)
      return;
    const Hero& h = state(latest).heroes[me];
    for (int slot = SLOT_ULT; slot >= SLOT_BASIC; --slot) {
      if (!(edge & (1 << slot)) || h.readyAt[slot] > latest || h.castUntil > latest ||
          (slot == SLOT_ULT && h.level < 5))
        continue;
      castAnim = slot == SLOT_BASIC ? u8(AN_BASIC_A) : u8(AN_CAST_1 + slot - 1);
      castAt = u32(render);
      castSeq = seq + 1;
      break;
    }
  }
  void receive(const u8* data, size_t len) override {
    if (!data || len > MAX_FRAME || !read({{data, len}}))
      needSync = true;
  }
  void update(double now) override {
    double dt = last < 0 ? 0 : std::max(0., now - last);
    last = now;
    if (dt > 500) {
      dt = 0;
      acc = MS;
      pressed = 0;
      jitter = 0;
      if (join && !loading && (!latest || state(latest).phase != PH_ENDED))
        needSync = true;
    }
    // Allow playout to drain, but the frozen server no longer consumes inputs.
    const bool ended = latest && state(latest).phase == PH_ENDED;
    acc = ended ? 0 : std::min(acc + dt, 4 * MS);
    bool advanced = false;
    while (acc + 1e-6 >= MS) {
      acc -= MS;
      advanced = true;
      auto& entry = inputs[++seq % 64];
      entry = {intent, now};
      entry.cmd.seq = seq;
      entry.cmd.buttons |= pressed;
      pressed = 0;
      encodeInput(tx, {entry.cmd, latest, needSync});
      if (send)
        send(tx.data(), tx.size());
    }
    if (needSync || loading || !latest)
      return;
    present(now, dt);
    predict(dt, advanced);
    previewCast();
  }
};
} // namespace

std::unique_ptr<NetSessionBase> makeNetSession(int slot, void (*send)(const u8*, size_t)) {
  return std::make_unique<NetSession>(slot, send);
}
} // namespace sg
