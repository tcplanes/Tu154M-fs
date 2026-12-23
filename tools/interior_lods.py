#!/usr/bin/env python
import sys, os, json, struct, subprocess, collections, re, copy
import numpy as np, xml.etree.ElementTree as ET
from concurrent.futures import ThreadPoolExecutor
BL = os.environ.get('BLENDER', 'C:/Program Files/Blender Foundation/Blender 5.1/blender.exe')
LODS = [(300000, 0.012, 60), (120000, 0.03, 35), (50000, 0.06, 20), (18000, 0.12, 8), (5000, 0.3, 3), (1000, 0.8, 0)]
DROP = ('ASOBO_material_invisible',)
if '--blender' in sys.argv:
    import bpy
    src, dst, ratio = sys.argv[sys.argv.index('--') + 1:]
    z = np.load(src); v, t, uv, g = z['v'], z['t'], z['uv'], z['g']
    m = bpy.data.meshes.new('m'); m.vertices.add(len(v)); m.vertices.foreach_set('co', v.ravel())
    m.loops.add(t.size); m.loops.foreach_set('vertex_index', t.ravel().astype(np.int32)); m.polygons.add(len(t))
    m.polygons.foreach_set('loop_start', np.arange(0, t.size, 3, dtype=np.int32)); m.update(calc_edges=True)
    m.uv_layers.new(name='UV').data.foreach_set('uv', uv.astype(np.float32).ravel()); m.polygons.foreach_set('material_index', g.astype(np.int32))
    o = bpy.data.objects.new('o', m); bpy.context.scene.collection.objects.link(o)
    d = o.modifiers.new('d', 'DECIMATE'); d.ratio = float(ratio); d.use_collapse_triangulate = True
    e = o.evaluated_get(bpy.context.evaluated_depsgraph_get()).to_mesh(); e.calc_loop_triangles()
    n = len(e.loop_triangles); V = np.empty(len(e.vertices) * 3, np.float32); e.vertices.foreach_get('co', V)
    L = np.empty(n * 3, np.int32); e.loop_triangles.foreach_get('loops', L); T = np.empty(n * 3, np.int32); e.loop_triangles.foreach_get('vertices', T)
    U = np.empty(len(e.loops) * 2, np.float32); e.uv_layers[0].data.foreach_get('uv', U); G = np.empty(n, np.int32); e.loop_triangles.foreach_get('material_index', G)
    np.savez(dst, v=V.reshape(-1, 3), t=T.reshape(-1, 3), uv=U.reshape(-1, 2)[L].reshape(-1, 3, 2), g=G); os._exit(0)
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components
md = sys.argv[1]; wd = sys.argv[2] if len(sys.argv) > 2 else md + '/../_lod_work'; os.makedirs(wd, exist_ok=True)
B0 = 'x0_TU154M_2024_interior'; g = json.load(open(f'{md}/{B0}.gltf', encoding='utf8')); b = open(f'{md}/{B0}.bin', 'rb').read()
N, A, BV, M = g['nodes'], g['accessors'], g['bufferViews'], g['materials']
xp = f'{md}/TU154M_2024_interior.xml'; xs = open(xp, 'rb').read().decode('utf8'); vis, emi, anim = {}, {}, {}
def walk(e, node):
    for c in e:
        if c.tag == 'UseTemplate':
            p = {q.tag: (q.text or '').strip() for q in c}; k = p.pop('NODE_ID', node); t = c.get('Name')
            if t == 'ASOBO_GT_Visibility_Code': vis[k] = p['VISIBILITY_CODE']
            elif t == 'ASOBO_GT_Anim_Code' and 'ANIM_CODE' in p: anim[p['ANIM_NAME']] = (p['ANIM_CODE'], float(p.get('ANIM_LENGTH', 100)))
            elif t == 'ASOBO_GT_Material_Emissive_Code': emi[k] = json.dumps(p, sort_keys=True)
        else: walk(c, c.get('Node', node) if c.tag == 'Component' else node)
walk(ET.fromstring(xs.encode('utf8')), None)
VAR = dict((l.split()[0], float(l.split()[1])) for l in open(sys.argv[3])) if len(sys.argv) > 3 else {}
def rpn(c):
    s, r, t, i = [], {}, re.findall(r'\([^)]*\)|if\{|els\{|\}|[^\s{}]+', c), 0
    def skip(i):
        k = 1
        while k: i += 1; k += t[i].endswith('{'); k -= t[i] == '}'
        return i
    while i < len(t):
        w = t[i]
        if w[0] == '(':
            m = re.match(r'\((>?)(?:L:)?([^,)]*)', w); s.pop() if m[1] else s.append(VAR.get(m[2].strip(), 0.))
        elif re.fullmatch(r'-?[\d.]+(e-?\d+)?', w): s.append(float(w))
        elif re.fullmatch(r'sp\d+', w): r[w[2:]] = s.pop()
        elif re.fullmatch(r's\d+', w): r[w[1:]] = s[-1]
        elif re.fullmatch(r'l\d+', w): s.append(r.get(w[1:], 0.))
        elif w == 'if{':
            if not s.pop():
                i = skip(i)
                if i + 1 < len(t) and t[i + 1] == 'els{': i += 1
        elif w == 'els{': i = skip(i)
        elif w == '}': pass
        elif w in ('!', 'not'): s.append(float(not s.pop()))
        elif w == 'abs': s.append(abs(s.pop()))
        else:
            y = s.pop(); x = s.pop(); s.append(float({'>': lambda: x > y, '<': lambda: x < y, '>=': lambda: x >= y, '<=': lambda: x <= y, '==': lambda: x == y, '!=': lambda: x != y, 'and': lambda: bool(x and y), 'or': lambda: bool(x or y),
                '&&': lambda: bool(x and y), '||': lambda: bool(x or y), '+': lambda: x + y, '-': lambda: x - y, '*': lambda: x * y, '/': lambda: x / y if y else 0, 'max': lambda: max(x, y), 'min': lambda: min(x, y), '%': lambda: x % y if y else 0}[w]()))
        i += 1
    return s[-1]
def pose():
    done, bad = 0, []
    fl = lambda a, n: np.frombuffer(b, '<f4', a['count'] * n, off(a)).reshape(-1, n).astype(float)
    for a in g.get('animations', []):
        if a['name'] not in anim: bad.append(a['name']); continue
        c, ln = anim[a['name']]
        try: k = min(max(rpn(c) / ln, 0), 1)
        except Exception as e: bad.append(a['name'] + ' ' + repr(e)); continue
        for ch in a['channels']:
            sm = a['samplers'][ch['sampler']]; ti = fl(A[sm['input']], 1)[:, 0]; path = ch['target']['path']; v = fl(A[sm['output']], 4 if path == 'rotation' else 3); x = k * ti[-1]
            j = min(max(np.searchsorted(ti, x, 'right') - 1, 0), len(ti) - 1); q = min(j + 1, len(ti) - 1); f = (x - ti[j]) / (ti[q] - ti[j]) if q > j else 0; w = v[q] * (-1 if path == 'rotation' and v[j] @ v[q] < 0 else 1); o = v[j] * (1 - f) + w * f
            N[ch['target']['node']][path] = (o / np.linalg.norm(o) if path == 'rotation' else o).tolist()
        done += 1
    print(f'pose: {done} animations set, {len(bad)} left', bad[:4], flush=True)
def local(n):
    if 'matrix' in n: return np.array(n['matrix'], float).reshape(4, 4).T
    x, y, z, w = n.get('rotation', (0, 0, 0, 1)); m = np.eye(4)
    m[:3, :3] = np.array([[1-2*(y*y+z*z), 2*(x*y-z*w), 2*(x*z+y*w)], [2*(x*y+z*w), 1-2*(x*x+z*z), 2*(y*z-x*w)], [2*(x*z-y*w), 2*(y*z+x*w), 1-2*(x*x+y*y)]]) * np.array(n.get('scale', (1, 1, 1)))
    m[:3, 3] = n.get('translation', (0, 0, 0)); return m
def off(a): return BV[a['bufferView']].get('byteOffset', 0) + a.get('byteOffset', 0)
pose()
groups, P, T, UV, GR, uvlen = {}, [], [], [], [], collections.defaultdict(list); nv = 0
def visit(i, W, chain):
    global nv
    n = N[i]; W = W @ local(n); nm = n.get('name')
    if nm in vis:
        if vis[nm].strip() in ('0', '(0)'): return
        chain = chain + ((vis[nm], nm),)
    if 'mesh' in n and abs(np.linalg.det(W[:3, :3])) > 1e-12:
        for p in g['meshes'][n['mesh']]['primitives']:
            m = M[p['material']]; e = p['extras']['ASOBO_primitive']; tc = e['PrimitiveCount']
            if any(k in m.get('extensions', {}) for k in DROP) or not tc: continue
            key = (tuple(c for c, _ in chain), emi.get(nm), p['material']); own = nm in vis
            q = groups.setdefault(key, dict(id=len(groups), chain=chain, node=nm, own=own))
            ix = np.frombuffer(b, '<u2', tc * 3, off(A[p['indices']]) + e.get('StartIndex', 0) * 2).astype(np.int64)
            raw = np.frombuffer(b, np.uint8, (ix.max() + 1) * 36, off(A[p['attributes']['POSITION']]) + e.get('BaseVertexIndex', 0) * 36).reshape(-1, 36)
            pos = raw[:, :12].copy().view('<f4').astype(float) @ W[:3, :3].T + W[:3, 3]; uv = raw[:, 20:24].copy().view('<f2').astype(np.float32)
            t = ix.reshape(-1, 3); t = t[:, ::-1] if np.linalg.det(W[:3, :3]) < 0 else t
            P.append(pos); T.append(t + nv); UV.append(uv[t]); GR.append(np.full(tc, q['id'])); uvlen[q['id']].append((tc, e.get('UVLength', 0), e.get('UV2Length', 0))); nv += len(pos)
    for c in n.get('children', []): visit(c, W, chain)
root = g['scenes'][g['scene']]['nodes']
for r in root: visit(r, np.eye(4), ())
P, T, UV, GR = map(np.concatenate, (P, T, UV, GR)); V0 = len(P)
q = np.round(P * 20000).astype(np.int64); vg = np.zeros(len(P), np.int64); vg[T.ravel()] = np.repeat(GR, 3)
_, fi, inv = np.unique(np.column_stack([vg, q]), axis=0, return_index=True, return_inverse=True); P = P[fi]; T = inv.ravel()[T]
ok = (T[:, 0] != T[:, 1]) & (T[:, 1] != T[:, 2]) & (T[:, 0] != T[:, 2]); T, UV, GR = T[ok], UV[ok], GR[ok]
_, cc = connected_components(coo_matrix((np.ones(len(T) * 2), (np.r_[T[:, 0], T[:, 1]], np.r_[T[:, 1], T[:, 2]])), (len(P), len(P))), False)
mn = np.full((cc.max() + 1, 3), 1e9); mx = -mn; np.minimum.at(mn, cc, P); np.maximum.at(mx, cc, P); size = np.linalg.norm(mx - mn, axis=1)[cc[T[:, 0]]]
print(f'LOD0: {V0} vertices, {len(T)} triangles, {len(groups)} groups, {cc.max() + 1} parts', flush=True)
glist = sorted(groups.items(), key=lambda k: k[1]['id'])

def corners(v, t, uv, gr):
    e1, e2 = v[t[:, 1]] - v[t[:, 0]], v[t[:, 2]] - v[t[:, 0]]; fn = -np.cross(e1, e2); ar = np.linalg.norm(fn, axis=1); k = ar > 1e-12
    t, uv, gr, e1, e2, fn, ar = t[k], uv[k], gr[k], e1[k], e2[k], fn[k], ar[k]; u = fn / ar[:, None]
    f = np.repeat(np.arange(len(t)), 3); vi = t.ravel(); od = np.argsort(vi, kind='stable'); cnt = np.bincount(vi, minlength=len(v)); st = np.r_[0, np.cumsum(cnt)[:-1]]
    rep = np.repeat(np.arange(len(vi)), cnt[vi]); loc = np.arange(len(rep)) - np.repeat(np.r_[0, np.cumsum(cnt[vi])[:-1]], cnt[vi]); of = f[od[st[vi[rep]] + loc]]
    w = ((u[of] * u[f[rep]]).sum(1) > 0.7)[:, None] * fn[of]; nr = np.column_stack([np.bincount(rep, w[:, i], len(vi)) for i in range(3)]); nr /= np.maximum(np.linalg.norm(nr, axis=1, keepdims=True), 1e-20)
    d1, d2 = uv[:, 1] - uv[:, 0], uv[:, 2] - uv[:, 0]; det = d1[:, 0] * d2[:, 1] - d2[:, 0] * d1[:, 1]; sg = np.where(det < 0, -1, 1)[:, None]
    tg = np.repeat((e1 * d2[:, 1:] - e2 * d1[:, 1:]) * sg, 3, 0); tg -= nr * (tg * nr).sum(1, keepdims=True); l = np.linalg.norm(tg, axis=1); z = l < 1e-12
    alt = np.cross(nr, np.where(np.abs(nr[:, :1]) < 0.9, [[1., 0, 0]], [[0, 1., 0]])); tg[z] = alt[z]; tg /= np.maximum(np.linalg.norm(tg, axis=1, keepdims=True), 1e-20)
    r = np.zeros((len(vi), 36), np.uint8); r[:, :12] = v[vi].astype('<f4').view(np.uint8).reshape(-1, 12)
    r[:, 16:19] = np.round(nr * 127).astype(np.int8).view(np.uint8); hs = np.repeat(sg[:, 0], 3)
    r[:, 15] = (hs * TW).astype(np.int8).view(np.uint8); r[:, 19] = NW; r[:, 20:24] = r[:, 24:28] = uv.reshape(-1, 2).astype('<f2').view(np.uint8).reshape(-1, 4); r[:, 28:36] = np.frombuffer(struct.pack('<4H', *[15360] * 4), np.uint8)
    key = np.column_stack([r[:, :36].copy().view('<u4').astype(np.int64), np.repeat(gr, 3)]); _, fi, iv = np.unique(key, axis=0, return_index=True, return_inverse=True); iv = iv.ravel()
    ta = np.column_stack([np.bincount(iv, tg[:, i]) for i in range(3)]); ta /= np.maximum(np.linalg.norm(ta, axis=1, keepdims=True), 1e-20); r = r[fi]; r[:, 12:15] = np.round(ta * 127).astype(np.int8).view(np.uint8)
    return r, iv.reshape(-1, 3), gr
s = np.concatenate([np.frombuffer(b, np.uint8, 36 * 3, off(A[p['attributes']['POSITION']]) + p['extras']['ASOBO_primitive'].get('BaseVertexIndex', 0) * 36).reshape(-1, 36) for m in g['meshes'] for p in m['primitives'] if A[p['attributes']['POSITION']]['count'] >= 3])
NW = collections.Counter(s[:, 19].tolist()).most_common(1)[0][0]; TW = 127
def handed():
    votes = 0
    for m in g['meshes'][:400]:
        for p in m['primitives']:
            e = p['extras']['ASOBO_primitive']; ix = np.frombuffer(b, '<u2', 3, off(A[p['indices']]) + e.get('StartIndex', 0) * 2); o = off(A[p['attributes']['POSITION']]) + e.get('BaseVertexIndex', 0) * 36
            r = [np.frombuffer(b, np.uint8, 36, o + int(i) * 36) for i in ix]; uv = np.array([x[20:24].copy().view('<f2') for x in r], float); d = np.linalg.det(np.array([uv[1] - uv[0], uv[2] - uv[0]]))
            votes += np.sign(d) * np.sign(int(r[0][15:16].view(np.int8)[0]))
    return votes
hv = handed(); TW = 127 if hv >= 0 else -127; print('normal w', NW, 'tangent handedness votes', hv, collections.Counter(s[:, 15].tolist()).most_common(3))

def parts(v, t):
    _, c = connected_components(coo_matrix((np.ones(len(t) * 2), (np.r_[t[:, 0], t[:, 1]], np.r_[t[:, 1], t[:, 2]])), (len(v), len(v))), False)
    mn = np.full((c.max() + 1, 3), 1e9); mx = -mn; np.minimum.at(mn, c, v); np.maximum.at(mx, c, v); return np.linalg.norm(mx - mn, axis=1)[c[t[:, 0]]]
def build(L):
    budget, small, ms = LODS[L]; k = size >= small; t, uv, gr = T[k], UV[k], GR[k]; use, iv = np.unique(t, return_inverse=True); v = P[use]; t = iv.reshape(-1, 3)
    f0 = f'{wd}/l{L}_in.npz'; f1 = f'{wd}/l{L}_out.npz'; np.savez(f0, v=v.astype(np.float32), t=t, uv=uv, g=gr); full = len(corners(v, t, uv, gr)[0]); ratio = min(1, budget / full); r = None
    for it in range(5):
        run_bl(f0, f1, ratio); z = np.load(f1); r = corners(z['v'].astype(float), z['t'], z['uv'], z['g']); n = len(r[0])
        if n <= budget and n > budget * .85 or (it == 4 and n <= budget * 1.1): break
        ratio *= (budget * .95 / n) ** (1.15 if n > budget else 1)
    print(f'x{L + 1}: parts >= {small * 100:.0f} cm: {len(t)} tris / {full} v -> {len(r[1])} tris / {len(r[0])} v', flush=True); return write(L, *r)
def far(L):
    budget, small, ms = LODS[L]; z = np.load(f'{wd}/l1_out.npz'); v, t, uv, gr = z['v'].astype(float), z['t'], z['uv'], z['g']; k = parts(v, t) >= small; t, uv, gr = t[k], uv[k], gr[k]
    gv = np.zeros(len(v), np.int64); gv[t.ravel()] = np.repeat(gr, 3); lo, hi, r = .002, 1.5, None
    for it in range(9):
        h = (lo * hi) ** .5; _, iv = np.unique(np.column_stack([gv, np.round(v / h)]), axis=0, return_inverse=True); iv = iv.ravel(); c = np.bincount(iv); w = np.column_stack([np.bincount(iv, v[:, i]) for i in range(3)]) / c[:, None]; q = iv[t]
        k = (q[:, 0] != q[:, 1]) & (q[:, 1] != q[:, 2]) & (q[:, 0] != q[:, 2]); q, u2, g2 = q[k], uv[k], gr[k]; _, k = np.unique(np.sort(q, 1), axis=0, return_index=True); x = corners(w, q[k], u2[k], g2[k])
        if len(x[0]) <= budget: hi, r, gr_ = h, x, h
        else: lo = h
    print(f'x{L + 1}: parts >= {small * 100:.0f} cm, merge grid {gr_ * 100:.1f} cm -> {len(r[1])} tris / {len(r[0])} v', flush=True); return write(L, *r)
def run_bl(f0, f1, ratio):
    c = f'import sys;sys.argv+=["--blender"];exec(compile(open(r"{os.path.abspath(__file__)}",encoding="utf8").read(),"lod","exec"))'
    subprocess.run([BL, '-b', '--factory-startup', '--python-exit-code', '3', '--python-expr', c.replace('sys.argv+=["--blender"]', 'sys.argv=["--blender","--"]+sys.argv[sys.argv.index("--")+1:]'), '--', f0, f1, str(ratio)], check=True, stdout=subprocess.DEVNULL)
def write(L, rows, tri, gg):
    x = L + 1; nm = f'x{x}_TU154M_2024_interior'; o = {k: copy.deepcopy(g[k]) for k in ('asset', 'scene', 'scenes', 'samplers', 'textures', 'images', 'extensionsUsed', 'extensionsRequired') if k in g}
    o['asset'].pop('extras', None); nodes, meshes, acc, vb, ib, mats, mmap = [], [], [], [], [], [], {}; uid = lambda s: {'ASOBO_unique_id': {'id': f'x{x}_{s}'}}
    main = [r for r in root if N[r].get('children')][0]; top = {'name': N[main]['name'], 'extensions': uid(N[main]['name']), 'children': []}; nodes.append(top); roots = [0]
    for r in root:
        if r != main and 'VertexCount' in EX: n = copy.deepcopy(N[r]); n['extensions'] = uid(n['name']); roots.append(len(nodes)); nodes.append(n)
    reps, used = {}, {n['name'] for n in nodes}; vo = io = 0
    def rep(chain):
        if not chain: return 0
        k = tuple(c for c, _ in chain)
        if k not in reps:
            p = rep(chain[:-1]); name = chain[-1][1]
            if name in used: name = next((a for a in alt[k] if a not in used), None)
            assert name, k; used.add(name); reps[k] = len(nodes); nodes.append({'name': name, 'extensions': uid(name)}); nodes[p].setdefault('children', []).append(reps[k])
        return reps[k]
    od = np.argsort(gg, kind='stable'); tri, gg = tri[od], gg[od]
    parts = collections.OrderedDict()
    for gid in np.unique(gg):
        (codes, em, mat), q = glist[gid]; parts.setdefault((codes, em), []).append((gid, mat, q))
    for (codes, em), ps in parts.items():
        prims = []
        a0 = len(acc); mv = mi_ = 0; lo, hi = np.full(3, 1e9), np.full(3, -1e9)
        for gid, mat, q in ps:
            tt = tri[np.searchsorted(gg, gid):np.searchsorted(gg, gid, 'right')]
            while len(tt):
                cut = len(tt)
                while len(np.unique(tt[:cut])) > 65000: cut = int(cut * .8)
                u, iv = np.unique(tt[:cut], return_inverse=True); iv = iv.ravel(); tt = tt[cut:]; r = rows[u]; pos = r[:, :12].copy().view('<f4'); nt = len(iv) // 3
                if mat not in mmap: mmap[mat] = len(mats); mats.append(copy.deepcopy(M[mat]))
                w = np.array(uvlen[gid], float); ul = (w[:, 0:1] * w[:, 1:]).sum(0) / w[:, 0].sum(); lo, hi = np.minimum(lo, pos.min(0)), np.maximum(hi, pos.max(0))
                e = {k: v for k, v in (('BaseVertexIndex', mv), ('PrimitiveCount', nt), ('StartIndex', mi_), ('UV2Length', ul[1]), ('UVLength', ul[0]), ('VertexCount', len(u)), ('VertexType', 'VTX'), ('VertexVersion', 2)) if (v if k in ('BaseVertexIndex', 'StartIndex') else k in EX)}
                prims.append({'attributes': {'POSITION': a0, 'TANGENT': a0 + 1, 'NORMAL': a0 + 2, 'TEXCOORD_0': a0 + 3, 'TEXCOORD_1': a0 + 4, 'COLOR_0': a0 + 5}, 'indices': a0 + 6, 'material': mmap[mat], 'mode': 4, 'extras': {'ASOBO_primitive': e}})
                vb.append(r.tobytes()); ib.append(iv.astype('<u2').tobytes()); mv += len(u); mi_ += len(iv)
        for at, bo, ct, ty in (('POSITION', 0, 5126, 'VEC3'), ('TANGENT', 12, 5120, 'VEC4'), ('NORMAL', 16, 5120, 'VEC4'), ('TEXCOORD_0', 20, 5122, 'VEC2'), ('TEXCOORD_1', 24, 5122, 'VEC2'), ('COLOR_0', 28, 5123, 'VEC4')):
            a = {'bufferView': 0, 'byteOffset': vo + bo, 'componentType': ct, 'count': mv, 'type': ty}
            if at == 'POSITION': a['min'] = lo.tolist(); a['max'] = hi.tolist()
            acc.append(a)
        acc.append({'bufferView': 1, 'byteOffset': io, 'componentType': 5123, 'count': mi_, 'type': 'SCALAR'}); vo += mv * 36; io += mi_ * 2
        mi = len(meshes); chain = ps[0][2]['chain']
        own = [q for a in ps for q in names[(codes, em)] if q not in used][:1]
        if own and em: 
            nmn = own[0]; ch = chain[:-1] if nmn in vis else chain; pn = rep(ch); used.add(nmn); ni = len(nodes); nodes.append({'mesh': mi, 'name': nmn, 'extensions': uid(nmn)}); nodes[pn].setdefault('children', []).append(ni)
        else:
            assert not em, ('no node name left for', codes, em); pn = rep(chain); nmn = f'LOD{x}_m{mi:04d}'; ni = len(nodes); nodes.append({'mesh': mi, 'name': nmn, 'extensions': uid(nmn)}); nodes[pn].setdefault('children', []).append(ni)
        meshes.append({'name': f'{nmn}_mesh', 'primitives': prims})
    tx = sorted({v['index'] for m in mats for v in texrefs(m)}); tm = {t: i for i, t in enumerate(tx)}
    for m in mats:
        for v in texrefs(m): v['index'] = tm[v['index']]
    o['textures'] = [o['textures'][t] for t in tx]; srcs = lambda t: [t] + list(t.get('extensions', {}).values()); im = sorted({s['source'] for t in o['textures'] for s in srcs(t) if 'source' in s}); imap = {t: i for i, t in enumerate(im)}
    for t in o['textures']:
        for s in srcs(t):
            if 'source' in s: s['source'] = imap[s['source']]
    o['images'] = [o['images'][i] for i in im]; o['scenes'] = [{**o['scenes'][0], 'nodes': roots}]; o['scene'] = 0
    allp = rows[:, :12].copy().view('<f4'); bb = o['asset']['extensions']['ASOBO_asset_optimized']; bb['BoundingBoxMin'] = allp.min(0).tolist(); bb['BoundingBoxMax'] = allp.max(0).tolist()
    ext = set(re.findall(r'"((?:ASOBO|MSFT|KHR)_[a-z_0-9A-Z]+)": ?\{', json.dumps([o['asset'], nodes, mats, o['textures']])))-{'ASOBO_primitive'}; o['extensionsUsed'] = [e for e in g['extensionsUsed'] if e in ext]
    vb, ib = b''.join(vb), b''.join(ib); ib += b'\0' * (-len(ib) % 4); o.update(nodes=nodes, meshes=meshes, accessors=acc, materials=mats, buffers=[{'byteLength': len(vb) + len(ib), 'uri': nm + '.bin'}],
        bufferViews=[{'buffer': 0, 'byteOffset': 0, 'byteLength': len(vb), 'byteStride': 36, 'target': 34962, 'name': 'BufferViewVertexND'}, {'buffer': 0, 'byteOffset': len(vb), 'byteLength': len(ib), 'target': 34963, 'name': 'BufferViewIndexU16'}])
    if STRIDELESS: o['bufferViews'][0].pop('byteStride')
    open(f'{md}/{nm}.bin', 'wb').write(vb + ib); json.dump(o, open(f'{md}/{nm}.gltf', 'w', encoding='utf8'), separators=(',', ':'))
    return f'x{x}: {len(nodes)} nodes, {len(meshes)} meshes, {sum(len(m["primitives"]) for m in meshes)} draws, {len(mats)} materials, {(len(vb) + len(ib)) / 1e6:.1f} MB'
def texrefs(m):
    r = []
    def w(o):
        if isinstance(o, dict):
            for k, v in o.items():
                if k.endswith('Texture') and isinstance(v, dict) and 'index' in v: r.append(v)
                else: w(v)
        elif isinstance(o, list): [w(v) for v in o]
    w(m); return r
EX = g['meshes'][0]['primitives'][0]['extras']['ASOBO_primitive']
STRIDELESS = 'byteStride' not in BV[A[g['meshes'][0]['primitives'][0]['attributes']['POSITION']]['bufferView']]
names, alt = collections.defaultdict(list), collections.defaultdict(list)
def nm_walk(i, codes):
    n = N[i]; k = n.get('name')
    if k in vis: codes = codes + (vis[k],); alt[codes].append(k)
    if 'mesh' in n: names[(codes, emi.get(k))].append(k)
    for c in n.get('children', []): nm_walk(c, codes)
for r in root: nm_walk(r, ())
with ThreadPoolExecutor(3) as ex:
    for s in ex.map(build, range(2)): print(s, flush=True)
    for s in ex.map(far, range(2, len(LODS))): print(s, flush=True)
lod = '\t\t<LOD minSize="100" ModelFile="' + B0 + '.gltf"/>\n' + ''.join(f'\t\t<LOD ' + (f'minSize="{ms or 0.1}" ' if ms or 'VertexCount' not in EX else '') + f'ModelFile="x{i + 1}_TU154M_2024_interior.gltf"/>\n' for i, (_, _, ms) in enumerate(LODS))
nl = '\r\n' if '\r\n' in xs else '\n'; xs, k = re.subn(r'<LODS>.*?</LODS>', lambda m: ('<LODS>\n' + lod + '\t</LODS>').replace('\n', nl), xs, count=1, flags=re.S); assert k == 1; open(xp, 'wb').write(xs.encode('utf8'))
