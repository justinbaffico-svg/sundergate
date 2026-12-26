// Records the event stream of real solo fights (bot at the wheel) for tools/audio_test.mjs to replay offline.
//   node tools/audio_record.mjs [--kits 2,5,9] [--skip 150] [--seconds 60] [--out tools/audio_streams]      needs scripts/build.sh web
// Each file is gzipped JSON: {kit, seconds, log: [[t, "e", ...SG.event args] | [t, "w", ...SG.world args] | [t, "l", x, y, z, yaw] | [t, "h", hud] | [t, "s", state]]}.
import { chromium } from "playwright-core"; import http from "node:http"; import fs from "node:fs"; import path from "node:path"; import zlib from "node:zlib";
const a = process.argv.slice(2), opt = (n, d) => { const i = a.indexOf("--" + n); return i < 0 ? d : a[i + 1]; }, seconds = +opt("seconds", 60), out = opt("out", "tools/audio_streams");
const root = path.resolve("dist"), T = { ".html": "text/html", ".js": "text/javascript", ".css": "text/css", ".wasm": "application/wasm", ".svg": "image/svg+xml", ".m4a": "audio/mp4", ".json": "application/json" };
const srv = http.createServer((q, r) => { let p = path.join(root, new URL(q.url, "http://x").pathname); if (p.endsWith("/")) p += "index.html"; if (!fs.existsSync(p)) return r.writeHead(404).end(); r.writeHead(200, { "content-type": T[path.extname(p)] || "application/octet-stream", "content-length": fs.statSync(p).size }); fs.createReadStream(p).pipe(r); }); await new Promise(r => srv.listen(0, r));
const b = await chromium.launch({ channel: "chrome", headless: true, args: ["--use-angle=metal", "--enable-gpu", "--ignore-gpu-blocklist", "--mute-audio"] }); fs.mkdirSync(out, { recursive: true });
for (const kit of opt("kits", "2,5,9").split(",").map(Number)) {
  const p = await (await b.newContext({ viewport: { width: 960, height: 540 } })).newPage(); p.on("pageerror", e => console.log("pageerror", e.message));
  await p.goto(`http://localhost:${srv.address().port}`); await p.waitForFunction(() => globalThis.lastHud, null, { timeout: 90000 });
  await p.evaluate(() => { document.dispatchEvent(new Event("x")); M.ccall("sg_option", null, ["string", "string"], ["quality", "0"]); });
  await p.locator("#btn-play-solo").click(); await p.waitForTimeout(1200); await p.locator("[data-kit]").nth(kit).click(); await p.waitForTimeout(800); await p.locator("#btn-heroes-start").click(); await p.waitForTimeout(500);
  await p.evaluate(skip => { const o = (k, v) => M.ccall("sg_option", null, ["string", "string"], [k, String(v)]); o("autopilot", 1); if (skip > 0) o("skip", skip); }, +opt("skip", 150));
  await p.waitForTimeout(1500);
  const log = await p.evaluate(async seconds => {
    const log = [], t0 = performance.now(), n = v => typeof v === "number" ? Math.round(v * 100) / 100 : v, t = () => Math.round(performance.now() - t0) / 1000;
    const tap = (key, f) => { const was = SG[key]; SG[key] = (...a) => { f(...a); return was?.apply(SG, a); }; };
    tap("event", (...a) => log.push([t(), "e", ...a.map(n)])); tap("world", (...a) => log.push([t(), "w", ...a.map(n)])); tap("listener", (...a) => log.push([t(), "l", ...a.map(n)])); tap("state", s => log.push([t(), "s", s]));
    tap("hud", h => log.push([t(), "h", { t: h.t, epoch: h.epoch, sunder: h.sunder, suddenDeath: h.suddenDeath, phase: h.phase, winner: h.winner, me: h.me && { i: h.me.i, kit: h.me.kit, team: h.me.team, alive: h.me.alive, respawn: h.me.respawn, hp: h.me.hp, maxHp: h.me.maxHp, level: h.me.level, offer: h.me.offer }, heroes: h.heroes.map(x => ({ kit: x.kit, team: x.team, alive: x.alive, hp: x.hp, x: x.x, z: x.z })), structs: h.structs }]));
    await new Promise(r => setTimeout(r, seconds * 1000)); return log;
  }, seconds);
  const f = path.join(out, `kit${kit}.json.gz`); fs.writeFileSync(f, zlib.gzipSync(JSON.stringify({ kit, seconds, log }), { level: 9 }));
  const c = {}; for (const x of log) c[x[1]] = (c[x[1]] || 0) + 1; console.log(f, (fs.statSync(f).size / 1024).toFixed(0) + " KB", JSON.stringify(c)); await p.close();
}
await b.close(); srv.close();
