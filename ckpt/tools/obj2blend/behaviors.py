"""Model XML + behaviors generator (pure python, no bpy).

    python behaviors.py --sidecar x.xpanim.json --map dataref_map.json --lods x0_ext.gltf x1_ext.gltf ...
                        --out model\\TU154M_2024_ext.xml [--extra extra_behaviors.xml] [--minsize 70 30 10]

Builds, from the importer sidecar:
  ASOBO_GT_Anim_Code       one per glTF animation (= one per dataref), ANIM_CODE maps the SimVar expression
                           (dataref_map.json, value in X-Plane units) linearly onto frames 0..F
  ASOBO_GT_Visibility_Code one per node with ANIM_show/ANIM_hide rules (rules evaluated in X-Plane order)
  ASOBO_GT_Material_Emissive_Code  for ATTR_light_level nodes
Also: lights_cfg() -> systems.cfg [LIGHTS] lightdef lines from the OBJ LIGHT_PARAM/LIGHT_NAMED records.
"""
import argparse
import json
import os
import re
import sys
from xml.sax.saxutils import escape

FT = 0.3048


def load_map(path):
    """One map file or a list of them (later files win). Keys starting with '_' are comments, except
    '_default_lit' (emissive code for LIT meshes without ATTR_light_level)."""
    out = {}
    for p in ([path] if isinstance(path, str) else list(path)):
        with open(p, encoding="utf-8") as f:
            m = json.load(f)
        out.update({k: v for k, v in m.items() if not k.startswith("_") or k == "_default_lit"})
    return out


def lookup(dmap, dref):
    """-> (entry, index) for a dataref; supports 'name[*]' wildcards.
    None / "none" (X-Plane's dataref-less ANIM_hide/show/trans) = constant 0, as X-Plane evaluates it."""
    if dref is None or dref == "none":
        return {"code": "0", "const": 0}, None
    if dref in dmap:
        return dmap[dref], None
    m = re.match(r"^(.*)\[(\d+)\]$", dref)
    if m and (m[1] + "[*]") in dmap:
        return dmap[m[1] + "[*]"], int(m[2])
    return None, None


def code_for(dmap, dref, vmax=None, missing=None):
    e, i = lookup(dmap, dref)
    if e is None:
        if missing is not None:
            missing.add(dref)
        return "0", {}
    c = e["code"]
    if i is not None:
        c = c.replace("{i1}", str(i + 1)).replace("{i}", str(i))
    if vmax is not None:
        c = c.replace("#VMAX#", _num(vmax))
    return c, e


def _num(v):
    s = ("%.6f" % v).rstrip("0").rstrip(".")
    return s if s not in ("", "-0") else "0"


def anim_code(dmap, dref, fm, missing):
    lo, hi, F, loop = fm["vmin"], fm["vmax"], fm["frames"], fm.get("loop")
    c, e = code_for(dmap, dref, vmax=hi, missing=missing)
    rng = hi - lo
    if loop:
        expr = "%s %s %% %s / %s *" % (c, _num(loop), _num(rng), _num(F))
    else:
        expr = "%s %s - %s / %s * 0 max %s min" % (c, _num(lo), _num(rng), _num(F), _num(F))
    return expr, e


def visibility_code(dmap, rules, missing):
    """X-Plane: start visible; each rule in order sets show/hide when lo <= v <= hi."""
    parts = ["1 sp9"]
    for kind, dref, v1, v2 in rules:
        lo, hi = min(v1, v2), max(v1, v2)
        c, _ = code_for(dmap, dref, missing=missing)
        cond = "%s sp8 l8 %s >= l8 %s <= and" % (c, _num(lo), _num(hi))
        parts.append("%s if{ %d sp9 }" % (cond, 1 if kind == "show" else 0))
    parts.append("l9")
    return " ".join(parts)


def emissive_code(dmap, ll, missing):
    v1, v2, dref = ll
    if not dref:
        return "1"
    c, _ = code_for(dmap, dref, missing=missing)
    if v2 == v1:
        return "%s %s >=" % (c, _num(v1))
    return "%s %s - %s / 0 max 1 min" % (c, _num(v1), _num(v2 - v1))


def _lag(e, frames):
    """ANIM_LAG (frames/s) for an animation of `frames` frames: map "lag_s" = seconds for the full range wins;
    otherwise "lag" is frames/s on a 0..100 range and is scaled by frames/100."""
    e = e or {}
    if e.get("lag_s"):
        return frames / float(e["lag_s"])
    if e.get("lag"):
        return float(e["lag"]) * frames / 100.0
    return None


def build_xml(sidecars, dmap, lods, minsizes=None, extra=None, comment=None, missing=None):
    missing = set() if missing is None else missing
    fmaps, anims, vis, lits = {}, {}, [], []
    for sc in sidecars:
        fmaps.update(sc["frame_map"])
        for a in sc["anims"]:
            anims.setdefault(a["anim"], a["dref"])
        vis += sc["visibility"]
        lits += sc.get("light_levels", [])
    import uuid
    guid = "{%s}" % uuid.uuid5(uuid.NAMESPACE_URL, "tu154m-2024/" + _strip_lod(os.path.splitext(lods[0])[0] if lods else "model"))
    out = ['<?xml version="1.0" encoding="utf-8"?>', '<ModelInfo version="1.1" guid="%s">' % guid]
    if comment:
        out.append("\t<!-- %s -->" % escape(comment))
    out.append("\t<LODS>")
    minsizes = list(minsizes or [])
    for i, f in enumerate(lods):
        if i < len(lods) - 1 and i < len(minsizes):
            out.append('\t\t<LOD minSize="%s" ModelFile="%s"/>' % (_num(minsizes[i]), f))
        else:
            out.append('\t\t<LOD ModelFile="%s"/>' % f)
    out.append("\t</LODS>")
    out.append("\t<Behaviors>")
    out.append('\t\t<Include ModelBehaviorFile="Asobo\\Common.xml"/>')
    out.append('\t\t<Include ModelBehaviorFile="Asobo\\Generic.xml"/>')
    out.append('\t\t<Component ID="XP_ANIMATIONS">')
    for name in sorted(anims):
        dref = anims[name]
        fm = fmaps[dref]
        expr, e = anim_code(dmap, dref, fm, missing)
        out.append("\t\t\t<!-- %s  [%s..%s] -> 0..%d -->" % (escape(dref), _num(fm["vmin"]), _num(fm["vmax"]), fm["frames"]))
        out.append('\t\t\t<UseTemplate Name="ASOBO_GT_Anim_Code">')
        out.append("\t\t\t\t<ANIM_NAME>%s</ANIM_NAME>" % name)
        out.append("\t\t\t\t<ANIM_CODE>%s</ANIM_CODE>" % escape(expr))
        out.append("\t\t\t\t<ANIM_LENGTH>%d</ANIM_LENGTH>" % fm["frames"])
        if fm.get("loop") or (e or {}).get("wrap"):
            out.append("\t\t\t\t<ANIM_WRAP>True</ANIM_WRAP>")
        lag = _lag(e, fm["frames"])
        if lag:
            out.append("\t\t\t\t<ANIM_LAG>%s</ANIM_LAG>" % _num(lag))
        out.append("\t\t\t</UseTemplate>")
    out.append("\t\t</Component>")
    seen = set()
    for v in vis:
        if v["node"] in seen:
            continue
        seen.add(v["node"])
        node = _strip_lod(v["node"])
        out.append('\t\t<Component ID="VIS_%s" Node="%s">' % (node, node))
        out.append('\t\t\t<UseTemplate Name="ASOBO_GT_Visibility_Code">')
        out.append("\t\t\t\t<VISIBILITY_CODE>%s</VISIBILITY_CODE>" % escape(visibility_code(dmap, v["rules"], missing)))
        out.append("\t\t\t</UseTemplate>")
        out.append("\t\t</Component>")
    seen = set()            # CKPT fix: own set (a node can have BOTH visibility and emissive components)
    for l in lits:
        node = _strip_lod(l["node"])
        if node in seen:
            continue
        if l.get("light_level") is None:
            if "_default_lit" not in dmap:
                continue        # no default given: emissive stays on as exported
            l = dict(l, light_level=[0, 1, "_default_lit"])
        seen.add(node)
        out.append('\t\t<Component ID="EMI_%s" Node="%s">' % (node, node))
        out.append('\t\t\t<UseTemplate Name="ASOBO_GT_Material_Emissive_Code">')
        out.append("\t\t\t\t<EMISSIVE_CODE>%s</EMISSIVE_CODE>" % escape(emissive_code(dmap, l["light_level"], missing)))
        out.append("\t\t\t</UseTemplate>")
        out.append("\t\t</Component>")
    if extra:
        out.append(extra.rstrip())
    out.append("\t</Behaviors>")
    out.append("</ModelInfo>")
    return "\n".join(out) + "\n", missing


def _strip_lod(n):
    return re.sub(r"^x\d+_", "", n)


# ------------------------------------------------------------------ lights
# X-Plane named light -> (MSFS Type, effect file, circuit hint)
LIGHT_TYPES = {
    "airplane_nav_left": (3, "LIGHT_ASOBO_NavigationRed"), "airplane_nav_right": (3, "LIGHT_ASOBO_NavigationGreen"),
    "airplane_nav_tail": (3, "LIGHT_ASOBO_NavigationWhite"),
    "airplane_beacon": (1, "LIGHT_ASOBO_BeaconTop"), "airplane_strobe": (2, "LIGHT_ASOBO_StrobeDouble"),
    "airplane_landing": (5, "LIGHT_ASOBO_Landing"), "airplane_taxi": (6, "LIGHT_ASOBO_Taxi"),
}


def blender_to_msfs_ft(p):
    """Blender (m, nose -Y, right -X, up +Z) -> MSFS LocalPosition (z lon fwd+, x lat right+, y vert up+) in ft."""
    bx, by, bz = p
    return (-by / FT, -bx / FT, bz / FT)


def lights_cfg(sidecar, start=0, dedupe_ft=2.0):
    """lightdef lines for the exterior lights: one lightdef per light family within dedupe_ft (X-Plane builds one
    physical light from several bb/pm/sp records). airplane_generic_* lights are model specific and are left out
    (place them by hand: wing / logo lights)."""
    out, placed = [], []
    n = start
    # average the members of each cluster so the lightdef sits in the middle of the XP records
    pts = {}
    for L in sidecar["lights"]:
        fam = re.sub(r"_(bb|pm|sp)$", "", L["name"])
        pos = blender_to_msfs_ft(L["pos_blender"])
        if fam == "airplane_nav":
            fam = "airplane_nav_left" if pos[1] < -1 else ("airplane_nav_right" if pos[1] > 1 else "airplane_nav_tail")
        for c in pts.setdefault(fam, []):
            if sum((a - b) ** 2 for a, b in zip(c[0], pos)) ** 0.5 < dedupe_ft:
                c[1].append(pos)
                break
        else:
            pts[fam].append([pos, [pos]])
    centre = {}
    for fam, cl in pts.items():
        for first, members in cl:
            centre[(fam, first)] = tuple(sum(m[i] for m in members) / len(members) for i in range(3))
    for L in sidecar["lights"]:
        name = L["name"]
        fam = re.sub(r"_(bb|pm|sp)$", "", name)
        pos = blender_to_msfs_ft(L["pos_blender"])
        if fam == "airplane_nav":
            # params: r g b ... -> red if r > g
            try:
                r, g = float(L["params"][0]), float(L["params"][1])
            except Exception:
                r, g = 1, 0
            fam = "airplane_nav_left" if pos[1] < -1 else ("airplane_nav_right" if pos[1] > 1 else "airplane_nav_tail")
        if fam not in LIGHT_TYPES:
            continue
        if any(f == fam and sum((a - b) ** 2 for a, b in zip(p, pos)) ** 0.5 < dedupe_ft for f, p in placed):
            continue
        placed.append((fam, pos))
        pos = next((v for (f, p0), v in centre.items() if f == fam and p0 == pos), pos)
        typ, fx = LIGHT_TYPES[fam]
        if fam == "airplane_beacon" and pos[2] < 5:
            fx = "LIGHT_ASOBO_BeaconBelly"
        rot = "0,0,0"
        if typ in (5, 6):
            rot = "0,0,0"
        out.append("lightdef.%d = Name:%s_%d#Type:%d#Index:0#LocalPosition:%.2f,%.2f,%.2f#LocalRotation:%s"
                   "#EffectFile:%s#PotentiometerIndex:1" % (n, fam.replace("airplane_", ""), n, typ,
                                                             pos[0], pos[1], pos[2], rot, fx))
        n += 1
    return out


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument("--sidecar", nargs="+", required=True)
    ap.add_argument("--map", required=True, nargs="+", help="one or more maps, later ones win")
    ap.add_argument("--lods", nargs="+", required=True)
    ap.add_argument("--minsize", nargs="*", type=float, default=[60, 25, 8])
    ap.add_argument("--extra")
    ap.add_argument("--out", required=True)
    a = ap.parse_args(argv)
    scs = [json.load(open(p, encoding="utf-8")) for p in a.sidecar]
    dmap = load_map(a.map)
    extra = open(a.extra, encoding="utf-8").read() if a.extra else None
    xml, missing = build_xml(scs, dmap, a.lods, a.minsize, extra)
    os.makedirs(os.path.dirname(os.path.abspath(a.out)), exist_ok=True)
    with open(a.out, "w", encoding="utf-8") as f:
        f.write(xml)
    print("wrote", a.out, "unmapped:", sorted(missing))
    return 0


if __name__ == "__main__":
    sys.exit(main())
