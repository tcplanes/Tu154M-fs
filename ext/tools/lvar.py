"""Contract variable naming (CONTRACT.md 'Variable naming').

Uses HOST's reference implementation contract/lvar_name.py when it exists; otherwise the local copy below,
written from the CONTRACT.md text:
  tu154b2/custom/<rest>  -> T154_<rest>          ('/' -> '_')
  other non-sim/ <p>     -> T154X_<p>
  [idx]                  -> suffix _<idx>
  sim/custom/<rest>      -> treated as a custom (SASL/XTLua-created) dataref: T154X_sim_custom_<rest>
                            (not a real X-Plane dataref, so it cannot be a SimVar; see contract/requests_HOST.md)
  sim/*                  -> None (SimVar RPN from contract/sim_dref_map.json)
"""
import importlib.util
import os
import re

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
_HOST = os.path.join(ROOT, "contract", "lvar_name.py")
_impl = None


def _local(dref, idx=None):
    m = re.match(r"^(.*)\[(\d+)\]$", dref)
    if m:
        dref, idx = m[1], int(m[2])
    if dref.startswith("sim/") and not dref.startswith("sim/custom/"):
        return None
    if dref.startswith("tu154b2/custom/"):
        name = "T154_" + dref[len("tu154b2/custom/"):].replace("/", "_")
    else:
        name = "T154X_" + dref.replace("/", "_")
    if idx is not None:
        name += "_%d" % idx
    return name


def lvar(dref, idx=None):
    global _impl
    if _impl is None:
        _impl = _local
        if os.path.exists(_HOST):
            try:
                spec = importlib.util.spec_from_file_location("lvar_name", _HOST)
                mod = importlib.util.module_from_spec(spec)
                spec.loader.exec_module(mod)
                fn = getattr(mod, "lvar", None) or getattr(mod, "lvar_name", None)
                if fn:
                    def _impl(d, i=None, fn=fn):
                        m = re.match(r"^(.*)\[(\d+)\]$", d)
                        if m:
                            d, i = m[1], int(m[2])
                        r = fn(d, i) if i is not None else fn(d)
                        if r is None and d.startswith("sim/custom/"):
                            return _local(d, i)
                        return r
            except Exception as e:  # pragma: no cover
                print("WARN contract/lvar_name.py not usable:", e)
    return _impl(dref, idx)


if __name__ == "__main__":
    for d in ("tu154b2/custom/anim/lg/main_pos_left", "sim/custom/t154gnd/ladd1", "swanim/sim/custom/x",
              "sim/flightmodel2/gear/deploy_ratio[1]", "tu154b2/custom/lights/beacon_light_B[2]"):
        print(d, "->", lvar(d))
