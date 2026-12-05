"""CKPT inventory: every manipulator / animation dataref / screen of the xp154 cockpit (UNS-1 state, show_gns 4).

    python inventory.py            (Blender's python or any CPython 3.10+)

Writes
  ckpt/work/inventory.json         manipulators (one per ATTR_manip_* line that draws/owns at least one visible TRIS),
                                   anim ops, screens, dropped geometry
  contract/ckpt_drefs.csv          every dataref / command the cockpit reads (anim, visibility, light level) or writes
                                   (manipulators), with r/w, range, L:var and the OBJ lines -> HOST exports them
Source (read-only): X-Plane 12/Aircraft$1Tu154M.
"""
import csv
import json
import os
import sys
from collections import OrderedDict, defaultdict

HERE = os.path.dirname(os.path.abspath(__file__))
CK = os.path.abspath(os.path.join(HERE, "..", ".."))          # ...\Tu154M_MSFS\ckpt
ROOT = os.path.dirname(CK)                                     # ...\Tu154M_MSFS
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(CK, "tools", "obj2blend"))
sys.path.insert(0, os.path.join(ROOT, "contract"))
import xpbake  # noqa: E402
from cockpit_set import COCKPIT_SLOTS, DROPPED_SLOTS  # noqa: E402
from lvar_name import lvar, lcmd  # noqa: E402

ACF_DIR = r"C:\Program Files (x86)\Steam\steamapps\common\X-Plane 12\Aircraft$1Tu154M"
WORK = os.path.join(CK, "work")


def f(x):
    try:
        return float(x)
    except Exception:
        return None


def norm_manip(ty, a, tip, extra):
    """Normalised manipulator dict (X-Plane OBJ8 argument order)."""
    m = {"type": ty, "cursor": a[0] if a else "", "tooltip": tip, "wheel": (extra or {}).get("wheel")}
    g = lambda i: a[i] if len(a) > i else None
    if ty == "command":
        m.update(cmd=g(1))
    elif ty == "command_axis":
        m.update(dx=f(g(1)), dy=f(g(2)), dz=f(g(3)), cmd=g(4), cmd2=g(5))
    elif ty in ("command_knob", "command_switch_up_down", "command_switch_left_right"):
        m.update(cmd=g(1), cmd2=g(2))
    elif ty in ("command_knob2", "command_switch_up_down2", "command_switch_left_right2"):
        m.update(cmd=g(1))
    elif ty == "push":
        m.update(v_down=f(g(1)), v_up=f(g(2)), dref=g(3))
    elif ty == "radio":
        m.update(v_down=f(g(1)), dref=g(2))
    elif ty == "toggle":
        m.update(v_on=f(g(1)), v_off=f(g(2)), dref=g(3))
    elif ty in ("delta", "wrap"):
        m.update(v_down=f(g(1)), v_hold=f(g(2)), vmin=f(g(3)), vmax=f(g(4)), dref=g(5))
    elif ty in ("axis_knob", "axis_switch_up_down", "axis_switch_left_right"):
        m.update(vmin=f(g(1)), vmax=f(g(2)), d_click=f(g(3)), d_hold=f(g(4)), dref=g(5))
    elif ty == "drag_axis":
        m.update(dx=f(g(1)), dy=f(g(2)), dz=f(g(3)), v1=f(g(4)), v2=f(g(5)), dref=g(6))
    elif ty == "drag_axis_pix":
        m.update(pix=f(g(1)), step=f(g(2)), exp=f(g(3)), v1=f(g(4)), v2=f(g(5)), dref=g(6))
    elif ty == "drag_xy":
        m.update(dx=f(g(1)), dy=f(g(2)), v1x=f(g(3)), v2x=f(g(4)), v1y=f(g(5)), v2y=f(g(6)), dref=g(7), dref2=g(8))
    elif ty == "drag_rotate":
        m.update(pivot=[f(g(1)), f(g(2)), f(g(3))], axis=[f(g(4)), f(g(5)), f(g(6))], a1=f(g(7)), a2=f(g(8)),
                 lift=f(g(9)), v1=f(g(10)), v2=f(g(11)), lv1=f(g(12)), lv2=f(g(13)), dref=g(14), dref2=g(15))
    elif ty == "device":
        m.update(device=g(1))
    return m


def main():
    os.makedirs(WORK, exist_ok=True)
    manips, anims, screens, dropped_report, objs = [], [], [], {}, OrderedDict()
    reads = defaultdict(lambda: {"min": None, "max": None, "used": set(), "src": []})
    writes = defaultdict(lambda: {"min": None, "max": None, "used": set(), "src": [], "mode": set()})

    def rng(d, *vals):
        for v in vals:
            if v is None:
                continue
            d["min"] = v if d["min"] is None else min(d["min"], v)
            d["max"] = v if d["max"] is None else max(d["max"], v)

    for slot in sorted(COCKPIT_SLOTS):
        rel = COCKPIT_SLOTS[slot]
        path = os.path.join(ACF_DIR, rel)
        stem = os.path.splitext(os.path.basename(rel))[0]
        xo, rep = xpbake.parse_baked(path)
        objs[stem] = {"slot": slot, "file": rel, "tris": xo.tri_count, "batches": len(xo.batches),
                      "dropped_batches": rep["dropped_batches"], "dropped_tris": rep["dropped_tris"],
                      "const_ops": rep["const_ops"], "texture": xo.texture, "texture_lit": xo.texture_lit}
        # ---- animations / visibility read
        used_ops = set()
        for b in xo.batches:
            used_ops.update(b.chain)
            ll = b.state.get("light_level")
            if ll and ll[2]:
                r = reads[ll[2]]
                rng(r, ll[0], ll[1])
                r["used"].add("light")
                r["src"].append("%s:%d" % (stem, b.line))
        for L in xo.lights:
            used_ops.update(L.chain)
        for op in xo.ops:
            if op.dref is None or op.id not in used_ops or op.kind == "nop":
                continue
            r = reads[op.dref]
            rng(r, *[k[0] for k in op.keys])
            r["used"].add("anim" if op.kind in ("trans", "rot") else "vis")
            r["src"].append("%s:%d" % (stem, op.line))
            anims.append({"obj": stem, "line": op.line, "kind": op.kind, "dref": op.dref,
                          "keys": [[k[0], k[1]] for k in op.keys], "loop": op.loop})
        # ---- manipulators: one row per ATTR_manip_* line with >= 1 surviving TRIS
        by_line = OrderedDict()
        for b in xo.batches:
            st = b.state
            if st.get("manip") and st.get("manip_line"):
                e = by_line.setdefault(st["manip_line"], {"state": st, "tris": [], "draw": set(), "chains": set()})
                e["tris"].append([b.line, b.count // 3])
                e["draw"].add(bool(st["draw"]))
                e["chains"].add(b.chain)
            if st.get("cockpit"):
                screens.append({"obj": stem, "line": b.line, "tris": b.count // 3, "cockpit": st["cockpit"],
                                "manip": st["manip"][0] if st.get("manip") else None})
        for ln, e in by_line.items():
            ty, args, tip = e["state"]["manip"][:3]
            extra = e["state"]["manip"][3] if len(e["state"]["manip"]) > 3 else None
            m = norm_manip(ty, args, tip, extra)
            row = {"id": "%s_L%d" % (stem, ln), "obj": stem, "line": ln, "slot": slot, "tris": e["tris"],
                   "draw_disabled": not any(e["draw"]), "animated": any(len(c) for c in e["chains"]), "manip": m}
            manips.append(row)
            src = "%s:%d" % (stem, ln)
            for k in ("dref", "dref2"):
                d = m.get(k)
                if d and d != "none":
                    w = writes[d]
                    if ty == "toggle":
                        rng(w, m["v_on"], m["v_off"])
                    elif ty == "push":
                        rng(w, m["v_down"], m["v_up"])
                    elif ty == "radio":
                        rng(w, m["v_down"])
                    elif ty in ("delta", "wrap", "axis_knob"):
                        rng(w, m["vmin"], m["vmax"])
                    elif ty in ("drag_axis", "drag_axis_pix"):
                        rng(w, m["v1"], m["v2"])
                    elif ty == "drag_xy":
                        rng(w, *((m["v1x"], m["v2x"]) if k == "dref" else (m["v1y"], m["v2y"])))
                    elif ty == "drag_rotate":
                        rng(w, *((m["v1"], m["v2"]) if k == "dref" else (m["lv1"], m["lv2"])))
                    w["used"].add("manip:" + ty)
                    w["src"].append(src)
            for k in ("cmd", "cmd2"):
                c = m.get(k)
                if c:
                    w = writes["CMD:" + c]
                    w["used"].add("manip:" + ty)
                    w["src"].append(src)
                    w["mode"].add("hold" if ty == "command" else "once")
            if ty == "device":
                w = writes["DEV:" + m["device"]]
                w["used"].add("manip:device")
                w["src"].append(src)
        dropped_report[stem] = rep["dropped_tris"]
        print("%-36s slot %2d tris %6d manips %4d dropped tris %5d const ops %4d" % (
            stem, slot, xo.tri_count, len(by_line), rep["dropped_tris"], rep["const_ops"]))

    inv = {"source": ACF_DIR, "consts": xpbake.CONSTS, "objects": objs, "dropped_slots": DROPPED_SLOTS,
           "manips": manips, "anims": anims, "screens": screens}
    with open(os.path.join(WORK, "inventory.json"), "w", encoding="utf-8") as fo:
        json.dump(inv, fo, indent=0)

    # ---- contract/ckpt_drefs.csv
    rows = []
    names = sorted(set(reads) | set(writes))
    for n in names:
        if n.startswith("CMD:"):
            c = n[4:]
            w = writes[n]
            rows.append({"name": c, "kind": "cmd", "idx": "", "lvar": lcmd(c), "rw": "w", "min": "", "max": "",
                         "cmd_mode": "hold" if "hold" in w["mode"] else "once", "used_by": "|".join(sorted(w["used"])),
                         "n": len(w["src"]), "src": " ".join(w["src"][:12])})
            continue
        if n.startswith("DEV:"):
            w = writes[n]
            rows.append({"name": n[4:], "kind": "device", "idx": "", "lvar": "", "rw": "w", "min": "", "max": "",
                         "cmd_mode": "", "used_by": "manip:device (screen click, see ckpt_screen_clicks.md)",
                         "n": len(w["src"]), "src": " ".join(w["src"][:12])})
            continue
        r, w = reads.get(n), writes.get(n)
        base, idx = n, ""
        if n.endswith("]") and "[" in n:
            base, idx = n[:n.rindex("[")], n[n.rindex("[") + 1:-1]
        lv = lvar(n)
        rw = ("r" if r else "") + ("w" if w else "")
        lo = min(x for x in [(r or {}).get("min"), (w or {}).get("min")] if x is not None) if (r and r["min"] is not None) or (w and w["min"] is not None) else ""
        hi = max(x for x in [(r or {}).get("max"), (w or {}).get("max")] if x is not None) if (r and r["max"] is not None) or (w and w["max"] is not None) else ""
        used = sorted(((r or {}).get("used") or set()) | ((w or {}).get("used") or set()))
        src = ((r or {}).get("src") or []) + ((w or {}).get("src") or [])
        rows.append({"name": base, "kind": "sim" if lv is None else "dref", "idx": idx, "lvar": lv or "", "rw": rw,
                     "min": "%g" % lo if lo != "" else "", "max": "%g" % hi if hi != "" else "", "cmd_mode": "",
                     "used_by": "|".join(used), "n": len(src), "src": " ".join(src[:12])})
    cpath = os.path.join(ROOT, "contract", "ckpt_drefs.csv")
    with open(cpath, "w", newline="", encoding="utf-8") as fo:
        wr = csv.DictWriter(fo, fieldnames=["name", "kind", "idx", "lvar", "rw", "min", "max", "cmd_mode", "used_by",
                                            "n", "src"])
        wr.writeheader()
        wr.writerows(rows)
    kinds = defaultdict(int)
    for r in rows:
        kinds[r["kind"]] += 1
    tot = sum(len(m["tris"]) for m in manips)
    print("manipulators %d (TRIS runs %d), anim ops %d, screens %d, drefs rows %d %s -> %s" % (
        len(manips), tot, len(anims), len(screens), len(rows), dict(kinds), cpath))


if __name__ == "__main__":
    main()
