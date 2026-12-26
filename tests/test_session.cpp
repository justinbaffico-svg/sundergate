#include "test.h"
#include "client/session.h"
#include "net/protocol.h"
#include "server/server_api.h"
using namespace sg;

TEST(session_subtick_press) {
  MatchConfig cfg;
  cfg.slots[0] = {BRAKKA, 0};
  auto solo = makeLocalSession(cfg, 0);
  static net::Input wire;
  auto online = makeNetSession(0, [](const u8* p, size_t n) {
    CHECK(net::decodeInput({{p, n}}, wire));
  });
  for (Session* session : {solo.get(), static_cast<Session*>(online.get())}) {
    session->update(0);
    InputCmd cmd;
    cmd.buttons = BTN_PING;
    session->setInput(cmd);
    session->update(7);
    session->setInput({});
    session->update(35);
  }
  CHECK(wire.cmd.buttons == BTN_PING);
  int pings = 0;
  for (const auto& e : solo->events) pings += e.type == EV_PING && e.src == 0;
  CHECK(pings == 1);
  online->update(70);
  CHECK(!wire.cmd.buttons);
  solo->update(70);
  CHECK(solo->cur().heroes[0].lastSeq == 2);
}

TEST(session_terminal_rejoin) {
  srv_init(1, 1, nullptr);
  while (!srv_step() && srv_tick() < secs(1201)) {}
  CHECK(serverForTest().s.phase == PH_ENDED);
  srv_human(0, 1);
  static int sends;
  sends = 0;
  auto client = makeNetSession(0, [](const u8*, size_t) { ++sends; });
  do {
    const u8* frame = srv_frame(0);
    client->receive(frame, srv_size());
  } while (srv_pending(0));
  for (int i = 0; i <= 60; ++i) client->update(i * (1000. / 60));
  CHECK(client->cur().phase == PH_ENDED);
  CHECK(client->cur().winner == serverForTest().s.winner);
  CHECK(client->world().hash() == srv_hash());
  int results = 0;
  for (const auto& e : client->events) results += e.type == EV_MATCH_END;
  CHECK(results == 1);
  printf("  %d input packets during one second on results\n", sends);
  CHECK(sends == 0);
}
