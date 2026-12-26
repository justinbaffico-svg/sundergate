// Screenshot the built game in headless Chrome with the real GPU.
//   node scripts/shot.mjs out.png [--url /path?query] [--wait 4] [--size 1280x720] [--mobile] [--quality 0..3]
//        [--solo kit] [--eval "js run in page before the wait"] [--at "2,5,9"  several shots at these seconds -> out-2.png ...]
// Serves dist/ itself. Prints console errors and the last HUD summary. Exit code 1 on page errors.
import { chromium } from "playwright-core"; import http from "node:http"; import fs from "node:fs"; import path from "node:path";
const a = process.argv.slice(2), out = a[0]?.startsWith("--") || !a[0] ? "shots/shot.png" : a[0], opt = (n, d) => { const i = a.indexOf("--" + n); return i < 0 ? d : a[i + 1]; };
const root = path.resolve(opt("root", "dist")), types = { ".html": "text/html", ".js": "text/javascript", ".mjs": "text/javascript", ".css": "text/css", ".wasm": "application/wasm", ".json": "application/json", ".svg": "image/svg+xml", ".png": "image/png", ".webmanifest": "application/manifest+json" };
const srv = http.createServer((q, r) => { let p = path.join(root, decodeURIComponent(new URL(q.url, "http://x").pathname)); if (!p.startsWith(root)) { r.writeHead(403).end(); return; } if (fs.existsSync(p) && fs.statSync(p).isDirectory()) p = path.join(p, "index.html"); if (!fs.existsSync(p)) { r.writeHead(404).end(); return; } r.writeHead(200, { "content-type": types[path.extname(p)] || "application/octet-stream" }); fs.createReadStream(p).pipe(r); });
await new Promise(r => srv.listen(0, r));
const [w, h] = opt("size", a.includes("--mobile") ? "844x390" : "1280x720").split("x").map(Number);
const b = await chromium.launch({ channel: "chrome", headless: true, args: ["--use-angle=metal", "--enable-gpu", "--ignore-gpu-blocklist", "--autoplay-policy=no-user-gesture-required"] });
const ctx = await b.newContext({ viewport: { width: w, height: h }, deviceScaleFactor: a.includes("--mobile") ? 2 : 1, hasTouch: a.includes("--mobile"), isMobile: a.includes("--mobile") });
const page = await ctx.newPage(); let bad = 0;
page.on("console", m => { if (m.type() === "error" || m.type() === "warning" || /shader|GL_|error/i.test(m.text())) console.log("[" + m.type() + "]", m.text()); }); page.on("pageerror", e => { bad++; console.log("[pageerror]", e.message); });
await page.goto(`http://localhost:${srv.address().port}${opt("url", "/")}`);
await page.waitForFunction(() => globalThis.lastHud, null, { timeout: 60000 }).catch(() => { bad++; console.log("game never produced a HUD frame"); });
if (opt("quality")) await page.evaluate(q => M.ccall("sg_option", null, ["string", "string"], ["quality", q]), opt("quality"));
if (opt("solo")) await page.evaluate(k => M._sg_start_solo(k, 1, 7), +opt("solo"));
if (opt("eval")) await page.evaluate(opt("eval"));
fs.mkdirSync(path.dirname(path.resolve(out)), { recursive: true });
const at = opt("at"); let t = 0;
for (const s of at ? at.split(",").map(Number) : [+opt("wait", 4)]) { await page.waitForTimeout((s - t) * 1000); t = s; const f = at ? out.replace(/\.png$/, `-${s}.png`) : out; await page.screenshot({ path: f }); console.log(f); }
console.log(JSON.stringify(await page.evaluate(() => { const h = globalThis.lastHud || {}; return { fps: h.fps, t: h.t, epoch: h.epoch, score: h.score, me: h.me && { hp: h.me.hp, level: h.me.level } }; })));
await b.close(); srv.close(); process.exit(bad ? 1 : 0);
