# Sundergate balance handoff

Results of the balance pass, plus two later changes: towers became solid, and Warlord and Nightmare aim was softened (floor 0.44 and 0.80, initial error 5.9 and 5.8 degrees) because perfect hitscan aim let Odessa win 78% of Nightmare mirrors.

Latest scripted-player check, 300 matches each, team wins: Recruit 69%, Veteran 54%, Warlord 40%, Nightmare 24%.

## Reproduction

From the repository root, run

```sh
scripts/build.sh native
build-native/sg_tests
build-native/sg_headless --duels
build-native/sg_headless --matches 500 --verify --json /tmp/veteran.json
build-native/sg_headless --matches 128 --sim-bots --seed 601 --threads 6 --verify --json /tmp/loop.json
for d in 0 1 2 3; do
  build-native/sg_headless --matches 240 --diff "$d" --human --json "/tmp/human-$d.json"
done
for d in 0 3; do
  build-native/sg_headless --matches 64 --diff "$d" --json "/tmp/mirror-$d.json"
done
```

The headless tool drives bots through setInput and preserves bot identity for damage, AI and controls. Mirrored difficulties apply their live damage rules. Cross-difficulty skill A/B uses neutral damage on both sides. The human script uses Veteran movement and card selection on every difficulty. Its aim samples have a 25% chance of pointing at target center. Splash, melee arcs, target size and travel time affect actual hit rate. It tries a ready, in-range ability every four seconds and checks mobility landings.

## Matches

| Mirror | N | Mean min | Median min | 10 to <18 | Burn | Kills | First death s | Unforced falls | Stuck | Reached Ascension |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| Veteran | 500 | 13.76 | 13.59 | 89.8% | 4.0% | 102.49 | 33.1 | 0.88 | 0.038 | 487 |
| Recruit | 64 | 14.64 | 15.03 | 87.5% | 4.7% | 94.59 | 33.4 | 0.81 | 0.047 | 62 |
| Nightmare | 64 | 11.41 | 11.75 | 76.6% | 0.0% | 94.02 | 31.0 | 0.64 | 0.016 | 53 |
| Sim bots Veteran | 128 | 13.82 | 13.54 | 90.6% | 2.3% | 102.5 | 32.8 | 0.84 | 0.094 | 126 |

| Scripted slot 0 | N | Kills | Deaths | K/D | Blue win | Wilson 95% |
|---|---:|---:|---:|---:|---:|---:|
| Recruit | 240 | 12.29 | 9.41 | 1.306 | 66.7% | 60.5 to 72.3% |
| Veteran | 240 | 8.72 | 12.3 | 0.709 | 55.0% | 48.7 to 61.2% |
| Warlord | 240 | 6.51 | 13.24 | 0.492 | 40.8% | 34.8 to 47.1% |
| Nightmare | 240 | 4.23 | 13.53 | 0.313 | 23.3% | 18.4 to 29.1% |

## Hero values for the design notes

Growth is additive per level. Armour grows by one per level. The damage column includes all targets.

| Hero | HP + growth | Armour | m/s | Power + growth | Veteran wins | Dmg/min |
|---|---:|---:|---:|---:|---:|---:|
| brakka | 1490 + 155 | 34 | 6.9 | 83 + 7 | 47.0% | 3564 |
| nyx | 1090 + 118 | 22 | 7.8 | 96 + 8.5 | 51.4% | 3690 |
| cinder9 | 1110 + 118 | 25 | 6.2 | 60 + 5 | 54.2% | 4512 |
| odessa | 740 + 74 | 10 | 6.5 | 45 + 3.5 | 54.0% | 4922 |
| thorne | 920 + 98 | 18 | 6.4 | 51 + 4.25 | 50.2% | 1820 |
| volta | 760 + 77 | 10 | 6.6 | 45 + 3.5 | 48.0% | 4372 |
| grimshaw | 1400 + 146 | 30 | 6.8 | 90 + 8 | 48.0% | 4279 |
| kitsura | 1140 + 115 | 26 | 7.6 | 90 + 8 | 49.8% | 3721 |
| pip | 765 + 83 | 8 | 6.5 | 62 + 5 | 47.4% | 5626 |
| seraph | 790 + 84 | 10 | 6.4 | 62 + 5 | 50.0% | 3859 |

## Design changes

Depth = minutes + 0.40 × towers destroyed + 0.015 × total team kills. Sunderings still last 10 seconds. The base layouts are unchanged.

| Epoch | Depth | Regrowth delay | Regrowth duration |
|---|---:|---|---:|
| Genesis | 0 | 12 s | 8 s |
| Fracture | 4 | 12 s | 8 s |
| Inferno | 8 | 10 s | 8 s |
| Ascension | 12 | 5 s within 4.8 m of centerline, manual repair elsewhere | 8 s |

- Opening armour grants 500 for 32 seconds. Resting for 5 seconds restores 1.6% of max HP every half-second. Melee dashes and burst movement grant 55 armour for 2 seconds. Nyx and Kitsura recover 18% of direct hero damage on eligible hits. Ability ranges, identities, cooldowns and unlocks remain unchanged.
- Coyote time is 0.30 s. Automatic mantle uses normal vertical velocity and collision up to 3.2 m. A 5-second team marker near a foe prioritizes attacks. A marker on safe ground calls a regroup or fallback. Relics keep the 40 s cooldown, hide during disintegration and reconstruction, and seek ground connected to a Gate.
- Outer, Inner and Gate HP are 5200, 6100 and 7400. Bolt damage starts at 140 for towers and 165 for Gates. Armour falls from 65 to zero over depth 4 to 12. Hero structure damage with an escort inside 14 m is 1.8×. Without escort the multiplier is 1× inside 16 m and 0.12× beyond, increased by 1.6× in Ascension. All structure damage ramps from 1× to 4.5× between 10:30 and 16:00. Sudden Death and burn still start at 15:00 and 18:00.
- Waves move at 4.7 m/s, then 5.4 in Sudden Death. Siege minions have 1450 base HP and 240 base damage. They mend missing terrain 4 m ahead within a 5 m radius every 2 s. Their structure range goes from 12 to 23 m in Ascension and 32 m in Sudden Death. Siege units join every third wave until Ascension, then every wave. Wave HP multipliers are 1.35 in Ascension and 1.6 in Sudden Death.
- Recruit and Veteran allow two and three bots respectively to target the same human. After a bot applies hard control, the human has 1.6 s or 0.45 s of recovery after expiration. Warlord and Nightmare have no focus cap or control grace. Veteran and Warlord allies within 24 m of a living player decide and chain casts 20% sooner and have 12 and 14 percentage points more trigger uptime, respectively. Reaction times in difficulty order are 0.45, 0.35, 0.26 and 0.12 s. Initial aim errors are 8.5, 7.5, 5.2 and 4.9 degrees.
- Snapshot header bits 6 and 7 carry the latest position, tick and sender per team. Rebuild client and server together. No change to input size or opcode. Older decoders cannot accept a populated ping bit.

## Validation and limits

- The supplied 60-game Veteran baseline averaged 18.4 minutes, 158 kills, 24 fights, 18 seconds to first death, 11.5 unforced falls and 0.8 stuck reports. The new 500-game Veteran run had 5.97 distinct fights per match with the six-second inactivity rule. Continuous fighting can count as a single encounter.
- 449 of 500 finished between 10 and 18 minutes. Of 37 games that reached 18 minutes, 20 ended through burn. Winners lost the first tower in 191 games. Siege shells hit structures 9.31 times per match. Blue won 255 games. Mean epoch completion times were 3:35, 6:53 and 10:05. The typical match spent its final 3.7 minutes in Ascension.
- The duel harness runs 90 ordered distinct kit pairs per scenario at level eight with a 6 m start, basic attacks, aimed rotation every half second, no ultimates and a 20 s cap. One-on-one times were 2.87, 4.83 and 7.57 s at quartiles. Under three attackers they were 0.87, 1.67 and 3.37 s.
- The primary 500 mirrors ran at 38ceae1, followed by changes specific to co-op and other difficulty levels. Seed 1 replayed identically on final HEAD (hash 2242286361). The 128-match built-in Veteran check used seeds 601 through 728. Seed 652 contributed six of its twelve stuck reports on a single Volta shelf. Repeated reports count separately.
- All 51 tests passed, including the four-epoch relic carve test, siege bridge repair, mantle, crumble jump and dash, human control recovery, focus cap, regroup, target priority and ping delta coverage. Both CMake builds were warning-free. No changes to render, client, web, server or docs.
- On this Mac, two 30,931-tick all-bot WASM runs in Node agreed at hash 53393479. Mean steps were 0.087 and 0.085 ms. P99 was at most 0.226 ms and peak was 3.17 ms. The five-input, five-encode benchmark averaged 0.118 ms for 5,103 ticks. The WASM heap stayed at 32 MiB. Under simultaneous match sweeps, occasional wall-clock peaks exceeded 5 ms. A native operator new/new[] counter recorded zero allocations during 19,107 steps after initialization. Live browser and human play remain untested.
- Difficulty samples were tuning trials, not independent holdouts. The 64-match sanity checks show more hero skew away from Veteran. Odessa won 32.8% on Recruit and 68.8% on Nightmare. Volta won 67.2% on Nightmare. Nightmare also ran shorter than the Veteran goal. Scripted team wins are estimates for this one play style.
