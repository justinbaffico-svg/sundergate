// Capture contact sheets from the VFX lab in headless Chrome.
//   cmake --build build-web --target vfx_lab && node tools/vfx_lab_shot.mjs outDir "name|kit=8&slot=4|0.2,1,2.3,2.6" ... [--size 960x540] [--scale .5] [--cols 3] [--quality 2] [--bench "pile=1|90|120" [--throttle 4]]
import { chromium } from "playwright-core"; import http from "node:http"; import fs from "node:fs"; import path from "node:path";
const a = process.argv.slice(2), opt = (n, d) => { const i = a.indexOf("--" + n); return i < 0 ? d : a[i + 1]; }; const out = a[0], jobs = a.slice(1).filter(s => s.includes("|") && a[a.indexOf(s) - 1] !== "--bench");
const type = { ".html": "text/html", ".js": "text/javascript", ".wasm": "application/wasm" }, dirs = ["tools", "build-web"];
const srv = http.createServer((q, r) => { const f = path.basename(new URL(q.url, "http://x").pathname); const p = dirs.map(d => path.join(d, f)).find(p => fs.existsSync(p)); if (!p) { r.writeHead(404).end(); return; } r.writeHead(200, { "content-type": type[path.extname(p)] || "application/octet-stream" }); fs.createReadStream(p).pipe(r); }); await new Promise(r => srv.listen(0, r));
const [w, h] = opt("size", "960x540").split("x").map(Number), b = await chromium.launch({ channel: "chrome", headless: true, args: ["--use-angle=metal", "--enable-gpu", "--ignore-gpu-blocklist"] }); const page = await (await b.newContext({ viewport: { width: w, height: h }, deviceScaleFactor: +opt("dpr", 1) })).newPage(); let bad = 0;
page.on("console", m => { const t = m.text(); if (/error|ms\/frame|GL_/i.test(t) || m.type() === "error") { if (!/ms\/frame|favicon|404/.test(t)) bad++; console.log("[" + m.type() + "]", t.slice(0, 1800)); } }); page.on("pageerror", e => { bad++; console.log("[pageerror]", e.message); });
await page.goto(`http://localhost:${srv.address().port}/vfx_lab.html?shot=1&w=${w}&h=${h}&quality=${opt("quality", 2)}`); await page.waitForFunction(() => globalThis.ready, null, { timeout: 60000 }).catch(() => { bad++; console.log("lab did not start"); });
fs.mkdirSync(out, { recursive: true });
if (!bad) for (const j of jobs) { const [name, qs, times] = j.split("|"); const url = await page.evaluate(([q, t, c, s]) => sheet(q, t, c, s), [qs, times.split(",").map(Number), +opt("cols", 3), +opt("scale", .5)]); const f = path.join(out, name + ".png"); fs.writeFileSync(f, Buffer.from(url.split(",")[1], "base64")); console.log(f); }
if (opt("throttle")) await (await page.context().newCDPSession(page)).send("Emulation.setCPUThrottlingRate", { rate: +opt("throttle") });
if (!bad && opt("bench")) { const [q, warm, n] = opt("bench").split("|"); console.log("whole frame incl. GPU ms:", (await page.evaluate(([q, a, b]) => bench(q, a, b), [q, +warm, +n])).toFixed(2)); }
await b.close(); srv.close(); process.exit(bad ? 1 : 0);
