// Offline audio checks for web/js/audio.js.
//   node tools/audio_test.mjs [outDir=shots/audio]   render every effect + 30 s of each music state, measure, draw
//   node tools/audio_test.mjs --serve [port]         just serve the repo for tools/audio_lab.html
// Exit code 1 on any failed check.
import { chromium } from "playwright-core"; import http from "node:http"; import fs from "node:fs"; import path from "node:path";
const root = path.resolve(path.dirname(new URL(import.meta.url).pathname), "..");
const srv = http.createServer((q, r) => {
  const u = new URL(q.url, "http://x").pathname;
  if (u === "/blank") return r.writeHead(200, { "content-type": "text/html" }).end("<!doctype html><title>t</title><body>t");
  const p = path.join(root, decodeURIComponent(u));
  if (!p.startsWith(root) || !fs.existsSync(p) || fs.statSync(p).isDirectory()) return r.writeHead(404).end();
  r.writeHead(200, { "content-type": { ".html": "text/html", ".js": "text/javascript" }[path.extname(p)] || "application/octet-stream", "cache-control": "no-store" }); fs.createReadStream(p).pipe(r);
});
const serve = process.argv[2] === "--serve";
await new Promise(r => srv.listen(serve ? +(process.argv[3] || 8787) : 0, r));
const base = `http://localhost:${srv.address().port}`;
if (serve) { console.log(base + "/tools/audio_lab.html"); await new Promise(() => {}); }

const out = path.resolve(process.argv[2] || path.join(root, "shots/audio")); fs.mkdirSync(out, { recursive: true });
const browser = await chromium.launch({ channel: "chrome", headless: true, args: ["--autoplay-policy=no-user-gesture-required"] });
const page = await browser.newPage(); page.setDefaultTimeout(0);
const errors = [], fails = [];
page.on("console", m => { if (["error", "warning"].includes(m.type()) && !/favicon|404/.test(m.text())) errors.push(m.text()); }); page.on("pageerror", e => errors.push(e.message));
await page.goto(base + "/blank");

// ---------- in-page analysis helpers ----------
await page.evaluate(async () => {
  globalThis.A = await import("/web/js/audio.js");
  const fft = (re, im) => { const n = re.length; for (let i = 1, j = 0; i < n; i++) { let b = n >> 1; for (; j & b; b >>= 1) j ^= b; j ^= b; if (i < j) { [re[i], re[j]] = [re[j], re[i]]; [im[i], im[j]] = [im[j], im[i]]; } }
    for (let len = 2; len <= n; len <<= 1) { const a = -2 * Math.PI / len, wr = Math.cos(a), wi = Math.sin(a); for (let i = 0; i < n; i += len) { let cr = 1, ci = 0; for (let k = 0; k < len / 2; k++) { const u = i + k, v = u + len / 2, xr = re[v] * cr - im[v] * ci, xi = re[v] * ci + im[v] * cr; re[v] = re[u] - xr; im[v] = im[u] - xi; re[u] += xr; im[u] += xi; const t = cr * wr - ci * wi; ci = cr * wi + ci * wr; cr = t; } } } };
  // K-weighting (BS.1770) as two biquads designed for the buffer's rate.
  const biquad = (x, b0, b1, b2, a1, a2) => { const y = new Float32Array(x.length); let x1 = 0, x2 = 0, y1 = 0, y2 = 0; for (let i = 0; i < x.length; i++) { const v = b0 * x[i] + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2; x2 = x1; x1 = x[i]; y2 = y1; y1 = v; y[i] = v; } return y; };
  const kweight = (x, sr) => {
    let K = Math.tan(Math.PI * 1681.97445 / sr), Q = .7071752, Vh = Math.pow(10, 3.999843853973347 / 20), Vb = Math.pow(Vh, .4996667741545416), a0 = 1 + K / Q + K * K;
    const s = biquad(x, (Vh + Vb * K / Q + K * K) / a0, 2 * (K * K - Vh) / a0, (Vh - Vb * K / Q + K * K) / a0, 2 * (K * K - 1) / a0, (1 - K / Q + K * K) / a0);
    K = Math.tan(Math.PI * 38.13547 / sr); Q = .5003270; a0 = 1 + K / Q + K * K;
    return biquad(s, 1, -2, 1, 2 * (K * K - 1) / a0, (1 - K / Q + K * K) / a0);
  };
  globalThis.measure = buf => {
    const sr = buf.sampleRate, ch = [...Array(buf.numberOfChannels)].map((_, i) => buf.getChannelData(i)), n = buf.length;
    let peak = 0, sq = 0, dc = 0, clip = 0;
    for (const d of ch) { let sum = 0; for (let i = 0; i < n; i++) { const v = d[i], a = Math.abs(v); if (a > peak) peak = a; if (a >= .999) clip++; sq += v * v; sum += v; if (!Number.isFinite(v)) clip++; } dc = Math.max(dc, Math.abs(sum / n)); }
    const k = ch.map(d => kweight(d, sr)), win = Math.min(n, Math.round(sr * .4)), hop = Math.max(1, Math.round(sr * .1)), blocks = [];
    for (let s = 0; s + win <= n; s += hop) { let e = 0; for (const d of k) { let z = 0; for (let i = s; i < s + win; i++) z += d[i] * d[i]; e += z / win; } if (ch.length === 1) e *= 2; blocks.push(e); }
    const L = e => -.691 + 10 * Math.log10(e + 1e-12), mean = a => a.reduce((x, y) => x + y, 0) / a.length;
    let g = blocks.filter(e => L(e) > -70); if (g.length) g = g.filter(e => L(e) > L(mean(g)) - 10);
    // longest stretch quieter than -60 dBFS
    let gap = 0, run = 0; const w = Math.round(sr * .05); for (let s = 0; s + w <= n; s += w) { let m = 0; for (let i = s; i < s + w; i++) m = Math.max(m, Math.abs(ch[0][i])); run = m < .001 ? run + .05 : 0; gap = Math.max(gap, run); }
    return { dur: +(n / sr).toFixed(2), peak: +peak.toFixed(3), rms: +(10 * Math.log10(sq / n / ch.length + 1e-12)).toFixed(1), lufs: +(g.length ? L(mean(g)) : -99).toFixed(1), loudest: +L(Math.max(...blocks)).toFixed(1), dc: +dc.toFixed(5), clip, gap: +gap.toFixed(2) };
  };
  globalThis.wav = buf => {
    const c = buf.numberOfChannels, n = buf.length, v = new DataView(new ArrayBuffer(44 + n * c * 2)), str = (o, s) => [...s].forEach((h, i) => v.setUint8(o + i, h.charCodeAt(0)));
    str(0, "RIFF"); v.setUint32(4, 36 + n * c * 2, true); str(8, "WAVEfmt "); v.setUint32(16, 16, true); v.setUint16(20, 1, true); v.setUint16(22, c, true); v.setUint32(24, buf.sampleRate, true); v.setUint32(28, buf.sampleRate * c * 2, true); v.setUint16(32, c * 2, true); v.setUint16(34, 16, true); str(36, "data"); v.setUint32(40, n * c * 2, true);
    for (let k = 0; k < c; k++) { const d = buf.getChannelData(k); for (let i = 0; i < n; i++) v.setInt16(44 + (i * c + k) * 2, Math.round(Math.max(-1, Math.min(1, d[i])) * 32767), true); }
    const b = new Uint8Array(v.buffer); let s = ""; for (let i = 0; i < b.length; i += 32768) s += String.fromCharCode.apply(null, b.subarray(i, i + 32768)); return btoa(s);
  };
  /** Log-frequency spectrogram (40 Hz .. 14 kHz, -84..0 dB) drawn into ctx; returns a coarse feature vector. */
  globalThis.spectro = (buf, g, x, y, w, h) => {
    const d = buf.getChannelData(0), sr = buf.sampleRate, N = 1024, img = g.createImageData(w, h), feat = new Float32Array(24 * 16);
    const re = new Float32Array(N), im = new Float32Array(N), mag = new Float32Array(N / 2);
    for (let col = 0; col < w; col++) {
      const start = Math.floor(col / w * Math.max(1, d.length - N / 2)) - N / 4;
      for (let i = 0; i < N; i++) { re[i] = (d[start + i] || 0) * (.5 - .5 * Math.cos(2 * Math.PI * i / N)); im[i] = 0; }
      fft(re, im); for (let i = 0; i < N / 2; i++) mag[i] = Math.hypot(re[i], im[i]) / (N / 4);
      for (let row = 0; row < h; row++) {
        const f0 = 40 * Math.pow(350, 1 - (row + 1) / h), f1 = 40 * Math.pow(350, 1 - row / h);
        let lo = f0 / sr * N, hi = f1 / sr * N, m = 0;
        if (hi - lo < 1) { const i = Math.floor(lo), t = lo - i; m = mag[i] * (1 - t) + (mag[i + 1] || 0) * t; } else for (let i = Math.floor(lo); i <= Math.min(N / 2 - 1, hi); i++) m = Math.max(m, mag[i]);
        const v = Math.max(0, Math.min(1, 1 + 20 * Math.log10(m + 1e-9) / 84)), o = (row * w + col) * 4;
        img.data[o] = 255 * Math.min(1, v * 1.9); img.data[o + 1] = 255 * Math.max(0, v * 1.8 - .7); img.data[o + 2] = 255 * (v < .5 ? v * 1.2 : Math.max(0, .6 - (v - .5) * 2) + Math.max(0, v - .8) * 4); img.data[o + 3] = 255;
        feat[Math.floor(row / h * 24) * 16 + Math.floor(col / w * 16)] += v;
      }
    }
    g.putImageData(img, x, y); return feat;
  };
  globalThis.sheet = (items, cols, w, h) => {
    const c = document.createElement("canvas"), rows = Math.ceil(items.length / cols); c.width = cols * (w + 4); c.height = rows * (h + 18);
    const g = c.getContext("2d"); g.fillStyle = "#222"; g.fillRect(0, 0, c.width, c.height); g.font = "12px sans-serif";
    const feats = items.map(([label, buf], i) => { const x = (i % cols) * (w + 4), y = Math.floor(i / cols) * (h + 18); const f = spectro(buf, g, x, y + 16, w, h); g.fillStyle = "#fff"; g.fillText(`${label}  ${(buf.length / buf.sampleRate).toFixed(2)}s`, x + 2, y + 12); return f; });
    return { png: c.toDataURL("image/png"), feats: feats.map(f => [...f]) };
  };
});
const save = (name, b64) => fs.writeFileSync(path.join(out, name), Buffer.from(b64.replace(/^data:[^,]+,/, ""), "base64"));
const check = (name, m, { minPeak = .05, maxPeak = 1, maxDc = .003, maxGap = null } = {}) => {
  if (m.peak < minPeak) fails.push(`${name}: near silent (peak ${m.peak})`);
  if (m.peak > maxPeak || m.clip) fails.push(`${name}: clipping (peak ${m.peak}, ${m.clip} samples)`);
  if (m.dc > maxDc) fails.push(`${name}: DC offset ${m.dc}`);
  if (maxGap != null && m.gap > maxGap) fails.push(`${name}: silent gap ${m.gap}s`);
};

// ---------- effects ----------
let t0 = Date.now();
const names = await page.evaluate(() => A.SFX_NAMES), report = { sfx: {}, music: {}, scenes: {} };
await page.evaluate(() => { globalThis.first = {}; });
for (const name of names) {
  const r = await page.evaluate(async name => { const buf = await A.lab.renderSfx(name, 0); first[name] = buf; return { m: measure(buf), wav: wav(buf), vars: A.SFX_INFO[name].vars }; }, name);
  save(`sfx_${name}.wav`, r.wav); report.sfx[name] = { ...r.m, vars: r.vars }; check(name, r.m, { minPeak: .3, maxPeak: .99, maxDc: .004 });
}
console.log(`${names.length} effects rendered in ${((Date.now() - t0) / 1000).toFixed(1)}s`);
const sheets = {
  general: names.filter(n => !/^h\d/.test(n)),
  heroesA: names.filter(n => /^h[0-4]_/.test(n)),
  heroesB: names.filter(n => /^h[5-9]_/.test(n)),
};
const feats = {};
for (const [key, list] of Object.entries(sheets)) {
  const r = await page.evaluate(([list, cols]) => sheet(list.map(n => [n, first[n]]), cols, 150, 110), [list, key === "general" ? 8 : 10]);
  save(`spec_${key}.png`, r.png); list.forEach((n, i) => feats[n] = r.feats[i]);
}
// Distinctness: cosine similarity of coarse spectrograms (plus duration) between different heroes' same sound type.
const sim = (a, b) => { const ma = a.reduce((x, y) => x + y) / a.length, mb = b.reduce((x, y) => x + y) / b.length; let ab = 0, aa = 0, bb = 0; for (let i = 0; i < a.length; i++) { const x = a[i] - ma, y = b[i] - mb; ab += x * y; aa += x * x; bb += y * y; } return ab / Math.sqrt(aa * bb); };
const pairs = []; const hn = names.filter(n => /^h\d/.test(n));
for (let i = 0; i < hn.length; i++) for (let j = i + 1; j < hn.length; j++) if (hn[i][1] !== hn[j][1] && hn[i].slice(3) === hn[j].slice(3)) { const d = report.sfx[hn[i]].dur / report.sfx[hn[j]].dur; pairs.push([+(sim(feats[hn[i]], feats[hn[j]]) * Math.min(d, 1 / d)).toFixed(3), hn[i], hn[j]]); }
pairs.sort((a, b) => b[0] - a[0]); report.mostSimilarHeroPairs = pairs.slice(0, 8);

// ---------- music: 30 s of each state ----------
for (const [label, state, opts] of [["menu", "menu", { intensity: 0 }], ["genesis", "genesis", { intensity: .8 }], ["genesis_calm", "genesis", { intensity: .12 }], ["fracture", "fracture", { intensity: .8 }], ["inferno", "inferno", { intensity: .85 }], ["ascension", "ascension", { intensity: .8 }], ["ascension_sudden", "ascension", { intensity: 1, tempo: 1.16 }]]) {
  const t = Date.now();
  const r = await page.evaluate(async ([state, opts]) => { const buf = await A.renderMusic(state, 30, opts); first["music_" + state] = buf; return { m: measure(buf), wav: wav(buf), png: sheet([[state, buf]], 1, 1500, 220).png }; }, [state, opts]);
  save(`music_${label}.wav`, r.wav); save(`spec_music_${label}.png`, r.png); report.music[label] = { ...r.m, renderSeconds: +((Date.now() - t) / 1000).toFixed(1) };
  check("music " + label, r.m, { minPeak: .1, maxPeak: .97, maxGap: .5 });
}

// ---------- mix stress: a teamfight with the loudest things at once, over the busiest music ----------
const scenes = {
  teamfight: () => { const s = []; const big = ["ex_xl", "ex_l", "ex_l", "ex_m", "ex_m", "structure_down", "titan_slam", "sunder_blast"]; big.forEach((n, i) => s.push([1 + i * .04, n, {}])); for (let i = 0; i < 160; i++) s.push([.5 + i * .045, ["h0_1h", "h2_4c", "h5_0c", "h8_0h", "hit", "crit", "hurt", "minion_hit", "ex_s", "ex_m", "h3_4h", "h9_4c"][i % 12], { pan: (i % 5 - 2) * .4 }]); return [s, 9, { music: "inferno", intensity: 1 }]; },
  duck: () => [[[4, "ex_xl", {}]], 10, { music: "genesis" }],
  quiet: () => [[[.2, "ui_click", {}], [.7, "hit", {}], [1.1, "h3_0c", {}], [2.2, "ex_m", {}], [4.2, "level_up", {}]], 6, {}],
};
for (const [key, make] of Object.entries(scenes)) {
  const [script, secs, opts] = make();
  const r = await page.evaluate(async ([script, secs, opts]) => { const buf = await A.renderScene(script, secs, opts); return { m: measure(buf), played: buf.played, wav: wav(buf), png: sheet([["scene", buf]], 1, 900, 220).png }; }, [script, secs, opts]);
  save(`scene_${key}.wav`, r.wav); save(`spec_scene_${key}.png`, r.png); report.scenes[key] = { ...r.m, asked: script.length, played: r.played };
  check("scene " + key, r.m, { maxPeak: .97, maxDc: .006 });
}

// ---------- the live module: bridge wrapping, unlock, scheduling, voice limit, main-thread cost ----------
const live = await (await browser.newContext({ viewport: { width: 400, height: 300 } })).newPage(); live.setDefaultTimeout(0);
live.on("console", m => { if (["error", "warning"].includes(m.type()) && !/favicon|404/.test(m.text())) errors.push("live: " + m.text()); }); live.on("pageerror", e => errors.push("live: " + e.message));
await live.goto(base + "/blank");
await live.evaluate(async () => {
  globalThis.calls = { event: 0, hud: 0, state: 0, listener: 0 };
  globalThis.SG = { event() { calls.event++; }, listener() { calls.listener++; }, state() { calls.state++; }, hud() { calls.hud++; } };
  globalThis.long = []; new PerformanceObserver(l => { for (const e of l.getEntries()) long.push(Math.round(e.duration)); }).observe({ type: "longtask", buffered: true });
  const A = await import("/web/js/audio.js"); globalThis.audio = A.initAudio(SG);
  const prev = SG.hud; SG.hud = h => prev(h);           // a later script chaining the callback must not recurse
});
await live.mouse.click(50, 50);
const t1 = Date.now();
await live.waitForFunction(() => { const r = audio.debug().render; return r.total > 0 && r.done === r.total; }, null, { timeout: 240000, polling: 500 });
report.live = { prerenderSeconds: +((Date.now() - t1) / 1000).toFixed(1), render: await live.evaluate(() => audio.debug().render) };
const step = (fn, ms) => live.evaluate(fn).then(() => live.waitForTimeout(ms)).then(() => live.evaluate(() => audio.debug()));
report.live.attract = await step(() => { SG.state("attract"); for (let i = 0; i < 20; i++) SG.event(2, 255, 0, 0, 0, 0, 0, 0, 0, 0, 5); }, 600);
report.live.playing = await step(() => { SG.state("playing"); SG.listener(0, 6, 0, 0); SG.hud({ epoch: 0, phase: 1, winner: 2, me: { i: 0, kit: 5, team: 0, alive: 1, hp: 1, maxHp: 1 } }); }, 500);
report.live.fight = await step(() => { for (let i = 0; i < 200; i++) SG.event(i % 3 === 0 ? 2 : 0, i % 10, i % 5, 0, 0, i % 10, 65535, (i % 9) - 4, 0, (i % 7) - 3, 2 + i % 5); }, 300);
report.live.epoch = await step(() => { SG.hud({ epoch: 2, phase: 1, winner: 2, me: { i: 0, kit: 5, team: 0, alive: 1, hp: 1, maxHp: 1 } }); }, 3500);
report.live.sunder = await step(() => { SG.event(15, 255, 0, 3, 2, 65535, 65535, 0, 0, 0, 0); SG.event(16, 255, 0, 3, 2, 65535, 65535, 0, 0, 0, 0); SG.event(17, 255, 0, 3, 2, 65535, 65535, 0, 0, 0, 0); }, 3500);
report.live.ended = await step(() => { SG.event(27, 255, 0, 0, 0, 65535, 65535, 0, 0, 0, 0); SG.state("ended"); audio.ui("click"); audio.setVolume("music", .5); audio.setVolume("master", .8); audio.setVolume("sfx", 0); }, 5600);       // the victory sting holds the score for 4.8 s
// reassigning a callback after initAudio, then leaving the match
report.live.quit = await step(() => { SG.event = () => { calls.event++; }; SG.state("attract"); SG.event(2, 255, 0, 0, 0, 0, 0, 0, 0, 0, 5); }, 2600);
if (report.live.quit.voices !== 0 || report.live.quit.song !== "menu") fails.push("live: after quitting expected silent sfx and menu music");
report.live.calls = await live.evaluate(() => calls); report.live.longTasksMs = await live.evaluate(() => long);
const L = report.live;
if (L.playing.context !== "running") fails.push("live: context not running after a click");
if (L.attract.voices !== 0 || L.attract.song !== "menu") fails.push("live: attract must play menu music only");
if (L.playing.song !== "genesis") fails.push("live: expected genesis, got " + L.playing.song);
if (L.fight.voices > 32 || L.fight.voices < 8) fails.push("live: voice count " + L.fight.voices);
if (L.epoch.song !== "inferno") fails.push("live: expected inferno, got " + L.epoch.song);
if (L.sunder.song !== "ascension") fails.push("live: expected ascension after sundering, got " + L.sunder.song);
if (L.ended.song !== "menu") fails.push("live: expected menu after the match, got " + L.ended.song);
if (L.calls.event < 200 || L.calls.hud < 2 || L.calls.state < 3 || L.calls.listener < 1) fails.push("live: originals not called " + JSON.stringify(L.calls));

// a phone gets the smaller voice pool
const phonePage = await (await browser.newContext({ viewport: { width: 390, height: 844 }, hasTouch: true, isMobile: true, userAgent: "Mozilla/5.0 (iPhone; CPU iPhone OS 18_0 like Mac OS X) Mobile/15E148" })).newPage();
phonePage.on("pageerror", e => errors.push("phone: " + e.message));
await phonePage.goto(base + "/blank");
await phonePage.evaluate(async () => { globalThis.SG = {}; const A = await import("/web/js/audio.js"); globalThis.audio = A.initAudio(SG); });
await phonePage.touchscreen.tap(50, 50);
await phonePage.waitForFunction(() => { const r = audio.debug().render; return r.total > 0 && r.done === r.total; }, null, { timeout: 240000, polling: 500 });
await phonePage.evaluate(() => { SG.state("playing"); SG.listener(0, 6, 0, 0); for (let i = 0; i < 200; i++) SG.event(i % 3 === 0 ? 2 : 0, i % 10, i % 5, 0, 0, i % 10, 65535, (i % 9) - 4, 0, (i % 7) - 3, 2 + i % 5); });
await phonePage.waitForTimeout(100);
report.phone = await phonePage.evaluate(() => audio.debug());
if (!report.phone.phone || report.phone.voices > 16 || report.phone.context !== "running") fails.push("phone: " + JSON.stringify(report.phone));

// the hand-driven lab: press every button, expect no errors
const labPage = await browser.newPage();
labPage.on("pageerror", e => errors.push("lab: " + e.message)); labPage.on("console", m => { if (["error", "warning"].includes(m.type()) && !/favicon|404/.test(m.text())) errors.push("lab: " + m.text()); });
await labPage.goto(base + "/tools/audio_lab.html");
const buttons = await labPage.$$("button"); for (const b of buttons) await b.click();
await labPage.waitForTimeout(2000);
report.lab = { buttons: buttons.length, info: await labPage.textContent("#info") };

if (errors.length) fails.push(...errors.slice(0, 10).map(e => "console: " + e));
report.fails = fails; fs.writeFileSync(path.join(out, "report.json"), JSON.stringify(report, null, 1));
const row = ([n, m]) => `${n.padEnd(18)} dur ${String(m.dur).padStart(5)}  peak ${String(m.peak).padStart(5)}  rms ${String(m.rms).padStart(6)}  lufs ${String(m.lufs).padStart(6)}  dc ${m.dc}  gap ${m.gap}`;
console.log("EFFECTS\n" + Object.entries(report.sfx).map(row).join("\n")); console.log("MUSIC\n" + Object.entries(report.music).map(row).join("\n")); console.log("SCENES\n" + Object.entries(report.scenes).map(row).join("\n"));
console.log("phone", JSON.stringify(report.phone)); console.log("lab", JSON.stringify(report.lab)); console.log("similar",JSON.stringify(report.mostSimilarHeroPairs)); console.log("live", JSON.stringify(report.live));
console.log(fails.length ? "FAIL\n" + fails.join("\n") : "ALL CHECKS PASSED"); console.log(out);
await browser.close(); srv.close(); process.exit(fails.length ? 1 : 0);
