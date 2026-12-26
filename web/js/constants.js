// Shared constants matching src/sim/types.h, src/sim/sim.h, and docs/DESIGN.md.

export const Team = Object.freeze({ BLUE: 0, RED: 1, NEUTRAL: 2 });

export const Slot = Object.freeze({
  BASIC: 0, AB1: 1, AB2: 2, AB3: 3, ULT: 4, DASH: 5, COUNT: 6,
});

export const Button = Object.freeze({
  BASIC: 1,
  AB1: 2,
  AB2: 4,
  AB3: 8,
  ULT: 16,
  JUMP: 32,
  DASH: 64,
  AUG1: 128,
  AUG2: 256,
  AUG3: 512,
  PING: 1024,
});

export const StatusType = Object.freeze({
  NONE: 0,
  STUN: 1,
  ROOT: 2,
  SLOW: 3,
  HASTE: 4,
  BURN: 5,
  ARMOR: 6,
  INVISIBLE: 7,
  UNTARGETABLE: 8,
  AIRBORNE: 9,
  REGEN: 10,
  ATTACK_SPEED: 11,
  PARRY: 12,
  LOW_GRAVITY: 13,
  EMPOWER: 14,
  SHIELDED: 15,
});

export const STATUS_META = Object.freeze({
  [StatusType.STUN]: { key: "stun", label: "STUNNED", tone: "bad" },
  [StatusType.ROOT]: { key: "root", label: "ROOTED", tone: "bad" },
  [StatusType.SLOW]: { key: "slow", label: "SLOWED", tone: "bad" },
  [StatusType.HASTE]: { key: "haste", label: "HASTE", tone: "good" },
  [StatusType.BURN]: { key: "burn", label: "BURNING", tone: "bad" },
  [StatusType.ARMOR]: { key: "armor", label: "FORTIFIED", tone: "good" },
  [StatusType.INVISIBLE]: { key: "stealth", label: "VEILED", tone: "good" },
  [StatusType.UNTARGETABLE]: { key: "untargetable", label: "UNTARGETABLE", tone: "gold" },
  [StatusType.AIRBORNE]: { key: "airborne", label: "AIRBORNE", tone: "warn" },
  [StatusType.REGEN]: { key: "regen", label: "REGEN", tone: "good" },
  [StatusType.ATTACK_SPEED]: { key: "as", label: "OVERCHARGED", tone: "good" },
  [StatusType.PARRY]: { key: "parry", label: "PARRYING", tone: "gold" },
  [StatusType.LOW_GRAVITY]: { key: "lowgrav", label: "LOW GRAVITY", tone: "gold" },
  [StatusType.EMPOWER]: { key: "empower", label: "EMPOWERED", tone: "gold" },
  [StatusType.SHIELDED]: { key: "shield", label: "SHIELDED", tone: "good" },
});

export const Phase = Object.freeze({ WARMUP: 0, PLAYING: 1, ENDED: 2 });

export const EventType = Object.freeze({
  CAST: 0,
  IMPACT: 1,
  EXPLOSION: 2,
  BEAM: 3,
  DAMAGE: 4,
  HEAL: 5,
  STATUS: 6,
  DEATH: 7,
  RESPAWN: 8,
  LEVEL_UP: 9,
  AUGMENT: 10,
  JUMP: 11,
  LAND: 12,
  DASH: 13,
  STRUCTURE_DOWN: 14,
  SUNDER_WARN: 15,
  SUNDER_BLAST: 16,
  SUNDER_REBUILD: 17,
  EPOCH: 18,
  TITAN_SPAWN: 19,
  TITAN_SLAM: 20,
  TITAN_CAPTURED: 21,
  PICKUP: 22,
  WAVE: 23,
  SUDDEN_DEATH: 24,
  STREAK: 25,
  MATCH_START: 26,
  MATCH_END: 27,
  PING: 28,
});

export const DIFFICULTIES = Object.freeze([
  { id: 0, name: "Recruit", desc: "Forgiving aim and slower reactions" },
  { id: 1, name: "Veteran", desc: "Balanced skirmishes and team pushes" },
  { id: 2, name: "Warlord", desc: "Sharp combos, ring-outs and dives" },
  { id: 3, name: "Nightmare", desc: "Relentless execution and lethal focus" },
]);

export const EPOCHS = Object.freeze([
  { id: 0, name: "GENESIS", depth: 0, next: 4, color: "#68c79b", desc: "Lush floating highland bridge — craters heal swiftly." },
  { id: 1, name: "FRACTURE", depth: 4, next: 8, color: "#e6a84a", desc: "Shattered stone spans — side islands and deadly chasms." },
  { id: 2, name: "INFERNO", depth: 8, next: 12, color: "#f05a36", desc: "Volcanic basalt causeway — central caldera and Rift Titan." },
  { id: 3, name: "ASCENSION", depth: 12, next: 16, color: "#c974ff", desc: "Void-glass sky — only the central spine heals." },
]);

export const QUALITY_LEVELS = Object.freeze([
  { id: 0, label: "Low", desc: "Maximum framerate for older phones" },
  { id: 1, label: "Medium", desc: "Balanced shaders and debris for mobile" },
  { id: 2, label: "High", desc: "Crisp lighting and full debris for laptops" },
  { id: 3, label: "Ultra", desc: "Maximum shadows, bloom and physics rubble" },
]);

export const RARITY_NAMES = Object.freeze(["COMMON", "RARE", "EPIC"]);

// Full fallback hero definitions from docs/DESIGN.md.
// Merged with runtime SG.data(obj) so gameplay lane overrides any non-empty fields automatically.
export const FALLBACK_HEROES = Object.freeze([
  {
    id: "brakka",
    name: "Brakka",
    title: "the Siegebreaker",
    role: "Vanguard",
    blurb: "Hunched giant of cracked basalt plates over a molten core, wielding a colossal iron battering-ram arm.",
    difficulty: 1,
    ranged: false,
    color: 0x3a3634,
    accent: 0xff7a1e,
    passiveMeter: "RUBBLEHIDE",
    passive: { name: "Rubblehide", desc: "Standing near fresh craters grants stacked basalt armour." },
    abilities: [
      { name: "Ram Jab", desc: "3-hit battering combo; the third blow knocks enemies back.", cd: 0.7 },
      { name: "Ground Splitter", desc: "14 m shock line that carves a trench and knocks enemies airborne for 0.6 s.", cd: 7 },
      { name: "Bulwark", desc: "Raises a curved 8 m stone wall across the lane for 6 s.", cd: 14 },
      { name: "Wrecking Run", desc: "12 m charge smashing through walls and dragging the first enemy hero.", cd: 11 },
      { name: "Worldbreaker", desc: "Leaps up to 18 m, cratering the bridge (r 7 m) with colossal damage and launch.", cd: 70 },
    ],
  },
  {
    id: "nyx",
    name: "Nyx Varrow",
    title: "the Unlit",
    role: "Assassin",
    blurb: "Faceless void beneath a smoke-tattered cowl, striking from blind angles with twin crescent glaives.",
    difficulty: 3,
    ranged: false,
    color: 0x1b1726,
    accent: 0x9b5cff,
    passiveMeter: "FIRST DARK",
    passive: { name: "First Dark", desc: "Strikes landed from behind deal lethal bonus shadow damage." },
    abilities: [
      { name: "Twin Crescents", desc: "Rapid dual-glaive slashes built for close pursuit.", cd: 0.5 },
      { name: "Shadow Lunge", desc: "9 m dash strike whose cooldown resets immediately on takedown.", cd: 8 },
      { name: "Glaive Fan", desc: "Hurls 5 crescent blades in an arc that carve back to Nyx.", cd: 7 },
      { name: "Smoke Veil", desc: "Vanishes into stealth with burst movement speed for 2.5 s.", cd: 15 },
      { name: "Eventide", desc: "Untargetable flurry striking up to 6 times among enemies within 9 m.", cd: 65 },
    ],
  },
  {
    id: "cinder9",
    name: "Cinder-9",
    title: "the Walking Furnace",
    role: "Bruiser",
    blurb: "Riveted boiler-chested war machine with twin smokestacks, flamethrower arm and shoulder mortar.",
    difficulty: 1,
    ranged: true,
    color: 0x8a5a22,
    accent: 0xffd23c,
    passiveMeter: "OVERHEAT",
    passive: { name: "Overheat", desc: "Sustained firing stokes the furnace, ramping damage steadily upward." },
    abilities: [
      { name: "Flame Jet", desc: "Continuous 9 m cone of searing furnace fire.", cd: 0.2 },
      { name: "Magma Mortar", desc: "Lobbed shell carving a 3 m crater and leaving a 4 s fire pool.", cd: 6 },
      { name: "Slag Vent", desc: "5 m superheated burst that burns and slows nearby foes.", cd: 10 },
      { name: "Jet Boost", desc: "10 m rocket leap that scorches everything at take-off.", cd: 12 },
      { name: "Meltdown", desc: "3 s sweeping molten beam (24 m) that digs a glowing trench.", cd: 75 },
    ],
  },
  {
    id: "odessa",
    name: "Odessa Quill",
    title: "the Long Verdict",
    role: "Marksman",
    blurb: "Duelist-astronomer with brass monocle visor and a rail-lance rifle longer than she stands tall.",
    difficulty: 2,
    ranged: true,
    color: 0x1d2a55,
    accent: 0x5fe3ff,
    passiveMeter: "DOCTRINE",
    passive: { name: "Distance Doctrine", desc: "Shots landed beyond 15 m deal amplified railgun damage." },
    abilities: [
      { name: "Rail Lance", desc: "Precise 28 m hitscan lance built for long sightlines.", cd: 0.8 },
      { name: "Piercing Verdict", desc: "40 m piercing line tunnelling straight through terrain and foes.", cd: 8 },
      { name: "Gravity Snare", desc: "Thrown astrolabe trap that pulls and roots targets for 1.2 s.", cd: 13 },
      { name: "Recoil Vault", desc: "Blasts herself 9 m backward, carving a crater where she stood.", cd: 11 },
      { name: "Heavenfall", desc: "Calls an orbital lance within 45 m after 1.2 s, carving a 5 m crater.", cd: 70 },
    ],
  },
  {
    id: "thorne",
    name: "Thorne",
    title: "the Verdant Oath",
    role: "Support",
    blurb: "Antlered warden of living timber and glowing sap who mends both shattered ground and wounded allies.",
    difficulty: 2,
    ranged: true,
    color: 0x4b3a22,
    accent: 0xb6f05a,
    passiveMeter: "DEEP ROOTS",
    passive: { name: "Deep Roots", desc: "Regenerates health steadily while standing on unbroken ground." },
    abilities: [
      { name: "Spirit Seed", desc: "Homing lantern bolts that damage foes and heal allies hit.", cd: 0.65 },
      { name: "Briar Line", desc: "16 m surging bramble line rooting enemies for 1.1 s.", cd: 10 },
      { name: "Bloom", desc: "5 m verdant sanctuary healing allies inside for 4 s.", cd: 11 },
      { name: "Livingwall", desc: "Raises a 7 m timber barrier or heals a shattered crater.", cd: 13 },
      { name: "Overgrowth", desc: "12 m surge regrowing the bridge, hugely healing allies and rooting foes 1.5 s.", cd: 80 },
    ],
  },
  {
    id: "volta",
    name: "Volta Reyes",
    title: "the Stormheart",
    role: "Mage",
    blurb: "Electric dancer armed with copper coil gauntlets and three orbiting tesla rings.",
    difficulty: 2,
    ranged: true,
    color: 0x0f7f86,
    accent: 0xa8ecff,
    passiveMeter: "STATIC",
    passive: { name: "Static Charge", desc: "Every 4th basic attack discharges a 0.4 s stun." },
    abilities: [
      { name: "Arc Lash", desc: "Whip of lightning that chains to 2 additional targets.", cd: 0.55 },
      { name: "Ball Lightning", desc: "Drifting plasma orb that continuously zaps everything it passes.", cd: 7 },
      { name: "Thunder Step", desc: "8 m instant blink discharging shockwaves at both ends.", cd: 9 },
      { name: "Conductor", desc: "Overcharges an ally or self with attack speed and haste for 4 s.", cd: 13 },
      { name: "Thunderdome", desc: "9 m storm cage for 4 s; lightning hammers foes and craters terrain.", cd: 75 },
    ],
  },
  {
    id: "grimshaw",
    name: "Grimshaw",
    title: "Admiral of the Drowned",
    role: "Vanguard",
    blurb: "Barnacled spectral admiral hauling a chained ship anchor and a ribcage glowing with soul-fire.",
    difficulty: 2,
    ranged: false,
    color: 0x1d3340,
    accent: 0x5affb4,
    passiveMeter: "UNDERTOW",
    passive: { name: "Undertow", desc: "Attacks drag targets in spectral current, slowing them on hit." },
    abilities: [
      { name: "Anchor Swing", desc: "Heavy sweeping arcs with broad lane cleave.", cd: 0.85 },
      { name: "Keelhaul", desc: "18 m chained anchor hook that hauls the first enemy straight in.", cd: 11 },
      { name: "Broadside", desc: "5 spectral cannons fire a spread volley carving craters on impact.", cd: 9 },
      { name: "Dead Man's Rum", desc: "Restores 25% missing health and grants heavy armour for 3 s.", cd: 15 },
      { name: "The Last Voyage", desc: "Summons a ghost galleon crashing 40 m down the lane, ploughing terrain.", cd: 85 },
    ],
  },
  {
    id: "kitsura",
    name: "Kitsura",
    title: "Nine-Tail Ronin",
    role: "Duelist",
    blurb: "Fox-masked swordmaster in crimson-and-white robes whose odachi ignites nine spirit-fire tails.",
    difficulty: 3,
    ranged: false,
    color: 0xb3202c,
    accent: 0x6fb7ff,
    passiveMeter: "NINE TAILS",
    passive: { name: "Nine Tails", desc: "Ability hits kindle spirit tails (max 9), each boosting attack speed." },
    abilities: [
      { name: "Odachi Forms", desc: "3-hit blade cadence; the third stroke fires an 8 m spirit wave.", cd: 0.55 },
      { name: "Crossing Cut", desc: "7 m dual-hit sword dash holding 2 charges.", cd: 8 },
      { name: "Mirror Guard", desc: "1 s parry stance reflecting projectiles and stunning melee attackers.", cd: 12 },
      { name: "Foxfire", desc: "Releases 3 homing spirit foxes that hunt nearby targets.", cd: 9 },
      { name: "Ninefold Severance", desc: "Spends lit tails for 9 crossing slashes across a 10 m cone, carving trenches.", cd: 65 },
    ],
  },
  {
    id: "pip",
    name: "Pip Sprocket",
    title: "Demolitions Laureate",
    role: "Artillery",
    blurb: "Goggled gremlin inventor packed with unstable rockets, a tiny servo arm and an oversized boomtube.",
    difficulty: 1,
    ranged: true,
    color: 0xf2c21a,
    accent: 0x7fe0b0,
    passiveMeter: "SHRAPNEL",
    passive: { name: "Shrapnel", desc: "Shattered terrain blocks burst into extra damage against nearby foes." },
    abilities: [
      { name: "Boomtube", desc: "Arcing demolition rocket that carves a 1.2 m crater.", cd: 0.75 },
      { name: "Clusterfun", desc: "Sticky explosive that splits into 5 cratering bomblets.", cd: 7 },
      { name: "Rocket Jump", desc: "Launches up and forward while blasting a 2.2 m crater below.", cd: 10 },
      { name: "Sentry Bot", desc: "Deploys an automated defence turret for 12 s.", cd: 16 },
      { name: "The Big One", desc: "2.2 s fuse doomsday warhead carving a massive 9 m rift crater.", cd: 90 },
    ],
  },
  {
    id: "seraph",
    name: "Seraph Null",
    title: "the Fallen Constant",
    role: "Controller",
    blurb: "Porcelain-and-gold android angel hovering above a broken halo, housing a captive singularity.",
    difficulty: 3,
    ranged: true,
    color: 0xeee6da,
    accent: 0xff4fd8,
    passiveMeter: "EVENT HORIZON",
    passive: { name: "Weightless", desc: "Falls slowly and resists small knockbacks while hovering." },
    abilities: [
      { name: "Null Bolt", desc: "Accelerating void dart that picks up speed down the lane.", cd: 0.6 },
      { name: "Graviton Orb", desc: "Pulling, slowing gravity sphere; recast to detonate early.", cd: 9 },
      { name: "Repulse", desc: "6 m telekinetic shockwave strong enough to ring enemies into the rift.", cd: 12 },
      { name: "Inversion", desc: "Suspends enemies within 4 m helplessly aloft for 1 s.", cd: 13 },
      { name: "Singularity", desc: "3.5 s black hole (r 9 m) pulling enemies, debris and tearing terrain.", cd: 85 },
    ],
  },
]);

export const FALLBACK_AUGMENTS = Object.freeze([
  { id: "rift_edge", name: "Rift-Forged Edge", desc: "+18% ability power; ring-outs restore 35% max HP.", rarity: 2 },
  { id: "bastion_plate", name: "Basalt Plating", desc: "+140 max HP and +12 armour while near craters.", rarity: 1 },
  { id: "quick_step", name: "Quicksilver Stride", desc: "Dash cooldown reduced by 2.0 s and grants 1.5 s haste.", rarity: 1 },
  { id: "crater_surge", name: "Seismic Cascade", desc: "Terrain craters expand 25% wider and deal bonus rubble damage.", rarity: 2 },
  { id: "iron_will", name: "Unbroken Oath", desc: "Crowd-control durations reduced by 30%; +10% move speed.", rarity: 0 },
  { id: "blood_tide", name: "Siphon Engine", desc: "Heal for 14% of hero damage dealt; shields decay 40% slower.", rarity: 1 },
  { id: "overclock", name: "Chrono Capacitor", desc: "Basic abilities recharge 18% faster after landing a basic hit.", rarity: 2 },
  { id: "titan_bane", name: "Colossus Breaker", desc: "+25% damage to structures, shields and the Rift Titan.", rarity: 0 },
  { id: "sky_anchor", name: "Aether Stabiliser", desc: "Double-jump height +20%; take 20% less damage while airborne.", rarity: 0 },
]);

export function hexColor(num, fallback = "#c9a65b") {
  if (typeof num === "string") return num;
  if (typeof num !== "number" || Number.isNaN(num)) return fallback;
  return "#" + (num & 0xffffff).toString(16).padStart(6, "0");
}

export function mergeGameData(raw) {
  const rawHeroes = Array.isArray(raw?.heroes) ? raw.heroes : [];
  const heroes = FALLBACK_HEROES.map((fb, idx) => {
    const src = rawHeroes[idx] || rawHeroes.find((h) => h.id === fb.id) || {};
    const abilities = fb.abilities.map((fab, k) => {
      const sab = src.abilities?.[k] || {};
      const hasRealName = sab.name && !["Basic", "One", "Two", "Three", "Ultimate"].includes(sab.name);
      return {
        name: hasRealName ? sab.name : fab.name,
        desc: sab.desc || fab.desc,
        cd: typeof sab.cd === "number" && sab.cd > 0 && hasRealName ? sab.cd : fab.cd,
      };
    });
    return {
      id: src.id || fb.id,
      name: src.name || fb.name,
      title: src.title || fb.title,
      role: src.role || fb.role,
      blurb: src.blurb || fb.blurb,
      difficulty: src.difficulty || fb.difficulty,
      ranged: typeof src.ranged === "boolean" ? src.ranged : fb.ranged,
      color: hexColor(src.color ?? fb.color),
      accent: hexColor(src.accent ?? fb.accent),
      passiveMeter: fb.passiveMeter,
      passive: {
        name: src.passive?.name || fb.passive.name,
        desc: src.passive?.desc || fb.passive.desc,
      },
      abilities,
    };
  });

  const rawAugs = Array.isArray(raw?.augments) ? raw.augments : [];
  const hasRealAugs = rawAugs.length > 1 || (rawAugs.length === 1 && rawAugs[0].id !== "placeholder");
  const augments = hasRealAugs
    ? rawAugs.map((a, i) => ({
        id: a.id || `aug_${i}`,
        name: a.name || `Augment ${i + 1}`,
        desc: a.desc || "",
        rarity: typeof a.rarity === "number" ? a.rarity : 0,
      }))
    : FALLBACK_AUGMENTS.map((a) => ({ ...a }));

  return { heroes, augments };
}

export function formatClock(seconds) {
  const s = Math.max(0, Math.floor(seconds || 0));
  const m = Math.floor(s / 60);
  const r = s % 60;
  return `${String(m).padStart(2, "0")}:${String(r).padStart(2, "0")}`;
}
