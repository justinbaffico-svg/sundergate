// Deterministic captures for before/after pairs: fixed seed and a virtual 60 Hz clock, so two builds show the same fight at the same instant.
//   node tools/stage.mjs outPrefix --kit 7 --seed 11 --at 16,18.2 [--skip s] [--dist dist] [--mobile] [--quality q] [--size WxH] [--nohud] [--lose t] [--eval js]
//   node tools/stage.mjs outPrefix --perf 10 [--throttle 4]     real clock instead: frame CPU time over the last 10 s, after `--at` seconds; --uncapped lifts vsync, so fps shows total cost
import { chromium } from "playwright-core"; import http from "node:http"; import fs from "node:fs"; import path from "node:path";
const a = process.argv.slice(2), out = a[0], has = n => a.includes("--" + n), opt = (n, d) => { const i = a.indexOf("--" + n); return i < 0 ? d : a[i + 1]; }, mob = has("mobile"), perf = +opt("perf", 0);
const root = path.resolve(opt("dist", "dist")), T = { ".html": "text/html", ".js": "text/javascript", ".css": "text/css", ".wasm": "application/wasm", ".svg": "image/svg+xml", ".png": "image/png" };
const srv = http.createServer((q, r) => { let p = path.join(root, new URL(q.url, "http://x").pathname); if (p.endsWith("/")) p += "index.html"; if (!fs.existsSync(p)) return r.writeHead(404).end(); r.writeHead(200, { "content-type": T[path.extname(p)] || "application/octet-stream", "content-length": fs.statSync(p).size }); fs.createReadStream(p).pipe(r); }); await new Promise(r => srv.listen(0, r));
const [w, h] = opt("size", mob ? "844x390" : "1600x900").split("x").map(Number);
const b = await chromium.launch({ channel: "chrome", headless: true, args: ["--use-angle=metal", "--enable-gpu", "--ignore-gpu-blocklist", ...(has("uncapped") ? ["--disable-frame-rate-limit", "--disable-gpu-vsync"] : [])] });
const ctx = await b.newContext({ viewport: { width: w, height: h }, deviceScaleFactor: +opt("dpr", mob ? 3 : 1), hasTouch: mob, isMobile: mob }), p = await ctx.newPage(); let bad = 0;
p.on("pageerror", e => { bad++; console.log("pageerror", e.message); }); p.on("console", m => { if (m.type() === "error" || /GL_|shader|INVALID/i.test(m.text())) { bad++; console.log(m.text()); } });
if (opt("quality")) await p.addInitScript(q => { try { localStorage.setItem("sundergate.settings.v1", JSON.stringify({ quality: q })); } catch {} }, +opt("quality"));
await p.addInitScript(() => {   // free-running until __virtual is set, then only __step() moves time
  const now = performance.now.bind(performance), raf = window.requestAnimationFrame.bind(window), q = []; let vt = 0; window.__ms = [];
  performance.now = () => window.__virtual ? vt : now();
  window.requestAnimationFrame = cb => { if (window.__virtual) return q.push(cb); return raf(t => { if (window.__virtual) return void q.push(cb); const s = now(); cb(t); const d = now() - s, m = window.__ms; if (window.__at === t && m.length) m[m.length - 1] += d; else m.push(d); window.__at = t; }); };
  window.__step = n => { for (let i = 0; i < n; i++) { vt += 1000 / 60; for (const cb of q.splice(0)) cb(vt); } }; window.__freeze = () => { vt = now(); window.__virtual = true; };
});
await p.goto(`http://localhost:${srv.address().port}`); await p.waitForFunction(() => globalThis.lastHud, null, { timeout: 90000 });
await p.locator("#btn-play-solo").click(); await p.waitForTimeout(800); await p.locator("[data-kit]").nth(+opt("kit", 0)).click(); await p.waitForTimeout(1500); if (has("select")) await p.screenshot({ path: `${out}-select.png` });
const o = (k, v) => p.evaluate(([k, v]) => M.ccall("sg_option", null, ["string", "string"], [k, v]), [k, String(v)]);
if (opt("quality")) await o("quality", opt("quality")); await p.locator("#btn-heroes-start").click(); await p.waitForTimeout(400);
await p.addStyleTag({ content: (has("nohud") ? "body > *:not(:has(#game)):not(#game){visibility:hidden!important}" : "") + "[class*=lock],[id*=lock]{display:none!important}" });
if (!perf) { await p.evaluate(() => __freeze()); await p.waitForTimeout(100); }
await p.evaluate(([k, s]) => M._sg_start_solo(k, 1, s), [+opt("kit", 0), +opt("seed", 11)]); await o("autopilot", 1); if (opt("skip")) await o("skip", opt("skip"));
if (opt("eval")) await p.evaluate(opt("eval")); if (opt("throttle")) await (await ctx.newCDPSession(p)).send("Emulation.setCPUThrottlingRate", { rate: +opt("throttle") });
if (perf) { await p.waitForTimeout(+opt("at", "8") * 1000); await p.evaluate(() => { __ms.length = 0; }); await p.waitForTimeout(perf * 1000); const m = (await p.evaluate(() => __ms)).sort((x, y) => x - y), q = f => m[Math.min(m.length - 1, Math.floor(m.length * f))]?.toFixed(2); await p.screenshot({ path: `${out}-perf.png` });
  console.log(JSON.stringify({ out, frames: m.length, fps: +(m.length / perf).toFixed(1), cpuMean: +(m.reduce((x, y) => x + y, 0) / m.length).toFixed(2), p50: q(.5), p95: q(.95), p99: q(.99), canvas: await p.evaluate(() => { const c = document.querySelector("#game"); return c.width + "x" + c.height; }) })); }
else if (has("cost")) {   // --cost from,to: CPU + GPU milliseconds of every frame of that stretch, each finished with a readback; compare minima over repeats
  const [from, to] = opt("cost").split(",").map(Number); await p.evaluate(n => { for (let i = 0; i < n; i++) __step(1); }, Math.round(from * 60));
  const ms = await p.evaluate(n => { const g = document.querySelector("#game").getContext("webgl2"), px = new Uint8Array(4), out = [], now = Performance.prototype.now.bind(performance); g.readPixels(0, 0, 1, 1, g.RGBA, g.UNSIGNED_BYTE, px); for (let i = 0; i < n; i++) { const t = now(); __step(1); g.readPixels(0, 0, 1, 1, g.RGBA, g.UNSIGNED_BYTE, px); out.push(+(now() - t).toFixed(2)); } return out; }, Math.round((to - from) * 60)); console.log(JSON.stringify(ms)); }
else { let n = 0; const lose = +opt("lose", -1); let lost = false; for (const s of opt("at", "12").split(",").map(Number)) { const run = async to => { while (n < to) { const k = Math.min(30, to - n); await p.evaluate(k => __step(k), k); n += k; } };
    if (lose >= 0 && !lost && s >= lose) { lost = true; await run(Math.round(lose * 60)); await p.evaluate(async () => { const g = document.querySelector("#game").getContext("webgl2"), x = g.getExtension("WEBGL_lose_context"); x.loseContext(); await new Promise(r => setTimeout(r, 200)); __step(5); x.restoreContext(); await new Promise(r => setTimeout(r, 600)); }); }
    await run(Math.round(s * 60)); await p.waitForTimeout(60); await p.screenshot({ path: `${out}-${s}.png` }); console.log(out, s, JSON.stringify(await p.evaluate(() => { const h = lastHud, m = h.me; return { t: h.t, e: h.epoch, alive: m?.alive, hp: m?.hp, near: h.heroes.filter(x => x.alive && x.team !== m.team && Math.hypot(x.x - h.heroes[m.i].x, x.z - h.heroes[m.i].z) < 14).length }; }))); } }
await b.close(); srv.close(); process.exit(bad ? 1 : 0);
