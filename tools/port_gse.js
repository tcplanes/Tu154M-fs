// Tu-154M MSFS: port the xp154 ground service equipment (GSE) into the exterior model. Node, idempotent post-pass.
//   node tools\port_gse.js [model dir] [--check]
// The converter (ext/tools/obj2blend, ext_job.json slots 31..59) never took acf slots 43..50 (ground*.obj, gpu_hobart.obj),
// so the EFB Ground app had nothing to show: GPU cart, airstairs / ladders / step ladders / autoladder, catering truck,
// fuel tanker, de-icing rig. This tool reads the X-Plane OBJ8 files of the DEFAULT ground set (T154_config "ground":0 =
// ground_def + the common ground.obj, gated by sim/custom/t154cfg/hide_def like the acf) and appends them to the LOD0
// glTF (x0_TU154M_2024_ext.gltf/.bin) + XML behaviours (TU154M_2024_ext.xml), with the same conventions as the converter:
//   - glTF = (-x, y, -z) of the OBJ, slot node translation (0, 2.04216, -21.336) under the TU154M_2024_ext root;
//   - every ANIM_begin = a group node, every transform a chained child node (static trans/rotate folded in);
//   - one glTF animation per dataref (GSE_<name>), dataref range [lo..hi] -> frames 0..100 at 24 fps, ANIM_LENGTH 100,
//     ANIM_CODE (L:<lvar>) lo - (hi-lo) / 100 * 0 max 100 min (two-key anims extrapolate to the dataref range like X-Plane);
//   - ANIM_hide / ANIM_show -> ASOBO_GT_Visibility_Code on the group node (same sp9 / sp8 code as the converter);
//   - datarefs native does not produce (third-party xap/groundserv, sim/time loops) are frozen at 0.
// L:var names: tu154b2/custom/<x> -> T154_<x>, sim/custom/<x> -> T154X_sim_custom_<x> (non-alnum -> '_'); the native exe
// publishes them from contract/ext_drefs.csv (native/tools/gen_core.js).
// Idempotent: the appended ranges are recorded in asset.extras.t154_gse and cut off before re-adding; the XML block sits
// between <!-- T154_GSE begin --> / <!-- T154_GSE end -->. Textures are copied as gse_*.png (+ .png.xml) to common/texture.
'use strict';
const fs = require('fs'), path = require('path');

const PKG = path.join(__dirname, '..', 'project', 'PackageSources', 'SimObjects', 'Airplanes', 'TU154M_2024', 'common');
const MODEL = process.argv[2] && !process.argv[2].startsWith('--') ? process.argv[2] : path.join(PKG, 'model');
const TEXDIR = path.join(MODEL, '..', 'texture');
const CHECK = process.argv.includes('--check');
const XP = 'C:/Program Files (x86)/Steam/steamapps/common/X-Plane 12/Aircraft$1Tu154M/objects';
const SRC = [   // acf slot order; gate = acf _obj_hide_dataref
  { obj: 'ground.obj', tex: 'ground.png', gtex: 'gse_ground.png', name: 'gse_ground', gate: null },
  { obj: 'ground_def/ground.obj', tex: 'ground_def/ground.png', gtex: 'gse_def_ground.png', name: 'gse_def_ground', gate: 'sim/custom/t154cfg/hide_def' },
  { obj: 'ground_def/gpu_hobart.obj', tex: 'ground_def/gpu_hobart.png', gtex: 'gse_def_gpu.png', name: 'gse_def_gpu', gate: 'sim/custom/t154cfg/hide_def',
    // MSFS deviation: xp154 draws this cart whenever the default ground set is selected (also in flight); here only while
    // the EFB GPU is present (tu154b2/custom/anim/gpu_present, electric_system/gpu_logic)
    present: 'tu154b2/custom/anim/gpu_present' },
];
const SLOT_T = [0, 2.0421600341796875, -21.336000442504883];
// datarefs the native exe publishes (others are frozen at 0)
const LIVE = new Set(['sim/custom/t154cfg/hide_def', 'sim/custom/t154gnd/autoladd', 'sim/custom/t154gnd/ladd1', 'sim/custom/t154gnd/ladd2',
  'sim/custom/t154gnd/stremya1', 'sim/custom/t154gnd/stremya2', 'tu154b2/custom/anim/catering', 'tu154b2/custom/anim/deice',
  'tu154b2/custom/anim/deice2', 'tu154b2/custom/anim/fuel_tanker', 'tu154b2/custom/anim/gpu_work', 'tu154b2/custom/anim/ground_stuff_angle',
  'tu154b2/custom/anim/ladder_1', 'tu154b2/custom/anim/ladder_2', 'tu154b2/custom/anim/lg/front_defl', 'tu154b2/custom/anim/lg/main_pos_right',
  'tu154b2/custom/anim/pax_door_1', 'tu154b2/custom/anim/pax_door_2', 'tu154b2/custom/anim/gpu_present']);
const lvarOf = d => d.startsWith('tu154b2/custom/') ? 'T154_' + d.slice(15).replace(/[^A-Za-z0-9_]/g, '_')
  : 'T154X_' + d.replace(/[^A-Za-z0-9_]/g, '_');

// ---------------------------------------------------------------- OBJ8 parse -> tree
function parseObj(file) {
  const L = fs.readFileSync(file, 'latin1').split(/\r?\n/);
  const vt = [], idx = [];
  const root = { kind: 'group', xf: [], vis: [], kids: [], tris: [] };
  const stack = [root];
  let cur = root, cull = true, pend = null, drawOn = true;
  const top = () => stack[stack.length - 1];
  for (let raw of L) {
    const t = raw.trim().split(/\s+/);
    const c = t[0];
    if (!c) continue;
    switch (c) {
      case 'VT': vt.push(t.slice(1, 9).map(Number)); break;
      case 'IDX10': for (let k = 1; k <= 10; k++) idx.push(+t[k]); break;
      case 'IDX': idx.push(+t[1]); break;
      case 'ANIM_begin': { const g = { kind: 'group', xf: [], vis: [], kids: [], tris: [] }; top().kids.push(g); stack.push(g); break; }
      case 'ANIM_end': stack.pop(); break;
      case 'ATTR_cull': cull = true; break;
      case 'ATTR_no_cull': cull = false; break;
      case 'ATTR_draw_disable': drawOn = false; break;
      case 'ATTR_draw_enable': drawOn = true; break;
      case 'ANIM_trans': {
        const a = t.slice(1, 9).map(Number), d = t[9];
        top().xf.push({ type: 'T', keys: [[a[6], [a[0], a[1], a[2]]], [a[7], [a[3], a[4], a[5]]]], d, two: true });
        break;
      }
      case 'ANIM_rotate': {
        const a = t.slice(1, 8).map(Number), d = t[8];
        top().xf.push({ type: 'R', axis: [a[0], a[1], a[2]], keys: [[a[5], a[3]], [a[6], a[4]]], d, two: true });
        break;
      }
      case 'ANIM_trans_begin': pend = { type: 'T', keys: [], d: t[1] }; break;
      case 'ANIM_trans_key': pend.keys.push([+t[1], [+t[2], +t[3], +t[4]]]); break;
      case 'ANIM_trans_end': top().xf.push(pend); pend = null; break;
      case 'ANIM_rotate_begin': pend = { type: 'R', axis: [+t[1], +t[2], +t[3]], keys: [], d: t[4] }; break;
      case 'ANIM_rotate_key': pend.keys.push([+t[1], +t[2]]); break;
      case 'ANIM_rotate_end': top().xf.push(pend); pend = null; break;
      case 'ANIM_keyframe_loop': if (pend) pend.loop = +t[1]; break;
      case 'ANIM_hide': case 'ANIM_show': top().vis.push({ show: c === 'ANIM_show', v1: +t[1], v2: +t[2], d: t[3] }); break;
      case 'TRIS': if (drawOn) top().tris.push({ off: +t[1], n: +t[2], cull }); break;
      default: break;
    }
  }
  return { vt, idx, root };
}

// ---------------------------------------------------------------- math
const cv = p => [-p[0], p[1], -p[2]];
function qAxis(ax, deg) {
  const l = Math.hypot(ax[0], ax[1], ax[2]) || 1, h = deg * Math.PI / 360, s = Math.sin(h) / l;
  return [ax[0] * s, ax[1] * s, ax[2] * s, Math.cos(h)];
}
// value of a transform at dataref value v (X-Plane: linear between keys, extrapolate outside)
function evalKeys(keys, v) {
  const n = keys.length;
  if (n === 1) return keys[0][1];
  let i = 0;
  if (v <= keys[0][0]) i = 0; else if (v >= keys[n - 1][0]) i = n - 2;
  else while (i < n - 2 && v > keys[i + 1][0]) i++;
  const [x0, y0] = keys[i], [x1, y1] = keys[i + 1];
  const f = x1 === x0 ? 0 : (v - x0) / (x1 - x0);
  return Array.isArray(y0) ? y0.map((a, k) => a + (y1[k] - a) * f) : y0 + (y1 - y0) * f;
}

// ---------------------------------------------------------------- build
function build() {
  const gltfPath = path.join(MODEL, 'x0_TU154M_2024_ext.gltf'), binPath = path.join(MODEL, 'x0_TU154M_2024_ext.bin');
  const xmlPath = path.join(MODEL, 'TU154M_2024_ext.xml');
  const j = JSON.parse(fs.readFileSync(gltfPath, 'utf8'));
  let bin = fs.readFileSync(binPath);
  let xml = fs.readFileSync(xmlPath, 'utf8');

  // ---- undo a previous run
  const M = j.asset.extras && j.asset.extras.t154_gse;
  if (M) {
    j.nodes.length = M.nodes; j.meshes.length = M.meshes; j.materials.length = M.materials; j.textures.length = M.textures;
    j.images.length = M.images; j.accessors.length = M.accessors; j.bufferViews.length = M.bufferViews; j.animations.length = M.animations;
    const rootN = j.nodes.find(n => n.name === 'TU154M_2024_ext');
    rootN.children = rootN.children.filter(c => c < M.nodes);
    bin = bin.subarray(0, M.bin);
    delete j.asset.extras.t154_gse;
  }
  xml = xml.replace(/\s*<!-- T154_GSE begin -->[\s\S]*?<!-- T154_GSE end -->/, '');
  const mark = { nodes: j.nodes.length, meshes: j.meshes.length, materials: j.materials.length, textures: j.textures.length,
    images: j.images.length, accessors: j.accessors.length, bufferViews: j.bufferViews.length, animations: j.animations.length, bin: bin.length };

  const chunks = [bin]; let binLen = bin.length;
  const pad4 = () => { const p = (4 - binLen % 4) % 4; if (p) { chunks.push(Buffer.alloc(p)); binLen += p; } };
  function addView(buf, target) {
    pad4();
    const bv = { buffer: 0, byteLength: buf.length, byteOffset: binLen };
    if (target) bv.target = target;
    chunks.push(buf); binLen += buf.length;
    j.bufferViews.push(bv);
    return j.bufferViews.length - 1;
  }
  function addAcc(arr, type, ctype, target, minmax) {
    const n = { SCALAR: 1, VEC2: 2, VEC3: 3, VEC4: 4 }[type];
    let buf;
    if (ctype === 5125) { buf = Buffer.alloc(arr.length * 4); arr.forEach((v, i) => buf.writeUInt32LE(v, i * 4)); }
    else { buf = Buffer.alloc(arr.length * 4); arr.forEach((v, i) => buf.writeFloatLE(v, i * 4)); }
    const a = { bufferView: addView(buf, target), componentType: ctype, count: arr.length / n, type };
    if (minmax) {
      const mn = Array(n).fill(Infinity), mx = Array(n).fill(-Infinity);
      for (let i = 0; i < arr.length; i++) { const k = i % n; if (arr[i] < mn[k]) mn[k] = arr[i]; if (arr[i] > mx[k]) mx[k] = arr[i]; }
      a.min = mn; a.max = mx;
    }
    j.accessors.push(a);
    return j.accessors.length - 1;
  }

  // ---- textures + materials (per source, cull / no_cull)
  const sampler = 0;
  function material(src, cull) {
    let img = j.images.findIndex((im, i) => i >= mark.images && im.uri === '../texture/' + src.gtex);
    if (img < 0) { j.images.push({ mimeType: 'image/png', name: src.gtex.replace('.png', ''), uri: '../texture/' + src.gtex }); img = j.images.length - 1; }
    let tex = j.textures.findIndex((t, i) => i >= mark.textures && t.source === img);
    if (tex < 0) { j.textures.push({ sampler, source: img }); tex = j.textures.length - 1; }
    const name = src.name + (cull ? '' : '_ds');
    let m = j.materials.findIndex((mm, i) => i >= mark.materials && mm.name === name);
    if (m >= 0) return m;
    const mat = { alphaMode: 'MASK', alphaCutoff: 0.5, doubleSided: !cull, emissiveFactor: [0, 0, 0], extras: {}, name,
      pbrMetallicRoughness: { baseColorFactor: [1, 1, 1, 1], baseColorTexture: { index: tex }, metallicFactor: 0, roughnessFactor: 0.6 } };
    if (!cull) mat.extensions = { ASOBO_material_flip_back_face: { enabled: true } };
    j.materials.push(mat);
    return j.materials.length - 1;
  }

  const anims = new Map();   // dataref -> {lo, hi, channels: [{node, path, keys:[[v, value]]}]}
  const visXml = [];
  let uid = 0, stats = { tris: 0, verts: 0, nodes: 0, frozen: new Set() };
  const newNode = (name, parent) => {
    const n = { name, extensions: { ASOBO_unique_id: { id: 'x0_' + name } } };
    j.nodes.push(n); const i = j.nodes.length - 1;
    (parent.children = parent.children || []).push(i);
    stats.nodes++;
    return i;
  };

  const flipWinding = [];
  for (const src of SRC) {
    const O = parseObj(path.join(XP, src.obj));
    // winding: majority vote of geometric (CCW) normal vs vertex normals, after the axis conversion
    let agree = 0, dis = 0;
    for (let k = 0; k + 2 < O.idx.length; k += 3) {
      const A = cv(O.vt[O.idx[k]]), B = cv(O.vt[O.idx[k + 1]]), C = cv(O.vt[O.idx[k + 2]]);
      const u = [B[0] - A[0], B[1] - A[1], B[2] - A[2]], w = [C[0] - A[0], C[1] - A[1], C[2] - A[2]];
      const g = [u[1] * w[2] - u[2] * w[1], u[2] * w[0] - u[0] * w[2], u[0] * w[1] - u[1] * w[0]];
      const nv = cv(O.vt[O.idx[k]].slice(3, 6));
      const d = g[0] * nv[0] + g[1] * nv[1] + g[2] * nv[2];
      if (d > 0) agree++; else if (d < 0) dis++;
    }
    const flip = dis > agree;
    flipWinding.push(`${src.name}: ${flip ? 'flip' : 'keep'} (${agree}/${dis})`);

    const rootN = j.nodes.find(n => n.name === 'TU154M_2024_ext');
    const slot = newNode(src.name, rootN);
    j.nodes[slot].translation = SLOT_T.slice();
    if (src.gate) { const vis = [{ show: false, v1: 1, v2: 1, d: src.gate }]; if (src.present) vis.push({ show: false, v1: -1, v2: 0.5, d: src.present }); visXml.push({ node: src.name, vis }); }

    const walk = (g, parentIdx, pname) => {
      let at = parentIdx;
      const gname = `${pname}_g${uid++}`;
      if (g !== O.root) {
        at = newNode(gname, j.nodes[parentIdx]);
        const live = g.vis.filter(v => LIVE.has(v.d));
        // frozen hide/show (dataref unavailable -> 0): evaluate now
        let staticHidden = false;
        for (const v of g.vis) if (!LIVE.has(v.d)) { stats.frozen.add(v.d); const inr = 0 >= v.v1 && 0 <= v.v2; if (inr) staticHidden = !v.show; }
        if (staticHidden && !live.length) return;   // permanently hidden: drop
        if (g.vis.length) visXml.push({ node: j.nodes[at].name, vis: g.vis, frozenHidden: staticHidden });
        for (const x of g.xf) {
          const n = newNode(`${gname}_x${uid++}`, j.nodes[at]);
          const nd = j.nodes[n];
          const keys = x.keys.length ? x.keys : [[0, x.type === 'T' ? [0, 0, 0] : 0]];
          const liveX = x.d !== 'none' && LIVE.has(x.d) && keys.length > 1;
          if (x.d !== 'none' && !LIVE.has(x.d)) stats.frozen.add(x.d);
          const at0 = evalKeys(keys, 0);
          if (!liveX) {
            if (x.type === 'T') { const p = cv(x.d === 'none' ? keys[0][1] : at0); if (p.some(v => v)) nd.translation = p; }
            else { const a = x.d === 'none' ? keys[0][1] : at0; if (a) nd.rotation = qAxis(cv(x.axis), a); }
          } else {
            let A = anims.get(x.d);
            if (!A) { A = { lo: Infinity, hi: -Infinity, ch: [] }; anims.set(x.d, A); }
            for (const k of keys) { A.lo = Math.min(A.lo, k[0]); A.hi = Math.max(A.hi, k[0]); }
            A.ch.push({ node: n, x });
            if (x.type === 'T') nd.translation = cv(at0); else nd.rotation = qAxis(cv(x.axis), at0);
          }
          at = n;
        }
      }
      // geometry of this group
      const byCull = new Map();
      for (const tr of g.tris) { const k = tr.cull ? 1 : 0; if (!byCull.has(k)) byCull.set(k, []); byCull.get(k).push(tr); }
      if (byCull.size) {
        const prims = [];
        for (const [cull, list] of byCull) {
          const remap = new Map(), pos = [], nor = [], uv = [], ind = [];
          for (const tr of list) for (let k = tr.off; k < tr.off + tr.n; k += 3) {
            const tri = [O.idx[k], O.idx[k + 1], O.idx[k + 2]];
            if (flip) tri.reverse();
            for (const vi of tri) {
              let r = remap.get(vi);
              if (r === undefined) {
                r = remap.size; remap.set(vi, r);
                const v = O.vt[vi];
                pos.push(-v[0], v[1], -v[2]); nor.push(-v[3], v[4], -v[5]); uv.push(v[6], 1 - v[7]);
              }
              ind.push(r);
            }
          }
          stats.tris += ind.length / 3; stats.verts += remap.size;
          prims.push({ attributes: { POSITION: addAcc(pos, 'VEC3', 5126, 34962, true), NORMAL: addAcc(nor, 'VEC3', 5126, 34962),
            TEXCOORD_0: addAcc(uv, 'VEC2', 5126, 34962) }, indices: addAcc(ind, 'SCALAR', 5125, 34963), material: material(src, !!cull) });
        }
        j.meshes.push({ name: `${gname}_mesh`, primitives: prims });
        const mn = newNode(`${gname}_m`, j.nodes[at]);
        j.nodes[mn].mesh = j.meshes.length - 1;
      }
      for (const k of g.kids) walk(k, at, gname);
    };
    walk(O.root, slot, src.name);
  }

  // ---- animations
  const FPS = 24, LEN = 100;
  const animXml = [];
  for (const [d, A] of anims) {
    if (!(A.hi > A.lo)) A.hi = A.lo + 1;
    const name = 'GSE_' + d.replace(/[^A-Za-z0-9_]/g, '_');
    const anim = { name, channels: [], samplers: [] };
    for (const ch of A.ch) {
      const x = ch.x;
      // sample points: every key + the dataref range ends (X-Plane extrapolates), rotations split to <= 45 deg segments
      let vs = new Set(x.keys.map(k => k[0]).concat([A.lo, A.hi]));
      vs = [...vs].filter(v => v >= A.lo && v <= A.hi).sort((a, b) => a - b);
      if (x.type === 'R') {
        const out = [vs[0]];
        for (let i = 1; i < vs.length; i++) {
          const a0 = evalKeys(x.keys, vs[i - 1]), a1 = evalKeys(x.keys, vs[i]);
          const n = Math.max(1, Math.ceil(Math.abs(a1 - a0) / 45));
          for (let s = 1; s <= n; s++) out.push(vs[i - 1] + (vs[i] - vs[i - 1]) * s / n);
        }
        vs = out;
      }
      const times = vs.map(v => (v - A.lo) / (A.hi - A.lo) * LEN / FPS);
      let vals = [];
      if (x.type === 'T') vs.forEach(v => vals.push(...cv(evalKeys(x.keys, v))));
      else {
        let prev = null;
        vs.forEach(v => {
          let q = qAxis(cv(x.axis), evalKeys(x.keys, v));
          if (prev && prev[0] * q[0] + prev[1] * q[1] + prev[2] * q[2] + prev[3] * q[3] < 0) q = q.map(c => -c);
          prev = q; vals.push(...q);
        });
      }
      const inA = addAcc(times, 'SCALAR', 5126, null, true);
      const outA = addAcc(vals, x.type === 'T' ? 'VEC3' : 'VEC4', 5126, null);
      anim.samplers.push({ input: inA, interpolation: 'LINEAR', output: outA });
      anim.channels.push({ sampler: anim.samplers.length - 1, target: { node: ch.node, path: x.type === 'T' ? 'translation' : 'rotation' } });
    }
    j.animations.push(anim);
    const span = A.hi - A.lo;
    animXml.push(`\t\t\t<!-- ${d}  [${A.lo}..${A.hi}] -> 0..${LEN} -->\n\t\t\t<UseTemplate Name="ASOBO_GT_Anim_Code">\n\t\t\t\t<ANIM_NAME>${name}</ANIM_NAME>\n` +
      `\t\t\t\t<ANIM_CODE>(L:${lvarOf(d)}) ${A.lo} - ${span} / ${LEN} * 0 max ${LEN} min</ANIM_CODE>\n\t\t\t\t<ANIM_LENGTH>${LEN}</ANIM_LENGTH>\n\t\t\t</UseTemplate>`);
  }

  // ---- visibility XML (converter style: 1 sp9; hide in range -> 0, show in range -> 1)
  const esc = s => s.replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;');
  const visC = [];
  for (const v of visXml) {
    let code = '1 sp9';
    for (const h of v.vis) {
      const src = LIVE.has(h.d) ? `(L:${lvarOf(h.d)})` : '0';
      code += ` ${src} sp8 l8 ${h.v1} >= l8 ${h.v2} <= and if{ ${h.show ? 1 : 0} sp9 }`;
    }
    code += ' l9';
    visC.push(`\t\t<Component ID="VIS_${v.node}" Node="${v.node}">\n\t\t\t<UseTemplate Name="ASOBO_GT_Visibility_Code">\n\t\t\t\t<VISIBILITY_CODE>${esc(code)}</VISIBILITY_CODE>\n\t\t\t</UseTemplate>\n\t\t</Component>`);
  }
  const block = `\n\t\t<!-- T154_GSE begin -->\n\t\t<!-- generated by tools/port_gse.js (xp154 ground*.obj / gpu_hobart.obj, default ground set) -->\n` +
    `\t\t<Component ID="T154_GSE_ANIMATIONS">\n${animXml.join('\n')}\n\t\t</Component>\n${visC.join('\n')}\n\t\t<!-- T154_GSE end -->`;
  const endB = xml.lastIndexOf('</Behaviors>');
  if (endB < 0) throw new Error('no </Behaviors> in ' + xmlPath);
  xml = xml.slice(0, endB).replace(/\s*$/, '') + block + '\n\t' + xml.slice(endB);

  pad4();
  const outBin = Buffer.concat(chunks);
  j.buffers[0].byteLength = outBin.length;
  j.asset.extras = Object.assign(j.asset.extras || {}, { t154_gse: mark });

  // ---- sanity
  for (const a of j.accessors) { const bv = j.bufferViews[a.bufferView]; if (bv.byteOffset + bv.byteLength > outBin.length) throw new Error('accessor out of bin'); }
  for (const n of j.nodes) for (const c of n.children || []) if (!j.nodes[c]) throw new Error('bad child ' + c);
  const ids = new Set(); for (const n of j.nodes) { const id = n.extensions && n.extensions.ASOBO_unique_id && n.extensions.ASOBO_unique_id.id; if (id) { if (ids.has(id)) throw new Error('dup id ' + id); ids.add(id); } }
  const open = (xml.match(/<Component\b/g) || []).length, close = (xml.match(/<\/Component>/g) || []).length;
  const self = (xml.match(/<Component\b[^>]*\/>/g) || []).length;
  if (open - self !== close) throw new Error(`xml Component balance ${open}-${self} vs ${close}`);

  console.log(`GSE: ${stats.nodes} nodes, ${stats.verts} verts, ${stats.tris} tris, ${anims.size} animations, ${visXml.length} visibility gates`);
  console.log('winding: ' + flipWinding.join('; '));
  console.log('animated by: ' + [...anims.keys()].join(', '));
  console.log('frozen at 0: ' + [...stats.frozen].join(', '));
  if (CHECK) { console.log('--check: nothing written'); return; }

  fs.writeFileSync(binPath, outBin);
  fs.writeFileSync(gltfPath, JSON.stringify(j));
  fs.writeFileSync(xmlPath, xml);
  for (const s of SRC) {
    const dst = path.join(TEXDIR, s.gtex);
    const srcF = path.join(XP, s.tex);
    if (!fs.existsSync(dst) || fs.statSync(dst).size !== fs.statSync(srcF).size) fs.copyFileSync(srcF, dst);
    fs.writeFileSync(dst + '.xml', '<BitmapConfiguration><BitmapSlot>MTL_BITMAP_DECAL0</BitmapSlot></BitmapConfiguration>');
  }
  console.log('written: ' + [gltfPath, binPath, xmlPath].map(p => path.basename(p)).join(', ') + ' + ' + SRC.map(s => s.gtex).join(', '));
}
build();
