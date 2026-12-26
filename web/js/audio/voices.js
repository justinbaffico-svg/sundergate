// Decides whether a sound may start. Hard budgets: total voices, per category, new shots per quarter second.
import { SFX } from './sounds.js';
import { clamp, db } from './synth.js';
/** Most voices of one category at once, desktop / phone. A better one steals the oldest or quietest. */
const CAPS = { ex_s: [2, 1], ex_m: [2, 1], ex_l: [2, 1], debris: [3, 2], basic: [2, 1], ability: [2, 2], ult: [2, 2], impact: [2, 2], other: [3, 2], other_basic: [2, 1], minion: [1, 1], tower: [2, 1], threat: [2, 2], alarm: [1, 1], hit: [1, 1], hurt: [2, 1], heart: [1, 1], move: [1, 1], reward: [2, 1], soft: [1, 1], flow: [1, 1], epic: [2, 2], loop: [3, 2], bed: [2, 1], ui: [1, 1], misc: [2, 1] };
export const LIMITS = { voices: [14, 9], starts: [4, 6], window: .25 };
const CRITICAL = 90, MINE = 60;                            // New sounds per quarter second: 4 for the crowd, 2 more kept free for what I do and what hits me; key cues always start.

export function makeVoices(graph, bank, phone = false, trace = null) {
  const ctx = graph.ctx, tier = phone ? 1 : 0, max = LIMITS.voices[tier], live = [], last = {}, lastBuf = new Map(); let starts = [];
  const say = (what, name, t, extra) => { const f = api.trace; if (f) f({ what, name, t, ...extra }); };
  const prune = t => { for (let i = live.length - 1; i >= 0; i--) if (live[i].end <= t) live.splice(i, 1); };
  function fade(v, t, d) {
    const p = v.gain.gain; try { if (p.cancelAndHoldAtTime) p.cancelAndHoldAtTime(t); else { p.cancelScheduledValues(t); p.setValueAtTime(v.level, t); } p.setTargetAtTime(0, t, d / 4); v.src.stop(t + d * 1.3); } catch {}
    v.end = t + d; v.dying = true;
  }
  const drop = (v, t, d = .05) => { fade(v, t, d); live.splice(live.indexOf(v), 1); };
  // How much a voice still matters: priority, minus age (a tail is easier to steal than an attack).
  const worth = (v, t) => v.prio - Math.min(28, (t - v.start) * (v.loop ? 0 : 22)) + v.dB * .3;

  /** o: {bus, dB, pan, rate, prio, lp, send, key, cat, gap, when} -> voice or null. */
  function play(name, o = {}) {
    const s = SFX[name]; if (!s) return null; const t = o.when ?? ctx.currentTime, key = o.key || name, prio = o.prio ?? s.pr, cat = o.cat || s.cat;
    const no = why => { say('drop', name, t, { why, prio }); return null; };
    if (last[key] !== undefined && t >= last[key] && t - last[key] < (o.gap ?? s.gap)) return no('gap');
    const bufs = bank.get(name); if (!bufs) return no('not rendered');
    prune(t); const dB = s.db + (o.dB ?? 0); if (dB < -44) return no('inaudible');
    starts = starts.filter(x => t - x < LIMITS.window); if (starts.length >= LIMITS.starts[prio >= MINE ? 1 : 0] && prio < CRITICAL) return no('busy');
    // In the first moments of several strong sounds a weak one would only blur them.
    if (prio < 46) { let strong = 0; for (const v of live) if (v.prio >= 60 && !v.loop && t - v.start < .3) strong++; if (strong >= 3) return no('masked'); }
    const cap = (CAPS[cat] || CAPS.misc)[tier], same = live.filter(v => v.cat === cat);
    if (same.length >= cap) { let low = same[0]; for (const v of same) if (worth(v, t) < worth(low, t)) low = v; if (worth(low, t) > prio + dB * .3 + 1) return no('category'); drop(low, t); }
    if (live.length >= max) { let low = live[0]; for (const v of live) if (worth(v, t) < worth(low, t)) low = v; if (worth(low, t) > prio + dB * .3) return no('voices'); drop(low, t); }
    // Never the same take twice within 80 ms.
    let pick = (Math.random() * bufs.length) | 0; for (let i = 0; i < bufs.length && t - (lastBuf.get(bufs[pick]) ?? -9) < .08; i++) pick = (pick + 1) % bufs.length; if (t - (lastBuf.get(bufs[pick]) ?? -9) < .08) return no('same take');
    const buf = bufs[pick], steady = prio >= 97 || s.loop || cat === 'ui'; lastBuf.set(buf, t); last[key] = t; starts.push(t);
    const rate = (o.rate ?? 1) * (steady ? 1 : .94 + Math.random() * .12), level = db(dB + (steady ? 0 : (Math.random() - .5) * 2.4)) * 2;
    const src = ctx.createBufferSource(), gain = ctx.createGain(); src.buffer = buf; src.playbackRate.value = rate; src.loop = !!s.loop; gain.gain.value = level; if (s.loop) { gain.gain.setValueAtTime(0, t); gain.gain.linearRampToValueAtTime(level, t + (o.attack ?? .07)); }
    let head = gain, tail = gain; if (o.lp && o.lp < 13000) { const f = ctx.createBiquadFilter(); f.type = 'lowpass'; f.Q.value = .5; f.frequency.value = o.lp; f.connect(gain); head = f; } src.connect(head);
    let pan = null; if (ctx.createStereoPanner && (o.pan || s.loop)) { pan = ctx.createStereoPanner(); pan.pan.value = clamp(o.pan || 0, -1, 1); gain.connect(pan); tail = pan; }
    tail.connect(graph.bus[o.bus || 'world']); const wet = o.send ?? s.send; if (wet > 0) { const sg = ctx.createGain(); sg.gain.value = wet; tail.connect(sg); sg.connect(graph.send); }
    if (s.loop) src.start(t, Math.random() * buf.duration * .5); else src.start(t);
    const v = { name, key, cat, src, gain, pan, level, dB, prio, start: t, loop: !!s.loop, end: s.loop ? Infinity : t + buf.duration / rate, bus: o.bus || 'world' };
    live.push(v); src.onended = () => { const i = live.indexOf(v); if (i >= 0 && !ctx.startRendering) live.splice(i, 1); tail.disconnect(); };
    if (s.duck) { const near = clamp(1 + (o.dB ?? 0) / 18, 0, 1); for (const w of ['others', 'all', 'music']) if (s.duck[w]) graph.dip(w, s.duck[w] * near, t, s.duck.hold); }
    say('play', name, t, { prio, dB, bus: v.bus, cat, dur: v.end - t, loop: v.loop, live: live.length }); return v;
  }

  // ---------- held sounds: refresh with hold(), they stop by themselves when nobody does ----------
  const held = new Map();
  function hold(key, name, ttl, o = {}) {
    const t = ctx.currentTime; let h = held.get(key);
    if (h && !live.includes(h.v)) { held.delete(key); h = null; }
    if (!h) { const v = play(name, { ...o, key, loop: true }); if (!v) return null; h = { v }; held.set(key, h); }
    else { const lv = db(SFX[name].db + (o.dB ?? 0)) * 2; if (Math.abs(lv - h.v.level) > .004) { h.v.gain.gain.setTargetAtTime(lv, t, .08); h.v.level = lv; h.v.dB = SFX[name].db + (o.dB ?? 0); } if (h.v.pan) h.v.pan.pan.setTargetAtTime(clamp(o.pan || 0, -1, 1), t, .08); }
    h.until = Math.max(h.until ?? 0, t + ttl); return h.v;
  }
  function release(key, d = .28) { const h = held.get(key); if (!h) return; held.delete(key); if (live.includes(h.v)) { say('stop', h.v.name, ctx.currentTime, {}); drop(h.v, ctx.currentTime, d); } }
  const api = {
    trace, play, hold, release, tick() { const t = ctx.currentTime; for (const [k, h] of held) if (t >= h.until) release(k); },
    now: () => ctx.currentTime,
    get count() { prune(ctx.currentTime); return live.length; }, get list() { return live.map(v => v.name); }, max,
    stopAll() { held.clear(); for (const v of live) fade(v, ctx.currentTime, .15); live.length = 0; },
  };
  return api;
}
