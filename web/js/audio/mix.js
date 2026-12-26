// The mix: five effect buses that duck each other, an outdoor convolution, gentle glue, one safety limiter.
//   player, threat, world, other, ui -> duck -> glue -> sfx volume -> master -> limiter -> out          blast skips the ducking
import { db, mulberry } from './synth.js';
export const MUSIC_LEVEL = .64;
const TRIM = db(2);

/** Outdoor impulse: no early room, diffuse slaps off distant rock, then a dark uneven tail. */
function outdoors(ctx, seconds) {
  const sr = ctx.sampleRate, n = Math.floor(sr * seconds), buf = ctx.createBuffer(2, n, sr);
  for (let ch = 0; ch < 2; ch++) {
    const d = buf.getChannelData(ch), r = mulberry(91 + ch * 17); let lp = 0, lp2 = 0;
    // Running products instead of exp() per sample: this runs on the main thread at the first click.
    const slaps = [.031, .058, .097, .149, .214, .31, .43].map((t, i) => ({ from: Math.round(sr * t * (1 + (r() - .5) * .14)), v: .45 / (1 + i * .55), k: Math.exp(-1 / (sr * (.004 + i * .007))) }));
    const tailK = Math.exp(-5.78 / seconds / sr), dampK = Math.exp(-2.1 / sr), rise = sr * .05, out = sr * .1; let tail = .11, damp = .5;
    for (let i = 0; i < n; i++) {
      const a = damp + .02; let g = i < rise ? tail * i / rise : tail; tail *= tailK; damp *= dampK;
      for (let j = 0; j < 7; j++) { const q = slaps[j]; if (i >= q.from && q.v > 1e-4) { g += q.v; q.v *= q.k; } }
      lp += ((r() * 2 - 1) - lp) * a; lp2 += (lp - lp2) * (a > .625 ? 1 : a * 1.6); d[i] = n - i < out ? lp2 * g * (n - i) / out : lp2 * g;
    }
  }
  let e = 0; for (const v of buf.getChannelData(0)) e += v * v; const k = .9 / Math.sqrt(e); for (let ch = 0; ch < 2; ch++) { const d = buf.getChannelData(ch); for (let i = 0; i < n; i++) d[i] *= k; }
  return buf;
}
function ceiling() {                                       // transparent below .8, never above .97
  const c = new Float32Array(4097), T = .8, C = .97; for (let i = 0; i < 4097; i++) { const x = (i / 2048 - 1) * 2, a = Math.abs(x), y = a < T ? a : T + (C - T) * Math.tanh((a - T) / (C - T)); c[i] = Math.sign(x) * y; } return c;
}
export function buildGraph(ctx, { phone = false, vol = { master: 1, music: 1, sfx: 1 } } = {}) {
  const g = (v, to) => { const n = ctx.createGain(); n.gain.value = v; if (to) n.connect(to); return n; };
  const comp = (o, to) => { const c = ctx.createDynamicsCompressor(); for (const k in o) c[k].value = o[k]; c.connect(to); return c; };
  const clip = ctx.createWaveShaper(); clip.curve = ceiling(); clip.connect(ctx.destination);
  const limiter = comp({ threshold: -4, knee: 2, ratio: 20, attack: .002, release: .12 }, g(db(-2.2) * .5, clip));   // -2.2 dB cancels its make-up gain; .5 matches the shaper's +-2 input range
  const master = g(vol.master, limiter), sfx = g(vol.sfx * TRIM, master);
  // Tone after the glue: a little presence so attacks read; phone speakers get their weight from 300-600 Hz instead of sub they cannot play.
  const eq = (type, f, gain, to) => { const n = ctx.createBiquadFilter(); n.type = type; n.frequency.value = f; n.gain.value = gain; n.Q.value = .7; n.connect(to); return n; };
  const shine = eq('highshelf', 2600, phone ? 4.5 : 3.5, phone ? eq('lowshelf', 110, -5, eq('peaking', 430, 3, sfx)) : sfx);
  const glue = comp({ threshold: -17, knee: 14, ratio: 1.7, attack: .025, release: .28 }, g(db(-3.6), shine));
  const verb = ctx.createConvolver(); verb.normalize = false; verb.buffer = outdoors(ctx, phone ? 1.2 : 2.3); const send = g(1, verb); verb.connect(g(.55, glue));
  const all = g(1, glue), others = g(1, all), bus = { blast: g(1, glue), player: g(1, all), threat: g(1, all), world: g(1, others), other: g(1, others), ui: g(1, sfx) };
  const musicVol = g(vol.music * MUSIC_LEVEL, master), duck = g(1, musicVol), stateGain = g(1, duck), tone = ctx.createBiquadFilter(); tone.type = 'lowpass'; tone.frequency.value = 16000; tone.Q.value = .4;
  const low = ctx.createBiquadFilter(); low.type = 'highpass'; low.frequency.value = 34; low.Q.value = .6; tone.connect(low); low.connect(stateGain);
  let musicSend = null; if (!phone) { const mv = ctx.createConvolver(); mv.normalize = false; mv.buffer = verb.buffer; mv.connect(g(.5, tone)); musicSend = g(1, mv); }

  // Ducking: a request only ever deepens the current dip; release is slow enough that tails bloom instead of pumping.
  const dips = {}; const paths = { others: others.gain, all: all.gain, music: duck.gain };
  function dip(which, amount, t, hold) {
    const s = dips[which] || (dips[which] = { until: 0, depth: 0 }); if (t < s.until && amount >= s.depth) { if (amount - s.depth < 1.5) s.until = Math.max(s.until, t + hold); return; }
    s.depth = amount; s.until = t + hold; const p = paths[which]; if (p.cancelAndHoldAtTime) p.cancelAndHoldAtTime(t); else { p.cancelScheduledValues(t); p.setValueAtTime(p.value, t); }
    p.setTargetAtTime(db(amount), t, which === 'music' ? .04 : .012); p.setTargetAtTime(1, t + hold, which === 'all' ? .22 : which === 'others' ? .32 : .6);
  }
  return { ctx, master, sfx, bus, send, musicVol, musicSend, duck, stateGain, tone, limiter, glue, dip, trim: TRIM };
}
