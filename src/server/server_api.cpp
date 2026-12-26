#include "server/server_api.h"
#include "net/protocol.h"
#include <memory>
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#else
#define EMSCRIPTEN_KEEPALIVE
#endif

namespace {
using namespace sg;
using namespace sg::net;
bool valid(int i) {
  return i >= 0 && i < TEAM_SIZE;
}
struct Player {
  bool connected = false, join = true;
  u32 ack = 0, lastJoin = 0, lastInput = 0, received = 0;
  InputCmd pending[4]{}, held;
  int count = 0;
  std::shared_ptr<Bytes> save;
  size_t offset = 0;
  u32 lastFrame = 0;

  void input(const Input& in, u32 tick) {
    received = in.cmd.seq;
    if (in.ack > ack && in.ack >= lastJoin && in.ack <= tick)
      ack = in.ack;
    if (in.resync && !save && tick - lastJoin >= TICK_HZ)
      join = true;
    lastInput = tick;
    // Bound jitter latency. Drain redundant holds before dropping button edges.
    if (count == 4) {
      int drop = 0;
      while (drop < 3 && pending[drop].buttons != pending[drop + 1].buttons)
        ++drop;
      for (int j = drop; j < 3; ++j)
        pending[j] = pending[j + 1];
      --count;
    }
    pending[count++] = in.cmd;
  }
  InputCmd next(u32 tick) {
    if (count) {
      int n = 1;
      while (n < count && pending[n].buttons == pending[0].buttons)
        ++n;
      held = pending[n - 1];
      count -= n;
      for (int j = 0; j < count; ++j)
        pending[j] = pending[j + n];
    } else if (tick - lastInput > 6) {
      held.buttons = 0;
      held.moveX = held.moveZ = 0;
    }
    return held;
  }
};

struct Server {
  Sim sim;
  Player players[TEAM_SIZE];
  MatchState history[HISTORY], blank;
  Bytes out, stream, fallback;
  std::shared_ptr<Bytes> save;
  bool noSerializer = false, ended = false;
  u8 flags = 0;
  u32 hash = 0;

  void step() {
    for (int i = 0; i < TEAM_SIZE; ++i)
      if (players[i].connected)
        sim.setInput(i, players[i].next(sim.s.tick));
    sim.step();
    const auto& s = sim.s;
    ended = s.phase == PH_ENDED;
    flags = (s.tick % 2 == 0 || ended) ? SNAP : 0;
    if (s.tick == s.sunderStart && s.tick)
      flags |= SUNDER;
    if (s.tick % 90 == 0) {
      flags |= HASH;
      hash = sim.world.hash();
    }
    if (flags & SNAP)
      history[s.tick / 2 % HISTORY] = s;
    sim.world.dirtyChunks().clear();
    sim.world.events().clear();
    stream.clear();
    Writer w{stream};
    if (flags & SUNDER) {
      u8 next = s.epoch;
      for (auto& e : sim.events())
        if (e.type == EV_SUNDER_WARN)
          next = e.sub;
      w.byte(next);
    }
    w.word(u16(sim.ops().size()));
    for (auto& op : sim.ops())
      encodeOp(w, op);
    if (noSerializer && (!sim.ops().empty() || (flags & SUNDER))) {
      // Stand-in Worlds have no save format. Preserve sparse edits for them.
      Writer log{fallback};
      log.number(s.tick);
      log.byte(flags & SUNDER);
      fallback.insert(fallback.end(), stream.begin(), stream.end());
    }
    w.word(u16(sim.events().size()));
    for (auto& e : sim.events())
      encodeEvent(w, e);
    if (flags & HASH)
      w.number(hash);
    save.reset();
  }

  void frame(int i) {
    Player& p = players[i];
    const auto& s = sim.s;
    // An end-of-match save may span several chunks. Tail messages share
    // the frozen terminal tick and never replay its events or edits.
    bool tail = ended && p.lastFrame == s.tick && p.save;
    p.lastFrame = s.tick;
    u8 f = tail ? 0 : flags;
    if (p.join) {
      if (!save) {
        save = std::make_shared<Bytes>();
        save->reserve(65536);
        sim.world.serialize(*save);
        if (noSerializer)
          *save = fallback;
      }
      f |= BEGIN;
      p.join = false;
      p.ack = 0;
      p.offset = 0;
      p.save = save;
      p.lastJoin = s.tick;
    }
    if (p.save)
      f |= SAVE_PART;
    const MatchState& candidate = history[p.ack / 2 % HISTORY];
    const MatchState& base = candidate.tick == p.ack && p.ack < s.tick ? candidate : blank;
    out.clear();
    Writer w{out};
    w.byte(VERSION);
    w.byte(FRAME);
    w.byte(f);
    w.number(s.tick);
    w.number((f & SNAP) ? base.tick : 0);
    w.number(p.held.seq);
    if (f & BEGIN) {
      w.number(sim.config().seed);
      w.byte(noSerializer);
      w.number(u32(p.save->size()));
    }
    if (f & SAVE_PART) {
      size_t n = std::min(CHUNK_SIZE, p.save->size() - p.offset);
      w.word(u16(n));
      auto begin = p.save->begin() + p.offset;
      out.insert(out.end(), begin, begin + n);
      p.offset += n;
      if (p.offset == p.save->size())
        p.save.reset();
    }
    if (tail)
      return;
    out.insert(out.end(), stream.begin(), stream.end());
    if (f & SNAP)
      encodeSnapshot(w, s, base, i);
  }
};
std::unique_ptr<Server> server;
u8 input[INPUT_SIZE];
} // namespace

extern "C" {
EMSCRIPTEN_KEEPALIVE void srv_init(u32 seed, int difficulty, const u8* kits) {
  server.reset();
  server = std::make_unique<Server>();
  MatchConfig cfg;
  cfg.seed = seed;
  cfg.difficulty = u8(clamp(difficulty, 0, 3));
  for (int i = 0; i < TEAM_SIZE; ++i)
    if (kits && kits[i] < NUM_HERO_KITS)
      cfg.slots[i].kit = kits[i];
  server->sim.init(cfg);
  server->out.reserve(65536);
  server->stream.reserve(16384);
  server->sim.world.serialize(server->out);
  server->noSerializer = server->out.empty();
}
EMSCRIPTEN_KEEPALIVE void srv_human(int i, int active) {
  if (!server || !valid(i))
    return;
  auto& p = server->players[i];
  p = Player{};
  p.connected = active != 0;
  server->sim.setBot(i, !active);
  server->sim.setInput(i, {});
}
EMSCRIPTEN_KEEPALIVE u8* srv_buffer() {
  return input;
}
EMSCRIPTEN_KEEPALIVE int srv_input(int i, int len) {
  if (!server || !valid(i) || len != int(INPUT_SIZE))
    return 0;
  Player& p = server->players[i];
  Input msg;
  if (!p.connected || !decodeInput({input}, msg) || msg.cmd.seq <= p.received)
    return 0;
  p.input(msg, server->sim.s.tick);
  return 1;
}
EMSCRIPTEN_KEEPALIVE int srv_step() {
  if (!server)
    return -1;
  if (!server->ended)
    server->step();
  return server->ended;
}
EMSCRIPTEN_KEEPALIVE const u8* srv_frame(int i) {
  if (!server || !valid(i) || !server->players[i].connected)
    return nullptr;
  server->frame(i);
  return server->out.data();
}
EMSCRIPTEN_KEEPALIVE int srv_pending(int i) {
  return server && valid(i) && server->players[i].save != nullptr;
}
EMSCRIPTEN_KEEPALIVE int srv_size() {
  return server ? int(server->out.size()) : 0;
}
EMSCRIPTEN_KEEPALIVE u32 srv_tick() {
  return server ? server->sim.s.tick : 0;
}
EMSCRIPTEN_KEEPALIVE u32 srv_hash() {
  return server ? server->sim.world.hash() : 0;
}
EMSCRIPTEN_KEEPALIVE int srv_kit(int i) {
  return server && valid(i) ? server->sim.s.heroes[i].kit : -1;
}
}
#ifndef __EMSCRIPTEN__
const sg::Sim& sg::serverForTest() {
  return server->sim;
}
#endif
