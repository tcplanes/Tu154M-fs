import sys, os, collections
sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "obj2blend"))
import xpobj
M = r"C:\Program Files (x86)\Steam\steamapps\common\X-Plane 12\Aircraft$1Tu154M"
from cockpit_set import COCKPIT
vis = collections.Counter(); anim = collections.Counter()
for f in COCKPIT:
    o = xpobj.parse(os.path.join(M, f))
    for op in o.ops:
        if op.dref is None: continue
        (vis if op.kind in ("show","hide") else anim)[op.dref] += 1
for d, n in sorted(vis.items(), key=lambda x: -x[1]):
    print("VIS", n, d)
