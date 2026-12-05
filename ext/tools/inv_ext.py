"""Inventory of the xp154 exterior OBJs: tris, textures, datarefs per object, lights. Pure python."""
import os, sys, json, collections
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "obj2blend"))
import xpobj
tu154 = r"C:\Program Files (x86)\Steam\steamapps\common\X-Plane 12\Aircraft$1Tu154M"
FILES = sys.argv[1:] or ["engines", "fuselage", "plackards", "wings", "gears", "lamps", "lites", "aux_stuff", "antenna",
         "outside_misc", "Cockpit_glass_out", "glass_outside_doors", "cabin_glass_out", "aux_stuff_1", "snow_on_fuse"]
out = {}
alld = collections.Counter()
for f in FILES:
    p = os.path.join(tu154, "objects", f + ".obj")
    o = xpobj.parse(p)
    ds = collections.Counter()
    for op in o.ops:
        if op.dref:
            ds[op.dref] += 1
    for b in o.batches:
        ll = b.state.get("light_level")
        if ll:
            ds["LL:" + str(ll[2])] += 1
    for l in o.lights:
        ds["LIGHT:%s:%s" % (l.kind, l.name)] += 1
        for prm in (l.params or []):
            if isinstance(prm, str) and "/" in prm:
                ds["LIGHTDREF:" + prm] += 1
    alld.update(ds)
    out[f] = {"tris": o.tri_count, "tex": o.texture, "lit": o.texture_lit, "nml": o.texture_normal,
              "flags": [h for h in o.header_lines if h.split()[0] in ("BLEND_GLASS", "NORMAL_METALNESS", "GLOBAL_specular", "GLOBAL_no_blend", "GLOBAL_cockpit_lit")],
              "lights": len(o.lights), "unknown": dict(o.unknown), "drefs": dict(ds)}
    print("%-22s tris %6d tex %s lit %s nml %s lights %d unk %s" % (f, o.tri_count, o.texture, o.texture_lit, o.texture_normal, len(o.lights), dict(o.unknown)))
json.dump(out, open(os.path.join(os.path.dirname(__file__), "..", "work", "inv_ext.json"), "w"), indent=1)
print("TOTAL tris", sum(v["tris"] for v in out.values()))
for d, n in sorted(alld.items()):
    print("%4d %s" % (n, d))
