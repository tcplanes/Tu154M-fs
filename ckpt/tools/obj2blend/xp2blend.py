"""X-Plane OBJ8 -> Blender importer (headless-safe; run inside Blender 4.4+/5.x).

    import sys; sys.path.insert(0, r"...\\tools\\obj2blend")
    import xp2blend
    job = xp2blend.Job(tex_out=r"...\\texture", options=xp2blend.Options())
    job.add(r"...\\objects\\e2x_wings.obj", offset_ft=(0, 11.7946, 51.8963))   # acf attachment offset (ft)
    job.build(root_name="tu154_ext")      # -> Blender objects under one root empty, returns ImportResult
    job.write_sidecar(r"...\\tu154_ext.xpanim.json")

Frames / axes / units: see README.md. Short version:
  XP OBJ (metres, +X right, +Y up, +Z aft)  ->  Blender (metres, +Z up, nose -Y, right wing -X)
  p_blender = C * p_xp with C = [[-1,0,0],[0,0,1],[0,1,0]]  (proper rotation, det +1)
  The Blender glTF exporter (+Y up) then gives glTF +Z = nose, +Y = up (MSFS front).
  Triangle winding is reversed (X-Plane is clockwise-front, Blender/glTF counter-clockwise).
Every X-Plane animated op becomes one Blender empty (static ops are folded into it / baked into vertices);
one Blender Action per dataref (slot per empty), frames 0..F linear in the dataref value over the
range of all keys of that dataref in the job. Show/hide rules, manipulators, cockpit/lit flags,
lights and LOD ranges are recorded as custom properties (JSON strings) and in the sidecar.
"""
import json
import math
import os
import re

import bpy
import numpy as np
from mathutils import Matrix, Quaternion, Vector

try:
    from . import xpobj
except ImportError:  # loaded as a top-level module
    import xpobj

FT = 0.3048
SOFT_ALPHA_BLEND = 0.3   # CKPT: ATTR_blend textures with mostly binary alpha -> MASK (no sort errors in MSFS)
C3 = Matrix(((-1, 0, 0), (0, 0, 1), (0, 1, 0)))     # XP -> Blender
C4 = C3.to_4x4()


class Options:
    def __init__(self, **kw):
        self.skip_draw_disabled = True     # ATTR_draw_disable geometry (manip proxies) - keep for cockpits
        self.max_verts = 65000             # split meshes above this many vertices
        self.frames = 100                  # frames per dataref range (raised automatically if keys collide)
        self.max_rot_step = 10.0           # degrees between rotation keys (glTF slerps; Blender previews nlerp)
        self.convert_textures = True       # write PNG albedo/emissive + MSFS normal/comp from XP textures
        self.texture_prefix = ""           # prefix for written texture file names
        self.flip_normal_green = True      # XP normal maps are OpenGL (+Y); the Asobo exporter declares DirectX
        self.default_roughness = 0.6
        self.import_lights = True
        self.name_prefix = None            # default: OBJ stem
        self.lit_dref_default = True       # emissive on unless ATTR_light_level gives a dref
        self.post_parse = None             # Tu-154 CKPT: callable(xo) after parsing (constant-dataref bake)
        self.__dict__.update(kw)


def xp_to_bl(p):
    return Vector((-p[0], p[2], p[1]))


def clean(s, n=40):
    s = re.sub(r"[^A-Za-z0-9]+", "_", s).strip("_")
    return s[-n:] if len(s) > n else s


def anim_name(dref):
    """glTF/MSFS animation name for a dataref (stable, <= 63 chars, collision-free: long names get a hash)."""
    full = re.sub(r"[^A-Za-z0-9]+", "_", dref).strip("_")
    if len(full) <= 56:
        return "XP_" + full
    import hashlib
    return "XP_" + full[-49:].lstrip("_") + "_" + hashlib.md5(dref.encode()).hexdigest()[:6]


# ------------------------------------------------------------------ dataref frame map
class FrameMap:
    def __init__(self, frames):
        self.F = frames
        self.vals = {}      # dref -> set(values)
        self.loop = {}
        self.map = {}       # dref -> (vmin, vmax, F)

    def add(self, op):
        if op.dref is None or op.kind not in ("trans", "rot"):
            return
        s = self.vals.setdefault(op.dref, set())
        s.update(k[0] for k in op.keys)
        if op.loop:
            self.loop[op.dref] = op.loop

    def finish(self):
        for d, vs in self.vals.items():
            vs = sorted(vs)
            lo, hi = vs[0], vs[-1]
            if d in self.loop:
                lo, hi = 0.0, self.loop[d]
            if hi == lo:
                hi = lo + 1.0
            F = self.F
            while F < 100000:
                fr = [round((v - lo) / (hi - lo) * F, 3) for v in vs]
                if len(set(round(f) for f in fr)) == len(fr):
                    break
                F *= 10
            self.map[d] = (lo, hi, F)

    def frame(self, dref, v):
        lo, hi, F = self.map[dref]
        return (v - lo) / (hi - lo) * F

    def to_json(self):
        return {d: {"vmin": m[0], "vmax": m[1], "frames": m[2], "loop": self.loop.get(d)} for d, m in self.map.items()}


# ------------------------------------------------------------------ textures
class TextureBank:
    """Resolves X-Plane texture names (prefers .dds like X-Plane does), converts once, caches bpy images."""

    def __init__(self, out_dir, opt):
        self.out = out_dir
        self.opt = opt
        self.cache = {}
        self.written = {}       # out file name -> source path
        if out_dir:
            os.makedirs(out_dir, exist_ok=True)

    @staticmethod
    def resolve(obj_dir, name):
        if not name:
            return None
        base = os.path.splitext(os.path.join(obj_dir, name))[0]
        for ext in (".dds", ".png", ".DDS", ".PNG"):
            if os.path.exists(base + ext):
                return base + ext
        return None

    def _load(self, src):
        img = bpy.data.images.load(src, check_existing=True)
        img.colorspace_settings.name = "sRGB"
        return img

    def _save(self, name, w, h, px, non_color=False):
        """px float32 (h*w*4) bottom-up -> PNG in out dir, returns bpy image pointing at it."""
        path = os.path.join(self.out, name)
        img = bpy.data.images.new(os.path.splitext(name)[0], w, h, alpha=True)
        if non_color:
            img.colorspace_settings.name = "Non-Color"
        img.pixels.foreach_set(px.ravel())
        img.filepath_raw = path
        img.file_format = "PNG"
        img.save()
        return img

    def _pixels(self, src):
        img = self._load(src)
        w, h = img.size
        a = np.empty(w * h * 4, np.float32)
        img.pixels.foreach_get(a)
        return img, w, h, a.reshape(h, w, 4)

    def albedo(self, src):
        return self._plain(src, "")

    def emissive(self, src):
        return self._plain(src, "")

    def _plain(self, src, suffix):
        key = ("plain", src)
        if key in self.cache:
            return self.cache[key]
        stem = os.path.splitext(os.path.basename(src))[0]
        name = self.opt.texture_prefix + stem + suffix + ".png"
        if not self.opt.convert_textures or not self.out:
            img = self._load(src)
        elif src.lower().endswith(".png") and not suffix:
            import shutil
            dst = os.path.join(self.out, name)
            if os.path.abspath(dst) != os.path.abspath(src):
                shutil.copyfile(src, dst)
            img = bpy.data.images.load(dst, check_existing=True)
        else:
            _, w, h, px = self._pixels(src)
            img = self._save(name, w, h, px)
        self.written[name] = src
        self.cache[key] = img
        return img

    def normal_comp(self, src, metalness):
        """XP normal map -> (MSFS normal image, MSFS comp image (R occlusion, G roughness, B metal))."""
        key = ("nrm", src, metalness)
        if key in self.cache:
            return self.cache[key]
        stem = os.path.splitext(os.path.basename(src))[0]
        stem = re.sub(r"(_normal|_NML|_nml)$", "", stem)
        if not self.opt.convert_textures or not self.out:
            img = self._load(src)
            img.colorspace_settings.name = "Non-Color"
            self.cache[key] = (img, None)
            return self.cache[key]
        _, w, h, px = self._pixels(src)
        nx = px[..., 0] * 2 - 1
        ny = px[..., 1] * 2 - 1
        if self.opt.flip_normal_green:
            ny = -ny
        nz = np.sqrt(np.clip(1 - nx * nx - ny * ny, 0, 1))
        n = np.empty_like(px)
        n[..., 0] = nx * 0.5 + 0.5
        n[..., 1] = ny * 0.5 + 0.5
        n[..., 2] = nz * 0.5 + 0.5
        n[..., 3] = 1
        nimg = self._save(self.opt.texture_prefix + stem + "_NORM.png", w, h, n, non_color=True)
        c = np.empty_like(px)
        c[..., 0] = 1.0
        # X-Plane: alpha = gloss (1 = shiny); MSFS: G = roughness
        c[..., 1] = 1.0 - px[..., 3]
        c[..., 2] = px[..., 2] if metalness else 0.0
        c[..., 3] = 1
        cimg = self._save(self.opt.texture_prefix + stem + "_COMP.png", w, h, c, non_color=True)
        self.written[nimg.name + ".png"] = src
        self.written[cimg.name + ".png"] = src
        self.cache[key] = (nimg, cimg)
        return self.cache[key]

    def alpha_plane(self, img):
        key = ("alpha", img.name)
        if key not in self.cache:
            w, h = img.size
            a = np.empty(w * h * 4, np.float32)
            img.pixels.foreach_get(a)
            self.cache[key] = a[3::4].reshape(h, w)
        return self.cache[key]

    def uses_alpha(self, img, uvs):
        """True when the texture is translucent where the given UVs (n x 2, incl. centroids) sample it."""
        if img is None or len(uvs) == 0:
            return False
        a = self.alpha_plane(img)
        h, w = a.shape
        x = np.clip((np.mod(uvs[:, 0], 1.0) * w).astype(int), 0, w - 1)
        y = np.clip((np.mod(uvs[:, 1], 1.0) * h).astype(int), 0, h - 1)
        return bool((a[y, x] < 0.9).mean() > 0.01)

    def soft_alpha(self, img, uvs):
        """share of the translucent samples that are partially transparent (0.1..0.9): high = real blending
        (glass, shadows, gradients), low = binary cut-out (gauge holes) -> MSFS MASK sorts correctly"""
        if img is None or len(uvs) == 0:
            return 0.0
        a = self.alpha_plane(img)
        h, w = a.shape
        x = np.clip((np.mod(uvs[:, 0], 1.0) * w).astype(int), 0, w - 1)
        y = np.clip((np.mod(uvs[:, 1], 1.0) * h).astype(int), 0, h - 1)
        v = a[y, x]
        tr = (v < 0.9).sum()
        return float(((v > 0.1) & (v < 0.9)).sum() / tr) if tr else 0.0


# ------------------------------------------------------------------ materials
def make_material(name, bank, obj, src_obj_dir, state, glass, uvs=None):
    m = bpy.data.materials.get(name)
    if m is not None:
        return m
    m = bpy.data.materials.new(name)
    has_msfs = hasattr(m, "msfs_material_type")
    alb_src = bank.resolve(src_obj_dir, obj.texture)
    lit_src = bank.resolve(src_obj_dir, obj.texture_lit)
    nrm_src = bank.resolve(src_obj_dir, obj.texture_normal)
    alb = bank.albedo(alb_src) if alb_src else None
    lit = bank.emissive(lit_src) if lit_src else None
    nrm = comp = None
    if nrm_src:
        nrm, comp = bank.normal_comp(nrm_src, "NORMAL_METALNESS" in obj.flags)
    translucent = uvs is not None and bank.uses_alpha(alb, uvs)
    if glass:
        alpha = "BLEND"
    elif state["blend"] == "blend" and translucent:
        alpha = "BLEND" if bank.soft_alpha(alb, uvs) > SOFT_ALPHA_BLEND else "MASK"
    elif state["blend"] == "no_blend" and translucent:
        alpha = "MASK"
    else:
        alpha = "OPAQUE"
    m["xp_textures"] = json.dumps({"albedo": alb_src, "lit": lit_src, "normal": nrm_src})
    m["xp_alpha"] = alpha
    if has_msfs:
        m.msfs_material_type = "msfs_standard"
        if alb is not None:
            m.msfs_base_color_texture = alb
        if comp is not None:
            m.msfs_occlusion_metallic_roughness_texture = comp
        else:
            m.msfs_roughness_factor = 0.15 if glass else bank.opt.default_roughness
            m.msfs_metallic_factor = 0.0
        if nrm is not None:
            m.msfs_normal_texture = nrm
        if lit is not None:
            m.msfs_emissive_texture = lit
            m.msfs_emissive_factor = (1.0, 1.0, 1.0)
        m.msfs_alpha_mode = alpha
        if alpha == "MASK":
            m.msfs_alpha_cutoff = state.get("blend_cut", 0.5)
        m.msfs_double_sided = not state["cull"]
    else:  # plain principled (tests without the MSFS add-on)
        m.use_nodes = True
        if alb is not None:
            nt = m.node_tree
            tex = nt.nodes.new("ShaderNodeTexImage")
            tex.image = alb
            nt.links.new(tex.outputs[0], nt.nodes["Principled BSDF"].inputs["Base Color"])
        m.use_backface_culling = state["cull"]
    return m


# ------------------------------------------------------------------ import job
class ObjEntry:
    def __init__(self, path, xo, offset_m, name, hide_dref):
        self.path, self.xo, self.offset_m, self.name, self.hide_dref = path, xo, offset_m, name, hide_dref


class ImportResult:
    def __init__(self):
        self.root = None
        self.meshes = []
        self.empties = []
        self.lights = []
        self.actions = {}
        self.stats = {}


class Job:
    def __init__(self, tex_out=None, options=None):
        self.opt = options or Options()
        self.entries = []
        self.fmap = FrameMap(self.opt.frames)
        self.bank = TextureBank(tex_out, self.opt)
        self.result = None
        self.degenerate = 0
        self.dup_faces = 0

    def add(self, path, offset_ft=(0.0, 0.0, 0.0), offset_m=None, name=None, hide_dref=None):
        """Queue an OBJ. offset = acf attachment position (_v10_att_[xyz]_acf_prt_ref, ft, XP frame)."""
        xo = xpobj.parse(path)
        if self.opt.post_parse:
            self.opt.post_parse(xo)
        off = tuple(offset_m) if offset_m is not None else tuple(v * FT for v in offset_ft)
        stem = name or self.opt.name_prefix or os.path.splitext(os.path.basename(path))[0]
        e = ObjEntry(path, xo, off, stem, hide_dref)
        self.entries.append(e)
        for op in xo.ops:
            self.fmap.add(op)
        return e

    # ---------------------------------------------------------- build
    def build(self, root_name="xp_root", collection=None):
        self.fmap.finish()
        scene = bpy.context.scene
        scene.frame_start = 0
        scene.frame_end = max([scene.frame_end] + [m[2] for m in self.fmap.map.values()])
        coll = collection or scene.collection
        res = ImportResult()
        root = bpy.data.objects.new(root_name, None)
        coll.objects.link(root)
        res.root = root
        for e in self.entries:
            self._build_entry(e, root, coll, res)
        res.stats = {
            "meshes": len(res.meshes), "empties": len(res.empties), "lights": len(res.lights),
            "verts": sum(len(m.data.vertices) for m in res.meshes),
            "tris": sum(len(m.data.polygons) for m in res.meshes),
            "degenerate_dropped": self.degenerate,
            "duplicate_faces_split": self.dup_faces,
            "actions": sorted(res.actions),
        }
        self.result = res
        return res

    def _build_entry(self, e, root, coll, res):
        xo, opt = e.xo, self.opt
        odir = os.path.dirname(e.path)
        eroot = bpy.data.objects.new(e.name, None)
        coll.objects.link(eroot)
        eroot.parent = root
        eroot.location = xp_to_bl(e.offset_m)
        eroot["xp_src"] = e.path
        if e.hide_dref:
            eroot["xp_vis"] = json.dumps([["hide", e.hide_dref, 0.5, 1e9]])
        res.empties.append(eroot)
        glass = "BLEND_GLASS" in xo.flags
        node_cache = {}

        groups = {}     # key -> [batch]
        for b in xo.batches:
            if opt.skip_draw_disabled and not b.state["draw"]:
                continue
            tchain = tuple(i for i in b.chain if xo.ops[i].kind in ("trans", "rot"))
            vis = tuple(i for i in b.chain if xo.ops[i].kind in ("show", "hide"))
            st = b.state
            mkey = (not st["cull"], st["blend"], st["light_level"], st["cockpit"], st["draw"])
            key = (tchain, vis, mkey, json.dumps(st["manip"]), b.lod)
            groups.setdefault(key, []).append(b)

        for gi, (key, batches) in enumerate(groups.items()):
            tchain, vis, mkey, manip, lod = key
            parent, bake = self._node_for(e, tchain, eroot, coll, node_cache, res)
            st = batches[0].state
            tris = []
            for b in batches:
                tris.extend(xo.idx[b.first:b.first + b.count])
            uvs = _sample_uvs(xo, tris)
            translucent = self.bank.uses_alpha(self._albedo_img(xo, odir), uvs) if st["blend"] != "shadow_blend" else False
            mname = self._material_name(xo, st, glass, translucent)
            mat = make_material(mname, self.bank, xo, odir, st, glass, uvs)
            if not tris:
                continue
            for part, tri_part in enumerate(_split(tris, opt.max_verts)):
                ob = self._mesh(e, gi, part, xo, tri_part, bake, mat, coll)
                if ob is None:
                    continue
                ob.parent = parent
                ob["xp_src"] = os.path.basename(e.path)
                ob["xp_line"] = batches[0].line
                ob["xp_lines"] = json.dumps(sorted({b.line for b in batches}))
                if vis:
                    ob["xp_vis"] = json.dumps([[xo.ops[i].kind, xo.ops[i].dref, xo.ops[i].keys[0][0],
                                                xo.ops[i].keys[1][0]] for i in vis])
                if st["manip"]:
                    ob["xp_manip"] = json.dumps(st["manip"])
                    ob["xp_manip_lines"] = json.dumps(sorted({b.state.get("manip_line") or 0 for b in batches}))
                if st["cockpit"]:
                    ob["xp_cockpit"] = st["cockpit"]
                if st["light_level"]:
                    ob["xp_light_level"] = json.dumps(st["light_level"])
                elif xo.texture_lit:
                    ob["xp_lit_default"] = 1      # LIT without ATTR_light_level: XP default brightness
                if not st["draw"]:
                    ob["xp_draw_disabled"] = 1
                if lod:
                    ob["xp_lod"] = json.dumps(lod)
                if st["hard"]:
                    ob["xp_hard"] = st["hard"]
                res.meshes.append(ob)

        if opt.import_lights:
            for li, L in enumerate(xo.lights):
                tchain = tuple(i for i in L.chain if xo.ops[i].kind in ("trans", "rot"))
                parent, bake = self._node_for(e, tchain, eroot, coll, node_cache, res)
                ob = bpy.data.objects.new("%s_L%03d" % (e.name[:48], li), None)
                coll.objects.link(ob)
                ob.parent = parent
                ob.empty_display_size = 0.05
                ob.location = bake @ xp_to_bl(L.pos)
                ob["xp_light"] = json.dumps({"kind": L.kind, "name": L.name, "params": L.params,
                                             "pos_xp": L.pos, "line": L.line})
                vis = [i for i in L.chain if xo.ops[i].kind in ("show", "hide")]
                if vis:
                    ob["xp_vis"] = json.dumps([[xo.ops[i].kind, xo.ops[i].dref, xo.ops[i].keys[0][0],
                                                xo.ops[i].keys[1][0]] for i in vis])
                res.lights.append(ob)

    def _albedo_img(self, xo, odir):
        src = self.bank.resolve(odir, xo.texture)
        return self.bank.albedo(src) if src else None

    def _material_name(self, xo, st, glass, translucent=False):
        base = os.path.splitext(os.path.basename(xo.texture or "notex"))[0]
        tags = []
        if glass:
            tags.append("glass")
        elif translucent:
            tags.append("blend" if st["blend"] == "blend" else "cut")
        if not st["cull"]:
            tags.append("ds")
        if st["light_level"]:
            tags.append("ll" + clean(st["light_level"][2] or "", 20))
        if st["cockpit"]:
            tags.append("pnl")
        if xo.texture_lit:
            tags.append("lit")
        if xo.texture_normal:
            tags.append("n")
        return "_".join([base] + tags)[:63]

    # ---------------------------------------------------------- anim nodes
    def _node_for(self, e, tchain, eroot, coll, cache, res):
        """Return (parent object, bake matrix) for a transform chain (op ids outer->inner)."""
        xo = e.xo
        parent = eroot
        static = Matrix.Identity(4)      # accumulated statics (Blender frame) not yet consumed
        prefix = ()
        for oid in tchain:
            op = xo.ops[oid]
            prefix = prefix + (oid,)
            if not op.animated:
                static = static @ _bl_static(op)
                continue
            key = prefix
            node = cache.get(key)
            if node is None:
                node = self._make_anim_empty(e, op, static, parent, coll, res)
                cache[key] = node
            parent = node
            static = Matrix.Identity(4)
        return parent, static

    def _make_anim_empty(self, e, op, S, parent, coll, res):
        ob = bpy.data.objects.new("%s_a%04d" % (e.name[:52], op.id), None)
        coll.objects.link(ob)
        ob.parent = parent
        ob.empty_display_size = 0.05
        ob.rotation_mode = "QUATERNION"
        St, Sq, _ = S.decompose()
        name = anim_name(op.dref)
        lo, hi, F = self.fmap.map[op.dref]
        keys = op.keys
        frames, locs, quats = [], [], []
        if op.kind == "rot":
            axis = C3 @ Vector(op.axis)
            # densify big steps
            ks = [keys[0]]
            for a, b in zip(keys, keys[1:]):
                n = int(math.ceil(abs(b[1] - a[1]) / self.opt.max_rot_step))
                for j in range(1, n):
                    t = j / n
                    ks.append((a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t))
                ks.append(b)
            prev = None
            for v, deg in ks:
                q = Sq @ Quaternion(axis, math.radians(deg))
                if prev is not None and prev.dot(q) < 0:
                    q.negate()
                prev = q
                frames.append(self.fmap.frame(op.dref, v))
                quats.append(q)
            ob.location = St
            ob.rotation_quaternion = quats[0]
        else:
            for v, p in keys:
                frames.append(self.fmap.frame(op.dref, v))
                locs.append(St + Sq @ (C3 @ Vector(p)))
            ob.location = locs[0]
            ob.rotation_quaternion = Sq
        # frames must ascend for fcurves
        order = sorted(range(len(frames)), key=lambda i: frames[i])
        frames = [frames[i] for i in order]
        if quats:
            quats = [quats[i] for i in order]
        if locs:
            locs = [locs[i] for i in order]
        vals = quats or locs
        # flat end keys at 0 and F: every channel spans the whole timeline, values clamp outside the table
        if frames[0] > 1e-6:
            frames.insert(0, 0.0)
            vals.insert(0, vals[0].copy())
        if frames[-1] < F - 1e-6:
            frames.append(float(F))
            vals.append(vals[-1].copy())
        act = self._action(name, res)
        slot = act.slots.new(id_type="OBJECT", name=ob.name)
        bag = _channelbag(act, slot)
        if quats:
            _fcurves(bag, "rotation_quaternion", 4, frames, [tuple(q) for q in quats])
        else:
            _fcurves(bag, "location", 3, frames, [tuple(p) for p in locs])
        ad = ob.animation_data_create()
        ad.action = act
        ad.action_slot = slot
        ob["xp_dref"] = op.dref
        ob["xp_kind"] = op.kind
        ob["xp_anim"] = name
        ob["xp_keys"] = json.dumps(op.keys)
        if op.axis:
            ob["xp_axis"] = json.dumps(op.axis)
        ob["xp_frame_map"] = json.dumps([lo, hi, F, op.loop])
        res.empties.append(ob)
        return ob

    def _action(self, name, res):
        act = res.actions.get(name)
        if act is None:
            act = bpy.data.actions.new(name)
            act.use_fake_user = True
            res.actions[name] = act
        return act

    # ---------------------------------------------------------- meshes
    def _mesh(self, e, gi, part, xo, tris, bake, mat, coll):
        used = sorted(set(tris))
        remap = {v: i for i, v in enumerate(used)}
        vt = np.array([xo.verts[i] for i in used], dtype=np.float64)
        pos = np.column_stack((-vt[:, 0], vt[:, 2], vt[:, 1]))
        nrm = np.column_stack((-vt[:, 3], vt[:, 5], vt[:, 4]))
        if bake != Matrix.Identity(4):
            M = np.array(bake)
            pos = pos @ M[:3, :3].T + M[:3, 3]
            nrm = nrm @ M[:3, :3].T
        ln = np.linalg.norm(nrm, axis=1, keepdims=True)
        ln[ln == 0] = 1
        nrm = nrm / ln
        idx = np.array([remap[i] for i in tris], dtype=np.int32).reshape(-1, 3)[:, ::-1]   # CW -> CCW
        ok = (idx[:, 0] != idx[:, 1]) & (idx[:, 1] != idx[:, 2]) & (idx[:, 0] != idx[:, 2])
        self.degenerate += int((~ok).sum())
        idx = idx[ok]
        if not len(idx):
            return None
        # faces repeating a vertex set (X-Plane double-siding by reversed copies) make the Blender mesh invalid
        # and the glTF exporter drops them: give every repeat its own copies of the vertices
        key = np.sort(idx, axis=1)
        _, first, counts = np.unique(key, axis=0, return_index=True, return_counts=True)
        if (counts > 1).any():
            dup = np.ones(len(idx), dtype=bool)
            dup[first] = False
            rows = np.nonzero(dup)[0]
            src = idx[rows].ravel()
            new_ids = np.arange(len(vt), len(vt) + len(src), dtype=np.int32)
            vt = np.concatenate([vt, vt[src]])
            pos = np.concatenate([pos, pos[src]])
            nrm = np.concatenate([nrm, nrm[src]])
            idx[rows] = new_ids.reshape(-1, 3)
            self.dup_faces += len(rows)
        used = range(len(vt))
        name = "%s_m%03d%s" % (e.name[:50], gi, ("_%d" % part) if part else "")
        me = bpy.data.meshes.new(name)
        me.vertices.add(len(used))
        me.vertices.foreach_set("co", pos.astype(np.float32).ravel())
        nt = len(idx)
        me.loops.add(nt * 3)
        me.loops.foreach_set("vertex_index", idx.ravel())
        me.polygons.add(nt)
        me.polygons.foreach_set("loop_start", np.arange(0, nt * 3, 3, dtype=np.int32))
        me.polygons.foreach_set("loop_total", np.full(nt, 3, dtype=np.int32))
        uv = me.uv_layers.new(name="UVMap")
        uvs = vt[:, 6:8][idx.ravel()]
        uv.data.foreach_set("uv", uvs.astype(np.float32).ravel())
        me.update(calc_edges=True)     # no validate(): it drops reversed duplicate faces (XP double-siding)
        me.polygons.foreach_set("use_smooth", np.ones(nt, dtype=bool))
        me.normals_split_custom_set_from_vertices([tuple(n) for n in nrm.astype(np.float32)])
        me.materials.append(mat)
        ob = bpy.data.objects.new(name, me)
        coll.objects.link(ob)
        return ob

    # ---------------------------------------------------------- sidecar
    def sidecar(self):
        res = self.result
        nodes = []
        for ob in res.empties:
            if "xp_anim" in ob:
                nodes.append({"node": ob.name, "anim": ob["xp_anim"], "dref": ob["xp_dref"], "kind": ob["xp_kind"],
                              "keys": json.loads(ob["xp_keys"]), "frame_map": json.loads(ob["xp_frame_map"])})
        vis, manips, lights, lits = [], [], [], []
        for ob in res.meshes + res.empties:
            if "xp_vis" in ob:
                vis.append({"node": ob.name, "rules": json.loads(ob["xp_vis"])})
        for ob in res.meshes:
            if "xp_manip" in ob:
                manips.append({"node": ob.name, "manip": json.loads(ob["xp_manip"]), "src": ob["xp_src"],
                               "line": ob["xp_line"], "lines": json.loads(ob.get("xp_lines", "[]")),
                               "manip_lines": json.loads(ob.get("xp_manip_lines", "[]"))})
            if "xp_light_level" in ob:
                lits.append({"node": ob.name, "material": ob.active_material.name if ob.active_material else None,
                             "light_level": json.loads(ob["xp_light_level"])})
            elif "xp_lit_default" in ob:
                lits.append({"node": ob.name, "material": ob.active_material.name if ob.active_material else None,
                             "light_level": None, "default": True})
        for ob in res.lights:
            d = json.loads(ob["xp_light"])
            m = ob.matrix_world
            p = m.translation
            d.update({"node": ob.name, "pos_blender": tuple(p)})
            lights.append(d)
        meshes = [{"node": ob.name, "src": ob["xp_src"], "lines": json.loads(ob.get("xp_lines", "[]"))}
                  for ob in res.meshes if "xp_src" in ob]          # CKPT: pose gate over every mesh
        return {"frame_map": self.fmap.to_json(), "anims": nodes, "visibility": vis, "manips": manips, "meshes": meshes,
                "light_levels": lits, "lights": lights, "stats": res.stats,
                "textures": self.bank.written,
                "sources": [{"path": e.path, "name": e.name, "offset_m": e.offset_m, "hide_dref": e.hide_dref}
                            for e in self.entries]}

    def write_sidecar(self, path):
        bpy.context.view_layer.update()
        with open(path, "w", encoding="utf-8") as f:
            json.dump(self.sidecar(), f, indent=1, default=list)
        return path


# ------------------------------------------------------------------ helpers
def _bl_static(op):
    if op.kind == "trans":
        return Matrix.Translation(C3 @ Vector(op.keys[0][1]))
    return Quaternion(C3 @ Vector(op.axis), math.radians(op.keys[0][1])).to_matrix().to_4x4()


def _sample_uvs(xo, tris, limit=20000):
    """UVs of vertices + triangle centroids (subsampled) for translucency tests."""
    if not tris:
        return np.zeros((0, 2))
    t = np.array(tris, dtype=np.int64).reshape(-1, 3)
    if len(t) > limit:
        t = t[np.linspace(0, len(t) - 1, limit).astype(np.int64)]
    uv = np.array([xo.verts[i][6:8] for i in t.ravel()], dtype=np.float64).reshape(-1, 3, 2)
    # CKPT: + interior points (random barycentric, deterministic): panel quads with alpha holes (gauge cut-outs)
    # have opaque corners / centroids, the holes are only seen inside the triangles
    # samples are distributed by UV AREA (few big hole quads among thousands of small tris must still count)
    rng = np.random.default_rng(154)
    e1, e2 = uv[:, 1] - uv[:, 0], uv[:, 2] - uv[:, 0]
    area = np.abs(e1[:, 0] * e2[:, 1] - e1[:, 1] * e2[:, 0])
    n = 8 * len(uv)
    if area.sum() > 0:
        pick = rng.choice(len(uv), size=n, p=area / area.sum())
    else:
        pick = rng.integers(0, len(uv), size=n)
    b = rng.random((n, 3))
    b /= b.sum(axis=1, keepdims=True)
    inner = np.einsum("nj,njc->nc", b, uv[pick])
    return np.concatenate([uv.reshape(-1, 2), uv.mean(axis=1), inner, inner])   # inner counted twice: 2/3 weight


def _split(tris, max_verts):
    """Split a triangle index list so that every part uses <= max_verts distinct vertices."""
    if len(set(tris)) <= max_verts:
        yield tris
        return
    part, seen = [], set()
    for i in range(0, len(tris), 3):
        t = tris[i:i + 3]
        new = [v for v in t if v not in seen]
        if len(seen) + len(new) > max_verts:
            yield part
            part, seen = [], set()
        part.extend(t)
        seen.update(t)
    if part:
        yield part


def _channelbag(act, slot):
    if not act.layers:
        layer = act.layers.new("Layer")
    else:
        layer = act.layers[0]
    strip = layer.strips[0] if layer.strips else layer.strips.new(type="KEYFRAME")
    return strip.channelbag(slot, ensure=True)


def _fcurves(bag, path, n, frames, values):
    for i in range(n):
        fc = bag.fcurves.new(path, index=i)
        fc.keyframe_points.add(len(frames))
        co = []
        for f, v in zip(frames, values):
            co += [f, v[i]]
        fc.keyframe_points.foreach_set("co", co)
        fc.keyframe_points.foreach_set("interpolation", [1] * len(frames))   # LINEAR
        fc.update()


def read_acf_attachments(acf_path):
    """{index: {file, offset_ft (x, y, z), flags, hide_dref, rot (phi, psi, the)}} from an .acf."""
    d = {}
    with open(acf_path, encoding="latin-1") as f:
        for l in f:
            m = re.match(r"P _obja/(\d+)/(\S+) (.*)", l)
            if m:
                d.setdefault(int(m[1]), {})[m[2]] = m[3].strip()
    out = {}
    for i, a in sorted(d.items()):
        if "_v10_att_file_stl" not in a:
            continue
        g = lambda k: float(a.get(k, 0) or 0)
        out[i] = {"file": a["_v10_att_file_stl"],
                  "offset_ft": (g("_v10_att_x_acf_prt_ref"), g("_v10_att_y_acf_prt_ref"), g("_v10_att_z_acf_prt_ref")),
                  "rot": (g("_v10_att_phi_ref"), g("_v10_att_psi_ref"), g("_v10_att_the_ref")),
                  "flags": int(a.get("_obj_flags", 0) or 0), "hide_dref": a.get("_obj_hide_dataref")}
    return out
