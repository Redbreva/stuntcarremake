# Models for the hi-res renderer

- `car.glb`, `cockpit.glb`: what the game loads (see the workspace's `plan/blender-models-plan.md`).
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
