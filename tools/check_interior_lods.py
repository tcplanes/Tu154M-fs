#!/usr/bin/env python
import sys, json, re, numpy as np, collections
from scipy.spatial import cKDTree
d = sys.argv[1]; x = open(d + '/TU154M_2024_interior.xml', encoding='utf8').read(); bad = 0
def say(ok, *a):
    global bad; bad += not ok; print('PASS' if ok else 'FAIL', *a)
files = re.findall(r'<LOD (?:minSize="([\d.]+)" )?ModelFile="([^"]+)"', x); say(len(files) == 7, 'LOD list', files)
def load(f):
    g = json.load(open(f'{d}/{f}', encoding='utf8')); return g, open(f'{d}/' + g['buffers'][0]['uri'], 'rb').read()
rules = {}
import xml.etree.ElementTree as ET
def walk(e, node):
    for c in e:
        if c.tag == 'UseTemplate' and c.get('Name') in ('ASOBO_GT_Visibility_Code', 'ASOBO_GT_Material_Emissive_Code'):
            p = {q.tag: q.text for q in c}; rules.setdefault(p.get('NODE_ID', node), {})[c.get('Name')[9:12]] = p.get('VISIBILITY_CODE') or p.get('EMISSIVE_CODE')
        else: walk(c, c.get('Node', node) if c.tag == 'Component' else node)
walk(ET.fromstring(x.encode('utf8')), None)
def scan(g, b, geo):
    A, BV = g['accessors'], g['bufferViews']; off = lambda a: BV[a['bufferView']].get('byteOffset', 0) + a.get('byteOffset', 0); keys = collections.Counter(); out = collections.defaultdict(list); err = []; nv = 0; seen = set(); I = np.eye(4)
    def go(i, ch, W):
        nonlocal nv
        n = g['nodes'][i]; k = n.get('name'); (err.append('node twice ' + str(i)) if i in seen else None); seen.add(i); r = rules.get(k, {})
        if 'Vis' in r: ch = ch + (r['Vis'],)
        if n.get('translation') or n.get('rotation') or n.get('scale'):
            x, y, z, w = n.get('rotation', (0, 0, 0, 1)); m = np.eye(4); m[:3, :3] = np.array([[1-2*(y*y+z*z), 2*(x*y-z*w), 2*(x*z+y*w)], [2*(x*y+z*w), 1-2*(x*x+z*z), 2*(y*z-x*w)], [2*(x*z-y*w), 2*(y*z+x*w), 1-2*(x*x+y*y)]]) * np.array(n.get('scale', (1, 1, 1))); m[:3, 3] = n.get('translation', (0, 0, 0)); W = W @ m
        if 'mesh' in n:
            for p in g['meshes'][n['mesh']]['primitives']:
                e = p['extras']['ASOBO_primitive']; ia = A[p['indices']]; pa = A[p['attributes']['POSITION']]; io = off(ia) + e.get('StartIndex', 0) * 2; vo = off(pa) + e.get('BaseVertexIndex', 0) * 36
                ix = np.frombuffer(b, '<u2', e['PrimitiveCount'] * 3, io)
                if not len(ix): continue
                if geo and (io % 2 or vo % 4 or e.get('BaseVertexIndex', 0) + ix.max() >= pa['count'] or e.get('StartIndex', 0) + len(ix) > ia['count'] or off(pa) + pa['count'] * 36 > len(b)): err.append('range ' + k)
                nv += int(ix.max()) + 1 if geo else 0; r0 = np.frombuffer(b, np.uint8, (int(ix.max()) + 1) * 36, vo).reshape(-1, 36); mt = g['materials'][p['material']]['name']; keys[(ch, r.get('Mat'), mt)] += len(ix) // 3
                o = r0[::1 if geo else 2]; q = o[:, :12].copy().view('<f4'); R = W[:3, :3]
                if geo and i_check:
                    t = ix.reshape(-1, 3).astype(int); Q = q.astype(float); uv = r0[:, 20:24].copy().view('<f2').astype(float); e1, e2 = Q[t[:, 1]] - Q[t[:, 0]], Q[t[:, 2]] - Q[t[:, 0]]; d1, d2 = uv[t[:, 1]] - uv[t[:, 0]], uv[t[:, 2]] - uv[t[:, 0]]; de = d1[:, 0] * d2[:, 1] - d2[:, 0] * d1[:, 1]
                    nn, tt = r0[t[:, 0], 16:19].view(np.int8) / 127., r0[t[:, 0], 12:15].view(np.int8) / 127.; sg = np.sign(de)[:, None]; ok = (abs(de) > 1e-7) & (np.linalg.norm(np.cross(e1, e2), axis=1) > 1e-8)
                    own.append(np.column_stack([(np.cross(e1, e2) * nn).sum(1) < 0, ((e1 * d2[:, 1:] - e2 * d1[:, 1:]) * sg * tt).sum(1) > 0, ((e2 * d1[:, :1] - e1 * d2[:, :1]) * sg * np.cross(nn, tt)).sum(1) * r0[t[:, 0], 15].view(np.int8) > 0])[ok])
                if not np.isfinite(q).all(): err.append('nan ' + k)
                out[mt].append(np.column_stack([q @ R.T + W[:3, 3], o[:, 20:24].copy().view('<f2'), o[:, 16:19].view(np.int8) @ R.T / 127., o[:, 12:15].view(np.int8) @ R.T / 127., o[:, 15:16].view(np.int8)]))
        for c in n.get('children', []): go(c, ch, W)
    for r in g['scenes'][g['scene']]['nodes']: go(r, (), I)
    nm = [n.get('name') for n in g['nodes']]; err += ['mesh ' + str(m.get('name')) + ': primitives with own accessors (MSFS crashes)' for m in g['meshes'] if geo and len({(p['attributes']['POSITION'], p['indices']) for p in m['primitives']}) > 1]; err += ['names twice'] * (len(nm) != len(set(nm))); err += ['orphan nodes'] * (len(seen) != len(nm)); err += ['bin size'] * (len(b) != g['buffers'][0]['byteLength'])
    return keys, {k: np.concatenate(v) for k, v in out.items()}, err, nv
i_check, own = True, []
g0, b0 = load(files[0][1]); k0, v0, _, _ = scan(g0, b0, False); trees = {}
for i, (ms, f) in enumerate(files[1:]):
    own.clear(); g, b = load(f); k, v, err, nv = scan(g, b, True); o = np.concatenate(own).mean(0) * 100; say(o.min() > 90, f'{f} own normals {o[0]:.0f} %, tangents {o[1]:.0f} %, handedness {o[2]:.0f} %'); say(not err, f, nv, 'vertices', len(g['nodes']), 'nodes', sum(k.values()), 'tris', collections.Counter(err).most_common(4)); miss = [q for q in k if q not in k0]
    say(not miss, '  every part follows a rule set of LOD0', len(k), 'of', len(k0), miss[:1])
    if i < 2:
        D = []
        for m, a in v.items():
            if m not in trees: trees[m] = cKDTree(v0[m][:, :3])
            s = a[::7]; dd, j = trees[m].query(s[:, :3], k=min(6, len(v0[m]))); c = v0[m][j] if j.ndim > 1 else v0[m][j][:, None]; dd = dd.reshape(len(s), -1); w = np.where(dd < .002, np.abs(c[..., 3:5] - s[:, None, 3:5]).sum(2) - (c[..., 5:8] * s[:, None, 5:8]).sum(2) * .01, 9e9); q = w.argmin(1); h = w.min(1) < 9e8; c = c[np.arange(len(s)), q][h]; s = s[h]
            D.append(np.column_stack([np.abs(c[:, 3:5] - s[:, 3:5]).max(1), (c[:, 5:8] * s[:, 5:8]).sum(1), (c[:, 8:11] * s[:, 8:11]).sum(1), c[:, 11] == s[:, 11]]))
        D = np.concatenate(D); say(np.median(D[:, 0]) < .002 and np.median(D[:, 1]) > .95 and np.median(D[:, 2]) > .7, f'  {len(D)} points against LOD0: uv off median {np.median(D[:, 0]):.4f} p90 {np.percentile(D[:, 0], 90):.4f}, normal median {np.median(D[:, 1]):.2f} ({(D[:, 1] < 0).mean() * 100:.1f} % turned), tangent {np.median(D[:, 2]):.2f}')
sys.exit(bad > 0)
