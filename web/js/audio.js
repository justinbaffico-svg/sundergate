// SUNDERGATE audio. Everything is synthesised with Web Audio: effects and instrument notes are
// pre-rendered into AudioBuffers with OfflineAudioContext, the score is sequenced live from them.
// Entry point: initAudio(SG). `lab` is for tools/audio_lab.html and tools/audio_test.mjs.

const SR = 32000;                      // render rate of every generated buffer
const clamp = (v, a, b) => v < a ? a : v > b ? b : v;
const mtof = m => 440 * Math.pow(2, (m - 69) / 12);
function mulberry(seed) { let a = seed >>> 0; return () => { a = a + 0x6D2B79F5 | 0; let t = Math.imul(a ^ a >>> 15, 1 | a); t = t + Math.imul(t ^ t >>> 7, 61 | t) ^ t; return ((t ^ t >>> 14) >>> 0) / 4294967296; }; }
const hash = s => { let h = 2166136261; for (let i = 0; i < s.length; i++) h = Math.imul(h ^ s.charCodeAt(i), 16777619); return h >>> 0; };
const OAC = globalThis.OfflineAudioContext || globalThis.webkitOfflineAudioContext;

// ====================================================================== synthesis primitives
// A "kit" k is bound to one offline render: context, output node, rng. All times are seconds.
const noiseCache = {};
function noiseData(color) {
  if (noiseCache[color]) return noiseCache[color];
  const n = SR * 3, d = new Float32Array(n), r = mulberry(hash(color));
  let b0 = 0, b1 = 0, b2 = 0, last = 0;
  for (let i = 0; i < n; i++) {
    const w = r() * 2 - 1;
    if (color === 'pink') { b0 = .997 * b0 + .029591 * w; b1 = .985 * b1 + .032534 * w; b2 = .95 * b2 + .048056 * w; d[i] = (b0 + b1 + b2 + .05 * w) * 1.6; }
    else if (color === 'brown') { last = (last + .02 * w) / 1.02; d[i] = last * 3.5; }
    else d[i] = w;
  }
  return noiseCache[color] = d;
}
const curveCache = {};
function driveCurve(amount) {
  if (curveCache[amount]) return curveCache[amount];
  const c = new Float32Array(1025), norm = Math.tanh(amount);
  for (let i = 0; i < 1025; i++) c[i] = Math.tanh(amount * (i / 512 - 1)) / norm;
  return curveCache[amount] = c;
}

function makeKit(c, out, rng) {
  const noiseBufs = {};
  const noiseBuf = col => noiseBufs[col] || (noiseBufs[col] = (() => { const b = c.createBuffer(1, SR * 3, SR); b.getChannelData(0).set(noiseData(col)); return b; })());
  const gain = (v, dest) => { const g = c.createGain(); g.gain.value = v; g.connect(dest); return g; };
  const filt = (type, f, q, dest) => { const n = c.createBiquadFilter(); n.type = type; n.frequency.value = f; n.Q.value = q; n.connect(dest); return n; };
  const shaper = (amt, dest) => { const w = c.createWaveShaper(); w.curve = driveCurve(amt); w.connect(dest); return w; };
  // Envelope gain node: attack a, hold h, exponential-ish decay to silence at t+d.
  function env(t, o, dest) {
    const g = c.createGain(); g.connect(dest);
    const a = o.a ?? .002, h = o.h ?? 0, d = o.d ?? .3, v = o.g ?? .5, p = g.gain;
    p.setValueAtTime(0, 0); p.setValueAtTime(0, t); p.linearRampToValueAtTime(v, t + a);
    p.setValueAtTime(v, t + a + h); p.exponentialRampToValueAtTime(Math.max(v * .001, 1e-5), t + Math.max(d, a + h + .005)); p.linearRampToValueAtTime(0, t + d + .006);
    return g;
  }
  const sweep = (p, t, from, to, d) => { p.setValueAtTime(from, t); if (to && to !== from) p.exponentialRampToValueAtTime(Math.max(to, 1), t + d); };
  function chain(o, t, dest) {                // optional filter/drive after a source, returns its input
    let head = env(t, o, dest);
    if (o.drive) head = shaper(o.drive, head);
    const d = o.d ?? .3;
    for (const [key, type] of [['lp', 'lowpass'], ['hp', 'highpass'], ['bp', 'bandpass']]) {
      if (o[key] === undefined) continue;
      head = filt(type, o[key], o.q ?? (type === 'bandpass' ? 2 : .7), head); sweep(head.frequency, t, o[key], o[key + 'To'], d);
    }
    return head;
  }
  const k = {
    c, rng, out,
    r: (a, b) => a + (b - a) * rng(),
    pick: a => a[Math.floor(rng() * a.length)],
    /** Oscillator with pitch sweep, FM, vibrato. */
    tone(t, o) {
      const d = o.d ?? .3, dest = chain(o, t, o.to_ || out);
      const osc = c.createOscillator(); osc.type = o.w || 'sine';
      sweep(osc.frequency, t, o.f, o.to, o.sd ?? d);
      if (o.det) osc.detune.value = o.det;
      if (o.fm) {
        const m = c.createOscillator(), mg = c.createGain(); m.frequency.value = o.f * (o.fmr ?? 1.41);
        mg.gain.setValueAtTime(o.fm * o.f, t); mg.gain.exponentialRampToValueAtTime(Math.max(1, o.fm * o.f * .05), t + d);
        m.connect(mg); mg.connect(osc.frequency); m.start(t); m.stop(t + d + .02);
      }
      if (o.vib) { const m = c.createOscillator(), mg = c.createGain(); m.frequency.value = o.vib; mg.gain.value = o.vibd ?? 20; m.connect(mg); mg.connect(osc.detune); m.start(t); m.stop(t + d + .02); }
      osc.connect(dest); osc.start(t); osc.stop(t + d + .02);
    },
    /** Filtered noise burst. col: white|pink|brown. am: flutter rate in Hz. */
    noise(t, o) {
      const d = o.d ?? .3; let dest = chain(o, t, o.to_ || out);
      if (o.am) {
        const g = c.createGain(); g.gain.value = 1 - (o.amd ?? .5) * .5; g.connect(dest); dest = g;
        const l = c.createOscillator(), lg = c.createGain(); l.type = o.amw || 'sine'; l.frequency.value = o.am; lg.gain.value = (o.amd ?? .5) * .5; l.connect(lg); lg.connect(g.gain); l.start(t); l.stop(t + d + .02);
      }
      const s = c.createBufferSource(); s.buffer = noiseBuf(o.col || 'white'); s.loop = true; s.connect(dest); s.start(t, rng() * 2.5); s.stop(t + d + .02);
    },
    /** Inharmonic partials with their own decay: metal, wood, glass, stone. */
    modal(t, o) {
      const ratios = o.ratios || [1, 2.76, 5.4, 8.93];
      ratios.forEach((r, i) => { const f = o.f * r * k.r(.992, 1.008); if (f < SR * .45) k.tone(t, { w: 'sine', f, d: (o.d ?? .5) / (1 + i * (o.damp ?? .5)), g: (o.g ?? .3) / (1 + i * (o.tilt ?? .6)), a: o.a ?? .001 }); });
    },
    /** Randomly placed grains: debris, crackle, chain rattle, leaves. */
    grains(t, n, span, fn, bias = 1.6) { for (let i = 0; i < n; i++) { const u = Math.pow(rng(), bias); fn(t + u * span, 1 - u * .8, i); } },
    /** Electric arc: band noise and a square wave, both jumping at random. */
    zap(t, o) {
      const d = o.d ?? .25, g = env(t, o, out), gate = gain(1, g);
      for (let x = t; x < t + d; x += k.r(.006, .022)) gate.gain.setValueAtTime(rng() < .25 ? .08 : k.r(.4, 1), x);
      const bp = filt('bandpass', o.f ?? 2400, 1.1, gate), s = c.createBufferSource(); s.buffer = noiseBuf('white'); s.loop = true; s.connect(bp); s.start(t, rng()); s.stop(t + d + .02);
      const hp = filt('highpass', 300, .7, gate), osc = c.createOscillator(), og = gain(.35, hp); osc.type = 'square';
      for (let x = t; x < t + d; x += k.r(.008, .03)) osc.frequency.setValueAtTime(k.r(60, o.hi ?? 900), x);
      osc.connect(og); osc.start(t); osc.stop(t + d + .02);
    },
    /** Sung vowel: detuned saws through three formant bands. */
    choir(t, o) {
      const d = o.d ?? 1, vowel = { a: [730, 1090, 2440], o: [520, 800, 2400], u: [320, 800, 2240], e: [500, 1750, 2450] }[o.vowel || 'a'];
      const g = env(t, { a: o.a ?? .15, h: o.h ?? d * .35, d, g: o.g ?? .3 }, out);
      const bands = vowel.map((f, i) => filt('bandpass', f, 7 + i * 2, gain([1.6, 1.0, .4][i], g)));
      for (const f of o.notes) for (const det of [-9, 8]) {
        const s = c.createOscillator(), v = c.createOscillator(), vg = c.createGain(); s.type = 'sawtooth'; s.frequency.value = f; s.detune.value = det + k.r(-4, 4);
        v.frequency.value = k.r(4.6, 5.8); vg.gain.value = 11; v.connect(vg); vg.connect(s.detune);
        for (const b of bands) s.connect(b); s.start(t); v.start(t); s.stop(t + d + .02); v.stop(t + d + .02);
      }
    },
    chime(t, o) { k.modal(t, { f: o.f, ratios: [1, 2.01, 2.76, 5.4], d: o.d ?? .7, g: o.g ?? .2, damp: .7, tilt: .8 }); },
    whoosh(t, o) { k.noise(t, { d: o.d ?? .3, a: (o.d ?? .3) * (o.peak ?? .5), g: o.g ?? .4, col: o.col || 'pink', bp: o.f ?? 400, bpTo: o.to ?? 2400, q: o.q ?? 1.4 }); },
    thump(t, o = {}) { k.tone(t, { f: o.f ?? 130, to: o.to ?? 42, sd: .09, d: o.d ?? .25, g: o.g ?? .8, drive: o.drive }); k.noise(t, { d: .03, g: (o.g ?? .8) * .35, lp: 2500 }); },
    crack(t, o = {}) { k.noise(t, { d: o.d ?? .05, g: o.g ?? .7, hp: o.hp ?? 1800, a: .0005 }); k.tone(t, { w: 'square', f: 900, to: 90, d: .035, g: (o.g ?? .7) * .35 }); },
    rocks(t, n, span, g = .25) { k.grains(t, n, span, (x, a) => { if (rng() < .65) k.noise(x, { d: k.r(.02, .07), g: g * a * k.r(.5, 1), bp: k.r(300, 2600), q: k.r(1.5, 6) }); else k.tone(x, { f: k.r(90, 260), to: 50, d: k.r(.04, .12), g: g * a * 1.2 }); }); },
    clank(t, f, g = .3, d = .35) { k.modal(t, { f, ratios: [1, 1.83, 2.67, 3.91, 5.62, 7.4], d, g, damp: .35, tilt: .35 }); k.noise(t, { d: .02, g: g * .9, hp: 2500 }); },
    rattle(t, n, span, f, g = .12) { k.grains(t, n, span, (x, a) => k.modal(x, { f: f * k.r(.8, 1.35), ratios: [1, 2.3, 3.7], d: .06, g: g * a }), 1); },
    beep(t, f, d = .07, g = .2, w = 'square') { k.tone(t, { w, f, d, g, h: d * .6, lp: 5000 }); },
    flame(t, d, g = .4, f = 700) { k.noise(t, { d, a: .04, h: d * .5, g, col: 'pink', bp: f, bpTo: f * .6, q: .8, am: 23, amd: .55 }); k.noise(t, { d, a: .05, h: d * .4, g: g * .8, col: 'brown', lp: 500, am: 13, amd: .7 }); },
  };
  return k;
}

// ====================================================================== sound registry
// name -> { dur, vars, gain (playback), prio, send (reverb), peak, gen(k) }
const SFX = {};
function def(name, dur, o, gen) { SFX[name] = { name, dur, vars: o.v ?? 2, gain: o.g ?? .6, prio: o.p ?? 5, send: o.s ?? .15, peak: o.pk ?? .9, duck: o.duck ?? 0, gap: o.gap ?? .03, max: o.max ?? 4, group: o.group || 'x', gen }; }

// ---------- explosions: crack, sub drop, noise body, debris tail. Scaled by tier. ----------
function explosion(k, size) {                 // size 0..1
  const L = .5 + size * 2.3;
  k.crack(0, { g: .75 - size * .1, hp: 2200 - size * 900, d: .04 + size * .04 });
  k.noise(.004, { d: .1 + size * .12, g: .7, bp: 2400 - size * 1200, q: .6, drive: 2.5 });
  k.tone(0, { f: 190 - size * 80, to: 44 - size * 12, sd: .1 + size * .12, d: .22 + size * .5, g: .9, drive: 1.6 });
  if (size > .15) { k.tone(.03, { f: 74 - size * 22, to: 24, d: L * .7, g: .55 + size * .35, a: .012 }); k.tone(.03, { w: 'triangle', f: 110 - size * 40, to: 30, d: L * .45, g: .3, a: .01 }); }
  k.noise(.01, { d: L * .65, a: .012, g: .8, col: 'brown', lp: 3200 - size * 1200, lpTo: 110, drive: 2.2 });
  k.noise(.02, { d: L * .5, g: .3, col: 'pink', lp: 6000 - size * 2500, lpTo: 300, am: k.r(9, 16), amd: .8 });
  k.rocks(.1 + size * .1, Math.round(8 + size * 38), L * .7, .16 + size * .08);
  if (size > .6) { k.thump(.14, { f: 90, to: 32, g: .6, d: .5 }); k.thump(.31 + k.r(0, .08), { f: 70, to: 28, g: .4, d: .6 }); k.noise(.2, { d: L - .3, a: .25, g: .35, col: 'brown', lp: 220, am: 7, amd: .7 }); }
}
def('ex_s', 1.0, { v: 4, g: .5, p: 5, s: .2, group: 'ex' }, k => explosion(k, 0));
def('ex_m', 1.7, { v: 4, g: .72, p: 7, s: .25, duck: .25, group: 'ex' }, k => explosion(k, .33));
def('ex_l', 2.5, { v: 3, g: .9, p: 8, s: .3, duck: .5, group: 'ex' }, k => explosion(k, .66));
def('ex_xl', 3.6, { v: 2, g: 1, p: 9, s: .4, duck: .75, group: 'ex' }, k => explosion(k, 1));

// ---------- world ----------
def('crumble', 1.3, { v: 4, g: .38, p: 3, max: 3 }, k => { k.noise(0, { d: .7, a: .05, g: .3, col: 'brown', lp: 700, am: 17, amd: .8 }); k.rocks(0, 30, 1.0, .3); });
def('collapse', 2.4, { v: 3, g: .65, p: 6, s: .25 }, k => {
  for (let i = 0; i < 5; i++) k.thump(i * .11 + k.r(0, .08), { f: k.r(80, 140), to: 34, g: .55, d: .35 });
  k.noise(0, { d: 1.8, a: .08, h: .4, g: .55, col: 'brown', lp: 900, lpTo: 150, am: 11, amd: .7 }); k.rocks(.05, 55, 1.9, .3); k.noise(.3, { d: 1.5, a: .4, g: .18, col: 'pink', bp: 900, q: .5 });
});
def('rebuild', 5.4, { v: 2, g: .75, p: 9, s: .45, pk: .85 }, k => {
  k.noise(0, { d: 5.0, a: 4.2, g: .5, col: 'pink', bp: 180, bpTo: 2600, q: 1.1, am: 5, amd: .4 });
  k.tone(0, { w: 'sawtooth', f: 36, to: 146, d: 5.0, a: 3.8, g: .28, lp: 200, lpTo: 1500 });
  k.choir(.6, { notes: [146.8, 220, 293.7], d: 4.6, a: 3.0, h: .9, g: .28 });
  k.grains(.2, 34, 4.4, (x, a) => { const f = k.r(380, 900); k.modal(x, { f, ratios: [1, 1.59, 2.4], d: .09, g: .25 }); k.noise(x, { d: .015, g: .22, hp: 1500 }); k.tone(x, { f: 140, to: 70, d: .08, g: .18 }); }, .55);
  k.thump(4.55, { f: 120, to: 30, g: .9, d: .7 }); [293.7, 370, 440, 587.3].forEach((f, i) => k.chime(4.55 + i * .03, { f, d: .8, g: .14 }));
});
def('sunder_warn', 3.2, { v: 1, g: .85, p: 10, s: .35, duck: .6 }, k => {
  for (let i = 0; i < 3; i++) { const t = i * 1.0; for (const det of [-12, 11]) k.tone(t, { w: 'sawtooth', f: 215, to: 430, sd: .6, d: .95, a: .2, h: .45, g: .2, det, lp: 1600 }); k.tone(t, { w: 'square', f: 108, to: 215, sd: .6, d: .95, a: .2, h: .45, g: .1, lp: 700 }); }
  k.noise(0, { d: 3.15, a: 2.6, g: .75, col: 'brown', lp: 130, lpTo: 600, am: 9, amd: .6 }); k.tone(0, { f: 31, to: 48, d: 3.15, a: 2.4, g: .45 }); k.rocks(.5, 26, 2.5, .14);
});
def('sunder_blast', 4.0, { v: 1, g: 1, p: 10, s: .45, duck: .9, pk: .95 }, k => {
  explosion(k, 1);
  k.noise(0, { d: 2.4, a: .9, g: .65, col: 'pink', bp: 200, bpTo: 4200, q: .8 }); k.noise(.9, { d: 2.6, g: .55, col: 'pink', bp: 4200, bpTo: 150, q: .8 });
  k.tone(.02, { f: 60, to: 22, d: 3.6, g: .7, a: .05 }); k.rocks(.6, 60, 3.0, .16);
});
def('tower_fire', .9, { v: 3, g: .5, p: 6, s: .2, max: 3 }, k => { k.tone(0, { w: 'sawtooth', f: 220, to: 1300, d: .12, g: .18, lp: 4000 }); k.zap(.1, { d: .18, g: .35, f: 1800 }); k.tone(.1, { w: 'square', f: 640, to: 110, d: .3, g: .28, lp: 2600 }); k.thump(.1, { f: 150, to: 55, g: .5 }); k.chime(.11, { f: 523, d: .6, g: .12 }); });
def('tower_hit', .6, { v: 3, g: .48, p: 6 }, k => { k.crack(0, { g: .5 }); k.thump(0, { g: .8 }); k.zap(0, { d: .25, g: .25, f: 1200 }); k.tone(.01, { f: 440, to: 90, d: .25, g: .3 }); });
def('structure_down', 4.2, { v: 2, g: .95, p: 10, s: .4, duck: .8 }, k => {
  explosion(k, .9); k.tone(.1, { w: 'sawtooth', f: 180, to: 45, d: 2.2, g: .2, lp: 900, vib: 7, vibd: 60 });
  k.clank(.25, 90, .45, 2.2); k.clank(.9, 67, .35, 2.0);
  for (let i = 0; i < 9; i++) k.thump(.5 + i * .24 + k.r(0, .1), { f: k.r(70, 120), to: 30, g: .5 - i * .035 }); k.rocks(.4, 80, 3.3, .28);
});
def('titan_roar', 3.2, { v: 2, g: .95, p: 10, s: .45, duck: .65 }, k => {
  for (const [f, det] of [[62, -18], [66, 15], [93, 0]]) k.tone(.05, { w: 'sawtooth', f: f * 1.5, to: f * .65, sd: 2.4, d: 2.7, a: .25, h: 1.2, g: .22, det, vib: 19, vibd: 130, drive: 3, bp: 520, bpTo: 260, q: 1 });
  k.choir(.1, { notes: [73, 98], d: 2.6, a: .25, h: 1.3, g: .3, vowel: 'o' }); k.noise(.05, { d: 2.5, a: .3, h: 1, g: .4, col: 'pink', bp: 800, bpTo: 300, q: 1.2, am: 31, amd: .7 }); k.tone(0, { f: 46, to: 30, d: 3, a: .3, g: .5 }); k.thump(2.3, { f: 80, to: 26, g: .7, d: .8 });
});
def('titan_slam', 2.4, { v: 3, g: 1, p: 9, s: .35, duck: .6 }, k => { k.whoosh(0, { d: .2, g: .3, f: 120, to: 700, peak: .9 }); k.thump(.18, { f: 110, to: 24, g: 1, d: .9, drive: 2 }); k.crack(.18, { g: .55, hp: 900, d: .08 }); k.noise(.19, { d: 1.6, g: .7, col: 'brown', lp: 900, lpTo: 70, drive: 2 }); k.rocks(.25, 40, 1.7, .25); k.tone(.18, { f: 42, to: 22, d: 2, g: .6 }); });
def('minion_hit', .22, { v: 5, g: .22, p: 2, gap: .07, max: 3 }, k => { k.noise(0, { d: .04, g: .5, bp: k.r(900, 2200), q: 2 }); k.tone(0, { f: k.r(170, 240), to: 80, d: .09, g: .6 }); k.modal(0, { f: k.r(600, 1100), ratios: [1, 2.4], d: .06, g: .12 }); });
def('minion_shot', .25, { v: 3, g: .18, p: 1, gap: .12, max: 2 }, k => { k.tone(0, { w: 'triangle', f: k.r(700, 900), to: 260, d: .13, g: .5 }); k.noise(0, { d: .08, g: .2, hp: 3000 }); });
def('minion_die', .5, { v: 4, g: .24, p: 2, gap: .09, max: 3 }, k => { k.thump(0, { f: 160, to: 60, g: .5, d: .15 }); k.noise(.02, { d: .35, g: .3, bp: 1600, bpTo: 400, col: 'pink' }); k.rattle(.03, 5, .25, 900, .12); });
def('wave', 1.6, { v: 1, g: .28, p: 4, s: .5 }, k => { for (const [t, f] of [[0, 146.8], [.28, 220]]) for (const det of [-7, 7]) k.tone(t, { w: 'sawtooth', f, d: 1.1, a: .09, h: .35, g: .16, det, lp: 500, lpTo: 1400 }); });

// ---------- movement and player feedback ----------
def('land', .45, { v: 4, g: .35, p: 3, gap: .05 }, k => { k.thump(0, { f: k.r(110, 150), to: 45, g: .75, d: .18 }); k.noise(.005, { d: .16, g: .3, col: 'pink', lp: 1800, lpTo: 400 }); k.rocks(.02, 7, .22, .14); });
def('jump', .3, { v: 3, g: .24, p: 3 }, k => { k.whoosh(0, { d: .2, g: .5, f: 500, to: 1900, peak: .3 }); k.noise(0, { d: .05, g: .35, lp: 900 }); k.tone(0, { f: 150, to: 290, d: .11, g: .2 }); });
def('dash', .45, { v: 4, g: .4, p: 4 }, k => { k.whoosh(0, { d: .34, g: .8, f: k.r(350, 550), to: k.r(2600, 3600), peak: .35, q: 1.1 }); k.whoosh(.02, { d: .3, g: .4, f: 2400, to: 400, peak: .2 }); k.tone(0, { f: 110, to: 60, d: .14, g: .35 }); });
def('pickup', .8, { v: 2, g: .42, p: 6 }, k => { [659, 831, 988, 1319].forEach((f, i) => k.chime(i * .055, { f, d: .5, g: .22 })); k.whoosh(0, { d: .4, g: .15, f: 900, to: 5000 }); });
def('level_up', 1.5, { v: 1, g: .55, p: 8, s: .35 }, k => { [392, 494, 587, 784].forEach((f, i) => { k.tone(i * .09, { w: 'sawtooth', f, d: .45 + i * .15, g: .14, lp: 1200, lpTo: 3500, a: .02 }); k.chime(i * .09, { f: f * 2, d: .5, g: .1 }); }); k.choir(.27, { notes: [392, 587], d: 1.1, a: .1, g: .18 }); k.thump(.27, { g: .35 }); });
def('augment', 1.7, { v: 1, g: .55, p: 8, s: .45 }, k => { [523, 659, 784, 988, 1175].forEach((f, i) => k.chime(i * .06, { f, d: 1, g: .16 })); k.noise(0, { d: .8, a: .5, g: .2, col: 'pink', bp: 700, bpTo: 6000 }); k.choir(.2, { notes: [262, 392, 494], d: 1.3, a: .25, g: .2, vowel: 'o' }); });
def('offer', .9, { v: 1, g: .3, p: 7 }, k => { k.chime(0, { f: 880, d: .5, g: .25 }); k.chime(.13, { f: 1175, d: .7, g: .25 }); });
def('hit', .14, { v: 4, g: .34, p: 8, s: 0, gap: .05, max: 3 }, k => { k.noise(0, { d: .025, g: .55, bp: 3200, q: 1.5 }); k.tone(0, { w: 'triangle', f: k.r(1400, 1550), to: 800, d: .05, g: .4 }); k.tone(0, { f: 220, to: 90, d: .08, g: .35 }); });
def('crit', .5, { v: 3, g: .48, p: 9, s: .08, gap: .06 }, k => { k.crack(0, { g: .55, hp: 3000 }); k.modal(0, { f: 1568, ratios: [1, 1.5, 2.67], d: .35, g: .3 }); k.tone(0, { f: 300, to: 60, d: .18, g: .65, drive: 2 }); });
def('hurt', .4, { v: 4, g: .5, p: 9, s: .05, gap: .12, max: 2 }, k => { k.thump(0, { f: k.r(140, 180), to: 55, g: .85, d: .2, drive: 2 }); k.noise(0, { d: .14, g: .45, bp: 900, bpTo: 300, q: 1 }); k.tone(.01, { w: 'sawtooth', f: k.r(150, 190), to: 90, d: .18, g: .22, lp: 900 }); });
def('stun', .9, { v: 2, g: .4, p: 8 }, k => { k.tone(0, { f: 1250, d: .8, g: .2, vib: 9, vibd: 80 }); k.tone(0, { f: 1262, d: .8, g: .18 }); k.thump(0, { g: .5 }); });
def('heal', 1.0, { v: 3, g: .3, p: 5, s: .35, gap: .35, max: 2 }, k => { const r = k.pick([523, 587, 659]); [1, 1.25, 1.5, 2].forEach((m, i) => k.tone(i * .07, { f: r * m, d: .5, a: .05, g: .2 })); k.noise(0, { d: .7, a: .3, g: .1, hp: 5000, am: 14, amd: .8 }); });
def('death', 2.4, { v: 1, g: .7, p: 10, s: .5, duck: .5 }, k => { k.thump(0, { f: 120, to: 34, g: .9, d: .6, drive: 2 }); for (const [f, det] of [[220, -8], [262, 0], [311, 8]]) k.tone(.02, { w: 'sawtooth', f, to: f * .5, d: 1.9, a: .03, g: .14, det, lp: 1800, lpTo: 200 }); k.noise(.05, { d: 1.6, g: .2, col: 'pink', bp: 2000, bpTo: 180 }); });
def('respawn', 1.8, { v: 1, g: .55, p: 9, s: .45 }, k => { k.noise(0, { d: .8, a: .7, g: .35, col: 'pink', bp: 300, bpTo: 4000 }); [294, 440, 587, 880].forEach((f, i) => k.chime(.55 + i * .06, { f, d: 1, g: .15 })); k.thump(.6, { g: .45 }); k.choir(.5, { notes: [294, 440], d: 1.2, a: .15, g: .2 }); });
def('ringout', 2.4, { v: 2, g: .65, p: 8, s: .55 }, k => { k.tone(0, { w: 'triangle', f: 1250, to: 160, sd: 1.5, d: 1.6, h: .7, g: .25, vib: 8, vibd: 45 }); k.whoosh(0, { d: 1.6, g: .35, f: 2500, to: 200, peak: .3 }); k.thump(1.55, { f: 85, to: 27, g: .7, d: .8 }); k.noise(1.55, { d: .8, g: .3, col: 'brown', lp: 400 }); });
def('kill', .9, { v: 2, g: .48, p: 9, s: .25 }, k => { k.thump(0, { g: .6 }); k.clank(0, 392, .2, .45); k.chime(.08, { f: 784, d: .6, g: .2 }); k.chime(.16, { f: 1175, d: .7, g: .18 }); });
[[[392, 523], 2], [[440, 554, 659], 3], [[494, 622, 740, 988], 4], [[523, 659, 784, 1047, 1319], 5]].forEach(([notes, n]) => {
  def('streak' + n, 2.0, { v: 1, g: .55, p: 9, s: .35, duck: .3 }, k => {
    notes.forEach((f, i) => { const t = i * .1, last = i === notes.length - 1; for (const det of [-6, 6]) k.tone(t, { w: 'sawtooth', f, d: last ? 1.1 : .2, h: last ? .35 : .08, a: .015, g: .12, det, lp: 3200 }); k.thump(t, { g: .3 + n * .05 }); });
    if (n >= 4) k.choir(.3, { notes: [262, 392, 523], d: 1.5, a: .12, g: .22 });
    if (n >= 5) k.crack(notes.length * .1, { g: .4 });
  });
});
def('victory', 4.6, { v: 1, g: .75, p: 10, s: .45, pk: .85 }, k => {
  const br = (t, f, d) => { for (const det of [-9, 9]) k.tone(t, { w: 'sawtooth', f, d, a: .03, h: d * .55, g: .09, det, lp: 700, lpTo: 2800, vib: 5, vibd: 9 }); };
  [[0, 294], [.22, 370], [.44, 440]].forEach(([t, f]) => { br(t, f, .28); k.thump(t, { g: .45 }); });
  [294, 440, 587, 740].forEach(f => br(.72, f, 1.1)); k.thump(.72, { g: .7 });
  [392, 494, 587, 784].forEach(f => br(1.7, f, .8)); k.thump(1.7, { g: .6 });
  [294, 440, 587, 740, 880].forEach(f => br(2.4, f, 2.1)); k.thump(2.4, { g: .9, d: .7 }); k.noise(2.4, { d: 2, g: .22, hp: 3500 }); k.choir(2.4, { notes: [294, 440, 587], d: 2.1, a: .1, g: .25 });
});
def('defeat', 4.8, { v: 1, g: .7, p: 10, s: .55, pk: .85 }, k => {
  const st = (t, f, d) => { for (const det of [-10, 10]) k.tone(t, { w: 'sawtooth', f, d, a: .18, h: d * .45, g: .1, det, lp: 900, lpTo: 350 }); };
  [[0, [147, 175, 220]], [1.1, [139, 165, 208]], [2.2, [110, 131, 165, 73]]].forEach(([t, ch], i) => { ch.forEach(f => st(t, f, i === 2 ? 2.5 : 1.2)); k.thump(t, { f: 90, to: 35, g: .6, d: .7 }); });
  k.choir(2.2, { notes: [147, 175], d: 2.5, a: .4, g: .25, vowel: 'u' });
});
def('sudden_death', 2.8, { v: 1, g: .8, p: 10, s: .45, duck: .6 }, k => { for (let i = 0; i < 3; i++) { k.modal(i * .55, { f: 196, ratios: [.5, 1, 1.19, 1.5, 2, 2.74], d: 1.8, g: .28, damp: .25, tilt: .3 }); k.thump(i * .55, { g: .5 }); } k.noise(0, { d: 2.5, a: 2, g: .25, col: 'brown', lp: 500 }); });
def('match_start', 2.6, { v: 1, g: .7, p: 10, s: .45 }, k => { for (const [t, f, d] of [[0, 196, .35], [.38, 294, 1.8]]) { for (const det of [-9, 9]) k.tone(t, { w: 'sawtooth', f, d, a: .06, h: d * .5, g: .14, det, lp: 600, lpTo: 2200 }); k.thump(t, { f: 100, to: 36, g: .9, d: .6 }); } k.noise(.38, { d: 1.6, g: .18, hp: 4000 }); });
def('ping', .7, { v: 1, g: .4, p: 8, s: .3 }, k => { k.chime(0, { f: 1319, d: .4, g: .3 }); k.chime(.12, { f: 1760, d: .55, g: .25 }); });
def('countdown', .25, { v: 1, g: .35, p: 8, s: .1 }, k => { k.beep(0, 880, .1, .3, 'triangle'); });
// ---------- menu UI ----------
def('ui_hover', .08, { v: 2, g: .12, p: 6, s: 0 }, k => k.tone(0, { w: 'triangle', f: k.r(1500, 1650), d: .04, g: .5 }));
def('ui_click', .14, { v: 3, g: .26, p: 7, s: .05 }, k => { k.noise(0, { d: .015, g: .5, bp: 2500, q: 2 }); k.modal(0, { f: k.r(640, 700), ratios: [1, 2.3], d: .08, g: .4 }); });
def('ui_confirm', .7, { v: 1, g: .38, p: 8, s: .25 }, k => { k.thump(0, { g: .4 }); k.chime(0, { f: 587, d: .4, g: .3 }); k.chime(.08, { f: 880, d: .6, g: .3 }); });
def('ui_back', .3, { v: 1, g: .24, p: 7, s: .05 }, k => { k.tone(0, { w: 'triangle', f: 620, to: 310, d: .14, g: .5 }); k.noise(0, { d: .02, g: .3, lp: 2000 }); });
def('ui_error', .35, { v: 1, g: .3, p: 8, s: 0 }, k => { for (const t of [0, .12]) k.tone(t, { w: 'square', f: 155, d: .09, h: .06, g: .35, lp: 900 }); });
def('ui_open', .4, { v: 1, g: .25, p: 6, s: .2 }, k => { k.whoosh(0, { d: .25, g: .5, f: 500, to: 3000 }); k.chime(.1, { f: 988, d: .25, g: .15 }); });
def('ui_close', .4, { v: 1, g: .22, p: 6, s: .2 }, k => { k.whoosh(0, { d: .22, g: .5, f: 2600, to: 400 }); });

// ---------- ten heroes, five slots each: cast (c) and impact (h) ----------
export const HERO_NAMES = ['brakka', 'nyx', 'cinder9', 'odessa', 'thorne', 'volta', 'grimshaw', 'kitsura', 'pip', 'seraph'];
const HERO = [];
function hero(id, slots) { HERO[id] = slots; }
const bubbles = (k, t, n, span, g = .18) => k.grains(t, n, span, (x, a) => k.tone(x, { f: k.r(70, 190), to: k.r(220, 480), d: k.r(.03, .09), g: g * a }), 1);
const lava = (k, t, d, g = .3) => { k.noise(t, { d, a: .03, g, col: 'brown', lp: 900, lpTo: 250, am: 14, amd: .7 }); k.noise(t, { d: d * .8, g: g * .35, hp: 4200, am: 27, amd: .8 }); bubbles(k, t, 6, d * .7, g * .5); };
const whisper = (k, t, d, g = .4, f = 1400) => { k.noise(t, { d, a: d * .55, g, bp: f, bpTo: f * 2.3, q: 9, am: 11, amd: .9 }); k.noise(t + .02, { d, a: d * .4, g: g * .7, bp: f * 2.6, bpTo: f * .9, q: 12, am: 7, amd: .9 }); };
const voidTone = (k, t, f, d, g = .3) => { k.tone(t, { f, to: f * .5, d, g, fm: 2.4, fmr: .503 }); k.tone(t, { f: f * 1.015, to: f * .5, d, g: g * .7 }); };
const shing = (k, t, g = .25, f = 2900) => { k.noise(t, { d: .12, g: g * .9, bp: f * 1.4, bpTo: f, q: 5 }); k.modal(t, { f, ratios: [1, 1.34, 1.93], d: .28, g, damp: .2 }); };
const swish = (k, t, g = .55, f = 600, to = 3200, d = .2) => k.whoosh(t, { d, g, f, to, peak: .65, q: 1.8 });
const steam = (k, t, d, g = .3) => k.noise(t, { d, a: .01, h: d * .3, g, hp: 2500, hpTo: 5500 });
const cannon = (k, t, g = .9) => { k.crack(t, { g: g * .5, hp: 1200 }); k.thump(t, { f: 115, to: 32, g, d: .45, drive: 2 }); k.noise(t, { d: .5, g: g * .6, col: 'brown', lp: 1400, lpTo: 150, drive: 2 }); };
const moan = (k, t, f, d, g = .2) => k.choir(t, { notes: [f, f * 1.19], d, a: d * .35, g, vowel: 'u' });
const spirit = (k, t, notes, gap = .05, g = .16, d = .6) => notes.forEach((f, i) => k.chime(t + i * gap, { f, d, g }));
const glass = (k, t, f, g = .3, d = .5) => k.modal(t, { f, ratios: [1, 1.506, 2.31, 3.17, 4.29], d, g, damp: .45, tilt: .3 });
const drone = (k, t, f, d, g = .3) => { k.tone(t, { w: 'sawtooth', f, d, a: d * .3, h: d * .3, g: g * .5, lp: f * 5, vib: 3, vibd: 25 }); k.tone(t, { f: f * 1.02, d, a: d * .3, h: d * .3, g }); k.tone(t, { f: f * 1.5, d, a: d * .4, g: g * .4, vib: 6, vibd: 40 }); };
const zing = (k, t, g = .3) => { k.tone(t, { w: 'sawtooth', f: 3400, to: 500, d: .22, g, lp: 6000 }); k.tone(t, { f: 2350, to: 340, d: .3, g: g * .8 }); };
const fizz = (k, t, d, g = .25) => k.grains(t, Math.round(d * 60), d, (x, a) => k.noise(x, { d: .012, g: g * a, hp: k.r(2500, 7000) }), 1);
const spring = (k, t, g = .25) => k.tone(t, { w: 'triangle', f: 180, to: 760, d: .3, g, vib: 22, vibd: 300 });
const leaves = (k, t, n, span, g = .2) => k.grains(t, n, span, (x, a) => k.noise(x, { d: k.r(.02, .06), g: g * a, bp: k.r(3000, 7500), q: 1.5 }), 1);
const wood = (k, t, f, g = .4) => { k.modal(t, { f, ratios: [1, 2.57, 4.2, 6.8], d: .18, g, damp: .8 }); k.noise(t, { d: .012, g: g * .7, bp: f * 6, q: 1 }); };
const creak = (k, t, d, g = .2) => k.tone(t, { w: 'sawtooth', f: 90, to: 160, d, a: d * .3, g, bp: 700, bpTo: 1500, q: 6, vib: 27, vibd: 220 });
const c = (dur, gen, o) => ({ dur, gen, o }); // one recipe

hero(0, [ // BRAKKA: molten rock and iron
  [c(.45, k => { swish(k, 0, .45, 180, 900, .16); k.clank(.07, k.r(150, 175), .14, .2); }), c(.6, k => { k.thump(0, { g: .95, d: .3, drive: 2 }); k.clank(0, k.r(175, 205), .3, .4); k.rocks(.02, 7, .2, .25); })],
  [c(1.2, k => { k.clank(0, 130, .25, .4); k.thump(.08, { f: 100, to: 35, g: 1, d: .5, drive: 2 }); k.noise(.08, { d: .9, g: .6, col: 'brown', lp: 1100, lpTo: 180, am: 19, amd: .8 }); k.rocks(.1, 26, .8, .28); lava(k, .15, .8, .3); }), c(.8, k => { k.thump(0, { g: .8, drive: 2 }); k.rocks(0, 14, .5, .35); lava(k, 0, .6, .35); })],
  [c(1.3, k => { for (let i = 0; i < 6; i++) { k.thump(i * .075, { f: 90 + i * 9, to: 45, g: .55, d: .2 }); k.rocks(i * .075, 4, .1, .3); } k.noise(0, { d: .7, a: .3, g: .45, col: 'brown', lp: 500, lpTo: 1600 }); k.clank(.47, 110, .28, .7); }), c(.5, k => { k.thump(0, { f: 110, to: 50, g: .6 }); k.rocks(0, 8, .25, .3); k.clank(0, 260, .12, .15); })],
  [c(1.3, k => { for (let i = 0; i < 4; i++) { k.thump(i * .17, { f: 95, to: 38, g: .85, d: .22 }); k.clank(i * .17 + .02, k.r(190, 240), .12, .18); } k.rattle(0, 22, 1.0, 420, .2); creak(k, 0, 1.0, .12); }), c(.9, k => { cannon(k, 0, .8); k.clank(0, 98, .35, .8); k.rocks(.04, 18, .6, .3); })],
  [c(1.6, k => { k.choir(0, { notes: [73, 110], d: .9, a: .25, g: .3, vowel: 'o' }); k.tone(0, { w: 'sawtooth', f: 55, to: 220, d: 1.0, a: .7, g: .2, lp: 900 }); lava(k, .1, 1.2, .5); k.clank(0, 82, .3, 1.1); swish(k, .35, .5, 200, 2400, .7); }), c(2.2, k => { cannon(k, 0, 1); lava(k, .05, 1.8, .55); k.clank(0, 62, .4, 1.6); k.rocks(.1, 30, 1.4, .25); })],
]);
hero(1, [ // NYX: void whispers and glaives
  [c(.4, k => { swish(k, 0, .3, 900, 4200, .15); shing(k, .05, .07, k.r(3300, 3800)); whisper(k, 0, .34, .4, 1500); voidTone(k, 0, 170, .26, .28); }), c(.4, k => { k.noise(0, { d: .06, g: .5, bp: 2800, q: 1 }); shing(k, 0, .18, k.r(2500, 2900)); k.tone(0, { f: 190, to: 60, d: .14, g: .55 }); })],
  [c(.7, k => { whisper(k, 0, .4, .5, 900); swish(k, .1, .6, 300, 3600, .26); voidTone(k, .05, 220, .45, .25); }), c(.6, k => { shing(k, 0, .25, 2200); voidTone(k, 0, 180, .4, .4); k.thump(0, { g: .6 }); })],
  [c(.9, k => { for (let i = 0; i < 5; i++) { swish(k, i * .04, .28, 700 + i * 150, 4200, .14); shing(k, i * .04 + .03, .07, 2400 + i * 260); } k.tone(.05, { w: 'triangle', f: 310, d: .7, a: .2, g: .15, vib: 17, vibd: 190 }); whisper(k, .2, .6, .2, 1300); }), c(.4, k => { shing(k, 0, .2, k.r(3000, 3600)); k.noise(0, { d: .05, g: .4, hp: 2000 }); voidTone(k, 0, 300, .2, .25); })],
  [c(1.5, k => { whisper(k, 0, 1.2, .55, 700); k.noise(0, { d: 1.1, a: .15, g: .4, col: 'brown', lp: 1400, lpTo: 200 }); voidTone(k, 0, 120, 1.2, .25); k.choir(.1, { notes: [208, 220], d: 1.2, a: .5, g: .14, vowel: 'u' }); }), c(.6, k => { whisper(k, 0, .45, .4, 1100); voidTone(k, 0, 150, .35, .3); })],
  [c(2.0, k => { k.noise(0, { d: .55, a: .53, g: .5, bp: 300, bpTo: 3500, q: 2 }); k.thump(.55, { f: 90, to: 28, g: .9, d: .9 }); voidTone(k, .55, 110, 1.3, .4); whisper(k, .2, 1.6, .45, 600); k.choir(.55, { notes: [104, 147, 156], d: 1.4, a: .1, g: .22, vowel: 'o' }); }), c(.55, k => { shing(k, 0, .28, k.r(2000, 3200)); swish(k, 0, .4, 3000, 600, .15); k.tone(0, { f: 240, to: 55, d: .18, g: .6, drive: 2 }); voidTone(k, .02, 260, .3, .2); })],
]);
hero(2, [ // CINDER-9: boiler and flame
  [c(.6, k => { k.flame(0, .5, .5, k.r(650, 850)); k.tone(0, { f: 70, d: .4, a: .05, g: .2 }); }), c(.3, k => { k.flame(0, .24, .4, 1500); fizz(k, 0, .2, .25); })],
  [c(.9, k => { k.tone(0, { f: 190, to: 52, d: .25, g: .9 }); k.noise(0, { d: .12, g: .5, lp: 1100 }); k.clank(0, 240, .2, .3); steam(k, .06, .5, .25); k.tone(.1, { f: 700, to: 1100, d: .5, a: .2, g: .1 }); }), c(1.4, k => { k.thump(0, { g: .8, drive: 2 }); k.flame(0, 1.2, .55, 500); bubbles(k, .1, 14, 1, .2); fizz(k, .05, .9, .18); })],
  [c(1.2, k => { k.clank(0, 180, .2, .25); steam(k, .02, .7, .5); k.flame(.06, .8, .55, 900); k.thump(.06, { g: .6 }); k.tone(0, { w: 'square', f: 940, to: 620, d: .5, g: .07, vib: 30, vibd: 60 }); }), c(.6, k => { k.flame(0, .5, .45, 1100); steam(k, 0, .35, .25); k.thump(0, { g: .4 }); })],
  [c(1.3, k => { steam(k, 0, .3, .4); k.thump(0, { g: .7 }); k.flame(0, 1.0, .65, 600); k.noise(0, { d: 1.0, a: .25, g: .4, col: 'pink', bp: 400, bpTo: 2800 }); k.clank(0, 140, .2, .3); }), c(.8, k => { k.thump(0, { g: .9 }); k.flame(0, .6, .45, 700); k.clank(0, 110, .25, .45); k.rocks(.03, 8, .3, .2); })],
  [c(3.2, k => { k.tone(0, { w: 'square', f: 420, to: 1500, d: .55, h: .35, g: .1, lp: 3500 }); k.clank(0, 90, .3, .8); k.flame(.45, 2.7, .7, 800); k.tone(.45, { w: 'sawtooth', f: 58, d: 2.6, a: .1, h: 1.9, g: .25, lp: 700, vib: 13, vibd: 40 }); k.tone(.45, { w: 'sawtooth', f: 880, to: 700, d: 2.6, a: .1, h: 1.8, g: .08, vib: 41, vibd: 50 }); steam(k, .45, 2.4, .18); }), c(.7, k => { k.flame(0, .55, .5, 1200); fizz(k, 0, .5, .25); bubbles(k, 0, 6, .4, .2); k.thump(0, { g: .5 }); })],
]);
hero(3, [ // ODESSA: brass rail crack
  [c(.9, k => { k.crack(0, { g: .8, hp: 2600 }); zing(k, 0, .22); k.modal(.005, { f: 420, ratios: [1, 2.02, 3.01, 4.95], d: .5, g: .2, damp: .3 }); k.thump(0, { f: 160, to: 50, g: .55 }); k.noise(.03, { d: .6, g: .12, col: 'pink', bp: 1800, bpTo: 500 }); }), c(.45, k => { k.crack(0, { g: .5 }); k.tone(0, { w: 'sawtooth', f: k.r(2600, 3000), to: 300, d: .16, g: .3, lp: 6000 }); k.zap(0, { d: .12, g: .16, f: 5000 }); k.beep(.09, 2637, .05, .08, 'triangle'); k.thump(0, { g: .4 }); })],
  [c(1.6, k => { k.tone(0, { f: 300, to: 2400, d: .16, g: .2 }); k.crack(.15, { g: 1, hp: 1500, d: .08 }); zing(k, .15, .35); k.thump(.15, { f: 130, to: 34, g: .9, d: .5, drive: 2 }); k.modal(.16, { f: 262, ratios: [1, 2.02, 3.01, 4.95, 6.1], d: 1.3, g: .22, damp: .2, tilt: .3 }); k.noise(.18, { d: 1.2, g: .2, col: 'pink', bp: 3000, bpTo: 300 }); }), c(.7, k => { k.crack(0, { g: .7 }); zing(k, 0, .15); k.rocks(0, 10, .4, .25); k.thump(0, { g: .5 }); })],
  [c(.8, k => { k.clank(0, 620, .15, .15); swish(k, .04, .45, 500, 1700, .28); k.beep(.34, 1480, .05, .12, 'triangle'); k.beep(.44, 1976, .07, .14, 'triangle'); }), c(1.2, k => { k.clank(0, 330, .3, .45); k.tone(.02, { w: 'sawtooth', f: 900, to: 90, d: .8, g: .18, lp: 2400, vib: 14, vibd: 80 }); k.tone(.02, { f: 66, d: .9, a: .15, g: .4 }); k.rattle(.05, 8, .4, 1400, .12); })],
  [c(1.0, k => { k.crack(0, { g: .7, hp: 1000 }); cannon(k, 0, .6); swish(k, .05, .6, 2600, 300, .5); k.modal(.01, { f: 350, ratios: [1, 2.02, 3.01], d: .5, g: .14 }); }), c(.6, k => { k.thump(0, { g: .8 }); k.rocks(0, 12, .4, .3); zing(k, 0, .1); })],
  [c(1.6, k => { k.tone(0, { w: 'sawtooth', f: 110, to: 1760, d: 1.2, a: 1.0, h: .1, g: .16, lp: 800, lpTo: 6000 }); k.tone(0, { f: 220, to: 3520, d: 1.2, a: 1.0, g: .12 }); for (let i = 0; i < 6; i++) k.beep(.2 + i * (.19 - i * .018), 1320 + i * 90, .05, .09, 'triangle'); k.modal(0, { f: 196, ratios: [1, 2.02, 3.01, 4.95], d: 1.4, g: .18, damp: .2 }); }), c(2.6, k => { k.crack(0, { g: 1, hp: 800, d: .12 }); cannon(k, 0, 1); zing(k, 0, .3); k.modal(0, { f: 131, ratios: [1, 2.02, 3.01, 4.95, 6.1, 8.2], d: 2.3, g: .25, damp: .18, tilt: .25 }); k.tone(0, { w: 'sawtooth', f: 1760, to: 110, d: 1.6, g: .14, lp: 3000 }); k.rocks(.1, 25, 1.4, .2); })],
]);
hero(4, [ // THORNE: living wood and choir
  [c(.6, k => { wood(k, 0, k.r(230, 270), .35); leaves(k, 0, 9, .2, .16); k.tone(.01, { f: 520, to: 940, d: .28, a: .03, g: .18 }); k.chime(.04, { f: k.pick([880, 988, 1175]), d: .4, g: .09 }); }), c(.55, k => { wood(k, 0, k.r(300, 360), .45); leaves(k, 0, 7, .18, .2); k.chime(.02, { f: k.pick([1319, 1568]), d: .3, g: .1 }); k.thump(0, { g: .35 }); })],
  [c(1.2, k => { for (let i = 0; i < 8; i++) wood(k, i * .055, 130 + i * 24 + k.r(-10, 10), .28); creak(k, 0, .8, .25); leaves(k, 0, 30, .7, .17); k.thump(0, { g: .5 }); k.choir(.1, { notes: [147, 220], d: .9, a: .15, g: .15, vowel: 'o' }); }), c(1.0, k => { creak(k, 0, .7, .35); wood(k, 0, 180, .5); wood(k, .09, 240, .3); leaves(k, 0, 14, .4, .2); k.thump(0, { g: .5 }); })],
  [c(1.8, k => { k.choir(0, { notes: [294, 370, 440], d: 1.6, a: .3, g: .35 }); spirit(k, .1, [587, 740, 880, 1175], .13, .09, .8); leaves(k, 0, 24, 1.1, .1); wood(k, 0, 200, .2); }), c(.8, k => { k.choir(0, { notes: [587, 880], d: .7, a: .08, g: .24 }); spirit(k, 0, [1175, 1480], .06, .1, .4); leaves(k, 0, 8, .3, .1); })],
  [c(1.6, k => { k.noise(0, { d: 1.1, a: .15, h: .3, g: .5, col: 'brown', lp: 400, lpTo: 1400, am: 21, amd: .7 }); for (let i = 0; i < 9; i++) wood(k, .1 + i * .08, k.r(110, 320), .3); creak(k, .05, 1.0, .2); k.rocks(.05, 14, .8, .22); k.choir(.5, { notes: [196, 294], d: 1.0, a: .25, g: .18, vowel: 'o' }); }), c(.8, k => { wood(k, 0, 150, .5); k.rocks(0, 12, .4, .25); leaves(k, 0, 12, .35, .18); k.thump(0, { g: .6 }); })],
  [c(3.0, k => { k.choir(0, { notes: [147, 220, 294, 370], d: 2.8, a: .5, h: 1.4, g: .4 }); k.choir(.5, { notes: [587, 740], d: 2.2, a: .6, g: .18, vowel: 'o' }); k.thump(.05, { f: 90, to: 30, g: .8, d: .9 }); for (let i = 0; i < 14; i++) wood(k, i * .07, k.r(140, 420), .22); leaves(k, 0, 60, 2.2, .14); spirit(k, .6, [587, 740, 880, 1175, 1480], .16, .09, 1.2); }), c(1.0, k => { creak(k, 0, .8, .3); wood(k, 0, 170, .45); leaves(k, 0, 18, .5, .2); k.choir(0, { notes: [392, 587], d: .9, a: .06, g: .2 }); })],
]);
hero(5, [ // VOLTA: electric arcs
  [c(.4, k => { k.zap(0, { d: .2, g: .6, f: k.r(2600, 3400), hi: 1400 }); k.tone(0, { w: 'sawtooth', f: k.r(1600, 1900), to: 220, d: .13, g: .2 }); k.noise(0, { d: .02, g: .6, hp: 4000 }); }), c(.35, k => { k.zap(0, { d: .22, g: .55, f: 4200, hi: 2200 }); k.crack(0, { g: .35, hp: 3500 }); k.tone(0, { f: 260, to: 70, d: .1, g: .35 }); })],
  [c(1.3, k => { k.tone(0, { w: 'sawtooth', f: 90, to: 150, d: 1.1, a: .15, h: .4, g: .25, lp: 600, lpTo: 1800, vib: 31, vibd: 90 }); k.zap(.02, { d: 1.1, g: .3, f: 1600, hi: 500 }); k.tone(0, { f: 420, to: 700, d: .3, g: .2 }); }), c(.5, k => { k.zap(0, { d: .35, g: .6, f: 2000 }); k.tone(0, { w: 'square', f: 130, to: 60, d: .25, g: .25, lp: 900 }); })],
  [c(.9, k => { k.tone(0, { f: 200, to: 2600, d: .14, g: .25 }); k.crack(.12, { g: .8, hp: 2000 }); k.zap(.12, { d: .45, g: .55, f: 2200 }); k.thump(.12, { g: .7 }); k.noise(.14, { d: .6, g: .25, col: 'brown', lp: 700 }); }), c(.7, k => { k.crack(0, { g: .7 }); k.zap(0, { d: .4, g: .5, f: 3000 }); k.thump(0, { g: .65 }); })],
  [c(1.2, k => { [294, 440, 587, 880].forEach((f, i) => k.tone(i * .07, { w: 'square', f, d: .2, g: .14, lp: 3000 })); k.tone(0, { w: 'sawtooth', f: 180, to: 540, d: .9, a: .4, g: .15, lp: 2200, vib: 24, vibd: 70 }); k.zap(.25, { d: .7, g: .22, f: 3600 }); }), c(.6, k => { k.zap(0, { d: .4, g: .4, f: 3800 }); k.chime(0, { f: 1175, d: .4, g: .14 }); })],
  [c(2.6, k => { k.choir(0, { notes: [110, 165], d: 2.3, a: .4, g: .15, vowel: 'e' }); for (let i = 0; i < 7; i++) k.zap(i * .28 + k.r(0, .1), { d: .3, g: .38, f: k.r(1400, 4200) }); k.tone(0, { w: 'sawtooth', f: 55, d: 2.4, a: .2, h: 1.6, g: .25, lp: 500, vib: 9, vibd: 60 }); k.crack(.0, { g: .7 }); k.thump(0, { g: .9, d: .7 }); }), c(1.2, k => { k.crack(0, { g: 1, hp: 1200, d: .09 }); k.zap(0, { d: .4, g: .6, f: 2600, hi: 2000 }); k.thump(0, { f: 110, to: 30, g: .9, d: .5, drive: 2 }); k.noise(.06, { d: 1.0, g: .35, col: 'brown', lp: 600, lpTo: 100 }); })],
]);
hero(6, [ // GRIMSHAW: ghost cannons and chain
  [c(.7, k => { swish(k, 0, .4, 130, 800, .3); k.rattle(0, 18, .42, 650, .26); moan(k, 0, 98, .55, .24); k.clank(.22, 140, .14, .3); }), c(.6, k => { k.thump(0, { g: .9, d: .3 }); k.clank(0, k.r(115, 135), .35, .45); k.rattle(.02, 8, .25, 900, .12); })],
  [c(1.1, k => { swish(k, 0, .4, 250, 1500, .35); k.rattle(0, 34, .75, 1100, .15); k.clank(0, 180, .15, .25); moan(k, .1, 147, .8, .09); }), c(.9, k => { k.clank(0, 150, .4, .5); k.thump(0, { g: .7 }); k.rattle(.08, 18, .55, 950, .16); moan(k, .05, 165, .6, .1); })],
  [c(1.8, k => { for (let i = 0; i < 5; i++) cannon(k, i * .085 + k.r(0, .02), .65); moan(k, 0, 220, 1.4, .18); k.noise(.2, { d: 1.3, g: .15, col: 'pink', bp: 1200, bpTo: 300, q: 3 }); }), c(.9, k => { cannon(k, 0, .7); k.rocks(.03, 12, .5, .25); moan(k, 0, 330, .6, .1); })],
  [c(1.4, k => { for (let i = 0; i < 4; i++) k.tone(.05 + i * .16, { f: 190 + i * 25, to: 340 + i * 40, d: .12, g: .35 }); k.modal(0, { f: 1100, ratios: [1, 1.52, 2.6], d: .35, g: .18 }); moan(k, .5, 131, .85, .3); k.rattle(.7, 6, .3, 700, .08); }), c(.6, k => { moan(k, 0, 196, .5, .25); k.tone(0, { f: 250, to: 420, d: .2, g: .25 }); })],
  [c(3.4, k => { k.modal(0, { f: 262, ratios: [.5, 1, 1.19, 1.5, 2, 2.74], d: 2.2, g: .25, damp: .25 }); k.choir(.1, { notes: [73, 110, 131], d: 3.1, a: .7, h: 1.4, g: .35, vowel: 'o' }); creak(k, .3, 2.0, .25); k.rattle(.4, 28, 2.0, 600, .1); k.noise(.3, { d: 2.9, a: 1.8, g: .5, col: 'pink', bp: 200, bpTo: 1300, q: .8, am: 3, amd: .5 }); cannon(k, .0, .5); }), c(1.8, k => { cannon(k, 0, 1); creak(k, .05, 1.0, .3); k.noise(0, { d: 1.4, g: .45, col: 'brown', lp: 1000, lpTo: 150, am: 15, amd: .7 }); k.rocks(.05, 28, 1.2, .28); })],
]);
hero(7, [ // KITSURA: steel and spirit chimes
  [c(.5, k => { swish(k, 0, .55, 800, k.r(3600, 4600), .17); shing(k, .09, .09, k.r(2700, 3100)); }), c(.6, k => { shing(k, 0, .24, k.r(2100, 2500)); k.noise(0, { d: .05, g: .5, hp: 3000 }); k.thump(0, { g: .45 }); k.chime(.02, { f: k.pick([1760, 1976, 2349]), d: .35, g: .07 }); })],
  [c(.8, k => { swish(k, 0, .65, 500, 4500, .18); swish(k, .14, .6, 4200, 900, .18); shing(k, .07, .14, 3100); shing(k, .21, .16, 2600); spirit(k, .05, [1319, 1760], .14, .07, .4); }), c(.6, k => { shing(k, 0, .22, 2350); shing(k, .08, .2, 2950); k.thump(0, { g: .5 }); k.thump(.08, { g: .4 }); })],
  [c(1.3, k => { k.modal(0, { f: 740, ratios: [1, 1.5, 2.41, 3.63], d: 1.1, g: .3, damp: .25 }); k.noise(0, { d: .03, g: .6, hp: 3500 }); spirit(k, .03, [1480, 2217], .08, .1, .9); k.choir(.02, { notes: [440, 660], d: .9, a: .05, g: .12, vowel: 'e' }); }), c(1.0, k => { k.crack(0, { g: .6, hp: 2500 }); k.modal(0, { f: 988, ratios: [1, 1.41, 2.2, 3.1], d: .8, g: .35 }); k.thump(0, { g: .7 }); })],
  [c(1.1, k => { for (let i = 0; i < 3; i++) { swish(k, i * .09, .35, 350, 1900, .3); k.tone(i * .09, { f: 500 + i * 140, to: 900 + i * 180, d: .35, a: .08, g: .14, vib: 12, vibd: 60 }); k.chime(i * .09, { f: [1175, 1397, 1760][i], d: .6, g: .1 }); } k.flame(.05, .7, .2, 2200); }), c(.6, k => { k.flame(0, .35, .35, 1900); spirit(k, 0, [1568, 2093], .03, .13, .4); k.tone(0, { f: 420, to: 140, d: .2, g: .3 }); })],
  [c(2.4, k => { k.chime(0, { f: 440, d: 1.6, g: .25 }); k.tone(0, { w: 'sawtooth', f: 110, to: 440, d: .5, a: .45, g: .14, lp: 2000 }); for (let i = 0; i < 9; i++) { swish(k, .45 + i * .09, .34, 700 + i * 120, 4800, .1); shing(k, .5 + i * .09, .1, 2200 + (i % 3) * 420 + i * 60); } spirit(k, 1.35, [880, 1319, 1760, 2637], .04, .12, 1); k.thump(1.34, { g: .8, d: .6 }); }), c(.5, k => { shing(k, 0, .26, k.r(2000, 3400)); k.noise(0, { d: .04, g: .55, hp: 2500 }); k.thump(0, { g: .5, d: .15 }); })],
]);
hero(8, [ // PIP: rockets and gadgets
  [c(.7, k => { k.tone(0, { f: 260, to: 90, d: .12, g: .8 }); k.noise(0, { d: .09, g: .4, lp: 1800 }); fizz(k, .03, .4, .2); k.tone(.05, { w: 'triangle', f: k.r(900, 1100), to: 1800, d: .45, a: .05, g: .1 }); k.beep(0, 1600, .03, .1); }), c(.8, k => { k.crack(0, { g: .55 }); k.thump(0, { g: .9, drive: 2 }); k.noise(0, { d: .45, g: .45, col: 'brown', lp: 2000, lpTo: 200 }); k.beep(.02, 420, .05, .09); k.rocks(.03, 9, .35, .2); })],
  [c(.7, k => { spring(k, 0, .2); k.tone(.02, { f: 200, to: 120, d: .15, g: .5 }); for (let i = 0; i < 4; i++) k.beep(.25 + i * .09, 1100 + i * 220, .04, .11); }), c(1.1, k => { for (let i = 0; i < 5; i++) { const t = i * .09 + k.r(0, .04); k.crack(t, { g: .4 }); k.thump(t, { f: k.r(130, 220), to: 50, g: .55, d: .2 }); k.beep(t, k.r(500, 900), .02, .08); } k.rocks(.1, 16, .7, .2); })],
  [c(1.2, k => { spring(k, 0, .25); k.thump(0, { g: .9, drive: 2 }); k.noise(.02, { d: .9, g: .45, col: 'pink', bp: 500, bpTo: 3500, am: 34, amd: .6 }); fizz(k, .02, .8, .2); k.tone(.02, { w: 'sawtooth', f: 180, to: 700, d: .8, g: .1, lp: 2500 }); }), c(.8, k => { k.thump(0, { g: .8 }); k.noise(0, { d: .5, g: .4, col: 'brown', lp: 1400 }); spring(k, .05, .14); k.rocks(0, 10, .4, .2); })],
  [c(1.3, k => { for (let i = 0; i < 5; i++) k.clank(i * .1, k.r(500, 800), .12, .09); k.tone(.1, { w: 'sawtooth', f: 150, to: 620, d: .5, g: .12, lp: 1800, am: 1, vib: 40, vibd: 100 }); k.beep(.66, 784, .08, .2); k.beep(.78, 1047, .08, .2); k.beep(.9, 1568, .15, .2); }), c(.35, k => { k.tone(0, { w: 'square', f: k.r(1100, 1300), to: 200, d: .11, g: .25, lp: 4000 }); k.noise(0, { d: .05, g: .45, bp: 2000, q: 1 }); k.thump(0, { g: .35, d: .1 }); })],
  [c(2.4, k => { cannon(k, 0, .6); for (let i = 0; i < 9; i++) k.beep(.2 + Math.pow(i / 9, .7) * 1.9, 990, .06, .14); k.tone(.1, { w: 'triangle', f: 2400, to: 320, sd: 2.1, d: 2.2, a: .5, h: 1.4, g: .22, vib: 6, vibd: 30 }); fizz(k, .05, 1.6, .15); }), c(3.6, k => { explosion(k, 1); k.tone(.05, { f: 48, to: 20, d: 3.3, g: .8, a: .03 }); k.noise(.3, { d: 3.0, a: .4, g: .45, col: 'brown', lp: 350, am: 6, amd: .6 }); k.beep(0, 2093, .12, .1); })],
]);
hero(9, [ // SERAPH: glass and gravity drones
  [c(.6, k => { glass(k, 0, k.pick([1245, 1397, 1661]), .2, .25); k.tone(0, { f: 250, to: 1400, d: .25, a: .03, g: .25 }); k.tone(0, { f: 92, d: .3, g: .25 }); }), c(.6, k => { glass(k, 0, k.r(1900, 2300), .25, .3); k.noise(0, { d: .04, g: .45, hp: 4500 }); k.tone(0, { f: 220, to: 55, d: .22, g: .55 }); })],
  [c(1.6, k => { drone(k, 0, 73, 1.4, .4); glass(k, 0, 830, .18, .8); k.tone(0, { f: 600, to: 150, d: .9, g: .16, vib: 8, vibd: 90 }); }), c(1.1, k => { k.noise(0, { d: .25, a: .23, g: .4, bp: 4000, bpTo: 300, q: 2 }); k.thump(.24, { f: 100, to: 30, g: .9, d: .5 }); glass(k, .24, 1100, .28, .6); drone(k, .2, 55, .8, .25); })],
  [c(1.0, k => { k.noise(0, { d: .12, a: .11, g: .35, hp: 1200 }); k.thump(.1, { f: 180, to: 36, g: 1, d: .45, drive: 2 }); k.whoosh(.1, { d: .6, g: .55, f: 3000, to: 200, peak: .06 }); glass(k, .1, 620, .25, .7); }), c(.7, k => { k.thump(0, { g: .8 }); glass(k, 0, k.r(900, 1100), .25, .4); swish(k, 0, .3, 2400, 300, .3); })],
  [c(1.6, k => { k.tone(0, { w: 'triangle', f: 110, to: 440, d: 1.3, a: .2, h: .5, g: .3, vib: 7, vibd: 40 }); k.tone(0, { f: 165, to: 660, d: 1.3, a: .4, h: .4, g: .2 }); spirit(k, .2, [622, 932, 1245, 1865], .15, .07, .6); drone(k, 0, 55, 1.3, .25); }), c(.9, k => { glass(k, 0, 1480, .2, .7); k.tone(0, { f: 200, to: 520, d: .7, a: .1, g: .3, vib: 10, vibd: 60 }); })],
  [c(4.0, k => { drone(k, 0, 41, 3.8, .55); drone(k, .3, 61.7, 3.4, .3); k.noise(0, { d: 3.6, a: 3.3, g: .55, col: 'pink', bp: 2600, bpTo: 120, q: 2, am: 6, amd: .5 }); k.tone(0, { f: 900, to: 45, sd: 3.4, d: 3.6, a: .8, g: .18, vib: 5, vibd: 70 }); glass(k, 0, 415, .2, 2.2); k.thump(3.4, { f: 90, to: 25, g: .9, d: .55 }); }), c(1.6, k => { k.noise(0, { d: .4, a: .38, g: .45, bp: 5000, bpTo: 200, q: 1.5 }); k.thump(.38, { f: 80, to: 24, g: 1, d: .9, drive: 2 }); glass(k, .38, 520, .3, 1); k.rocks(.4, 16, .8, .18); })],
]);
for (let id = 0; id < 10; id++) for (let slot = 0; slot < 5; slot++) {
  const [cast, hit] = HERO[id][slot], ult = slot === 4, basic = slot === 0, name = `h${id}_${slot}`;
  def(name + 'c', cast.dur, { v: basic ? 3 : ult ? 1 : 2, g: ult ? .85 : basic ? .34 : .58, p: ult ? 9 : basic ? 4 : 6, s: ult ? .35 : basic ? .1 : .2, duck: ult ? .45 : 0, gap: basic ? .09 : .04, max: basic ? 3 : 2, group: 'hero' }, cast.gen);
  def(name + 'h', hit.dur, { v: basic ? 3 : 2, g: ult ? .75 : basic ? .34 : .52, p: ult ? 8 : basic ? 4 : 6, s: ult ? .3 : .15, duck: ult ? .35 : 0, gap: basic ? .08 : .05, max: basic ? 3 : ult ? 4 : 3, group: 'hero' }, hit.gen);
}

// ====================================================================== rendering
/** Remove DC, trim the silent tail, fade the edges and normalise. */
function finish(ctx, src, peak) {
  const d = src.getChannelData(0); let x1 = 0, y1 = 0, max = 0;
  const R = Math.exp(-2 * Math.PI * 18 / SR);
  for (let i = 0; i < d.length; i++) { const x = d[i], y = x - x1 + R * y1; x1 = x; y1 = y; d[i] = y; const a = Math.abs(y); if (a > max) max = a; }
  if (!(max > 1e-6)) return src;
  let end = d.length - 1; while (end > 64 && Math.abs(d[end]) < max * .0025) end--;
  const n = Math.min(d.length, end + 320), out = ctx.createBuffer(1, n, SR), o = out.getChannelData(0), k = peak / max, fi = 24, fo = Math.min(480, n >> 2);
  for (let i = 0; i < n; i++) o[i] = d[i] * k * (i < fi ? i / fi : 1) * (i > n - fo ? (n - i) / fo : 1);
  return out;
}
async function renderDry(name, variant, dur, gen, peak) {
  const ctx = new OAC(1, Math.ceil((dur + .08) * SR), SR);
  gen(makeKit(ctx, ctx.destination, mulberry(hash(name) + variant * 7919)));
  return finish(ctx, await ctx.startRendering(), peak);
}
export const renderSfx = (name, variant = 0) => renderDry(name, variant, SFX[name].dur, SFX[name].gen, SFX[name].peak);

// ====================================================================== instruments
// Single notes rendered every few semitones, then pitched by playbackRate.
function pluckData(f, dur, seed, bright) {          // Karplus-Strong: lute / dulcimer / harp
  const n = Math.ceil(dur * SR), out = new Float32Array(n), period = SR / f - .5, N = Math.floor(period), frac = period - N, line = new Float32Array(N + 1), r = mulberry(seed);
  let lp = 0; for (let i = 0; i <= N; i++) { lp += ((r() * 2 - 1) - lp) * bright; line[i] = lp; }
  const loss = Math.pow(.001, 1 / (f * dur * 1.1));
  for (let i = 0, p = 0; i < n; i++) { const a = line[p], b = line[(p + 1) % (N + 1)], v = a + (b - a) * frac; out[i] = a; line[p] = (v + b) * .5 * loss; p = (p + 1) % (N + 1); }
  return out;
}
const saws = (k, f, d, o) => { for (const det of o.dets) k.tone(0, { w: o.w || 'sawtooth', f, det, d, a: o.a, h: o.h, g: o.g, lp: o.lp, lpTo: o.lpTo, q: o.q, vib: o.vib, vibd: o.vibd }); };
const INST = {
  // pitched: { dur, lo, hi, step, gen(k, midi) }
  pad: { dur: 4.2, lo: 45, hi: 76, gen: (k, f) => { saws(k, f, 4.2, { dets: [-13, -4, 5, 12], a: .35, h: 2.9, g: .12, lp: Math.min(2600, f * 6), q: .5 }); k.tone(0, { f: f / 2, d: 4.2, a: .5, h: 2.7, g: .09 }); } },
  choirpad: { dur: 4.2, lo: 48, hi: 81, gen: (k, f) => { k.choir(0, { notes: [f], d: 4.2, a: .45, h: 2.8, g: .55 }); k.tone(0, { f: f * 2, d: 4.2, a: .8, h: 2, g: .04, vib: 5, vibd: 14 }); } },
  synth: { dur: 4.2, lo: 45, hi: 81, gen: (k, f) => { saws(k, f, 4.2, { dets: [-18, -7, 0, 8, 17], a: .2, h: 3, g: .09, lp: 700, lpTo: 4200, q: 3 }); } },
  bass: { dur: 1.1, lo: 28, hi: 52, gen: (k, f) => { k.tone(0, { w: 'sawtooth', f, d: 1.1, a: .006, h: .45, g: .35, lp: f * 14, lpTo: f * 3, q: 3 }); k.tone(0, { f, d: 1.1, a: .006, h: .6, g: .55 }); k.tone(0, { w: 'square', f: f * 2, d: .5, g: .08, lp: f * 8 }); } },
  drone: { dur: 4.2, lo: 28, hi: 48, gen: (k, f) => { saws(k, f, 4.2, { dets: [-9, 7], a: .5, h: 2.9, g: .2, lp: f * 7, vib: .7, vibd: 8 }); k.tone(0, { f, d: 4.2, a: .4, h: 3, g: .35 }); } },
  pluck: { dur: 1.6, lo: 48, hi: 88, data: (f, seed) => pluckData(f, 1.6, seed, .7) },
  harp: { dur: 2.4, lo: 48, hi: 88, data: (f, seed) => pluckData(f, 2.4, seed, .35) },
  fiddle: { dur: 1.8, lo: 55, hi: 88, gen: (k, f) => { for (const det of [-6, 6]) { k.tone(0, { w: 'sawtooth', f, det, d: 1.8, a: .055, h: 1.1, g: .15, lp: Math.min(6000, f * 7), vib: 5.6, vibd: 17 }); k.tone(0, { w: 'sawtooth', f, det, d: 1.8, a: .08, h: 1.0, g: .2, bp: 1300, q: 3, vib: 5.6, vibd: 17 }); } k.noise(0, { d: .12, g: .045, bp: f * 4, q: 2 }); } },
  cello: { dur: 2.8, lo: 36, hi: 67, gen: (k, f) => { saws(k, f, 2.8, { dets: [-7, 6], a: .14, h: 1.9, g: .2, lp: f * 6, q: 1.2, vib: 5, vibd: 14 }); k.tone(0, { w: 'sawtooth', f, d: 2.8, a: .2, h: 1.7, g: .25, bp: 620, q: 2, vib: 5, vibd: 14 }); } },
  horn: { dur: 2.4, lo: 45, hi: 76, gen: (k, f) => { for (const det of [-7, 7]) k.tone(0, { w: 'sawtooth', f, det, d: 2.4, a: .07, h: 1.5, g: .2, lp: f * 2, lpTo: f * 5, vib: 4.6, vibd: 8 }); k.tone(0, { f, d: 2.4, a: .05, h: 1.5, g: .2 }); } },
  brass: { dur: 1.2, lo: 40, hi: 76, gen: (k, f) => { saws(k, f, 1.2, { dets: [-14, 0, 13], a: .02, h: .55, g: .15, lp: f * 11, lpTo: f * 4, q: 2 }); k.tone(0, { w: 'square', f: f / 2, d: 1.0, a: .02, h: .4, g: .09, lp: f * 3 }); } },
  bell: { dur: 1.8, lo: 60, hi: 96, gen: (k, f) => { k.modal(0, { f, ratios: [1, 2, 3.01, 4.17], d: 1.8, g: .4, damp: .8, tilt: 1.1 }); k.tone(0, { f, d: .6, g: .12, fm: 1.6, fmr: 3.5 }); } },
  arp: { dur: .6, lo: 57, hi: 93, gen: (k, f) => { k.tone(0, { w: 'square', f, d: .5, a: .003, g: .2, lp: f * 7, lpTo: f * 1.5, q: 4 }); k.tone(0, { w: 'sawtooth', f, det: 11, d: .6, g: .18, lp: f * 8, lpTo: f * 2 }); } },
};
const DRUMS = {
  kick: [.5, k => { k.tone(0, { f: 165, to: 46, sd: .07, d: .42, g: 1, drive: 1.5 }); k.noise(0, { d: .012, g: .45, lp: 3500 }); }],
  snare: [.35, k => { k.noise(0, { d: .24, g: .8, hp: 1100, lp: 9000 }); k.tone(0, { w: 'triangle', f: 210, to: 160, d: .14, g: .7 }); k.noise(0, { d: .05, g: .4, bp: 3600 }); }],
  clap: [.4, k => { for (const t of [0, .011, .022]) k.noise(t, { d: .03, g: .7, bp: 1500, q: 1.2 }); k.noise(.03, { d: .2, g: .5, bp: 1700, q: .9 }); }],
  hat: [.1, k => { k.noise(0, { d: .045, g: .8, hp: 7500 }); }],
  openhat: [.45, k => { k.noise(0, { d: .34, g: .6, hp: 6500 }); k.modal(0, { f: 5200, ratios: [1, 1.34, 1.79], d: .2, g: .1 }); }],
  shaker: [.14, k => { k.noise(0, { d: .09, a: .025, g: .8, bp: 6200, q: 1.3 }); }],
  frame: [.5, k => { k.tone(0, { f: 175, to: 105, sd: .06, d: .3, g: .8 }); k.noise(0, { d: .09, g: .5, bp: 900, q: .8 }); k.modal(0, { f: 130, ratios: [1.59, 2.14, 2.65], d: .18, g: .12 }); }],
  tom: [.6, k => { k.tone(0, { f: 150, to: 84, sd: .14, d: .45, g: .9 }); k.noise(0, { d: .08, g: .35, lp: 2200 }); }],
  taiko: [1.3, k => { k.tone(0, { f: 118, to: 52, sd: .09, d: .95, g: 1, drive: 2 }); k.noise(0, { d: .05, g: .55, lp: 1800 }); k.noise(.005, { d: .7, g: .4, col: 'brown', lp: 380 }); k.modal(0, { f: 62, ratios: [1.59, 2.14, 2.92], d: .5, g: .18 }); }],
  anvil: [1.0, k => { k.clank(0, 830, .35, .7); k.noise(0, { d: .05, g: .4, hp: 3000 }); }],
  heart: [.7, k => { k.tone(0, { f: 88, to: 40, d: .28, g: 1 }); k.tone(.2, { f: 76, to: 36, d: .35, g: .65 }); }],
  crash: [2.6, k => { k.noise(0, { d: 2.4, g: .55, hp: 4200 }); k.modal(0, { f: 420, ratios: [3.1, 4.7, 6.3, 8.9, 11.2], d: 1.6, g: .07, tilt: .1 }); }],
  riser: [3.0, k => { k.noise(0, { d: 2.95, a: 2.85, g: .7, bp: 250, bpTo: 7000, q: 2 }); k.tone(0, { w: 'sawtooth', f: 110, to: 880, d: 2.95, a: 2.8, g: .12, lp: 2500 }); }],
};

// ====================================================================== the score
const NOTE = { C: 0, D: 2, E: 4, F: 5, G: 7, A: 9, B: 11 };
const midiOf = s => { const m = /^([A-G])([#b]?)(\d)$/.exec(s); return 12 * (+m[3] + 1) + NOTE[m[1]] + (m[2] === '#' ? 1 : m[2] === 'b' ? -1 : 0); };
function chordOf(s) {                       // "F#m" -> {root pitch class, intervals}
  const m = /^([A-G])([#b]?)(m|sus|)$/.exec(s);
  return { pc: (NOTE[m[1]] + (m[2] === '#' ? 1 : m[2] === 'b' ? -1 : 0) + 12) % 12, iv: m[3] === 'm' ? [0, 3, 7] : m[3] === 'sus' ? [0, 5, 7] : [0, 4, 7] };
}
const place = (pc, lo) => lo + ((pc - lo) % 12 + 12) % 12;                    // first pitch class at or above lo
const voicing = (ch, lo) => ch.iv.map(i => place((ch.pc + i) % 12, lo)).sort((a, b) => a - b);
const tone_ = (ch, i, lo) => { const v = voicing(ch, lo); return v[i % 3] + 12 * Math.floor(i / 3); };
/** "D5:3 -:1 F#5:2" -> [[step, midi, len]]; every bar must add up. */
function melody(bars, steps) {
  return bars.map((bar, b) => { let at = 0; const out = []; for (const tok of bar.trim().split(/\s+/)) { const [n, l] = tok.split(':'); if (n !== '-') out.push([at, midiOf(n), +l]); at += +l; } if (at !== steps) console.warn('audio: bar', b, 'has', at, 'steps:', bar); return out; });
}

// Each song: tempo, grid, 16 bars of chords (A then B), a melody, and parts(bar) that emits notes.
// e(inst, step, midi, len, vel, pan) and d(drum, step, vel, pan); `I` is combat intensity 0..1.
const hits = (d, name, pat, vel, pan = 0) => { for (let i = 0; i < pat.length; i++) { const ch = pat[i]; if (ch !== '.') d(name, i, ch === 'X' ? vel : ch === 'x' ? vel * .7 : vel * .38, pan); } };
const SONGS = {
  // The Sundergate theme, stated softly: rising fifth, falling line (D A G F E | D).
  menu: {
    bpm: 72, steps: 16, perBeat: 4, gain: .75, verb: .5,
    chords: 'Dm Bb F C Gm Dm Bb A Dm F Bb C Gm Dm A Dm'.split(' '),
    tune: ['D4:4 A4:8 G4:4', 'F4:6 E4:2 D4:8', 'C4:4 F4:4 A4:8', 'G4:12 -:4', 'Bb4:4 A4:4 G4:4 D4:4', 'F4:8 E4:4 D4:4', 'D4:4 F4:4 Bb4:8', 'A4:12 -:4',
      'D5:6 C5:2 A4:8', 'C5:6 A4:2 F4:8', 'Bb4:4 D5:4 F5:8', 'E5:10 -:2 C5:4', 'D5:4 Bb4:4 G4:8', 'A4:6 F4:2 D4:8', 'E4:4 A4:4 C#5:8', 'D5:14 -:2'],
    parts({ e, d, ch, bar, notes, I, loop }) {
      for (const n of voicing(ch, 50)) e('pad', 0, n, 16, .34, (n % 3 - 1) * .4);
      e('drone', 0, place(ch.pc, 36), 16, .3);
      [0, 2, 4, 6, 8, 10, 12, 14].forEach((s, i) => e('harp', s, tone_(ch, [0, 1, 2, 3, 4, 3, 2, 1][i], 57), 4, i % 2 ? .2 : .3, i % 2 ? .35 : -.35));
      const half = bar % 16 >= 8;
      for (const [s, m, l] of notes) e(half ? 'fiddle' : 'horn', s, m, l, half ? .26 : .36, half ? .12 : -.12);
      if (half) for (const [s, m, l] of notes) if (l >= 8) e('choirpad', s, m, l, .12);
      if (bar % 4 === 0) d('taiko', 0, .28);
      if (bar % 8 === 7) e('bell', 12, place(ch.pc, 74), 4, .14, .3);
    },
  },
  // Heroic folk drive: 6/8 in D with a mixolydian C, frame drum, lute arpeggios, fiddle tune.
  genesis: {
    bpm: 108, steps: 12, perBeat: 3, gain: .9, verb: .28,
    chords: 'D C G D Bm G A A G D Em A G Bm C A'.split(' '),
    tune: ['D5:2 E5:1 F#5:2 G5:1 A5:3 F#5:3', 'G5:2 F#5:1 E5:3 C5:2 D5:1 E5:3', 'D5:2 G5:1 B5:3 A5:2 G5:1 F#5:2 E5:1', 'F#5:3 D5:3 A4:6', 'B4:2 C#5:1 D5:3 F#5:2 E5:1 D5:3', 'G5:2 A5:1 B5:3 A5:2 G5:1 D5:3', 'E5:3 A5:3 G5:2 F#5:1 E5:2 F#5:1', 'E5:6 -:3 A4:3',
      'B5:3 A5:2 G5:1 D5:3 G5:3', 'A5:3 F#5:2 E5:1 D5:6', 'E5:2 F#5:1 G5:3 B5:2 A5:1 G5:3', 'A5:3 E5:3 C#5:3 E5:3', 'D5:2 E5:1 G5:3 B5:3 D6:3', 'C#6:2 B5:1 A5:3 F#5:6', 'G5:2 E5:1 C5:3 E5:2 F#5:1 G5:3', 'A5:6 E5:3 A4:3'],
    parts({ e, d, ch, bar, notes, I, loop }) {
      const root = place(ch.pc, 38), up = bar % 16 >= 8;
      for (const n of voicing(ch, 55)) e('pad', 0, n, 12, .2, (n % 3 - 1) * .5);
      [0, 1, 2, 3, 2, 1].forEach((t, i) => e('pluck', i * 2, tone_(ch, t + (i === 3 && bar % 2 ? 1 : 0), 57), 3, i % 3 ? .2 : .3, -.3));
      e('bass', 0, root, 4, .5); e('bass', 6, root + 7, 3, .4); if (I > .45) { e('bass', 4, root, 2, .3); e('bass', 10, root + 12, 2, .3); }
      hits(d, 'frame', 'X..o..x..o.o', .5, .15); hits(d, 'shaker', 'xooxooxooxoo', .1 + I * .12, -.4);
      if (I > .25) { hits(d, 'kick', 'X.....x.....', .7); hits(d, 'clap', '......X.....', .22 + I * .15, .1); }
      if (I > .6) { hits(d, 'kick', '....x.....x.', .5); hits(d, 'tom', bar % 4 === 3 ? '......x.xxXX' : '..........o.', .45, -.2); for (const s of [0, 6]) for (const n of voicing(ch, 50)) e('horn', s, n, s ? 3 : 5, .13, .3); }
      if (up || I > .35 || loop % 2 === 0) for (const [s, m, l] of notes) { e('fiddle', s, m, l, .36, .18); if (up && I > .55) e('pluck', s, m - 12, l, .22, .4); }
      if (bar % 8 === 0) d('crash', 0, .14 + I * .12);
    },
  },
  // Tense: E minor with phrygian F and a harmonic-minor B; restless ostinato over a heartbeat.
  fracture: {
    bpm: 100, steps: 16, perBeat: 4, gain: .98, verb: .38,
    chords: 'Em Em C B Em F C B Am Em F B Am C F B'.split(' '),
    tune: ['E4:8 B4:8', 'A4:4 G4:4 F#4:2 G4:6', 'E4:6 G4:2 C5:8', 'B4:12 D#4:4', 'E4:8 G4:4 B4:4', 'C5:6 A4:2 F4:8', 'G4:6 E4:2 C4:8', 'D#4:8 F#4:4 B3:4',
      'A4:4 C5:4 E5:8', 'B4:6 G4:2 E4:8', 'F4:4 A4:4 C5:8', 'B4:8 D#5:8', 'E5:6 C5:2 A4:8', 'G4:4 C5:4 E5:8', 'F5:6 C5:2 A4:8', 'B4:8 D#4:4 F#4:4'],
    parts({ e, d, ch, bar, notes, I, loop }) {
      const root = place(ch.pc, 36);
      e('drone', 0, root, 16, .5);
      for (const n of voicing(ch, 52)) e('pad', 0, n, 16, .2, (n % 3 - 1) * .55);
      [0, 2, 3, 2, 1, 2, 3, 4].forEach((t, i) => e('pluck', i * 2, tone_(ch, t, 52), 2, i % 4 ? .19 : .3, i % 2 ? .45 : -.45));
      hits(d, 'heart', 'X.......x.......', .55); hits(d, 'shaker', '..o...o...o...oo', .2 + I * .15, .4);
      if (I > .2) for (const s of [0, 3, 6, 8, 11, 14]) e('bass', s, root, 2, s % 8 ? .3 : .44);
      if (I > .4) { hits(d, 'kick', 'X.....x.x.....o.', .68); hits(d, 'snare', '....X.......X...', .32); hits(d, 'hat', 'x.ox.oxox.ox.oxx', .2, .3); }
      if (I > .65) { hits(d, 'tom', bar % 2 ? '..........x.xxXX' : '...x.......x....', .48, -.35); if (bar % 2 === 0) for (const n of voicing(ch, 55)) e('brass', 0, n, 3, .16); }
      if (bar % 16 >= 8 || loop % 2 === 1 || I > .5) for (const [s, m, l] of notes) e('cello', s, m, l, .46, -.1);
      if (bar % 4 === 2) e('bell', 10, tone_(ch, 1, 76), 6, .1, .5);
    },
  },
  // Heavy percussion: C minor with a flat second, taiko and anvil, low brass.
  inferno: {
    bpm: 132, steps: 16, perBeat: 4, gain: .96, verb: .24,
    chords: 'Cm Cm Ab Bb Cm Db Ab G Fm Cm Ab G Fm Db Bb G'.split(' '),
    tune: ['C4:3 C4:3 G4:2 Eb4:4 C4:4', 'F4:3 Eb4:3 D4:2 C4:8', 'Ab4:6 G4:2 Eb4:8', 'F4:6 D4:2 Bb3:8', 'C4:3 C4:3 G4:2 C5:8', 'Db5:6 C5:2 Ab4:8', 'C5:4 Bb4:4 Ab4:4 Eb4:4', 'D4:8 G4:4 B3:4',
      'C5:6 Ab4:2 F4:8', 'G4:6 Eb4:2 C4:8', 'Eb5:6 C5:2 Ab4:8', 'D5:8 B4:8', 'F5:6 C5:2 Ab4:8', 'F5:4 Db5:4 Ab4:8', 'D5:4 F5:4 Bb4:8', 'G5:8 D5:4 B4:4'],
    parts({ e, d, ch, bar, notes, I, loop }) {
      const root = place(ch.pc, 34);
      e('drone', 0, root, 16, .4);
      for (const n of voicing(ch, 48)) e('pad', 0, n, 16, .17, (n % 3 - 1) * .6);
      hits(d, 'taiko', 'X.....x...X.....', .72); hits(d, 'frame', '...o..x.....x.ox', .42, -.3);
      for (const s of [0, 3, 6, 10, 12]) e('bass', s, root, 2, s ? .34 : .48);
      if (I > .25) { hits(d, 'anvil', '....X.......X...', .2, .35); hits(d, 'hat', 'xoxoxoxoxoxoxoxo', .18, -.35); hits(d, 'kick', 'X.......x.x.....', .55); }
      if (I > .45) { hits(d, 'snare', '....X.......X..o', .42); for (const s of [0, 6, 10]) for (const n of voicing(ch, 48)) e('brass', s, n, s ? 2 : 4, .18, -.15); }
      if (I > .65) { hits(d, 'taiko', bar % 4 === 3 ? '........x.x.xxXX' : '..............xx', .6, .3); hits(d, 'openhat', '..x...x...x...x.', .14, .4); for (const [s, m, l] of notes) e('brass', s, m - 12, l, .24, .25); }
      if (bar % 16 >= 8 || loop % 2 === 1 || I > .5) for (const [s, m, l] of notes) e('horn', s, m, l, .42, .1);
      if (bar % 8 === 0) d('crash', 0, .28);
    },
  },
  // Choral synth: F# minor, half-time drums, sixteenth arpeggios, soaring choir line.
  ascension: {
    bpm: 120, steps: 16, perBeat: 4, gain: .88, verb: .55,
    chords: 'F#m D A E F#m D Bm C# D E C#m F#m Bm D E C#'.split(' '),
    tune: ['C#5:12 B4:4', 'A4:8 F#4:8', 'E5:12 C#5:4', 'B4:16', 'C#5:8 F#5:8', 'F#5:6 E5:2 D5:8', 'D5:8 B4:4 F#5:4', 'F5:16',
      'F#5:8 A5:8', 'G#5:12 E5:4', 'E5:8 C#5:8', 'F#5:12 -:4', 'D5:8 F#5:8', 'A5:12 F#5:4', 'G#5:8 B5:8', 'C#6:12 -:4'],
    parts({ e, d, ch, bar, notes, I, loop }) {
      const root = place(ch.pc, 35);
      for (const n of voicing(ch, 54)) e('choirpad', 0, n, 16, .22, (n % 3 - 1) * .6);
      for (const n of voicing(ch, 54)) e('synth', 0, n, 16, .12, (1 - n % 3) * .5);
      e('drone', 0, root, 16, .36);
      for (let s = 0; s < 16; s += I > .35 ? 1 : 2) e('arp', s, tone_(ch, [0, 1, 2, 3, 4, 5, 4, 3, 2, 3, 4, 5, 6, 5, 4, 2][s], 66), 1, s % 4 ? .11 : .18, Math.sin(s * .9) * .6);
      hits(d, 'kick', 'X...............', .65);
      if (I > .2) { for (const s of [0, 4, 8, 12]) e('bass', s, root + (s === 12 ? 12 : 0), 3, .42); hits(d, 'clap', '........X.......', .4); }
      if (I > .45) { hits(d, 'kick', 'X...x...x...x...', .65); hits(d, 'openhat', '..x...x...x...x.', .18, .3); hits(d, 'hat', 'oo.ooo.ooo.ooo.o', .18, -.3); }
      if (I > .65) { hits(d, 'snare', bar % 4 === 3 ? '........x.xxxxXX' : '........X.....o.', .4); hits(d, 'taiko', 'X.......x.......', .48); }
      for (const [s, m, l] of notes) { if (bar % 16 >= 8 || loop % 2 === 1 || I > .4) e('choirpad', s, m, l, .34, 0); if (I > .55) e('bell', s, m + 12, l, .1, .25); }
      if (bar % 8 === 0) d('crash', 0, .16);
    },
  },
};
export const MUSIC_STATES = Object.keys(SONGS);
for (const s of Object.values(SONGS)) s.mel = melody(s.tune, s.steps);
const EPOCH_SONG = ['genesis', 'fracture', 'inferno', 'ascension'];

/** Every note a song can play, as events grouped by step: used both live and to find which samples to render. */
function buildBar(song, bar, loop, I) {
  const steps = []; const put = (s, ev) => (steps[s] || (steps[s] = [])).push(ev);
  const b = bar % song.chords.length;
  song.parts({
    ch: chordOf(song.chords[b]), bar, loop, I, notes: song.mel[b],
    e: (inst, s, midi, len, vel, pan = 0) => put(s, { inst, midi, len, vel, pan }),
    d: (drum, s, vel, pan = 0) => put(s, { drum, vel, pan }),
  });
  return steps;
}
const nearestRoot = (inst, midi) => { const I = INST[inst], step = 5; return clamp(I.lo + Math.round((midi - I.lo) / step) * step, I.lo, I.lo + Math.ceil((I.hi - I.lo) / step) * step); };
const songKeys = {};
function samplesFor(state) {                // all sample keys a song needs; computed once
  if (songKeys[state]) return songKeys[state];
  const keys = new Set(), song = SONGS[state];
  for (const I of [.2, 1]) for (let loop = 0; loop < 2; loop++) for (let bar = 0; bar < song.chords.length; bar++)
    for (const st of buildBar(song, bar, loop, I)) if (st) for (const n of st) keys.add(n.drum ? 'd:' + n.drum : `i:${n.inst}:${nearestRoot(n.inst, n.midi)}`);
  keys.add('d:riser'); keys.add('d:crash');
  return songKeys[state] = [...keys];
}
async function renderSample(key) {
  const [kind, name, root] = key.split(':');
  if (kind === 'd') { const [dur, gen] = DRUMS[name]; return renderDry(name, 0, dur, gen, .9); }
  const I = INST[name], f = mtof(+root);
  if (I.data) { const data = I.data(f, hash(key)), ctx = new OAC(1, 1, SR), buf = ctx.createBuffer(1, data.length, SR); buf.getChannelData(0).set(data); return finish(ctx, buf, .7); }
  return renderDry(key, 0, I.dur, k => I.gen(k, f), .7);
}

// ====================================================================== mix graph
function impulse(ctx, seconds) {
  const n = Math.floor(ctx.sampleRate * seconds), buf = ctx.createBuffer(2, n, ctx.sampleRate);
  for (let ch = 0; ch < 2; ch++) {
    const d = buf.getChannelData(ch), r = mulberry(91 + ch * 17); let lp = 0;
    for (let i = 0; i < n; i++) { const t = i / n, a = .75 - .62 * t; lp += ((r() * 2 - 1) - lp) * a; d[i] = lp * Math.pow(1 - t, 2.8) * (i < ctx.sampleRate * .012 ? i / (ctx.sampleRate * .012) : 1); }
    for (const ms of [13, 23, 37, 53]) { const i = Math.floor(ctx.sampleRate * (ms + ch * 3) / 1000); d[i] += (r() < .5 ? -.5 : .5); }
  }
  return buf;
}
function softClip() {                       // transparent below .72, hard ceiling .95
  const c = new Float32Array(2049), T = .72, C = .95;
  for (let i = 0; i < 2049; i++) { const x = i / 1024 - 1, a = Math.abs(x), y = a < T ? a : T + (C - T) * Math.tanh((a - T) / (C - T)); c[i] = Math.sign(x) * y; }
  return c;
}
const MUSIC_LEVEL = .4;
export function buildGraph(ctx, { phone = false, vol = { master: 1, music: 1, sfx: 1 } } = {}) {
  const g = (v, to) => { const n = ctx.createGain(); n.gain.value = v; n.connect(to); return n; };
  const out = ctx.destination;
  const clip = ctx.createWaveShaper(); clip.curve = softClip(); clip.connect(out);
  const comp = ctx.createDynamicsCompressor();
  comp.threshold.value = -12; comp.knee.value = 8; comp.ratio.value = 12; comp.attack.value = .003; comp.release.value = .22;
  comp.connect(g(.82, clip));                // trim after the compressor's built-in make-up gain
  const master = g(vol.master * .9, comp);
  const sfx = g(vol.sfx * .85, master);
  const musicVol = g(vol.music * MUSIC_LEVEL, master), duck = g(1, musicVol), stateGain = g(1, duck), tone = ctx.createBiquadFilter();
  tone.type = 'lowpass'; tone.frequency.value = 18000; tone.Q.value = .5;
  const rumble = ctx.createBiquadFilter(); rumble.type = 'highpass'; rumble.frequency.value = 45; rumble.Q.value = .7; tone.connect(rumble); rumble.connect(stateGain);
  const verb = ctx.createConvolver(); verb.buffer = impulse(ctx, phone ? 1.1 : 1.9);
  const sfxSend = g(vol.sfx, verb), musicSend = g(vol.music, verb);
  verb.connect(g(.34, master));
  return { ctx, master, sfx, sfxSend, musicVol, musicSend, duck, stateGain, tone, comp, clip };
}

// ====================================================================== voices
export function makeVoices(graph, bank, maxVoices) {
  const ctx = graph.ctx, live = [], last = {};
  const prune = t => { for (let i = live.length - 1; i >= 0; i--) if (live[i].end <= t) live.splice(i, 1); };
  function kill(v, t) { const p = v.gain.gain; try { p.cancelScheduledValues(t); p.setValueAtTime(v.level, t); p.linearRampToValueAtTime(0, t + .03); v.src.stop(t + .04); } catch {} }
  /** o: {gain, pan, rate, prio, when, lp, send, key, duck} -> true if it started */
  function play(name, o = {}) {
    const s = SFX[name]; if (!s) return false;
    const bufs = bank.get(name); if (!bufs) return false;
    const t = o.when ?? ctx.currentTime, key = o.key || name;
    if (last[key] !== undefined && t - last[key] < s.gap && t >= last[key]) return false;
    prune(t);
    const level = s.gain * (o.gain ?? 1), prio = (o.prio ?? s.prio);
    if (level < .006) return false;
    let same = null, n = 0; for (const v of live) if (v.key === key) { n++; if (!same || v.start < same.start) same = v; }
    if (n >= s.max) { if (same.prio > prio) return false; kill(same, t); live.splice(live.indexOf(same), 1); }
    if (live.length >= maxVoices) {
      let low = live[0]; for (const v of live) if (v.prio < low.prio || (v.prio === low.prio && v.start < low.start)) low = v;
      if (low.prio > prio) return false; kill(low, t); live.splice(live.indexOf(low), 1);
    }
    last[key] = t;
    let buf = bufs[(Math.random() * bufs.length) | 0];
    const rate = (o.rate ?? 1) * (s.prio >= 10 || name.startsWith('ui_') || name.startsWith('streak') ? 1 : .94 + Math.random() * .12);
    const src = ctx.createBufferSource(); src.buffer = buf; src.playbackRate.value = rate;
    const gain = ctx.createGain(); gain.gain.value = level;
    let head = gain;
    if (o.lp && o.lp < 14000) { const f = ctx.createBiquadFilter(); f.type = 'lowpass'; f.frequency.value = o.lp; f.connect(gain); head = f; }
    src.connect(head);
    let tail = gain;
    if (o.pan && ctx.createStereoPanner) { const p = ctx.createStereoPanner(); p.pan.value = clamp(o.pan, -1, 1); gain.connect(p); tail = p; }
    tail.connect(graph.sfx);
    const send = o.send ?? s.send;
    if (send > 0) { const sg = ctx.createGain(); sg.gain.value = send; tail.connect(sg); sg.connect(graph.sfxSend); }
    src.start(t);
    const v = { key, src, gain, level, prio, start: t, end: t + buf.duration / rate };
    live.push(v); src.onended = () => { const i = live.indexOf(v); if (i >= 0 && !ctx.startRendering) live.splice(i, 1); tail.disconnect(); };
    const duck = (o.duck ?? s.duck) * Math.min(1, level * 1.3);
    if (duck > .08) duckMusic(duck, t, Math.min(1.2, buf.duration * .3));
    return true;
  }
  let duckUntil = 0, duckDepth = 0;
  function duckMusic(amount, t, hold) {
    if (t < duckUntil && amount <= duckDepth) return;
    duckDepth = amount; duckUntil = t + hold;
    const p = graph.duck.gain;
    if (p.cancelAndHoldAtTime) p.cancelAndHoldAtTime(t); else { p.cancelScheduledValues(t); p.setValueAtTime(p.value, t); }
    p.setTargetAtTime(1 - amount * .7, t, .025); p.setTargetAtTime(1, t + hold, .4);
  }
  return { play, duckMusic, get count() { prune(ctx.currentTime); return live.length; }, stopAll() { for (const v of live) kill(v, ctx.currentTime); live.length = 0; } };
}

// ====================================================================== music player
const MIX = { bass: .58, drone: .45, kick: .72, taiko: .7, heart: .7, tom: .85, pad: .9, fiddle: 1.2, horn: 1.15, cello: 1.2, pluck: 1.15, harp: 1.1, choirpad: 1.1 };
export function makeMusic(graph, samples) {
  const ctx = graph.ctx;
  // Sidechain: sustained parts and bass dip under every kick and taiko.
  const bus = () => { const g = ctx.createGain(); g.connect(graph.tone); return g; };
  const pumped = bus(), dry = bus();
  const sends = {};
  const send = (from, amt) => { const g = ctx.createGain(); g.gain.value = amt; from.connect(g); g.connect(graph.musicSend); return g; };
  sends.pumped = send(pumped, .3); sends.dry = send(dry, .18);
  const panners = new Map();
  const route = (dest, pan) => {
    if (!pan || !ctx.createStereoPanner) return dest;
    const key = (dest === pumped ? 'p' : 'd') + Math.round(pan * 5);
    let p = panners.get(key); if (!p) { p = ctx.createStereoPanner(); p.pan.value = Math.round(pan * 5) / 5; p.connect(dest); panners.set(key, p); }
    return p;
  };
  let song = null, name = null, pending = null, pendingFill = false, bar = 0, loop = 0, step = 0, when = 0, steps = null, intensity = 0, target = 0, tempo = 1, tempoTarget = 1, quiet = 1, muffled = 18000;
  const PUMP = { pad: 1, choirpad: 1, synth: 1, drone: 1, bass: 1, arp: 1 };
  function note(n, t, stepDur) {
    if (n.drum) {
      const buf = samples.get('d:' + n.drum); if (!buf) return;
      const s = ctx.createBufferSource(), g = ctx.createGain(); s.buffer = buf; g.gain.value = n.vel * (MIX[n.drum] ?? 1); s.connect(g); g.connect(route(dry, n.pan)); s.start(t);
      s.onended = () => g.disconnect();
      if ((n.drum === 'kick' || n.drum === 'taiko') && n.vel > .4) { const p = pumped.gain; p.setTargetAtTime(1 - n.vel * .5, t, .006); p.setTargetAtTime(1, t + .05, .09); }
      return;
    }
    const root = nearestRoot(n.inst, n.midi), buf = samples.get(`i:${n.inst}:${root}`); if (!buf) return;
    const s = ctx.createBufferSource(), g = ctx.createGain(); s.buffer = buf; s.playbackRate.value = Math.pow(2, (n.midi - root) / 12);
    const len = n.len * stepDur, ring = n.inst === 'pluck' || n.inst === 'harp' || n.inst === 'bell' ? 1.2 : n.inst === 'pad' || n.inst === 'choirpad' || n.inst === 'synth' || n.inst === 'drone' ? .45 : .14;
    const vel = n.vel * (MIX[n.inst] ?? 1);
    g.gain.setValueAtTime(vel, t); g.gain.setValueAtTime(vel, t + Math.max(.02, len - .02)); g.gain.setTargetAtTime(0, t + Math.max(.03, len - .02), ring / 3);
    s.connect(g); g.connect(route(PUMP[n.inst] ? pumped : dry, n.pan)); s.start(t); s.stop(t + len + ring); s.onended = () => g.disconnect();
  }
  function begin(next, t) {
    name = next; song = SONGS[next]; bar = 0; loop = 0; step = 0; steps = null;
    const p = graph.stateGain.gain; p.setTargetAtTime(song.gain * quiet, t, .08);
    const s = samples.get('d:crash'); if (s && next !== 'menu') { const src = ctx.createBufferSource(), g = ctx.createGain(); src.buffer = s; g.gain.value = .25; src.connect(g); g.connect(dry); src.start(t); }
  }
  return {
    get state() { return name; },
    get pending() { return pending; },
    get intensity() { return intensity; },
    /** Change song at the next bar line (immediately when nothing is playing). */
    set(next, { fill = false } = {}) {
      if (next === name) { pending = null; return; }
      if (next === pending) return;
      if (!name) { when = ctx.currentTime + .08; begin(next, when); return; }
      pending = next; pendingFill = fill;
    },
    setIntensity(v, now = false) { target = clamp(v, 0, 1); if (now) intensity = target; },
    setTempo(mult) { tempoTarget = mult; },
    setQuiet(v) { if (v === quiet) return; quiet = v; if (song) graph.stateGain.gain.setTargetAtTime(song.gain * quiet, ctx.currentTime, .3); },
    riser() { const b = samples.get('d:riser'); if (!b) return; const s = ctx.createBufferSource(), g = ctx.createGain(); s.buffer = b; g.gain.value = .5; s.connect(g); g.connect(dry); s.start(); },
    /** Muffle the score (Sundering, death). */
    muffle(freq, tc = .4) { if (freq === muffled) return; muffled = freq; graph.tone.frequency.setTargetAtTime(freq, ctx.currentTime, tc); },
    stop() { name = null; song = null; pending = null; },
    /** Schedule every step that starts before `until`. */
    pump(until) {
      if (!song) return;
      if (when < ctx.currentTime - .05) when = ctx.currentTime + .05;      // fell behind (tab hidden): skip, never burst
      let guard = 0;
      while (when < until && guard++ < 4000) {
        if (step === 0 || !steps) {
          if (pending && step === 0) { const p = pending; pending = null; begin(p, when); }
          tempo += (tempoTarget - tempo) * .5;
          intensity += (target - intensity) * (target > intensity ? .8 : .35);
          steps = buildBar(song, bar, loop, intensity);
        }
        const stepDur = 60 / (song.bpm * tempo * song.perBeat);
        const list = steps[step];
        if (list) for (const n of list) note(n, when + (n.drum === 'hat' || n.drum === 'shaker' ? .004 : 0), stepDur);
        if (pending && pendingFill && step >= song.steps - 4) note({ drum: 'tom', vel: .35 + (step - song.steps + 4) * .1, pan: 0 }, when, stepDur);
        when += stepDur;
        if (++step >= song.steps) { step = 0; steps = null; if (++bar >= song.chords.length) { bar = 0; loop++; } }
      }
    },
  };
}

// ====================================================================== bank (background pre-render)
export function makeBank() {
  const sfx = {}, samples = new Map(), queued = new Set(), queue = [], done = new Set();
  let running = false, busy = 0, total = 0;
  const idle = () => new Promise(r => (globalThis.requestIdleCallback ? requestIdleCallback(() => r(), { timeout: 120 }) : setTimeout(r, 16)));
  async function pump() {
    if (running) return; running = true;
    while (queue.length) {
      await idle();
      const t0 = performance.now(); const batch = queue.splice(0, 3);
      await Promise.all(batch.map(async job => {
        try {
          if (job.sample) samples.set(job.sample, await renderSample(job.sample));
          else { const buf = await renderSfx(job.name, job.v); (sfx[job.name] || (sfx[job.name] = [])).push(buf); }   // never publish an empty list
        } catch (e) { console.warn('audio: render failed', job, e); }
        done.add(job.id);
      }));
      busy += performance.now() - t0;
      await new Promise(r => setTimeout(r, 8));
    }
    running = false;
  }
  function add(jobs, front) {
    const fresh = [];
    for (const j of jobs) {
      if (done.has(j.id)) continue;
      if (queued.has(j.id)) { if (!front) continue; const i = queue.findIndex(q => q.id === j.id); if (i < 0) continue; queue.splice(i, 1); }
      else { queued.add(j.id); total++; }
      fresh.push(j);
    }
    if (front) queue.unshift(...fresh); else queue.push(...fresh);
    pump();
  }
  const api = {
    samples,
    get: name => { const b = sfx[name]; if (!b) { api.want([name], true); return null; } return b; },
    want(names, front) { const jobs = []; for (const n of names) if (SFX[n]) for (let v = 0; v < SFX[n].vars; v++) jobs.push({ id: n + '#' + v, name: n, v }); add(jobs, front); },
    wantSong(state, front) { if (this.asked?.[state] && !front) return; (this.asked || (this.asked = {}))[state] = true; add(samplesFor(state).map(k => ({ id: k, sample: k })), front); },
    get progress() { return { done: done.size, total, ms: busy }; },
  };
  return api;
}

// ====================================================================== the game-facing module
const CORE = ['ui_click', 'ui_hover', 'ui_confirm', 'ui_back', 'ui_error', 'ui_open', 'ui_close', 'hit', 'crit', 'hurt', 'jump', 'dash', 'land', 'ex_s', 'ex_m', 'minion_hit', 'minion_shot', 'minion_die', 'tower_fire', 'tower_hit', 'ping', 'countdown'];
export const SFX_NAMES = Object.keys(SFX);
export const SFX_INFO = SFX;
const UI_ALIAS = { click: 'ui_click', tap: 'ui_click', select: 'ui_click', tab: 'ui_click', hover: 'ui_hover', confirm: 'ui_confirm', start: 'ui_confirm', ready: 'ui_confirm', pick: 'ui_confirm', back: 'ui_back', cancel: 'ui_back', error: 'ui_error', deny: 'ui_error', open: 'ui_open', close: 'ui_close', ping: 'ping', countdown: 'countdown', offer: 'offer', augment: 'augment' };
const E = { CAST: 0, IMPACT: 1, EXPLOSION: 2, BEAM: 3, DAMAGE: 4, HEAL: 5, STATUS: 6, DEATH: 7, RESPAWN: 8, LEVEL_UP: 9, AUGMENT: 10, JUMP: 11, LAND: 12, DASH: 13, STRUCTURE_DOWN: 14, SUNDER_WARN: 15, SUNDER_BLAST: 16, SUNDER_REBUILD: 17, EPOCH: 18, TITAN_SPAWN: 19, TITAN_SLAM: 20, TITAN_CAPTURED: 21, PICKUP: 22, WAVE: 23, SUDDEN_DEATH: 24, STREAK: 25, MATCH_START: 26, MATCH_END: 27, PING: 28 };
export { E as EVENT };

export function initAudio(SG) {
  if (SG.audio) return SG.audio;
  const nav = globalThis.navigator || {};
  const phone = /iPhone|iPod|Android.+Mobile/i.test(nav.userAgent || '') || (globalThis.matchMedia?.('(pointer: coarse)').matches && Math.min(screen.width, screen.height) < 600);
  const ios = /iP(hone|ad|od)/.test(nav.userAgent || '') || (nav.platform === 'MacIntel' && nav.maxTouchPoints > 1);
  const vol = { master: 1, music: 1, sfx: 1 };
  const bank = makeBank();
  let ctx = null, graph = null, voices = null, music = null, timer = 0, silentTag = null;
  const listener = { x: 0, y: 12, z: 0, yaw: 0 };
  const view = { state: 'attract', me: -1, team: 0, kit: -1, alive: true, epoch: 0, sudden: false, winner: 2, hp: 1, heroes: [] };
  let lastWinner = 2, heat = 0, heatAt = 0, ended = false, sunderUntil = 0, stingUntil = 0, offerWas = false, lastCount = -1;
  const now = () => performance.now() / 1000;

  // ---------- context life cycle ----------
  function create() {
    const AC = globalThis.AudioContext || globalThis.webkitAudioContext; if (!AC) return false;
    ctx = new AC({ latencyHint: 'interactive' });
    graph = buildGraph(ctx, { phone, vol });
    voices = makeVoices(graph, bank, phone ? 16 : 32);
    music = makeMusic(graph, bank.samples);
    ctx.onstatechange = () => { if (ctx && ctx.state === 'running') tick(); };
    applyState();
    if (!timer) timer = setInterval(tick, 40);
    return true;
  }
  // iOS mutes Web Audio with the ring/silent switch unless the page's audio session is "playback".
  function silentSwitchWorkaround() {
    if (nav.audioSession) { try { nav.audioSession.type = 'playback'; } catch {} return; }
    if (!ios) return;
    if (!silentTag) {
      const n = 4000, b = new DataView(new ArrayBuffer(44 + n)); const str = (o, s) => [...s].forEach((ch, i) => b.setUint8(o + i, ch.charCodeAt(0)));
      str(0, 'RIFF'); b.setUint32(4, 36 + n, true); str(8, 'WAVEfmt '); b.setUint32(16, 16, true); b.setUint16(20, 1, true); b.setUint16(22, 1, true); b.setUint32(24, 8000, true); b.setUint32(28, 8000, true); b.setUint16(32, 1, true); b.setUint16(34, 8, true); str(36, 'data'); b.setUint32(40, n, true);
      for (let i = 0; i < n; i++) b.setUint8(44 + i, 128);
      silentTag = document.createElement('audio'); silentTag.src = URL.createObjectURL(new Blob([b], { type: 'audio/wav' })); silentTag.loop = true; silentTag.setAttribute('playsinline', ''); silentTag.setAttribute('x-webkit-airplay', 'deny');
    }
    silentTag.play().catch(() => {});
  }
  let watchdog = 0;
  function unlock() {
    if (!ctx && !create()) return;
    silentSwitchWorkaround();
    if (ctx.state !== 'running') {
      ctx.resume().catch(() => {});
      const s = ctx.createBufferSource(); s.buffer = ctx.createBuffer(1, 1, ctx.sampleRate); s.connect(ctx.destination); s.start(0);
    }
    // A "running" context whose clock is frozen (iOS after a call or long background) is rebuilt.
    clearTimeout(watchdog);
    const at = ctx.currentTime, was = ctx;
    watchdog = setTimeout(() => { if (ctx === was && ctx.state === 'running' && ctx.currentTime === at && !document.hidden) { ctx.close().catch(() => {}); ctx = null; create(); ctx.resume().catch(() => {}); } }, 600);
  }
  for (const ev of ['pointerdown', 'pointerup', 'touchend', 'mousedown', 'keydown', 'click']) addEventListener(ev, () => { if (!ctx || ctx.state !== 'running') unlock(); }, { capture: true, passive: true });
  document.addEventListener('visibilitychange', () => {
    if (!ctx) return;
    if (document.hidden) { ctx.suspend().catch(() => {}); silentTag?.pause(); } else unlock();
  });
  addEventListener('pageshow', () => { if (ctx && !document.hidden) unlock(); });
  addEventListener('focus', () => { if (ctx && ctx.state !== 'running' && !document.hidden) unlock(); });

  // ---------- pre-render order: feedback, then menu music, then the rest ----------
  const startup = [() => bank.want(CORE), () => bank.wantSong('menu'), () => bank.want(SFX_NAMES.filter(n => !/^h\d/.test(n))), () => bank.wantSong('genesis'),
    () => bank.want(SFX_NAMES.filter(n => /^h\d/.test(n))), () => bank.wantSong('fracture'), () => bank.wantSong('inferno'), () => bank.wantSong('ascension')];
  const queueNext = () => { startup.shift()?.(); if (startup.length) setTimeout(queueNext, 30); };
  setTimeout(queueNext, 0);

  // ---------- spatial ----------
  function spatial(x, y, z, o = {}) {
    const dx = x - listener.x, dy = y - listener.y, dz = z - listener.z, d = Math.hypot(dx, dy, dz);
    const reach = o.reach ?? 1;                                   // large sounds carry further
    const over = Math.max(0, d - 9 * reach) / (16 * reach);
    const gain = 1 / (1 + Math.pow(over, 1.7));
    const side = (-Math.sin(listener.yaw) * dx + Math.cos(listener.yaw) * dz) / Math.max(d, 5);
    const front = (Math.cos(listener.yaw) * dx + Math.sin(listener.yaw) * dz) / Math.max(d, 5);
    const lp = Math.max(1200, 18000 / (1 + Math.pow(d / (30 * reach), 2))) * (front < -.3 ? .65 : 1);
    return { gain, pan: side * .85, lp, d };
  }
  function at(name, x, y, z, o = {}) {
    if (!voices || ctx.state !== 'running') return;
    const sp = spatial(x, y, z, o);
    if (sp.gain < .04) return;
    const s = SFX[name]; if (!s) return;
    voices.play(name, { ...o, gain: (o.gain ?? 1) * sp.gain, pan: sp.pan, lp: sp.lp, prio: (o.prio ?? s.prio) + (o.local ? 3 : 0) - Math.min(3, sp.d / 18), send: s.send * (1 + Math.min(1.5, sp.d / 30)), duck: s.duck * sp.gain });
  }
  const flat = (name, o = {}) => { if (voices && ctx.state === 'running') voices.play(name, o); };

  // ---------- music direction ----------
  function addHeat(v) { heat = Math.min(1.3, heat * Math.pow(.5, (now() - heatAt) / 5) + v); heatAt = now(); }
  function applyState() {
    if (!music || now() < stingUntil) return;
    const epochSong = EPOCH_SONG[view.epoch] || 'genesis';
    if (view.state === 'playing') {
      music.setQuiet(view.alive ? 1 : .65);
      if (now() >= sunderUntil) { music.set(epochSong, { fill: true }); music.muffle(view.alive ? 18000 : 1400); }
      music.setTempo(view.sudden ? 1.16 : 1);
    } else if (view.state === 'ended') {
      music.setQuiet(.55); music.setIntensity(0); music.set('menu'); music.setTempo(1); music.muffle(18000);
    } else { music.setQuiet(.6); music.setIntensity(0); music.set('menu'); music.setTempo(1); music.muffle(18000); }
  }
  function tick() {
    if (!ctx || ctx.state !== 'running') return;
    if (view.state === 'playing') {
      const h = heat * Math.pow(.5, (now() - heatAt) / 5);
      music.setIntensity(clamp(.12 + h * .85 + (view.sudden ? .25 : 0), 0, 1));
    }
    applyState();
    music.pump(ctx.currentTime + .22);
  }
  function matchOver(winner) {
    if (ended || view.state === 'attract') return; ended = true;
    if (view.me < 0 || winner > 1) return;
    stingUntil = now() + 4.8; music?.stop();
    flat(winner === view.team ? 'victory' : 'defeat', { duck: 1 });
  }

  // ---------- game events ----------
  const rad = r => r < 2 ? ['ex_s', clamp(r / 1.4, .7, 1.1)] : r < 4 ? ['ex_m', clamp(1.25 - (r - 2) * .14, .9, 1.25)] : r < 6.5 ? ['ex_l', clamp(1.2 - (r - 4) * .1, .9, 1.2)] : ['ex_xl', clamp(1.15 - (r - 6.5) * .08, .85, 1.15)];
  const heroKey = (kit, slot, part) => kit < 10 && slot < 5 ? `h${kit}_${slot}${part}` : null;
  function onEvent(type, kit, slot, sub, team, src, dst, x, y, z, value) {
    if (view.state === 'attract') return;
    const me = view.me, mine = me >= 0 && src === me, onMe = me >= 0 && dst === me, local = mine || onMe;
    const near = Math.hypot(x - listener.x, z - listener.z) < 26;
    const srcStruct = src >= 200 && src < 206, srcMinion = src >= 100 && src < 156, srcTitan = src === 220;
    switch (type) {
      case E.CAST: {
        const k = heroKey(kit, slot, 'c');
        if (k) at(k, x, y, z, { local: mine, key: k + ':' + src, reach: slot === 4 ? 3 : 1 });
        else if (slot === 5) at('dash', x, y, z, { local: mine, key: 'dash:' + src });
        else if (srcStruct) at('tower_fire', x, y, z, { reach: 1.4 });
        else if (srcTitan) at('titan_slam', x, y, z, { gain: .5, rate: 1.3 });
        else if (srcMinion) at('minion_shot', x, y, z);
        else if (src >= 230) at('h8_3h', x, y, z);
        if (near && k) addHeat(slot === 4 ? .35 : slot ? .1 : .035);
        break;
      }
      case E.IMPACT: {
        const k = heroKey(kit, slot, 'h');
        if (k) at(k, x, y, z, { local, key: k + ':' + src, reach: slot === 4 ? 3 : 1 });
        else if (srcStruct || (kit === 255 && slot === 2)) at('tower_hit', x, y, z, { local, reach: 1.3 });
        else if (srcTitan || (kit === 255 && slot === 3)) at('ex_m', x, y, z);
        else if (kit === 255 && slot === 1) at('ex_s', x, y, z);
        else if (kit === 255 && slot === 4) at('h8_3h', x, y, z);
        else at('minion_hit', x, y, z, { local });
        if (dst === 0xFFFF && value >= 1) at('crumble', x, y, z, { gain: clamp(value / 4, .3, 1) });
        break;
      }
      case E.BEAM: {
        const k = heroKey(kit, slot, 'c');
        if (k) at(k, x, y, z, { local: mine, key: k + ':' + src, reach: 1.6 });
        else if (srcStruct) at('tower_fire', x, y, z, { reach: 1.4 });
        else at('minion_shot', x, y, z);
        break;
      }
      case E.EXPLOSION: {
        const r = value || 1.5, [name, rate] = rad(r), reach = 1 + r / 3;
        const k = heroKey(kit, slot, 'h');
        at(name, x, y, z, { local, reach, rate, gain: k ? .72 : 1 });
        if (k && slot > 0) at(k, x, y, z, { local, key: k + ':' + src, reach, gain: .9 });
        if (r >= 2.5) at('crumble', x, y, z, { reach, gain: clamp(r / 6, .45, 1.1) });
        if (r >= 4) at('collapse', x, y, z, { reach, gain: .85 });
        if (near) addHeat(.04 + r * .02);
        break;
      }
      case E.DAMAGE: {
        if (onMe) { flat('hurt', { gain: clamp(.45 + value / 220, .45, 1.15), prio: 12 }); addHeat(.09); }
        else if (mine) {
          if (dst < 10) { flat(sub === 1 ? 'crit' : 'hit', { prio: 11 }); addHeat(.08); }
          else { at(dst >= 100 && dst < 156 ? 'minion_hit' : 'hit', x, y, z, { local: true }); if (sub === 1) flat('crit', { gain: .7 }); addHeat(.02); }
        } else if (srcMinion || (dst >= 100 && dst < 156)) { if (near) at('minion_hit', x, y, z); }
        break;
      }
      case E.HEAL: if (onMe && value >= 8) flat('heal', { gain: clamp(.5 + value / 200, .5, 1) }); else if (mine && value >= 20) flat('heal', { gain: .45 }); break;
      case E.STATUS: if (onMe && (sub === 1 || sub === 2)) flat('stun', { gain: sub === 1 ? 1 : .6 }); break;
      case E.DEATH: {
        const ring = sub === 1;
        if (dst < 10) {
          if (ring) at('ringout', x, onMe || mine ? listener.y : y, z, { local, reach: 3 });
          if (onMe) flat('death', { prio: 14 });
          else { if (!ring) at('minion_die', x, y, z, { rate: .6, gain: 1.8, prio: 6 }); if (mine) flat('kill', { prio: 12 }); }
          if (near) addHeat(.25);
        } else if (dst >= 100 && dst < 156) at('minion_die', x, y, z, { local: mine });
        else if (dst === 220) at('titan_roar', x, y, z, { rate: .75, reach: 6 });
        else if (dst >= 230) at('ex_s', x, y, z);
        break;
      }
      case E.RESPAWN: if (onMe) flat('respawn'); else if (dst < 10) at('respawn', x, y, z, { gain: .5, prio: 3 }); break;
      case E.LEVEL_UP: if (onMe) flat('level_up'); break;
      case E.AUGMENT: if (onMe) flat('augment'); break;
      case E.JUMP: at('jump', x, y, z, { local: mine, gain: mine ? 1 : .6, prio: mine ? 6 : 2 }); break;
      case E.LAND: if (value > 3 || mine) at('land', x, y, z, { local: mine, gain: clamp(value / 14, .3, 1.5), rate: value > 14 ? .75 : 1 }); break;
      case E.DASH: at('dash', x, y, z, { local: mine, key: 'dash:' + src }); break;
      case E.STRUCTURE_DOWN: at('structure_down', x, y, z, { reach: 8, prio: 13 }); addHeat(.5); break;
      case E.SUNDER_WARN: sunderUntil = now() + 6.5; flat('sunder_warn'); music?.muffle(700, .8); music?.riser(); break;
      case E.SUNDER_BLAST: sunderUntil = now() + 3.5; flat('sunder_blast'); music?.muffle(300, .1); music?.set(EPOCH_SONG[sub] || 'genesis'); break;
      case E.SUNDER_REBUILD: sunderUntil = 0; view.epoch = sub < 4 ? sub : view.epoch; flat('rebuild'); music?.muffle(18000, 1.4); applyState(); break;
      case E.EPOCH: if (sub < 4) { view.epoch = sub; sunderUntil = 0; applyState(); } break;
      case E.TITAN_SPAWN: at('titan_roar', x, y, z, { reach: 10, prio: 13 }); addHeat(.4); break;
      case E.TITAN_SLAM: at('titan_slam', x, y, z, { reach: 3 }); if (near) addHeat(.2); break;
      case E.TITAN_CAPTURED: flat('titan_roar', { rate: 1.12, gain: .8 }); flat('match_start', { gain: .6 }); break;
      case E.PICKUP: if (local) flat('pickup'); else at('pickup', x, y, z, { gain: .6 }); break;
      case E.WAVE: flat('wave'); break;
      case E.SUDDEN_DEATH: view.sudden = true; flat('sudden_death'); break;
      case E.STREAK: {
        const n = Math.round(value || sub); const who = src !== 0xFFFF && src < 10 ? src : dst;
        if (n >= 2) flat('streak' + clamp(n, 2, 5), { gain: who === me ? 1 : .5 });
        break;
      }
      case E.MATCH_START: ended = false; view.sudden = false; heat = 0; flat('match_start'); break;
      case E.MATCH_END: matchOver(team); break;
      case E.PING: if (team === view.team || team > 1) at('ping', x, y, z, { reach: 8, local: true }); break;
    }
  }
  function onHud(h) {
    if (!h) return;
    view.epoch = h.epoch ?? view.epoch; view.sudden = !!h.suddenDeath;
    const me = h.me;
    if (me) {
      if (me.kit !== view.kit && me.kit < 10) { view.kit = me.kit; const own = []; for (let s = 0; s < 5; s++) own.push(`h${me.kit}_${s}c`, `h${me.kit}_${s}h`); bank.want(own, true); }
      view.me = me.i; view.team = me.team; view.alive = !!me.alive; view.hp = me.hp / Math.max(1, me.maxHp);
      if (me.offer && !offerWas) flat('offer'); offerWas = !!me.offer;
      const left = !me.alive && me.respawn > 0 ? Math.ceil(me.respawn) : -1;
      if (left !== lastCount && left > 0 && left <= 3 && view.state === 'playing') flat('countdown');
      lastCount = left;
    } else view.me = -1;
    if (h.phase === 2 && view.state === 'playing') matchOver(h.winner);
    if (view.state === 'playing') bank.wantSong(EPOCH_SONG[Math.min(3, view.epoch + 1)], false);
  }
  function onState(name) {
    view.state = name;
    if (name === 'ended') matchOver(lastWinner);
    else { ended = false; stingUntil = 0; lastWinner = 2; heat = 0; view.sudden = false; view.epoch = 0; view.alive = true; sunderUntil = 0; offerWas = false; }
    if (name === 'attract') { view.me = -1; view.kit = -1; voices?.stopAll(); }
    if (name === 'playing') { bank.wantSong('genesis', true); music?.stop(); }
    applyState();
  }

  // ---------- wrap the bridge callbacks, also if another script assigns them later ----------
  let depth = 0;
  function hook(key, mine) {
    const wrap = fn => function (...args) {
      if (depth === 0) { try { mine(...args); } catch (e) { console.warn('audio:', key, e); } }
      depth++;
      try { return fn?.apply(this, args); } finally { depth--; }
    };
    let current = wrap(SG[key]);
    Object.defineProperty(SG, key, { configurable: true, enumerable: true, get: () => current, set: fn => { current = wrap(fn); } });
  }
  hook('event', onEvent);
  hook('listener', (x, y, z, yaw) => { listener.x = x; listener.y = y; listener.z = z; listener.yaw = yaw; });
  hook('hud', h => { if (h && h.winner !== undefined) lastWinner = h.winner; onHud(h); });
  hook('state', onState);

  const api = {
    setVolume(kind, v) {
      if (!(kind in vol)) return; vol[kind] = clamp(+v || 0, 0, 1);
      if (!graph) return;
      const node = kind === 'master' ? graph.master : kind === 'sfx' ? graph.sfx : graph.musicVol, base = kind === 'master' ? .9 : kind === 'sfx' ? .85 : MUSIC_LEVEL;
      node.gain.setTargetAtTime(vol[kind] * base, ctx.currentTime, .02);
      if (kind !== 'master') (kind === 'sfx' ? graph.sfxSend : graph.musicSend).gain.setTargetAtTime(vol[kind], ctx.currentTime, .02);
    },
    unlock,
    ui(name) { const n = UI_ALIAS[name] || (SFX[name] ? name : 'ui_click'); flat(n, { prio: 12 }); },
    /** Diagnostics for the lab and tests. */
    debug: () => ({ context: ctx?.state ?? 'none', voices: voices?.count ?? 0, song: music?.state ?? null, pending: music?.pending ?? null, intensity: music?.intensity ?? 0, render: bank.progress, epoch: view.epoch, state: view.state, phone }),
  };
  SG.audio = api;
  if (nav.userActivation?.hasBeenActive) unlock();
  return api;
}

// ====================================================================== offline rendering for tests
/** Render `seconds` of one music state through the real mix graph. */
export async function renderMusic(state, seconds = 30, { intensity = .8, tempo = 1 } = {}) {
  const ctx = new OAC(2, Math.ceil(seconds * 44100), 44100), samples = new Map();
  for (const k of samplesFor(state)) samples.set(k, await renderSample(k));
  const graph = buildGraph(ctx), music = makeMusic(graph, samples);
  music.setTempo(tempo); music.setIntensity(intensity, true); music.set(state);
  if (state === 'menu') music.setQuiet(.6);
  music.pump(seconds);
  return ctx.startRendering();
}
/** Render scripted calls [[time, name, opts]] (and optionally music) through the real mix graph. */
export async function renderScene(script, seconds, { music: state = null, intensity = .8, maxVoices = 32 } = {}) {
  const ctx = new OAC(2, Math.ceil(seconds * 44100), 44100), cache = {}, samples = new Map();
  for (const [, name] of script) if (!cache[name]) { cache[name] = []; for (let v = 0; v < SFX[name].vars; v++) cache[name].push(await renderSfx(name, v)); }
  const graph = buildGraph(ctx), voices = makeVoices(graph, { get: n => cache[n] }, maxVoices);
  if (state) { for (const k of samplesFor(state)) samples.set(k, await renderSample(k)); const m = makeMusic(graph, samples); m.setIntensity(intensity, true); m.set(state); m.pump(seconds); }
  let played = 0;
  for (const [t, name, o] of [...script].sort((a, b) => a[0] - b[0])) if (voices.play(name, { ...o, when: t })) played++;
  const buffer = await ctx.startRendering();
  buffer.played = played;
  return buffer;
}
export const lab = { renderSfx, renderMusic, renderScene, SFX_NAMES, SFX_INFO, MUSIC_STATES, HERO_NAMES, EVENT: E, makeBank };
