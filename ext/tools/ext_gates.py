"""EXT offline package gates for TU154M_2024 (pure python + numpy-free):

    python ext\\tools\\ext_gates.py

G1 forbidden file types in the SimObject folder (only SDK file types; wasm only in common\\wasm)
G2 exterior glTF texture references resolve in common\\texture, each with its .png.xml
G3 model XML: parses, every glTF animation of the exterior is driven by the XML, no XML animation missing in the glTF,
   LOD files exist
G4 liveries: 11 xp154 liveries + 11 [PL cockpit] twins, each with livery.cfg, thumbnails, texture.exterior overrides that
   exist in the glTF texture set + .xml, twins byte-identical to their base, names unique, contract\\ext_liveries.csv rows
G5 SimObject cfg set complete (common\\config, model.cfg, texture.cfg, flt, preset aircraft.cfg) + model.cfg targets exist
G6 contract\\ext_drefs.csv covers every dataref the exterior XML reads (L:T154 / T154X names) - no unmapped dataref
Prints "EXT GATES PASS" when all pass.
"""
import csv
import glob
import hashlib
import json
import os
import re
import sys
import xml.etree.ElementTree as ET

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
SIMOBJ = os.path.join(ROOT, "project", "PackageSources", "SimObjects", "Airplanes", "TU154M_2024")
COMMON = os.path.join(SIMOBJ, "common")
OK_EXT = {".cfg", ".flt", ".xml", ".gltf", ".bin", ".png", ".dds", ".ktx2", ".wav", ".loc", ".pc", ".bnk", ".wasm",
          ".ttf", ".otf", ".jpg"}
results = []


def gate(name, ok, detail=""):
    results.append((name, ok, detail))
    print("%-4s %s %s" % ("PASS" if ok else "FAIL", name, detail))


def md5(p):
    h = hashlib.md5()
    with open(p, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def main():
    # G1 ---------------------------------------------------------------------------------------------------
    bad = []
    for dp, dn, fn in os.walk(SIMOBJ):
        for f in fn:
            e = os.path.splitext(f)[1].lower()
            rel = os.path.relpath(os.path.join(dp, f), SIMOBJ)
            if e not in OK_EXT or (e == ".wasm" and not rel.lower().startswith(os.path.join("common", "wasm"))):
                bad.append(rel)
    gate("G1 file types", not bad, "%d forbidden %s" % (len(bad), bad[:8]))
    # G2 ---------------------------------------------------------------------------------------------------
    mdir, tdir = os.path.join(COMMON, "model"), os.path.join(COMMON, "texture")
    lods = sorted(glob.glob(os.path.join(mdir, "x*_TU154M_2024_ext.gltf")))
    images, anims0 = set(), set()
    missing = []
    for p in lods:
        g = json.load(open(p, encoding="utf-8"))
        for im in g.get("images", []):
            u = os.path.basename(im.get("uri", ""))
            images.add(u)
            if not os.path.exists(os.path.join(tdir, u)):
                missing.append(u)
            elif not os.path.exists(os.path.join(tdir, u + ".xml")):
                missing.append(u + ".xml")
        if os.path.basename(p).startswith("x0_"):
            anims0 = {a["name"] for a in g.get("animations", [])}
    gate("G2 exterior textures", bool(lods) and not missing,
         "%d LODs, %d images, missing %s" % (len(lods), len(images), sorted(set(missing))[:8]))
    # G3 ---------------------------------------------------------------------------------------------------
    xp = os.path.join(mdir, "TU154M_2024_ext.xml")
    try:
        root = ET.parse(xp).getroot()
        txt = open(xp, encoding="utf-8").read()
        xml_anims = set(re.findall(r"<ANIM_NAME>([^<]+)</ANIM_NAME>", txt)) | set(re.findall(r'<Animation name="([^"]+)"', txt))
        lod_files = re.findall(r'<LOD[^>]*ModelFile="([^"]+)"', txt)
        notdriven = sorted(anims0 - xml_anims)
        orphan = sorted(a for a in xml_anims - anims0)
        lod_ok = all(os.path.exists(os.path.join(mdir, f)) for f in lod_files) and len(lod_files) == len(lods)
        gate("G3 model XML", not notdriven and not orphan and lod_ok,
             "%d glTF anims, %d XML anims, not driven %s, orphan %s, LODs in XML %d" % (
                 len(anims0), len(xml_anims), notdriven[:5], orphan[:5], len(lod_files)))
    except ET.ParseError as e:
        gate("G3 model XML", False, "parse error %s" % e)
        txt = ""
    # G4 ---------------------------------------------------------------------------------------------------
    sys.path.insert(0, HERE)
    import gen_simobject as G
    livs = G.liveries()
    errs = []
    names = [L["name"] for L in livs]
    if len(set(names)) != len(names):
        errs.append("duplicate names")
    if len(livs) != 22 or sum(L["look"] for L in livs) != 11:
        errs.append("expected 11 + 11 PL twins, got %d" % len(livs))
    for L in livs:
        d = os.path.join(SIMOBJ, "liveries", G.COMPANY, L["dst"])
        if not os.path.exists(os.path.join(d, "livery.cfg")):
            errs.append(L["dst"] + " livery.cfg")
        for t in ("thumbnail.png", "thumbnail_button.png", "thumbnail_side.png"):
            if not os.path.exists(os.path.join(d, "thumbnail", t)):
                errs.append(L["dst"] + " " + t)
        te = os.path.join(d, G.LIV_TEX)
        pngs = [f for f in os.listdir(te) if f.endswith(".png")] if os.path.isdir(te) else []
        if not pngs:
            errs.append(L["dst"] + " no overrides")
        for f in pngs:
            if f not in images:
                errs.append("%s %s not a glTF texture" % (L["dst"], f))
            if not os.path.exists(os.path.join(te, f + ".xml")):
                errs.append("%s %s.xml" % (L["dst"], f))
        if L["look"]:
            tc = os.path.join(d, "texture.interior", "texture.cfg")
            if not os.path.exists(tc) or "texture_pl" not in open(tc, encoding="utf-8").read():
                errs.append(L["dst"] + " texture.interior/texture.cfg -> common/texture_pl missing")
            elif not os.path.isdir(os.path.join(COMMON, "texture_pl")):
                errs.append("common/texture_pl missing (CKPT)")
            base = os.path.join(SIMOBJ, "liveries", G.COMPANY, L["tex_from"], G.LIV_TEX)
            for f in pngs:
                if md5(os.path.join(te, f)) != md5(os.path.join(base, f)):
                    errs.append(L["dst"] + " differs from base " + f)
    rows = list(csv.DictReader(open(os.path.join(ROOT, "contract", "ext_liveries.csv"), encoding="utf-8")))
    if {r["msfs_livery_folder"] for r in rows} != {L["dst"] for L in livs}:
        errs.append("contract/ext_liveries.csv out of date")
    if not all(r["T154_cockpit_look"] == ("1" if r["livery_name"].endswith(G.PL_SUFFIX) else "0") for r in rows):
        errs.append("cockpit_look column mismatch")
    gate("G4 liveries", not errs, "%d liveries, %d errors %s" % (len(livs), len(errs), errs[:6]))
    # G5 ---------------------------------------------------------------------------------------------------
    need = [os.path.join(COMMON, "config", f) for f in ("aircraft.cfg", "flight_model.cfg", "engines.cfg", "systems.cfg",
                                                        "cameras.cfg", "cockpit.cfg", "gameplay.cfg", "flight_performance.cfg")]
    need += [os.path.join(COMMON, "model", "model.cfg"), os.path.join(COMMON, "texture", "texture.cfg"),
             os.path.join(COMMON, "flt", "apron.flt"), os.path.join(COMMON, "flt", "hangar.flt"),
             os.path.join(SIMOBJ, "presets", G.COMPANY, G.PRESET, "config", "aircraft.cfg")]
    miss = [os.path.relpath(p, SIMOBJ) for p in need if not os.path.exists(p)]
    mc = open(os.path.join(COMMON, "model", "model.cfg"), encoding="utf-8").read()
    targets = re.findall(r"^\s*(normal|interior)\s*=\s*(\S+)", mc, re.M)
    warn = [t for k, t in targets if not os.path.exists(os.path.join(mdir, t))]
    gate("G5 cfg set", not miss and not [t for k, t in targets if k == "normal" and t in warn],
         "missing %s; model.cfg %s%s" % (miss, targets, (" (not yet present: %s)" % warn) if warn else ""))
    # G6 ---------------------------------------------------------------------------------------------------
    used = set(re.findall(r"\(L:(T154X?_[A-Za-z0-9_]+)", txt))
    pub = set()
    for r in csv.DictReader(open(os.path.join(ROOT, "contract", "ext_drefs.csv"), encoding="utf-8")):
        for k in ("msfs_var", "lvar"):
            if r.get(k):
                pub.update(re.findall(r"L:(T154X?_[A-Za-z0-9_]+)", r[k]))
    unp = sorted(used - pub)
    gate("G6 dref contract", not unp, "%d L:vars read by the XML, unpublished %s" % (len(used), unp[:8]))
    bad = [n for n, ok, _ in results if not ok]
    print("EXT GATES", "PASS" if not bad else "FAIL %s" % bad)
    return 0 if not bad else 1


if __name__ == "__main__":
    sys.exit(main())
