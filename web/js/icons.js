// Original inline SVG heraldic-industrial emblems for all 10 heroes, all 50 hero abilities,
// universal dash, statuses, teams (colour-blind-safe shapes), UI chrome, and controller glyphs.

const S40 = (body, cls = "sg-ico") =>
  `<svg class="${cls}" viewBox="0 0 40 40" fill="none" aria-hidden="true">${body}</svg>`;

const S24 = (body, cls = "sg-ico-sm") =>
  `<svg class="${cls}" viewBox="0 0 24 24" fill="none" aria-hidden="true">${body}</svg>`;

// ---------- 10 Hero Emblems (bold silhouettes readable at 24px..64px) ----------
export const HERO_EMBLEMS = {
  // 0 Brakka: Horned basalt helm + molten crack + ram brow
  brakka: S40(`
    <path d="M5 10L11 16L13 11L20 9L27 11L29 16L35 10L33 21L28 32H12L7 21L5 10Z" fill="currentColor" fill-opacity=".22" stroke="currentColor" stroke-width="2.2" stroke-linejoin="miter"/>
    <path d="M12 19L17 22H23L28 19" stroke="currentColor" stroke-width="2.4"/>
    <path d="M20 9V17M16 26L20 30L24 26" stroke="var(--accent-ico, #ff7a1e)" stroke-width="2.4"/>
    <path d="M13 21H17V24H13Z M23 21H27V24H23Z" fill="var(--accent-ico, #ff7a1e)"/>
  `),
  // 1 Nyx Varrow: Pointed hood cowl + twin glowing eyes + crossed crescent blades
  nyx: S40(`
    <path d="M20 4L33 19L29 35L20 30L11 35L7 19L20 4Z" fill="currentColor" fill-opacity=".22" stroke="currentColor" stroke-width="2.2"/>
    <path d="M20 9L27 20L20 27L13 20L20 9Z" fill="#090a0f" stroke="currentColor" stroke-width="1.6"/>
    <path d="M15 19L18.5 20.5L15.5 22Z M25 19L21.5 20.5L24.5 22Z" fill="var(--accent-ico, #9b5cff)"/>
    <path d="M8 29C14 33 26 33 32 29" stroke="var(--accent-ico, #9b5cff)" stroke-width="2.2" stroke-linecap="square"/>
  `),
  // 2 Cinder-9: Riveted furnace boiler + twin smokestacks + glowing furnace grille
  cinder9: S40(`
    <path d="M11 6H15V13H11Z M25 6H29V13H25Z" fill="currentColor" fill-opacity=".35" stroke="currentColor" stroke-width="2"/>
    <path d="M9 13H31L34 21L30 34H10L6 21L9 13Z" fill="currentColor" fill-opacity=".2" stroke="currentColor" stroke-width="2.2"/>
    <rect x="13" y="18" width="14" height="10" fill="var(--accent-ico, #ffd23c)" fill-opacity=".22" stroke="var(--accent-ico, #ffd23c)" stroke-width="2"/>
    <path d="M17 18V28M20 18V28M23 18V28" stroke="var(--accent-ico, #ffd23c)" stroke-width="2"/>
  `),
  // 3 Odessa Quill: Brass astronomical crosshair monocle + rail lance + hat plume sweep
  odessa: S40(`
    <circle cx="20" cy="20" r="12" fill="currentColor" fill-opacity=".16" stroke="currentColor" stroke-width="2.2"/>
    <circle cx="20" cy="20" r="5" stroke="var(--accent-ico, #5fe3ff)" stroke-width="2.2"/>
    <path d="M20 4V11M20 29V36M4 20H11M29 20H36" stroke="currentColor" stroke-width="2.2"/>
    <path d="M9 9L31 31" stroke="var(--accent-ico, #5fe3ff)" stroke-width="2.2"/>
    <circle cx="20" cy="20" r="2" fill="var(--accent-ico, #5fe3ff)"/>
  `),
  // 4 Thorne: Crowned antlers + glowing sap lantern diamond
  thorne: S40(`
    <path d="M13 21L7 12L10 6M10 14L14 10M27 21L33 12L30 6M30 14L26 10" stroke="currentColor" stroke-width="2.4" stroke-linecap="square"/>
    <path d="M20 12L28 23L20 35L12 23L20 12Z" fill="currentColor" fill-opacity=".22" stroke="currentColor" stroke-width="2.2"/>
    <path d="M20 17L24 23L20 29L16 23L20 17Z" fill="var(--accent-ico, #b6f05a)"/>
  `),
  // 5 Volta Reyes: Three orbiting tesla rings + central jagged bolt
  volta: S40(`
    <ellipse cx="20" cy="20" rx="14" ry="6" transform="rotate(-32 20 20)" stroke="currentColor" stroke-width="2" stroke-opacity=".85"/>
    <ellipse cx="20" cy="20" rx="14" ry="6" transform="rotate(32 20 20)" stroke="currentColor" stroke-width="2" stroke-opacity=".85"/>
    <path d="M23 5L12 21H20L17 35L28 19H20L23 5Z" fill="var(--accent-ico, #a8ecff)" stroke="#090c12" stroke-width="1.2"/>
  `),
  // 6 Grimshaw: Heavy ship anchor + spectral lantern core
  grimshaw: S40(`
    <circle cx="20" cy="9" r="3.5" stroke="currentColor" stroke-width="2.2"/>
    <path d="M20 13V33M12 16H28" stroke="currentColor" stroke-width="2.6"/>
    <path d="M8 23C8 30 13.5 34 20 34C26.5 34 32 30 32 23" stroke="currentColor" stroke-width="2.6"/>
    <path d="M6 25L9 21L12 25M28 25L31 21L34 25" stroke="currentColor" stroke-width="2.2"/>
    <path d="M20 19L23.5 24L20 29L16.5 24L20 19Z" fill="var(--accent-ico, #5affb4)"/>
  `),
  // 7 Kitsura: Sharp kitsune mask + spirit-fire twin marks
  kitsura: S40(`
    <path d="M8 7L16 14H24L32 7L30 22L20 35L10 22L8 7Z" fill="currentColor" fill-opacity=".22" stroke="currentColor" stroke-width="2.2" stroke-linejoin="miter"/>
    <path d="M13 19L18 22L13 23Z M27 19L22 22L27 23Z" fill="var(--accent-ico, #6fb7ff)"/>
    <path d="M20 14V26M16 28L20 32L24 28" stroke="var(--accent-ico, #6fb7ff)" stroke-width="2.2"/>
  `),
  // 8 Pip Sprocket: Oversized demolition goggles + rocket fuse spark
  pip: S40(`
    <circle cx="13.5" cy="21" r="7" fill="currentColor" fill-opacity=".22" stroke="currentColor" stroke-width="2.4"/>
    <circle cx="26.5" cy="21" r="7" fill="currentColor" fill-opacity=".22" stroke="currentColor" stroke-width="2.4"/>
    <circle cx="13.5" cy="21" r="2.8" fill="var(--accent-ico, #7fe0b0)"/>
    <circle cx="26.5" cy="21" r="2.8" fill="var(--accent-ico, #7fe0b0)"/>
    <path d="M18 11L20 5L22 11L27 8L23 13H17L13 8L18 11Z" fill="var(--accent-ico, #f2c21a)"/>
    <path d="M15 32H25" stroke="currentColor" stroke-width="2.4"/>
  `),
  // 9 Seraph Null: Broken halo + six wing blades + event-horizon singularity
  seraph: S40(`
    <path d="M11 9C15 5 25 5 29 9" stroke="currentColor" stroke-width="2.2" stroke-dasharray="6 3"/>
    <path d="M4 17L13 20L4 23M6 12L14 18M6 28L14 22M36 17L27 20L36 23M34 12L26 18M34 28L26 22" stroke="currentColor" stroke-width="2"/>
    <circle cx="20" cy="21" r="6.5" fill="#06060b" stroke="var(--accent-ico, #ff4fd8)" stroke-width="2.4"/>
    <circle cx="20" cy="21" r="2.2" fill="var(--accent-ico, #ff4fd8)"/>
  `),
};

// ---------- 50 Hero Ability Emblems (5 per hero: B, 1, 2, 3, U) ----------
export const ABILITY_EMBLEMS = {
  brakka: [
    // B Ram Jab: heavy iron gauntlet fist impact
    S40(`<path d="M8 22L16 14H28L33 20L27 28H15L8 22Z" fill="currentColor" fill-opacity=".28" stroke="currentColor" stroke-width="2.2"/><path d="M29 11L35 15M32 23H37M28 31L34 29" stroke="var(--accent-ico,#ff7a1e)" stroke-width="2.4"/>`),
    // 1 Ground Splitter: jagged fault line + upward knockup chevrons
    S40(`<path d="M5 29L15 24L19 29L26 22L35 28" stroke="currentColor" stroke-width="2.4"/><path d="M20 7L13 16H17V23H23V16H27L20 7Z" fill="var(--accent-ico,#ff7a1e)" fill-opacity=".85"/>`),
    // 2 Bulwark: curved basalt monolith wall
    S40(`<path d="M6 28C11 16 29 16 34 28V33H6V28Z" fill="currentColor" fill-opacity=".28" stroke="currentColor" stroke-width="2.4"/><path d="M13 19V33M20 17V33M27 19V33" stroke="var(--accent-ico,#ff7a1e)" stroke-width="2"/>`),
    // 3 Wrecking Run: forward ramming chevron smashing brick wall
    S40(`<path d="M6 14H19L26 20L19 26H6L12 20L6 14Z" fill="currentColor" fill-opacity=".35" stroke="currentColor" stroke-width="2.2"/><path d="M27 9L34 14M29 20H36M27 31L34 26" stroke="var(--accent-ico,#ff7a1e)" stroke-width="2.5"/>`),
    // U Worldbreaker: meteor slam + giant crater shockwave
    S40(`<path d="M20 5L25 18H15L20 5Z" fill="var(--accent-ico,#ff7a1e)"/><ellipse cx="20" cy="27" rx="14" ry="6" stroke="currentColor" stroke-width="2.4"/><path d="M11 24L6 17M29 24L34 17M20 21V33" stroke="var(--accent-ico,#ff7a1e)" stroke-width="2.2"/>`),
  ],
  nyx: [
    // B Twin Crescents: crossed twin curved blades
    S40(`<path d="M10 31C8 19 16 9 29 9C22 14 19 21 19 31H10Z" fill="currentColor" fill-opacity=".3" stroke="currentColor" stroke-width="2"/><path d="M30 31C32 19 24 9 11 9" stroke="var(--accent-ico,#9b5cff)" stroke-width="2.4"/>`),
    // 1 Shadow Lunge: piercing dagger dash arrow
    S40(`<path d="M6 30L33 10L25 27L21 20L6 30Z" fill="var(--accent-ico,#9b5cff)" fill-opacity=".45" stroke="currentColor" stroke-width="2.2"/><path d="M6 21L15 15" stroke="currentColor" stroke-width="2"/>`),
    // 2 Glaive Fan: 5 fanned crescent blades
    S40(`<path d="M20 33L7 17M20 33L13 10M20 33L20 7M20 33L27 10M20 33L33 17" stroke="currentColor" stroke-width="2.2"/><path d="M8 14C14 8 26 8 32 14" stroke="var(--accent-ico,#9b5cff)" stroke-width="2.6"/>`),
    // 3 Smoke Veil: vanishing cloak silhouette + mist curls
    S40(`<path d="M10 31C10 18 14 9 20 9C26 9 30 18 30 31" stroke="currentColor" stroke-width="2.2" stroke-dasharray="4 3"/><path d="M7 24C12 20 17 26 22 22C26 19 30 23 34 20" stroke="var(--accent-ico,#9b5cff)" stroke-width="2.4"/>`),
    // U Eventide: hex star of 6 crossing strikes
    S40(`<path d="M7 13L33 27M33 13L7 27M20 5V35" stroke="var(--accent-ico,#9b5cff)" stroke-width="2.4"/><circle cx="20" cy="20" r="9" stroke="currentColor" stroke-width="2.2"/>`),
  ],
  cinder9: [
    // B Flame Jet: sweeping flame cone
    S40(`<path d="M7 22L29 10C33 15 33 25 29 30L7 22Z" fill="var(--accent-ico,#ffd23c)" fill-opacity=".35" stroke="currentColor" stroke-width="2.2"/><path d="M14 22L27 16M14 22L27 24" stroke="var(--accent-ico,#ffd23c)" stroke-width="2.2"/>`),
    // 1 Magma Mortar: arcing shell + blazing impact pool
    S40(`<path d="M7 28C10 12 22 9 30 19" stroke="currentColor" stroke-width="2.2" stroke-dasharray="4 3"/><circle cx="30" cy="21" r="4" fill="var(--accent-ico,#ffd23c)"/><ellipse cx="26" cy="30" rx="9" ry="3.5" stroke="currentColor" stroke-width="2.2"/>`),
    // 2 Slag Vent: radial pressurized burst ring
    S40(`<circle cx="20" cy="20" r="6" fill="var(--accent-ico,#ffd23c)" fill-opacity=".45" stroke="currentColor" stroke-width="2.2"/><path d="M20 5V11M20 29V35M5 20H11M29 20H35M9 9L14 14M26 26L31 31M31 9L26 14M14 26L9 31" stroke="currentColor" stroke-width="2.2"/>`),
    // 3 Jet Boost: upward thruster arc + exhaust plume
    S40(`<path d="M11 30C12 18 19 10 31 10" stroke="currentColor" stroke-width="2.6"/><path d="M24 6L33 10L27 17" stroke="currentColor" stroke-width="2.4"/><path d="M8 34L14 25L19 32" fill="var(--accent-ico,#ffd23c)" fill-opacity=".75"/>`),
    // U Meltdown: heavy horizontal molten beam + trench
    S40(`<rect x="5" y="15" width="30" height="10" fill="var(--accent-ico,#ffd23c)" fill-opacity=".4" stroke="currentColor" stroke-width="2.2"/><path d="M5 20H35" stroke="var(--accent-ico,#ffd23c)" stroke-width="3"/><path d="M11 10L16 15M24 10L29 15M11 30L16 25M24 30L29 25" stroke="currentColor" stroke-width="2"/>`),
  ],
  odessa: [
    // B Rail Lance: thin precise railgun bolt + diamond sight
    S40(`<path d="M5 20H35" stroke="var(--accent-ico,#5fe3ff)" stroke-width="3"/><path d="M20 11L29 20L20 29L11 20L20 11Z" stroke="currentColor" stroke-width="2.2"/>`),
    // 1 Piercing Verdict: lance piercing through two wall barriers
    S40(`<path d="M15 7V33M25 7V33" stroke="currentColor" stroke-width="2.8" stroke-dasharray="7 6"/><path d="M4 20H36M29 14L36 20L29 26" stroke="var(--accent-ico,#5fe3ff)" stroke-width="2.6"/>`),
    // 2 Gravity Snare: astrolabe trap pulling inward
    S40(`<circle cx="20" cy="20" r="11" stroke="currentColor" stroke-width="2.2"/><circle cx="20" cy="20" r="4" fill="var(--accent-ico,#5fe3ff)"/><path d="M6 6L13 13M34 6L27 13M6 34L13 27M34 34L27 27" stroke="var(--accent-ico,#5fe3ff)" stroke-width="2.2"/>`),
    // 3 Recoil Vault: backward vaulted arc + ground blast
    S40(`<path d="M31 28C26 14 14 12 8 18" stroke="currentColor" stroke-width="2.4"/><path d="M14 12L7 19L15 22" stroke="currentColor" stroke-width="2.2"/><path d="M26 32L31 25L35 32Z" fill="var(--accent-ico,#5fe3ff)"/>`),
    // U Heavenfall: vertical orbital pillar beam + ring
    S40(`<rect x="16" y="4" width="8" height="25" fill="var(--accent-ico,#5fe3ff)" fill-opacity=".45" stroke="var(--accent-ico,#5fe3ff)" stroke-width="2"/><ellipse cx="20" cy="30" rx="13" ry="5" stroke="currentColor" stroke-width="2.4"/>`),
  ],
  thorne: [
    // B Spirit Seed: glowing winged seed bolt
    S40(`<path d="M20 7C27 14 27 25 20 33C13 25 13 14 20 7Z" fill="var(--accent-ico,#b6f05a)" fill-opacity=".4" stroke="currentColor" stroke-width="2.2"/><circle cx="20" cy="20" r="3" fill="var(--accent-ico,#b6f05a)"/>`),
    // 1 Briar Line: thorny spiked vine wave
    S40(`<path d="M5 27L13 19L19 25L27 15L35 21" stroke="currentColor" stroke-width="2.6"/><path d="M13 19V11M27 15V8M19 25V33" stroke="var(--accent-ico,#b6f05a)" stroke-width="2.4"/>`),
    // 2 Bloom: sacred healing cross + circular canopy
    S40(`<circle cx="20" cy="20" r="12" fill="var(--accent-ico,#b6f05a)" fill-opacity=".22" stroke="currentColor" stroke-width="2.2"/><path d="M20 12V28M12 20H28" stroke="var(--accent-ico,#b6f05a)" stroke-width="3.2"/>`),
    // 3 Livingwall: sprouting palisade wall
    S40(`<path d="M9 32V16L13 11L17 16V32M17 32V13L20 8L23 13V32M23 32V16L27 11L31 16V32" fill="currentColor" fill-opacity=".24" stroke="currentColor" stroke-width="2"/><path d="M6 32H34" stroke="var(--accent-ico,#b6f05a)" stroke-width="2.6"/>`),
    // U Overgrowth: grand radiant tree crest + expanding rings
    S40(`<circle cx="20" cy="20" r="14" stroke="var(--accent-ico,#b6f05a)" stroke-width="2" stroke-dasharray="5 3"/><path d="M20 31V11M20 20L12 14M20 20L28 14M20 25L13 23M20 25L27 23" stroke="currentColor" stroke-width="2.4"/>`),
  ],
  volta: [
    // B Arc Lash: forked chain lightning whip
    S40(`<path d="M6 28L16 18L19 23L33 9M19 23L29 27" stroke="var(--accent-ico,#a8ecff)" stroke-width="2.8" stroke-linejoin="miter"/>`),
    // 1 Ball Lightning: crackling plasma sphere
    S40(`<circle cx="20" cy="20" r="8" fill="var(--accent-ico,#a8ecff)" fill-opacity=".4" stroke="currentColor" stroke-width="2.4"/><path d="M20 5L18 11M20 35L22 29M5 20L11 18M35 20L29 22M10 10L14 14M30 30L26 26" stroke="var(--accent-ico,#a8ecff)" stroke-width="2.2"/>`),
    // 2 Thunder Step: blink bolt between two nodes
    S40(`<circle cx="10" cy="28" r="4" stroke="currentColor" stroke-width="2"/><circle cx="30" cy="12" r="4" fill="var(--accent-ico,#a8ecff)" stroke="currentColor" stroke-width="2"/><path d="M13 25L18 17L22 21L27 15" stroke="var(--accent-ico,#a8ecff)" stroke-width="2.6"/>`),
    // 3 Conductor: energized speed chevrons + coil
    S40(`<path d="M9 12L17 20L9 28M18 12L26 20L18 28M27 12L35 20L27 28" stroke="var(--accent-ico,#a8ecff)" stroke-width="2.6"/>`),
    // U Thunderdome: electrified dome cage + bolts
    S40(`<path d="M6 29C6 16 12 9 20 9C28 9 34 16 34 29H6Z" fill="currentColor" fill-opacity=".2" stroke="currentColor" stroke-width="2.2"/><path d="M17 12L13 21H19L16 28M25 12L22 19H27L24 27" stroke="var(--accent-ico,#a8ecff)" stroke-width="2.2"/>`),
  ],
  grimshaw: [
    // B Anchor Swing: heavy crescent cleave
    S40(`<path d="M8 29C12 13 24 9 33 15" stroke="currentColor" stroke-width="3.2"/><path d="M14 31C18 19 26 16 32 20" stroke="var(--accent-ico,#5affb4)" stroke-width="2.2"/>`),
    // 1 Keelhaul: barbed hook + chain link
    S40(`<path d="M7 32L22 17" stroke="currentColor" stroke-width="2.4" stroke-dasharray="4 3"/><path d="M22 17C26 13 32 15 32 20C32 25 26 27 22 24" stroke="var(--accent-ico,#5affb4)" stroke-width="2.8"/><path d="M22 11L31 11L27 19" stroke="currentColor" stroke-width="2.2"/>`),
    // 2 Broadside: 5 cannonballs firing in spread
    S40(`<circle cx="29" cy="10" r="2.6" fill="var(--accent-ico,#5affb4)"/><circle cx="32" cy="16" r="2.6" fill="currentColor"/><circle cx="33" cy="22" r="2.6" fill="var(--accent-ico,#5affb4)"/><circle cx="31" cy="28" r="2.6" fill="currentColor"/><path d="M6 20L24 12M6 20L26 21M6 20L24 29" stroke="currentColor" stroke-width="2"/>`),
    // 3 Dead Man's Rum: armored skull flask + shield rim
    S40(`<path d="M16 7H24V12L29 18V32H11V18L16 12V7Z" fill="currentColor" fill-opacity=".25" stroke="currentColor" stroke-width="2.2"/><path d="M20 18V28M15 23H25" stroke="var(--accent-ico,#5affb4)" stroke-width="2.6"/>`),
    // U The Last Voyage: ghost galleon prow + tattered sails
    S40(`<path d="M20 6V25M20 8L31 15L20 20M20 11L11 16L20 21" fill="var(--accent-ico,#5affb4)" fill-opacity=".35" stroke="var(--accent-ico,#5affb4)" stroke-width="2"/><path d="M7 26H33L28 33H12L7 26Z" fill="currentColor" fill-opacity=".3" stroke="currentColor" stroke-width="2.2"/>`),
  ],
  kitsura: [
    // B Odachi Forms: sweeping long katana arc
    S40(`<path d="M7 31L33 9" stroke="currentColor" stroke-width="2.8"/><path d="M12 10C22 11 29 18 30 28" stroke="var(--accent-ico,#6fb7ff)" stroke-width="2.4"/>`),
    // 1 Crossing Cut: twin X slash marks
    S40(`<path d="M8 10L32 30M32 10L8 30" stroke="var(--accent-ico,#6fb7ff)" stroke-width="3"/><path d="M6 20H14M26 20H34" stroke="currentColor" stroke-width="2"/>`),
    // 2 Mirror Guard: diamond mirror shield + reflected ray
    S40(`<path d="M20 6L32 20L20 34L8 20L20 6Z" fill="currentColor" fill-opacity=".22" stroke="currentColor" stroke-width="2.4"/><path d="M9 13L18 20L9 27" stroke="var(--accent-ico,#6fb7ff)" stroke-width="2.4"/>`),
    // 3 Foxfire: 3 orbiting spirit flame wisps
    S40(`<path d="M20 7C23 11 23 15 20 17C17 15 17 11 20 7Z M11 21C14 25 14 29 11 31C8 29 8 25 11 21Z M29 21C32 25 32 29 29 31C26 29 26 25 29 21Z" fill="var(--accent-ico,#6fb7ff)" stroke="currentColor" stroke-width="1.6"/>`),
    // U Ninefold Severance: radiant cone of intersecting slashes
    S40(`<path d="M6 32L34 10M10 34L34 18M6 24L26 8M14 10L32 28M8 16L26 34" stroke="var(--accent-ico,#6fb7ff)" stroke-width="2.2"/><path d="M20 6L24 12H16L20 6Z" fill="currentColor"/>`),
  ],
  pip: [
    // B Boomtube: stubby demolition rocket
    S40(`<path d="M9 31L16 24M14 20L29 8L32 11L20 26L14 20Z" fill="currentColor" fill-opacity=".3" stroke="currentColor" stroke-width="2.2"/><path d="M24 12L28 16" stroke="var(--accent-ico,#7fe0b0)" stroke-width="2.4"/>`),
    // 1 Clusterfun: central bomb splitting into 5 bomblets
    S40(`<circle cx="20" cy="20" r="5" fill="var(--accent-ico,#f2c21a)" stroke="currentColor" stroke-width="2"/><circle cx="20" cy="8" r="2.4" fill="currentColor"/><circle cx="31" cy="16" r="2.4" fill="currentColor"/><circle cx="27" cy="30" r="2.4" fill="currentColor"/><circle cx="13" cy="30" r="2.4" fill="currentColor"/><circle cx="9" cy="16" r="2.4" fill="currentColor"/>`),
    // 2 Rocket Jump: upward blast arc + ground crater
    S40(`<path d="M20 7L27 16H22V25H18V16H13L20 7Z" fill="var(--accent-ico,#7fe0b0)"/><path d="M8 31C14 27 26 27 32 31" stroke="currentColor" stroke-width="2.6"/>`),
    // 3 Sentry Bot: tripod turret barrel
    S40(`<rect x="12" y="13" width="16" height="10" fill="currentColor" fill-opacity=".28" stroke="currentColor" stroke-width="2.2"/><path d="M28 18H36M14 23L9 33M26 23L31 33M20 23V33" stroke="currentColor" stroke-width="2.2"/><circle cx="20" cy="18" r="2.5" fill="var(--accent-ico,#7fe0b0)"/>`),
    // U The Big One: nuclear hazard warhead / mushroom blast
    S40(`<path d="M11 22C11 13 15 8 20 8C25 8 29 13 29 22H11Z" fill="var(--accent-ico,#f2c21a)" fill-opacity=".4" stroke="currentColor" stroke-width="2.2"/><path d="M16 22V32M24 22V32M8 32H32" stroke="currentColor" stroke-width="2.4"/>`),
  ],
  seraph: [
    // B Null Bolt: sleek geometric dart + acceleration trail
    S40(`<path d="M34 20L14 12L18 20L14 28L34 20Z" fill="var(--accent-ico,#ff4fd8)" fill-opacity=".45" stroke="currentColor" stroke-width="2.2"/><path d="M5 20H13" stroke="currentColor" stroke-width="2.4"/>`),
    // 1 Graviton Orb: concentric gravity vortex
    S40(`<circle cx="20" cy="20" r="12" stroke="currentColor" stroke-width="2" stroke-dasharray="5 3"/><circle cx="20" cy="20" r="6" fill="#07070c" stroke="var(--accent-ico,#ff4fd8)" stroke-width="2.6"/>`),
    // 2 Repulse: outward shockwave rings
    S40(`<path d="M14 12L6 20L14 28M26 12L34 20L26 28" stroke="var(--accent-ico,#ff4fd8)" stroke-width="2.8"/><circle cx="20" cy="20" r="4" fill="currentColor"/>`),
    // 3 Inversion: levitation pillar lifting geometric block
    S40(`<path d="M12 17L20 9L28 17H23V24H17V17H12Z" fill="var(--accent-ico,#ff4fd8)" fill-opacity=".45" stroke="currentColor" stroke-width="2.2"/><path d="M9 31H31" stroke="currentColor" stroke-width="2.4"/>`),
    // U Singularity: black hole accretion ring + vertical lensing
    S40(`<ellipse cx="20" cy="20" rx="15" ry="5" stroke="var(--accent-ico,#ff4fd8)" stroke-width="2.4"/><circle cx="20" cy="20" r="7" fill="#05050a" stroke="currentColor" stroke-width="2.2"/><path d="M20 5V12M20 28V35" stroke="var(--accent-ico,#ff4fd8)" stroke-width="2"/>`),
  ],
};

// Universal Dash emblem (Slot 5 for every hero)
export const DASH_EMBLEM = S40(`
  <path d="M7 13L15 20L7 27" stroke="currentColor" stroke-width="2.4" stroke-opacity=".55"/>
  <path d="M15 11L25 20L15 29" stroke="currentColor" stroke-width="2.6"/>
  <path d="M24 11L34 20L24 29" stroke="var(--accent-ico,#e2c278)" stroke-width="3"/>
`);

// Colour-blind-safe Team Emblems:
// Blue (Azure Pact) = Diamond Shield Crest
// Red (Ember Host) = Spiked Hex / Flame Crest
export const TEAM_EMBLEMS = {
  0: S24(`<path d="M12 2L21 12L12 22L3 12L12 2Z" fill="currentColor" fill-opacity=".28" stroke="currentColor" stroke-width="2"/><path d="M12 7L16.5 12L12 17L7.5 12L12 7Z" fill="currentColor"/>`, "team-shape team-shape-blue"),
  1: S24(`<path d="M12 2L16 6L22 6L20 12L22 18L16 18L12 22L8 18L2 18L4 12L2 6L8 6L12 2Z" fill="currentColor" fill-opacity=".28" stroke="currentColor" stroke-width="1.8"/><circle cx="12" cy="12" r="3.4" fill="currentColor"/>`, "team-shape team-shape-red"),
  2: S24(`<path d="M12 2L15 9L22 12L15 15L12 22L9 15L2 12L9 9L12 2Z" fill="currentColor"/>`, "team-shape team-shape-neutral"),
};

// Status glyphs
export const STATUS_ICONS = {
  stun: S24(`<path d="M12 3L14.5 9.5L21 12L14.5 14.5L12 21L9.5 14.5L3 12L9.5 9.5L12 3Z" stroke="currentColor" stroke-width="2"/>`),
  root: S24(`<path d="M5 19L12 5L19 19M8 14H16" stroke="currentColor" stroke-width="2.2"/>`),
  slow: S24(`<path d="M12 4V18M7 13L12 18L17 13" stroke="currentColor" stroke-width="2.2"/>`),
  haste: S24(`<path d="M6 17L12 12L6 7M13 17L19 12L13 7" stroke="currentColor" stroke-width="2.2"/>`),
  burn: S24(`<path d="M12 3C16 8 18 11 18 15A6 6 0 0 1 6 15C6 11 9 8 12 3Z" fill="currentColor" fill-opacity=".35" stroke="currentColor" stroke-width="2"/>`),
  armor: S24(`<path d="M12 3L20 6V12C20 16.5 16.5 19.5 12 21C7.5 19.5 4 16.5 4 12V6L12 3Z" fill="currentColor" fill-opacity=".25" stroke="currentColor" stroke-width="2"/>`),
  stealth: S24(`<path d="M3 12C6 7 18 7 21 12C18 17 6 17 3 12Z" stroke="currentColor" stroke-width="2" stroke-dasharray="3 2"/><circle cx="12" cy="12" r="2.5" fill="currentColor"/>`),
  untargetable: S24(`<circle cx="12" cy="12" r="8" stroke="currentColor" stroke-width="2" stroke-dasharray="4 3"/><circle cx="12" cy="12" r="3" fill="currentColor"/>`),
  airborne: S24(`<path d="M12 19V6M7 11L12 6L17 11" stroke="currentColor" stroke-width="2.2"/>`),
  regen: S24(`<path d="M12 5V19M5 12H19" stroke="currentColor" stroke-width="2.6"/>`),
  as: S24(`<path d="M14 3L6 13H12L10 21L18 11H12L14 3Z" fill="currentColor"/>`),
  parry: S24(`<path d="M12 3L20 12L12 21L4 12L12 3Z" stroke="currentColor" stroke-width="2.2"/>`),
  lowgrav: S24(`<circle cx="12" cy="9" r="4" stroke="currentColor" stroke-width="2"/><path d="M6 19H18" stroke="currentColor" stroke-width="2"/>`),
  empower: S24(`<path d="M12 3L15 10H21L16 14L18 21L12 17L6 21L8 14L3 10H9L12 3Z" stroke="currentColor" stroke-width="1.8"/>`),
  shield: S24(`<path d="M12 3L20 6V12C20 16.5 16.5 19.5 12 21C7.5 19.5 4 16.5 4 12V6L12 3Z" stroke="currentColor" stroke-width="2.2"/>`),
};

// UI Chrome icons (no emoji anywhere!)
export const UI_ICONS = {
  brand: S40(`
    <path d="M20 3L35 12V28L20 37L5 28V12L20 3Z" fill="none" stroke="currentColor" stroke-width="2"/>
    <path d="M20 8L29 14V26L20 32L11 26V14L20 8Z" fill="currentColor" fill-opacity=".14" stroke="currentColor" stroke-width="1.5"/>
    <path d="M20 5V35M12 15L20 20L28 15" stroke="var(--gold, #d8b467)" stroke-width="2.2"/>
  `, "brand-crest"),
  solo: S24(`<path d="M12 3L20 12L12 21L4 12L12 3Z" stroke="currentColor" stroke-width="2"/><path d="M10 9L16 12L10 15V9Z" fill="currentColor"/>`),
  friends: S24(`<circle cx="9" cy="9" r="3" stroke="currentColor" stroke-width="2"/><circle cx="16.5" cy="10" r="2.5" stroke="currentColor" stroke-width="1.8"/><path d="M3.5 19C3.5 15.8 6 14 9 14C12 14 14.5 15.8 14.5 19M14.5 19C14.5 16.6 16 15.2 18 15.2C19.8 15.2 21 16.5 21 19" stroke="currentColor" stroke-width="2"/>`),
  guide: S24(`<path d="M5 4H14L19 9V20H5V4Z" stroke="currentColor" stroke-width="2"/><path d="M14 4V9H19M8 13H16M8 16.5H13" stroke="currentColor" stroke-width="1.8"/>`),
  settings: S24(`<circle cx="12" cy="12" r="3.5" stroke="currentColor" stroke-width="2"/><path d="M12 2.5V5.5M12 18.5V21.5M2.5 12H5.5M18.5 12H21.5M5.3 5.3L7.4 7.4M16.6 16.6L18.7 18.7M18.7 5.3L16.6 7.4M7.4 16.6L5.3 18.7" stroke="currentColor" stroke-width="2"/>`),
  random: S24(`<path d="M4 7H8L15 17H20M17 14L20 17L17 20M4 17H8L10.5 13.5M14 9L15 7H20M17 4L20 7L17 10" stroke="currentColor" stroke-width="2"/>`),
  copy: S24(`<rect x="8" y="8" width="12" height="12" stroke="currentColor" stroke-width="2"/><path d="M16 8V4H4V16H8" stroke="currentColor" stroke-width="2"/>`),
  share: S24(`<circle cx="18" cy="5.5" r="2.5" stroke="currentColor" stroke-width="2"/><circle cx="6" cy="12" r="2.5" stroke="currentColor" stroke-width="2"/><circle cx="18" cy="18.5" r="2.5" stroke="currentColor" stroke-width="2"/><path d="M8.3 10.8L15.7 6.7M8.3 13.2L15.7 17.3" stroke="currentColor" stroke-width="2"/>`),
  check: S24(`<path d="M5 12.5L10 17.5L19 7" stroke="currentColor" stroke-width="2.4"/>`),
  close: S24(`<path d="M6 6L18 18M18 6L6 18" stroke="currentColor" stroke-width="2.2"/>`),
  crown: S24(`<path d="M4 18L6 8L12 13L18 8L20 18H4Z" fill="currentColor" fill-opacity=".28" stroke="currentColor" stroke-width="2"/>`),
  skull: S24(`<path d="M12 3C7.5 3 5 6.2 5 10.2C5 13 6.5 15 8 16V19H16V16C17.5 15 19 13 19 10.2C19 6.2 16.5 3 12 3Z" stroke="currentColor" stroke-width="2"/><circle cx="9.5" cy="10.5" r="1.4" fill="currentColor"/><circle cx="14.5" cy="10.5" r="1.4" fill="currentColor"/><path d="M10 19V16M14 19V16" stroke="currentColor" stroke-width="1.6"/>`),
  ringout: S24(`<path d="M4 8H20M12 10V20M8 16L12 20L16 16" stroke="currentColor" stroke-width="2.2"/><path d="M5 5L8 8M19 5L16 8" stroke="currentColor" stroke-width="1.8"/>`),
  lock: S24(`<rect x="6" y="11" width="12" height="9" stroke="currentColor" stroke-width="2"/><path d="M8.5 11V8A3.5 3.5 0 0 1 15.5 8V11" stroke="currentColor" stroke-width="2"/>`),
  ping: S24(`<path d="M12 3V15M12 3L19 7L12 11" stroke="currentColor" stroke-width="2.2"/><ellipse cx="12" cy="18.5" rx="6" ry="2.2" stroke="currentColor" stroke-width="1.8"/>`),
  jump: S24(`<path d="M12 19V6M6 12L12 6L18 12M5 20H19" stroke="currentColor" stroke-width="2.2"/>`),
  rotate: S24(`<rect x="7" y="3" width="10" height="16" rx="1.5" stroke="currentColor" stroke-width="2"/><path d="M18 14A6 6 0 0 1 11 20M14 20H11V17" stroke="currentColor" stroke-width="2"/>`),
  titan: S24(`<path d="M12 2L17 7L21 5L19 14L12 22L5 14L3 5L7 7L12 2Z" fill="currentColor" fill-opacity=".3" stroke="currentColor" stroke-width="2"/>`),
  tower: S24(`<path d="M7 20V8L5 5H9V7H11V5H13V7H15V5H19L17 8V20H7Z" fill="currentColor" fill-opacity=".3" stroke="currentColor" stroke-width="1.8"/>`),
  damage: S24(`<path d="M12 2L15 9L22 10L16.5 14.5L18 22L12 18L6 22L7.5 14.5L2 10L9 9L12 2Z" stroke="currentColor" stroke-width="2"/>`),
  terrain: S24(`<path d="M3 19L9 9L14 14L17 10L21 19H3Z" stroke="currentColor" stroke-width="2"/><path d="M11 4L13 8M16 4L15 7" stroke="currentColor" stroke-width="1.8"/>`),
  heal: S24(`<path d="M12 4V20M4 12H20" stroke="currentColor" stroke-width="3"/>`),
  fullscreen: S24(`<path d="M4 9V4H9M15 4H20V9M20 15V20H15M9 20H4V15" stroke="currentColor" stroke-width="2.2"/>`),
  volume: S24(`<path d="M4 10H8L13 5V19L8 14H4V10Z" stroke="currentColor" stroke-width="2"/><path d="M16.5 8.5C18 10 18 14 16.5 15.5M19 6C21.5 8.8 21.5 15.2 19 18" stroke="currentColor" stroke-width="2"/>`),
};

// Gamepad glyphs (PlayStation vs Xbox)
export const PAD_GLYPHS = {
  ps: {
    basic: "R2",
    ab1: "L2",
    ab2: "L1",
    ab3: "R1",
    ult: S24(`<path d="M12 5L19 18H5L12 5Z" stroke="currentColor" stroke-width="2.2"/>`, "pad-ico"),
    dash: S24(`<circle cx="12" cy="12" r="7" stroke="currentColor" stroke-width="2.2"/>`, "pad-ico"),
    jump: S24(`<path d="M7 7L17 17M17 7L7 17" stroke="currentColor" stroke-width="2.4"/>`, "pad-ico"),
    ping: "D↓",
    aug1: "D←",
    aug2: "D↑",
    aug3: "D→",
    scoreboard: "PAD",
    menu: "OPT",
  },
  xbox: {
    basic: "RT",
    ab1: "LT",
    ab2: "LB",
    ab3: "RB",
    ult: "Y",
    dash: "B",
    jump: "A",
    ping: "D↓",
    aug1: "D←",
    aug2: "D↑",
    aug3: "D→",
    scoreboard: "VIEW",
    menu: "MENU",
  },
};

export function heroEmblem(heroId) {
  return HERO_EMBLEMS[heroId] || HERO_EMBLEMS.brakka;
}

export function abilityEmblem(heroId, slotIndex) {
  if (slotIndex === 5) return DASH_EMBLEM;
  const list = ABILITY_EMBLEMS[heroId] || ABILITY_EMBLEMS.brakka;
  return list[slotIndex] || list[0];
}
