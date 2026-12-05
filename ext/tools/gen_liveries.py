"""Livery textures + thumbnails for TU154M_2024 (run inside Blender, headless, after gen_simobject.py):

    "C:\\Program Files\\Blender Foundation\\Blender 5.1\\blender.exe" -b --python ext\\tools\\gen_liveries.py

For every livery of gen_simobject.liveries() (11 xp154 liveries + their [PL cockpit] twins): the X-Plane livery's
EXTERIOR texture overrides (objects\\<stem>.dds/.png for the stems the exterior glTF uses, plus <stem>_NML -> _NORM/_COMP
and <stem>_LIT) become PNG files with the common texture names in liveries\\TU154M\\<livery>\\texture.exterior\\ (reserved
folder for liveries of a model in common\\, ), with the common <name>.png.xml copied next to each.
Thumbnails (thumbnail.png 720x344, thumbnail_button.png 830x260, thumbnail_side.png 930x340) come from the livery icon
(tu154_icon11.png, the 'RC7' badge cropped off; fallback = the aircraft icon). Read-only on xp154. Prints "LIVERIES OK".
"""
import os
import shutil
import sys

import bpy
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "obj2blend"))
import gen_simobject as G  # noqa: E402
import xp2blend  # noqa: E402

EXT_STEMS = ["engines", "fuselage", "wings", "gears", "plackards", "lamps", "antenna", "aux_stuff", "aux_stuff_1",
             "outside_misc", "snow_on_fuse", "Cockpit_glass_out", "glass_out"]
THUMBS = {"thumbnail.png": (720, 344), "thumbnail_button.png": (830, 260), "thumbnail_side.png": (930, 340)}
CROP_W = 0.80          # icon 800x450: the RC7 badge sits in the right 20 %


def beige_set():
    """xp154 cockpit_look.lua parks the PL beige cockpit textures INSIDE the active livery's objects\ (active.txt):
    those files are not livery paint (plackards.png is shared by the exterior placards and the cockpit)."""
    d = os.path.join(G.XP, "objects", "pl_cockpit")
    try:
        act = open(os.path.join(d, "active.txt"), encoding="utf-8").read().strip()
        files = {l.strip().replace("\\", "/") for l in open(os.path.join(d, "files.txt"), encoding="utf-8") if l.strip()}
    except OSError:
        return "", set()
    return act, files


BEIGE_LIVERY, BEIGE_FILES = beige_set()


def find_src(lv_dir, stem):
    if os.path.basename(lv_dir) == BEIGE_LIVERY and any(stem + e in BEIGE_FILES for e in (".png", ".dds")):
        return None
    for ext in (".dds", ".png", ".DDS", ".PNG"):
        p = os.path.join(lv_dir, "objects", stem + ext)
        if os.path.exists(p):
            return p
    return None


def pixels(src):
    img = bpy.data.images.load(src, check_existing=False)
    w, h = img.size
    a = np.empty(w * h * 4, np.float32)
    img.pixels.foreach_get(a)
    bpy.data.images.remove(img)
    return w, h, a


def save_png(src, dst):
    if src.lower().endswith(".png"):
        shutil.copyfile(src, dst)
        return
    w, h, a = pixels(src)
    o = bpy.data.images.new("conv", w, h, alpha=True)
    o.pixels.foreach_set(a)
    o.filepath_raw = dst
    o.file_format = "PNG"
    o.save()
    bpy.data.images.remove(o)


def fit(src, dst, w, h, crop_w=1.0):
    sw, sh, a = pixels(src)
    px = a.reshape(sh, sw, 4)[:, :int(sw * crop_w)]
    sh, sw = px.shape[:2]
    s = min(w / sw, h / sh)
    nw, nh = max(1, int(sw * s)), max(1, int(sh * s))
    ys = (np.arange(nh) / s).astype(int).clip(0, sh - 1)
    xs = (np.arange(nw) / s).astype(int).clip(0, sw - 1)
    out = np.zeros((h, w, 4), dtype=np.float32)
    oy, ox = (h - nh) // 2, (w - nw) // 2
    out[oy:oy + nh, ox:ox + nw] = px[ys][:, xs]
    o = bpy.data.images.new("thumb", w, h, alpha=True)
    o.pixels.foreach_set(out.ravel())
    o.filepath_raw = dst
    o.file_format = "PNG"
    o.save()
    bpy.data.images.remove(o)


def main():
    common_tex = os.path.join(G.COMMON, "texture")
    n = 0
    report = []
    cache = {}          # tex_from -> list of written file names (the PL twin copies the green livery's files)
    for L in G.liveries():
        lv = os.path.join(G.XP, "liveries", L["xp"])
        out = os.path.join(G.SIMOBJ, "liveries", G.COMPANY, L["dst"])
        tex = os.path.join(out, G.LIV_TEX)
        if os.path.isdir(tex):
            shutil.rmtree(tex)                  # stale overrides from an earlier run
        os.makedirs(tex, exist_ok=True)
        if L["tex_from"] in cache:
            src_dir = os.path.join(G.SIMOBJ, "liveries", G.COMPANY, L["tex_from"], G.LIV_TEX)
            for f in cache[L["tex_from"]]:
                shutil.copyfile(os.path.join(src_dir, f), os.path.join(tex, f))
            written = list(cache[L["tex_from"]])
        else:
            written = []
            bank = xp2blend.TextureBank(tex, xp2blend.Options())
            for stem in EXT_STEMS:
                s = find_src(lv, stem)
                if s:
                    save_png(s, os.path.join(tex, stem + ".png"))
                    written.append(stem + ".png")
                s = find_src(lv, stem + "_LIT")
                if s:
                    save_png(s, os.path.join(tex, stem + "_LIT.png"))
                    written.append(stem + "_LIT.png")
                s = find_src(lv, stem + "_NML")
                if s:
                    bank.normal_comp(s, False)          # -> <stem>_NORM.png + <stem>_COMP.png (same rule as the glTF)
                    written += [stem + "_NORM.png", stem + "_COMP.png"]
            cache[L["tex_from"]] = written
        for f in written:
            xml = os.path.join(common_tex, f + ".xml")
            if os.path.exists(xml):
                shutil.copyfile(xml, os.path.join(tex, f + ".xml"))
            n += 1
        report.append("%-22s %s" % (L["dst"], ", ".join(written)))
        icon = os.path.join(lv, "tu154_icon11.png")
        if not os.path.exists(icon):
            icon = os.path.join(G.XP, "tu154_icon11.png")
        th = os.path.join(out, "thumbnail")
        os.makedirs(th, exist_ok=True)
        for f, (w, h) in THUMBS.items():
            fit(icon, os.path.join(th, f), w, h, CROP_W)
    th = os.path.join(G.SIMOBJ, "presets", G.COMPANY, G.PRESET, "thumbnail")
    os.makedirs(th, exist_ok=True)
    icon = os.path.join(G.XP, "liveries", "Belavia", "tu154_icon11.png")
    for f, (w, h) in THUMBS.items():
        fit(icon, os.path.join(th, f), w, h, CROP_W)
    print("\n".join(report))
    print("textures written:", n)
    print("LIVERIES OK")


try:
    main()
except Exception:
    import traceback
    traceback.print_exc()
    print("LIVERIES FAIL")
sys.stdout.flush()
os._exit(0)
