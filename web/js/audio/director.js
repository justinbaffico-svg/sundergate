// Turns the raw event stream (easily 50 events a second) into the few sounds a player needs.
// Everything that arrives in one frame is judged together: merge, rank, then play the best and pour the rest into a quiet bed.
import { HERO_NAMES, LOOPS, TELEGRAPH } from './heroes.js';
import { SFX } from './sounds.js';
import { clamp } from './synth.js';
export const E = { CAST: 0, IMPACT: 1, EXPLOSION: 2, BEAM: 3, DAMAGE: 4, HEAL: 5, STATUS: 6, DEATH: 7, RESPAWN: 8, LEVEL_UP: 9, AUGMENT: 10, JUMP: 11, LAND: 12, DASH: 13, STRUCTURE_DOWN: 14, SUNDER_WARN: 15, SUNDER_BLAST: 16, SUNDER_REBUILD: 17, EPOCH: 18, TITAN_SPAWN: 19, TITAN_SLAM: 20, TITAN_CAPTURED: 21, PICKUP: 22, WAVE: 23, SUDDEN_DEATH: 24, STREAK: 25, MATCH_START: 26, MATCH_END: 27, PING: 28 };
const BEDS = ['bed_wind', 'bed_wind', 'bed_fire', 'bed_void'];
const MATERIAL = ['dirt', 'dirt', 'stone', 'stone', 'crystal', 'crystal', 'dirt', 'stone', 'wood', 'metal', 'leaf'];
const exTier = r => r < 2 ? 'ex_s' : r < 4 ? 'ex_m' : r < 6.5 ? 'ex_l' : 'ex_xl';

/** ctl: {voices(), clock() seconds, listener, view, ear hooks: heat(v), flow(name, sub, team)} */
export function makeDirector(ctl) {
  const { view, listener } = ctl; let queue = [], armed = false, shots = [], energy = 0, energyAt = 0;
  let hurt = 0, hurtAt = 0, lastHurt = -9, healed = 0, healedAt = 0, myImpact = -9, lock = -99, gate = -99, beat = 0, low = false, sunderUntil = 0;
  const now = () => ctl.clock();
  function reset() { queue.length = 0; energy = hurt = healed = 0; lastHurt = myImpact = -9; lock = gate = -99; low = false; beat = 0; sunderUntil = 0; }
  const stir = v => { const t = now(); energy = Math.min(1.4, energy * Math.exp(-(t - energyAt) / 2.2) + v); energyAt = t; };

  // ---------- where: gain, pan, air absorption ----------
  function place(x, y, z, reach = 1) {
    const dx = x - listener.x, dz = z - listener.z, d = Math.hypot(dx, y - listener.y, dz), over = Math.max(0, d - 8) / (13 * reach), w = Math.max(d, 6);
    const side = (-Math.sin(listener.yaw) * dx + Math.cos(listener.yaw) * dz) / w, front = (Math.cos(listener.yaw) * dx + Math.sin(listener.yaw) * dz) / w;
    return { d, dB: -20 * Math.log10(1 + Math.pow(over, 1.35)), pan: side * .75, lp: Math.max(420, 16000 / (1 + Math.pow(d / 26, 1.9))) * (front < -.3 ? .6 : 1) };
  }
  /** Queue a positioned sound. o: {reach, prio, dB, bus, key, rate, cat, delay} */
  function at(name, x, y, z, o = {}) {
    const s = SFX[name]; if (!s) return; const p = place(x, y, z, o.reach), dB = (o.dB ?? 0) + p.dB; if (s.db + dB < -42) { stir(.02); return; }
    shots.push({ name, prio: o.prio ?? s.pr, o: { ...o, dB, pan: p.pan, lp: p.lp, send: s.send * (1 + Math.min(1.6, p.d / 28)), prio: o.prio ?? s.pr } });
  }
  const flat = (name, o = {}) => { const s = SFX[name]; if (s) shots.push({ name, prio: o.prio ?? s.pr, o: { bus: 'player', ...o, prio: o.prio ?? s.pr } }); };

  function flush() {
    armed = false; const list = queue; queue = []; const v = ctl.voices(); if (!v || view.state === 'attract') return;
    const cast = new Set(), t = now(), me = view.me, team = view.team; shots = [];
    let toMe = 0, dealt = 0, dealtMinion = 0, crit = false, killed = false, streak = 0, hits = 0, blast = 0;
    for (const e of list) {
      if (e.world) { world(e); continue; }
      const { type, kit, slot, sub, src, dst, x, y, z, value } = e, mine = me >= 0 && src === me, onMe = me >= 0 && dst === me, srcTeam = src < 10 ? (src < 5 ? 0 : 1) : e.team, foe = srcTeam !== team;
      const d = Math.hypot(x - listener.x, z - listener.z), isHero = kit < HERO_NAMES.length && slot < 5, id = kit + '_' + slot, ult = slot === 4;
      const tower = src >= 200 && src < 206;
      switch (type) {
        case E.CAST: {
          if (tower) {
            if (onMe) { if (t - lock > 4) at('tower_lock', x, y, z, { bus: 'threat', reach: 6 }); lock = t; at('tower_fire', x, y, z, { bus: 'threat', prio: 72, reach: 2 }); }
            else if (d < 30) at('tower_fire', x, y, z, { prio: 30, dB: -8, reach: 1.4, key: 'tower_far', gap: .55 }); else stir(.04); break;
          }
          if (src >= 230) { at('turret_fire', x, y, z, { dB: -3, gap: .4 }); break; }
          if (!isHero) { stir(.015); break; }
          cast.add(id + ':' + src); if (d < 28) ctl.heat(ult ? .35 : slot ? .1 : .03);
          const name = `h${id}c`, ttl = LOOPS[id];
          if (ttl) {
            const near = place(x, y, z, ult ? 2.6 : 1), o = { bus: mine ? 'player' : foe && d < 24 ? 'threat' : 'other', pan: mine ? near.pan * .4 : near.pan, lp: near.lp, dB: (mine ? 0 : ult ? -2 : -9) + near.dB, prio: mine ? undefined : ult ? 88 : 30, attack: ult ? .3 : .05 };
            if (!mine && !ult && d > 20) { stir(.03); break; }
            v.hold('loop:' + id + ':' + src, `h${id}l`, id === '2_4' ? .7 : ttl, o); if (!ult) break;
          }
          if (mine) at(name, x, y, z, { bus: 'player', prio: ult ? 100 : undefined });
          else if (ult) at(name, x, y, z, foe && d < 42 ? { bus: 'threat', prio: 93, reach: 3 } : { bus: 'other', prio: d < 30 ? 66 : 44, dB: -5, reach: 2.4, cat: 'other' });
          else if (slot) { if (d < 32) at(name, x, y, z, foe && d < 17 ? { bus: 'threat', prio: 56, dB: -4, cat: 'other' } : { bus: 'other', prio: 34, dB: -9, cat: 'other' }); else stir(.05); }
          else if (d < 15) { at(name, x, y, z, { bus: 'other', prio: 20 - d * .4, dB: -9, cat: 'other_basic', key: 'other_basic' }); stir(.02); } else stir(.03);
          break;
        }
        case E.IMPACT: {
          if (isHero && ult && TELEGRAPH[kit] && dst === 0xFFFF) { at(TELEGRAPH[kit], x, y, z, { bus: mine ? 'player' : 'threat', prio: mine || foe ? 91 : 60, reach: 3 }); break; }
          if (!isHero) {
            if (tower || (kit === 255 && slot === 2)) at('tower_hit', x, y, z, onMe ? { bus: 'threat', prio: 74 } : { prio: 24, dB: -8, key: 'tower_far', gap: .55 }); else if (kit === 255 && slot === 3) at('ex_m', x, y, z, { prio: onMe ? 70 : 44 }); else if (kit === 255 && slot === 1) at('ex_s', x, y, z, { prio: 28, dB: -3 }); else if (mine) at('minion_hit', x, y, z, { prio: 40 }); else stir(.015);
            break;
          }
          if (mine && !slot && cast.has(id + ':' + src)) { hits++; myImpact = t; if (kit !== 2) at('hit', x, y, z, { bus: 'player', dB: dst === 0xFFFF ? -6 : 1 }); }   // hitscan: the shot and its hit are one sound
          else if (mine) { hits++; myImpact = t; at(`h${id}h`, x, y, z, { bus: 'player', prio: kit === 7 && slot === 2 ? 84 : undefined, dB: dst === 0xFFFF && !slot ? -5 : 0 }); }
          else if (onMe) at(`h${id}h`, x, y, z, { bus: 'threat', prio: ult ? 90 : slot ? 76 : 58, dB: slot ? -2 : -6 });
          else if (d < (ult ? 34 : 15)) at(`h${id}h`, x, y, z, { bus: 'other', prio: ult ? 52 : slot ? 30 : 16, dB: ult ? -5 : -10, cat: ult ? 'other' : 'other_basic', key: ult ? undefined : 'other_impact' }); else stir(.02);
          break;
        }
        case E.BEAM: if (isHero && LOOPS[id] && ult) { const p = place(x, y, z, 2.6); v.hold('loop:' + id + ':' + src, `h${id}l`, id === '2_4' ? .45 : .1, { bus: mine ? 'player' : foe ? 'threat' : 'other', pan: p.pan * (mine ? .4 : 1), lp: p.lp, dB: (mine ? 0 : -2) + p.dB, prio: mine ? undefined : 88 }); } break;
        case E.EXPLOSION: {
          const r = value || 1.5, reach = 1 + r / 3; if (sub >= 20 || (kit === 8 && sub === 3)) { at('ex_s', x, y, z, { prio: mine ? 40 : 22, dB: -3, gap: .2 }); break; }   // shrapnel and augment sparks if (d < 28) ctl.heat(.03 + r * .015); blast = Math.max(blast, d < 45 ? r : 0);
          if (isHero && cast.has(id + ':' + src)) break;                                      // the cast already contains this burst
          const big = isHero && ult, name = isHero ? `h${id}h` : exTier(r), close = Math.max(0, 16 - d) * .8;
          if (mine) { myImpact = t; at(name, x, y, z, { bus: big ? 'blast' : 'player', prio: big ? 98 : slot ? 77 : 63, reach }); }
          else if (big) at(name, x, y, z, { bus: 'blast', prio: foe && d < 30 ? 94 : d < 45 ? 72 : 50, reach: reach * 1.3 });
          else at(name, x, y, z, { bus: foe && d < 14 ? 'threat' : 'world', prio: 24 + r * 4 + close, reach, dB: foe && d < 14 ? -3 : -7, cat: isHero ? 'other' : undefined });
          break;
        }
        case E.DAMAGE: {
          if (onMe) { toMe += value; ctl.heat(.06); } else if (mine) { if (dst < 10) { dealt += value; ctl.heat(.05); } else dealtMinion += value; if (sub === 1) crit = true; } else if (d < 45) stir(.02);
          if (dst === (team === 0 ? 202 : 205) && src < 200 && t - gate > 14) { gate = t; flat('gate_alarm', { bus: 'threat' }); }
          break;
        }
        case E.HEAL: if (onMe) { healed = healed * Math.exp(-(t - healedAt) / 1.2) + value; healedAt = t; if (healed > view.maxHp * .07) { healed = 0; flat('heal'); } } break;
        case E.STATUS: if (onMe && (sub === 1 || sub === 2) && value >= .35) flat('stun', { bus: 'threat', dB: sub === 1 ? 0 : -6 }); break;
        case E.DEATH: {
          if (dst < 10) {
            if (d < 28) ctl.heat(.25);
            if (onMe) flat('death'); else if (mine) killed = true; else if (sub !== 1) at('kill_far', x, y, z, { reach: 3 });
            if (sub === 1 && !onMe) at('ringout', x, mine ? listener.y : y, z, { bus: mine ? 'player' : 'world', reach: 3, prio: mine ? 82 : 46, dB: mine ? 0 : -6 });
          } else if (dst >= 100 && dst < 156) { if (mine) at('minion_die', x, y, z, { prio: 42, bus: 'player' }); else stir(.02); } else if (dst === 220) at('titan_roar', x, y, z, { rate: .8, reach: 6, bus: 'threat' }); else if (dst >= 230) at('ex_s', x, y, z);
          break;
        }
        case E.RESPAWN: if (onMe) flat('respawn'); break;
        case E.LEVEL_UP: if (onMe) flat('level_up'); break;
        case E.AUGMENT: if (onMe) flat('augment'); break;
        case E.JUMP: if (mine) at('jump', x, y, z, { bus: 'player' }); break;
        case E.LAND: if (mine) { if (value > 5) at(value > 13 ? 'land_hard' : 'land', x, y, z, { bus: 'player', dB: clamp((value - 9) * .5, -4, 3) }); } else if (value > 15 && d < 20) at('land_hard', x, y, z, { prio: 14, dB: -9, cat: 'other_basic' }); break;
        case E.DASH: if (slot === 5) { if (mine) at('dash', x, y, z, { bus: 'player' }); else if (foe && d < 14) at('dash', x, y, z, { bus: 'other', prio: 26, dB: -8, cat: 'other_basic' }); } break;
        case E.STRUCTURE_DOWN: at('structure_down', x, y, z, { bus: 'blast', reach: 8, prio: 98 }); ctl.heat(.5); break;
        case E.SUNDER_WARN: sunderUntil = t + 6.5; flat('sunder_warn', { bus: 'blast' }); break;
        case E.SUNDER_BLAST: sunderUntil = t + 8; flat('sunder_blast', { bus: 'blast' }); break;
        case E.SUNDER_REBUILD: sunderUntil = t + 5; flat('rebuild', { bus: 'world' }); break;
        case E.TITAN_SPAWN: at('titan_roar', x, y, z, { bus: 'threat', reach: 10, prio: 96 }); ctl.heat(.4); break;
        case E.TITAN_SLAM: at('titan_slam', x, y, z, { bus: d < 25 ? 'threat' : 'world', reach: 3 }); if (d < 28) ctl.heat(.2); break;
        case E.TITAN_CAPTURED: flat('titan_roar', { bus: 'threat', rate: 1.08, dB: -3 }); break;
        case E.PICKUP: if (mine || onMe) flat('pickup'); break;
        case E.WAVE: flat('wave', { bus: 'world' }); break;
        case E.SUDDEN_DEATH: flat('sudden_death', { bus: 'blast' }); break;
        case E.STREAK: if (mine) streak = Math.round(value || sub); break;
        case E.MATCH_START: flat('match_start', { bus: 'blast' }); break;
        case E.PING: if (srcTeam === team) at('ping', x, y, z, { bus: 'ui', reach: 10 }); break;
      }
      ctl.flow(type, sub, e.team);
    }

    // ---------- what the whole frame adds up to ----------
    if (killed) flat(streak >= 2 ? 'streak' + clamp(streak, 2, 5) : 'kill');
    if (crit && dealt > 0) flat('crit'); else if ((dealt > 0 || dealtMinion > 0) && t - myImpact > .13) flat('hit', { dB: dealt > 0 ? 0 : -6 });
    if (hits > 1) for (const s of shots) if (s.o.bus === 'player' && s.name.endsWith('h')) s.o.dB += Math.min(3, hits * .8);
    if (toMe > 0) {
      hurt = hurt * Math.exp(-(t - hurtAt) / .5) + toMe / Math.max(1, view.maxHp); hurtAt = t;
      if (hurt > .11) { flat('hurt_hard', { bus: 'threat', dB: clamp((hurt - .15) * 14, -2, 2.5) }); hurt = 0; lastHurt = t; }
      else if (hurt > .022 && t - lastHurt > .24) { flat('hurt', { bus: 'threat', dB: clamp((hurt - .07) * 90, -6, 2) }); lastHurt = t; }
    }
    shots.sort((a, b) => b.prio - a.prio); const t0 = v.now();
    for (const s of shots) { const o = s.o; if (o.debris && blast > 2.4) o.when = t0 + .07; if (!v.play(s.name, o) && s.prio < 60) stir(.05); }
    shots = [];
  }

  function world({ kind, mat, x, y, z, size }) {
    const p = Math.hypot(x - listener.x, z - listener.z), m = MATERIAL[mat] || 'stone', quiet = now() < sunderUntil ? -8 : 0;
    if (kind === 1 || kind === 2) { if (!quiet && p < 24) at('settle', x, y, z, { dB: Math.min(4, size) }); return; }
    if (kind === 4) { if (p < 26) at('raise', x, y, z, { dB: Math.min(3, size - 2) }); return; }
    if (size < 1.7 && p > 20) { stir(.03); return; }
    const big = size >= 1.7, verb = kind === 0 ? 'brk' : 'dig'; let name = `${verb}_${m}_${big ? 'l' : 's'}`; if (!SFX[name]) name = SFX[`${verb}_${m}`] ? `${verb}_${m}` : m === 'crystal' ? 'brk_crystal' : `dig_stone_${big ? 'l' : 's'}`;
    at(name, x, y, z, { debris: true, reach: 1 + size * .45, prio: (SFX[name].pr) + (p < 16 ? 10 : p > 38 ? -14 : 0) + Math.min(10, size * 2), dB: clamp((size - (big ? 2.6 : 1)) * 2.2, -5, 4) + quiet, rate: clamp(1.12 - size * .05, .74, 1.1) });
  }
  function push(e) { queue.push(e); if (!armed) { armed = true; queueMicrotask(flush); } }

  /** Runs 25 times a second: beds and heartbeat. */
  function tick() {
    const v = ctl.voices(); if (!v || view.state !== 'playing') return; const t = now(), e = energy * Math.exp(-(t - energyAt) / 2.2);
    v.hold('bed:air', BEDS[view.epoch] || BEDS[0], .6, { bus: 'world', attack: 2 }); v.hold('bed:fight', 'bed_fight', .6, { bus: 'other', attack: 1.5, dB: -16 + 16 * Math.min(1, e) });
    const r = view.alive && view.maxHp > 0 ? view.hp / view.maxHp : 1;
    if (r > 0 && r < .28 && !low) { low = true; beat = t + 1; v.play('low_health', { bus: 'threat' }); } else if (r > .36 || !view.alive) low = false;
    if (low && t > beat) { beat = t + (r < .14 ? .78 : 1.05); v.play('heart', { bus: 'player' }); }
  }
  return {
    event: (type, kit, slot, sub, team, src, dst, x, y, z, value) => push({ type, kit, slot, sub, team, src, dst, x, y, z, value }),
    world: (kind, mat, x, y, z, size) => push({ world: true, kind, mat, x, y, z, size }), flush, tick, reset, get energy() { return energy; }, get low() { return low; },
  };
}
