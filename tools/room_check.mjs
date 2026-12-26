// Exercise lobby ownership across a disconnect and token reclaim on local Wrangler.
import assert from "node:assert/strict";
import WebSocket from "ws";
const origin = new URL(process.argv[2] || "http://localhost:8787").origin;
const response = await fetch(origin + "/api/rooms", { method: "POST" });
assert.equal(response.status, 200);
const { code } = await response.json();
const sockets = [];
const send = (ws, msg) => ws.send(JSON.stringify(msg));
function until(ws, test) {
  return new Promise((resolve, reject) => {
    const timer = setTimeout(() => reject(Error("Room response timeout")), 4000);
    function read(data, binary) {
      if (binary) return;
      const msg = JSON.parse(data);
      if (!test(msg)) return;
      clearTimeout(timer);
      ws.off("message", read);
      resolve(msg);
    }
    ws.on("message", read);
  });
}
function join(name, token) {
  const ws = new WebSocket(origin.replace("http", "ws") + "/ws/" + code, { origin });
  sockets.push(ws);
  ws.once("open", () => send(ws, { t: "hello", name, token }));
  return ws;
}
try {
  const a = join("Host");
  const { token } = await until(a, m => m.t === "welcome");
  send(a, { t: "pick", kit: 4 });
  await until(a, m => m.t === "lobby" && m.players[0].kit === 4);
  const b = join("Guest");
  await until(b, m => m.t === "lobby");
  a.close();
  await until(b, m => m.t === "lobby" && !m.players[0].connected);
  send(b, { t: "pick", kit: 4 });
  await until(b, m => m.t === "lobby" && m.players[1].kit === 4);
  const c = join("Host", token);
  const { players, host } = await until(c, m => m.t === "lobby");
  assert.equal(host, players[1].id);
  const picks = players.map(p => p.kit);
  console.log("Kits after reconnect", picks);
  assert.deepEqual(picks, [-1, 4]);
} finally {
  for (const ws of sockets) ws.close();
}
