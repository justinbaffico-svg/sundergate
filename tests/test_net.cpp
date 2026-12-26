#include "test.h"
#include "net/protocol.h"
#include "client/session.h"
#include "server/server_api.h"
#include <cstring>
#include <deque>
#include <random>

using namespace sg;
using namespace sg::net;
namespace {
Bytes packet;
void capture(const u8* data, size_t len) {
  packet.assign(data, data + len);
}
bool closeVec(Vec3 a, Vec3 b) {
  return distance(a, b) < .008f;
}
} // namespace

TEST(net_wire_fuzz) {
  std::mt19937 rng(4432);
  auto val = [&] { return float(int(rng() % 16000) - 8000) * .01f; };
  auto point = [&] { return Vec3{val(), val(), val()}; };
  Bytes bytes;
  for (int i = 1; i <= 2500; ++i) {
    Input in{{u32(i), val() / 120, val() / 120, val() * .03f, val() * .01f, point(), u16(rng() % 2048)},
             u32(i - 1),
             i % 3 == 0};
    encodeInput(bytes, in);
    CHECK(bytes.size() == INPUT_SIZE);
    Input out;
    CHECK(decodeInput({bytes}, out));
    CHECK(in.cmd.seq == out.cmd.seq && in.cmd.buttons == out.cmd.buttons && in.ack == out.ack &&
          in.resync == out.resync);
    CHECK(closeVec(in.cmd.aim, out.cmd.aim));
    CHECK(std::abs(in.cmd.yaw - out.cmd.yaw) < .0001f);
    CHECK(std::abs(in.cmd.moveZ - out.cmd.moveZ) < .005f);
    bytes[24] = 255;
    CHECK(!decodeInput({bytes}, out));
    TerrainOp op{u8(rng() % 4), u8(rng() % MT_COUNT), point(), val(), val(), point(), u32(i)}, copy;
    bytes.clear();
    encodeOp({bytes}, op);
    Reader ro{bytes};
    CHECK(decodeOp(ro, copy) && ro.done());
    CHECK(!distance(copy.pos, op.pos) && !distance(copy.dir, op.dir) && copy.power == op.power &&
          copy.until == op.until);
    GameEvent event{u8(rng() % (EV_PING + 1)), 3, 2, 1, RED, 23, 44, point(), point(), point() * .1f, val(), u32(i)}, e;
    bytes.clear();
    encodeEvent({bytes}, event);
    Reader re{bytes};
    CHECK(decodeEvent(re, e) && re.done());
    CHECK(e.tick == event.tick && e.value == event.value && e.type == event.type && closeVec(e.pos2, event.pos2));
  }
}

TEST(net_delta_fuzz) {
  std::mt19937 rng(164);
  MatchState s, base, decoded, blank, patched;
  Bytes bytes;
  auto point = [&] { return Vec3{float(rng() % 3333) / 101, 1.03f, float(rng() % 1214) / 79}; };
  for (int i = 1; i <= 1400; i++) {
    s.tick = i;
    if (i % 77 == 0) {
      base = blank;
      decoded = blank;
    }
    s.depth = i * .035f;
    s.epoch = i % 4;
    s.teamKills[1]++;
    auto& h = s.heroes[3];
    h.kit = PIP;
    h.alive = 1;
    h.lastSeq = i;
    h.hp = 123.4f;
    h.mv.pos = point();
    h.mv.vel = point();
    h.mv.yaw = i * .03f;
    h.readyAt[i % 6] = i + 1;
    h.cdTicks[i % 6] = 133;
    h.status[i % 10] = {ST_HASTE, 4, .5f, u32(i + 3)};
    h.passive = i;
    h.offer[0] = 4;
    h.dmgDealt = 22.f * i;
    h.augmentCount = i % 6;
    s.heroes[2].offer[0] = 42;
    s.heroes[2].lastSeq = 987;
    auto& m = s.minions[rng() % MAX_MINIONS];
    m.alive = 1;
    m.pos = point();
    m.hp = 100;
    auto& p = s.projectiles[rng() % MAX_PROJECTILES];
    p.alive = !p.alive;
    p.pos = point();
    p.serial++;
    auto& z = s.zones[rng() % MAX_ZONES];
    z.alive = !z.alive;
    z.dir = point();
    z.hp = i;
    s.structures[4].hp = i * 3;
    s.pickups[1].respawnAt = i * 4;
    s.titan.pos = point();
    if (i % 3) s.pings[i % 2] = {point(), s.tick, heroId((i % 2) * TEAM_SIZE + i % TEAM_SIZE)};
    bytes.clear();
    encodeSnapshot({bytes}, s, base, 3);
    Reader r{bytes};
    patched = decoded;
    CHECK(decodeSnapshot(r, patched, 3) && r.done());
    for (int team = 0; team < 2; team++)
      CHECK(patched.pings[team].tick == s.pings[team].tick && patched.pings[team].hero == s.pings[team].hero &&
            closeVec(patched.pings[team].pos, s.pings[team].pos));
    auto& q = patched.heroes[3];
    CHECK(patched.tick == s.tick && patched.depth == s.depth && patched.teamKills[1] == i);
    CHECK(closeVec(q.mv.pos, h.mv.pos) && closeVec(q.mv.vel, h.mv.vel) && q.lastSeq == h.lastSeq);
    CHECK(std::abs(wrapAngle(q.mv.yaw - h.mv.yaw)) < .0001f);
    CHECK(q.status[i % 10].until == u32(i + 3) && q.readyAt[i % 6] == u32(i + 1) && q.offer[0] == 4);
    CHECK(patched.heroes[2].lastSeq == 0 && patched.heroes[2].offer[0] == 255);
    CHECK(patched.structures[4].hp == i * 3 && patched.pickups[1].respawnAt == u32(i * 4) &&
          closeVec(s.titan.pos, patched.titan.pos));
    for (int j = 0; j < MAX_PROJECTILES; ++j) {
      const auto &x = s.projectiles[j], &y = patched.projectiles[j];
      CHECK(x.alive == y.alive && (!x.alive || (closeVec(x.pos, y.pos) && x.serial == y.serial)));
    }
    for (int j = 0; j < MAX_ZONES; ++j)
      CHECK(!s.zones[j].alive || (patched.zones[j].alive && closeVec(s.zones[j].dir, patched.zones[j].dir)));
    for (int j = 0; j < MAX_MINIONS; ++j)
      CHECK(closeVec(s.minions[j].pos, patched.minions[j].pos));
    if (rng() % 5 == 0) {
      base = s;
      decoded = patched;
    } // lost/delayed ACKs
  }
}

TEST(net_malformed) {
  std::mt19937 rng(775);
  Bytes bytes;
  auto client = makeNetSession(0, capture);
  MatchState s;
  for (int i = 0; i < 5000; i++) {
    bytes.resize(rng() % 1200);
    for (auto& b : bytes)
      b = u8(rng());
    if (bytes.size() > 24 && (i & 1)) {
      bytes[0] = VERSION;
      bytes[1] = FRAME;
      bytes[2] = BEGIN | SNAP | SAVE_PART;
      bytes[3] = 1;
      bytes[4] = bytes[5] = bytes[6] = 0;
    }
    Reader r{bytes};
    Input in;
    decodeInput(r, in);
    decodeSnapshot(r, s, 0);
    client->receive(bytes.data(), bytes.size());
  }
  client->receive(nullptr, MAX_FRAME + 1);
  srv_init(432, 1, nullptr);
  srv_human(0, 1);
  CHECK(!srv_input(-1, 25) && !srv_input(5, 25) && !srv_input(0, 26));
  srv_step();
  srv_step();
  auto frame = srv_frame(0);
  for (int n = 0; n < srv_size(); ++n)
    client->receive(frame, n);
  client->receive(frame, srv_size());
  client->update(0);
  client->update(34);
  CHECK(client->cur().tick == 2);
}

TEST(net_delayed_pipe) {
  srv_init(147, 1, nullptr);
  srv_human(0, 1);
  const int ticks = srv_hash() ? 10000 : 3200;
  auto client = makeNetSession(0, capture);
  std::deque<Bytes> up, down;
  std::vector<u32> hashes(ticks + 1);
  int compared = 0, joins = 0, events = 0, snapshots = 0, deltas = 0, predictions = 0;
  float worst = 0;
  double now = 0;
  packet.clear();
  client->update(now);
  for (int i = 1; i <= ticks; i++) {
    if (i == 1750) {
      srv_human(0, 0);
      CHECK(serverForTest().s.heroes[0].isBot);
      srv_human(0, 1);
      CHECK(!serverForTest().s.heroes[0].isBot);
      client = makeNetSession(0, capture);
      client->update(now);
      up.clear();
      down.clear();
    }
    InputCmd cmd;
    cmd.moveX = i % 24 < 12 ? .52f : -.52f;
    cmd.aim = {6, 0, 5};
    if (i > 240)
      cmd.buttons = BTN_BASIC;
    client->setInput(cmd);
    client->events.clear();
    client->world().events().clear();
    client->world().dirtyChunks().clear();
    packet.clear();
    now += i == 1200 ? 850 : 1000. / 30;
    client->update(now);
    CHECK(packet.size() == INPUT_SIZE);
    events += int(client->events.size());
    if (i % 11 != 0)
      up.push_back(packet);
    if (up.size() > 2) {
      std::memcpy(srv_buffer(), up.front().data(), INPUT_SIZE);
      CHECK(srv_input(0, INPUT_SIZE));
      up.pop_front();
    }
    const int ended = srv_step();
    hashes[i] = srv_hash();
    auto p = srv_frame(0);
    CHECK(p && srv_size() >= 19);
    Bytes msg(p, p + srv_size());
    if (msg[2] & BEGIN)
      ++joins;
    if (msg[2] & SNAP) {
      ++snapshots;
      if (msg[7] || msg[8])
        ++deltas;
    }
    if (i == 540) {
      Reader r{msg};
      r.take(15);
      if (msg[2] & SUNDER)
        r.byte();
      u16 n = r.word();
      r.take(38 * n);
      n = r.word();
      for (int j = 0; j < n; j++) {
        GameEvent e;
        CHECK(decodeEvent(r, e));
      }
      CHECK((msg[2] & HASH) && r.ok && r.b.size() >= 4);
      msg[msg.size() - r.b.size()] ^= 1; // mismatch must trigger a full save
    }
    down.push_back(std::move(msg));
    if (down.size() > 2) {
      client->receive(down.front().data(), down.front().size());
      down.pop_front();
    }
    auto lo = client->prev().tick, hi = client->cur().tick;
    CHECK(lo <= hi && client->alpha() >= 0 && client->alpha() <= 1);
    auto shown = lo + u32((hi - lo) * client->alpha());
    if (lo && hi > lo && i - shown <= 12 && i % 1750 > 18 && !(i >= 540 && i < 575) && !(i >= 1200 && i < 1230)) {
      CHECK(hashes[shown] == client->world().hash());
      ++compared;
    }
    if (i > 30 && i < 220 && client->cur().heroes[0].alive) {
      worst = std::max(worst, distance(client->localMove().pos, serverForTest().s.heroes[0].mv.pos));
      ++predictions;
    }
    if (ended)
      break;
  }
  CHECK(joins == 4 && compared > 2500 && events > 0 && snapshots > 1400 && deltas > 1300);
  CHECK(predictions > 160 && worst < 2 && client->pingMs() > 0);
  // Drain delivery and playout. Verify the grids themselves even with the
  // skeleton World whose hash() always returns zero.
  for (auto& msg : down)
    client->receive(msg.data(), msg.size());
  for (int i = 0; i < 12; ++i)
    client->update(now += 34);
  CHECK(client->cur().tick == srv_tick() && client->world().hash() == srv_hash());
  CHECK(!std::memcmp(client->world().densityGrid(), serverForTest().world.densityGrid(), GNX * GNY * GNZ));
  printf("  %d matching ticks, %d joins, %d events, max early prediction error %.3f m\n", compared, joins, events,
         worst);
}
