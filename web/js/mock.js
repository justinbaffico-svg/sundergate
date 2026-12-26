// Rich animated ?mock=1 feed for UI design and visual verification without needing the full gameplay sim.

import { EventType, Phase, StatusType, Team } from "./constants.js";

const MOCK_NAMES = [
  "Kaelen", "Vexia", "Kestrel", "Bram", "Mirelle",
  "Draxon", "Sable", "Ignis-IV", "Valkyr", "Orin",
];

export function createMockDriver({ onHud, onEvent }) {
  let timer = null;
  let startedAt = 0;
  let tick = 0;
  let scenario = "hud"; // hud | sunder | death | scoreboard | end
  let selectedKit = 0;
  let offerQueued = [0, 3, 6];
  let offersCount = 2;
  let pickedAugs = [1];

  function start({ mode = "hud", kit = 0 } = {}) {
    stop();
    scenario = mode;
    selectedKit = kit >= 0 ? kit : 0;
    startedAt = performance.now();
    tick = 0;
    offerQueued = [4, 1, 0];
    offersCount = 2;
    pickedAugs = [1];

    // Emit initial dramatic events so kill feed & announcer immediately populate for screenshots
    emitFrame();
    setTimeout(() => {
      onEvent({ type: EventType.DEATH, kit: 0, slot: 4, sub: 1, team: Team.BLUE, src: 0, dst: 6, x: 8, y: -15, z: 4, value: 1 });
    }, 120);
    setTimeout(() => {
      onEvent({ type: EventType.DEATH, kit: 3, slot: 1, sub: 0, team: Team.BLUE, src: 1, dst: 5, x: 14, y: 1, z: -2, value: 1 });
    }, 260);
    setTimeout(() => {
      onEvent({ type: EventType.DEATH, kit: 7, slot: 1, sub: 0, team: Team.RED, src: 7, dst: 2, x: -6, y: 1, z: 3, value: 1 });
    }, 420);
    if (mode === "sunder") {
      setTimeout(() => {
        onEvent({ type: EventType.SUNDER_WARN, kit: 255, slot: 0, sub: 2, team: Team.NEUTRAL, src: 65535, dst: 65535, x: 0, y: 0, z: 0, value: 0 });
      }, 200);
    }

    timer = setInterval(() => {
      tick++;
      emitFrame();
      if (tick % 18 === 9) {
        onEvent({ type: EventType.DAMAGE, kit: selectedKit, slot: 0, sub: tick % 36 === 9 ? 1 : 0, team: Team.BLUE, src: 0, dst: 5, x: 6, y: 1, z: 0, value: 142 });
      }
      if (tick % 45 === 22) {
        onEvent({ type: EventType.TITAN_SPAWN, kit: 255, slot: 0, sub: 0, team: Team.NEUTRAL, src: 65535, dst: 65535, x: 0, y: 0, z: 0, value: 1 });
      }
    }, 66); // 15 Hz
  }

  function pickAugment(idx) {
    if (!offerQueued) return;
    pickedAugs.push(offerQueued[idx] ?? 0);
    offersCount = Math.max(0, offersCount - 1);
    offerQueued = offersCount > 0 ? [2, 4, 7] : null;
    emitFrame();
  }

  function emitFrame() {
    const dt = (performance.now() - startedAt) / 1000;
    const isEnd = scenario === "end";
    const isDead = scenario === "death";
    const isSunder = scenario === "sunder";
    const t = isEnd ? 842 : 478 + dt;
    const epoch = isSunder ? 1 : 2;
    const depth = isSunder ? 7.9 : 9.4 + (dt % 2.4) * 0.1;
    const sunder = isSunder ? ((dt * 0.08) % 0.92) + 0.05 : 0;

    const heroes = Array.from({ length: 10 }, (_, i) => {
      const team = i < 5 ? Team.BLUE : Team.RED;
      const kit = i === 0 ? selectedKit : (i + (selectedKit === i ? 1 : 0)) % 10;
      const laneX =
        team === Team.BLUE
          ? -30 + i * 11 + Math.sin(dt * 0.7 + i) * 7
          : 34 - (i - 5) * 11 + Math.cos(dt * 0.7 + i) * 7;
      const laneZ = Math.sin(dt * 1.1 + i * 1.7) * 9;
      const alive = i === 0 ? !isDead : i !== 6;
      return {
        kit,
        team,
        bot: i < 3 ? 0 : 1,
        name: MOCK_NAMES[i],
        alive: alive ? 1 : 0,
        respawn: alive ? 0 : Math.max(0.5, 11.4 - (dt % 10)),
        hp: alive ? 0.45 + 0.5 * Math.abs(Math.sin(dt * 0.3 + i)) : 0,
        level: 9 + (i % 4),
        k: [9, 6, 4, 3, 2, 7, 5, 4, 2, 1][i],
        d: [2, 4, 5, 4, 6, 5, 7, 6, 5, 7][i],
        a: [7, 11, 9, 14, 12, 5, 8, 9, 10, 11][i],
        dmg: [34200, 29800, 21400, 18900, 12600, 31500, 26100, 22900, 19200, 14400][i],
        terrain: [1840, 620, 1410, 920, 480, 1290, 1100, 880, 1620, 510][i],
        healed: [2100, 1200, 1900, 18400, 4200, 1600, 6400, 1100, 900, 3200][i],
        ringOuts: [4, 2, 1, 1, 0, 2, 3, 1, 1, 2][i],
        x: laneX,
        z: laneZ,
      };
    });

    const cdCycle = dt % 9;
    const hud = {
      t,
      epoch,
      depth,
      sunder,
      suddenDeath: t >= 900 ? 1 : 0,
      phase: isEnd ? Phase.ENDED : Phase.PLAYING,
      winner: isEnd ? Team.BLUE : Team.NEUTRAL,
      fps: 60,
      ping: 24,
      score: [24, 19],
      me: {
        i: 0,
        kit: selectedKit,
        team: Team.BLUE,
        alive: isDead ? 0 : 1,
        respawn: isDead ? Math.max(0.8, 12.6 - (dt % 11)) : 0,
        hp: isDead ? 0 : 1180,
        maxHp: 1520,
        shield: isDead ? 0 : 240,
        level: 11,
        xp: 0.68,
        passive: 0.55 + 0.35 * Math.sin(dt * 0.9),
        kills: 9,
        deaths: 2,
        assists: 7,
        streak: 4,
        cd: [
          { left: 0, total: 0.7, charges: 1 },
          { left: Math.max(0, 4.6 - (cdCycle % 7)), total: 7, charges: 1 },
          { left: 0, total: 14, charges: 2 },
          { left: Math.max(0, 8.2 - (cdCycle % 11)), total: 11, charges: 1 },
          { left: Math.max(0, 28.4 - (dt % 30)), total: 70, charges: 1 },
          { left: Math.max(0, 3.1 - (cdCycle % 7)), total: 7, charges: 1 },
        ],
        status: isDead
          ? []
          : [
              [StatusType.ARMOR, 3.4],
              [StatusType.HASTE, 1.9],
              [StatusType.BURN, 2.2],
            ],
        augments: pickedAugs,
        offer: isDead || isEnd ? null : offerQueued,
        offers: isDead || isEnd ? 0 : offersCount,
      },
      heroes,
      structs: [
        { alive: 0, vulnerable: 0, hp: 0, x: -26 },
        { alive: 1, vulnerable: 1, hp: 0.72, x: -48 },
        { alive: 1, vulnerable: 0, hp: 1.0, x: -72 },
        { alive: 0, vulnerable: 0, hp: 0, x: 26 },
        { alive: 1, vulnerable: 1, hp: 0.31, x: 48 },
        { alive: 1, vulnerable: 0, hp: 1.0, x: 72 },
      ],
      minions: [
        [-12, -3, 0], [-8, 2, 0], [-5, 0, 0], [4, -2, 0], [8, 3, 0],
        [14, 1, 1], [18, -3, 1], [21, 2, 1], [26, -1, 1], [31, 0, 1],
      ],
      titan: { x: Math.sin(dt * 0.4) * 14, z: -2, team: Team.NEUTRAL, hp: 0.64 },
      aim: { enemy: Math.sin(dt * 1.4) > -0.2, dist: 16.4 },
    };

    onHud(hud);
  }

  function stop() {
    if (timer) {
      clearInterval(timer);
      timer = null;
    }
  }

  return { start, stop, pickAugment };
}
