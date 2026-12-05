# obj2blend — X-Plane OBJ8 → Blender → MSFS 2024 glTF

Headless converter used by EXT (exterior) and CKPT (cockpit). It needs Blender 5.1 with the Asobo add-ons
`io_scene_gltf2_msfs_2024` 8.4.2 and `lod_tools_msfs_2024`. It uses Blender's own python (numpy, no PIL).

```
BL="C:\Program Files\Blender Foundation\Blender 5.1\blender.exe"
"%BL%" -b --python tools\obj2blend\convert.py -- job.json          # one-shot convert
"%BL%" -b --python tools\obj2blend\tests\test_roundtrip.py -- [--full] [--only NAME] [--out DIR]
```

## Files

| file | runs in | role |
|---|---|---|
| `xpobj.py` | any python | OBJ8 parser + evaluator (pose/visibility/bounds at given dataref values) |
| `xp2blend.py` | Blender | importer: meshes, materials, textures, animation empties, lights, sidecar JSON |
| `msfs_export.py` | Blender | LOD copies (`x0_`, `x1_` …) + Asobo multi-exporter driver |
| `behaviors.py` | any python | model XML (anim / visibility / emissive behaviors) + systems.cfg `lightdef` lines |
| `dataref_map.json` | data | X-Plane dataref → MSFS RPN that returns the same value in **X-Plane units** |
| `convert.py` | Blender | job-file driver for the whole chain |
| `tests/` | Blender | round-trip tests (synthetic OBJ, plus the real aircraft OBJs with `--full`) |

## Axes and units

* X-Plane OBJ/acf: x right, y up, z aft, metres in OBJ, feet in acf.
* Blender: `p_bl = (-x, z, y)` (metres). Nose points along -Y and the right wing along -X. This is a proper rotation, so handedness is kept; the triangle winding is reversed because XP is clockwise.
* glTF (exporter `export_yup`): +Z = nose, +Y = up. Going back: `xp = (-gx, gy, -gz)`.
* MSFS cfg LocalPosition (z fwd, x right, y up, ft): `behaviors.blender_to_msfs_ft(p_bl) = (-by, -bx, bz)/0.3048`.
  With the model origin = acf origin this is `(-acf_z, acf_x, acf_y)`.
* Attachment offsets from the acf (`_obja/N/_v10_att_[xyz]_acf_prt_ref`, ft) go into `Job.add(offset_ft=...)`.

## Python API (inside Blender)

```python
import xp2blend, msfs_export, behaviors
opt = xp2blend.Options(skip_draw_disabled=False)        # see below
job = xp2blend.Job(tex_out=r"...\common\texture", options=opt)
job.add(r"...\objects\tu154_fuselage.obj", offset_ft=(0, 0, 0), hide_dref=None)   # repeat per OBJ
res = job.build("TU154M_2024_ext")                        # -> ImportResult(root, meshes, empties, lights, actions, stats)
job.write_sidecar(r"...\work\ext\TU154M_2024_ext.xpanim.json")   # never inside PackageSources
msfs_export.enable_addons()
msfs_export.make_lods(res.root, "TU154M_2024_ext", ratios=(1.0, 0.45, 0.15, 0.04))
r, gltfs = msfs_export.export_group("TU154M_2024_ext", r"...\common\model")
```

`xp2blend.read_acf_attachments(acf)` → `{slot: {"file", "offset_ft", "rot", "hide_dref", "flags"}}`.

### Options

| option | default | meaning |
|---|---|---|
| `skip_draw_disabled` | True | drop `ATTR_draw_disable` geometry (manip proxies). Set to **False for cockpits** to keep click spots |
| `max_verts` | 65000 | split meshes above this |
| `frames` | 100 | frames per dataref range; raised ×10 automatically if keys collide |
| `max_rot_step` | 10° | rotation keys are densified to this step |
| `convert_textures` | True | write PNG albedo / emissive / MSFS normal + comp |
| `texture_prefix` | "" | prefix for written texture names |
| `flip_normal_green` | True | XP normal maps are OpenGL; the exporter declares DirectX |
| `default_roughness` | 0.6 | when no NORMAL_METALNESS |
| `import_lights` | True | LIGHT_NAMED/PARAM/CUSTOM → empties with `xp_light` |
| `name_prefix` | OBJ stem | object name prefix |

### What the importer produces

* **Meshes** are grouped by (transform chain, visibility ops, material, manipulator, LOD). Degenerate triangles are dropped. Repeated faces (XP double-sided copies) get their own vertex copies so that Blender keeps them.
* **Materials** use `msfs_standard`. Albedo is `<tex>.png`. Normal is `<tex>_NORM.png` (green flipped). With NORMAL_METALNESS, comp is `<tex>_COMP.png` (R occlusion=1, G roughness=1−alpha, B metal). Emissive is `_LIT`.
  * Alpha mode is BLEND for BLEND_GLASS or glass, MASK/BLEND when the texture alpha under the mesh UVs is < 0.9, otherwise OPAQUE.
  * `.dds` is preferred over `.png` when both exist.
* **Animations** use one empty per animated op. There is one Blender Action per dataref (`XP_<dref>`) with one slot per empty. The export mode `ACTIONS` gives one glTF animation per dataref.
  * The dataref value range maps linearly onto frames `0..F` (`frame_map` in the sidecar).
  * Static ops are folded into the next animated empty or baked into the vertices.
  * Flat end keys sit at frames 0 and F.
* **Custom properties** (exported as glTF extras):
  * on objects: `xp_src`, `xp_line`, `xp_vis` (show/hide rules), `xp_manip`, `xp_cockpit`, `xp_light_level`, `xp_draw_disabled`, `xp_lod`, `xp_hard`, `xp_light`;
  * on empties also: `xp_dref`, `xp_kind`, `xp_anim`, `xp_keys`, `xp_axis`, `xp_frame_map`.
* **LOD**: `ATTR_LOD` ranges are kept as `xp_lod`. MSFS LODs come from `make_lods`; meshes with manip/cockpit are not decimated.
* **stats**: tris, verts, `degenerate_dropped`, `duplicate_faces_split`, meshes, empties.

### Sidecar `<group>.xpanim.json`

```
frame_map   {dref: {"min","max","frames"}}
anims       [{node, anim, dref, kind, keys, frame_map}]
visibility  [{node, rules:[["show"|"hide", dref, lo, hi], ...]}]   # XP order
manips      [{node, manip:{type,args,tooltip,cursor}, src, line}]  # CKPT turns these into InputEvents
light_levels[{node, material, light_level:[v1, v2, dref]}]
lights      [{name, params, node, pos_blender}]
stats, textures, sources
```

## behaviors.py

* `load_map(path)` and `lookup(dmap, dref)`: exact key, or `name[*]` with `{i}` / `{i1}` = index / index+1.
* `build_xml(sidecars, dmap, lods, minsizes, extra=None, comment=None)` returns `(xml, missing_drefs)`.
  * Each animation gets `ASOBO_GT_Anim_Code`: `ANIM_CODE = (expr − vmin)/(vmax − vmin)·F`, clamped; loops use `%`.
  * Each node with rules gets `ASOBO_GT_Visibility_Code`, with the rules evaluated in XP order.
  * Each `ATTR_light_level` node gets `ASOBO_GT_Material_Emissive_Code`.
  * Node names have the `x\d+_` prefix stripped.
* `lights_cfg(sidecar)`: `lightdef.N = …` lines for systems.cfg `[LIGHTS]`. Billboard/PM pairs are de-duplicated and the nav colour is chosen by side.
* Map entries: `{"code": RPN, "wrap": bool, "lag": n, "lag_s": s, "const": v, "lvar": name, "verify": text}`. `lag` is in frames/s on a 0..100 range and is scaled by F/100. `lag_s` (seconds for the full range, giving ANIM_LAG = F/lag_s) wins when present. A dataref `none` (or null in the sidecar, e.g. `ANIM_hide 0 1 none`) is the constant 0, as in X-Plane, and needs no map entry. `#VMAX#` is replaced by the animation's max key value (e.g. spoiler degrees). An unmapped dataref is reported and gets code `0`.
* CLI: `python behaviors.py --sidecar s.json --map dataref_map.json --lods x0_g.gltf x1_g.gltf --out g.xml`.

## convert.py job file

```json
{
 "acf": "C:/.../tu154m/tu154.acf", "slots": [9, 10, 11],
 "files": [{"path": "extra.obj", "offset_ft": [0, 0, 0], "hide_dref": null}],
 "group": "TU154M_2024_ext",
 "model_dir": "../project/.../common/model", "texture_dir": "../project/.../common/texture",
 "lods": [1.0, 0.45, 0.15, 0.04], "minsize": [60, 25, 8],
 "xml": "TU154M_2024_ext.xml", "dataref_map": null, "extra_behaviors": null,
 "sidecar": "../work/ext/TU154M_2024_ext.xpanim.json",
 "options": {"skip_draw_disabled": true}, "save_blend": null, "lights_cfg": "lights_ext.txt"
}
```

`sidecar` is where the intermediate `.xpanim.json` goes (default: next to the job file). Keep it out of PackageSources, because the package validator rejects unlisted files. Tangents are not exported (the MSFS builder computes its own).

The job prints `CONVERT OK` and a `SUMMARY {...}` line, which includes the `unmapped` datarefs. A failure prints `CONVERT FAIL` and a traceback.

## Tests

`tests/test_roundtrip.py` checks each OBJ for:

* triangle count (exact) and vertex count (within bounds);
* posed positions vs the XP evaluator at frames 0, F/3, F/2 and F (< 1 mm);
* visibility rules;
* the export itself, then the glTF triangle count (exact), vertex count, bounds (< 1 mm) and animation set;
* that sampler times lie in `[0, F/fps]` and that the behaviors XML parses.

`--full` adds every exterior OBJ of the aircraft, read-only. Last run: 231 checks, 0 failed.

## Known limits
* Run Blender **without `--factory-startup`**: the Asobo exporter add-ons import `_addons_common` from the user scripts folder.

* Rotated acf attachments (`_v10_att_ps/pt/pr`) are not supported (warned). None of the E2 exterior slots uses one.
* XP `ATTR_shiny_rat` / `ATTR_light_level` brightness curves are approximated: emissive is on/off from the dataref.
* `ANIM_keyframe_loop` maps onto ANIM_WRAP plus `%`. Datarefs without a SimVar need an L:var (see `contract/lvars_ext.csv`).
* Left/right orientation (mirror) and control-surface signs still need the coordinator's sim check.
