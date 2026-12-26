// In-page half of tools/audio_test.mjs: measurements, spectrograms and the offline replay of a recorded event stream.
const fft = (re, im) => { const n = re.length; for (let i = 1, j = 0; i < n; i++) { let b = n >> 1; for (; j & b; b >>= 1) j ^= b; j ^= b; if (i < j) { [re[i], re[j]] = [re[j], re[i]]; [im[i], im[j]] = [im[j], im[i]]; } }
  for (let len = 2; len <= n; len <<= 1) { const a = -2 * Math.PI / len, wr = Math.cos(a), wi = Math.sin(a); for (let i = 0; i < n; i += len) { let cr = 1, ci = 0; for (let k = 0; k < len / 2; k++) { const u = i + k, v = u + len / 2, xr = re[v] * cr - im[v] * ci, xi = re[v] * ci + im[v] * cr; re[v] = re[u] - xr; im[v] = im[u] - xi; re[u] += xr; im[u] += xi; const t = cr * wr - ci * wi; ci = cr * wi + ci * wr; cr = t; } } } };
const biquad = (x, b0, b1, b2, a1, a2) => { const y = new Float32Array(x.length); let x1 = 0, x2 = 0, y1 = 0, y2 = 0; for (let i = 0; i < x.length; i++) { const v = b0 * x[i] + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2; x2 = x1; x1 = x[i]; y2 = y1; y1 = v; y[i] = v; } return y; };
const kweight = (x, sr) => {                               // BS.1770
  let K = Math.tan(Math.PI * 1681.97445 / sr), Q = .7071752, Vh = Math.pow(10, 3.999843853973347 / 20), Vb = Math.pow(Vh, .4996667741545416), a0 = 1 + K / Q + K * K;
  const s = biquad(x, (Vh + Vb * K / Q + K * K) / a0, 2 * (K * K - Vh) / a0, (Vh - Vb * K / Q + K * K) / a0, 2 * (K * K - 1) / a0, (1 - K / Q + K * K) / a0); K = Math.tan(Math.PI * 38.13547 / sr); Q = .5003270; a0 = 1 + K / Q + K * K; return biquad(s, 1, -2, 1, 2 * (K * K - 1) / a0, (1 - K / Q + K * K) / a0);
};
const L = e => -.691 + 10 * Math.log10(e + 1e-12), mean = a => a.reduce((x, y) => x + y, 0) / (a.length || 1), pct = (a, p) => { const s = [...a].sort((x, y) => x - y); return s[Math.min(s.length - 1, Math.floor(p * s.length))] ?? 0; };
export const BANDS = [[20, 120], [120, 500], [500, 2000], [2000, 6000], [6000, 15500]];
export function measure(buf) {
  const sr = buf.sampleRate, ch = [...Array(buf.numberOfChannels)].map((_, i) => buf.getChannelData(i)), n = buf.length; let peak = 0, sq = 0, dc = 0, clip = 0;
  for (const d of ch) { let sum = 0; for (let i = 0; i < n; i++) { const v = d[i], a = Math.abs(v); if (a > peak) peak = a; if (!Number.isFinite(v)) clip++; sq += v * v; sum += v; } dc = Math.max(dc, Math.abs(sum / n)); }
  const k = ch.map(d => kweight(d, sr)), win = Math.min(n, Math.round(sr * .4)), hop = Math.max(1, Math.round(sr * .1)), blocks = [];
  for (let s = 0; s + win <= n; s += hop) { let e = 0; for (const d of k) { let z = 0; for (let i = s; i < s + win; i++) z += d[i] * d[i]; e += z / win; } if (ch.length === 1) e *= 2; blocks.push(e); }
  let g = blocks.filter(e => L(e) > -70); if (g.length) g = g.filter(e => L(e) > L(mean(g)) - 10); const mom = blocks.map(L);
  let gap = 0, run = 0; const w = Math.round(sr * .05); for (let s = 0; s + w <= n; s += w) { let m = 0; for (let i = s; i < s + w; i++) m = Math.max(m, Math.abs(ch[0][i])); run = m < .0006 ? run + .05 : 0; gap = Math.max(gap, run); }
  const rms = 10 * Math.log10(sq / n / ch.length + 1e-12), r = v => +v.toFixed(1);
  return { dur: +(n / sr).toFixed(2), peak: +peak.toFixed(3), rms: r(rms), lufs: r(g.length ? L(mean(g)) : -99), loudest: r(Math.max(...mom)), p10: r(pct(mom, .1)), p95: r(pct(mom, .95)), crest: r(20 * Math.log10(peak + 1e-9) - rms), dc: +dc.toFixed(5), clip, gap: +gap.toFixed(2), bands: bands(buf) };
}
/** Share of power (%) in each band. */
export function bands(buf) {
  const d = buf.getChannelData(0), sr = buf.sampleRate, N = 4096, re = new Float32Array(N), im = new Float32Array(N), e = BANDS.map(() => 0); const step = Math.max(N / 2, Math.floor(d.length / 1200));
  for (let s = -N / 2; s < d.length; s += step) { for (let i = 0; i < N; i++) { re[i] = (d[s + i] || 0) * (.5 - .5 * Math.cos(2 * Math.PI * i / N)); im[i] = 0; } fft(re, im); for (let i = 1; i < N / 2; i++) { const f = i * sr / N, p = re[i] * re[i] + im[i] * im[i]; for (let b = 0; b < BANDS.length; b++) if (f >= BANDS[b][0] && f < BANDS[b][1]) e[b] += p; } }
  const t = e.reduce((a, b) => a + b, 0) + 1e-12; return e.map(v => +(100 * v / t).toFixed(1));
}
/** How chiptune-like a sound is. flat: spectral flatness 300 Hz..8 kHz (noise 1, tone 0). tonal: % of all K-ish energy in narrow lines above 300 Hz.
 *  sweep: octaves per second travelled by a dominant line above 300 Hz (laser zaps, slide whistles). */
export function tonality(buf) {
  const d = buf.getChannelData(0), sr = buf.sampleRate, N = 2048, re = new Float32Array(N), im = new Float32Array(N), P = new Float32Array(N / 2); let W = 0, F = 0, Tn = 0, Td = 0; const track = [];
  for (let s = 0; s < d.length; s += N / 4) {
    for (let i = 0; i < N; i++) { re[i] = (d[s + i] || 0) * (.5 - .5 * Math.cos(2 * Math.PI * i / N)); im[i] = 0; } fft(re, im); const lo = Math.ceil(300 / sr * N), hi = Math.floor(8000 / sr * N); let all = 0, lg = 0, band = 0, top = 0, at = 0;
    for (let i = 2; i < N / 2; i++) { const f = i * sr / N; P[i] = (re[i] * re[i] + im[i] * im[i]) * (f < 80 ? .3 : f > 1800 ? 2 : 1); all += P[i]; if (i >= lo && i < hi) { band += P[i]; lg += Math.log(P[i] + 1e-12); if (P[i] > top) { top = P[i]; at = i; } } }
    if (all < 1e-7) continue; const m = hi - lo; F += all * Math.exp(lg / m) / (band / m + 1e-12); W += all; Td += all;
    for (let i = lo; i < hi; i++) { if (P[i] < P[i - 1] || P[i] < P[i + 1]) continue; let sum = 0, c = 0; for (let j = 5; j <= 16; j++) { sum += P[i - j] || 0; sum += P[i + j] || 0; c += 2; } if (P[i] > 40 * (sum / c)) { Tn += P[i - 2] + P[i - 1] + P[i] + P[i + 1] + P[i + 2]; } }
    const line = P[at - 1] + P[at] + P[at + 1] + P[at - 2] + P[at + 2]; track.push(line > .35 * band && band > .12 * all ? Math.log2(at) : null);
  }
  let trav = 0, run = 0, n = 0; for (let i = 1; i < track.length; i++) if (track[i] !== null && track[i - 1] !== null) { const st = Math.abs(track[i] - track[i - 1]); if (st < .5) { trav += st; run += N / 4 / sr; n++; } }
  return { flat: +(F / (W + 1e-12)).toFixed(3), tonal: +(100 * Tn / (Td + 1e-12)).toFixed(1), sweep: +(n > 3 ? trav / run * Math.min(1, run / .08) : 0).toFixed(2) };
}
export function wav(buf) {
  const c = buf.numberOfChannels, n = buf.length, v = new DataView(new ArrayBuffer(44 + n * c * 2)), str = (o, s) => [...s].forEach((h, i) => v.setUint8(o + i, h.charCodeAt(0)));
  str(0, 'RIFF'); v.setUint32(4, 36 + n * c * 2, true); str(8, 'WAVEfmt '); v.setUint32(16, 16, true); v.setUint16(20, 1, true); v.setUint16(22, c, true); v.setUint32(24, buf.sampleRate, true); v.setUint32(28, buf.sampleRate * c * 2, true); v.setUint16(32, c * 2, true); v.setUint16(34, 16, true); str(36, 'data'); v.setUint32(40, n * c * 2, true);
  for (let k = 0; k < c; k++) { const d = buf.getChannelData(k); for (let i = 0; i < n; i++) v.setInt16(44 + (i * c + k) * 2, Math.round(Math.max(-1, Math.min(1, d[i])) * 32767), true); }
  const b = new Uint8Array(v.buffer); let s = ''; for (let i = 0; i < b.length; i += 32768) s += String.fromCharCode.apply(null, b.subarray(i, i + 32768)); return btoa(s);
}
/** Log-frequency spectrogram, 40 Hz .. 14 kHz, -84..0 dB. */
function spectro(buf, g, x, y, w, h) {
  const d = buf.getChannelData(0), sr = buf.sampleRate, N = 1024, img = g.createImageData(w, h), re = new Float32Array(N), im = new Float32Array(N), mag = new Float32Array(N / 2);
  for (let col = 0; col < w; col++) {
    const start = Math.floor(col / w * Math.max(1, d.length - N / 2)) - N / 4; for (let i = 0; i < N; i++) { re[i] = (d[start + i] || 0) * (.5 - .5 * Math.cos(2 * Math.PI * i / N)); im[i] = 0; } fft(re, im); for (let i = 0; i < N / 2; i++) mag[i] = Math.hypot(re[i], im[i]) / (N / 4);
    for (let row = 0; row < h; row++) {
      const f0 = 40 * Math.pow(350, 1 - (row + 1) / h), f1 = 40 * Math.pow(350, 1 - row / h); let lo = f0 / sr * N, hi = f1 / sr * N, m = 0; if (hi - lo < 1) { const i = Math.floor(lo), t = lo - i; m = mag[i] * (1 - t) + (mag[i + 1] || 0) * t; } else for (let i = Math.floor(lo); i <= Math.min(N / 2 - 1, hi); i++) m = Math.max(m, mag[i]);
      const v = Math.max(0, Math.min(1, 1 + 20 * Math.log10(m + 1e-9) / 84)), o = (row * w + col) * 4; img.data[o] = 255 * Math.min(1, v * 1.9); img.data[o + 1] = 255 * Math.max(0, v * 1.8 - .7); img.data[o + 2] = 255 * (v < .5 ? v * 1.2 : Math.max(0, .6 - (v - .5) * 2) + Math.max(0, v - .8) * 4); img.data[o + 3] = 255;
    }
  }
  g.putImageData(img, x, y);
}
export function sheet(items, cols, w, h) {
  const c = document.createElement('canvas'), rows = Math.ceil(items.length / cols); c.width = cols * (w + 4); c.height = rows * (h + 18); const g = c.getContext('2d'); g.fillStyle = '#222'; g.fillRect(0, 0, c.width, c.height); g.font = '11px sans-serif';
  items.forEach(([label, buf], i) => { const x = (i % cols) * (w + 4), y = Math.floor(i / cols) * (h + 18); spectro(buf, g, x, y + 16, w, h); g.fillStyle = '#fff'; g.fillText(label, x + 2, y + 12); }); return c.toDataURL('image/png');
}

// ====================================================================== replay through a real engine
/** Loads an engine module with its own SG and waits until every buffer the kits need is rendered. Works for the old and the new engine. */
export async function engine(url, kits = []) {
  const AC = globalThis.AudioContext; globalThis.AudioContext = globalThis.webkitAudioContext = undefined;       // no real context: replay() supplies the clock
  const mod = await import(url), SG = { event() {}, listener() {}, hud() {}, state() {}, world() {} }, audio = mod.initAudio(SG); globalThis.AudioContext = AC;
  if (audio.ready) { await audio.ready(); audio.bank.want(mod.SFX_NAMES.filter(n => !/^h\d/.test(n) || kits.includes(+n[1]))); for (const s of mod.MUSIC_STATES) audio.bank.wantSong(s); }
  await new Promise(r => setTimeout(r, 400)); for (;;) { const p = audio.debug().render; if (p.total > 0 && p.done >= p.total) break; await new Promise(r => setTimeout(r, 200)); }
  return { mod, SG, audio };
}
/** Runs a stream through an engine in virtual time and returns {buf, voices, log}. An engine can be replayed once per page load. */
export async function replay({ SG, audio }, stream, { rate = 44100, volumes = {}, me = null } = {}) {
  const seconds = stream.seconds, off = new OfflineAudioContext(2, Math.ceil(seconds * rate), rate), resume = OfflineAudioContext.prototype.resume.bind(off), real = { now: performance.now, si: setInterval, st: setTimeout, rnd: Math.random, AC: globalThis.AudioContext, connect: AudioNode.prototype.connect };
  Object.defineProperty(off, 'state', { get: () => 'running' }); off.resume = off.close = () => Promise.resolve(); let clock = 0, phase = 'game', tick = null; const voices = [], log = [], inGraph = new Set();
  let seed = 12345; Math.random = () => { seed = seed + 0x6D2B79F5 | 0; let t = Math.imul(seed ^ seed >>> 15, 1 | seed); t = t + Math.imul(t ^ t >>> 7, 61 | t) ^ t; return ((t ^ t >>> 14) >>> 0) / 4294967296; };
  const cbs = off.createBufferSource.bind(off);
  off.createBufferSource = () => {
    const s = cbs(), start = s.start.bind(s), stop = s.stop.bind(s); let rec = null;
    s.start = (when = 0, o, d) => { let g = 1; for (let n = s.__next, i = 0; n && i < 6 && !inGraph.has(n); n = n.__next, i++) if (n.gain && n instanceof GainNode) g *= n.gain.value || (n.__peak ?? 1); rec = { t: Math.max(when, off.currentTime), buf: s.buffer, gain: g, rate: s.playbackRate.value, loop: s.loop, bus: s.__bus === 'music' || (phase === 'tick' && !s.loop && !audio.trace) ? 'music' : 'sfx', end: 1e9 }; if (!s.loop) rec.end = rec.t + s.buffer.duration / rec.rate; voices.push(rec); return d === undefined ? (o === undefined ? start(when) : start(when, o)) : start(when, o, d); };
    s.stop = (when = 0) => { if (rec) rec.end = Math.min(rec.end, when - off.currentTime < .08 ? off.currentTime : when);   /* a stolen voice fading for a few ms counts as ended */ return stop(when); }; return s;
  };
  AudioNode.prototype.connect = function (to, ...a) { if (!this.__next && to instanceof AudioNode) this.__next = to; if (phase === 'build') { inGraph.add(this); inGraph.add(to); } return real.connect.call(this, to, ...a); };
  try {
    performance.now = () => clock * 1000 + 1e6; globalThis.AudioContext = function () { return off; }; globalThis.webkitAudioContext = undefined; globalThis.setInterval = fn => { tick = fn; return 1; }; globalThis.setTimeout = () => 0;
    phase = 'build'; audio.unlock(); phase = 'game'; globalThis.setInterval = real.si; globalThis.setTimeout = real.st; for (const k in volumes) audio.setVolume(k, volumes[k]);
    audio.trace?.(e => log.push(e));
    const q = 128 / rate, frames = new Map(), key = t => Math.max(1, Math.round(t / q)); for (const row of stream.log) { const k = key(row[0]); (frames.get(k) || frames.set(k, []).get(k)).push(row); } for (let t = .02; t < seconds - .02; t += .04) if (!frames.has(key(t))) frames.set(key(t), []);
    const order = [...frames.keys()].sort((a, b) => a - b).filter(k => k * q < seconds - .01); let i = 0, lastTick = -1;
    const step = async () => {
      clock = order[i] * q; for (const [, kind, ...a] of frames.get(order[i])) { if (kind === 'e') SG.event(...a); else if (kind === 'w') SG.world?.(...a); else if (kind === 'l') SG.listener(...a); else if (kind === 's') SG.state(...a); else if (kind === 'h') SG.hud(...a); else if (kind === 'ui') audio.ui(...a); }
      await null; await null; if (clock - lastTick >= .038) { lastTick = clock; phase = 'tick'; tick?.(); phase = 'game'; } if (++i < order.length) off.suspend(order[i] * q).then(step); resume();
    };
    off.suspend(order[0] * q).then(step); const buf = await off.startRendering(); return { buf, voices, log };
  } finally { performance.now = real.now; globalThis.setInterval = real.si; globalThis.setTimeout = real.st; Math.random = real.rnd; globalThis.AudioContext = real.AC; AudioNode.prototype.connect = real.connect; }
}
const envs = new WeakMap(), FR = .02;
function env(buf) { let e = envs.get(buf); if (e) return e; const d = buf.getChannelData(0), n = Math.round(FR * buf.sampleRate); e = new Float32Array(Math.ceil(d.length / n)); for (let i = 0; i < e.length; i++) { let s = 0, c = 0; for (let j = i * n; j < Math.min(d.length, (i + 1) * n); j++) { s += d[j] * d[j]; c++; } e[i] = Math.sqrt(s / Math.max(1, c)); } envs.set(buf, e); return e; }
/** Density of the effects: voices started, simultaneous, and the share of time with more than four foreground sounds. */
export function density(voices, seconds, trim = 1) {
  const v = voices.filter(x => x.bus === 'sfx'), count = [], fore = []; let quarter = 0; const starts = v.filter(x => !x.loop).map(x => x.t).sort((a, b) => a - b);
  for (let i = 0, j = 0; i < starts.length; i++) { while (starts[i] - starts[j] >= .25) j++; quarter = Math.max(quarter, i - j + 1); }
  for (let t = 0; t < seconds; t += FR) { const lv = []; let n = 0; for (const x of v) { if (t < x.t || t >= x.end) continue; n++; const e = env(x.buf), at = (t - x.t) * x.rate, i = Math.floor(x.loop ? (at % x.buf.duration) / FR : at / FR); lv.push((e[i] || 0) * x.gain * trim); } count.push(n); const top = Math.max(0, ...lv); fore.push(lv.filter(l => l > .012 && l > top * .251).length); }
  return { perSecond: +(starts.length / seconds).toFixed(1), quarterMax: quarter, meanVoices: +mean(count).toFixed(1), p95Voices: pct(count, .95), maxVoices: Math.max(...count), masked: +(100 * fore.filter(n => n > 4).length / fore.length).toFixed(1), meanFore: +mean(fore).toFixed(2) };
}
