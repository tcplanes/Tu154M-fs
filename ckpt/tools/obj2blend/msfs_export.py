"""MSFS 2024 export driver (Blender side): LOD copies + Asobo multi-exporter -> glTF + bin per LOD.

    import msfs_export
    msfs_export.make_lods(result.root, group="tu154_ext", ratios=(1.0, 0.45, 0.15, 0.04))
    files = msfs_export.export_group("tu154_ext", out_dir=r"...\\model")

Object naming: LOD n objects are prefixed "x{n}_" (Asobo LOD_NAME_PATTERN); the exporter's remove_lod_prefix
strips it so every LOD glTF has identical node names (behaviors address nodes by name).
"""
import os

import addon_utils
import bpy


def enable_addons():
    ok = True
    for mod in ("io_scene_gltf2_msfs_2024", "lod_tools_msfs_2024"):
        try:
            addon_utils.enable(mod, default_set=True, persistent=True)
        except Exception as e:  # pragma: no cover
            print("ADDON FAIL", mod, e)
            ok = False
    return ok


def _rename_tree(root, prefix):
    for ob in [root] + list(root.children_recursive):
        if not ob.name.startswith(prefix):
            ob.name = (prefix + ob.name)[:63]


def _copy_tree(root, prefix, coll):
    """Deep copy root hierarchy (objects + mesh data, actions shared)."""
    mapping = {}
    for ob in [root] + list(root.children_recursive):
        n = ob.copy()
        if ob.data is not None:
            n.data = ob.data.copy()
        coll.objects.link(n)
        mapping[ob] = n
    for ob, n in mapping.items():
        if ob.parent in mapping:
            n.parent = mapping[ob.parent]
            n.matrix_parent_inverse = ob.matrix_parent_inverse.copy()
        if ob.animation_data and ob.animation_data.action:
            ad = n.animation_data_create()
            ad.action = ob.animation_data.action
            ad.action_slot = ob.animation_data.action_slot
    base = prefix
    for ob, n in mapping.items():
        nm = ob.name
        nm = nm.split("_", 1)[1] if nm.startswith("x0_") else nm
        n.name = (base + nm)[:63]
    return mapping[root]


def make_lods(root, group, ratios=(1.0, 0.45, 0.15, 0.04), min_tris=200, collection=None):
    """Rename root tree as LOD0 (x0_ prefix) and create decimated LOD copies. Returns [roots]."""
    coll = collection or bpy.context.scene.collection
    root.name = group
    _rename_tree(root, "x0_")
    roots = [root]
    for n, r in enumerate(ratios[1:], start=1):
        c = _copy_tree(root, "x%d_" % n, coll)
        for ob in [c] + list(c.children_recursive):
            if ob.type != "MESH" or len(ob.data.polygons) < min_tris:
                continue
            if ob.get("xp_manip") or ob.get("xp_cockpit"):
                continue
            mod = ob.modifiers.new("lod", "DECIMATE")
            mod.ratio = r
            mod.use_collapse_triangulate = True
            with bpy.context.temp_override(object=ob, active_object=ob, selected_objects=[ob]):
                bpy.ops.object.modifier_apply(modifier=mod.name)
        roots.append(c)
    return roots


def export_group(group, out_dir, generate_xml=False, autogenerate_lods=False, texture_dir=None):
    """Export all LOD roots of `group` through the Asobo multi-exporter (OBJECTS mode)."""
    from io_scene_gltf2_msfs_2024.io.exp import export_settings as es, lod_groups as lg
    scene = bpy.context.scene
    os.makedirs(out_dir, exist_ok=True)
    es.init_setting_presets(scene)
    preset = es.get_scene_settings_presets(scene)[0]
    preset.enable_msfs_extension = True
    preset.remove_lod_prefix = True
    for k, v in (("export_animations", True), ("export_frame_range", False), ("export_force_sampling", False), ("export_animation_mode", "ACTIONS"),
                 ("export_optimize_animation_keep_anim_object", True), ("export_extras", True),
                 ("export_yup", True), ("export_texcoords", True), ("export_normals", True),
                 ("export_tangents", False), ("export_materials", "EXPORT")):
        try:
            setattr(preset, k, v)
        except Exception as e:
            print("preset", k, "not set:", e)
    if texture_dir:
        try:
            preset.export_texture_dir = texture_dir
        except Exception:
            pass
    scene.msfs_export_mode = "OBJECTS"
    lg.reload_lod_groups(scene, reset=True)
    groups = lg.get_scene_lod_groups(scene)
    for g in groups:
        on = g.name == group
        g.enabled = on
        g.folder_path = out_dir
        g.settings_preset = preset.name
        g.generate_xml = generate_xml
        try:
            g.autogenerate_lods = autogenerate_lods
        except Exception:
            pass
        for lod in g.lods:
            lod.enabled = on
    res = bpy.ops.msfs2024.multi_export_gltf(export_mode="OBJECTS")
    import re
    pat = re.compile(r"^(x\d+_)?%s\.gltf$" % re.escape(group), re.I)
    files = sorted(f for f in os.listdir(out_dir) if pat.match(f))
    return res, files
