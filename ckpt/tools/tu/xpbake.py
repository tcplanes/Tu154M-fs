"""Bake constant configuration datarefs into a parsed OBJ (xpobj.XpObj), in place.

The Tu-154M product fixes some layout datarefs for good (CONTRACT "Fixed product decisions": avionics = UNS-1,
show_gns 4; v2 cockpit only: kontur_on 0 / kontur_off 1 / kontur_70th 1 / kontur_90th 1 ...). X-Plane evaluates
them at runtime; MSFS gets the geometry of that one state:
  * trans / rotate ops keyed on a constant -> static op at the evaluated value (X-Plane extrapolates two-key
    animations and keyframe tables, so the constant is evaluated WITH extrapolation)
  * show / hide ops keyed on a constant -> a rule that always fires (dref None, keys 0..0) when the constant is
    inside [v1, v2], otherwise the op is neutralised (kind "nop")
  * batches whose visibility is then fully static and hidden are dropped (returned for the report)
"""
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "obj2blend"))
import xpobj  # noqa: E402

# value of every constant layout dataref in the M product (source: xp154 Lua, see consts_why)
CONSTS = {
    "tu154b2/custom/anim/show_gns": 4,          # UNS-1 + KAV-485 + MFD-640 + FMS2 (CONTRACT fixed decision)
    "tu154b2/custom/anim/kav_mode": 1,          # kav485.lua: show_gns >= 3
    "tu154b2/custom/b2/kontur_on": 0,           # T154.config_i: M = v2 cockpit only
    "sim/custom/b2/kontur_off": 1,
    "sim/custom/b2/kontur_90th": 1,
    "sim/custom/b2/kontur_70th": 1,
    "sim/custom/b2/kontur_pa_off": 1,
    "tu154b2/custom/anim/show_taws": 1,         # dataref_creator_2: M always 1 (cockpit geometry, never 0)
    "tu154b2/custom/anim/b2_radios": 0,         # not created in the M (X-Plane: undefined dataref = 0)
    "tu154b2/custom/wxr/model": 0,              # dataref_creator_2: always 0
    "tu154b2/custom/anim/kln_hide_v2only": 1,   # no KLN90B in the MSFS product
    "TDS/radios/indicators/gtnxi_unit1": 0,     # TDS GTN plugin not present
    "tu154b2/custom/gtn750/power": 0,           # gtn750.lua: show_gns 4 -> 0
    "tu154b2/custom/uns/face": 1,               # main.lua default (v1 UNS only)
    "tu154b2/custom/anim/tcas_gtn_pos": 1,      # gtn750.lua: show_gns >= 2
    "tu154b2/custom/anim/tcas_ovhd_taws": 0,    # show_gns 4 and show_taws 0 -> 0
    "tu154b2/custom/anim/tcas_gtn_taws": 0,     # show_gns 2/3 only
    "tu154b2/custom/anim/uns_asi70": 1,         # show_gns 4 and kontur_70th
    "tu154b2/custom/anim/uns_asi70n": 0,
    "tu154b2/custom/anim/uns_model3d": 0,       # gtn750.lua forces 0
    "sim/custom/b2/groza_ext": 0,               # xtlua deferred, never assigned
}


EXTEND_SPANS = 2.0       # X-Plane extrapolates: extra keys at lo - 2*span / hi + 2*span (rotation capped at 360 deg)


def fix_keys(op):
    """(EXT obj2blend) repair single-key typos in monotone keyframe tables. True if changed."""
    ks = op.keys
    if op.dref is None or len(ks) < 3:
        return False
    vals = [k[0] for k in ks]
    changed = False
    for i in range(1, len(vals) - 1):
        a, b, c = vals[i - 1], vals[i], vals[i + 1]
        if (a < c and not (a <= b <= c)) or (a > c and not (c <= b <= a)):
            others = vals[:i] + vals[i + 1:]
            if all(x <= y for x, y in zip(others, others[1:])) or all(x >= y for x, y in zip(others, others[1:])):
                vals[i] = (a + c) / 2.0
                changed = True
    if changed:
        op.keys = [(v, k[1]) for v, k in zip(vals, ks)]
    return changed


def extend(op, spans=EXTEND_SPANS):
    """Linear extrapolation keys (X-Plane never clamps an animation: past the first/last key it extrapolates the end
    segment; flat end keys are how OBJ authors clamp). Added keys reproduce that within +-spans*range."""
    if op.dref is None or op.loop or len(op.keys) < 2 or op.kind not in ("trans", "rot"):
        return False
    ks = sorted(op.keys, key=lambda k: k[0])
    lo, hi = ks[0][0], ks[-1][0]
    rng = hi - lo
    if rng <= 0:
        return False
    def slope(a, b):
        if op.kind == "rot":
            return abs(b[1] - a[1]) / max(1e-12, b[0] - a[0])
        return max(abs(x - y) for x, y in zip(a[1], b[1])) / max(1e-12, b[0] - a[0])
    out = list(ks)
    for end, (a, b) in (("lo", (ks[0], ks[1])), ("hi", (ks[-2], ks[-1]))):
        sl = slope(a, b)
        if sl < 1e-12:
            continue                       # flat end key: X-Plane clamps here too
        d = spans * rng
        if op.kind == "rot":
            d = min(d, 360.0 / sl)
        v = lo - d if end == "lo" else hi + d
        val = op.value_at(v, extrapolate=True)
        if end == "lo":
            out.insert(0, (v, val))
        else:
            out.append((v, val))
    asc = op.keys[0][0] <= op.keys[-1][0]
    op.keys = out if asc else out[::-1]
    return True


def bake(xo, consts=CONSTS, extrapolate=True):
    """-> report dict. Mutates xo.ops (const ops become static / nop) and xo.batches (statically hidden removed)."""
    nconst = 0
    for op in xo.ops:
        if op.dref is None or op.dref not in consts:
            continue
        c = float(consts[op.dref])
        nconst += 1
        if op.kind in ("trans", "rot"):
            val = op.value_at(c, extrapolate=True)
            op.keys = [(0.0, val)]
            op.dref = None
        elif op.kind in ("show", "hide"):
            lo, hi = min(op.keys[0][0], op.keys[1][0]), max(op.keys[0][0], op.keys[1][0])
            if lo <= c <= hi:
                op.dref = None
                op.keys = [(0.0, None), (0.0, None)]
            else:
                op.kind = "nop"
                op.dref = None
    keep, dropped = [], []
    for b in xo.batches:
        vis_ops = [xo.ops[i] for i in b.chain if xo.ops[i].kind in ("show", "hide")]
        if vis_ops and all(o.dref is None for o in vis_ops) and not xo.chain_visible(b.chain, {}):
            dropped.append(b)
        else:
            keep.append(b)
    xo.batches = keep
    # static firing rules that are followed by nothing dynamic and resolve to visible can be removed from the chain:
    # simpler for MSFS (fewer visibility components). Only strip when ALL vis rules of the batch are static.
    for b in xo.batches:
        vis = [i for i in b.chain if xo.ops[i].kind in ("show", "hide")]
        if vis and all(xo.ops[i].dref is None for i in vis):
            b.chain = tuple(i for i in b.chain if i not in vis)
    nfix = sum(1 for op in xo.ops if op.kind in ("trans", "rot") and fix_keys(op))
    next_ = sum(1 for op in xo.ops if extend(op)) if extrapolate else 0
    return {"const_ops": nconst, "fixed_tables": nfix, "extended_ops": next_, "dropped_batches": len(dropped),
            "dropped_tris": sum(b.count for b in dropped) // 3, "dropped": dropped}


def parse_baked(path, consts=CONSTS):
    xo = xpobj.parse(path)
    rep = bake(xo, consts)
    return xo, rep
