# Blender files

The Blender scenes the first MSFS models were exported from, saved with Blender 5.1:

- `TU154M_2024_ext.blend`: exterior, three detail levels (`x0_`, `x1_`, `x2_`), with animations.
- `TU154M_2024_interior.blend`: cockpit, with animations.

Textures are not packed. They load from `../project/PackageSources/SimObjects/Airplanes/TU154M_2024/common/texture`, so
keep the folder layout of the repository.

## Read this before you edit

**These files are from 1 December 2026 and are older than the models in the add-on.** Everything after that date was
changed directly in the glTF files: click zones, materials, lights, instruments, decals, detail levels and many fixes. So:

- The current models are the `x*_TU154M_2024_*.gltf` / `.bin` files in
  `project/PackageSources/SimObjects/Airplanes/TU154M_2024/common/model`.
- Do not export a whole scene from here over them, that would undo those changes. Export only the part you changed and
  describe it in the pull request, so it can be merged into the current glTF.
- Object names here are the glTF node names with a detail level in front: `x0_fuselage_m001` is `fuselage_m001`.

Not included: the radar / FMS / MFD unit (`gtn750*` nodes). Its cleaned parts are in the interior glTF.
Custom properties starting with `xp_` record where a part came from and what moves, shows or lights it.

Licence: GPL-3.0, like the rest of the repository; see `LICENSE` and `NOTICE.md`.
