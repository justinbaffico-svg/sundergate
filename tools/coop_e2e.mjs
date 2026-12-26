// Two real browsers create, join and play a room. node tools/coop_e2e.mjs http://localhost:8787 [outDir] [seconds]
import { chromium } from "playwright-core"; import fs from "node:fs";
const [url, out = "shots", secs = "12"] = process.argv.slice(2); fs.mkdirSync(out, { recursive: true }); let bad = 0;
const b = await chromium.launch({ channel: "chrome", headless: true, args: ["--use-angle=metal", "--enable-gpu", "--ignore-gpu-blocklist"] });
const mk = async (name, o) => { const c = await b.newContext(o), p = await c.newPage(); p.on("pageerror", e => { bad++; console.log(name, "pageerror", e.message); }); p.on("console", m => m.type() === "error" && console.log(name, m.text())); return p; };
const A = await mk("A", { viewport: { width: 1280, height: 720 } }), B = await mk("B", { viewport: { width: 844, height: 390 }, hasTouch: true, isMobile: true, deviceScaleFactor: 2 });
const ready = p => p.waitForFunction(() => globalThis.lastHud, null, { timeout: 90000 });
const shot = async (p, n) => { await p.screenshot({ path: `${out}/${n}.png` }); };
await A.goto(url); await ready(A); await A.getByText("Play with friends", { exact: false }).first().click(); await A.locator("#lobby-player-name").fill("Host Player"); await A.getByRole("button", { name: /create new room/i }).click(); await A.waitForFunction(() => /[?&]room=[A-Z]{5}/.test(location.href) || /\b[A-HJ-NP-Z]{5}\b/.test(document.querySelector("#lobby-code,.lobby-code,[data-room-code]")?.textContent || ""), null, { timeout: 8000 }).catch(() => {}); await shot(A, "coop-lobby-a");
const code = await A.evaluate(() => globalThis.SGUI?.lobby?.code || document.body.innerText.match(/\b[A-HJ-NP-Z]{5}\b/)?.[0]); console.log("room", code);
await B.goto(`${url}/?room=${code}`); await ready(B); await shot(B, "coop-join-b"); await B.locator("#lobby-player-name").fill("Phone Friend"); await B.locator("#lobby-join-form button").click(); await B.waitForTimeout(2500); await shot(B, "coop-lobby-b"); await shot(A, "coop-lobby-a2");
console.log("buttons A:", (await A.locator("button:visible").allInnerTexts()).map(s => s.replace(/\s+/g, " ")).join(" | "));
const start = A.locator("button:visible", { hasText: /start|begin|launch/i }).first(); await start.click({ timeout: 5000 }).catch(e => { bad++; console.log("no start button", e.message.split("\n")[0]); });
await A.waitForTimeout(3000); await A.keyboard.down("w"); await A.waitForTimeout(+secs * 1000); await A.keyboard.up("w");
for (const [n, p] of [["a", A], ["b", B]]) { await shot(p, "coop-play-" + n); const h = await p.evaluate(() => { const h = globalThis.lastHud; return { state: globalThis.gameState, t: h.t, ping: h.ping, fps: h.fps, me: h.me && { i: h.me.i, kit: h.me.kit, hp: h.me.hp }, humans: h.heroes.filter(x => !x.bot).length, names: h.heroes.filter(x => !x.bot).map(x => x.name), x: h.me && h.heroes[h.me.i].x }; }); console.log(n, JSON.stringify(h)); if (!h.me || h.humans !== 2) bad++; }
await b.close(); console.log(bad ? "FAILED" : "PASSED"); process.exit(bad ? 1 : 0);
