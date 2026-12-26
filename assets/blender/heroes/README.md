# Hero models

Everything is procedural Python; there are no .blend files and no downloaded assets.

| Command | Does |
|---|---|
| `./build_all.sh [ids...]` | builds `assets/runtime/hero_<id>.glb` in parallel with headless Blender 5.3, then validates (about 40 s) |
| `python3 validate.py [ids...]` | checks GLBs against `docs/CONTRACTS.md` (attributes, weights, bounds, facing, clips, durations, loop closure, foot speed, size) |
| `blender -b --factory-startup -P render.py -- <mode> out.png ...` | look at the built GLBs: `turn`, `head`, `act`, `strip`, `lineup`, `silhouette`, `small` (see the file header) |
| `./sheets.sh` | re-renders everything in `sheets/` |

`build.py -- <id> --fast --only=idle --notes` is the quick loop; `--notes` lists parts that look inside out or mostly buried.

## Layout
- `sgkit/mesh.py` parts, builders, painting, wear/cavity/AO bake. `sdf.py` sculpting. `gear.py` anatomy, faces, cloth, held weapons.
- `sgkit/rig.py` skeleton, IK, spring chains. `anim.py` pose channels, gait, shared clips, key reduction. `glb.py` writer.
- `roster/<id>.py` one file per hero: `rig()`, geometry in `build()`, `stance()`, `clips()`.

## Conventions
- Authored X forward, Y left, Z up; the writer converts to glTF (+X forward, +Y up).
- Bones have identity rest rotation. `muzzle` is a leaf bone at the point effects leave from.
- Emissive colours are kept saturated and strengths low (0.05 to 0.6) because the renderer multiplies by 8.
- SERAPH's feet reach y = 0 in the file. The 0.4 m hover is the renderer's job (`AF_HOVER`); clips only bob a few centimetres.
- The renderer may cull back faces: all cloth is two-sided geometry.
