# Contracts between lanes

Headers in `src/**` are the C++ contracts. This file covers everything that is not a header.
If a contract is wrong or missing something, make the smallest additive change and list it in your hand-back.

## Ownership (edit only what you own)
| Lane | Owns |
|---|---|
| world | `src/sim/world*.{h,cpp}`, `src/client/debris.{h,cpp}`, `tests/test_world.cpp` |
| gameplay | `src/sim/{sim,heroes,augments,movement,combat,abilities*,minions,titan}*.{h,cpp}`, `src/sim/types.h`, `tests/test_sim.cpp` |
| bots | `src/sim/bot*.{h,cpp}`, `tools/headless.cpp`, `tests/test_bots.cpp` |
| renderer | `src/render/*` except `vfx*` |
| vfx | `src/render/vfx*`, `tools/vfx_lab*` |
| models | `assets/blender/heroes/**`, `assets/runtime/hero_*.glb` |
| props | `assets/blender/props/**`, `assets/runtime/{minion,tower,gate,titan,turret,relic}*.glb` |
| net | `src/net/**`, `src/server/**`, `src/client/net_session.cpp`, `server/**`, `wrangler.jsonc`, `tests/test_net.cpp`, `tools/net_*` |
| ui | `web/**` except the audio files |
| audio | `web/js/audio.js`, `web/js/audio/**`, `web/audio/**`, `assets/audio/**`, `tools/audio_*` |
| lead | `src/client/{main,camera,bridge,local_session}*`, `src/core/**`, `CMakeLists.txt`, `scripts/**`, `docs/**`, integration |

CMake globs sources, so new files need no CMake edits.

## Build
`scripts/build.sh native` builds `build-native/{sg_tests,sg_headless}`; `scripts/build.sh web` builds everything into `dist/`.
`scripts/shot.mjs` screenshots the running game. Compile clean with `-Wall -Wextra`. No exceptions, no RTTI, no new dependencies without a strong reason.

## Performance budgets
Server sim step under 2 ms average and 5 ms worst (hard: Cloudflare kills the match above that). Client: 60 fps on a 3-year-old
phone at LOW/MEDIUM, 60+ on a laptop at HIGH. Total download under 15 MB. Never allocate per frame in hot loops.

## GLB models (`assets/runtime/*.glb`, loaded by `src/render`)
- glTF 2.0 binary, one skin at most, one or more primitives, **no textures**. Up to 18k triangles per hero, 4k per minion, 25k per tower/gate/titan.
- Metres, Y up, feet at the origin, facing **+X**. Uncompressed accessors, u16 joints, up to 4 influences, up to 64 bones.
- Vertex attributes: POSITION, NORMAL, COLOR_0 (linear RGB albedo, A = baked ambient occlusion), TEXCOORD_0 = (roughness, metallic),
  TEXCOORD_1 = (emissive strength 0..1, team-tint mask 0..1), JOINTS_0, WEIGHTS_0. Emissive colour is COLOR_0.rgb * strength * 8. Team-tint areas get the team colour.
- File names: `hero_<id>.glb` (ids in `HeroDef::id`), `minion_melee|ranged|siege.glb`, `tower_outer|inner.glb`, `gate.glb`, `titan.glb`, `turret.glb`, `relic.glb`.
- Clips named after the `Anim` enum in lower case without the prefix: `idle run jump fall dash basic_a basic_b basic_c cast_1 cast_2 cast_3 ult hit stun death victory`.
  Missing clips fall back to a sensible neighbour. `run` covers one full stride pair at 6.5 m/s and loops, `idle` and `stun` loop, others play once and hold.
- A bone called `muzzle` (hand, barrel or blade tip) marks where effects leave the hero.

## JS <-> WASM bridge
Module: `dist/game/sundergate.js` exports `createSundergate(opts)` (MODULARIZE, ES6). JS sets `globalThis.SG` before start.

**JS calls (exported C functions, use `Module.ccall`/`_name`)**
| Function | Meaning |
|---|---|
| `sg_boot(w, h, quality)` | create GL on `#game`, start the main loop in attract mode (bots fight behind the menu) |
| `sg_resize(w, h)` | physical pixels |
| `sg_start_solo(kit, difficulty, seed)` | kit -1 = random |
| `sg_start_net(slot)` | begin a net match as hero index `slot`; feed frames with `sg_net_receive(ptr, len)` |
| `sg_net_receive(ptr, len)` | one binary WebSocket frame (copy into `_malloc`ed memory) |
| `sg_quit()` | back to attract mode |
| `sg_input(moveX, moveY, lookYaw, lookPitch, buttons, device)` | once per animation frame. move: right/forward in -1..1; look: radian deltas this frame, right and up positive; buttons: `Button` bits held; device 0 mouse, 1 gamepad, 2 touch |
| `sg_option(key, value)` | strings: `quality` 0..3, `fov` degrees, `shake` 0..1, `aimassist` 0/1, `pause` 0/1 (solo only), `preview` kit index or -1 (hero showcase camera behind the hero select screen) |

**C++ calls**
| `SG` member | Meaning |
|---|---|
| `SG.hud(obj)` | 15 Hz, parsed HUD object below |
| `SG.event(type, kit, slot, sub, team, src, dst, x, y, z, value)` | every `GameEvent`, for audio, kill feed, rumble |
| `SG.world(kind, material, x, y, z, size)` | destruction for audio, merged per kind and material: at most one call per pair every 100 ms, nothing beyond 80 m, silent in attract mode. kind: `WorldEventType` (0 block broken, 1 returning, 2 set, 3 carved, 4 filled); material: `Material`; position: volume-weighted centre leaning toward the camera; size: radius in metres of one lump holding everything merged |
| `SG.listener(x, y, z, yaw)` | camera pose, 15 Hz |
| `SG.netSend(Uint8Array)` | binary frame to the server |
| `SG.data(obj)` | once at boot: `{heroes:[{id,name,title,role,blurb,difficulty,ranged,color,accent,passive:{name,desc},abilities:[{name,desc,cd}x5]}], augments:[{id,name,desc,rarity}]}` |
| `SG.state(name)` | `attract`, `playing`, `ended` |

**JS audio API** (`SG.audio`, set by `web/js/audio.js`): `ui(name)` plays a menu sound (`click hover confirm back error open close`), `setVolume("master"|"music"|"sfx", 0..1)`,
`unlock()` inside a user gesture, `debug()` diagnostics, `trace(fn)` receives every sound played, dropped (with the reason) or stopped. It wraps `SG.event/world/listener/hud/state`, so other scripts may assign those at any time.

**HUD object**
```
{ t: matchSeconds, epoch, depth, sunder: 0..1, suddenDeath, phase, winner, fps, ping,
  score: [blue, red],
  me: { i, kit, team, auto (a bot is standing in for an idle player), alive, respawn, hp, maxHp, shield, level, xp: 0..1, passive, kills, deaths, assists, streak,
        cd: [6 x {left, total, charges}]  (slots B,1,2,3,U,dash; ultimate has total -1 while locked),
        status: [[type, secondsLeft]], augments: [ids], offer: [a,b,c] or null, offers: queued },
  heroes: [10 x {kit, team, bot, name, alive, respawn, hp: 0..1, level, k, d, a, dmg, terrain, healed, ringOuts, x, z}],
  structs: [6 x {alive, vulnerable, hp: 0..1, x}],
  minions: [[x, z, team], ...], titan: {x, z, team, hp} or null,
  aim: { enemy: bool, dist } }                    // crosshair feedback
```
Player names for net games come from the lobby; JS merges them by slot. World nameplates: `sg_option("name:<slot>", name)`.

## Lobby protocol (JSON text frames on the match WebSocket; binary frames are the game)
`POST /api/rooms` -> `{code}` (5 letters, no ambiguous characters). `GET /api/rooms/:code` -> `{exists, state, players}`.
WebSocket: `/ws/:code`. Share link: `/?room=CODE`.

Client to server: `{t:"hello", name, token?}` (token lets a dropped player reclaim their hero), `{t:"pick", kit}` (-1 random),
`{t:"ready", on}`, `{t:"difficulty", d}` (host), `{t:"start"}` (host), `{t:"again"}` (host, after the match), `{t:"ping", c}`, `{t:"emote", e}`, `{t:"loaded"}`.

Server to client: `{t:"welcome", id, token, code}`, `{t:"lobby", code, host, difficulty, state:"lobby"|"playing"|"ended", players:[{id, name, kit, ready, connected, slot}]}`,
`{t:"start", slot}` (call `sg_start_net(slot)`, reply `loaded`), `{t:"pong", c}`, `{t:"emote", id, e}`, `{t:"error", code, msg}`.
Up to 5 humans, all Blue. Bots fill Blue and all of Red. A player leaving mid-match hands their hero to a bot; rejoining takes it back. Late joiners take over a bot.
