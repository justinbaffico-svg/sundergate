// Plays a solo match through the real menus with a bot at the wheel and captures frames.
//   node tools/play.mjs outPrefix --kit 7 [--mobile] [--quality 0..3] [--skip seconds] [--at 5,10,15] [--size 1600x900] [--url http://...] [--burst n]
import { chromium } from "playwright-core"; import http from "node:http"; import fs from "node:fs"; import path from "node:path";
const a = process.argv.slice(2), out = a[0], opt = (n, d) => { const i = a.indexOf("--" + n); return i < 0 ? d : a[i + 1]; }, mob = a.includes("--mobile");
let url = opt("url"), srv; if (!url) { const root = path.resolve("dist"), T = { ".html": "text/html", ".js": "text/javascript", ".css": "text/css", ".wasm": "application/wasm", ".svg": "image/svg+xml", ".png": "image/png" };
  srv = http.createServer((q, r) => { let p = path.join(root, new URL(q.url, "http://x").pathname); if (p.endsWith("/")) p += "index.html"; if (!fs.existsSync(p)) return r.writeHead(404).end(); r.writeHead(200, { "content-type": T[path.extname(p)] || "application/octet-stream", "content-length": fs.statSync(p).size }); fs.createReadStream(p).pipe(r); }); await new Promise(r => srv.listen(0, r)); url = `http://localhost:${srv.address().port}`; }
const [w, h] = opt("size", mob ? "844x390" : "1600x900").split("x").map(Number);
const b = await chromium.launch({ channel: "chrome", headless: true, args: ["--use-angle=metal", "--enable-gpu", "--ignore-gpu-blocklist"] });
const p = await (await b.newContext({ viewport: { width: w, height: h }, deviceScaleFactor: mob ? 2 : 1, hasTouch: mob, isMobile: mob })).newPage(); let bad = 0;
p.on("pageerror", e => { bad++; console.log("pageerror", e.message); }); p.on("console", m => (m.type() === "error" || /GL_|shader/i.test(m.text())) && console.log(m.text()));
await p.goto(url); await p.waitForFunction(() => globalThis.lastHud, null, { timeout: 90000 });
await p.locator("#btn-play-solo").click(); await p.waitForTimeout(1500); if (a.includes("--select")) await p.screenshot({ path: `${out}-select.png` });
await p.locator("[data-kit]").nth(+opt("kit", 0)).click({ timeout: 4000 }).catch(() => console.log("no hero tile")); await p.waitForTimeout(1200); if (a.includes("--select")) await p.screenshot({ path: `${out}-select2.png` });
await p.locator("#btn-heroes-start").click(); await p.waitForTimeout(500); const o = (k, v) => p.evaluate(([k, v]) => M.ccall("sg_option", null, ["string", "string"], [k, v]), [k, String(v)]);
if (opt("quality")) await o("quality", opt("quality")); await o("autopilot", 1); if (opt("skip")) await o("skip", opt("skip"));
if (a.includes("--clean")) await p.addStyleTag({ content: "#hud-lock-hint{display:none!important}" });
// --hunt N: save up to N frames, only while the hero is alive and healthy in a fight, or (--sunder) while the world is being torn apart.
if (opt("hunt")) { let n = 0, last = -9; const t0 = Date.now(); while (n < +opt("hunt") && Date.now() - t0 < +opt("limit", 90) * 1000) { await p.waitForTimeout(250);
  const h = await p.evaluate(() => { const h = lastHud, m = h.me, x = h.heroes[m.i].x; return { t: h.t, s: h.sunder, ok: m.alive && m.hp > m.maxHp * .35, foes: h.heroes.filter(q => q.team !== m.team && q.alive && Math.abs(q.x - x) < 16).length }; });
  if ((a.includes("--sunder") ? h.s > .3 && h.s < .85 : h.ok && h.foes >= 2 && !h.s) && h.t - last > (a.includes("--sunder") ? .7 : 2.5)) { last = h.t; await p.screenshot({ path: `${out}-h${n}.png` }); console.log(n, JSON.stringify(h)); n++; } }
  await b.close(); srv?.close(); process.exit(0); }
let t = 0; for (const s of opt("at", "6,12").split(",").map(Number)) { await p.waitForTimeout(Math.max(0, s - t) * 1000); t = s; await p.screenshot({ path: `${out}-${s}.png` });
  console.log(s, JSON.stringify(await p.evaluate(() => { const h = lastHud; return { fps: h.fps, t: h.t, epoch: h.epoch, depth: h.depth, score: h.score, k: h.me?.kills, d: h.me?.deaths, hp: h.me?.hp, lvl: h.me?.level }; }))); }
await b.close(); srv?.close(); process.exit(bad ? 1 : 0);
