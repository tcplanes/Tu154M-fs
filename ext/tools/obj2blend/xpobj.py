"""X-Plane OBJ8 parser + evaluator (pure python, no bpy/numpy).

Runs in Blender's python and plain CPython 3.10+. Used by xp2blend.py (Blender import) and by the offline tests.

Model
-----
XpObj
  .path, .header_lines, .flags            header commands (TEXTURE*, GLOBAL_*, BLEND_GLASS, NORMAL_METALNESS ...)
  .texture/.texture_lit/.texture_normal   file names relative to the OBJ (None when absent/empty)
  .verts   [(x, y, z, nx, ny, nz, u, v)]  VT pool, X-Plane object frame (metres)
  .idx     [int]                          IDX pool
  .ops     [AnimOp]                       every ANIM_* command, in file order (op.id = index)
  .batches [Batch]                        one per TRIS command (+ state at that point)
  .lights  [Light]                        LIGHT_NAMED / LIGHT_PARAM / LIGHT_CUSTOM / LIGHT_SPILL_CUSTOM
  .unknown Counter                        commands that were ignored

AnimOp(kind, dref, keys, axis, loop)
  kind  "trans" | "rot" | "show" | "hide"
  trans: keys = [(v, (x, y, z))]   rot: keys = [(v, deg)], axis = (x, y, z) (normalised)
  show/hide: keys = [(v1, None), (v2, None)]
  dref None  -> static (one key)
Batch
  .first, .count      slice of the IDX pool (count is a multiple of 3)
  .chain              tuple of op ids, OUTERMOST first (X-Plane applies them like nested glPush/glRotate)
  .state              dict of attribute state (see STATE_DEFAULT)
  .lod                (near, far) or None

X-Plane vertex in world = M(op0) * M(op1) * ... * M(opN) * v.
Winding: X-Plane OBJ triangles are CLOCKWISE when seen from the front.
"""
import math
import re
from collections import Counter

STATE_DEFAULT = {
    "cull": True,            # ATTR_no_cull -> False
    "blend": "blend",        # blend | no_blend | shadow_blend
    "blend_cut": 0.5,
    "draw": True,            # ATTR_draw_disable -> False
    "light_level": None,     # (v1, v2, dref)
    "shiny": None,           # ATTR_shiny_rat ratio
    "cockpit": None,         # "cockpit" | "region:N" | "device:<name>,<bus>,<lighting>,<auto>"
    "manip": None,           # (type, [args...], tooltip)
    "hard": None,            # surface name
    "poly_os": 0,
    "solid_camera": False,
    "no_shadow": False,
}

_ANIM_CMDS = {"ANIM_begin", "ANIM_end", "ANIM_trans", "ANIM_rotate", "ANIM_trans_begin", "ANIM_trans_key",
              "ANIM_trans_end", "ANIM_rotate_begin", "ANIM_rotate_key", "ANIM_rotate_end", "ANIM_show",
              "ANIM_hide", "ANIM_keyframe_loop"}


class AnimOp:
    __slots__ = ("id", "kind", "dref", "keys", "axis", "loop", "line")

    def __init__(self, kind, dref, keys, axis=None, line=0):
        self.id = -1
        self.kind = kind
        self.dref = None if (dref is None or dref == "none") else dref
        self.keys = keys
        self.axis = axis
        self.loop = None
        self.line = line

    @property
    def animated(self):
        if self.kind in ("show", "hide"):
            return True
        if self.dref is None or len(self.keys) < 2:
            return False
        first = self.keys[0][1]
        return any(_neq(k[1], first) for k in self.keys[1:])

    def value_at(self, v, extrapolate=False):
        """Interpolated key value (vector or degrees) at dataref value v."""
        ks = self.keys
        if len(ks) == 1 or self.dref is None:
            return ks[0][1]
        if self.loop:
            v = math.fmod(v, self.loop)
            if v < 0:
                v += self.loop
        if v <= ks[0][0] and not extrapolate:
            return ks[0][1]
        if v >= ks[-1][0] and not extrapolate:
            return ks[-1][1]
        # find segment (keys may be descending in value; X-Plane requires monotone tables)
        seg = len(ks) - 2
        for i in range(len(ks) - 1):
            a, b = ks[i][0], ks[i + 1][0]
            if (a <= v <= b) or (b <= v <= a):
                seg = i
                break
        else:
            seg = 0 if v < ks[0][0] else len(ks) - 2
        (v0, y0), (v1, y1) = ks[seg], ks[seg + 1]
        t = 0.0 if v1 == v0 else (v - v0) / (v1 - v0)
        if isinstance(y0, tuple):
            return tuple(a + (b - a) * t for a, b in zip(y0, y1))
        return y0 + (y1 - y0) * t

    def matrix(self, dvals):
        """4x4 row-major matrix of this op for dataref values dvals (dict, default 0)."""
        if self.kind == "trans":
            x, y, z = self.value_at(dvals.get(self.dref, 0.0)) if self.dref else self.keys[0][1]
            return [[1, 0, 0, x], [0, 1, 0, y], [0, 0, 1, z], [0, 0, 0, 1]]
        if self.kind == "rot":
            a = self.value_at(dvals.get(self.dref, 0.0)) if self.dref else self.keys[0][1]
            return rot_matrix(self.axis, a)
        return identity()

    def visible_rule(self, dvals):
        """None if the rule does not fire, else True (show) / False (hide)."""
        v1, v2 = self.keys[0][0], self.keys[1][0]
        v = dvals.get(self.dref, 0.0)
        lo, hi = min(v1, v2), max(v1, v2)
        if lo <= v <= hi:
            return self.kind == "show"
        return None

    def __repr__(self):
        return "AnimOp(%d %s %s %s)" % (self.id, self.kind, self.dref, self.keys[:3])


class Batch:
    __slots__ = ("first", "count", "chain", "state", "lod", "line")

    def __init__(self, first, count, chain, state, lod, line):
        self.first, self.count, self.chain, self.state, self.lod, self.line = first, count, chain, state, lod, line


class Light:
    __slots__ = ("kind", "name", "pos", "params", "chain", "line")

    def __init__(self, kind, name, pos, params, chain, line):
        self.kind, self.name, self.pos, self.params, self.chain, self.line = kind, name, pos, params, chain, line


class XpObj:
    def __init__(self, path):
        self.path = path
        self.header_lines = []
        self.flags = {}
        self.texture = self.texture_lit = self.texture_normal = None
        self.verts = []
        self.idx = []
        self.ops = []
        self.batches = []
        self.lights = []
        self.unknown = Counter()
        self.lods = []

    # ---------------- helpers
    @property
    def tri_count(self):
        return sum(b.count for b in self.batches) // 3

    def used_vertex_ids(self, batches=None):
        s = set()
        for b in (self.batches if batches is None else batches):
            s.update(self.idx[b.first:b.first + b.count])
        return s

    def drefs(self):
        return sorted({o.dref for o in self.ops if o.dref})

    def chain_matrix(self, chain, dvals=None):
        dvals = dvals or {}
        m = identity()
        for oid in chain:
            op = self.ops[oid]
            if op.kind in ("trans", "rot"):
                m = mat_mul(m, op.matrix(dvals))
        return m

    def chain_visible(self, chain, dvals=None):
        dvals = dvals or {}
        vis = True
        for oid in chain:
            op = self.ops[oid]
            if op.kind in ("show", "hide"):
                r = op.visible_rule(dvals)
                if r is not None:
                    vis = r
        return vis

    def bounds(self, dvals=None, batches=None, include_hidden=True):
        """World-space (X-Plane frame) AABB of the triangles at dataref values dvals."""
        lo = [math.inf] * 3
        hi = [-math.inf] * 3
        cache = {}
        for b in (self.batches if batches is None else batches):
            if not include_hidden and not self.chain_visible(b.chain, dvals):
                continue
            m = cache.get(b.chain)
            if m is None:
                m = cache[b.chain] = self.chain_matrix(b.chain, dvals)
            for i in set(self.idx[b.first:b.first + b.count]):
                p = mat_apply(m, self.verts[i][:3])
                for k in range(3):
                    if p[k] < lo[k]:
                        lo[k] = p[k]
                    if p[k] > hi[k]:
                        hi[k] = p[k]
        return lo, hi


# ---------------- math
def fix_keys(op):
    """Repair single-key typos in keyframe tables (xp154 engines.obj rev_eff_2 has ... 0.6, 1.7, 0.8 ...):
    a key outside its neighbours' interval on a monotone table is replaced by their midpoint. Returns True if changed."""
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


def extend_op(op, lo, hi, loop=None):
    """X-Plane extrapolates animation keys linearly past the first/last key. Add explicit keys at lo/hi
    (values from the end segments) so a clamped evaluator / glTF sampler reproduces X-Plane. loop: wrap period."""
    if op.dref is None or len(op.keys) < 2:
        return
    asc = op.keys[0][0] <= op.keys[-1][0]
    ks = sorted(op.keys, key=lambda k: k[0])
    if lo < ks[0][0]:
        ks.insert(0, (lo, op.value_at(lo, extrapolate=True)))
    if hi > ks[-1][0]:
        ks.append((hi, op.value_at(hi, extrapolate=True)))
    op.keys = ks if asc else ks[::-1]
    if loop:
        op.loop = loop


def identity():
    return [[1, 0, 0, 0], [0, 1, 0, 0], [0, 0, 1, 0], [0, 0, 0, 1]]


def mat_mul(a, b):
    return [[sum(a[i][k] * b[k][j] for k in range(4)) for j in range(4)] for i in range(4)]


def mat_apply(m, p):
    x, y, z = p
    return (m[0][0] * x + m[0][1] * y + m[0][2] * z + m[0][3],
            m[1][0] * x + m[1][1] * y + m[1][2] * z + m[1][3],
            m[2][0] * x + m[2][1] * y + m[2][2] * z + m[2][3])


def rot_matrix(axis, deg):
    x, y, z = axis
    a = math.radians(deg)
    c, s = math.cos(a), math.sin(a)
    t = 1 - c
    return [[t * x * x + c, t * x * y - s * z, t * x * z + s * y, 0],
            [t * x * y + s * z, t * y * y + c, t * y * z - s * x, 0],
            [t * x * z - s * y, t * y * z + s * x, t * z * z + c, 0],
            [0, 0, 0, 1]]


def _neq(a, b, eps=1e-9):
    if isinstance(a, tuple):
        return any(abs(x - y) > eps for x, y in zip(a, b))
    return abs(a - b) > eps


def _norm(v):
    l = math.sqrt(sum(c * c for c in v))
    return tuple(c / l for c in v) if l > 0 else (0.0, 0.0, 1.0)


# ---------------- parser
_TEXCMD = {"TEXTURE": "texture", "TEXTURE_LIT": "texture_lit", "TEXTURE_NORMAL": "texture_normal"}
_HEADER_FLAGS = ("BLEND_GLASS", "NORMAL_METALNESS", "GLOBAL_specular", "GLOBAL_no_blend", "GLOBAL_shadow_blend",
                 "GLOBAL_cockpit_lit", "GLOBAL_tint", "GLOBAL_luminance", "TILTED", "ATTR_layer_group",
                 "ATTR_layer_group_draped", "SLUNG_LOAD_WEIGHT", "TEXTURE_DRAPED", "GLOBAL_no_shadow",
                 "WIPER_param", "WIPER_texture", "RAIN_scale", "THERMAL_source", "THERMAL_texture",
                 "TEXTURE_LIT_NOWRAP", "TEXTURE_NOWRAP", "TEXTURE_NORMAL_NOWRAP", "DECAL", "DECAL_LIB",
                 "NORMAL_DECAL", "TEXTURE_DETAIL")


def parse(path):
    """Parse an OBJ8 file. Raises ValueError on a malformed file."""
    o = XpObj(path)
    with open(path, encoding="latin-1") as f:
        lines = f.read().splitlines()
    if len(lines) < 3 or lines[1].split()[:1] != ["800"]:
        raise ValueError("%s: not an OBJ8 (second line %r)" % (path, lines[1] if len(lines) > 1 else ""))
    state = dict(STATE_DEFAULT)
    stack = []          # list of lists of op ids (one list per open ANIM_begin)
    cur_kf = None       # op being built by ANIM_*_begin
    lod = None
    in_header = True
    last_op = None
    for ln, raw in enumerate(lines[3:], start=4):
        s = raw.strip()
        if not s or s[0] == "#":
            continue
        t = s.split()
        k = t[0]
        if k == "VT":
            in_header = False
            o.verts.append(tuple(float(x) for x in t[1:9]))
            continue
        if k == "IDX10":
            o.idx.extend(int(x) for x in t[1:11])
            continue
        if k == "IDX":
            o.idx.append(int(t[1]))
            continue
        if k == "TRIS":
            first, count = int(t[1]), int(t[2])
            chain = tuple(i for blk in stack for i in blk)
            o.batches.append(Batch(first, count, chain, dict(state), lod, ln))
            continue
        if in_header:
            if k in _TEXCMD:
                setattr(o, _TEXCMD[k], t[1] if len(t) > 1 else None)
                o.header_lines.append(s)
                continue
            if k == "POINT_COUNTS":
                o.flags["POINT_COUNTS"] = [int(x) for x in t[1:5]]
                continue
            if k in _HEADER_FLAGS:
                o.flags.setdefault(k, []).append(t[1:])
                o.header_lines.append(s)
                continue
        if k in ("VLINE", "VLIGHT"):
            in_header = False
            o.unknown[k] += 1
            continue
        # ---------------- animation
        if k in _ANIM_CMDS:
            if k == "ANIM_begin":
                stack.append([])
            elif k == "ANIM_end":
                if not stack:
                    raise ValueError("%s:%d ANIM_end without ANIM_begin" % (path, ln))
                stack.pop()
            elif k == "ANIM_trans":
                p1 = tuple(float(x) for x in t[1:4])
                p2 = tuple(float(x) for x in t[4:7])
                # Tu-154 OBJs also use the short static form 'ANIM_trans x1 y1 z1 x2 y2 z2' (no values, no dref)
                v1, v2 = (float(t[7]), float(t[8])) if len(t) > 8 else (0.0, 0.0)
                dref = t[9] if len(t) > 9 else None
                keys = [(v1, p1)] if (dref in (None, "none") or not _neq(p1, p2)) else [(v1, p1), (v2, p2)]
                last_op = _add_op(o, stack, AnimOp("trans", dref if len(keys) > 1 else None, keys, line=ln))
            elif k == "ANIM_rotate":
                axis = _norm(tuple(float(x) for x in t[1:4]))
                vals = [float(x) for x in t[4:8]] + [0.0, 0.0]      # short static form 'ANIM_rotate ax ay az r1 r2'
                r1, r2, v1, v2 = vals[:4]
                dref = t[8] if len(t) > 8 else None
                keys = [(v1, r1)] if (dref in (None, "none") or r1 == r2) else [(v1, r1), (v2, r2)]
                last_op = _add_op(o, stack, AnimOp("rot", dref if len(keys) > 1 else None, keys, axis, line=ln))
            elif k == "ANIM_trans_begin":
                cur_kf = AnimOp("trans", t[1], [], line=ln)
            elif k == "ANIM_rotate_begin":
                cur_kf = AnimOp("rot", t[4], [], _norm(tuple(float(x) for x in t[1:4])), line=ln)
            elif k == "ANIM_trans_key":
                cur_kf.keys.append((float(t[1]), tuple(float(x) for x in t[2:5])))
            elif k == "ANIM_rotate_key":
                cur_kf.keys.append((float(t[1]), float(t[2])))
            elif k in ("ANIM_trans_end", "ANIM_rotate_end"):
                if not cur_kf.keys:
                    raise ValueError("%s:%d empty keyframe table" % (path, ln))
                last_op = _add_op(o, stack, cur_kf)
                cur_kf = None
            elif k in ("ANIM_show", "ANIM_hide"):
                v1, v2 = float(t[1]), float(t[2])
                last_op = _add_op(o, stack, AnimOp(k[5:], t[3], [(v1, None), (v2, None)], line=ln))
            elif k == "ANIM_keyframe_loop":
                target = cur_kf if cur_kf is not None else last_op
                if target is not None:
                    target.loop = float(t[1])
            continue
        # ---------------- attributes
        if k == "ATTR_LOD":
            lod = (float(t[1]), float(t[2]))
            o.lods.append(lod)
        elif k == "ATTR_reset":
            keep = state["cockpit"]
            state = dict(STATE_DEFAULT)
            state["cockpit"] = keep
        elif k == "ATTR_no_cull" or k == "ATTR_cull":
            state["cull"] = k == "ATTR_cull"
        elif k in ("ATTR_blend", "ATTR_no_blend", "ATTR_shadow_blend"):
            state["blend"] = k[5:]
            if len(t) > 1:
                state["blend_cut"] = float(t[1])
        elif k == "ATTR_draw_disable":
            state["draw"] = False
        elif k == "ATTR_draw_enable":
            state["draw"] = True
        elif k == "ATTR_light_level":
            state["light_level"] = (float(t[1]), float(t[2]), t[3] if len(t) > 3 else None)
        elif k == "ATTR_light_level_reset":
            state["light_level"] = None
        elif k == "ATTR_shiny_rat":
            state["shiny"] = float(t[1])
        elif k == "ATTR_cockpit":
            state["cockpit"] = "cockpit"
        elif k == "ATTR_cockpit_region":
            state["cockpit"] = "region:" + t[1]
        elif k == "ATTR_cockpit_device":
            state["cockpit"] = "device:" + ",".join(t[1:])
        elif k == "ATTR_no_cockpit":
            state["cockpit"] = None
        elif k == "ATTR_manip_none":
            state["manip"] = None
        elif k == "ATTR_manip_wheel":
            # modifier of the current manipulator (mouse-wheel delta), not a manipulator of its own
            if state["manip"] is not None and len(t) > 1:
                state["manip"] = tuple(state["manip"][:3]) + ({"wheel": float(t[1])},)
        elif k.startswith("ATTR_manip_"):
            args, tip = _split_manip(s)
            state["manip"] = (k[11:], args, tip)
        elif k == "ATTR_hard" or k == "ATTR_hard_deck":
            state["hard"] = t[1] if len(t) > 1 else "object"
        elif k == "ATTR_no_hard":
            state["hard"] = None
        elif k == "ATTR_poly_os":
            state["poly_os"] = float(t[1])
        elif k == "ATTR_no_shadow":
            state["no_shadow"] = True
        elif k == "ATTR_shadow":
            state["no_shadow"] = False
        elif k == "ATTR_solid_camera":
            state["solid_camera"] = True
        elif k == "ATTR_no_solid_camera":
            state["solid_camera"] = False
        elif k in ("LIGHT_NAMED", "LIGHT_PARAM"):
            chain = tuple(i for blk in stack for i in blk)
            o.lights.append(Light(k, t[1], tuple(float(x) for x in t[2:5]), t[5:], chain, ln))
        elif k in ("LIGHT_CUSTOM", "LIGHT_SPILL_CUSTOM"):
            chain = tuple(i for blk in stack for i in blk)
            o.lights.append(Light(k, k.lower(), tuple(float(x) for x in t[1:4]), t[4:], chain, ln))
        elif k in ("LINES", "LIGHTS", "TRIS_break", "SMOKE_BLACK", "SMOKE_WHITE", "EMITTER", "MAGNET"):
            o.unknown[k] += 1
        elif k in _HEADER_FLAGS:
            o.flags.setdefault(k, []).append(t[1:])
        else:
            o.unknown[k] += 1
    if stack:
        raise ValueError("%s: %d unclosed ANIM_begin" % (path, len(stack)))
    nv = len(o.verts)
    for b in o.batches:
        if b.first < 0 or b.first + b.count > len(o.idx) or b.count % 3:
            raise ValueError("%s:%d TRIS %d %d outside IDX pool %d" % (path, b.line, b.first, b.count, len(o.idx)))
    bad = [i for i in o.idx if i < 0 or i >= nv]
    if bad:
        raise ValueError("%s: %d indices outside the VT pool (%d)" % (path, len(bad), nv))
    return o


def _add_op(o, stack, op):
    op.id = len(o.ops)
    o.ops.append(op)
    if stack:
        stack[-1].append(op.id)
    return op


_QUOTED = re.compile(r'^(\S+)\s+(.*)$')


def _split_manip(s):
    """ATTR_manip_* <args...> [tooltip with spaces]: keep the numeric/dataref args, tooltip = rest."""
    t = s.split()
    k = t[0]
    nargs = MANIP_NARGS.get(k[11:])
    if nargs is None or len(t) - 1 <= nargs:
        return t[1:], ""
    return t[1:1 + nargs], " ".join(t[1 + nargs:])


# argument counts (before the tooltip) per manipulator type, X-Plane OBJ8 spec
MANIP_NARGS = {
    "drag_xy": 9, "drag_axis": 7, "drag_axis_pix": 6, "command": 2, "command_axis": 6, "noop": 0,
    "push": 4, "radio": 3, "toggle": 4, "delta": 6, "wrap": 6, "axis_knob": 6, "axis_switch_up_down": 6,
    "axis_switch_left_right": 6, "command_knob": 3, "command_switch_up_down": 3,
    "command_switch_left_right": 3, "command_knob2": 2, "command_switch_up_down2": 2,
    "command_switch_left_right2": 2, "drag_rotate": 16, "device": 1, "keyframe": 2, "wheel": 1,
}


# ---------------- convenience
def summary(o):
    """dict with the numbers the round-trip test compares."""
    used = o.used_vertex_ids()
    lo, hi = o.bounds()
    return {"vt": len(o.verts), "idx": len(o.idx), "tris": o.tri_count, "used_vt": len(used),
            "batches": len(o.batches), "ops": len(o.ops), "lights": len(o.lights),
            "bounds_lo": lo, "bounds_hi": hi, "drefs": o.drefs()}


if __name__ == "__main__":
    import json
    import sys
    for p in sys.argv[1:]:
        o = parse(p)
        s = summary(o)
        s["unknown"] = dict(o.unknown)
        print(p)
        print(json.dumps(s, indent=1, default=str)[:3000])
