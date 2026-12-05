"""Tyre bottoms / scrape points of the xp154 exterior from the OBJ geometry (gear down, struts uncompressed:
front_pos 1, front_defl 0, main_pos -1 (= extended, zero compression in ext_anim.lua), bogies level).
Writes ext/work/gear_geom.json in acf feet (x right, y up, z aft). Pure python + numpy (Blender's python)."""
import os, sys, json
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "obj2blend"))
import xpobj
SRC = r"C:\Program Files (x86)\Steam\steamapps\common\X-Plane 12\Aircraft$1Tu154M"
FT = 0.3048
OFF = np.array([0, 6.7, 70.0]) * FT       # every exterior attachment offset (acf ft)
dv = {"tu154b2/custom/anim/lg/front_pos": 1.0, "tu154b2/custom/anim/lg/front_defl": 0.0,
      "tu154b2/custom/anim/lg/main_pos_left": -1.0, "tu154b2/custom/anim/lg/main_pos_right": -1.0,
      "tu154b2/custom/anim/lg/main_rot_left": 0.0, "tu154b2/custom/anim/lg/main_rot_right": 0.0}
pts = []
for f in ("gears.obj", "fuselage.obj", "wings.obj", "engines.obj"):
    o = xpobj.parse(os.path.join(SRC, "objects", f))
    for b in o.batches:
        if not b.state["draw"] or not o.chain_visible(b.chain, dv):
            continue
        M = np.array(o.chain_matrix(b.chain, dv))
        ids = sorted(set(o.idx[b.first:b.first + b.count]))
        if not ids:
            continue
        v = np.array([o.verts[i][:3] for i in ids])
        pts.append(v @ M[:3, :3].T + M[:3, 3] + OFF)
P = np.concatenate(pts) / FT
out = {}
for name, x0, z0, dx, dzz in (("nose", 0.0, 13.92, 2.5, 4.0), ("left", -18.87, 74.45, 4.0, 9.0),
                              ("right", 18.87, 74.45, 4.0, 9.0)):
    m = (np.abs(P[:, 0] - x0) < dx) & (np.abs(P[:, 2] - z0) < dzz) & (P[:, 1] < -8)
    q = P[m]
    lo = q[q[:, 1].argmin()]
    zs = q[q[:, 1] < lo[1] + 0.15][:, 2]
    out[name] = {"bottom_ft": [round(float(c), 3) for c in lo], "n": int(m.sum()),
                 "z_contacts": sorted(set(round(float(z), 1) for z in zs))[:6] + sorted(set(round(float(z), 1) for z in zs))[-6:]}
m = P[:, 2] > 120; q = P[m]; out["tail_low"] = [round(float(c), 3) for c in q[q[:, 1].argmin()]]
m = P[:, 2] < 20; q = P[m]; out["nose_tip"] = [round(float(c), 3) for c in q[q[:, 2].argmin()]]
out["span_ft"] = round(float(P[:, 0].max() - P[:, 0].min()), 2)
out["length_ft"] = round(float(P[:, 2].max() - P[:, 2].min()), 2)
out["wingtip_right"] = [round(float(c), 3) for c in P[P[:, 0].argmax()]]
m = (np.abs(P[:, 0]) > 5) & (np.abs(P[:, 0]) < 14) & (P[:, 2] > 95); q = P[m]
out["nacelle_low"] = [round(float(c), 3) for c in q[q[:, 1].argmin()]] if len(q) else None
m = (np.abs(P[:, 0]) < 3) & (P[:, 2] > 20) & (P[:, 2] < 60); q = P[m]
out["belly_low"] = [round(float(c), 3) for c in q[q[:, 1].argmin()]]
json.dump(out, open(os.path.join(HERE, "..", "work", "gear_geom.json"), "w"), indent=1)
print(json.dumps(out, indent=1))
