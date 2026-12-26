# Sundergate props

Run from the checkout root on macOS. The first command regenerates and checks all nine files with Blender 5.3. The second checks existing files with standalone Python. The third renders the exported data in headless Cycles.

```sh
/Applications/Blender.app/Contents/MacOS/Blender -b --factory-startup --python-exit-code 1 -P assets/blender/props/build.py
python3 assets/blender/props/validate.py
/Applications/Blender.app/Contents/MacOS/Blender -b --factory-startup --python-exit-code 1 -P assets/blender/props/review.py
```

Review sheets in `/tmp/sundergate-props/` show front, three-quarter, rear and a small gameplay-scale approximation. Sheet 0 covers melee, ranged and siege. Sheet 1 covers outer, inner and Gate. Sheet 2 covers Titan, turret and relic. Sheet 3 samples Titan slam, climb and heavy attack. Each panel recentres on the mesh. Check the printed joint minima for ground contact and vertical travel.

The generator uses Y-up metres throughout, polygon profiles, seeded pigment variation and a 12-ray BVH occlusion bake per vertex. Articulated pieces use rigid single-joint weights. The game supplies team colours, bloom and any world-space hover for the static relic. Standard glTF viewers ignore the custom material channels. Facing checks use the forward muzzle, Gate relief and horizontal extents for radial or double-sided props. Inspect the sheets for visual orientation.
