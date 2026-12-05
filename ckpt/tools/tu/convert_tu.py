"""CKPT: xp154 cockpit -> MSFS 2024 interior model (glTF + model XML + sidecar).

    "C:\\Program Files\\Blender Foundation\\Blender 5.1\\blender.exe" -b --python convert_tu.py [-- --blend] [--only stem,stem]

Chain
  1. xp2blend import of the 36 cockpit attachments (cockpit_set.py) with the UNS-state bake (xpbake.CONSTS),
     skip_draw_disabled=False (click proxies kept, MSFS Invisible material)
  2. panel_tu: screen meshes -> TU154_PANEL (contract/panel_rects.csv)
  3. materials: draw-disabled -> TU154_INVISIBLE
  4. sidecar -> ckpt/work/TU154M_2024_interior.xpanim.json; single-LOD export x0_TU154M_2024_interior.gltf
  5. beige (PL) texture set: same conversion of the beige sources -> common/texture_pl (see looks.md)
  6. model XML (gen_model_xml.py, plain python) runs separately: python gen_model_xml.py
Prints CKPT CONVERT OK / FAIL. Source read-only.
"""
import json
import os
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
CK = os.path.abspath(os.path.join(HERE, "..", ".."))
ROOT = os.path.dirname(CK)
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(CK, "tools", "obj2blend"))

import bpy  # noqa: E402
import msfs_export  # noqa: E402
import xp2blend  # noqa: E402
import xpbake  # noqa: E402
import panel_tu  # noqa: E402
from cockpit_set import COCKPIT_SLOTS  # noqa: E402

ACF_DIR = r"C:\Program Files (x86)\Steam\steamapps\common\X-Plane 12\Aircraft$1Tu154M"
ACF = os.path.join(ACF_DIR, "tu154.acf")
AC = os.path.join(ROOT, "project", "PackageSources", "SimObjects", "Airplanes", "TU154M_2024", "common")
MODEL_DIR, TEX_DIR = os.path.join(AC, "model"), os.path.join(AC, "texture")
TEX_PL = os.path.join(CK, "work", "texture_pl")   # staging; pl_look_tu.py publishes to common texture.PL (+ .png.xml)
GROUP = "TU154M_2024_interior"
WORK = os.path.join(CK, "work")
SIDECAR = os.path.join(WORK, GROUP + ".xpanim.json")
INVISIBLE = "TU154_INVISIBLE"
# beige textures: the X-Plane livery named in pl_cockpit/active.txt
with open(os.path.join(ACF_DIR, "pl_cockpit", "active.txt"), encoding="utf-8") as _f:
    BEIGE_SRC = os.path.join(ACF_DIR, "liveries", _f.read().strip(), "objects")


def invisible_material():
    m = bpy.data.materials.get(INVISIBLE)
    if m is None:
        m = bpy.data.materials.new(INVISIBLE)
        m["ckpt_note"] = "X-Plane draw-disabled click proxies: MSFS Invisible (keeps MouseRect + anim nodes)"
        if hasattr(m, "msfs_material_type"):
            m.msfs_material_type = "msfs_invisible"
    return m


def fix_materials(meshes):
    inv = invisible_material()
    n = 0
    for ob in meshes:
        if ob.get("xp_draw_disabled"):
            ob.data.materials.clear()
            ob.data.materials.append(inv)
            n += 1
    print("materials: %d draw-disabled meshes -> %s" % (n, INVISIBLE))
    return n


def beige_textures(bank):
    """Convert the beige (PL cockpit) sources with the same names as the green outputs -> TEX_PL."""
    import numpy as np  # noqa: F401
    files = [l.strip() for l in open(os.path.join(ACF_DIR, "objects", "pl_cockpit", "files.txt"), encoding="utf-8")
             if l.strip()]
    beige = {os.path.normcase(os.path.join(ACF_DIR, "objects", f)): os.path.join(BEIGE_SRC, f) for f in files}
    os.makedirs(TEX_PL, exist_ok=True)
    sub = xp2blend.TextureBank(TEX_PL, bank.opt)
    done = []
    for out_name, src in sorted(bank.written.items()):
        b = beige.get(os.path.normcase(src))
        if not b or not os.path.exists(b):
            continue
        if out_name.endswith("_NORM.png") or out_name.endswith("_COMP.png"):
            if (out_name, b) in done:
                continue
            metal = False
            sub.normal_comp(b, metal)          # writes <stem>_NORM.png + _COMP.png
            done.append((out_name, b))
        else:
            import shutil
            shutil.copyfile(b, os.path.join(TEX_PL, out_name))
            done.append((out_name, b))
    print("beige textures: %d files -> %s" % (len(done), TEX_PL))
    return done


def main():
    t0 = time.time()
    only = None
    if "--only" in sys.argv:
        only = set(sys.argv[sys.argv.index("--only") + 1].split(","))
    msfs_export.enable_addons()
    bpy.ops.wm.read_homefile(use_empty=True)
    atts = xp2blend.read_acf_attachments(ACF)
    opt = xp2blend.Options(skip_draw_disabled=False, import_lights=False, post_parse=lambda xo: xpbake.bake(xo))
    job = xp2blend.Job(tex_out=TEX_DIR, options=opt)
    added = {}
    for slot in sorted(COCKPIT_SLOTS):
        rel = COCKPIT_SLOTS[slot]
        stem = os.path.splitext(os.path.basename(rel))[0]
        if only and stem not in only:
            continue
        a = atts[slot]
        if any(a["rot"]):
            print("WARN slot %d rotated attachment ignored" % slot)
        job.add(os.path.join(ACF_DIR, rel), offset_ft=a["offset_ft"], hide_dref=None)
        added[stem] = slot
        print("ADD slot %d %s offset_ft %s (acf hide %s: constant, visible)" % (slot, stem, a["offset_ft"], a["hide_dref"]))
        sys.stdout.flush()
    res = job.build(GROUP)
    print("BUILD", json.dumps({k: v for k, v in res.stats.items() if k != "actions"}), "actions", len(res.stats["actions"]),
          "%.0fs" % (time.time() - t0))
    sys.stdout.flush()
    # X-Plane draw-disabled geometry WITHOUT a manipulator (solid-camera shells, light-level probes) has no MSFS use
    gone = [ob for ob in res.meshes if ob.get("xp_draw_disabled") and not ob.get("xp_manip")]
    ndrop = sum(len(ob.data.polygons) for ob in gone)
    gone_ids = {id(ob) for ob in gone}
    res.meshes = [ob for ob in res.meshes if id(ob) not in gone_ids]
    for ob in gone:
        bpy.data.objects.remove(ob, do_unlink=True)
    print("dropped %d draw-disabled meshes without manipulator (%d tris)" % (len(gone), ndrop))
    # empties left without any mesh below them (whole object hidden by the bake / only probes): drop, keep the list
    empty_roots = []
    while True:
        dead = [ob for ob in bpy.data.objects if ob.type == "EMPTY" and not ob.children and ob != res.root]
        if not dead:
            break
        dead_ids = {id(ob) for ob in dead}
        res.empties = [ob for ob in res.empties if id(ob) not in dead_ids]
        for ob in dead:
            empty_roots.append(ob.name)
            bpy.data.objects.remove(ob, do_unlink=True)
    print("dropped %d childless empties: %s" % (len(empty_roots), empty_roots[:20]))
    globals()["empty_roots"] = empty_roots
    panel = panel_tu.apply(res.meshes, tex_dir=TEX_DIR)
    ninv = fix_materials(res.meshes)
    alpha_modes = {}
    for m in bpy.data.materials:
        k = getattr(m, "msfs_alpha_mode", None) or m.get("xp_alpha")
        alpha_modes[k] = alpha_modes.get(k, 0) + 1
    print("material alpha modes:", alpha_modes)
    globals()["alpha_modes"] = alpha_modes
    os.makedirs(MODEL_DIR, exist_ok=True)
    os.makedirs(WORK, exist_ok=True)
    job.write_sidecar(SIDECAR)
    bpy.context.scene.frame_set(0)
    msfs_export.make_lods(res.root, GROUP, ratios=(1.0,))
    if "--blend" in sys.argv:
        bpy.ops.wm.save_as_mainfile(filepath=os.path.join(WORK, GROUP + ".blend"))
    r, files = msfs_export.export_group(GROUP, MODEL_DIR)
    print("EXPORT", r, files, "%.0fs" % (time.time() - t0))
    beige = [] if only else beige_textures(job.bank)
    summary = {"objects": added, "gltf": files, "sidecar": SIDECAR, "panel": panel, "invisible": ninv,
               "beige": len(beige), "dropped_empties": globals().get("empty_roots"), "alpha_modes": globals().get("alpha_modes"), "stats": {k: v for k, v in res.stats.items() if k != "actions"},
               "actions": len(res.stats["actions"]), "seconds": round(time.time() - t0)}
    with open(os.path.join(WORK, "convert_summary.json"), "w", encoding="utf-8") as f:
        json.dump(summary, f, indent=1, default=str)
    print("SUMMARY", json.dumps(summary, default=str)[:2000])
    print("CKPT CONVERT OK")


try:
    main()
except Exception:
    import traceback
    traceback.print_exc()
    print("CKPT CONVERT FAIL")
sys.stdout.flush()
os._exit(0)
