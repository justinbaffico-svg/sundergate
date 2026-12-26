// Verify loader requests and user-facing failures against a local web build.
import { chromium } from "playwright-core";
import assert from "node:assert/strict";
const url = process.argv[2] || "http://localhost:8787";
const browser = await chromium.launch({ channel: "chrome", args: ["--use-angle=metal", "--enable-gpu", "--ignore-gpu-blocklist"] });
try {
  for (const mode of ["normal", "raw", "unavailable", "noGL"]) {
    const p = await browser.newPage({ viewport: { width: 800, height: 480 } });
    let wasm = 0, raw = 0;
    p.on("request", req => {
      if (req.url().endsWith(".wasm")) wasm++;
      if (req.url().endsWith(".data")) raw++;
    });
    if (mode === "raw") await p.addInitScript(() => { window.DecompressionStream = undefined; });
    if (mode === "noGL") await p.addInitScript(() => {
      const get = HTMLCanvasElement.prototype.getContext;
      HTMLCanvasElement.prototype.getContext = function (name, ...args) {
        return name.startsWith("webgl") ? null : get.call(this, name, ...args);
      };
    });
    if (mode === "unavailable") await p.route("**/*.data*", r => r.fulfill({ status: 503 }));
    await p.goto(url);
    await p.waitForFunction(() => window.lastHud || !document.querySelector("#loading-retry").hidden);
    const label = await p.locator("#loading-status").textContent();
    console.log({ mode, wasm, raw, label });
    assert.equal(wasm, 1);
    assert.equal(raw, Number(["raw", "unavailable"].includes(mode)));
    if (mode === "noGL") assert.match(label, /WebGL2/);
    else if (mode === "unavailable") assert.match(label, /503/);
    else assert.equal(label, "Ready");
    await p.close();
  }
} finally {
  await browser.close();
}
