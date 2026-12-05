"""CKPT acceptance matrix: acceptance/ckpt_matrix.csv, one row per X-Plane manipulator (+ CKPT gate rows).

    python acceptance_tu.py      (after convert_tu.py, gen_model_xml.py, gates.py)

Columns (CONTRACT): id, feature, offline_gate, offline_result, sim_check  (+ area, kind, lvars, node for the coordinator).
The sim_check column of an existing matrix is kept (coordinator fills it in the MSFS acceptance pass).
Area = coarse cockpit zone from the mesh centroid in X-Plane aircraft coordinates (x right, y up, z aft, metres).
"""
import csv
import json
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "..", "ckpt"))
import gates  # noqa: E402
from gltf_geom import Gltf  # noqa: E402

ROOT = gates.ROOT
OUT = os.path.join(ROOT, "acceptance", "ckpt_matrix.csv")
CENTROIDS = os.path.join(gates.WORK, "node_centroids_xp.json")


def area_of(p, obj):
    """p = (x right, y up, z aft) in metres, X-Plane aircraft frame (acf reference point)."""
    x, y, z = p
    if obj.startswith("azs_panels"):
        return "CB panels"
    if obj.startswith("cockpit_eng"):
        return "FE panel"
    if y > 1.05 and z < 1.2:
        return "overhead"
    if z > 1.25:
        return "FE panel" if x > 0.25 else "navigator / aft"
    if abs(x) < 0.3 and y < 0.55 and z > -0.75:
        return "pedestal"
    if z < -0.3 and y > 0.2:
        return "main panel" if abs(x) < 0.95 else ("left side" if x < 0 else "right side")
    if x < -0.3:
        return "left console"
    if x > 0.3:
        return "right console"
    return "centre"


def node_centroids(gl):
    """{node name: centroid in X-Plane frame} (glTF -> XP = flip x and z, gates G3 axis map)."""
    out = {}
    for ni, name, mat, tris, uv in gl.prims():
        c = tris.reshape(-1, 3).mean(axis=0)
        a = out.setdefault(name, [np.zeros(3), 0])
        a[0] += c * len(tris)
        a[1] += len(tris)
    return {k: [float(-v[0][0] / v[1]), float(v[0][1] / v[1]), float(-v[0][2] / v[1])] for k, v in out.items() if v[1]}


def main():
    inv = json.load(open(gates.INV, encoding="utf-8"))
    clicks = json.load(open(gates.CLICKS, encoding="utf-8"))["clicks"]
    g = json.load(open(os.path.join(gates.WORK, "gates.json"), encoding="utf-8"))
    gl = Gltf(gates.GLTF)
    cents = node_centroids(gl)
    json.dump(cents, open(CENTROIDS, "w", encoding="utf-8"))
    pose_fail = {f.get("node") for f in g["G3_pose"].get("fails", [])} | \
        {f.get("node") for f in g["G3_pose"].get("vis_fails", [])}
    checked = set(g["G3_pose"].get("checked_nodes", []))
    old = {}
    if os.path.exists(OUT):
        with open(OUT, encoding="utf-8") as f:
            for r in csv.DictReader(f):
                old[r["id"]] = r.get("sim_check", "")
    by_manip = {}
    for node, c in clicks.items():
        for ln in c["manip_lines"]:
            by_manip.setdefault((c["src"], ln), []).append((node, c))
    rows = []
    for m in inv["manips"]:
        key = (m["obj"], m["line"])
        nodes = by_manip.get(key, [])
        mid = "%s:%d" % key
        man = m["manip"]
        target = man.get("cmd") or man.get("dref") or man.get("cmd_up") or ""
        if not target:
            for k in ("drefs", "cmds", "dref_x", "cmd_pos"):
                if man.get(k):
                    target = str(man[k])
                    break
        tip = man.get("tooltip") or ""
        feat = "%s %s%s" % (man["type"], target, (" (%s)" % tip) if tip else "")
        if not nodes:
            res, gate, kind, lv, nd, area = "FAIL", "G1", "", "", "", ""
        else:
            c0 = nodes[0][1]
            kind = c0["kind"]
            lv = " ".join(sorted({v for _, c in nodes for v in c["lvars"]}))
            nd = " ".join(n for n, _ in nodes)
            ps = [cents[n] for n, _ in nodes if n in cents]
            area = area_of(np.mean(ps, axis=0), m["obj"]) if ps else ""
            if kind == "excluded":
                res, gate = "EXCEPTION: " + c0["notes"], "G1 exception list"
            else:
                bad = [n for n, _ in nodes if n in pose_fail]
                posed = any(n in checked for n, _ in nodes)
                gate = "G1 bound + G5 IM MouseRect" + (" + G3 pose/vis" if posed else "")
                if kind == "touch":
                    gate += " + G7 touch L:vars"
                res = "FAIL (pose %s)" % bad if bad else "PASS"
        rows.append({"id": mid, "feature": feat, "area": area, "kind": kind, "lvars": lv, "node": nd,
                     "offline_gate": gate, "offline_result": res, "sim_check": old.get(mid, "")})
    # gate rows (non-manipulator features)
    for gk, feat in (("G2_drefs_mapped", "every anim / visibility / emissive dataref bound in the model XML"),
                     ("G3_pose", "OBJ vs glTF pose + visibility at sampled dataref values"),
                     ("G4_orphans", "no orphan glTF nodes; XML nodes / anims exist"),
                     ("G5_xml", "model XML well-formed, unique IDs, IM-form MouseRects"),
                     ("G7_screens", "screens = TU154_PANEL / TU154_EFB, touch areas EFB_LAND/EFB_PORT/PAPER")):
        v = g[gk]
        rid = "CKPT-" + gk.split("_")[0]
        rows.append({"id": rid, "feature": feat, "area": "", "kind": "gate", "lvars": "", "node": "",
                     "offline_gate": "gates.py " + gk, "offline_result": "PASS" if v["pass"] else "FAIL",
                     "sim_check": old.get(rid, "")})
    for rid, feat in (("CKPT-LOOK-GREEN", "standard green cockpit look renders (Blender offline)"),
                      ("CKPT-LOOK-PL", "PL beige look via texture_pl fallback renders (Blender offline)"),
                      ("CKPT-CAM", "VC cameras: captain, FO, navigator, engineer + close-ups UNS/overhead/FE/pedestal")):
        rows.append({"id": rid, "feature": feat, "area": "", "kind": "feature", "lvars": "", "node": "",
                     "offline_gate": "renders / cameras.cfg", "offline_result": "see status/CKPT.md",
                     "sim_check": old.get(rid, "")})
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    cols = ["id", "feature", "offline_gate", "offline_result", "sim_check", "area", "kind", "lvars", "node"]
    with open(OUT, "w", encoding="utf-8", newline="") as f:
        w = csv.DictWriter(f, fieldnames=cols)
        w.writeheader()
        w.writerows(rows)
    from collections import Counter
    print("matrix %s: %d rows; results %s; areas %s" % (
        OUT, len(rows), Counter(r["offline_result"].split(":")[0] for r in rows),
        Counter(r["area"] for r in rows if r["area"])))


if __name__ == "__main__":
    main()
