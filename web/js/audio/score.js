// The score: low strings, brass swells, war drums, worked metal, drones. It sits under the fight and leaves holes in it.
// Sequenced live from pre-rendered notes; intensity 0..1 follows the combat, one piece per epoch plus the menu.
import { cuts, renderDry, clamp } from './synth.js';
const NOTE = { C: 0, D: 2, E: 4, F: 5, G: 7, A: 9, B: 11 };
const pcOf = s => (NOTE[s[0]] + (s[1] === '#' ? 1 : s[1] === 'b' ? 11 : 0)) % 12;
const mtof = m => 440 * Math.pow(2, (m - 69) / 12);

// Pitched instruments: recorded roots [cut, midi], shaped once, transposed by playback rate.
const low = (k, f, d, g, lp) => { for (const det of [-6, 5]) { const o = k.c.createOscillator(), a = k.c.createGain(), fl = k.c.createBiquadFilter(); o.type = 'sawtooth'; o.frequency.value = f; o.detune.value = det; fl.type = 'lowpass'; fl.frequency.value = lp; a.gain.setValueAtTime(0, 0); a.gain.linearRampToValueAtTime(g, d * .2); a.gain.setValueAtTime(g, d * .7); a.gain.linearRampToValueAtTime(0, d); o.connect(fl); fl.connect(a); a.connect(k.out); o.start(0); o.stop(d); } };
const INST = {
  strings: { roots: [['cbE1', 28], ['cbAs1', 34], ['cbD2', 38], ['vcG2', 43], ['vcD3', 50], ['vcA3', 57]], dur: 4.6, attack: .5, release: 1.1, gen: (k, cut, f) => { if (cuts.has(cut)) k.s(cut, 0, { g: .8, r: 1, lp: 3200 }); else low(k, f, 4.5, .3, f * 6); } },
  trem: { roots: [['trE1', 28], ['trC2', 36]], dur: 3.4, attack: .7, release: .9, gen: (k, cut, f) => { if (cuts.has(cut)) k.s(cut, 0, { g: .8, lp: 1300 }); else { low(k, f, 3.3, .3, f * 5); k.n(0, { d: 3.3, a: .5, h: 2, g: .15, col: 'brown', lp: 500, am: 9, amd: 1 }); } } },
  pulse: { roots: [['spC2', 36], ['spG2', 43]], dur: .75, attack: .003, release: .12, gen: (k, cut, f) => { if (cuts.has(cut)) { k.s(cut, 0, { g: .8, d: .5, lp: 1800, drive: 1.6 }); k.sub(0, { f, to: f * .98, d: .3, g: .35 }); } else { low(k, f, .5, .4, f * 7); k.sub(0, { f, to: f * .98, d: .3, g: .4 }); } } },
  brass: { roots: [['tuAs1', 34], ['tuDs2', 39], ['tbAs2', 46], ['hnD3', 50], ['tbF3', 53]], dur: 2.8, attack: .9, release: .8, gen: (k, cut, f) => { if (cuts.has(cut)) { k.s(cut, 0, { g: .8, lp: 600, lpTo: 3400, drive: 2 }); } else low(k, f, 2.6, .35, f * 8); } },
};
// Unpitched: war drums and worked metal.
const DRUMS = {
  war: [2.2, k => { k.s('drum1', 0, { g: .9, r: .74 }); k.s('drum3', 0, { g: .5, r: .8 }); k.sub(0, { f: 56, to: 40, d: .6, g: .8 }); }], war2: [.9, k => { k.s('drum2', 0, { g: .8, r: .85 }); k.s('drum5', 0, { g: .5, r: .8 }); }], skin: [.5, k => { k.s('drum4', 0, { g: .8, r: .9, lp: 1400 }); }],
  iron: [1.2, k => { k.s('clang2', 0, { g: .8, r: .62, lp: 2600 }); k.s('brake1', 0, { g: .18, r: .42, lp: 1800 }); }], gate: [1.4, k => { k.s('gate2', 0, { g: .8, r: .5, lp: 1600 }); }], bowed: [4, k => { k.s('bowed', 0, { g: .6, r: .5, a: 1.2, lp: 900 }); k.s('bowed', .6, { g: .4, r: .37, a: 1.4, d: 3.2, lp: 700 }); }], scrape: [2.6, k => { k.s('scrape', 0, { g: .7, r: .6, a: .02, lp: 2200 }); }],
  groan: [3.6, k => { k.s('moan1', 0, { g: .8, r: .72, a: .3 }); }], breath: [2.6, k => { k.s('breath1', 0, { g: .8, r: .7, a: .5, lp: 900 }); }], swell: [3.0, k => { k.s('swell', 0, { g: .7, r: .85, d: 2.8, a: 1, lp: 1800 }); }], roll: [3.3, k => { k.s('timp', 0, { g: .7, r: .72, a: 1.6, lp: 700 }); k.n(0, { d: 3.2, a: 2, g: .3, col: 'brown', lp: 200 }); }], heart: [.8, k => { k.s('drum3', 0, { g: .8, r: .6, lp: 260 }); k.s('drum3', .24, { g: .5, r: .55, lp: 220 }); }], didge: [3.8, k => { k.s('didge', 0, { g: .7, r: .74, a: 1, lp: 420 }); }], ice: [3.6, k => { k.s('ice', 0, { g: .7, r: .56, a: .9, lp: 1100 }); }],
};
const MIX = { strings: .8, trem: .55, pulse: .62, brass: .72, war: 1, war2: .7, skin: .4, iron: .34, gate: .5, bowed: .16, scrape: .22, groan: .5, breath: .4, swell: .3, roll: .55, heart: .8, didge: .42, ice: .16 };

// Each piece: tempo, 16 steps a bar, a slow root progression (one root per two bars) and parts by intensity I.
// e(inst, step, midi, steps long, vel, pan), d(drum, step, vel, pan). Harmony is a root, a fifth and at most one dark third.
const at = (pc, lo) => lo + ((pc - lo) % 12 + 12) % 12;
const hits = (d, name, pat, vel, pan = 0) => { for (let i = 0; i < pat.length; i++) { const c = pat[i]; if (c !== '.') d(name, i, c === 'X' ? vel : c === 'x' ? vel * .65 : vel * .35, pan); } };
const SONGS = {
  menu: { bpm: 50, gain: 1.2, roots: ['D', 'D', 'Bb', 'C', 'D', 'G', 'Bb', 'A'], parts({ e, d, pc, bar }) {
    const two = bar % 2 === 0; if (two) { e('strings', 0, at(pc, 28), 30, .5, -.15); e('strings', 4, at(pc + 7, 38), 26, .3, .3); if (bar % 8 >= 4) e('strings', 8, at(pc, 50), 22, .2, -.35); }
    if (bar % 8 === 3) d('groan', 0, .4); if (bar % 8 === 5) d('bowed', 4, .5, .4); if (bar % 4 === 0) d('war', 0, .42); if (bar % 8 === 7) { d('war', 8, .3); d('breath', 0, .5); d('roll', 0, .3); }
    if (bar % 8 === 2) e('brass', 0, at(pc, 34), 20, .3); if (bar % 16 === 12) e('brass', 0, at(pc + 7, 41), 20, .22, .25); if (bar % 8 === 1) d('scrape', 8, .4, -.5);
  } },
  genesis: { bpm: 72, gain: 1, roots: ['D', 'D', 'C', 'D', 'Bb', 'D', 'G', 'A'], parts({ e, d, pc, bar, I, loop }) {
    const two = bar % 2 === 0; if (two) { e('strings', 0, at(pc, 28), 30, .42); if (I < .75) e('strings', 2, at(pc + 7, 38), 26, .2, .3); }
    if (bar % 4 === 0) d('war', 0, .55); if (I > .22) hits(d, 'war', bar % 2 ? '..........x.....' : 'X...............', .5); if (I > .42) { hits(d, 'war2', bar % 4 === 3 ? '......x...x.x.X.' : '......x.........', .5, .2); hits(d, 'skin', '...o..o....o..o.', .5, -.3); }
    if (I > .5) for (const s of [0, 3, 6, 8, 11]) e('pulse', s, at(pc, 33), 2, s % 8 ? .3 : .46); if (I > .7) { hits(d, 'iron', '........X.......', .5, .3); if (bar % 4 === 0) e('brass', 0, at(pc, 34), 22, .5); if (bar % 4 === 2) e('brass', 0, at(pc + 7, 41), 14, .34, .2); }
    if (bar % 16 === 9 && loop % 2 === 0) d('didge', 0, .5);
  } },
  fracture: { bpm: 66, gain: 1, roots: ['E', 'F', 'E', 'C', 'E', 'F', 'A', 'B'], parts({ e, d, pc, bar, I }) {
    const two = bar % 2 === 0; if (two) { e('strings', 0, at(pc, 28), 30, .44); if (I > .3) e('trem', 0, at(pc, 28), 28, .34, .2); } hits(d, 'heart', I > .5 ? 'X.......X.......' : 'X...............', .5);
    if (bar % 8 === 4) d('groan', 0, .5); if (bar % 8 === 6) d('scrape', 4, .5, -.5); if (I > .35) hits(d, 'war', bar % 2 ? '........x.......' : 'X.........x.....', .55); if (I > .5) { hits(d, 'war2', '......x.......x.', .48, .25); for (const s of [0, 2, 6, 8, 10, 14]) e('pulse', s, at(pc, 33), 2, s % 8 ? .28 : .44); }
    if (I > .7) { hits(d, 'gate', '............X...', .45, -.3); if (bar % 4 === 0) e('brass', 0, at(pc, 34), 24, .5); if (bar % 4 === 1) e('brass', 8, at(pc + 1, 34), 8, .36, .2); }
  } },
  inferno: { bpm: 80, gain: 1, roots: ['C', 'C', 'Db', 'C', 'Ab', 'C', 'F', 'G'], parts({ e, d, pc, bar, I }) {
    const two = bar % 2 === 0; if (two) { e('strings', 0, at(pc, 28), 30, .44); if (I < .6) d('didge', 0, .4); } hits(d, 'war', bar % 2 ? 'X.........x.....' : 'X.....x.........', .6); if (bar % 8 === 7) d('roll', 0, .5);
    if (I > .3) hits(d, 'war2', '...o..x.....x...', .5, -.25); if (I > .45) { hits(d, 'iron', bar % 2 ? '....X...........' : '....X.......x...', .5, .35); for (const s of [0, 3, 6, 10, 12]) e('pulse', s, at(pc, 33), 2, s ? .3 : .48); } if (I > .65) { hits(d, 'war', bar % 4 === 3 ? '........x.x.x.XX' : '............x...', .55); if (bar % 4 < 2) e('brass', 0, at(pc, 34), 14, .52); if (bar % 4 === 2) e('brass', 0, at(pc + 1, 39), 14, .36, .25); hits(d, 'gate', 'X...............', .4, -.4); }
  } },
  ascension: { bpm: 60, gain: 1, roots: ['F#', 'F#', 'D', 'F#', 'G', 'F#', 'B', 'C#'], parts({ e, d, pc, bar, I }) {
    const two = bar % 2 === 0; if (two) { e('strings', 0, at(pc, 28), 30, .44); e('strings', 4, at(pc + 7, 40), 24, .2, .35); } if (bar % 4 === 1) d('ice', 0, .6, .5); if (bar % 8 === 3) d('bowed', 0, .6, -.4); if (bar % 4 === 0) d('war', 0, .6);
    if (I > .3) hits(d, 'war', bar % 2 ? '........X.......' : 'X...........x...', .55); if (I > .45) { hits(d, 'war2', '......x...x...x.', .46, .2); for (const s of [0, 4, 6, 8, 12]) e('pulse', s, at(pc, 33), 3, s % 8 ? .3 : .46); } if (I > .65) { hits(d, 'gate', '........X.......', .45, .3); e('trem', 0, at(pc, 28), 15, .3, -.3); if (bar % 4 === 0) e('brass', 0, at(pc, 34), 24, .54); if (bar % 4 === 2) e('brass', 0, at(pc + 3, 41), 20, .32, .25); } if (bar % 8 === 6) d('swell', 0, .5);
  } },
};
export const MUSIC_STATES = Object.keys(SONGS);
export const EPOCH_SONG = ['genesis', 'fracture', 'inferno', 'ascension'];
const STEPS = 16;
function buildBar(song, bar, loop, I) {
  const steps = [], put = (s, ev) => (steps[s] || (steps[s] = [])).push(ev);
  song.parts({ pc: pcOf(song.roots[(bar >> 1) % song.roots.length]), bar, loop, I, e: (inst, s, midi, len, vel, pan = 0) => put(s, { inst, midi, len, vel, pan }), d: (drum, s, vel, pan = 0) => put(s, { drum, vel, pan }) }); return steps;
}
const nearest = (inst, midi) => { let b = INST[inst].roots[0]; for (const r of INST[inst].roots) if (Math.abs(r[1] - midi) < Math.abs(b[1] - midi)) b = r; return b; };
const songKeys = {};
export function samplesFor(state) {
  if (songKeys[state]) return songKeys[state]; const keys = new Set(['d:war', 'd:roll', 'd:swell']), song = SONGS[state];
  for (const I of [.1, .4, .6, 1]) for (let loop = 0; loop < 2; loop++) for (let bar = 0; bar < 16; bar++) for (const st of buildBar(song, bar, loop, I)) if (st) for (const n of st) keys.add(n.drum ? 'd:' + n.drum : `i:${n.inst}:${nearest(n.inst, n.midi)[0]}`);
  return songKeys[state] = [...keys];
}
export function renderSample(key) {
  const [kind, name, cut] = key.split(':'); if (kind === 'd') { const [dur, gen] = DRUMS[name]; return renderDry(key, 0, { dur, sat: 1 }, gen); }
  const I = INST[name], root = I.roots.find(r => r[0] === cut); return renderDry(key, 0, { dur: I.dur, sat: .7 }, k => I.gen(k, cut, mtof(root[1])));
}

export function makeMusic(graph, samples) {
  const ctx = graph.ctx, bus = ctx.createGain(); bus.connect(graph.tone); if (graph.musicSend) { const s = ctx.createGain(); s.gain.value = .3; bus.connect(s); s.connect(graph.musicSend); }
  const pans = new Map(), route = pan => { const key = Math.round(pan * 5); if (!key || !ctx.createStereoPanner) return bus; let p = pans.get(key); if (!p) { p = ctx.createStereoPanner(); p.pan.value = key / 5; p.connect(bus); pans.set(key, p); } return p; };
  let song = null, name = null, pending = null, bar = 0, loop = 0, step = 0, when = 0, steps = null, intensity = 0, target = 0, tempo = 1, tempoTarget = 1, quiet = 1, muffled = 16000;
  function note(n, t, stepDur) {
    const s = ctx.createBufferSource(), g = ctx.createGain(); s.__bus = 'music'; g.connect(route(n.pan || 0)); s.connect(g); s.onended = () => g.disconnect();
    if (n.drum) { const b = samples.get('d:' + n.drum); if (!b) return; s.buffer = b; g.gain.value = n.vel * (MIX[n.drum] ?? 1); s.start(t + Math.random() * .008); return; }
    const I = INST[n.inst], [cut, root] = nearest(n.inst, n.midi), b = samples.get(`i:${n.inst}:${cut}`); if (!b) return; s.buffer = b; const rate = s.playbackRate.value = Math.pow(2, (n.midi - root) / 12), vel = n.vel * (MIX[n.inst] ?? 1), len = Math.min(n.len * stepDur, Math.max(.05, b.duration / rate - I.release * .8)), a = Math.min(I.attack, len * .5), p = g.gain;
    p.setValueAtTime(0, t); p.linearRampToValueAtTime(vel, t + a); p.setValueAtTime(vel, t + Math.max(a, len)); p.setTargetAtTime(0, t + Math.max(a, len) + .001, I.release / 4); s.start(t); s.stop(t + len + I.release * 1.3);
    // Long notes outlast the recording: re-bow with an overlapping copy.
    const left = n.len * stepDur - len; if (left > 1 && n.inst !== 'brass') note({ ...n, len: left / stepDur, vel: n.vel * .95 }, t + len - .25, stepDur);
  }
  const begin = (next, t) => { name = next; song = SONGS[next]; bar = loop = step = 0; steps = null; graph.stateGain.gain.setTargetAtTime(song.gain * quiet, t, .4); };
  const once = (key, vol) => { const b = samples.get(key); if (!b) return; const s = ctx.createBufferSource(), g = ctx.createGain(); s.__bus = 'music'; s.buffer = b; g.gain.value = vol; s.connect(g); g.connect(bus); s.start(); };
  return {
    get state() { return name; }, get pending() { return pending; }, get intensity() { return intensity; },
    /** Change piece at the next bar line (at once when nothing plays). */
    set(next) { if (next === name) { pending = null; return; } if (next === pending) return; if (!name) { when = ctx.currentTime + .08; begin(next, when); return; } pending = next; },
    setIntensity(v, now = false) { target = clamp(v, 0, 1); if (now) intensity = target; }, setTempo(m) { tempoTarget = m; },
    setQuiet(v) { if (v === quiet) return; quiet = v; if (song) graph.stateGain.gain.setTargetAtTime(song.gain * quiet, ctx.currentTime, .5); },
    riser() { once('d:roll', .6); }, muffle(freq, tc = .4) { if (freq === muffled) return; muffled = freq; graph.tone.frequency.setTargetAtTime(freq, ctx.currentTime, tc); },
    stop() { name = song = pending = null; },
    /** Schedule every step that starts before `until`. */
    pump(until) {
      if (!song) return; if (when < ctx.currentTime - .05) when = ctx.currentTime + .05;              // fell behind (tab hidden): skip, never burst
      let guard = 0;
      while (when < until && guard++ < 4000) {
        if (step === 0 || !steps) { if (pending && step === 0) { const p = pending; pending = null; begin(p, when); } tempo += (tempoTarget - tempo) * .5; intensity += (target - intensity) * (target > intensity ? .7 : .3); steps = buildBar(song, bar, loop, intensity); }
        const stepDur = 60 / (song.bpm * tempo * 4); if (steps[step]) for (const n of steps[step]) note(n, when, stepDur);
        when += stepDur; if (++step >= STEPS) { step = 0; steps = null; if (++bar >= 16) { bar = 0; loop++; } }
      }
    },
  };
}
