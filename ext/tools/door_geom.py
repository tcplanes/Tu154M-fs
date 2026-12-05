"""Door positions (acf ft) for [INTERACTIVE POINTS]: bounds of the OBJ geometry animated by each door dataref."""
import os, sys, json
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "obj2blend"))
import xpobj
SRC = r"C:\Program Files (x86)\Steam\steamapps\common\X-Plane 12\Aircraft$1Tu154M\objects"
OFF = np.array([0, 6.7, 70.0])
DOORS = ["tu154b2/custom/anim/pax_door_1", "tu154b2/custom/anim/pax_door_2", "tu154b2/custom/anim/pax_door_3",
         "tu154b2/custom/anim/cargo_1", "tu154b2/custom/anim/cargo_2"]
out = {}
for f in ("fuselage.obj", "glass_outside_doors.obj", "aux_stuff.obj", "aux_stuff_1.obj"):
    o = xpobj.parse(os.path.join(SRC, f))
    for b in o.batches:
        drefs = {o.ops[i].dref for i in b.chain}
        hit = [d for d in DOORS if d in drefs]
        if not hit:
            continue
        ids = sorted(set(o.idx[b.first:b.first + b.count]))
        v = np.array([o.verts[i][:3] for i in ids]) / 0.3048 + OFF
        for d in hit:
            lo, hi = out.get(d, (v.min(0), v.max(0)))
            out[d] = (np.minimum(lo, v.min(0)), np.maximum(hi, v.max(0)))
res = {d: {"min": [round(float(x), 2) for x in lo], "max": [round(float(x), 2) for x in hi]} for d, (lo, hi) in out.items()}
print(json.dumps(res, indent=1))
json.dump(res, open(os.path.join(HERE, "..", "work", "door_geom.json"), "w"), indent=1)
