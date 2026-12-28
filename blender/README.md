# Blender files

The aircraft as Blender 5.1 scenes, made from the same models that are in the release:

- `TU154M_2024_ext.blend`: exterior, detail levels `x0` to `x2`.
- `TU154M_2024_interior.blend`: cockpit, detail levels `x0` to `x6`.

Every detail level is a collection with the name of its model file. Animations, materials with their MSFS settings and texture
links are included. Textures load from `../project/PackageSources/SimObjects/Airplanes/TU154M_2024/common/texture`, so keep the
folder layout of the repository.

## Editing and exporting

1. Install Blender 5.1 and the "Microsoft Flight Simulator 2024: glTF Extension" add-on (8.4.2 was used).
2. Open the scene. The add-on rebuilds all materials when it loads the file, so the cockpit can take several minutes. Only the
   `x0` collection is switched on.
3. Edit, and keep the object names: the names without the `x0_` in front are used by the behaviour files
   (`TU154M_2024_*.xml`) for click spots, lamps and visibility. Keep the names of the actions too, the animations are found by them.
4. Export with the add-on's Multi-Export panel in Collections mode. The settings are saved in the scene: MSFS extension on,
   actions, no frame range limit (with the limit on, slow animations such as the doors get lost). Export to a folder on the same
   disk as the scene, otherwise the textures are left out.
5. For a pull request, send the changed `.blend` and say which objects you changed.

Good to know:

- The simulator files are the compiled form of these scenes. The release packages are for MSFS 2024 and MSFS 2020, and the 2020
  model has a few differences (fuselage lining, lights), which are applied by the scripts in `tools/`.
- Do not add a second set of vertices to an existing mesh by hand in the glTF. Give new parts an object of their own.
- `x1` to `x6` of the cockpit are generated from `x0` by `tools/interior_lods.py`. Change `x0` only.
- The exports were compared with the models outside the simulator (objects, triangles, animations, materials). They have not been
  loaded in the simulator yet.

Licence: GPL-3.0, like the rest of the repository; see `LICENSE` and `NOTICE.md`.
