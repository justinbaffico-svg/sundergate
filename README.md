# Sundergate

A five-versus-five, one-lane, third-person hero brawler that runs in a browser. Every match is fought on a floating bridge you can
blow to pieces, and as the match gets deeper the whole world shatters and is rebuilt as something nastier.

**Play: https://sundergate.baffico.me** · [About the project](https://baffico.me/projects/sundergate/)

![A fight in Genesis](docs/media/fight.jpg)

- **Written in C++20**, compiled to WebAssembly, with its own WebGL2 renderer, physics, netcode and AI. No game engine.
- **Solo or co-op against bots.** Create a room, send the link, and up to five friends share a team. Bots fill the empty seats.
- **Ten original heroes**, fifty abilities, twenty-four augments, minions, towers, a Rift Titan, and 10 to 20 minute matches.
- **Phone, controller, mouse and keyboard, or trackpad.**

| | |
|---|---|
| ![The Sundering](docs/media/sundering.jpg) | ![Inferno](docs/media/inferno.jpg) |
| ![Ascension](docs/media/ascension.jpg) | ![On a phone](docs/media/phone.jpg) |
| ![Hero select](docs/media/heroes.jpg) | |

## Controls

| Action | Mouse and keyboard | PlayStation | Touch |
|---|---|---|---|
| Move, look | WASD, mouse or arrow keys | sticks | left stick, drag right side |
| Basic attack | left button or J | R2 | fire button |
| Abilities 1, 2, 3 | right button or K, Q, E | L2, L1, R1 | buttons |
| Ultimate (level 5) | R | Triangle | button |
| Jump, dash | Space, Shift | Cross, Circle | buttons |
| Pick an augment | 1, 2, 3 | D-pad | tap the card |

Keys can be rebound in Settings.

## How it works

```
src/core     maths and seeded random numbers
src/sim      the whole match: destructible world, heroes, combat, minions, Titan, bots
src/net      binary snapshot and terrain-edit protocol
src/client   frame loop, camera, solo and network sessions, prediction, rubble physics
src/render   terrain meshing, materials, characters, lighting, post effects, VFX
src/server   C API the match server calls
server       Cloudflare Worker and Durable Objects (one per room)
web          menus, HUD, input, audio
assets       procedural Blender scripts and the models they build
```

The same simulation code runs in the browser for solo play and inside a Durable Object for co-op. The server owns the match. Terrain is
never sent as geometry: the simulation is deterministic, so server and clients exchange only the edits (a crater here, a wall there),
step the world in lockstep, and compare hashes to catch drift. Local movement is predicted with the same movement function the server uses.

## Build

Needs CMake, Ninja, Node 22+ and Emscripten (`brew install cmake ninja node emscripten`).

```sh
npm install
scripts/build.sh native && build-native/sg_tests   # tests
build-native/sg_headless --matches 100             # bot-versus-bot balance report
scripts/build.sh web                               # builds dist/
npx wrangler dev                                   # play at http://localhost:8787
npx wrangler deploy                                # change "name" and "routes" in wrangler.jsonc first
```

[Design](docs/DESIGN.md) · [Module contracts](docs/CONTRACTS.md) · [Multiplayer server](server/README.md) · [Audio credits](assets/audio/CREDITS.md)

Built with a team of AI coding agents (Claude, GPT and Gemini models).
