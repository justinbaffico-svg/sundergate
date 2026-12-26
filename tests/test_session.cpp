#include "test.h"
#include "client/session.h"
#include "net/protocol.h"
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
