"""CKPT offline gates (plain python + numpy; Blender's python):

    python gates.py            -> ckpt/work/gates.json, prints one line per gate, exit 1 on FAIL

G1 manip binding   every inventory manipulator (obj, ATTR_manip line) has a MouseRect / touch node in the model XML;
                   exceptions listed with reasons (clicks.json kind "excluded")
G2 dref mapping    every anim / visibility / emissive dataref of the sidecar has an L:/A: source in the XML, every
                   sidecar animation has an ASOBO_GT_Anim_Code, every visibility node a Visibility component
G3 pose check      for every animated manipulator mesh: OBJ (xpobj chain_matrix of the baked source) vs glTF
                   (XML ANIM_CODE evaluated -> frame -> glTF sampler -> node world matrix) at sampled dataref values;
                   mesh centroid distance <= TOL_M. Also the XML VISIBILITY_CODE vs xpobj chain_visible.
G4 orphans         no glTF node without mesh / children / animation; every XML Node / ANIM_NAME exists in the glTF;
                   every glTF animation is driven by the XML
G5 XML             parses, component IDs unique, every MouseRect has cursor + tooltip + callback code
G7 screens         screen-material meshes (TU154_PANEL / TU154_EFB) carry no MouseRect except the touch areas
"""
import json
import math
import os
import random
import re
import sys
import xml.etree.ElementTree as ET

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
CK = os.path.abspath(os.path.join(HERE, "..", ".."))
ROOT = os.path.dirname(CK)
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(CK, "tools", "obj2blend"))
sys.path.insert(0, os.path.join(CK, "tools", "ckpt"))
import xpbake  # noqa: E402
from gltf_geom import Gltf  # noqa: E402

GROUP = "TU154M_2024_interior"
AC = os.path.join(ROOT, "project", "PackageSources", "SimObjects", "Airplanes", "TU154M_2024", "common")
GLTF = os.path.join(AC, "model", "x0_%s.gltf" % GROUP)
XML = os.path.join(AC, "model", GROUP + ".xml")
WORK = os.path.join(CK, "work")
SIDECAR = os.path.join(WORK, GROUP + ".xpanim.json")
CLICKS = os.path.join(WORK, "clicks.json")
INV = os.path.join(WORK, "inventory.json")
ACF_DIR = r"C:\Program Files (x86)\Steam\steamapps\common\X-Plane 12\Aircraft$1Tu154M"
FPS = 24.0
TOL_M = 0.003             # 3 mm centroid tolerance
SAMPLES = 4               # random dataref states per animated manip mesh (+ rest + both range ends)
SCREEN_MATS = ("TU154_PANEL", "TU154_EFB")


# ------------------------------------------------------------------ RPN (subset used by the generated XML)
TOK = re.compile(r"\([A-Z]:[^)]*\)|'[^']*'|\S+")


def rpn(code, env, default=0.0):
    """Evaluate MSFS RPN; env(varname) -> value. Supports the operators the generator emits."""
    toks = TOK.findall(code.replace("&gt;", ">").replace("&lt;", "<").replace("&amp;", "&"))
    st, reg = [], {}
    i, skip = 0, 0
    # flatten if{ ... } els{ ... } by recursive descent
    def run(ts):
        j = 0
        while j < len(ts):
            t = ts[j]
            if t.startswith("("):
                st.append(float(env(t[1:-1].split(",")[0].strip())))
            elif t in ("+", "-", "*", "/", "max", "min", ">=", "<=", ">", "<", "==", "!=", "and", "or", "%", "&&", "||"):
                b, a = st.pop(), st.pop()
                st.append({"+": a + b, "-": a - b, "*": a * b, "/": (a / b if b else 0.0), "max": max(a, b),
                           "min": min(a, b), ">=": float(a >= b), "<=": float(a <= b), ">": float(a > b),
                           "<": float(a < b), "==": float(a == b), "!=": float(a != b), "and": float(bool(a and b)),
                           "&&": float(bool(a and b)), "or": float(bool(a or b)), "||": float(bool(a or b)),
                           "%": (math.fmod(a, b) if b else 0.0)}[t])
            elif t in ("!", "not"):
                st.append(float(not st.pop()))
            elif t == "abs":
                st.append(abs(st.pop()))
            elif re.fullmatch(r"sp\d+", t):
                reg[t[2:]] = st.pop()
            elif re.fullmatch(r"l\d+", t):
                st.append(reg.get(t[1:], 0.0))
            elif t == "if{":
                body, els, k = block(ts, j + 1)
                c = st.pop()
                if c:
                    run(body)
                elif els is not None:
                    run(els)
                j = k
                continue
            elif t == "quit":
                return
            else:
                st.append(float(t))
            j += 1

    def block(ts, j):
        depth, body = 1, []
        while True:
            t = ts[j]
            if t.endswith("{"):
                depth += 1
            elif t == "}":
                depth -= 1
                if depth == 0:
                    break
            body.append(t)
            j += 1
        j += 1
        if j < len(ts) and ts[j] == "els{":
            els, j2 = [], j + 1
            depth = 1
            while True:
                t = ts[j2]
                if t.endswith("{"):
                    depth += 1
                elif t == "}":
                    depth -= 1
                    if depth == 0:
                        break
                els.append(t)
                j2 += 1
            return body, els, j2 + 1
        return body, None, j

    run(toks)
    return st[-1] if st else default


# ------------------------------------------------------------------ glTF animation sampling
def quat_mat(q):
    x, y, z, w = q
    return np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                     [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                     [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])


def slerp(a, b, t):
    a, b = np.asarray(a, float), np.asarray(b, float)
    d = float(np.dot(a, b))
    if d < 0:
        b, d = -b, -d
    if d > 0.9995:
        r = a + t * (b - a)
        return r / np.linalg.norm(r)
    th = math.acos(d)
    return (math.sin((1 - t) * th) * a + math.sin(t * th) * b) / math.sin(th)


class Anim:
    def __init__(self, gl):
        self.gl = gl
        g = gl.g
        self.by_node = {}         # node -> [(anim name, path, times, values)]
        for an in g["animations"]:
            for c in an["channels"]:
                s = an["samplers"][c["sampler"]]
                t = gl.acc(s["input"]).astype(float).reshape(-1)
                v = gl.acc(s["output"]).astype(float)
                self.by_node.setdefault(c["target"]["node"], []).append((an["name"], c["target"]["path"], t, v))
        self.parent = {}
        for i, n in enumerate(g["nodes"]):
            for ch in n.get("children", []):
                self.parent[ch] = i

    @staticmethod
    def sample(path, t, v, time):
        if time <= t[0]:
            return v[0]
        if time >= t[-1]:
            return v[-1]
        k = int(np.searchsorted(t, time) - 1)
        f = (time - t[k]) / (t[k + 1] - t[k])
        if path == "rotation":
            return slerp(v[k], v[k + 1], f)
        return v[k] + (v[k + 1] - v[k]) * f

    def local(self, i, times):
        n = self.gl.g["nodes"][i]
        tr = np.array(n.get("translation", [0, 0, 0]), float)
        q = n.get("rotation", [0, 0, 0, 1])
        sc = np.array(n.get("scale", [1, 1, 1]), float)
        for name, path, t, v in self.by_node.get(i, []):
            if name not in times:
                continue
            val = self.sample(path, t, v, times[name])
            if path == "translation":
                tr = val
            elif path == "rotation":
                q = val
            elif path == "scale":
                sc = val
        m = np.eye(4)
        m[:3, :3] = quat_mat(q) * sc
        m[:3, 3] = tr
        return m

    def world(self, i, times):
        m = np.eye(4)
        while i is not None:
            m = self.local(i, times) @ m
            i = self.parent.get(i)
        return m

    def anims_above(self, i):
        out = set()
        while i is not None:
            out.update(a[0] for a in self.by_node.get(i, []))
            i = self.parent.get(i)
        return out


# ------------------------------------------------------------------ XML
def load_xml():
    tree = ET.parse(XML)
    anim_code, vis_code, emi, rects, ids, node_refs = {}, {}, {}, {}, [], set()
    anim_dref = {}
    raw = open(XML, encoding="utf-8").read()
    for m in re.finditer(r"<!--\s*(\S+)\s+\[[^\]]*\].*?-->\s*<UseTemplate Name=\"ASOBO_GT_Anim_Code\">\s*"
                         r"<ANIM_NAME>([^<]+)</ANIM_NAME>", raw):
        anim_dref[m.group(2)] = m.group(1)
    for c in tree.iter("Component"):
        cid = c.get("ID")
        if cid:
            ids.append(cid)
        node = c.get("Node")
        if node:
            node_refs.add(node)
        for ut in c.findall("UseTemplate"):
            nm = ut.get("Name")
            if nm == "ASOBO_GT_Anim_Code":
                anim_code[ut.findtext("ANIM_NAME")] = (ut.findtext("ANIM_CODE"), float(ut.findtext("ANIM_LENGTH") or 0))
            elif nm == "ASOBO_GT_Visibility_Code" and node:
                vis_code[node] = ut.findtext("VISIBILITY_CODE")
            elif nm == "ASOBO_GT_Material_Emissive_Code" and node:
                emi[node] = ut.findtext("EMISSIVE_CODE")
        mr = c.find("MouseRect")
        if mr is not None and node:
            rects[node] = mr
    return tree, anim_code, vis_code, emi, rects, ids, node_refs, anim_dref


# ------------------------------------------------------------------ gates
def g1(inv, clicks):
    want = {(m["obj"], m["line"]) for m in inv["manips"]}
    bound, excluded, other = set(), {}, {}
    for node, c in clicks.items():
        for ln in c["manip_lines"]:
            key = (c["src"], ln)
            if c["mouserect"] or c["kind"] == "touch":
                bound.add(key)
            elif c["kind"] == "excluded":
                excluded[key] = c["notes"]
            else:
                other[key] = "%s: no events (%s)" % (c["kind"], c["notes"])
    unbound = sorted(want - bound - set(excluded))
    ok = not unbound
    exc = {"%s:%d" % k: v for k, v in sorted(excluded.items()) if k not in bound}
    return {"pass": ok, "inventory_manips": len(want), "bound": len(want & bound), "excluded": len(exc),
            "exceptions": exc, "unbound": ["%s:%d %s" % (k[0], k[1], other.get(k, "")) for k in unbound][:50],
            "extra_bound_not_in_inventory": len(bound - want)}


def g2(sc, anim_code, vis_code, emi, gl_anims):
    bad = []
    names = {a["anim"] for a in sc["anims"]}
    for a in sorted(names):
        if a not in anim_code:
            bad.append("anim %s: no ASOBO_GT_Anim_Code" % a)
        elif not re.search(r"\([A-Z]:", anim_code[a][0]):
            bad.append("anim %s: code reads no variable" % a)
    for v in sc["visibility"]:
        if v["node"] not in vis_code:
            bad.append("visibility %s: no component" % v["node"])
        else:
            for rule in v["rules"]:
                if rule[1] and not re.search(r"\([A-Z]:", vis_code[v["node"]]):
                    bad.append("visibility %s: no variable" % v["node"])
    nlight = 0
    for ll in sc["light_levels"]:
        if ll.get("material") == "TU154_INVISIBLE":
            continue
        nlight += 1
        if ll["node"] not in emi:
            bad.append("light level %s (%s): no emissive component" % (ll["node"], (ll["light_level"] or [0, 0, "default"])[2]))
    drefs = {a["dref"] for a in sc["anims"]} | {r[1] for v in sc["visibility"] for r in v["rules"] if r[1]} | \
        {ll["light_level"][2] for ll in sc["light_levels"] if ll.get("light_level")}
    return {"pass": not bad, "anims": len(names), "visibility_nodes": len(sc["visibility"]), "emissive_nodes": nlight,
            "drefs": len(drefs), "problems": bad[:50], "n_problems": len(bad)}


def g3(sc, gl, anim, anim_code, vis_code, anim_dref, rng):
    """pose + visibility of every animated manip mesh"""
    names = [n.get("name") for n in gl.g["nodes"]]
    idx = {n: i for i, n in enumerate(names)}
    frame_map = dict((k, v) for k, v in sc["frame_map"])
    srcs = {s["name"]: s for s in sc["sources"]}
    objs = {}
    # glTF mesh centroids (local) per node
    W0 = None
    res = {"checked_meshes": 0, "samples": 0, "max_err_m": 0.0, "fails": [], "vis_checked": 0, "vis_fails": [],
           "static_ref_err_m": None}
    meshes = [m for m in sc.get("meshes") or sc["manips"] if m["node"] in idx and "mesh" in gl.g["nodes"][idx[m["node"]]]]
    res["population"] = "all meshes" if sc.get("meshes") else "manipulator meshes"
    prim_cache = {}

    def local_pts(i):
        if i not in prim_cache:
            pts = []
            for p in gl.g["meshes"][gl.g["nodes"][i]["mesh"]]["primitives"]:
                pos = gl.acc(p["attributes"]["POSITION"]).astype(float)
                ix = gl.acc(p["indices"]).astype(np.int64).reshape(-1, 3) if "indices" in p else \
                    np.arange(len(pos)).reshape(-1, 3)
                pts.append(pos[ix].mean(axis=1))
            prim_cache[i] = np.vstack(pts)
        return prim_cache[i]

    def obj_of(src):
        if src not in objs:
            path = srcs[src]["path"]
            objs[src], _ = xpbake.parse_baked(path)
            o = objs[src]
            o._V = np.array([v[:3] for v in o.verts], float)
            o._I = np.array(o.idx, np.int64)
            o._by_line = {b.line: b for b in o.batches}
        return objs[src]

    def obj_centroids(o, lines, dvals):
        pts = []
        for ln in lines:
            b = o._by_line.get(ln)
            if b is None:
                continue
            M = np.array(o.chain_matrix(b.chain, dvals), float)
            tri = o._V[o._I[b.first:b.first + b.count]].reshape(-1, 3, 3).mean(axis=1)
            pts.append((np.c_[tri, np.ones(len(tri))] @ M.T)[:, :3])
        return np.vstack(pts) if pts else None

    def env_for(dvals):
        def env(var):
            return dvals.get(("var", var), 0.0)
        return env

    def times_for(dvals, an_names):
        t = {}
        for a in an_names:
            code, length = anim_code.get(a, (None, 0))
            if code is None:
                continue
            d = anim_dref.get(a)
            v = dvals.get(d, frame_map.get(d, {}).get("vmin", 0.0))
            fr = rpn(code, lambda var: v)
            t[a] = fr / FPS
        return t

    # 1) calibrate the XP -> glTF frame on static meshes (centroid of centroids)
    deltas = []
    for m in meshes:
        i = idx[m["node"]]
        if anim.anims_above(i):
            continue
        src = os.path.splitext(m["src"])[0]
        o = obj_of(src)
        c = obj_centroids(o, m["lines"], {})
        if c is None:
            continue
        off = np.array(srcs[src]["offset_m"], float)
        g = (np.c_[local_pts(i), np.ones(len(local_pts(i)))] @ anim.world(i, {}).T)[:, :3]
        deltas.append((c.mean(axis=0) + off, g.mean(axis=0)))
        if len(deltas) > 200:
            break
    # candidate axis maps
    cands = {"identity": lambda p: p, "flip_x": lambda p: p * [-1, 1, 1], "flip_z": lambda p: p * [1, 1, -1],
             "flip_xz": lambda p: p * [-1, 1, -1]}
    best = min(cands, key=lambda k: np.mean([np.linalg.norm(cands[k](a) - b) for a, b in deltas]))
    conv = cands[best]
    res["axis_map"] = best
    res["static_ref_err_m"] = float(np.max([np.linalg.norm(conv(a) - b) for a, b in deltas])) if deltas else None
    res["static_ref_meshes"] = len(deltas)

    # 2) animated manip meshes
    for m in meshes:
        i = idx[m["node"]]
        an_names = anim.anims_above(i)
        vis = vis_code.get(m["node"])
        if not an_names and not vis:
            continue
        src = os.path.splitext(m["src"])[0]
        o = obj_of(src)
        drefs = {anim_dref[a] for a in an_names if a in anim_dref}
        states = []
        rest = {d: frame_map[d]["vmin"] for d in drefs if d in frame_map}
        states.append(rest)
        states.append({d: frame_map[d]["vmax"] for d in drefs if d in frame_map})
        for _ in range(SAMPLES):
            states.append({d: rng.uniform(frame_map[d]["vmin"], frame_map[d]["vmax"]) for d in drefs if d in frame_map})
        off = np.array(srcs[src]["offset_m"], float)
        lp = local_pts(i)
        res["checked_meshes"] += 1
        res.setdefault("checked_nodes", []).append(m["node"])
        worst = 0.0
        g_rest = None
        for dv in states:
            if not an_names:
                break
            c = obj_centroids(o, m["lines"], dv)
            if c is None:
                break
            a = conv(c.mean(axis=0) + off)
            g = (np.c_[lp, np.ones(len(lp))] @ anim.world(i, times_for(dv, an_names)).T)[:, :3].mean(axis=0)
            e = float(np.linalg.norm(a - g))
            if g_rest is None:
                g_rest = g
            elif np.linalg.norm(g - g_rest) > 1e-4:
                res["moved_samples"] = res.get("moved_samples", 0) + 1
            worst = max(worst, e)
            res["samples"] += 1
            if e > TOL_M:
                res["fails"].append({"node": m["node"], "src": "%s:%s" % (src, m["lines"][:1]), "err_m": round(e, 4),
                                     "dvals": {k: round(v, 4) for k, v in dv.items()}})
                break
        res["max_err_m"] = max(res["max_err_m"], worst)
        # visibility: XML code vs xpobj chain at the sampled visibility drefs
        if vis:
            b = o._by_line.get(m["lines"][0])
            if b is None:
                continue
            vops = [o.ops[k] for k in b.chain if o.ops[k].kind in ("show", "hide") and o.ops[k].dref]
            vars_ = re.findall(r"\(([A-Z]:[^,)]+)", vis)
            vd = [op.dref for op in vops]
            # rule order in the code = chain order: variable k <-> vops[k]
            if len(vars_) != len(vops):
                res["vis_fails"].append({"node": m["node"], "why": "rule count %d xml vs %d obj" % (len(vars_), len(vops))})
                continue
            vals_by_dref = {}
            for op in vops:
                lo, hi = sorted((op.keys[0][0], op.keys[1][0]))
                vals_by_dref.setdefault(op.dref, set()).update({lo, hi, lo - 1, hi + 1, (lo + hi) / 2, 0.0})
            dlist = sorted(vals_by_dref)
            for _ in range(12):
                dv = {d: rng.choice(sorted(vals_by_dref[d])) for d in dlist}
                env = {}
                for var, op in zip(vars_, vops):
                    env[var] = dv[op.dref]
                x = bool(rpn(vis, lambda var: env.get(var, 0.0)))
                y = o.chain_visible(b.chain, dv)
                res["vis_checked"] += 1
                if x != y:
                    res["vis_fails"].append({"node": m["node"], "dvals": dv, "xml": x, "obj": y})
                    break
    res["max_err_m"] = round(res["max_err_m"], 5)
    res["anims_without_dref"] = sorted(a for a in anim_code if a not in anim_dref)[:20]
    if res["anims_without_dref"] or not res.get("moved_samples"):
        res["fails"].append({"why": "self-test: anim->dref lookup incomplete or no sample moved (check is vacuous)"})
    res["pass"] = not res["fails"] and not res["vis_fails"] and (res["static_ref_err_m"] or 0) <= TOL_M
    res["n_fails"], res["fails"] = len(res["fails"]), res["fails"][:30]
    res["n_vis_fails"], res["vis_fails"] = len(res["vis_fails"]), res["vis_fails"][:30]
    return res


def g4(gl, anim, node_refs, anim_code):
    g = gl.g
    names = [n.get("name") for n in g["nodes"]]
    W = gl.world()
    orphans = [names[i] for i, n in enumerate(g["nodes"])
               if "mesh" not in n and not n.get("children") and i not in anim.by_node]
    unreachable = [names[i] for i in range(len(names)) if i not in W]
    nameset = set(names)
    missing_nodes = sorted(n for n in node_refs if n not in nameset)
    gl_anims = {a["name"] for a in g["animations"]}
    missing_anims = sorted(a for a in anim_code if a not in gl_anims)
    undriven = sorted(gl_anims - set(anim_code))
    ok = not (orphans or unreachable or missing_nodes or missing_anims or undriven)
    return {"pass": ok, "nodes": len(names), "orphans": orphans[:30], "n_orphans": len(orphans),
            "unreachable": unreachable[:30], "xml_nodes_missing_in_gltf": missing_nodes[:30],
            "xml_anims_missing_in_gltf": missing_anims[:30], "gltf_anims_not_in_xml": undriven[:30]}


def g5(ids, rects):
    dup = sorted({i for i in ids if ids.count(i) > 1}) if len(ids) != len(set(ids)) else []
    bad = []
    for node, mr in rects.items():
        if mr.find(".//Cursor") is None or not (mr.findtext(".//TooltipID") or "").strip():
            bad.append(node + ": cursor/tooltip")
        code = mr.findtext("CallbackCode/IMCodeInstances/IMDefault") or ""
        if not code.strip():
            bad.append(node + ": empty IMCodeInstances/IMDefault callback")
        cb = mr.find("CallbackCode")
        # <CallbackCode><Code> parsed but never executed -> IM form only, no legacy tags
        if cb is not None and (cb.find("Code") is not None or (cb.text or "").strip()):
            bad.append(node + ": legacy <Code> in CallbackCode")
        if any(mr.find(t) is not None for t in ("MouseFlags", "Cursor", "TooltipText", "TooltipID")):
            bad.append(node + ": legacy MouseRect tag mixed in")
        if not (mr.findtext("IMMouseFlagsInstances/IMDefault") or "").strip():
            bad.append(node + ": no IMMouseFlagsInstances/IMDefault")
        if re.search(r"None", ET.tostring(mr, encoding="unicode")):
            bad.append(node + ": 'None' in MouseRect")
        if code.count("{") != code.count("}") or code.count("(") != code.count(")"):
            bad.append(node + ": unbalanced RPN")
    return {"pass": not dup and not bad, "components": len(ids), "mouserects": len(rects), "duplicate_ids": dup[:20],
            "problems": bad[:30]}


def g7(gl, rects, clicks):
    """screens: a MouseRect on a screen-material mesh only where X-Plane has a manipulator on that mesh (keys drawn
    on the panel texture) or a touch area (ckpt_screen_clicks.md); every touch area present with its L:vars"""
    g = gl.g
    mats = [m.get("name") for m in g.get("materials", [])]
    bad, screens, manip_screens = [], 0, 0
    for n in g["nodes"]:
        if "mesh" not in n:
            continue
        ms = {mats[p["material"]] for p in g["meshes"][n["mesh"]]["primitives"] if p.get("material") is not None}
        if ms & set(SCREEN_MATS):
            screens += 1
            nm = n.get("name")
            if nm in rects:
                if nm in clicks and clicks[nm]["kind"] != "excluded":
                    manip_screens += 1
                else:
                    bad.append(nm)
    touch = {nm: nm for nm, c in clicks.items() if c["kind"] == "touch"}
    missing = []
    for area in ("EFB_LAND", "EFB_PORT", "PAPER", "IPAD_OLD"):
        nodes = [nm for nm, c in clicks.items() if c["kind"] == "touch" and any(area in lv for lv in c["lvars"])]
        if not nodes:
            missing.append(area)
            continue
        code = "".join(ET.tostring(rects[nm], encoding="unicode") for nm in nodes if nm in rects)
        for suf in ("_X", "_Y", "_CNT", "_HELD", "_WUP", "_WDN"):
            if "T154_TOUCH_%s%s" % (area, suf) not in code:
                missing.append(area + suf)
    return {"pass": not bad and not missing, "screen_meshes": screens, "screen_meshes_with_source_manip": manip_screens,
            "screen_mouserect_without_source_manip": bad[:30], "touch_missing": missing,
            "touch_nodes": sorted(touch.values())}


def main():
    rng = random.Random(154)
    inv = json.load(open(INV, encoding="utf-8"))
    sc = json.load(open(SIDECAR, encoding="utf-8"))
    sc["frame_map"] = [(k, {"vmin": v["vmin"], "vmax": v["vmax"], "frames": v["frames"]}) for k, v in sc["frame_map"].items()]
    clicks = json.load(open(CLICKS, encoding="utf-8"))["clicks"]
    gl = Gltf(GLTF)
    anim = Anim(gl)
    tree, anim_code, vis_code, emi, rects, ids, node_refs, anim_dref = load_xml()
    out = {}
    out["G1_manips_bound"] = g1(inv, clicks)
    out["G2_drefs_mapped"] = g2(sc, anim_code, vis_code, emi, None)
    out["G3_pose"] = g3(sc, gl, anim, anim_code, vis_code, anim_dref, rng)
    out["G4_orphans"] = g4(gl, anim, node_refs, anim_code)
    out["G5_xml"] = g5(ids, rects)
    out["G7_screens"] = g7(gl, rects, clicks)
    with open(os.path.join(WORK, "gates.json"), "w", encoding="utf-8") as f:
        json.dump(out, f, indent=1, default=str)
    allok = True
    for k, v in out.items():
        allok &= bool(v["pass"])
        brief = {a: b for a, b in v.items() if not isinstance(b, (list, dict)) or (b and len(json.dumps(b)) < 300)}
        print(k, "PASS" if v["pass"] else "FAIL", json.dumps(brief, default=str)[:900])
    print("CKPT GATES", "PASS" if allok else "FAIL")
    sys.exit(0 if allok else 1)


if __name__ == "__main__":
    main()
