// Offline audio checks for web/js/audio.js. Everything is measured; the WAVs and spectrograms are for ears and eyes.
//   node tools/audio_test.mjs [outDir=shots/audio] [--only sfx,replay,cues,music,previews,live] [--streams 2,5,9] [--base <git rev of the old engine>]
//   node tools/audio_test.mjs --serve [port]         serve the repo for tools/audio_lab.html
// Streams come from tools/audio_record.mjs. `replay` runs them through the engine at --base and through the working copy. Exit code 1 on any failed check.
import { chromium } from "playwright-core"; import http from "node:http"; import fs from "node:fs"; import path from "node:path"; import zlib from "node:zlib"; import { execFileSync } from "node:child_process";
const root = path.resolve(path.dirname(new URL(import.meta.url).pathname), ".."), argv = process.argv.slice(2), opt = (n, d) => { const i = argv.indexOf("--" + n); return i < 0 ? d : argv[i + 1]; };
let oldEngine = null; const TYPES = { ".html": "text/html", ".js": "text/javascript", ".json": "application/json", ".m4a": "audio/mp4" };
const srv = http.createServer((q, r) => {
  const u = new URL(q.url, "http://x").pathname; if (u === "/blank") return r.writeHead(200, { "content-type": "text/html" }).end("<!doctype html><title>t</title><body>t");
  if (u === "/old/audio.js") return r.writeHead(200, { "content-type": "text/javascript" }).end(oldEngine);
  const p = path.join(root, decodeURIComponent(u)); if (!p.startsWith(root) || !fs.existsSync(p) || fs.statSync(p).isDirectory()) return r.writeHead(404).end();
  r.writeHead(200, { "content-type": TYPES[path.extname(p)] || "application/octet-stream", "cache-control": "no-store" }); fs.createReadStream(p).pipe(r);
});
const serve = argv[0] === "--serve"; await new Promise(r => srv.listen(serve ? +(argv[1] || 8787) : 0, r)); const base = `http://localhost:${srv.address().port}`;
if (serve) { console.log(base + "/tools/audio_lab.html"); await new Promise(() => {}); }

const only = opt("only", "sfx,replay,cues,music,previews,live").split(","), out = path.resolve(argv[0] && !argv[0].startsWith("--") ? argv[0] : path.join(root, "shots/audio")); fs.mkdirSync(out, { recursive: true });
const baseRev = opt("base", "b567370"); oldEngine = execFileSync("git", ["show", `${baseRev}:web/js/audio.js`], { cwd: root, maxBuffer: 1 << 24 });
const browser = await chromium.launch({ channel: "chrome", headless: true, args: ["--autoplay-policy=no-user-gesture-required", "--mute-audio"] });
const errors = [], fails = [], reportFile = path.join(out, "report.json"), report = fs.existsSync(reportFile) && only.length < 6 ? JSON.parse(fs.readFileSync(reportFile)) : {};
async function open(tag, ctx) {
  const p = await (ctx ? await browser.newContext(ctx) : browser).newPage(); p.setDefaultTimeout(0); p.on("console", m => { if (["error", "warning"].includes(m.type()) && !/favicon|404/.test(m.text())) errors.push(`${tag}: ${m.text()}`); }); p.on("pageerror", e => errors.push(`${tag}: ${e.message}`));
  await p.goto(base + "/blank"); await p.evaluate(async () => { globalThis.T = await import("/tools/audio_page.js"); }); return p;
}
const save = (name, b64) => { fs.writeFileSync(path.join(out, name), Buffer.from(b64.replace(/^data:[^,]+,/, ""), "base64")); return path.join(out, name); };
const check = (name, m, { maxPeak = .985, maxDc = .004, maxGap = null } = {}) => { if (m.peak < .02) fails.push(`${name}: near silent (peak ${m.peak})`); if (m.peak > maxPeak || m.clip) fails.push(`${name}: clipping (peak ${m.peak}, ${m.clip} bad samples)`); if (m.dc > maxDc) fails.push(`${name}: DC offset ${m.dc}`); if (maxGap != null && m.gap > maxGap) fails.push(`${name}: silent gap ${m.gap}s`); };
const row = (n, m) => `${n.padEnd(20)} lufs ${String(m.lufs).padStart(6)}  loudest ${String(m.loudest).padStart(6)}  p10 ${String(m.p10).padStart(6)}  crest ${String(m.crest).padStart(5)}  peak ${String(m.peak).padStart(5)}  bands ${m.bands.map(b => String(b).padStart(5)).join(" ")}`;
const avg = a => a.reduce((x, y) => x + y, 0) / a.length;

// ---------- every sound on its own: level, tone, spectrogram ----------
if (only.includes("sfx")) {
  const res = {}; report.sfx = {};
  for (const [tag, url] of [["old", "/old/audio.js"], ["new", "/web/js/audio.js"]]) {
    const p = await open("sfx " + tag); const names = await p.evaluate(async url => { globalThis.A = await import(url); if (A.loadPacks) globalThis.packsOk = await A.loadPacks(); globalThis.first = {}; return A.SFX_NAMES; }, url);
    if (tag === "new" && (await p.evaluate(() => packsOk)).some(x => !x)) fails.push("a recorded pack failed to load");
    res[tag] = {}; for (const n of names) { res[tag][n] = await p.evaluate(async n => { const b = await A.lab.renderSfx(n, 0); first[n] = b; const m = T.measure(b); return { ...T.tonality(b), dur: m.dur, peak: m.peak, dc: m.dc, clip: m.clip, bands: m.bands }; }, n); if (tag === "new") { check(n, res.new[n], { maxPeak: 1.95, maxDc: .02 }); } }
    const groups = { general: names.filter(n => !/^h\d/.test(n)), heroesA: names.filter(n => /^h[0-4]_/.test(n)), heroesB: names.filter(n => /^h[5-9]_/.test(n)) };
    for (const [k, list] of Object.entries(groups)) save(`spec_${tag}_${k}.png`, await p.evaluate(([l, c]) => T.sheet(l.map(n => [`${n} ${first[n].duration.toFixed(1)}s`, first[n]]), c, 150, 105), [list, k === "general" ? 11 : 11]));
    const v = Object.entries(res[tag]), q = f => { const s = v.map(f).sort((a, b) => a - b); return [s[s.length >> 1], s[Math.floor(s.length * .9)], s.at(-1)]; };
    report.sfx[tag] = { count: v.length, flat_median: q(([, m]) => m.flat)[0], tonal_median_p90_max: q(([, m]) => m.tonal), sweep_median_p90_max: q(([, m]) => m.sweep), over35: v.filter(([, m]) => m.tonal > 35).length, sweeping: v.filter(([, m]) => m.sweep > 2.5 && m.tonal > 12).map(([n]) => n), low: +avg(v.map(([, m]) => m.bands[0])).toFixed(1), each: Object.fromEntries(v) };
    const w = report.sfx[tag]; console.log(`${tag}: ${w.count} sounds  flatness ${w.flat_median}  tonal% median/p90/max ${w.tonal_median_p90_max}  sweep oct/s ${w.sweep_median_p90_max}  tonal>35%: ${w.over35}  sweeps: ${w.sweeping.length}  energy<120Hz ${w.low}%`);
    console.log("  most tonal: " + v.sort((a, b) => b[1].tonal - a[1].tonal).slice(0, 14).map(([n, m]) => `${n} ${m.tonal}/${m.sweep}`).join("  ")); await p.close();
  }
  if (report.sfx.new.tonal_median_p90_max[2] > 45) fails.push("a new sound is too tonal"); if (report.sfx.new.sweeping.length) fails.push("tonal sweeps: " + report.sfx.new.sweeping);
}

// ---------- real fights through both engines ----------
const load = k => JSON.parse(zlib.gunzipSync(fs.readFileSync(path.join(root, `tools/audio_streams/kit${k}.json.gz`))));
const run = async (tag, url, stream, { kits, volumes, phone, keep, trim = 1 } = {}) => {
  const p = await open(tag, phone ? { viewport: { width: 390, height: 844 }, hasTouch: true, isMobile: true, userAgent: "Mozilla/5.0 (iPhone; CPU iPhone OS 18_0 like Mac OS X) Mobile/15E148" } : null);
  const r = await p.evaluate(async ([url, stream, kits, volumes, keep, trim]) => {
    const e = await T.engine(url, kits), { buf, voices, log } = await T.replay(e, stream, { volumes }); const tl = log.filter(x => x.what === "play").map(x => [+x.t.toFixed(3), x.name, x.prio, +x.dB.toFixed(1), x.bus, x.live]); const why = {}; for (const x of log) if (x.what === "drop") why[x.why] = (why[x.why] || 0) + 1;
    return { m: T.measure(buf), d: T.density(voices, stream.seconds, trim), t: T.tonality(buf), plays: tl, drops: why, live: Math.max(0, ...log.filter(x => x.what === "play").map(x => x.live)), dropped: log.filter(x => x.what === "drop" && x.prio >= 90 && !log.some(y => y.what === "play" && y.name === x.name && x.t - y.t >= 0 && x.t - y.t < .8)).map(x => [x.t.toFixed(2), x.name, x.why]), wav: keep ? T.wav(buf) : null, png: keep ? T.sheet([[url, buf]], 1, 1500, 240) : null, events: stream.log.filter(x => x[1] === "e").length };
  }, [url, stream, kits, volumes || {}, keep, trim]);
  await p.close(); return r;
};
const kitsOf = s => [...new Set(s.log.find(x => x[1] === "h")?.[2].heroes.map(h => h.kit) || [s.kit])];
const started = s => ({ ...s, log: [[0.004, "s", "playing"], [0.006, "h", s.log.find(x => x[1] === "h")[2]], ...s.log.map(x => [x[0] + .02, ...x.slice(1)])] });
if (only.includes("replay")) {
  report.replay = {};
  for (const k of opt("streams", "2,3,5,9").split(",").map(Number)) {
    const s = started(load(k)), kits = kitsOf(s), keep = `kit${k}`; const [a, b, ph] = await Promise.all([run("old", "/old/audio.js", s, { kits, keep, trim: .62 }), run("new", "/web/js/audio.js", s, { kits, keep, trim: .55 }), run("phone", "/web/js/audio.js", s, { kits, phone: true, trim: .55 })]);
    for (const [t, r] of [["before", a], ["after", b]]) { save(`fight_kit${k}_${t}.wav`, r.wav); save(`spec_fight_kit${k}_${t}.png`, r.png); delete r.wav; delete r.png; }
    delete ph.wav; report.replay[keep] = { old: a, new: b, phone: { ...ph, plays: ph.plays.length } }; check("fight " + k, b.m); check("phone fight " + k, ph.m);
    if (b.live > 14 || b.d.quarterMax > 8) fails.push(`kit${k}: ${b.live} voices, ${b.d.quarterMax} starts in a quarter second`); if (ph.live > 9) fails.push(`phone kit${k}: ${ph.live} voices`); if (b.dropped.length) fails.push(`kit${k}: key cue dropped ${JSON.stringify(b.dropped.slice(0, 5))}`);
    const me = s.log[1][2].me.i, mine = s.log.filter(x => x[1] === "e" && x[2] === 0 && x[7] === me && x[4] < 5 && !(k === 2 && x[4] === 0)), heard = mine.filter(x => b.plays.some(p => p[1].startsWith(`h${x[3]}_${x[4]}`) && Math.abs(p[0] - x[0]) < .12)).length; b.myCasts = [heard, mine.length]; console.log(`kit${k}: my own casts heard ${heard}/${mine.length}`); if (heard < mine.length * .95) fails.push(`kit${k}: only ${heard} of ${mine.length} of my casts heard`);
    for (const [t, r] of [["old", a], ["new", b], ["phone", ph]]) { console.log(row(`kit${k} ${t}`, r.m)); console.log(`${"".padEnd(20)} ${JSON.stringify(r.d)} tonal% ${r.t.tonal}`); } console.log(`${"".padEnd(20)} drops ${JSON.stringify(b.drops)}`);
    const c = {}; for (const x of b.plays) c[x[1]] = (c[x[1]] || 0) + 1; console.log(`${"".padEnd(20)} plays ${Object.entries(c).sort((x, y) => y[1] - x[1]).slice(0, 34).map(x => x.join(":")).join(" ")}`);
  }
}

// ---------- key cues: buried in the busiest real fight they must still start, and be the loudest thing on arrival ----------
const E = { CAST: 0, IMPACT: 1, EXPLOSION: 2, BEAM: 3, DAMAGE: 4, HEAL: 5, STATUS: 6, DEATH: 7, RESPAWN: 8, LEVEL_UP: 9, AUGMENT: 10, JUMP: 11, LAND: 12, DASH: 13, STRUCTURE_DOWN: 14, SUNDER_WARN: 15, SUNDER_BLAST: 16, SUNDER_REBUILD: 17, STREAK: 25, PING: 28 };
if (only.includes("cues")) {
  const s = started(load(5)), hud = s.log.filter(x => x[1] === "h"), me = hud[0][2].me, foe = me.team === 0 ? 7 : 2, pos = t => { let l = [0, 0, 0]; for (const x of s.log) { if (x[0] > t) break; if (x[1] === "l") l = x.slice(2, 5); } return l; };
  const ev = (t, type, o = {}) => { const p = pos(t); return [t, "e", type, o.kit ?? 255, o.slot ?? 0, o.sub ?? 0, o.team ?? 2, o.src ?? 65535, o.dst ?? 65535, p[0] + (o.dx ?? 6), p[1] - 2, p[2], o.value ?? 0]; }; const want = [], add = [];
  for (let i = 0; i < 6; i++) {
    const t = 4 + i * 9; add.push(ev(t, E.CAST, { kit: me.kit, slot: 4, src: me.i })); want.push([t, `h${me.kit}_4c`]); add.push(ev(t + 1.5, E.CAST, { kit: 0, slot: 4, src: foe, dx: 20 })); want.push([t + 1.5, "h0_4c"]); add.push(ev(t + 3, E.DAMAGE, { src: foe, dst: me.i, value: me.maxHp * .3 })); want.push([t + 3, "hurt_hard"]);
    add.push(ev(t + 4.5, E.CAST, { src: 203, dst: me.i, slot: 2, dx: 14 })); want.push([t + 4.5, "tower_lock"]); if (i % 2 === 0) { add.push(ev(t + 6, E.DAMAGE, { src: foe, dst: me.team === 0 ? 202 : 205, value: 50, dx: 70 })); want.push([t + 6, "gate_alarm"]); }
  }
  add.push(ev(20, E.SUNDER_WARN, { sub: 1 })); want.push([20, "sunder_warn"]); s.log = s.log.filter(x => !(x[1] === "e" && (x[2] === E.SUNDER_WARN || (x[2] === E.CAST && x[7] === 203 && x[8] === me.i)))); for (const x of s.log) if (x[1] === "h" && x[0] > 50 && x[0] < 55) x[2] = { ...x[2], me: { ...x[2].me, alive: 1, hp: x[2].me.maxHp * .2 } }; want.push([50, "low_health"]);
  s.log = s.log.concat(add).sort((a, b) => a[0] - b[0]); report.cues = {};
  for (const phone of [false, true]) { const r = await run("cues", "/web/js/audio.js", s, { kits: kitsOf(s), phone }), miss = want.filter(([t, n]) => !r.plays.some(p => p[1] === n && p[0] >= t - .02 && p[0] < t + .15)); report.cues[phone ? "phone" : "desktop"] = { asked: want.length, missed: miss }; console.log(`cues ${phone ? "phone" : "desktop"}: ${want.length - miss.length}/${want.length} started within 150 ms`, miss.length ? JSON.stringify(miss) : ""); if (miss.length) fails.push("missed cues " + JSON.stringify(miss)); }
}

// ---------- music ----------
if (only.includes("music")) {
  report.music = {}; const p = await open("music"); await p.evaluate(async () => { globalThis.A = await import("/web/js/audio.js"); await A.loadPacks(); });
  for (const [label, state, o] of [["menu", "menu", { intensity: 0 }], ["genesis_calm", "genesis", { intensity: .1 }], ["genesis", "genesis", { intensity: .85 }], ["fracture", "fracture", { intensity: .85 }], ["inferno", "inferno", { intensity: .85 }], ["ascension", "ascension", { intensity: .85 }]]) {
    const r = await p.evaluate(async ([s, o]) => { const b = await A.renderMusic(s, 40, o); return { m: T.measure(b), wav: T.wav(b), png: T.sheet([[s, b]], 1, 1500, 220) }; }, [state, o]); save(`music_${label}.wav`, r.wav); save(`spec_music_${label}.png`, r.png); report.music[label] = r.m; check("music " + label, r.m, { maxGap: 1.2 }); console.log(row("music " + label, r.m));
  } await p.close();
}

// ---------- previews: each hero kit played by "me", through the real engine ----------
if (only.includes("previews")) {
  report.previews = {}; const NAMES = ["brakka", "nyx", "cinder9", "odessa", "thorne", "volta", "grimshaw", "kitsura", "pip", "seraph"]; let level = [];
  await Promise.all([0, 1, 2].map(async w => { for (let k = w; k < 10; k += 3) {
    const log = [[.004, "s", "playing"], [.006, "h", { epoch: 0, phase: 1, winner: 2, me: { i: 0, kit: k, team: 0, alive: 1, hp: 900, maxHp: 1000, respawn: 0, offer: null }, heroes: [{ kit: k, team: 0 }] }], [.008, "l", -6, 3, 0, 0]], ev = (t, type, slot, o = {}) => log.push([t, "e", type, o.kit ?? k, slot, o.sub ?? 0, 0, 0, o.dst ?? 65535, o.x ?? 5, 1, o.z ?? 0, o.value ?? 1]), dmg = (t, v = 60, sub = 0) => log.push([t, "e", E.DAMAGE, k, 0, sub, 0, 0, 7, 5, 1, 0, v]);
    if (k === 2) for (let t = .5; t < 2.4; t += .2) { ev(t, E.CAST, 0); ev(t, E.IMPACT, 0, { dst: 7 }); dmg(t, 18); } else for (let i = 0; i < 3; i++) { const t = .5 + i * .7; ev(t, E.CAST, 0); ev(t + (k === 8 || k === 9 || k === 4 ? .22 : .06), E.IMPACT, 0, { dst: 7 }); dmg(t + .1, 60, i === 2 ? 1 : 0); }
    for (let s = 1; s <= 3; s++) { const t = 1.4 + s * 1.9; ev(t, E.CAST, s); ev(t + .4, E.IMPACT, s, { dst: 7 }); dmg(t + .4, 90); if (s === 1 || s === 2) log.push([t + .4, "w", 3, 1, 5, 0, 0, 2.2], [t + .42, "w", 0, 7, 6, 1, 1, 1.4]); }
    const u = 9.2; ev(u, E.CAST, 4); const land = { 0: .9, 2: .4, 3: 1.2, 5: .5, 6: .8, 7: .4, 8: 2.2, 9: 3.5, 1: .55, 4: 0 }[k]; if (k === 3 || k === 8) ev(u, E.IMPACT, 4, { value: 5 }); if ([0, 3, 8, 9].includes(k)) { ev(u + land, E.EXPLOSION, 4, { value: 7 }); log.push([u + land + .01, "w", 3, 1, 5, 0, 0, 7], [u + land + .02, "w", 0, 7, 6, 1, 1, 5]); } else if (k !== 4) for (let i = 0; i < 5; i++) { ev(u + land + i * .5, E.IMPACT, 4, { dst: 7 }); if (k === 2) for (let j = 0; j < 3; j++) ev(u + land + i * .5 + j * .167, E.BEAM, 4); } if (k !== 4) dmg(u + land, 300);
    const r = await run("preview", "/web/js/audio.js", { kit: k, seconds: 15.5, log: log.sort((a, b) => a[0] - b[0]) }, { kits: [k], keep: 1, volumes: { music: 0 } }); save(`kit_${k}_${NAMES[k]}.wav`, r.wav); save(`spec_kit_${k}_${NAMES[k]}.png`, r.png); report.previews[NAMES[k]] = r.m; check("kit " + NAMES[k], r.m); console.log(row(NAMES[k], r.m));
  } }));
}

// ---------- the live module: wrapping, unlock, budgets, no long tasks, fallbacks, phone, lab ----------
if (only.includes("live")) {
  { const w = await open("warm"); await w.evaluate(async () => { const c = new AudioContext(); await c.resume(); await c.close(); }); await w.close(); }   // Chrome's first context opens the audio device (about 150 ms); keep that out of our numbers
  const p = await open("live", { viewport: { width: 400, height: 300 } });
  await p.evaluate(async () => {
    globalThis.calls = { event: 0, hud: 0, state: 0, listener: 0 }; globalThis.SG = { event() { calls.event++; }, listener() { calls.listener++; }, state() { calls.state++; }, hud() { calls.hud++; } };
    globalThis.long = []; new PerformanceObserver(l => { for (const e of l.getEntries()) long.push(Math.round(e.duration)); }).observe({ type: "longtask", buffered: true });
    const A = await import("/web/js/audio.js"); globalThis.audio = A.initAudio(SG); const prev = SG.hud; SG.hud = h => prev(h);           // a later script chaining the callback must not recurse
  });
  await p.mouse.click(50, 50); const t1 = Date.now(); await p.waitForFunction(() => { const d = audio.debug(); return d.packs && d.render.done === d.render.total; }, null, { timeout: 240000, polling: 200 });
  const L = report.live = { prerenderSeconds: +((Date.now() - t1) / 1000).toFixed(1), render: await p.evaluate(() => audio.debug().render) }, step = (fn, ms) => p.evaluate(fn).then(() => p.waitForTimeout(ms)).then(() => p.evaluate(() => audio.debug()));
  L.attract = await step(() => { SG.state("attract"); for (let i = 0; i < 20; i++) SG.event(2, 255, 0, 0, 0, 0, 0, 0, 0, 0, 5); }, 600);
  L.playing = await step(() => { SG.state("playing"); SG.listener(0, 6, 0, 0); SG.hud({ epoch: 0, phase: 1, winner: 2, me: { i: 0, kit: 5, team: 0, alive: 1, hp: 1000, maxHp: 1000 }, heroes: [...Array(10)].map((_, k) => ({ kit: k, team: k > 4 })) }); }, 6000);
  L.fight = await step(() => { globalThis.peak = 0; const id = setInterval(() => { peak = Math.max(peak, audio.debug().voices); for (let i = 0; i < 12; i++) SG.event([0, 1, 2, 4][Math.random() * 4 | 0], Math.random() * 10 | 0, Math.random() * 5 | 0, 0, 0, Math.random() * 10 | 0, 65535, Math.random() * 20 - 10, 0, Math.random() * 20 - 10, 2 + Math.random() * 5); }, 16); setTimeout(() => clearInterval(id), 2500); }, 2600); L.fight.peak = await p.evaluate(() => peak);
  L.epoch = await step(() => { SG.hud({ epoch: 2, phase: 1, winner: 2, me: { i: 0, kit: 5, team: 0, alive: 1, hp: 1000, maxHp: 1000 } }); }, 4500);
  L.sunder = await step(() => { for (const t of [15, 16, 17]) SG.event(t, 255, 0, 3, 2, 65535, 65535, 0, 0, 0, 0); }, 4600);
  L.ended = await step(() => { SG.event(27, 255, 0, 0, 0, 65535, 65535, 0, 0, 0, 0); SG.state("ended"); audio.ui("click"); audio.setVolume("music", .5); audio.setVolume("master", .8); audio.setVolume("sfx", 0); }, 6000);
  L.quit = await step(() => { SG.event = () => { calls.event++; }; SG.state("attract"); SG.event(2, 255, 0, 0, 0, 0, 0, 0, 0, 0, 5); }, 2600); L.calls = await p.evaluate(() => calls); L.longTasksMs = await p.evaluate(() => long);
  if (L.playing.context !== "running") fails.push("live: context not running after a click"); if (L.attract.voices !== 0 || L.attract.song !== "menu") fails.push("live: attract must play menu music only"); if (L.playing.song !== "genesis") fails.push("live: expected genesis, got " + L.playing.song); if (L.fight.peak > 14 || L.fight.peak < 6) fails.push("live: peak voices " + L.fight.peak);
  if (L.epoch.song !== "inferno") fails.push("live: expected inferno, got " + L.epoch.song); if (L.sunder.song !== "ascension") fails.push("live: expected ascension, got " + L.sunder.song); if (L.ended.song !== "menu") fails.push("live: expected menu, got " + L.ended.song); if (L.quit.voices !== 0 || L.quit.song !== "menu") fails.push("live: after quitting expected silent sfx and menu music"); if (L.calls.event < 200 || L.calls.hud < 2 || L.calls.state < 3 || L.calls.listener < 1) fails.push("live: originals not called " + JSON.stringify(L.calls)); if (Math.max(0, ...L.longTasksMs) > 70) fails.push("live: long task " + Math.max(...L.longTasksMs) + " ms");
  // recordings missing: everything must still sound, from synthesis
  const f = await open("fallback", { viewport: { width: 400, height: 300 } }); await f.route("**/web/audio/**", r => r.abort()); await f.evaluate(async () => { globalThis.A = await import("/web/js/audio.js"); });
  report.fallback = await f.evaluate(async () => { const ok = await A.loadPacks(), bad = []; let tonal = 0; for (const n of A.SFX_NAMES) { const b = await A.renderSfx(n, 0), m = T.measure(b); if (m.peak < .05 || m.clip) bad.push(n); tonal = Math.max(tonal, T.tonality(b).tonal); } const s = await A.renderMusic("genesis", 10); return { ok, bad, tonal, music: T.measure(s).lufs }; }); errors.splice(0, errors.length, ...errors.filter(e => !/^fallback: Failed to load/.test(e))); if (report.fallback.bad.length || report.fallback.music < -70) fails.push("fallback: " + JSON.stringify(report.fallback)); console.log("fallback", JSON.stringify(report.fallback));
  // a phone gets the smaller pool
  const ph = await open("phone", { viewport: { width: 390, height: 844 }, hasTouch: true, isMobile: true, userAgent: "Mozilla/5.0 (iPhone; CPU iPhone OS 18_0 like Mac OS X) Mobile/15E148" }); await ph.evaluate(async () => { globalThis.SG = {}; const A = await import("/web/js/audio.js"); globalThis.audio = A.initAudio(SG); }); await ph.touchscreen.tap(50, 50); await ph.waitForFunction(() => { const d = audio.debug(); return d.packs && d.render.done === d.render.total; }, null, { polling: 200 });
  await ph.evaluate(() => { SG.state("playing"); SG.listener(0, 6, 0, 0); SG.hud({ epoch: 0, phase: 1, winner: 2, me: { i: 0, kit: 5, team: 0, alive: 1, hp: 1000, maxHp: 1000 }, heroes: [...Array(10)].map((_, k) => ({ kit: k })) }); }); await ph.waitForTimeout(4000); await ph.evaluate(() => { for (let i = 0; i < 200; i++) SG.event(i % 3 === 0 ? 2 : 0, i % 10, i % 5, 0, 0, i % 10, 65535, (i % 9) - 4, 0, (i % 7) - 3, 2 + i % 5); }); await ph.waitForTimeout(100); report.phone = await ph.evaluate(() => audio.debug()); if (!report.phone.phone || report.phone.voices > 9 || report.phone.context !== "running") fails.push("phone: " + JSON.stringify(report.phone));
  // the hand-driven lab: press every button
  const lab = await browser.newPage(); lab.on("pageerror", e => errors.push("lab: " + e.message)); lab.on("console", m => { if (["error", "warning"].includes(m.type()) && !/favicon|404/.test(m.text())) errors.push("lab: " + m.text()); }); await lab.goto(base + "/tools/audio_lab.html"); const buttons = await lab.$$("button"); for (const b of buttons) await b.click(); await lab.waitForTimeout(2500); report.lab = { buttons: buttons.length, info: await lab.textContent("#info") };
  console.log("live", JSON.stringify(L)); console.log("phone", JSON.stringify(report.phone)); console.log("lab", JSON.stringify(report.lab));
}
if (errors.length) fails.push(...errors.slice(0, 10).map(e => "console: " + e));
report.fails = fails; fs.writeFileSync(reportFile, JSON.stringify(report, null, 1)); console.log(fails.length ? "FAIL\n" + fails.join("\n") : "ALL CHECKS PASSED"); console.log(out); await browser.close(); srv.close(); process.exit(fails.length ? 1 : 0);
