"""Offline gate: exported MSFS glTF (LOD0) node poses vs the X-Plane OBJ evaluator (pure python + numpy).

    python gltf_pose_check.py [--group TU154M_2024_ext] [--tol 0.002]

For every pose (all datarefs at 0, 1/3, 1/2, 2/3, 1 of their frame range, plus targeted poses: gear half/full,
flaps per detent, reversers, bogie tilt) the glTF animations are sampled at the frame the behaviors XML computes
for that dataref value (frame = (v - vmin)/(vmax - vmin) * F, glTF time = frame / fps) and each mesh's world
bounds are compared with the X-Plane chain matrices of the batches it came from (xpobj, with the same
dref_range extrapolation as the converter). Also: triangle count, animation set vs sidecar, LOD files present,
LOD1/LOD2 rest-pose bounds within 2 % of LOD0.  Prints "POSE GATE PASS|FAIL".
"""
import json
import math
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, os.path.join(HERE, "obj2blend"))
import xpobj  # noqa: E402

MODEL = os.path.join(ROOT, "project", "PackageSources", "SimObjects", "Airplanes", "TU154M_2024", "common", "model")
WORK = os.path.join(ROOT, "ext", "work")


# ------------------------------------------------------------------ glTF
def load(path):
    g = json.load(open(path, encoding="utf-8"))
    bins = {}
    for b in g["buffers"]:
        bins[b["uri"]] = open(os.path.join(os.path.dirname(path), b["uri"]), "rb").read()
    return g, bins


def acc(g, bins, i):
    a = g["accessors"][i]
    bv = g["bufferViews"][a["bufferView"]]
    data = bins[g["buffers"][bv["buffer"]]["uri"]]
    ct = {5126: "<f4", 5125: "<u4", 5123: "<u2", 5121: "<u1"}[a["componentType"]]
    n = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}[a["type"]]
    off = bv.get("byteOffset", 0) + a.get("byteOffset", 0)
    stride = bv.get("byteStride", 0)
    item = np.dtype(ct).itemsize * n
    if stride and stride != item:
        raw = np.frombuffer(data, dtype=np.uint8, count=stride * (a["count"] - 1) + item, offset=off)
        arr = np.stack([np.frombuffer(raw[k * stride:k * stride + item].tobytes(), dtype=ct) for k in range(a["count"])])
    else:
        arr = np.frombuffer(data, dtype=ct, count=a["count"] * n, offset=off)
    return arr.reshape(a["count"], n).astype(np.float64) if n > 1 else arr.astype(np.float64)


def q2m(q):
    x, y, z, w = q
    n = math.sqrt(x * x + y * y + z * z + w * w) or 1.0
    x, y, z, w = x / n, y / n, z / n, w / n
    return np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                     [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                     [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])


def slerp(a, b, t):
    a, b = np.asarray(a), np.asarray(b)
    d = float(np.dot(a, b))
    if d < 0:
        b, d = -b, -d
    if d > 0.9995:
        r = a + t * (b - a)
        return r / np.linalg.norm(r)
    th = math.acos(min(1.0, d))
    return (math.sin((1 - t) * th) * a + math.sin(t * th) * b) / math.sin(th)


def sample(times, vals, t, path):
    if t <= times[0]:
        return vals[0]
    if t >= times[-1]:
        return vals[-1]
    k = int(np.searchsorted(times, t) - 1)
    f = (t - times[k]) / (times[k + 1] - times[k])
    if path == "rotation":
        return slerp(vals[k], vals[k + 1], f)
    return vals[k] + f * (vals[k + 1] - vals[k])


class Gltf:
    def __init__(self, path):
        self.g, self.bins = load(path)
        g = self.g
        self.parent = {}
        for i, n in enumerate(g["nodes"]):
            for c in n.get("children", []):
                self.parent[c] = i
        self.anims = {}
        for a in g.get("animations", []):
            ch = []
            for c in a["channels"]:
                s = a["samplers"][c["sampler"]]
                ch.append((c["target"]["node"], c["target"]["path"], acc(g, self.bins, s["input"]),
                           acc(g, self.bins, s["output"])))
            self.anims[a["name"]] = ch
        self.mesh_pos = {}

    def trs(self, over):
        out = []
        for i, n in enumerate(self.g["nodes"]):
            t = np.array(over.get((i, "translation"), n.get("translation", [0, 0, 0])), dtype=float)
            r = over.get((i, "rotation"), n.get("rotation", [0, 0, 0, 1]))
            s = np.array(over.get((i, "scale"), n.get("scale", [1, 1, 1])), dtype=float)
            M = np.eye(4)
            M[:3, :3] = q2m(r) * s
            M[:3, 3] = t
            if "matrix" in n:
                M = np.array(n["matrix"]).reshape(4, 4).T
            out.append(M)
        return out

    def world(self, local):
        W = [None] * len(local)

        def w(i):
            if W[i] is None:
                W[i] = local[i] if i not in self.parent else w(self.parent[i]) @ local[i]
            return W[i]
        for i in range(len(local)):
            w(i)
        return W

    def positions(self, mi):
        if mi not in self.mesh_pos:
            self.mesh_pos[mi] = [acc(self.g, self.bins, p["attributes"]["POSITION"]) for p in self.g["meshes"][mi]["primitives"]]
        return self.mesh_pos[mi]


def gl2xp(p):
    return np.column_stack((-p[:, 0], p[:, 1], -p[:, 2]))


# ------------------------------------------------------------------ main
def main(argv):
    group = argv[argv.index("--group") + 1] if "--group" in argv else "TU154M_2024_ext"
    tol = float(argv[argv.index("--tol") + 1]) if "--tol" in argv else 0.002
    job = json.load(open(os.path.join(HERE, "ext_job.json"), encoding="utf-8"))
    rng = job["options"].get("dref_range", {})
    sc = json.load(open(os.path.join(WORK, group + ".xpanim.json"), encoding="utf-8"))
    mm = json.load(open(os.path.join(WORK, group + ".meshmap.json"), encoding="utf-8"))
    fmap = sc["frame_map"]
    res = []

    def check(name, ok, detail=""):
        res.append(bool(ok))
        print("%s  %s  %s" % ("PASS" if ok else "FAIL", name, detail))

    G = Gltf(os.path.join(MODEL, "x0_%s.gltf" % group))
    # XP objects
    objs = {}
    for s in sc["sources"]:
        o = xpobj.parse(s["path"])
        for op in o.ops:
            if op.kind in ("trans", "rot"):
                xpobj.fix_keys(op)
            r = rng.get(op.dref) if op.dref else None
            if r and op.kind in ("trans", "rot"):
                xpobj.extend_op(op, r[0], r[1], r[2] if len(r) > 2 else None)
        objs[os.path.basename(s["path"])] = (o, np.array(s["offset_m"]))
    # tris
    gt = sum(G.g["accessors"][p["indices"]]["count"] // 3 for m in G.g["meshes"] for p in m["primitives"])
    check("gltf tris == sidecar tris", gt == sc["stats"]["tris"], "gltf %d sidecar %d" % (gt, sc["stats"]["tris"]))
    exp = {a["anim"] for a in sc["anims"]}
    check("gltf animations == sidecar", set(G.anims) == exp, "gltf %d sidecar %d missing %s" % (
        len(G.anims), len(exp), sorted(exp - set(G.anims))[:4]))
    fps = {}
    for a in sc["anims"]:
        ch = G.anims.get(a["anim"])
        if ch:
            tmax = max(c[2][-1] for c in ch)
            fps[a["dref"]] = fmap[a["dref"]]["frames"] / tmax if tmax > 0 else 24.0
    # group meshes by (src, lines)
    groups = {}
    for i, n in enumerate(G.g["nodes"]):
        if "mesh" not in n:
            continue
        m = mm.get("x0_" + n["name"]) or mm.get(n["name"])
        if not m:
            continue
        groups.setdefault((m["src"], tuple(m["lines"])), []).append(i)
    check("mesh map covers glTF meshes", sum(len(v) for v in groups.values()) == sum(1 for n in G.g["nodes"] if "mesh" in n),
          "%d groups" % len(groups))

    def pose_vals(f, extra=None):
        dv = {}
        for d, m in fmap.items():
            dv[d] = m["vmin"] + (m["vmax"] - m["vmin"]) * f
        dv.update(extra or {})
        return dv

    poses = [("all@%.2f" % f, pose_vals(f)) for f in (0.0, 1 / 3.0, 0.5, 2 / 3.0, 1.0)]
    gear = ["tu154b2/custom/anim/lg/front_pos", "tu154b2/custom/anim/lg/main_pos_left", "tu154b2/custom/anim/lg/main_pos_right"]
    poses.append(("gear half", pose_vals(0.0, {d: 0.5 for d in gear})))
    poses.append(("gear down static", pose_vals(0.0, {gear[0]: 1, gear[1]: -2.5, gear[2]: -2.5,
                                                       "tu154b2/custom/anim/lg/main_rot_left": 0,
                                                       "tu154b2/custom/anim/lg/main_rot_right": 0,
                                                       "tu154b2/custom/anim/lg/front_defl": 2.0})))
    for fl, fo in ((15, 13), (28, 25), (36, 32), (45, 40)):
        poses.append(("flaps %d" % fl, pose_vals(0.0, {"sim/flightmodel/controls/wing1l_fla1def": fl,
                                                       "sim/flightmodel/controls/wing1r_fla1def": fl,
                                                       "sim/flightmodel/controls/wing2l_fla2def": fo,
                                                       "sim/flightmodel/controls/wing2r_fla2def": fo,
                                                       "sim/flightmodel2/controls/slat1_deploy_ratio": 1.0})))
    poses.append(("surfaces deflected", pose_vals(0.5, {"sim/flightmodel/controls/wing3l_ail1def": 18,
                                                        "sim/flightmodel/controls/wing3r_ail1def": -18,
                                                        "tu154b2/custom/anim/elev_anim_L": -22,
                                                        "tu154b2/custom/anim/elev_anim_R": -22,
                                                        "tu154b2/custom/anim/rudder_anim": 20,
                                                        "sim/cockpit2/controls/elevator_trim": -0.6,
                                                        "tu154b2/custom/sc/rev_eff_0": 1.0,
                                                        "tu154b2/custom/sc/rev_eff_2": 1.0,
                                                        "tu154b2/custom/anim/wing_flx_left": 2.5,
                                                        "tu154b2/custom/anim/wing_flx_right": 2.5})))
    worst_all = 0.0
    for pname, dv in poses:
        over = {}
        for a in sc["anims"]:
            d = a["dref"]
            ch = G.anims.get(a["anim"])
            if not ch or d not in dv:
                continue
            m = fmap[d]
            v = dv[d]
            if m.get("loop"):
                v = math.fmod(v, m["loop"])
            frame = min(max((v - m["vmin"]) / (m["vmax"] - m["vmin"]) * m["frames"], 0), m["frames"])
            t = frame / fps[d]
            for node, path, times, vals in ch:
                over[(node, path)] = sample(times, vals, t, path)
        W = G.world(G.trs(over))
        worst, worst_g = 0.0, None
        for (src, lines), nodes in groups.items():
            o, off = objs[src]
            bs = [b for b in o.batches if b.line in lines]
            if not bs:
                continue
            ids = set()
            for b in bs:
                ids.update(o.idx[b.first:b.first + b.count])
            M = np.array(o.chain_matrix(bs[0].chain, dv))
            v = np.array([o.verts[i][:3] for i in sorted(ids)])
            xp = v @ M[:3, :3].T + M[:3, 3] + off
            gp = []
            for ni in nodes:
                Wn = W[ni]
                for p in G.positions(G.g["nodes"][ni]["mesh"]):
                    gp.append(gl2xp(p @ Wn[:3, :3].T + Wn[:3, 3]))
            gp = np.concatenate(gp)
            err = max(np.abs(gp.min(0) - xp.min(0)).max(), np.abs(gp.max(0) - xp.max(0)).max())
            if err > worst:
                worst, worst_g = err, (src, lines[:3])
        worst_all = max(worst_all, worst)
        check("pose %-20s" % pname, worst < tol, "worst mesh bounds err %.2e m %s" % (worst, worst_g if worst > tol else ""))
    # LODs
    lods = sorted(f for f in os.listdir(MODEL) if f.endswith("_%s.gltf" % group) and f[0] == "x")
    check("LOD files", len(lods) == len(job.get("lods", [1])), str(lods))
    b0 = None
    for f in lods:
        L = Gltf(os.path.join(MODEL, f))
        W = L.world(L.trs({}))
        pts = []
        tris = 0
        for i, n in enumerate(L.g["nodes"]):
            if "mesh" in n:
                for p in L.positions(n["mesh"]):
                    pts.append(gl2xp(p @ W[i][:3, :3].T + W[i][:3, 3]))
                tris += sum(L.g["accessors"][p["indices"]]["count"] // 3 for p in L.g["meshes"][n["mesh"]]["primitives"])
        P = np.concatenate(pts)
        b = (P.min(0), P.max(0))
        if b0 is None:
            b0 = b
            span = b0[1] - b0[0]
        err = max(np.abs(b[0] - b0[0]).max(), np.abs(b[1] - b0[1]).max()) / span.max()
        check("LOD %s bounds" % f, err < 0.02, "tris %d, rel bounds err %.4f, extent xp m %s" % (tris, err, np.round(b[1] - b[0], 2)))
        check("LOD %s animations" % f, set(L.anims) == set(G.anims), "%d" % len(L.anims))
    n_bad = res.count(False)
    print("%d checks, %d failed" % (len(res), n_bad))
    print("POSE GATE", "PASS" if n_bad == 0 else "FAIL")
    return 0 if n_bad == 0 else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
