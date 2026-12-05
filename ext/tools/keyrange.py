import os, sys, collections
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "obj2blend"))
import xpobj
tu154 = r"C:\Program Files (x86)\Steam\steamapps\common\X-Plane 12\Aircraft$1Tu154M\objects"
FILES = ["engines", "fuselage", "plackards", "wings", "gears", "lamps", "lites", "aux_stuff", "antenna",
         "outside_misc", "Cockpit_glass_out", "glass_outside_doors", "cabin_glass_out", "aux_stuff_1", "snow_on_fuse"]
R = {}
for f in FILES:
    o = xpobj.parse(os.path.join(tu154, f + ".obj"))
    for op in o.ops:
        if not op.dref: continue
        r = R.setdefault(op.dref, {"kinds": set(), "lo": 1e9, "hi": -1e9, "n": 0, "nk": set(), "loop": set(), "files": set()})
        r["kinds"].add(op.kind); r["n"] += 1; r["files"].add(f)
        vs = [k[0] for k in op.keys]
        r["lo"] = min(r["lo"], min(vs)); r["hi"] = max(r["hi"], max(vs)); r["nk"].add(len(op.keys))
        if op.loop: r["loop"].add(op.loop)
for d, r in sorted(R.items()):
    print("%-50s %-14s [%g .. %g] n%d keys%s loop%s %s" % (d, "/".join(sorted(r["kinds"])), r["lo"], r["hi"], r["n"], sorted(r["nk"]), sorted(r["loop"]), ",".join(sorted(r["files"]))))
