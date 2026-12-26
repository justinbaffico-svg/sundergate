// Building blocks for every generated buffer: recorded cuts (web/audio/packs.json) layered with noise, modal resonators,
// granular debris and saturation, rendered with OfflineAudioContext. A recipe never cares whether the recordings arrived:
// k.s('boom1', ...) falls back to a synthesised stand-in of the same family.
export const SR = 32000;                                   // render rate of every generated buffer
export const clamp = (v, a, b) => v < a ? a : v > b ? b : v;
export const db = v => Math.pow(10, v / 20);
export function mulberry(seed) { let a = seed >>> 0; return () => { a = a + 0x6D2B79F5 | 0; let t = Math.imul(a ^ a >>> 15, 1 | a); t = t + Math.imul(t ^ t >>> 7, 61 | t) ^ t; return ((t ^ t >>> 14) >>> 0) / 4294967296; }; }
export const hash = s => { let h = 2166136261; for (let i = 0; i < s.length; i++) h = Math.imul(h ^ s.charCodeAt(i), 16777619); return h >>> 0; };
export const OAC = globalThis.OfflineAudioContext || globalThis.webkitOfflineAudioContext;

// ====================================================================== recorded cuts
export const cuts = new Map();                             // name -> AudioBuffer (mono, SR)
const base = new URL('../../audio/', import.meta.url);
let packIndex = null; const packState = {};
/** Loads one pack ('impact' | 'texture' | 'music'). Resolves true when its cuts are ready, false if anything failed. */
export function loadPack(name) {
  return packState[name] || (packState[name] = (async () => {
    try {
      packIndex = packIndex || fetch(new URL('packs.json', base)).then(r => { if (!r.ok) throw new Error('packs.json ' + r.status); return r.json(); });
      const info = (await packIndex)[name], res = await fetch(new URL(info.file, base)); if (!res.ok) throw new Error(info.file + ' ' + res.status);
      const bytes = await res.arrayBuffer(), ctx = new OAC(1, 1, SR);
      const buf = await new Promise((ok, no) => { const p = ctx.decodeAudioData(bytes, ok, no); p?.catch?.(no); });
      const d = buf.getChannelData(0); let at = 0, top = 0;
      for (let i = 0, n = Math.min(d.length, SR * .115 | 0); i < n; i++) { const v = Math.abs(d[i]); if (v > top) { top = v; at = i; } }   // sync click: cancels codec delay
      const shift = top > .1 ? at - Math.round(info.sync * SR) : 0;
      for (const [cut, [start, len]] of Object.entries(info.cuts)) {
        const from = Math.max(0, Math.round(start * SR) + shift), n = Math.min(Math.round(len * SR), d.length - from), b = ctx.createBuffer(1, Math.max(1, n), SR);
        b.getChannelData(0).set(d.subarray(from, from + n)); cuts.set(cut, b);
      }
      return true;
    } catch (e) { console.info('audio: using synthesis instead of', name, String(e?.message || e)); return false; }
  })());
}
const reversed = new WeakMap();
function backwards(b) { let r = reversed.get(b); if (!r) { r = new OAC(1, 1, SR).createBuffer(1, b.length, SR); r.getChannelData(0).set(Float32Array.from(b.getChannelData(0)).reverse()); reversed.set(b, r); } return r; }

// ====================================================================== sources
const noiseCache = {};
function noiseData(color) {
  if (noiseCache[color]) return noiseCache[color];
  const n = SR * 3, d = new Float32Array(n), r = mulberry(hash(color)); let b0 = 0, b1 = 0, b2 = 0, last = 0;
  for (let i = 0; i < n; i++) {
    const w = r() * 2 - 1;
    if (color === 'pink') { b0 = .997 * b0 + .029591 * w; b1 = .985 * b1 + .032534 * w; b2 = .95 * b2 + .048056 * w; d[i] = (b0 + b1 + b2 + .05 * w) * 1.6; }
    else if (color === 'brown') { last = (last + .02 * w) / 1.02; d[i] = last * 3.5; } else d[i] = w;
  }
  return noiseCache[color] = d;
}
const curves = {};
export function driveCurve(amount) {
  if (curves[amount]) return curves[amount];
  const c = new Float32Array(1025), norm = Math.tanh(amount); for (let i = 0; i < 1025; i++) c[i] = Math.tanh(amount * (i / 512 - 1)) / norm; return curves[amount] = c;
}
// Material presets for modal bodies and debris grains: base Hz range, mode spread, decay, noise share.
const MAT = {
  stone: { f: [180, 1500], modes: [1, 1.71, 2.83, 4.4], q: 7, d: [.012, .06], thud: .35 }, dirt: { f: [90, 620], modes: [1, 1.9], q: 1.6, d: [.015, .07], thud: .5 },
  wood: { f: [170, 900], modes: [1, 2.43, 4.1, 6.3], q: 14, d: [.02, .09], thud: .15 }, metal: { f: [240, 1700], modes: [1, 1.47, 2.09, 2.56, 3.39, 4.08], q: 34, d: [.05, .2], thud: .1 },
  crystal: { f: [700, 3200], modes: [1, 1.61, 2.27, 3.13], q: 26, d: [.02, .1], thud: .08 }, leaf: { f: [1800, 6500], modes: [1], q: 1.1, d: [.015, .06], thud: 0 },
};

/** A kit is bound to one offline render: context, output, rng. All times are seconds. */
export function makeKit(c, out, rng, variant = 0) {
  const nb = {}, noiseBuf = col => nb[col] || (nb[col] = (() => { const b = c.createBuffer(1, SR * 3, SR); b.getChannelData(0).set(noiseData(col)); return b; })());
  const filt = (type, f, q, dest) => { const n = c.createBiquadFilter(); n.type = type; n.frequency.value = Math.min(f, SR * .49); n.Q.value = q; n.connect(dest); return n; };
  const glide = (p, t, from, to, d) => { p.setValueAtTime(from, t); if (to && to !== from) p.exponentialRampToValueAtTime(clamp(to, 1, SR * .49), t + d); };
  function env(t, o, dest) {                               // attack a, hold h, then exponential decay to silence at t + d
    const g = c.createGain(); g.connect(dest); const a = o.a ?? .002, h = o.h ?? 0, d = o.d ?? .3, v = o.g ?? .5, p = g.gain;
    p.setValueAtTime(0, 0); p.setValueAtTime(0, t); p.linearRampToValueAtTime(v, t + a); p.setValueAtTime(v, t + a + h);
    p.exponentialRampToValueAtTime(Math.max(v * .001, 1e-5), t + Math.max(d, a + h + .005)); p.linearRampToValueAtTime(0, t + d + .006); return g;
  }
  function chain(o, t, dest) {                             // optional filters and drive; returns the input node
    let head = env(t, o, dest); const d = o.d ?? .3;
    if (o.drive) { const w = c.createWaveShaper(); w.curve = driveCurve(o.drive); w.connect(head); head = w; }
    for (const [key, type] of [['lp', 'lowpass'], ['hp', 'highpass'], ['bp', 'bandpass']]) if (o[key] !== undefined) { head = filt(type, o[key], o.q ?? (type === 'bandpass' ? 1 : .7), head); glide(head.frequency, t, o[key], o[key + 'To'], d); }
    return head;
  }
  const k = {
    c, out, rng, v: variant,
    r: (a, b) => a + (b - a) * rng(), pick: a => a[Math.floor(rng() * a.length)],
    /** Different entry per variant, so takes differ in source, not just pitch. */
    alt: (...a) => a[variant % a.length],
    has: n => cuts.has(n),
    /** Recorded layer. g gain, r rate, off start offset, d length, a/h envelope, rev backwards, plus lp/hp/bp(.To)/drive. */
    s(name, t, o = {}) {
      let b = cuts.get(name); if (!b) return standIn(k, name, t, o); if (o.rev) b = backwards(b);
      const rate = (o.r ?? 1) * k.r(.985, 1.015), off = o.off ?? 0, len = Math.max(.02, (b.duration - off) / rate), whole = o.d === undefined, d = Math.min(o.d ?? len, len);
      let dest; const v = o.g ?? .5, a = o.a ?? .001;
      if (whole) { const g = c.createGain(); g.connect(out); g.gain.setValueAtTime(a > .002 ? 0 : v, t); if (a > .002) g.gain.linearRampToValueAtTime(v, t + a); dest = chainNoEnv(o, t, d, g); }
      else dest = chain({ ...o, d, a, g: v, h: o.h ?? d * .3 }, t, out);
      const s = c.createBufferSource(); s.buffer = b; s.playbackRate.value = rate; s.connect(dest); s.start(t, off); s.stop(t + d + .02); return true;
    },
    /** Filtered noise with a natural envelope. col white|pink|brown, am flutter Hz, amd depth. */
    n(t, o) {
      const d = o.d ?? .3; let dest = chain(o, t, out);
      if (o.am) { const g = c.createGain(), src = c.createBufferSource(), lp = filt('lowpass', o.am, .7, g.gain); g.gain.value = 1 - (o.amd ?? .5) * .5; g.connect(dest); dest = g; const amp = c.createGain(); amp.gain.value = (o.amd ?? .5) * 2.2 * Math.sqrt(400 / o.am); amp.connect(lp); src.buffer = noiseBuf('pink'); src.loop = true; src.connect(amp); src.start(t, rng() * 2); src.stop(t + d + .02); }   // random, never a tremolo
      const s = c.createBufferSource(); s.buffer = noiseBuf(o.col || 'pink'); s.loop = true; s.connect(dest); s.start(t, rng() * 2.5); s.stop(t + d + .02);
    },
    /** Sub weight: one low sine with a short settling drop (under an octave), optionally saturated. */
    sub(t, o = {}) { const d = o.d ?? .4, dest = chain({ a: .003, ...o, d, g: o.g ?? .8 }, t, out), osc = c.createOscillator(), f = o.f ?? 58; osc.frequency.setValueAtTime(f, t); osc.frequency.exponentialRampToValueAtTime(o.to ?? f * .66, t + Math.min(d, o.sd ?? .09 + d * .25)); osc.connect(dest); osc.start(t); osc.stop(t + d + .02); },
    /** Struck object: a noise burst exciting inharmonic resonances whose decay shortens with frequency. */
    body(t, o) {
      const m = MAT[o.mat || 'metal'], f0 = o.f ?? 200, n = o.n ?? 9, d = o.d ?? .5, dest = env(t, { a: .001, h: d * .2, d: d * 1.1, g: o.g ?? .4 }, out);
      for (let i = 0; i < n; i++) {
        const f = f0 * m.modes[i % m.modes.length] * Math.pow(1.93, Math.floor(i / m.modes.length)) * k.r(.96, 1.04); if (f > SR * .42) continue;
        const dd = d / (1 + i * .22), g = c.createGain(), bp = filt('bandpass', f, m.q * (o.q ?? 1), g), s = c.createBufferSource(); g.connect(dest);
        g.gain.setValueAtTime((o.tilt ?? 1.5) / (1 + i * .3), t); g.gain.exponentialRampToValueAtTime(.001, t + dd);
        s.buffer = noiseBuf('white'); s.loop = true; const eg = env(t, { a: .0008, h: .004, d: .02 + dd * .25, g: 1.6 }, bp); s.connect(eg); s.start(t, rng() * 2.5); s.stop(t + dd + .05);
      }
    },
    /** Randomly placed events; bias > 1 packs them toward the start. */
    scatter(t, n, span, fn, bias = 1.7) { for (let i = 0; i < n; i++) { const u = Math.pow(rng(), bias); fn(t + u * span, 1 - u * .8, i); } },
    /** Granular debris of one material. size > 1 = larger, lower pieces. */
    grit(t, o) {
      const m = MAT[o.mat || 'stone'], size = o.size ?? 1;
      k.scatter(t, o.n ?? 20, o.span ?? .6, (x, a) => {
        const f = Math.exp(k.r(Math.log(m.f[0]), Math.log(m.f[1]))) / size, d = k.r(m.d[0], m.d[1]) * Math.sqrt(size), g = (o.g ?? .3) * a * k.r(.35, 1);
        k.n(x, { col: 'white', d, a: .0006, g, bp: f, q: m.q * k.r(.5, 1.2) }); if (m.modes.length > 1) k.n(x, { col: 'white', d: d * .7, a: .0006, g: g * .6, bp: f * m.modes[1 + Math.floor(rng() * (m.modes.length - 1))], q: m.q });
        if (rng() < m.thud) k.n(x, { col: 'brown', d: d * 1.6, a: .001, g: g * 1.4, lp: 320 / size });
      }, o.bias ?? 1.7);
    },
    /** Air displaced by something heavy. Broad noise, no whistle: f..to is the band centre in Hz. */
    air(t, o) { const d = o.d ?? .3, p = o.peak ?? .5; k.n(t, { d, a: d * p, g: o.g ?? .4, bp: o.f ?? 260, bpTo: o.to ?? 900, q: o.q ?? .7 }); k.n(t, { col: 'brown', d: d * 1.1, a: d * p, g: (o.g ?? .4) * (o.low ?? .8), lp: o.lowf ?? 220 }); },
    /** Low rough growl: irregular pulses through a throat of noise. */
    growl(t, o) {
      const d = o.d ?? 1, f = o.f ?? 46, dest = chain({ a: .08, h: d * .4, lp: 900, drive: 2.5, ...o, d, g: o.g ?? .4 }, t, out), osc = c.createOscillator(), j = c.createBufferSource(), jg = c.createGain();
      osc.type = 'sawtooth'; osc.frequency.value = f; j.buffer = noiseBuf('pink'); j.loop = true; j.playbackRate.value = .02; jg.gain.value = f * .5; j.connect(jg); jg.connect(osc.frequency); osc.connect(dest); osc.start(t); osc.stop(t + d + .02); j.start(t, rng() * 2); j.stop(t + d + .02);
      k.n(t, { d, a: o.a ?? .08, h: d * .3, g: (o.g ?? .4) * 1.1, bp: f * 7, q: .8, am: f * .7, amd: .9 });
    },
    /** Electric discharge: sparse irregular snaps over a dirty mains rumble. Never a pitched sweep. */
    arc(t, o) {
      const d = o.d ?? .3, g = o.g ?? .5; k.scatter(t, Math.round((o.dens ?? 90) * d), d, (x, a) => k.n(x, { col: 'white', d: k.r(.003, .018), a: .0003, g: g * k.r(.3, 1.3) * a, bp: k.r(900, 6500), q: k.r(.6, 2) }), o.bias ?? 1.3);
      k.s('buzz', t, { d, g: g * .5, r: k.r(.5, .62), off: k.r(0, .3), lp: o.lp ?? 2600, drive: 2 });
    },
    /** Fire: slow roar with random flutter plus crackle. */
    fire(t, o) { const d = o.d ?? .6, g = o.g ?? .5; k.s('fire', t, { d, g: g * 1.1, r: o.r ?? 1.25, off: k.r(0, .8), a: o.a ?? .03, h: o.h ?? d * .45, hp: 60 }); k.n(t, { d, a: o.a ?? .03, h: o.h ?? d * .4, g: g * .7, bp: o.f ?? 520, q: .5, am: 34, amd: .9 }); if (o.crackle !== 0) k.scatter(t, Math.round(d * 26), d, (x, a) => k.n(x, { col: 'white', d: .008, a: .0004, g: g * .5 * a * rng(), bp: k.r(1500, 6000), q: 1.4 }), 1); },
  };
  function chainNoEnv(o, t, d, dest) {
    let head = dest; if (o.drive) { const w = c.createWaveShaper(); w.curve = driveCurve(o.drive); w.connect(head); head = w; }
    for (const [key, type] of [['lp', 'lowpass'], ['hp', 'highpass'], ['bp', 'bandpass']]) if (o[key] !== undefined) { head = filt(type, o[key], o.q ?? (type === 'bandpass' ? 1 : .7), head); glide(head.frequency, t, o[key], o[key + 'To'], d); } return head;
  }
  return k;
}

/** Synthesised replacement for a recorded cut, chosen by family. Keeps level, length and filters roughly alike. */
const LEN = { boom: 1.1, drum: .8, thunk: .4, cajon: .25, log: .35, side: .5, gate: .9, clang: .8, anvil: .3, brake: .45, latch: .3, lock: .35, tool: .4, crack: 1.8, crackle: .8, roll: 3.6, canyon: 1.5, rub: 1.1, stone: .3, pebble: .6, grind: 1.6, brick: .8, crunch: .4, twigs: 1.3, splinter: .3, glass: .4, giz: .5, ratchet: .2, chain: .7, slap: .1, fire: 3, embers: 1.6, sizzle: 1.4, pfire: 1.6, steam: 2.4, vent: 2.6, breath: 1.6, sand: 2, swell: 2.4, cymscr: .8, roar: 2.4, growl: 3, bison: 1, bark: 1.4, didge: 2.6, moan: 2.4, buzz: 1.1, scrape: 1.4, gong: 1.6, tam: 3, bowed: 1.9, ice: 1.9, mud: .7 };
function standIn(k, name, t, o) {
  const fam = name.replace(/\d+$/, ''), r = o.r ?? 1, d = Math.min(o.d ?? 9, (LEN[fam] ?? .8) / r), g = o.g ?? .5, pass = { lp: o.lp, hp: o.hp, lpTo: o.lpTo }, clean = x => { for (const q in x) if (x[q] === undefined) delete x[q]; return x; };
  const n = x => k.n(t, clean({ ...pass, ...x })), swellA = o.rev ? d * .95 : undefined;
  switch (fam) {
    case 'boom': case 'drum': case 'thunk': case 'cajon': case 'log': case 'side': case 'gate': case 'canyon':
      k.sub(t, { f: 74 * r, to: 46 * r, d: d * .6, g: g * .8, a: swellA ?? .002 }); n({ d: d * .35, g: g * .8, col: 'pink', lp: o.lp ?? 2600 * r, lpTo: 300, a: swellA ?? .001 }); n({ d, g: g * .5, col: 'brown', lp: 420, a: swellA ?? .004 }); if (fam === 'boom' || fam === 'gate') k.body(t, { mat: 'metal', f: 115 * r, d: d * .6, g: g * .5 }); break;
    case 'clang': case 'anvil': case 'brake': case 'latch': case 'lock': case 'tool': k.body(t, { mat: 'metal', f: (fam === 'anvil' ? 900 : fam === 'brake' ? 620 : 210) * r, d, g }); n({ d: .05, g: g * .7, col: 'pink', a: .0006 }); break;
    case 'crack': case 'crackle': case 'roll': n({ d: .12, g, col: 'white', lp: o.lp ?? 6000, a: swellA ?? .001 }); n({ d, g: g * .9, col: 'brown', lp: 1300, lpTo: 180, am: 22, amd: .9, a: swellA ?? .006 }); break;
    case 'rub': case 'stone': case 'brick': case 'grind': k.grit(t, { mat: 'stone', n: Math.round(8 + d * 24), span: d, g: g * .9, size: 1 / r }); n({ d, g: g * .25, col: 'brown', lp: 700 }); break;
    case 'pebble': k.grit(t, { mat: 'stone', n: 16, span: d, g: g * .7, size: .5 }); break;
    case 'crunch': case 'twigs': case 'splinter': k.grit(t, { mat: 'wood', n: Math.round(8 + d * 14), span: d, g: g * .9 }); break;
    case 'glass': k.grit(t, { mat: 'crystal', n: 16, span: d, g: g * .7 }); break;
    case 'giz': case 'ratchet': case 'chain': case 'slap': k.grit(t, { mat: 'metal', n: fam === 'slap' ? 2 : Math.round(4 + d * 16), span: fam === 'slap' ? .004 : d, g: g * .6, size: .6, bias: 1 }); break;
    case 'roar': case 'growl': case 'bison': case 'bark': case 'didge': case 'moan': k.growl(t, { f: (fam === 'moan' ? 38 : 52) * r, d, g, a: swellA ?? d * .15, lp: fam === 'moan' ? 260 : 900 }); break;
    case 'scrape': case 'gong': case 'tam': case 'bowed': case 'ice': k.body(t, { mat: 'metal', f: (fam === 'ice' ? 260 : 160) * r, d, g: g * .7, n: 14, q: .8 }); break;
    case 'mud': k.scatter(t, 7, d, (x, a) => k.n(x, { d: .09, a: .02, g: g * a, bp: k.r(110, 300), q: 3 }), 1); break;
    case 'buzz': n({ d, g: g * .6, col: 'white', bp: 900 * r, q: .8, am: 100, amd: 1 }); break;
    default: n({ d, g: g * .7, col: fam === 'vent' || fam === 'breath' ? 'brown' : 'pink', a: swellA ?? Math.min(.2, d * .2), h: d * .3, am: 30, amd: .5, ...(fam === 'sizzle' || fam === 'cymscr' || fam === 'embers' ? { hp: 1400 } : {}) });
  }
  return false;
}

// ====================================================================== finishing
/** Remove DC, saturate a little, trim the tail, then normalise by perceived loudness (loudest 100 ms) with at most +6 dBFS peaks. */
function finish(ctx, src, o) {
  const d = src.getChannelData(0), n0 = d.length, R = Math.exp(-2 * Math.PI * 24 / SR); let x1 = 0, y1 = 0, max = 0;
  for (let i = 0; i < n0; i++) { const x = d[i], y = x - x1 + R * y1; x1 = x; y1 = y; d[i] = y; const a = Math.abs(y); if (a > max) max = a; }
  if (!(max > 1e-6)) return src;
  const sat = o.sat ?? 1.25, inv = 1 / max; if (sat > 0) for (let i = 0; i < n0; i++) d[i] = Math.tanh(d[i] * inv * sat); else for (let i = 0; i < n0; i++) d[i] *= inv;
  let end = n0 - 1; while (end > 64 && Math.abs(d[end]) < .0022) end--;
  let n = Math.min(n0, end + 320);
  // Rough K-weighting: cut below 70 Hz, lift above 1.8 kHz.
  const w = Math.round(SR * .1), H = Math.exp(-2 * Math.PI * 70 / SR), S = 1 - Math.exp(-2 * Math.PI * 1800 / SR); let hx = 0, hy = 0, lo = 0, acc = 0, best = 0; const ring = new Float32Array(w);
  for (let i = 0; i < n; i++) { const x = d[i], y = x - hx + H * hy; hx = x; hy = y; lo += (y - lo) * S; const z = lo + (y - lo) * 1.5, e = z * z, j = i % w; acc += e - ring[j]; ring[j] = e; if (acc > best) best = acc; }
  let k = .16 / Math.sqrt(best / w + 1e-12); k = Math.min(k, 1.9);
  if (o.loop) {                                            // equal-power crossfade of the tail into the head
    const len = Math.min(n0, Math.round(o.loop * SR)), x = Math.round(.35 * SR), body = len - x, out = ctx.createBuffer(1, body, SR), b = out.getChannelData(0);
    for (let i = 0; i < body; i++) { const u = i / x; b[i] = k * (i < x ? d[i] * Math.sin(u * Math.PI / 2) + d[body + i] * Math.cos(u * Math.PI / 2) : d[i]); } return out;
  }
  const out = ctx.createBuffer(1, n, SR), b = out.getChannelData(0), fi = 16, fo = Math.min(Math.round(SR * .03), n >> 2);
  for (let i = 0; i < n; i++) b[i] = d[i] * k * (i < fi ? i / fi : 1) * (i > n - fo ? (n - i) / fo : 1);
  return out;
}
export async function renderDry(name, variant, o, gen) {
  const ctx = new OAC(1, Math.ceil(((o.loop || o.dur) + .08) * SR), SR); gen(makeKit(ctx, ctx.destination, mulberry(hash(name) + variant * 7919), variant)); return finish(ctx, await ctx.startRendering(), o);
}
