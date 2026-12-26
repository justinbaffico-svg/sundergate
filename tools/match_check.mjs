// Run after a web build against local Wrangler. Put match end between two HUD callbacks.
import { chromium } from "playwright-core";
import assert from "node:assert/strict";
const browser = await chromium.launch({ channel: "chrome", args: ["--use-angle=metal", "--enable-gpu", "--ignore-gpu-blocklist"] });
try {
  const p = await browser.newPage({ viewport: { width: 960, height: 540 } });
  p.on("pageerror", err => { throw err; });
  await p.addInitScript(() => {
    // Deterministic 120 Hz frame timestamps, including the frame after fast-forward.
    let at = -1, time = 0;
    const raf = window.requestAnimationFrame.bind(window);
    window.requestAnimationFrame = fn => raf(t => {
      if (at !== t) { at = t; time += 1000/120; }
      fn(time);
    });
  });
  await p.goto(process.argv[2] || "http://localhost:8787");
  await p.click("#btn-play-solo");
  await p.click("#btn-heroes-start");
  await p.waitForFunction(() => window.lastHud?.me);
  await p.evaluate(() => {
    const hud = SG.hud;
    SG.hud = h => {
      hud(h);
      SG.hud = hud;
      queueMicrotask(() => M.ccall("sg_option", null, ["string","string"], ["skip","1200"]));
    };
  });
  await p.waitForFunction(() => lastHud.phase === 2, null, { timeout: 90000 });
  const result = await p.evaluate(() => ({
    winner: lastHud.winner, verdict: document.querySelector("#end-verdict").textContent,
    score: lastHud.score, shown: ["blue","red"].map(c => +document.querySelector("#end-score-" + c).textContent)
  }));
  console.log(result);
  assert.equal(result.verdict, result.winner === 0 ? "VICTORY" : "DEFEAT");
  assert.deepEqual(result.shown, result.score);
  await p.click("#end-play-again");
  await p.waitForFunction(() => gameState === "playing" && lastHud.t < 3 && lastHud.me);
  await p.keyboard.press("Escape");
  await p.click("#btn-pause-quit");
  await p.waitForFunction(() => gameState === "attract" && !lastHud.me);
  console.log("Replay and quit passed");
} finally {
  await browser.close();
}
