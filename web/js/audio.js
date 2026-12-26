// SUNDERGATE audio: entry point, context life cycle, background rendering and the bridge to the game.
//   audio/synth.js     recorded cuts + synthesis primitives, offline rendering      audio/sounds.js, heroes.js   what everything is made of
//   audio/director.js  events -> the few sounds that matter                         audio/voices.js              budgets, priorities, held loops
//   audio/mix.js       buses, ducking, outdoor reverb, limiter                      audio/score.js               the music
// `lab` is for tools/audio_lab.html and tools/audio_test.mjs. Sound design rules live in docs/DESIGN.md.
import { OAC, SR, clamp, loadPack, renderDry } from './audio/synth.js';
import { SFX } from './audio/sounds.js';
import { HERO_NAMES } from './audio/heroes.js';
import { MUSIC_LEVEL, buildGraph } from './audio/mix.js';
import { LIMITS, makeVoices } from './audio/voices.js';
import { E, makeDirector } from './audio/director.js';
import { EPOCH_SONG, MUSIC_STATES, makeMusic, renderSample, samplesFor } from './audio/score.js';
export { HERO_NAMES, E as EVENT, MUSIC_STATES, buildGraph, makeVoices, makeMusic };
export const SFX_NAMES = Object.keys(SFX), SFX_INFO = SFX;
export const renderSfx = (name, variant = 0) => renderDry(name, variant, SFX[name], SFX[name].gen);

// ====================================================================== bank (background pre-render)
/** Renders in idle time, three at a time, off the main thread. `refresh('sfx' | 'music')` renders again once recordings arrive. */
export function makeBank({ variants = 9 } = {}) {
  const sfx = {}, samples = new Map(), done = new Map(), queued = new Set(), queue = []; let running = false, busy = 0, total = 0, finished = 0; const gen = { sfx: 0, music: 0 }, of = id => gen[id.includes('#') ? 'sfx' : 'music'];
  const idle = () => new Promise(r => (globalThis.requestIdleCallback ? requestIdleCallback(() => r(), { timeout: 120 }) : setTimeout(r, 16)));
  async function pump() {
    if (running) return; running = true;
    while (queue.length) {
      await idle(); const t0 = performance.now(), batch = queue.splice(0, 3);
      await Promise.all(batch.map(async job => {
        const g = of(job.id); queued.delete(job.id);
        try { if (job.sample) samples.set(job.sample, await renderSample(job.sample)); else { const b = await renderSfx(job.name, job.v); (sfx[job.name] || (sfx[job.name] = []))[job.v] = b; } } catch (e) { console.warn('audio: render failed', job.id, e); }
        done.set(job.id, g); finished++;
      }));
      busy += performance.now() - t0; await new Promise(r => setTimeout(r, 4));
    }
    running = false;
  }
  function add(jobs, front) {
    const fresh = []; for (const j of jobs) { if (done.get(j.id) === of(j.id)) continue; if (queued.has(j.id)) { if (!front) continue; const i = queue.findIndex(q => q.id === j.id); if (i < 0) continue; queue.splice(i, 1); } else { queued.add(j.id); total++; } fresh.push(j); }
    if (front) queue.unshift(...fresh); else queue.push(...fresh); pump();
  }
  const api = {
    samples, get: name => { const b = sfx[name]?.filter(Boolean); if (!b?.length) { api.want([name], true); return null; } return b; },
    want(names, front) { const jobs = []; for (const n of names) if (SFX[n]) for (let v = 0; v < Math.min(variants, SFX[n].v); v++) jobs.push({ id: n + '#' + v, name: n, v }); add(jobs, front); },
    wantSong(state, front) { add(samplesFor(state).map(k => ({ id: k, sample: k })), front); },
    refresh(kind) { gen[kind]++; const again = [...done.keys()].filter(id => id.includes('#') === (kind === 'sfx')); add(again.map(id => id.includes('#') ? { id, name: id.split('#')[0], v: +id.split('#')[1] } : { id, sample: id })); },
    get progress() { let n = 0; for (const k in sfx) for (const b of sfx[k]) n += b?.length || 0; for (const b of samples.values()) n += b.length; return { done: finished, total, ms: Math.round(busy), mb: +(n * 4 / 1e6).toFixed(1) }; },
  };
  return api;
}

const UI = SFX_NAMES.filter(n => n.startsWith('ui_')).concat('countdown', 'ping');
const GENERAL = SFX_NAMES.filter(n => !/^h\d/.test(n) && !UI.includes(n));
const kitSounds = kit => SFX_NAMES.filter(n => n.startsWith(`h${kit}_`));
const UI_ALIAS = { click: 'ui_click', tap: 'ui_click', select: 'ui_click', tab: 'ui_click', hover: 'ui_hover', confirm: 'ui_confirm', start: 'ui_confirm', ready: 'ui_confirm', pick: 'ui_confirm', back: 'ui_back', cancel: 'ui_back', error: 'ui_error', deny: 'ui_error', open: 'ui_open', close: 'ui_close', ping: 'ping', countdown: 'countdown', offer: 'offer', augment: 'augment' };

// ====================================================================== the game-facing module
export function initAudio(SG) {
  if (SG.audio) return SG.audio;
  const nav = globalThis.navigator || {};
  const phone = /iPhone|iPod|Android.+Mobile/i.test(nav.userAgent || '') || (globalThis.matchMedia?.('(pointer: coarse)').matches && Math.min(screen.width, screen.height) < 600);
  const ios = /iP(hone|ad|od)/.test(nav.userAgent || '') || (nav.platform === 'MacIntel' && nav.maxTouchPoints > 1);
  const vol = { master: 1, music: 1, sfx: 1 }, bank = makeBank({ variants: phone ? 2 : 9 });
  let ctx = null, graph = null, voices = null, music = null, timer = 0, silentTag = null, trace = null;
  const listener = { x: 0, y: 12, z: 0, yaw: 0 };
  const view = { state: 'attract', me: -1, team: 0, kit: -1, alive: true, epoch: 0, sudden: false, hp: 1, maxHp: 1 };
  let lastWinner = 2, heat = 0, heatAt = 0, ended = false, sunderUntil = 0, stingUntil = 0, offerWas = false, lastCount = -1, kitsAsked = false;
  const now = () => performance.now() / 1000, running = () => ctx && ctx.state === 'running';

  // ---------- context life cycle ----------
  function create() {
    const AC = globalThis.AudioContext || globalThis.webkitAudioContext; if (!AC) return false;
    ctx = new AC({ latencyHint: 'interactive' }); graph = buildGraph(ctx, { phone, vol }); voices = makeVoices(graph, bank, phone, trace); music = makeMusic(graph, bank.samples);
    ctx.onstatechange = () => { if (running()) tick(); }; applyState(); if (!timer) timer = setInterval(tick, 40); return true;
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
    if (ctx.state !== 'running') { ctx.resume().catch(() => {}); const s = ctx.createBufferSource(); s.buffer = ctx.createBuffer(1, 1, ctx.sampleRate); s.connect(ctx.destination); s.start(0); }
    // A "running" context whose clock is frozen (iOS after a call or long background) is rebuilt.
    clearTimeout(watchdog); const at = ctx.currentTime, was = ctx;
    watchdog = setTimeout(() => { if (ctx === was && ctx.state === 'running' && ctx.currentTime === at && !document.hidden) { ctx.close().catch(() => {}); ctx = null; create(); ctx.resume().catch(() => {}); } }, 600);
  }
  for (const ev of ['pointerdown', 'pointerup', 'touchend', 'mousedown', 'keydown', 'click']) addEventListener(ev, () => { if (!running()) unlock(); }, { capture: true, passive: true });
  document.addEventListener('visibilitychange', () => { if (!ctx) return; if (document.hidden) { ctx.suspend().catch(() => {}); silentTag?.pause(); } else unlock(); });
  addEventListener('pageshow', () => { if (ctx && !document.hidden) unlock(); });
  addEventListener('focus', () => { if (ctx && ctx.state !== 'running' && !document.hidden) unlock(); });

  // ---------- loading: interface first, recordings once the menu is up, then general sounds; hero kits when a match names them ----------
  bank.want(UI); let packs = false, waiting = null;
  function loadAll() {
    return waiting || (waiting = (async () => {
      const ok = await Promise.all([loadPack('impact'), loadPack('texture')]); packs = true; if (ok.some(Boolean)) { bank.refresh('sfx'); bank.refresh('music'); }
      bank.want(GENERAL); askKits(); if (await loadPack('music')) bank.refresh('music'); bank.wantSong('menu', true); bank.wantSong('genesis');
    })());
  }
  setTimeout(loadAll, 700);
  // A match that starts before the recordings land must not be silent: render stand-ins, replaced by refresh() later.
  const impatient = () => setTimeout(() => { if (!packs) { bank.want(GENERAL); askKits(); bank.wantSong(EPOCH_SONG[view.epoch]); } }, 2500);
  let kits = [];
  function askKits() { if (view.kit < 0) return; bank.want(kitSounds(view.kit), true); for (const k of kits) if (k !== view.kit) bank.want(kitSounds(k)); }

  // ---------- music direction ----------
  const director = makeDirector({ voices: () => running() ? voices : null, clock: now, listener, view, heat: v => { heat = Math.min(1.3, heat * Math.pow(.5, (now() - heatAt) / 5) + v); heatAt = now(); }, flow });
  const flat = (name, o = {}) => { if (running()) voices.play(name, { bus: 'ui', ...o }); };
  function applyState() {
    if (!music || now() < stingUntil) return;
    if (view.state === 'playing') {
      music.setQuiet(!view.alive ? .6 : director.low ? .7 : Math.round((1.5 - .5 * Math.min(1, music.intensity * 1.6)) * 10) / 10);       // the score comes forward when the fighting stops
      if (now() >= sunderUntil) { music.set(EPOCH_SONG[view.epoch] || 'genesis'); music.muffle(!view.alive ? 700 : director.low ? 2200 : 16000); }
      music.setTempo(view.sudden ? 1.14 : 1);
    } else { music.setQuiet(view.state === 'ended' ? .75 : 1); music.setIntensity(0); music.set('menu'); music.setTempo(1); music.muffle(16000); }
  }
  function tick() {
    if (!running()) return;
    voices.tick(); if (view.state === 'playing') music.setIntensity(clamp(.08 + heat * Math.pow(.5, (now() - heatAt) / 5) * .8 + (view.sudden ? .25 : 0), 0, 1));
    applyState(); director.tick(); music.pump(ctx.currentTime + .22);
  }
  function matchOver(winner) {
    if (ended || view.state === 'attract') return; ended = true; if (view.me < 0 || winner > 1) return;
    stingUntil = now() + 5.2; music?.stop(); flat(winner === view.team ? 'victory' : 'defeat', { bus: 'blast' });
  }
  /** Match-flow events that steer the score. */
  function flow(type, sub, team) {
    switch (type) {
      case E.SUNDER_WARN: sunderUntil = now() + 6.5; music?.muffle(420, .8); music?.riser(); break;
      case E.SUNDER_BLAST: sunderUntil = now() + 3.5; music?.muffle(180, .1); music?.set(EPOCH_SONG[sub] || 'genesis'); break;
      case E.SUNDER_REBUILD: sunderUntil = 0; if (sub < 4) view.epoch = sub; music?.muffle(16000, 1.4); applyState(); break;
      case E.EPOCH: if (sub < 4) { view.epoch = sub; sunderUntil = 0; applyState(); } break;
      case E.SUDDEN_DEATH: view.sudden = true; break;
      case E.MATCH_START: ended = false; view.sudden = false; heat = 0; break;
      case E.MATCH_END: matchOver(team); break;
    }
  }

  // ---------- bridge callbacks ----------
  function onHud(h) {
    if (!h) return; view.epoch = h.epoch ?? view.epoch; view.sudden = !!h.suddenDeath; const me = h.me;
    if (h.heroes && !kitsAsked && view.state === 'playing') { kitsAsked = true; kits = [...new Set(h.heroes.map(x => x.kit).filter(k => k < 10))]; if (me) view.kit = me.kit < 10 ? me.kit : -1; if (packs) askKits(); }
    if (me) {
      if (me.kit !== view.kit && me.kit < 10) { view.kit = me.kit; if (packs) askKits(); }
      view.me = me.i; view.team = me.team; view.alive = !!me.alive; view.hp = me.hp; view.maxHp = Math.max(1, me.maxHp);
      if (me.offer && !offerWas) flat('offer', { bus: 'player' }); offerWas = !!me.offer;
      const left = !me.alive && me.respawn > 0 ? Math.ceil(me.respawn) : -1; if (left !== lastCount && left > 0 && left <= 3 && view.state === 'playing') flat('countdown'); lastCount = left;
    } else view.me = -1;
    if (h.phase === 2 && view.state === 'playing') matchOver(h.winner);
    if (packs && view.state === 'playing') bank.wantSong(EPOCH_SONG[Math.min(3, view.epoch + 1)], false);
  }
  function onState(name) {
    view.state = name;
    if (name === 'ended') matchOver(lastWinner);
    else { ended = false; stingUntil = 0; lastWinner = 2; heat = 0; view.sudden = false; view.epoch = 0; view.alive = true; sunderUntil = 0; offerWas = false; kitsAsked = false; director.reset(); }
    if (name === 'attract') { view.me = -1; view.kit = -1; kits = []; voices?.stopAll(); }
    if (name === 'playing') { if (packs) bank.wantSong('genesis', true); else impatient(); music?.stop(); }
    applyState();
  }
  // Wrap the callbacks, also when another script assigns them later.
  let depth = 0;
  function hook(key, mine) {
    const wrap = fn => function (...args) { if (depth === 0) { try { mine(...args); } catch (e) { console.warn('audio:', key, e); } } depth++; try { return fn?.apply(this, args); } finally { depth--; } };
    let current = wrap(SG[key]); Object.defineProperty(SG, key, { configurable: true, enumerable: true, get: () => current, set: fn => { current = wrap(fn); } });
  }
  hook('event', (...a) => { if (view.state !== 'attract') director.event(...a); });
  hook('world', (...a) => { if (view.state !== 'attract') director.world(...a); });
  hook('listener', (x, y, z, yaw) => { listener.x = x; listener.y = y; listener.z = z; listener.yaw = yaw; });
  hook('hud', h => { if (h && h.winner !== undefined) lastWinner = h.winner; onHud(h); });
  hook('state', onState);

  const api = {
    setVolume(kind, v) {
      if (!(kind in vol)) return; vol[kind] = clamp(+v || 0, 0, 1); if (!graph) return;
      const node = kind === 'master' ? graph.master : kind === 'sfx' ? graph.sfx : graph.musicVol; node.gain.setTargetAtTime(vol[kind] * (kind === 'master' ? 1 : kind === 'sfx' ? graph.trim : MUSIC_LEVEL), ctx.currentTime, .02);
    },
    unlock,
    ui(name) { const n = UI_ALIAS[name] || (SFX[name] ? name : 'ui_click'); if (SFX[n].loop) { if (running()) voices.hold('ui:' + n, n, 3, { bus: 'ui' }); } else flat(n, { prio: 90 }); },   // held sounds stop after 3 s (lab only)
    /** Diagnostics for the lab and tests. trace(fn) receives every play, drop and stop with its reason. */
    trace(fn) { trace = fn; if (voices) voices.trace = fn; },
    ready: () => loadAll(), bank,
    debug: () => ({ context: ctx?.state ?? 'none', voices: voices?.count ?? 0, playing: voices?.list ?? [], song: music?.state ?? null, pending: music?.pending ?? null, intensity: music?.intensity ?? 0, render: bank.progress, epoch: view.epoch, state: view.state, phone, packs }),
  };
  SG.audio = api; if (nav.userActivation?.hasBeenActive) unlock(); return api;
}

// ====================================================================== offline rendering for tests
/** Load every recorded pack; the lab and tests call this first (skip it to hear the synthesised stand-ins). */
export const loadPacks = () => Promise.all(['impact', 'texture', 'music'].map(loadPack));
export async function renderMusic(state, seconds = 30, { intensity = .8, tempo = 1 } = {}) {
  const ctx = new OAC(2, Math.ceil(seconds * 44100), 44100), samples = new Map(); for (const k of samplesFor(state)) samples.set(k, await renderSample(k));
  const graph = buildGraph(ctx), music = makeMusic(graph, samples); music.setTempo(tempo); music.setIntensity(intensity, true); music.set(state); music.pump(seconds); return ctx.startRendering();
}
/** Render scripted calls [[time, name, opts]] through the real mix graph and voice manager. */
export async function renderScene(script, seconds, { music: state = null, intensity = .8, phone = false } = {}) {
  const ctx = new OAC(2, Math.ceil(seconds * 44100), 44100), cache = {}, samples = new Map();
  for (const [, name] of script) if (!cache[name]) { cache[name] = []; for (let v = 0; v < SFX[name].v; v++) cache[name].push(await renderSfx(name, v)); }
  const graph = buildGraph(ctx, { phone }), voices = makeVoices(graph, { get: n => cache[n] }, phone);
  if (state) { for (const k of samplesFor(state)) samples.set(k, await renderSample(k)); const m = makeMusic(graph, samples); m.setIntensity(intensity, true); m.set(state); m.pump(seconds); }
  let played = 0; for (const [t, name, o] of [...script].sort((a, b) => a[0] - b[0])) if (voices.play(name, { bus: 'player', ...o, when: t })) played++;
  const buffer = await ctx.startRendering(); buffer.played = played; return buffer;
}
export const lab = { renderSfx, renderMusic, renderScene, loadPacks, SFX_NAMES, SFX_INFO, MUSIC_STATES, HERO_NAMES, EVENT: E, LIMITS, SR, makeBank };
