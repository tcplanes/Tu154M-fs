"""CKPT: PL beige cockpit look, SDK-valid layout (coordinator 01/12: common\\texture_pl = "Unlisted file").

    python pl_look_tu.py [--src DIR]      (default src: ckpt\\work\\texture_pl, written by convert_tu.py)

Mechanism (SDK modular-simobject-merging "Merge Process For Liveries" + texture-xml-properties):
  * common\\texture.PL\\   = valid `texture[.TAG]` folder of the common SimObject. Every beige PNG gets its
    <name>.png.xml (BitmapSlot, required for SimObject textures - the missing XML is what made the builder leave the
    PNGs unlisted). The XML is copied from the same-named green texture in common\\texture (same usage/slot).
  * every PL twin livery (liveries\\TU154M\\*_PL) gets texture.interior\\texture.cfg with
        [fltsim]
        fallback.1=..\\..\\..\\..\\common\\texture.PL
    texture.interior is the SDK folder reserved for liveries overriding COMMON (interior) textures; its texture.cfg
    fallbacks come before the common texture folder, so same-named beige textures win, everything else stays green.
  One copy of the 262 MB beige set (not 11).
"""
import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
AC = os.path.join(ROOT, "project", "PackageSources", "SimObjects", "Airplanes", "TU154M_2024")
GREEN = os.path.join(AC, "common", "texture")
PL = os.path.join(AC, "common", "texture.PL")
LIVS = os.path.join(AC, "liveries", "tu154")
SRC = os.path.join(ROOT, "ckpt", "work", "texture_pl")
CFG = "[fltsim]\r\nfallback.1=..\\..\\..\\..\\common\\texture.PL\r\n"


def main():
    src = sys.argv[sys.argv.index("--src") + 1] if "--src" in sys.argv else SRC
    os.makedirs(PL, exist_ok=True)
    n, missing = 0, []
    for f in sorted(os.listdir(src)):
        if not f.lower().endswith(".png"):
            continue
        xml = os.path.join(GREEN, f + ".xml")
        if not os.path.exists(os.path.join(GREEN, f)) or not os.path.exists(xml):
            missing.append(f)            # not referenced by the interior model -> would be unlisted, skip
            continue
        shutil.copyfile(os.path.join(src, f), os.path.join(PL, f))
        shutil.copyfile(xml, os.path.join(PL, f + ".xml"))
        n += 1
    stale = [f for f in os.listdir(PL) if not f.endswith(".xml") and not os.path.exists(os.path.join(src, f))]
    for f in stale:
        os.remove(os.path.join(PL, f))
        if os.path.exists(os.path.join(PL, f + ".xml")):
            os.remove(os.path.join(PL, f + ".xml"))
    livs = []
    for d in sorted(os.listdir(LIVS)):
        if d.endswith("_PL") and os.path.isdir(os.path.join(LIVS, d)):
            t = os.path.join(LIVS, d, "texture.interior")
            os.makedirs(t, exist_ok=True)
            with open(os.path.join(t, "texture.cfg"), "w", encoding="utf-8", newline="") as fo:
                fo.write(CFG)
            livs.append(d)
    print("texture.PL: %d textures (+xml), skipped (no green counterpart) %s, stale removed %s; texture.interior/"
          "texture.cfg in %d PL liveries: %s" % (n, missing, stale, len(livs), livs))


if __name__ == "__main__":
    main()
