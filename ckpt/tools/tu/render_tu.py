"""CKPT offline renders of the converted cockpit (both looks) -> ckpt/renders/<look>_<view>.png

    blender -b ckpt/work/TU154M_2024_interior.blend --python render_tu.py [-- --views a,b] [--looks green,pl] [--res 1280x800]

Workbench, texture colour (base colour textures as exported), studio light. The PL look swaps every image whose file
exists in common/texture_pl (= what MSFS does for a livery folder with texture.cfg fallback to it).
Views are defined in X-Plane aircraft coordinates (x right, y up, z aft, metres; acf reference point), same frame as
cameras (cameras_tu.py) and the acceptance areas.
"""
import math
import os
import sys

import bpy
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
CK = os.path.abspath(os.path.join(HERE, "..", ".."))
ROOT = os.path.dirname(CK)
sys.path.insert(0, HERE)
from views_tu import VIEWS  # noqa: E402

AC = os.path.join(ROOT, "project", "PackageSources", "SimObjects", "Airplanes", "TU154M_2024", "common")
TEX, TEX_PL = os.path.join(AC, "texture"), os.path.join(AC, "texture.PL")
OUT = os.path.join(CK, "renders")


def xp2bl(p):
    x, y, z = p
    return Vector((-x, z, y))


def arg(name, default):
    if name in sys.argv:
        return sys.argv[sys.argv.index(name) + 1]
    return default


def setup_materials():
    """Workbench TEXTURE mode draws the active image node: make it the base colour image."""
    n = 0
    for m in bpy.data.materials:
        if not m.use_nodes:
            continue
        img = getattr(m, "msfs_base_color_texture", None)
        best = None
        for nd in m.node_tree.nodes:
            if nd.type == "TEX_IMAGE" and nd.image is not None:
                if img is not None and nd.image == img:
                    best = nd
                    break
                if best is None and not any(s in nd.image.name.upper() for s in ("NORM", "COMP", "LIT", "NML")):
                    best = nd
        if best is not None:
            m.node_tree.nodes.active = best
            n += 1
    return n


def set_look(look):
    n = 0
    for img in bpy.data.images:
        fp = img.get("ckpt_orig") or img.filepath
        if not fp:
            continue
        img["ckpt_orig"] = fp
        name = os.path.basename(bpy.path.abspath(fp))
        alt = os.path.join(TEX_PL, name)
        want = alt if (look == "pl" and os.path.exists(alt)) else bpy.path.abspath(fp)
        if os.path.normcase(bpy.path.abspath(img.filepath)) != os.path.normcase(want):
            img.filepath = want
            img.reload()
            n += 1 if want == alt else 0
    return n


def hide_invisible():
    k = 0
    for ob in bpy.data.objects:
        if ob.type != "MESH":
            continue
        mats = [s.material for s in ob.material_slots if s.material]
        glass = any(ob.name.startswith(p) for p in ("cockpit_glass", "cockpit_windows", "Groza_Glass", "x0_cockpit_glass", "x0_cockpit_windows"))
        if glass or ob.get("xp_draw_disabled") or any(m.name.startswith("TU154_INVISIBLE") for m in mats):
            ob.hide_render = True
            k += 1
    return k


def contact_sheet(paths, out, cols=3, scale=2):
    """grid of the renders (every scale-th pixel), labelled by file order -> out png"""
    import numpy as np
    ims = []
    for p in paths:
        im = bpy.data.images.load(p)
        w, h = im.size
        a = np.array(im.pixels[:], dtype=np.float32).reshape(h, w, 4)[::scale, ::scale]
        ims.append(a)
        bpy.data.images.remove(im)
    hh, ww = ims[0].shape[:2]
    rows = (len(ims) + cols - 1) // cols
    sheet = np.zeros((rows * hh, cols * ww, 4), np.float32)
    sheet[..., 3] = 1
    for k, a in enumerate(ims):
        r, c = divmod(k, cols)
        r = rows - 1 - r                      # Blender pixels are bottom-up
        sheet[r * hh:(r + 1) * hh, c * ww:(c + 1) * ww] = a[:hh, :ww]
        sheet[r * hh:(r + 1) * hh, c * ww:c * ww + 2] = 1          # separators
        sheet[r * hh:r * hh + 2, c * ww:(c + 1) * ww] = 1
    img = bpy.data.images.new("sheet", cols * ww, rows * hh, alpha=True)
    img.pixels = sheet.ravel()
    img.filepath_raw = out
    img.file_format = "PNG"
    img.save()


def main():
    os.makedirs(OUT, exist_ok=True)
    views = arg("--views", ",".join(VIEWS)).split(",")
    looks = arg("--looks", "green,pl").split(",")
    w, h = (int(v) for v in arg("--res", "1280x800").split("x"))
    sc = bpy.context.scene
    engine = arg("--engine", "workbench")
    sc.render.engine = "BLENDER_WORKBENCH"
    sh = sc.display.shading
    sh.light = "STUDIO"
    sh.color_type = "TEXTURE"
    sh.show_backface_culling = False
    sh.show_shadows = False
    sh.show_cavity = False
    sc.render.resolution_x, sc.render.resolution_y = w, h
    sc.render.film_transparent = False
    sc.world = sc.world or bpy.data.worlds.new("W")
    if engine == "eevee":
        sc.render.engine = "BLENDER_EEVEE"
        w = sc.world
        w.use_nodes = True
        bg = w.node_tree.nodes.get("Background")
        if bg:
            bg.inputs[0].default_value = (0.8, 0.8, 0.8, 1.0)
            bg.inputs[1].default_value = float(arg("--world", "1.5"))
        sc.view_settings.view_transform = "Standard"
        try:
            sc.eevee.taa_render_samples = 16
        except Exception:
            pass
    else:
        # Workbench draws texture alpha only through the material alpha clip: cut-out (MASK) / BLEND materials -> clip
        for m in bpy.data.materials:
            mode = getattr(m, "msfs_alpha_mode", None) or m.get("xp_alpha")
            if mode in ("MASK", "BLEND"):
                try:
                    m.blend_method = "CLIP"
                    m.alpha_threshold = 0.5
                except Exception:
                    pass
    sc.frame_set(0)
    print("materials with active base image:", setup_materials(), "hidden invisible:", hide_invisible())
    cam_data = bpy.data.cameras.new("ckpt_cam")
    cam = bpy.data.objects.new("ckpt_cam", cam_data)
    sc.collection.objects.link(cam)
    sc.camera = cam
    cam_data.clip_start = 0.02
    cam_data.clip_end = 100.0
    for look in looks:
        print("look", look, "images swapped:", set_look(look))
        done = []
        for v in views:
            eye, target, fov = VIEWS[v][:3]
            e, t = xp2bl(eye), xp2bl(target)
            cam.location = e
            d = t - e
            cam.rotation_mode = "QUATERNION"
            cam.rotation_quaternion = d.to_track_quat("-Z", "Z")
            cam_data.angle = math.radians(fov)
            sc.render.filepath = os.path.join(OUT, "%s%s_%s.png" % (arg("--prefix", ""), look, v))
            bpy.ops.render.render(write_still=True)
            print("RENDER", sc.render.filepath)
            done.append(sc.render.filepath)
        if len(done) > 1:
            contact_sheet(done, os.path.join(OUT, "%ssheet_%s.png" % (arg("--prefix", ""), look)))
            print("SHEET", look, [os.path.basename(d) for d in done])
    print("CKPT RENDER OK")


try:
    main()
except Exception:
    import traceback
    traceback.print_exc()
    print("CKPT RENDER FAIL")
sys.stdout.flush()
os._exit(0)
