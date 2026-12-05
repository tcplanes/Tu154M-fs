"""Dump every 'P key value' of xp154 tu154.acf into ext/work/acf_all.json (pure python)."""
import json, os, sys
ACF = r"C:\Program Files (x86)\Steam\steamapps\common\X-Plane 12\Aircraft$1Tu154M\tu154.acf"
d = {}
for l in open(ACF, encoding="latin-1"):
    if l.startswith("P "):
        k, _, v = l[2:].rstrip("\n").partition(" ")
        d[k] = v
out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "work", "acf_all.json")
json.dump(d, open(out, "w"), indent=0, sort_keys=True)
print(len(d), "keys ->", out)
