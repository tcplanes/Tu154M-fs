"""One-shot converter: X-Plane .acf attachments (or a file list) -> MSFS glTF LODs + model XML + sidecar.

    "C:\\Program Files\\Blender Foundation\\Blender 5.1\\blender.exe" -b --python convert.py -- job.json

job.json keys (paths absolute or relative to the job file):
  acf            .acf whose _obja attachments are converted (optional if "files" given)
  slots          list of attachment indices (default: all whose file exists)
  files          [{"path": obj, "offset_ft": [x, y, z], "hide_dref": d}]  (instead of / in addition to acf)
  group          glTF base name, e.g. "TU154M_2024_ext"   (files: x0_<group>.gltf, x1_<group>.gltf ...)
  model_dir      output folder for glTF/bin/XML  (MSFS ...\\model)
  texture_dir    output folder for PNG textures (MSFS ...\\texture); glTF uris are relative to model_dir
  lods           decimation ratios, first must be 1.0 (default [1.0, 0.45, 0.15, 0.04])
  minsize        LOD minSize values for the XML (default [60, 25, 8])
  xml            model XML file name (default "<group>.xml"), written into model_dir
  dataref_map    dataref -> RPN map path, or a list of paths merged in order (default dataref_map.json here)
  extra_behaviors  XML fragment inserted into <Behaviors> (optional)
  options        xp2blend.Options overrides, e.g. {"skip_draw_disabled": false}
  save_blend     optional .blend path (for inspection)
  lights_cfg     optional path: write systems.cfg lightdef lines generated from OBJ lights
Prints "CONVERT OK" and a JSON summary at the end.
"""
import json
import os
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import bpy  # noqa: E402

import behaviors  # noqa: E402
import msfs_export  # noqa: E402
import xp2blend  # noqa: E402


def main():
    argv = sys.argv[sys.argv.index("--") + 1:]
    job_path = os.path.abspath(argv[0])
    base = os.path.dirname(job_path)
    J = json.load(open(job_path, encoding="utf-8"))
    rel = lambda p: p if (p is None or os.path.isabs(p)) else os.path.normpath(os.path.join(base, p))
    t0 = time.time()
    msfs_export.enable_addons()
    bpy.ops.wm.read_homefile(use_empty=True)
    opt = xp2blend.Options(**J.get("options", {}))
    group = J["group"]
    model_dir = rel(J["model_dir"])
    tex_dir = rel(J["texture_dir"])
    os.makedirs(model_dir, exist_ok=True)
    job = xp2blend.Job(tex_out=tex_dir, options=opt)
    if J.get("acf"):
        acf = rel(J["acf"])
        atts = xp2blend.read_acf_attachments(acf)
        slots = J.get("slots") or sorted(atts)
        odir = os.path.join(os.path.dirname(acf), "objects")
        for i in slots:
            a = atts[i]
            p = os.path.normpath(os.path.join(odir, a["file"]))
            if not os.path.exists(p):
                print("SKIP missing", p)
                continue
            if any(a["rot"]):
                print("WARN slot %d has a rotated attachment %s (not supported, ignored)" % (i, a["rot"]))
            job.add(p, offset_ft=a["offset_ft"], hide_dref=a["hide_dref"])
            print("ADD slot %d %s" % (i, a["file"]))
    for f in J.get("files", []):
        job.add(rel(f["path"]), offset_ft=f.get("offset_ft", (0, 0, 0)), hide_dref=f.get("hide_dref"))
    res = job.build(group)
    print("BUILD", json.dumps(res.stats)[:400], "%.0fs" % (time.time() - t0))
    # intermediates never go into PackageSources (the package validator rejects unlisted files)
    sc_path = rel(J["sidecar"]) if J.get("sidecar") else os.path.join(os.path.dirname(os.path.abspath(job_path)),
                                                                      group + ".xpanim.json")
    os.makedirs(os.path.dirname(sc_path), exist_ok=True)
    job.write_sidecar(sc_path)
    # Tu-154 port: mesh -> source batches map (glTF drops custom properties) for the offline glTF pose gate
    mm = {}
    for ob in res.meshes:
        mm[ob.name] = {"src": ob.get("xp_src"), "lines": json.loads(ob.get("xp_lines", "[]")),
                       "parent": ob.parent.name if ob.parent else None}
    with open(os.path.splitext(sc_path)[0].replace(".xpanim", "") + ".meshmap.json", "w", encoding="utf-8") as f:
        json.dump(mm, f)
    bpy.context.scene.frame_set(0)
    ratios = J.get("lods", [1.0, 0.45, 0.15, 0.04])
    msfs_export.make_lods(res.root, group, ratios=ratios)
    if J.get("save_blend"):
        bpy.ops.wm.save_as_mainfile(filepath=rel(J["save_blend"]))
    r, files = msfs_export.export_group(group, model_dir)
    files = sorted(files, key=lambda f: int(f.split("_", 1)[0][1:]) if f[0] == "x" else 99)
    print("EXPORT", r, files, "%.0fs" % (time.time() - t0))
    dm = J.get("dataref_map") or os.path.join(HERE, "dataref_map.json")
    dmap = behaviors.load_map([rel(p) for p in dm] if isinstance(dm, list) else rel(dm))
    extra = open(rel(J["extra_behaviors"]), encoding="utf-8").read() if J.get("extra_behaviors") else None
    sc = json.load(open(sc_path, encoding="utf-8"))
    xml, missing = behaviors.build_xml([sc], dmap, files, J.get("minsize", [60, 25, 8]), extra,
                                       comment="generated by tools/obj2blend/convert.py from %s" % os.path.basename(job_path))
    xml_path = os.path.join(model_dir, J.get("xml", group + ".xml"))
    with open(xml_path, "w", encoding="utf-8") as f:
        f.write(xml)
    if J.get("lights_cfg"):
        lines = behaviors.lights_cfg(sc)
        with open(rel(J["lights_cfg"]), "w", encoding="utf-8") as f:
            f.write("\n".join(lines) + "\n")
    summary = {"group": group, "gltf": files, "xml": xml_path, "sidecar": sc_path, "unmapped": sorted(missing),
               "stats": res.stats, "seconds": round(time.time() - t0)}
    print("SUMMARY", json.dumps(summary))
    print("CONVERT OK")
    sys.stdout.flush()
    os._exit(0)


try:
    main()
except Exception:
    import traceback
    traceback.print_exc()
    print("CONVERT FAIL")
    sys.stdout.flush()
    os._exit(1)
