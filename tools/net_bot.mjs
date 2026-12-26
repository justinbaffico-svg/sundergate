// node tools/net_bot.mjs [--url http://localhost:8787] [--players 5] [--seconds 30]
//                        [--latency 50] [--jitter 15] [--disconnect] [--late]
// Latency and jitter are in ms ONE WAY. Disconnect drops the host halfway.
import { parseArgs } from "node:util";
import { setTimeout as sleep } from "node:timers/promises";
import assert from "node:assert/strict";
import WebSocket from "ws";

const { values: args } = parseArgs({
  options: {
    url: { type: "string", default: "http://localhost:8787" },
    players: { type: "string", default: "5" },
    seconds: { type: "string", default: "30" },
    latency: { type: "string", default: "0" },
    jitter: { type: "string", default: "0" },
    disconnect: { type: "boolean", default: false },
    late: { type: "boolean", default: false },
  },
});
const url = new URL(args.url).origin,
  count = +args.players,
  duration = +args.seconds;
assert(Number.isInteger(count) && count >= 1 && count <= 5 && duration >= 5);
assert(+args.latency >= 0 && +args.jitter >= 0);
const create = await fetch(url + "/api/rooms", { method: "POST", headers: { origin: url } });
assert(create.ok, `Room creation ${create.status} ${create.ok ? "" : await create.text()}`);
const { code } = await create.json();
assert(/^[A-Z]{5}$/.test(code));
console.log(`${url}/?room=${code}  ${count} players, ${duration}s`);
let failed,
  finished = false,
  host,
  migrated = false;
// One timer per direction. Two timers with the same deadline can fire in
// reverse order in Node, which would incorrectly simulate packet reordering.
function channel() {
  const queue = [];
  function flush() {
    while (!finished && !failed && queue.length) {
      const wait = queue[0].due - performance.now();
      if (wait > 0.5) {
        setTimeout(flush, wait);
        return;
      }
      try {
        queue.shift().fn();
      } catch (e) {
        failed = e;
      }
    }
  }
  return (fn) => {
    const due = performance.now() + Number(args.latency) + Number(args.jitter) * (2 * Math.random() - 1);
    queue.push({ due, fn });
    if (queue.length === 1) flush();
  };
}
async function waitFor(condition, ms = 10000) {
  const until = performance.now() + ms;
  while (!condition()) {
    if (failed) throw failed;
    if (performance.now() > until) throw Error("Timeout waiting for " + condition);
    await sleep(20);
  }
}
const initial = args.late && count > 1 ? count - 1 : count;
const players = Array.from({ length: count }, (_, i) => ({
  i,
  bytes: 0,
  frames: 0,
  gaps: [],
  elapsed: 0,
  ticks: 0,
  snaps: 0,
  deltas: 0,
  hashes: 0,
  joins: 0,
  acked: 0,
}));

function connect(p) {
  const ws = (p.ws = new WebSocket(url.replace(/^http/, "ws") + "/ws/" + code, { origin: url }));
  const up = channel(),
    down = channel();
  p.send = (msg) =>
    up(() => {
      if (ws.readyState === 1) ws.send(Buffer.isBuffer(msg) ? msg : JSON.stringify(msg));
    });
  let seq = 0,
    tick = 0,
    base = 0,
    last = 0,
    ack = 0,
    timer;
  const snaps = new Set();
  ws.on("open", () => p.send({ t: "hello", name: "Probe " + p.i, token: p.token }));
  ws.on("error", (e) => {
    if (!finished) failed = e;
  });
  ws.on("close", (status, reason) => {
    clearInterval(timer);
    if (!finished && ws === p.ws && !p.dropping) failed = Error(`client ${p.i} closed ${status} ${reason}`);
  });
  function input() {
    const b = Buffer.alloc(25);
    b[0] = b[1] = 1;
    b.writeUInt32LE(++seq, 3);
    b.writeUInt32LE(base, 7);
    const phase = seq * 0.04 + p.i;
    b.writeInt8(seq < 387 ? 115 : Math.round(92 * Math.sin(phase)), 11);
    b.writeInt8(Math.round(40 * Math.cos(phase)), 12);
    b.writeInt16LE(Math.round(Math.sin(phase) * 4200), 13);
    b.writeInt16LE(-900, 15);
    b.writeInt16LE(Math.round(128 * (6 + Math.sin(phase) * 5)), 17);
    b.writeInt16LE(Math.round(128 * (p.i - 2) * 2), 21);
    let buttons = 1;
    for (const [i, period] of [67, 123, 172, 301, 89, 211, 137].entries())
      if ((seq + p.i * 7) % period === 1) buttons |= 2 << i;
    b.writeUInt16LE(buttons, 23);
    p.send(b);
  }
  ws.on("message", (b, binary) =>
    down(() => {
      if (ws !== p.ws || p.dropping) return;
      if (!binary) {
        const m = JSON.parse(b);
        if (m.t === "error") throw Error(m.msg);
        if (m.t === "welcome") {
          if (p.id) {
            assert.equal(m.id, p.id);
            assert.equal(m.token, p.token);
          } else {
            p.id = m.id;
            p.token = m.token;
            if (p.i < initial) {
              p.send({ t: "pick", kit: p.i });
              p.send({ t: "ready", on: true });
            }
          }
        }
        if (m.t === "lobby") {
          p.lobby = m;
          if (host && m.host && m.host !== host) migrated = true;
        }
        if (m.t === "start") {
          assert.equal(m.slot, p.slot ?? m.slot);
          p.slot = m.slot;
          p.send({ t: "loaded" });
          timer = setInterval(input, 1000 / 30);
          input();
        }
        return;
      }
      const now = performance.now();
      assert(b.length >= 19 && b[0] === 1 && b[1] === 2);
      const flags = b[2],
        next = b.readUInt32LE(3),
        ref = b.readUInt32LE(7),
        echo = b.readUInt32LE(11);
      assert(echo >= ack && echo <= seq);
      ack = echo;
      if (ack) p.acked++;
      if (tick) {
        assert.equal(next, tick + 1);
        p.gaps.push(now - last);
        p.elapsed += now - last;
        p.ticks++;
      } else assert(flags & 8);
      p.bytes += b.length;
      ++p.frames;
      tick = next;
      last = now;
      let pos = 15;
      if (flags & 8) {
        ++p.joins;
        pos += 9;
        snaps.clear();
      }
      if (flags & 4) {
        const n = b.readUInt16LE(pos);
        assert(n <= 8192);
        pos += 2 + n;
      }
      if (flags & 16) pos++;
      pos += 2 + 38 * b.readUInt16LE(pos);
      const events = b.readUInt16LE(pos);
      pos += 2;
      for (let i = 0; i < events; i++) {
        const mask = b[pos + 15];
        assert(mask <= 3);
        pos += 24 + (mask & 1 ? 6 : 0) + (mask & 2 ? 6 : 0);
      }
      if (flags & 2) {
        b.readUInt32LE(pos);
        pos += 4;
        ++p.hashes;
      }
      if (flags & 1) {
        assert(!ref || snaps.has(ref));
        assert(b[pos] & 1);
        assert.equal(b.readUInt32LE(pos + 1), tick);
        snaps.add(tick);
        base = tick;
        ++p.snaps;
        if (ref) ++p.deltas;
      } else assert.equal(pos, b.length);
    }),
  );
}

try {
  connect(players[0]);
  await waitFor(() => players[0].id);
  host = players[0].id;
  for (const p of players.slice(1, initial)) connect(p);
  await waitFor(() => players[0].lobby?.players.filter((q) => q.ready).length === initial);
  const lookup = await (await fetch(url + "/api/rooms/" + code)).json();
  assert.equal(lookup.players, initial);
  players[0].send({ t: "start" });
  if (initial < count) {
    await waitFor(() => players[0].frames > 90);
    connect(players.at(-1));
  }
  await waitFor(() => players.every((p) => p.frames));
  const start = performance.now();
  if (args.disconnect) {
    await sleep(duration * 500);
    const p = players[0];
    p.dropping = true;
    p.ws.close();
    await sleep(800);
    p.dropping = false;
    connect(p);
    await waitFor(() => p.joins >= 2);
    if (count > 1) assert(migrated, "Host did not migrate");
  }
  await waitFor(() => performance.now() - start >= duration * 1000, duration * 1000 + 3000);
  if (failed) throw failed;
  for (const p of players) {
    p.gaps.sort((a, b) => a - b);
    const hz = (p.ticks * 1000) / p.elapsed;
    const pct = (n) => p.gaps[Math.floor((p.gaps.length - 1) * n)].toFixed(1);
    console.log(
      `slot ${p.slot}  ${(p.bytes / p.elapsed).toFixed(2)} kB/s  ${hz.toFixed(2)} Hz  gap p95/max ${pct(0.95)}/${pct(1)} ms  ${p.deltas}/${p.snaps} delta  ${p.hashes} hash  ${p.joins} join`,
    );
    assert(hz > 24 && hz < 36 && p.deltas && p.acked && p.frames > duration * 15);
    assert(p.snaps >= p.frames * 0.48 && p.hashes);
  }
  if (args.disconnect) console.log("Reclaimed slot and token" + (count > 1 ? ", host migrated" : ""));
} finally {
  finished = true;
  for (const p of players) p.ws?.close();
}
