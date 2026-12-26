# SUNDERGATE: design bible

Third-person hero-brawler. One lane, five versus five, all random, all mid. The lane is a floating
highland bridge between two Gates above a burning rift, and **everything in it can be blown apart**.
The world heals, then dies, then is reborn as something nastier as the match gets deeper.

All names, heroes, looks and text are original. Do not copy characters, names, art, UI or text from any other game.

## Pillars
1. **Two minutes to fun.** Constant fights, short cooldowns, no mana, no shop. Works in a phone lobby.
2. **The ground is a weapon.** Craters, trenches, raised walls, collapsing towers, ring-outs into the rift.
3. **Rebirth.** Destruction is answered by spectacular reconstruction: rubble flies back out of the abyss.
4. **Reads at a glance.** Blue = Azure Pact (cyan-blue rim), Red = Ember Host (orange-red rim). VFX for enemy danger zones are always red-edged; ally zones are cyan-edged.

Current tuned numbers live in the code and in [BALANCE.md](BALANCE.md); the values below are the intent.

## Match flow (10 to 20 minutes, hard cap 20:00)
Lane runs along X. Blue Gate at x = -72, Red Gate at x = +72. Blue pushes +X.
Per team: Outer Tower at |x| = 26, Inner Tower at |x| = 48, Gate (core) at |x| = 72, spawn platform at |x| = 80.
An Inner Tower is invulnerable until its Outer falls; the Gate is invulnerable until the Inner falls. Destroy the enemy Gate to win.

**Depth** drives everything: `depth = minutes + 0.40 * towersDestroyed + 0.015 * totalHeroKills`.

| Epoch | Starts at depth | Layout | Healing |
|---|---|---|---|
| 0 GENESIS | 0 | Lush floating highland bridge about 26 m wide, ruins, side ledges, trees | craters heal after 12 s, over 8 s |
| 1 FRACTURE | 4 | Same bridge torn apart: side islands linked by stone bridges, chokepoints, gaps, dead grass, glowing cracks | heal after 12 s |
| 2 INFERNO | 8 | Volcanic: basalt causeway with a central caldera pit, two paths round it, lava falls | heal after 10 s |
| 3 ASCENSION | 12 | Void-glass and crystal arena, narrow, floating shards, sky torn open | a 9.6 m central spine heals after 5 s; everything else stays broken |

**Sundering (epoch transition)** lasts 10 s: 3 s warning (sky darkens, ground shakes); a blast wave runs
outward from x = 0 to the ends over 2 s, disintegrating the terrain and blocks; airborne heroes float in
low gravity and cannot fall to their deaths; over the last 5 s the new layout assembles from the rift
upward (terrain fills, blocks fly into place). Towers and Gates never lose HP to a Sundering; they hover.
Minions caught in it are destroyed.

At 15:00 **Sudden Death**: respawns capped at 12 s, minions empowered, towers lose armour. From 18:00 both
Gates burn down at an accelerating rate, the healthier Gate wins. At 20:00 the match ends regardless.

**Rift Titan**: neutral giant that climbs out of the rift at the end of the Sunderings into epochs 2 and 3.
Smashes terrain, hits hard. The team that lands the killing blow gets it reborn on their side pushing the lane.

**Pickups**: health relics at x = ±14 and ±38 (respawn 40 s).

**Minions**: wave every 25 s, 3 melee + 2 ranged, plus 1 siege every third wave. They path over the live
terrain, hop gaps up to 3 m, and fall if the ground is blown out from under them. Cap 24 per team.

**Levels**: 1 to 16, team-shared trickle XP plus nearby kills; about level 6 at 4 min and 16 at 13 min. Abilities all available
from level 1 except the ultimate (level 5). Stats scale per level.
**Augments**: at levels 3, 6, 9, 12, 15 choose 1 of 3 cards. Offers wait in a queue and never pause the game.
**Death**: respawn 6 s + 1.2 s per level (cap 25). **Ring-out** (falling below y = -14) kills and credits the last enemy who hit you within 6 s.

## Controls
| Action | Mouse/keyboard | PlayStation | Touch |
|---|---|---|---|
| Move / look | WASD / mouse (pointer lock; trackpad works; arrow keys also turn camera) | L stick / R stick | left stick / drag right half |
| Basic attack | LMB (hold) or J | R2 | big fire button (hold; drag to aim) |
| Ability 1 | RMB or K | L2 | button |
| Ability 2 | Q | L1 | button |
| Ability 3 | E | R1 | button |
| Ultimate | R | Triangle | button |
| Jump | Space | Cross | button |
| Dash (every hero, 7 s cooldown) | Shift | Circle | button |
| Pick augment | 1 / 2 / 3 | D-pad left / up / right | tap card |
| Ping | G or middle mouse | D-pad down | button |
| Scoreboard | Tab | Touchpad / Share | tap clock |
| Menu | Esc | Options | gear |

Abilities cast instantly at the crosshair on press. No smart-cast/indicator hold.

## Heroes
Slots: B = basic, 1, 2, 3, U = ultimate, P = passive. Numbers are level 1 starting points; gameplay owns tuning.
Movement speeds are about 6.5 m/s, melee basics reach 3 m, ranged basics 18 to 26 m. Radii in metres, cooldowns in seconds.
"Carve r" means a terrain crater with radius r at the impact, plus block damage. Heroes face +X in model space at yaw 0.

**0 BRAKKA, the Siegebreaker** (Vanguard, melee, 2.6 m tall). Hunched giant of cracked basalt plates over a molten core, one colossal iron battering-ram arm, chain-wrapped shoulders, tiny horned helm. Colours: charcoal, iron, molten orange.
B Ram Jab: 3-hit combo, third hit knocks back. P Rubblehide: standing near fresh craters grants armour. 1 Ground Splitter: shock line 14 m, carve r 1.4 along it, 0.6 s knock-up, cd 7. 2 Bulwark: raises a curved 8 m stone wall for 6 s, cd 14. 3 Wrecking Run: 12 m charge that smashes through walls and blocks and drags the first enemy hero, cd 11. U WORLDBREAKER: leaps to target within 18 m, carve r 7, huge damage and launch, cd 70.

**1 NYX VARROW, the Unlit** (Assassin, melee, 1.8 m). Hooded, faceless void under the cowl with two violet eyes, tattered smoke cape, twin crescent glaives. Colours: ink black, violet, bone.
B Twin Crescents: fast slashes. P First Dark: bonus damage from behind. 1 Shadow Lunge: 9 m dash strike, resets on takedown, cd 8. 2 Glaive Fan: 5 thrown blades in a fan which return, cd 7. 3 Smoke Veil: 2.5 s invisibility and speed, cd 15. U EVENTIDE: vanishes and strikes up to 6 times among enemies within 9 m, untargetable while doing so, cd 65.

**2 CINDER-9, the Walking Furnace** (Bruiser, short range, 2.4 m). Riveted boiler-chested war machine, glowing grille face, twin smokestacks, flamethrower arm and mortar shoulder. Colours: scorched brass, black steel, white-hot yellow.
B Flame Jet: continuous 9 m cone. P Overheat: damage ramps the longer he keeps firing. 1 Magma Mortar: lobbed shell, carve r 3, leaves a 4 s fire pool, cd 6. 2 Slag Vent: 5 m burst that burns and slows, cd 10. 3 Jet Boost: rocket leap 10 m, burns the take-off, cd 12. U MELTDOWN: 3 s sweeping beam 24 m that digs a molten trench (carve r 1.6), cd 75.

**3 ODESSA QUILL, the Long Verdict** (Marksman, 1.75 m). Duelist-astronomer in a long coat, wide plumed hat, brass monocle visor, rail-lance rifle longer than she is. Colours: midnight blue, cream, brass, cyan energy.
B Rail Lance: slow precise hitscan 28 m. P Distance Doctrine: more damage beyond 15 m. 1 Piercing Verdict: 40 m line through terrain and all targets, narrow tunnel carve r 0.9, cd 8. 2 Gravity Snare: thrown trap, pulls and roots 1.2 s, cd 13. 3 Recoil Vault: blasts herself back 9 m, carve r 1.8 where she stood, cd 11. U HEAVENFALL: orbital lance at target within 45 m after 1.2 s, carve r 5, cd 70.

**4 THORNE, the Verdant Oath** (Support, ranged, 2.2 m). Tall antlered warden of living wood and moss, glowing sap in the chest, lantern-staff with a green flame. Colours: bark, moss, gold-green light.
B Spirit Seed: homing bolts that hurt enemies and heal allies hit. P Deep Roots: heals over time on natural ground. 1 Briar Line: 16 m root line, 1.1 s root, cd 10. 2 Bloom: 5 m heal zone 4 s, cd 11. 3 Livingwall: fills terrain in a 7 m wall or heals a crater under the target, cd 13. U OVERGROWTH: 12 m radius; the ground regrows, allies heal hugely, enemies are rooted 1.5 s, cd 80.

**5 VOLTA REYES, the Stormheart** (Mage, 1.7 m). Electric dancer, undercut and floating hair of lightning, copper coil gauntlets, three orbiting tesla rings. Colours: teal, copper, electric white-blue.
B Arc Lash: chains to 2 more targets. P Static Charge: every 4th basic stuns 0.4 s. 1 Ball Lightning: slow orb that zaps all it passes, cd 7. 2 Thunder Step: 8 m blink, shocks both ends, cd 9. 3 Conductor: overcharges an ally or self with attack speed and move speed 4 s, cd 13. U THUNDERDOME: 9 m dome 4 s, lightning strikes everything inside, carve r 1.2 per strike, cd 75.

**6 GRIMSHAW, Admiral of the Drowned** (Vanguard/Controller, 2.3 m). Barnacled spectral admiral, tricorne, ribcage with a green soul-lantern, massive anchor on a chain. Colours: sea-green ghostfire, rotten navy, tarnished gold.
B Anchor Swing: heavy sweeping arcs. P Undertow: slows on hit. 1 Keelhaul: anchor hook 18 m, pulls the first enemy to him, cd 11. 2 Broadside: 5 ghost cannons fire a spread volley, carve r 1.6 each, cd 9. 3 Dead Man's Rum: heals 25% missing HP and gains armour 3 s, cd 15. U THE LAST VOYAGE: a ghost galleon crashes 40 m down the lane, ploughing terrain (carve r 3) and shoving everyone, cd 85.

**7 KITSURA, Nine-Tail Ronin** (Duelist, melee, 1.75 m). Fox-masked swordmaster, layered crimson and white robes, spirit-fire tails, long odachi. Colours: crimson, white, fox-fire blue.
B Odachi Forms: 3-hit combo, third is a wave with 8 m reach. P Nine Tails: each ability hit lights a tail (max 9), each gives attack speed. 1 Crossing Cut: dash 7 m, hits twice, 2 charges, cd 8. 2 Mirror Guard: 1 s parry that reflects projectiles and stuns melee attackers, cd 12. 3 Foxfire: 3 homing spirit foxes, cd 9. U NINEFOLD SEVERANCE: 9 crossing slashes over a 10 m cone, spends tails, carves trenches r 1.0, cd 65.

**8 PIP SPROCKET, Demolitions Laureate** (Artillery, 1.3 m). Gremlin inventor in huge goggles, scorched lab coat, backpack bristling with rockets and a tiny robot arm, oversized launcher. Colours: hazard yellow, soot, mint-green skin.
B Boomtube: arcing rocket, carve r 1.2. P Shrapnel: broken blocks hurt nearby enemies. 1 Clusterfun: sticky bomb that splits into 5, carve r 2, cd 7. 2 Rocket Jump: launch up and forward, carve r 2.2, cd 10. 3 Sentry Bot: turret 12 s, cd 16. U THE BIG ONE: a nuke with a 2.2 s fuse, carve r 9, cd 90.

**9 SERAPH NULL, the Fallen Constant** (Mage/Controller, 2.0 m, always hovers 0.4 m). Porcelain-and-gold android angel with a cracked face, six floating geometric wing blades, broken halo, chest cavity holding a small black hole. Colours: porcelain, gold, black, magenta event-horizon light.
B Null Bolt: accelerating dart. P Weightless: slow fall, immune to small knockbacks. 1 Graviton Orb: orb that slows and pulls, detonates on recast or end, cd 9. 2 Repulse: 6 m push, strong enough to ring people out, cd 12. 3 Inversion: lifts enemies in 4 m for 1 s, cd 13. U SINGULARITY: black hole 3.5 s, radius 9, pulls enemies, debris and terrain (carve r 5), cd 85.

## Art direction
Stylised realism: chunky readable silhouettes, bevelled forms, painterly colour, physically based light. Rich HDR, strong
bloom only on emissives, long warm sun in Genesis; hazy amber in Fracture; red-black with ember fog in Inferno; indigo-magenta
void with aurora in Ascension. Never flat-shaded programmer art, never noisy. The rift below always glows.
UI: heraldic-industrial. Dark glass panels, thin gold rules, condensed bold display type, team colours used sparingly.

## Sound direction
Weighty, physical, dark. Impacts are stone, iron, wood, dirt, fire and air; magic is pressure, breath, low growls and strained metal.
**Never in play:** arpeggios, fanfares, beeps, bell chimes, pitch-swept zaps, springs, slide whistles. Rewards are one short low hit with an iron or stone body.
Pip is funny through mechanisms (ratchets, launcher thunk, steam), not notes.

**Less is louder.** The sim emits 40 to 50 events a second in a fight; the player should hear about 7 to 11 new sounds, and rarely more than four that compete.
`web/js/audio/director.js` judges everything that arrives in one frame together:
1. Always heard: my ultimate, a heavy hit on me, low health, a tower locking onto me, an enemy ultimate nearby or aimed at the ground, my Gate under attack, the Sundering.
2. Then my abilities and hits, big destruction, enemy abilities close by.
3. Everything else (other heroes' basics, minions, heals, statuses) is quiet, merged, or only feeds a low battle bed.

Floods collapse: hits in one frame become one stronger hit, damage ticks on me add up over half a second, and held abilities (Flame Jet, Meltdown, Thunderdome, Singularity) are loops.
Budgets live in `web/js/audio/voices.js`: 14 voices on desktop and 9 on phones, 4 new sounds per quarter second for the crowd plus 2 kept free for the player, small caps per category, priority stealing.
Player and threat sounds duck everyone else and the music; big blasts dip the whole mix briefly so their tail blooms. Fight about -16 LUFS, crest above 14 dB.

**Music** sits 10 dB or more under the action: low strings, brass swells, war drums, worked metal, drones. A root, a fifth, at most one dark third. No melody during fights.
Recorded material is CC0 or public domain only, credited in [assets/audio/CREDITS.md](../assets/audio/CREDITS.md). Check any change with `node tools/audio_test.mjs`.
