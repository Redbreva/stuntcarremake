# Models for the hi-res renderer

- `car.glb`, `cockpit.glb`: what the game loads (see the workspace's `plan/blender-models-plan.md`).
- `car_green.glb`, `cockpit_green.glb`: the Mac edition's own car, the player's: the same in British Racing Green and
  yellow, number 44. The opponent has `car.glb`, and so does the player if these aren't there.
- `src/`: the Blender sources. `build_car.py` and `build_cockpit.py` build the `.blend` files,
  export the `.glb` files here and render the previews; `verify_glb.py` and
  `verify_cockpit_glb.py` check the `.glb` files against the game's requirements.
- `previews/`: Blender renders, for looking at; the game doesn't use them.

Rebuild (from this folder):

```sh
/Applications/Blender.app/Contents/MacOS/Blender -b --factory-startup -P src/build_car.py
/Applications/Blender.app/Contents/MacOS/Blender -b --factory-startup -P src/build_cockpit.py
python3 src/verify_glb.py && python3 src/verify_cockpit_glb.py
```

The green car: the same commands with ` -- --green` after each `.py` for Blender, and ` --green` for Python. Its paint is
`GREEN_PAINT` in `build_car.py`, and its number `build_roundel()`. There are no previews of it: look at it in the game,
with `--renderer=hires --model-viewer`.
