# X-Plane source models (converter input)

`tu154m/` holds the X-Plane 12 OBJ8 models and `tu154.acf` (attachment offsets) that the MSFS glTF models in
`project/PackageSources/SimObjects/Airplanes/TU154M_2024/common/model` are converted from:
- exterior: `ext/tools/ext_job.json` (slots) with `ext/tools/obj2blend` (Blender + the MSFS glTF exporter);
- cockpit: `ckpt/tools/tu/cockpit_set.py` with `ckpt/tools/tu/convert_tu.py`;
- after conversion the post-passes in `tools/*.js` edit the glTF / XML (click zones, animations, materials).

Textures: the OBJs name their PNGs by file name; use the PNGs in
`project/PackageSources/SimObjects/Airplanes/TU154M_2024/common/texture`, copied next to the OBJs, as the texture
source.

Not here: `gtn750.obj`, `gtn750_cover.obj`, `gtn750_knots.obj` (radar / UNS-1 / KAV-485 area); the `gtn750_*`
nodes in the interior glTF are their source form.
The passenger cabin and crew figures are not converted and not included.

Set `T154_XP_AIRCRAFT` (or `%LOCALAPPDATA%\Tu154M_Systems\work\xp_source.txt`) to a folder laid out like
`tu154m/` to run the converters. Licence: GPL-3.0 (Felis, CE contributors, Tu154M-fs contributors).
