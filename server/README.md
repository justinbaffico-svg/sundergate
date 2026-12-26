# Sundergate multiplayer

Run from the repository root with Node, CMake, Ninja and Emscripten available.

```sh
npm i
scripts/build.sh native && build-native/sg_tests net
scripts/build.sh web
node tools/net_bench.mjs 12000
npx wrangler dev --local
```

In a second terminal, run the ordered WebSocket probe. It creates one real room.
The last client joins the match in progress. Halfway through, the host disconnects,
another player becomes host and the original player reclaims the same slot.

```sh
node tools/net_bot.mjs --url http://localhost:8787 --players 5 --seconds 75 --latency 50 --jitter 18 --disconnect --late
```

Latency and jitter are per direction in milliseconds. Pass a deployed origin
to `--url` only for an intentional live probe. The script measures binary
payload bytes, excluding WebSocket, TLS and lobby overhead. Node uses the
`ws` package already installed by Wrangler. The separate benchmark uses the
same built server WASM and times five inputs, one step and five encodes after
60 warmup ticks. It excludes Worker/transport overhead. Workers do not
advance their wall clock inside a tick.

## Room policy

Room creation is limited to three active leases and 25 new rooms per IP per
rolling day, with 200 creations per rolling day across all IPs. The SQLite
registry holds only creation leases, which expire after 150 minutes for
concurrency accounting and are pruned on the next creation after a day.
Local Wrangler persists these limits across restarts. Use a fresh
`--persist-to` directory for isolated local test runs. An empty room releases
its lease after 60 seconds. A match pauses while nobody is loaded. The lobby
and Sim live in memory and do not survive a Worker restart or deployment.

The host may start with unready members. A disconnected seat is immediately
bot-controlled. Reclaim uses the welcome token, which should stay private to
that browser and room. Empty seats are assigned first. If all seats have been
used, a new player may take the oldest disconnected seat after 15 seconds.
A playing connection idle for 20 seconds closes and must rejoin with its token.
A rematch returns the group to the lobby with fresh picks.

## Protocol v1

The public JSON and bridge API are in [CONTRACTS.md](../docs/CONTRACTS.md).
After `start`, create a fresh net session and send `loaded` on that socket.
Message boundaries are significant. Integers are little-endian.

* Client packets are 25 bytes. Version 1, kind 1, resync bit, u32 input
  sequence, u32 last decoded snapshot tick, two signed move bytes, two signed
  i16 angles in 1/10000 radians, three signed i16 aim coordinates in 1/128 m,
  and a u16 held-button mask. The simulation consumes at most one intent per tick.
* Each server tick sends version 1, kind 2, flags, u32 tick, u32 snapshot
  baseline, u32 last consumed input sequence. Flags are snapshot (1), hash (2),
  World chunk (4), join start (8) and Sundering (16).
* Join start adds u32 seed, u8 fallback mode and u32 total save size. Each
  chunk has a u16 length and up to 8192 bytes. The save includes the join
  tick. The client buffers subsequent edits until the save is complete.
  When the match ends, any remaining chunks use the terminal tick and only
  the World chunk flag, without another edit/event stream.
* Normal ticks carry an optional next epoch, u16 count and lossless edits,
  u16 count and presentation events, optional u32 World hash, then an optional
  snapshot. The client applies the epoch and edits before World::step.
* Snapshots use a 32-entry ring at 15 Hz. Baseline zero is default state.
  See [protocol.cpp](../src/net/protocol.cpp) for group masks, sparse entity
  indices, quantization and private fields. A missing baseline, bad stream,
  mismatched hash or suspended tab requests a fresh transfer. Rejoin resets
  input sequence and snapshot history. Empty World serialization selects
  seed-and-edit replay for the skeleton build only.
