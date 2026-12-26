// Exercise the real DOM, input and HUD with deterministic RAF and a recording bridge.
import { chromium } from "playwright-core";
import assert from "node:assert/strict";
import path from "node:path";

const browser = await chromium.launch({ channel: "chrome", headless: true });
try {
  const page = await browser.newPage({ viewport: { width: 844, height: 390 } });
  page.on("pageerror", err => { throw err; });
  await page.route("http://localhost/**", route => {
    const file = new URL(route.request().url()).pathname;
    if (file === "/js/audio.js") return route.fulfill({ body: "", contentType: "text/javascript" });
    if (file === "/game/sundergate.js") return route.fulfill({ contentType: "text/javascript", body: `
      export default () => ({
        _sg_boot: () => 1, _sg_start_solo: () => SG.state("playing"),
        _sg_input: (...args) => window.cmd = args,
        ccall: () => {},
      })` });
    if (file.startsWith("/game/")) return route.fulfill({ body: Buffer.from([0,97,115,109,1,0,0,0]) });
    return route.fulfill({ path: path.join("web", file === "/" ? "index.html" : file) });
  });
  await page.addInitScript(() => {
    let queue = [], now = 0;
    window.requestAnimationFrame = fn => queue.push(fn);
    window.frame = (ms = 7) => {
      now += ms;
      const batch = queue;
      queue = [];
      batch.forEach(fn => fn(now));
      return window.cmd;
    };
    window.pad = { id: "Xbox Wireless Controller", index: 0, connected: true, axes: [0, 0, 0, 0], buttons: [] };
    navigator.getGamepads = () => [pad];
  });
  await page.goto("http://localhost/");
  await page.waitForFunction(() => window.M, null, { polling: 20 });
  const results = await page.evaluate(() => {
    document.querySelector("#btn-play-solo").click();
    document.querySelector("#btn-heroes-start").click();
    const key = (type, code) => dispatchEvent(new KeyboardEvent(type, { code }));
    const canvas = document.querySelector("canvas");
    const pointer = (el, type, id, x, y) =>
      el.dispatchEvent(new PointerEvent(type, { pointerId: id, clientX: x, clientY: y }));
    HTMLElement.prototype.setPointerCapture = () => {}; // synthetic pointers
    frame();
    key("keydown", "KeyQ");
    key("keyup", "KeyQ");
    canvas.dispatchEvent(new MouseEvent("mousedown", { button: 2, bubbles: true }));
    canvas.dispatchEvent(new MouseEvent("mouseup", { button: 2, bubbles: true }));
    const ability = document.querySelector(".t-btn-ab3");
    pointer(ability, "pointerdown", 3, 0, 0);
    pointer(ability, "pointerup", 3, 0, 0);
    return { taps: frame()[4], released: frame()[4] };
  });
  assert.deepEqual(results, { taps: 2 | 4 | 8, released: 0 });
  const ledger = await page.evaluate(() => {
    const open = () => document.querySelector("#hud-scoreboard").classList.contains("is-open");
    pad.buttons[8] = { pressed: true };
    frame();
    const held = open();
    pad.buttons = [];
    frame();
    const released = open();
    SGUI.showScoreboard(false);
    SGUI.setTouchOn(true);
    document.querySelector("#hud-clock-btn").click();
    document.querySelector("#hud-scoreboard").click();
    const tapped = open();
    SGUI.showScoreboard(false);
    return { held, released, tapped };
  });
  assert.deepEqual(ledger, { held: true, released: false, tapped: false });
  const cards = await page.evaluate(() => {
    SGUI.setTouchOn(true);
    document.querySelector(".hud-augments").classList.add("is-visible");
    return Array.from(document.querySelectorAll(".aug-card"), card => {
      const r = card.getBoundingClientRect();
      return document.elementFromPoint(r.x + r.width/2, r.y + r.height/2)?.closest(".aug-card") === card;
    });
  });
  assert.deepEqual(cards, [true, true, true]);
  const controls = await page.evaluate(() => {
    const btn = document.querySelector(".t-btn-ab1");
    const stick = document.querySelector("#touch-stick-zone");
    const look = document.querySelector("#touch-look-zone");
    const emit = (el, type, id, x, y) =>
      el.dispatchEvent(new PointerEvent(type, { pointerId: id, clientX: x, clientY: y }));
    emit(stick, "pointerdown", 1, 60, 200);
    emit(stick, "pointermove", 1, 60, 130);
    emit(look, "pointerdown", 2, 500, 180);
    emit(look, "pointermove", 2, 518, 180);
    emit(btn, "pointerdown", 3, 700, 300);
    const [, forward, turn, , buttons] = frame();
    dispatchEvent(new Event("blur"));
    const blurred = frame().slice(0, 5);
    const key = code => dispatchEvent(new KeyboardEvent("keydown", { code }));
    key("KeyW");
    key("Escape");
    frame();
    document.querySelector("#btn-pause-settings").click();
    document.querySelector("#modal-settings [data-close-modal]").click();
    const returned = document.querySelector("#modal-pause").classList.contains("is-open");
    document.querySelector("#btn-pause-resume").click();
    return { forward, turned: turn > 0, buttons, blurred, returned, resumed: frame().slice(0, 5) };
  });
  assert.deepEqual(controls, { forward: 1, turned: true, buttons: 2, blurred: [0,0,0,0,0], returned: true, resumed: [0,0,0,0,0] });
  const announcements = await page.evaluate(() => {
    const heroes = Array.from({ length: 10 }, (_, i) =>
      ({ kit: i, name: "Hero " + i, team: +(i >= 5), alive: true, d: i === 5 ? 1 : 0, hp: 1, x: 0, z: 0 }));
    SG.hud({ me: { i: 0, kit: 0, alive: true }, heroes, score: [1,0], t: 70 });
    SG.event(7, 0, 0, 1, 0, 0, 6, 0, 0, 0, 0);
    SG.event(25, 0, 0, 0, 0, 0, 6, 0, 0, 0, 2);
    frame();
    const title = document.querySelector("#hud-announcer-kicker").textContent;
    frame(3300);
    return [title, document.querySelector("#hud-announcer-text").textContent];
  });
  assert.deepEqual(announcements, ["RING-OUT", "Hero 0 (2 eliminations)"]);
  const padResult = await page.evaluate(() => {
    function press(index) {
      pad.buttons[index] = { pressed: true };
      const cmd = frame();
      pad.buttons = [];
      frame();
      return cmd[4];
    }
    const bits = [7, 6, 4, 5, 3, 0, 1, 14, 12, 15, 13].map(press);
    SG.state("ended");
    press(13);
    const selected = document.activeElement.id;
    press(0);
    return { bits, selected, state: gameState };
  });
  assert.deepEqual(padResult, {
    bits: [1,2,4,8,16,32,64,128,256,512,1024], selected: "end-play-again", state: "playing"
  });
  console.log("Control checks passed");
} finally {
  await browser.close();
}
