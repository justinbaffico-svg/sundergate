// Run after scripts/build.sh web. Workers freeze the clock inside a tick, so
// measure the same WASM entrypoints outside the Worker with a monotonic clock.
import createServer from "../server/wasm/sg_server.mjs";
import { readFile } from "node:fs/promises";
import assert from "node:assert/strict";

const wasm = await WebAssembly.compile(await readFile(new URL("../server/wasm/sg_server.wasm", import.meta.url)));
const g = await createServer({
  instantiateWasm(imports, ready) {
    const inst = new WebAssembly.Instance(wasm, imports);
    ready(inst, wasm);
    return inst.exports;
  },
});
const input = Buffer.alloc(25),
  ptr = g._srv_buffer();
g.HEAPU8.set([0, 1, 2, 3, 4], ptr);
g._srv_init(1234567, 1, ptr);
for (let i = 0; i < 5; i++) g._srv_human(i, 1);
input[0] = input[1] = 1;
const times = [],
  bytes = [0, 0, 0, 0, 0];
const runs = Number(process.argv[2] || 1200);
let baseline = 0;
for (let tick = 1; tick <= runs + 60; ++tick) {
  input.writeUInt32LE(tick, 3);
  input.writeUInt32LE(Math.max(0, ((tick - 4) >> 1) * 2), 7);
  const start = performance.now();
  for (let i = 0; i < 5; i++) {
    input.writeInt8(tick < 365 ? 127 : Math.round(100 * Math.sin(tick * 0.05 + i)), 11);
    input.writeInt16LE(Math.round(Math.cos(tick * 0.04 + i) * 900), 17);
    input.writeInt16LE((i - 2) * 128, 21);
    input.writeUInt16LE(1 | ((tick + 5 * i) % 59 === 0 ? 254 : 0), 23);
    g.HEAPU8.set(input, ptr);
    assert(g._srv_input(i, 25));
  }
  const ended = g._srv_step();
  for (let i = 0; i < 5; ++i) {
    g._srv_frame(i);
    if (tick > 60) bytes[i] += g._srv_size();
  }
  if (tick > 60) times.push(performance.now() - start);
  if (ended) break;
  if (tick === 60) baseline = g.HEAPU8.length;
}
times.sort((a, b) => a - b);
const mean = times.reduce((a, b) => a + b, 0) / times.length;
console.log(
  `${times.length} ticks incl. 5 inputs + sim + 5 encodes, WASM heap ${baseline / 1048576} -> ${g.HEAPU8.length / 1048576} MiB`,
);
console.log(
  `mean ${mean.toFixed(3)} ms, p95 ${times[Math.floor(times.length * 0.95)].toFixed(3)} ms, max ${times.at(-1).toFixed(3)} ms`,
);
console.log("kB/s per client", bytes.map((n) => ((n * 30) / times.length / 1000).toFixed(2)).join(" "));
