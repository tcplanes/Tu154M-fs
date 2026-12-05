"""CKPT: Tu-154M screen meshes -> VCockpit texture TU154_PANEL (contract/panel_rects.csv, owner AVI).

Blender side: apply(meshes, tex_dir) right after the xp2blend import (before export).
Every importer mesh carries ob["xp_cockpit"] = "cockpit" | "region:N" | "device:<dev>,<bus>,<lighting>,<auto>".

UV convention (Blender = X-Plane, v up; the glTF exporter flips v):
  panel quad (ATTR_cockpit): XP panel px  x = u*XP_W, y_b = v*XP_H (origin bottom-left)
  device quad              : device px  x = u*dev_w, y_b = v*dev_h
  -> AVI rect (x, y, w, h top-left in TU154_PANEL px):  u' = (x + (px - xp_x)/xp_w * w)/TW,
                                                         v' = 1 - (y + (1 - (py - xp_y)/xp_h) * h)/TH
Offline: python panel_tu.py -> report which screens have a rect.
"""
import csv
import json
import os

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
RECTS = os.path.join(ROOT, "contract", "panel_rects.csv")
TEX_NAME = "TU154_PANEL"
XP_W, XP_H = 4096.0, 3096.0                  # cockpit_3d/-PANELS-/Panel.png
SCREEN_EMISSIVE_SCALE = 500.0                # 1000 clipped colours to white


def load_rects():
    """AVI format (contract/panel_rects.csv, 01/12): id,texture,tex_w,tex_h,x,y,w,h,scale,source,...
    PANEL row = XP panel 1:1 (u_gltf = u_xp, v_gltf = 1 - v_xp); device rows: source "avionicsDevice <dev> (WxH)".
    Rect y is in SASL/X-Plane panel convention (origin BOTTOM-left), same as the PANEL identity.
    -> {"panel": (texture, TW, TH), dev: (texture, TW, TH, x, y, w, h)}, source"""
    import re
    out = {}
    if os.path.exists(RECTS):
        with open(RECTS, encoding="utf-8") as f:
            for r in csv.DictReader(f):
                try:
                    tex = r["texture"].strip()
                    TW, TH = float(r["tex_w"]), float(r["tex_h"])
                    x, y, w, h = (float(r[k]) for k in ("x", "y", "w", "h"))
                except (KeyError, ValueError, TypeError):
                    continue
                if r.get("id", "").strip() == "PANEL":
                    out["panel"] = (tex, TW, TH)
                m = re.search(r"avionicsDevice\s+(\S+)", r.get("source", ""))
                if m:
                    out[m.group(1)] = (tex, TW, TH, x, y, w, h)
    if "panel" not in out:
        out["panel"] = (TEX_NAME, XP_W, XP_H)
        return out, "identity (no PANEL row)"
    return out, RECTS


def device_of(cockpit):
    if not cockpit:
        return None
    if cockpit.startswith("device:"):
        return cockpit[7:].split(",")[0].strip()
    return "panel"


def remap(dev, uv, rects):
    """Blender uv (v up) of a screen vertex -> (texture, new uv) or None."""
    e = rects.get(dev)
    if e is None:
        return None
    u, v = uv
    if dev == "panel":
        tex, TW, TH = e
        return tex, ((u * XP_W) / TW, (v * XP_H) / TH)
    tex, TW, TH, x, y, w, h = e
    return tex, ((x + u * w) / TW, (y + v * h) / TH)


def panel_material(tex_dir=None, name=TEX_NAME):
    import bpy
    TEX = name
    m = bpy.data.materials.get(TEX)
    if m is not None:
        return m
    img = bpy.data.images.get(TEX)
    if img is None:
        img = bpy.data.images.new(TEX, 8, 8, alpha=False)
        img.pixels = [0.0, 0.0, 0.0, 1.0] * 64
        if tex_dir:
            os.makedirs(tex_dir, exist_ok=True)
            img.filepath_raw = os.path.join(tex_dir, TEX + ".png")
            img.file_format = "PNG"
            img.save()
    m = bpy.data.materials.new(TEX)
    m["xp_alpha"] = "OPAQUE"
    m["ckpt_note"] = "VCockpit render target %s (AVI/HOST WASM gauge); placeholder image" % TEX
    if hasattr(m, "msfs_material_type"):
        m.msfs_material_type = "msfs_standard"
        m.msfs_base_color_texture = img
        m.msfs_emissive_texture = img
        m.msfs_emissive_factor = (1.0, 1.0, 1.0)
        if hasattr(m, "msfs_emissive_scale"):
            m.msfs_emissive_scale = SCREEN_EMISSIVE_SCALE
        m.msfs_base_color_factor = (0.0, 0.0, 0.0, 1.0)
        m.msfs_metallic_factor = 0.0
        m.msfs_roughness_factor = 0.5
        m.msfs_alpha_mode = "OPAQUE"
    return m


def apply(meshes, tex_dir=None, log=print):
    rects, src = load_rects()
    done, missing, skipped, by_tex = 0, {}, 0, {}
    for ob in meshes:
        dev = device_of(ob.get("xp_cockpit"))
        if dev is None:
            continue
        if ob.get("xp_draw_disabled"):
            skipped += 1
            continue                      # click proxy: stays invisible
        me = ob.data
        uvl = me.uv_layers[0].data
        flat = [0.0] * (len(uvl) * 2)
        uvl.foreach_get("uv", flat)
        tex = None
        for i in range(0, len(flat), 2):
            r = remap(dev, (flat[i], flat[i + 1]), rects)
            if r is None:
                break
            tex, (flat[i], flat[i + 1]) = r[0], r[1]
        if tex is None:
            missing[dev] = missing.get(dev, 0) + 1
            ob["ckpt_screen_unmapped"] = dev
            tex = rects["panel"][0]           # unmapped device: panel material, UVs untouched (shows panel texels)
        else:
            uvl.foreach_set("uv", flat)
        me.materials.clear()
        me.materials.append(panel_material(tex_dir, tex))
        ob["ckpt_screen"] = dev
        ob["ckpt_screen_tex"] = tex
        by_tex[tex] = by_tex.get(tex, 0) + 1
        done += 1
    log("panel_tu: %d screen meshes %s (rects: %s); unmapped: %s; draw-disabled skipped %d" % (
        done, by_tex, src, missing, skipped))
    return {"meshes": done, "by_texture": by_tex, "unmapped": missing, "rects": src}


if __name__ == "__main__":
    r, src = load_rects()
    print("rects from", src)
    for k, v in r.items():
        print(" ", k, v)
