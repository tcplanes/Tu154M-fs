"""Offline validator for MSFS 2024 .cfg files against the SDK documentation (section + parameter names).

    python cfgcheck.py <cfg or folder> [...]        -> prints unknown sections/keys, missing required keys
    python cfgcheck.py --dump flight_model.cfg      -> list documented sections/params

The index is built from C:\\MSFS 2024 SDK\\Documentation\\public\\retail\\content-configuration\\cfg-files\\<name>\\index.md
(section headings '### [SECTION]' and parameter table rows '| `param` | ... | Yes/No |').
"""
import glob
import os
import re
import sys

DOC = r"C:\MSFS 2024 SDK\Documentation\public\retail\content-configuration\cfg-files"


def strip(s):
    s = re.sub(r"<[^>]*>", "", s)
    return re.sub(r"\{\{[^}]*\}\}", "", s)


def norm_sec(s):
    s = s.strip().upper()
    s = re.sub(r"\.\*?N\*?(?=\.|$)", ".#", s)
    s = re.sub(r"\.\d+", ".#", s)
    s = re.sub(r"(?<=[A-Z_])\d+$", "#", s)
    return s


def norm_key(k):
    k = k.strip().lower().replace("*", "")
    k = re.sub(r"\.(n|i|\d+)(?=\.|$)", ".#", k)
    return k


_IDX = {}
# hash-map sub-parameters documented as rows of their section (lightdef.N = Name:..#Type:..) - not keys of their own
SUBKEYS = {"name", "properties", "type", "index", "localposition", "localrotation", "effectfile", "potentiometerindex",
           "node", "emmesh", "emmeshmaterialname", "wearandteargroup"}
_OBS = None


def obsolete():
    """lower-case parameter names on the SDK 'obsolete parameters' page (accepted, reported as a note)."""
    global _OBS
    if _OBS is None:
        p = os.path.join(DOC, "cfg-files-obsolete-parameters", "index.md")
        txt = open(p, encoding="utf-8").read() if os.path.exists(p) else ""
        _OBS = {k.lower() for k in re.findall(r"`([A-Za-z_][A-Za-z0-9_.]*)`", txt)}
    return _OBS


def index(cfgname):
    if cfgname in _IDX:
        return _IDX[cfgname]
    path = os.path.join(DOC, cfgname, "index.md")
    secs = {}
    if not os.path.exists(path):
        _IDX[cfgname] = None
        return None
    sec = None
    for raw in open(path, encoding="utf-8"):
        l = strip(raw).rstrip()
        m = re.match(r"^#{2,4}\s*\[([^\]]+)\]", l)
        if m:
            sec = norm_sec(m[1])
            secs.setdefault(sec, {})
            if re.search(r"[A-Z_]N$", sec):          # [VCockpitN] -> also [VCOCKPIT#]
                secs[sec[:-1] + "#"] = secs[sec]
            continue
        m = re.match(r"^\|\s*`([^`]+)`\s*\|", l)
        if m and sec is not None:
            cells = [c.strip() for c in l.strip().strip("|").split("|")]
            req = cells[-1].lower() == "yes"
            typ = cells[-2].split(":")[0].strip().lower() if len(cells) >= 4 else ""
            for k in re.split(r"\s*/\s*|\s*,\s*", m[1]):
                secs[sec][norm_key(k)] = req
                _TYPES.setdefault(cfgname, {}).setdefault(sec, {})[norm_key(k)] = typ
    _IDX[cfgname] = secs
    return secs


_TYPES = {}
BOOL_OK = {"0", "1", "true", "false"}                       # SDK Bool spelling: TRUE/FALSE or 1/0
NOT_SDK = {"yes", "no", "on", "off", "y", "n"}             # never an SDK value (sim test 2: "can't parse value Yes")
NUM = re.compile(r"^[+-]?(\d+\.?\d*|\.\d+)([eE][+-]?\d+)?$")
INT = re.compile(r"^[+-]?\d+$")


def bad_value(typ, v):
    """None if v fits the documented type, else the reason. Only single-token values are typed."""
    v = v.strip().strip('"')
    if v.lower() in NOT_SDK:
        return "value %r is not an SDK spelling (Bool = TRUE/FALSE/1/0, Integer = number)" % v
    if not v or "," in v or " " in v:
        return None
    if typ.startswith("bool") and v.lower() not in BOOL_OK:
        return "Bool value %r (use TRUE/FALSE or 1/0)" % v
    if typ.startswith("integer") and not INT.match(v):
        return "Integer value %r" % v
    if typ.startswith("float") and not NUM.match(v):
        return "Float value %r" % v
    return None


def parse_vals(path):
    """[(section, key, value, line)] for the value checks"""
    out, sec = [], None
    for ln, raw in enumerate(open(path, encoding="utf-8-sig", errors="replace"), 1):
        l = raw.split(";", 1)[0].split("//", 1)[0].strip()
        m = re.match(r"^\[([^\]]+)\]", l)
        if m:
            sec = m[1].strip()
        elif "=" in l and sec is not None:
            k, v = l.split("=", 1)
            out.append((sec, k.strip(), v.strip(), ln))
    return out


def parse_cfg(path):
    secs, sec = {}, None
    for ln, raw in enumerate(open(path, encoding="utf-8-sig", errors="replace"), 1):
        l = raw.split(";", 1)[0].split("//", 1)[0].strip()
        if not l:
            continue
        m = re.match(r"^\[([^\]]+)\]", l)
        if m:
            sec = m[1].strip()
            secs.setdefault(sec, [])
            continue
        if "=" in l and sec is not None:
            k = l.split("=", 1)[0].strip()
            secs[sec].append((k, ln))
    return secs


def check(path, quiet=False):
    name = os.path.basename(path)
    idx = index(name)
    if idx is None:
        return 0, ["%s: no SDK doc for %s (skipped)" % (path, name)]
    msgs = []
    warns = set()
    errs = 0
    cfg = parse_cfg(path)
    for sec, keys in cfg.items():
        ns = norm_sec(sec)
        cand = idx.get(ns)
        if cand is None:
            # sections like [FLTSIM.0] vs doc [FLTSIM.#]
            alt = [s for s in idx if re.sub(r"#", r"\\d+", re.escape(s).replace("\\#", "#")) and
                   re.fullmatch(re.escape(s).replace("\\#", r"\d+|#|N"), ns)]
            cand = idx.get(alt[0]) if alt else None
        if cand is None:
            msgs.append("%s: [%s] unknown section" % (name, sec))
            errs += 1
            continue
        for k, ln in keys:
            nk = norm_key(k)
            if nk not in cand and not any(re.fullmatch(re.escape(c).replace("\\#", r"\d+|#"), nk) for c in cand):
                if nk in obsolete():
                    warns.add(k)
                    continue
                msgs.append("%s:%d [%s] %s unknown key" % (name, ln, sec, k))
                errs += 1
        have = {norm_key(k) for k, _ in keys}
        for ck, req in cand.items():
            if req and ck not in have and "#" not in ck and not (any("#" in c for c in cand) and ck in SUBKEYS):
                msgs.append("%s: [%s] required key %s missing (doc says Yes)" % (name, sec, ck))
    types = _TYPES.get(name, {})
    for sec, k, v, ln in parse_vals(path):
        ns, nk = norm_sec(sec), norm_key(k)
        tsec = types.get(ns)
        if tsec is None:
            alt = [s for s in types if re.fullmatch(re.escape(s).replace("\\#", r"\d+|#|N"), ns)]
            tsec = types.get(alt[0], {}) if alt else {}
        typ = tsec.get(nk)
        if typ is None:
            typ = next((t for c, t in tsec.items() if re.fullmatch(re.escape(c).replace("\\#", r"\d+|#"), nk)), "")
        why = bad_value(typ, v)
        if why:
            msgs.append("%s:%d [%s] %s: %s" % (name, ln, sec, k, why))
            errs += 1
    if warns:
        msgs.append("%s: note: keys from the SDK obsolete-parameters page (still used by SDK examples): %s"
                    % (name, ", ".join(sorted(warns))))
    return errs, msgs


def main(argv):
    if argv and argv[0] == "--dump":
        idx = index(argv[1])
        for s, ks in idx.items():
            print("[%s]" % s)
            for k, r in ks.items():
                print("   %s%s" % (k, "  (required)" if r else ""))
        return 0
    files = []
    for a in argv:
        files += sorted(glob.glob(os.path.join(a, "**", "*.cfg"), recursive=True)) if os.path.isdir(a) else [a]
    total = 0
    for f in files:
        e, msgs = check(f)
        total += e
        for m in msgs:
            print(m)
        print("%s %s: %d unknown" % ("OK  " if e == 0 else "BAD ", f, e))
    print("CFGCHECK", "PASS" if total == 0 else "FAIL (%d)" % total)
    return 0 if total == 0 else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
