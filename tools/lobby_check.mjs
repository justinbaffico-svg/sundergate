// Local Wrangler integration for terminal lobby errors and two clients sharing a token.
import { chromium } from "playwright-core";
import assert from "node:assert/strict";
const url = process.argv[2] || "http://localhost:8787";
const browser = await chromium.launch({ channel: "chrome" });
try {
  const page = await browser.newPage();
  await page.goto(url + "/js/lobby.js");
  const result = await page.evaluate(async () => {
    const { createLobbyClient } = await import("/js/lobby.js");
    const clients = [];
    function client() {
      const c = createLobbyClient({});
      clients.push(c);
      return c;
    }
    const wait = ms => new Promise(resolve => setTimeout(resolve, ms));
    const missing = client();
    missing.connect("IIIII", "Lost");
    const first = client();
    const { code } = await first.createRoom();
    async function join(c, name) {
      c.connect(code, name);
      for (let i = 0; i < 100 && !c.getState(); i++) await wait(20);
      if (!c.getState()) throw Error("no lobby");
    }
    await join(first, "First");
    const next = client();
    await join(next, "Next");
    const same = first.getMyId() === next.getMyId();
    for (let i = 0; i < 4; i++) {
      sessionStorage.clear();
      await join(client(), "Friend " + i);
    }
    sessionStorage.clear();
    const full = client();
    full.connect(code, "Sixth");
    await wait(1450);
    const statuses = [first, next, full, missing].map(c => c.getStatus());
    for (const c of clients) c.disconnect();
    return { same, statuses };
  });
  console.log(result);
  assert.deepEqual(result, { same: true, statuses: ["error", "connected", "error", "error"] });
} finally {
  await browser.close();
}
