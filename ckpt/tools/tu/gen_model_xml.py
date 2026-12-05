"""CKPT: interior model XML (anim / visibility / emissive from obj2blend behaviors.py + every click spot as MouseRect).

    python gen_model_xml.py        (any CPython 3.10+, Blender's python is fine)

Inputs : ckpt/work/TU154M_2024_interior.xpanim.json (convert_tu.py), contract/lvar_name.py,
         contract/sim_dref_map.json (HOST, optional) + tools/tu/sim_fallback.json
Outputs: project/.../TU154M_2024/common/model/TU154M_2024_interior.xml
         ckpt/work/clicks.json   (node -> manip lines, kind, lvars, events) for the gates / matrix
Variable contract (CONTRACT.md): dataref d -> L:lvar(d); command c -> L:T154C_c (hold: 1 press / 0 release,
once: +1 pending count); sim dataref written by a click -> L:T154W_<clean> (HOST requests R1) except throttles
(K:THROTTLEn_SET).
"""
import json
import os
import re
import sys
from xml.sax.saxutils import escape

HERE = os.path.dirname(os.path.abspath(__file__))
CK = os.path.abspath(os.path.join(HERE, "..", ".."))
ROOT = os.path.dirname(CK)
sys.path.insert(0, os.path.join(CK, "tools", "obj2blend"))
sys.path.insert(0, os.path.join(ROOT, "contract"))
import behaviors  # noqa: E402
from lvar_name import lvar, lcmd  # noqa: E402

GROUP = "TU154M_2024_interior"
AC = os.path.join(ROOT, "project", "PackageSources", "SimObjects", "Airplanes", "TU154M_2024", "common")
MODEL_DIR = os.path.join(AC, "model")
SIDECAR = os.path.join(CK, "work", GROUP + ".xpanim.json")
DRAG_K = 1.0            # global drag sensitivity multiplier (sim-tunable; 1 = XP axis length at ~0.6 m screen width)
SCREEN_W_M = 0.6        # metres of cockpit seen across the screen at the pilot eye (60 deg FOV, ~0.5 m distance)
ACC = "T154CK_DRAG_ACC"  # scratch accumulator for command_axis drags (CKPT local, not exported)
DEFAULT_LIT = "sim/cockpit2/switches/panel_brightness_ratio[0]"
LEFTOVER_OBJS = ("cockpit_shtorki", "cockpit_glass", "cockpit_windows_RUS")
# old xtlua iPad (X-Plane: ATTR_cockpit panel quads WITHOUT manipulator, Plane Maker click regions). HOST H15 maps
# L:T154_TOUCH_IPAD_OLD_* over panel_rects R1_IPAD_OLD (x 2048, y 0, w 1028, h 732, y up) -> PM_PANEL.click. The quads
# cover panel px x 2057..3070, y 50..657 (y up), so (M:X, M:Y) of the quad are rescaled into R1 here:
#   X_R = (9 + X*1013)/1028      Y_R(down) = (75 + Y*607)/732
IPAD_OLD = {"lines": (24531, 24537), "src": "tu154_cockpit.obj",
            "x": "(M:X) 1013 * 9 + 1028 /", "y": "(M:Y) 607 * 75 + 732 /"}
TOUCH_AREAS = {"tu154b2/efb_land": "EFB_LAND", "tu154b2/efb_port": "EFB_PORT", "tu154b2/efb_paper": "PAPER"}


def L(v):
    return "(L:%s, number)" % v


def W(v):
    return "(>L:%s, number)" % v


def n(x):
    s = ("%.6f" % float(x)).rstrip("0").rstrip(".")
    return s if s not in ("", "-0") else "0"


def wvar(dref):
    """L:var a click writes for dataref dref."""
    v = lvar(dref)
    if v is None:                          # sim/* dataref: HOST request R1
        v = "T154W_" + re.sub(r"[^A-Za-z0-9_]", "_", re.sub(r"\[(\d+)\]$", r"_\1", dref.strip()))
    return v


def rvar_code(dref, dmap):
    """RPN reading the current value of a dataref (X-Plane units)."""
    e, i = behaviors.lookup(dmap, dref)
    if e is not None:
        c, _ = behaviors.code_for(dmap, dref)
        return c
    return L(wvar(dref))


def load_dmap(sc):
    """dataref -> {"code": RPN} for every dataref the sidecar reads; custom = L:var, sim = HOST map / fallback."""
    maps = []
    for p in (os.path.join(HERE, "sim_fallback.json"), os.path.join(ROOT, "contract", "sim_dref_map.json")):
        if os.path.exists(p):
            maps.append(p)
    dmap = behaviors.load_map(maps) if maps else {}
    names = set(sc["frame_map"])
    for v in sc["visibility"]:
        names.update(r[1] for r in v["rules"] if r[1])
    for l in sc.get("light_levels", []):
        if l.get("light_level") and l["light_level"][2]:
            names.add(l["light_level"][2])
    unresolved = []
    for d in sorted(names):
        if d in dmap:
            continue
        e, _ = behaviors.lookup(dmap, d)
        if e is not None:
            continue
        lv = lvar(d)
        if lv is not None:
            dmap[d] = {"code": L(lv)}
        else:
            dmap[d] = {"code": L(wvar(d))}     # sim dataref without SimVar: HOST mirrors it into L:T154W_*
            unresolved.append(d)
    # X-Plane: a cockpit-object _LIT texture without ATTR_light_level follows the default panel brightness
    # (panel_brightness_ratio[0]; xp154 drives it as the main cockpit flood, cockpit_lights.lua)
    dmap["_default_lit"] = {"code": L(wvar(DEFAULT_LIT))}
    if DEFAULT_LIT not in unresolved:
        unresolved.append(DEFAULT_LIT)
    return dmap, unresolved


CURSORS = {"button": "Hand", "hand": "Hand", "arrow": "Hand", "up": "UpArrow", "down": "DownArrow",
           "left": "LeftArrow", "right": "RightArrow", "up_down": "Hand", "left_right": "Hand",
           "four_arrows": "Grab", "rotate_small": "TurnRight", "rotate_medium": "TurnRight",
           "rotate_large": "TurnRight", "rotate_small_left": "TurnLeft", "rotate_medium_left": "TurnLeft",
           "rotate_large_left": "TurnLeft", "rotate_small_right": "TurnRight", "rotate_medium_right": "TurnRight",
           "rotate_large_right": "TurnRight"}


def tooltip(m, target):
    t = (m.get("tooltip") or "").replace("_", " ").strip()
    if t:
        return t
    t = target.split("/")
    return " ".join(t[-2:]).replace("_", " ") if t else ""


def axis_screen(dx, dy, dz):
    """XP object-space drag axis -> ('X'|'Y', sign) on screen (mouse right = +X, mouse up = +Y; RelativeY grows
    downwards). XP: -Z = forward (away from the pilot = mouse up), +Y = up, +X = right."""
    dx, dy, dz = dx or 0.0, dy or 0.0, dz or 0.0
    if abs(dx) > max(abs(dy), abs(dz)):
        return "X", (1 if dx > 0 else -1)
    if abs(dy) >= abs(dz):
        return "Y", (1 if dy > 0 else -1)
    return "Y", (1 if dz < 0 else -1)


def drag_term(axis, sgn, gain):
    """RPN: value increment from one drag event. RelativeY grows downwards -> mouse up = -RelY."""
    if axis == "X":
        return "(M:RelativeX) %s *" % n(sgn * gain)
    return "(M:RelativeY) %s *" % n(-sgn * gain)


def clamp_store(cur, inc, lo, hi, var, integer=False):
    r = " near" if integer else ""
    return "%s %s +%s %s max %s min %s" % (cur, inc, r, n(min(lo, hi)), n(max(lo, hi)), W(var))


def throttle_index(dref):
    m = re.match(r"sim/cockpit2/engine/actuators/throttle_ratio\[(\d+)\]$", dref or "")
    return int(m.group(1)) + 1 if m else None


def resolve(m, dmap):
    """-> dict(kind, cursor, events{LeftSingle..}, lvars, target, notes)"""
    ty = m["type"]
    a = m["args"]
    g = lambda i: a[i] if len(a) > i else None
    f = lambda i: float(a[i]) if len(a) > i else 0.0
    cur = CURSORS.get(g(0) or "", "Hand")
    ev, lv, notes, target, kind = {}, [], "", "", ty
    wheel = m.get("wheel")
    if ty == "toggle":
        on, off, d = f(1), f(2), g(3)
        v = wvar(d)
        rc = rvar_code(d, dmap)
        ev["LeftSingle"] = "%s %s == if{ %s } els{ %s } %s" % (rc, n(on), n(off), n(on), W(v))
        lv, target = [v], d
    elif ty == "push":
        dn, up, d = f(1), f(2), g(3)
        v = wvar(d)
        ev["LeftSingle"] = "%s %s" % (n(dn), W(v))
        ev["LeftRelease"] = "%s %s" % (n(up), W(v))
        lv, target = [v], d
    elif ty == "radio":
        dn, d = f(1), g(2)
        v = wvar(d)
        ev["LeftSingle"] = "%s %s" % (n(dn), W(v))
        lv, target = [v], d
    elif ty in ("delta", "wrap"):
        dn, hold, lo, hi, d = f(1), f(2), f(3), f(4), g(5)
        v = wvar(d)
        rc = rvar_code(d, dmap)
        w = abs(wheel) if wheel else abs(dn)
        if ty == "delta":
            ev["LeftSingle"] = clamp_store(rc, n(dn), lo, hi, v)
            ev["WheelUp"] = clamp_store(rc, n(w), lo, hi, v)
            ev["WheelDown"] = clamp_store(rc, n(-w), lo, hi, v)
        else:
            rng = hi - lo
            def wrap(inc):
                return ("%s %s + sp0 l0 %s > if{ l0 %s - sp0 } l0 %s < if{ l0 %s + sp0 } l0 %s" % (
                    rc, inc, n(hi), n(rng), n(lo), n(rng), W(v)))
            ev["LeftSingle"] = wrap(n(dn))
            ev["WheelUp"] = wrap(n(w))
            ev["WheelDown"] = wrap(n(-w))
        if hold:
            notes = "XP adds %s per second while held: MSFS click adds the first step only (wheel for more)" % n(hold)
        lv, target = [v], d
    elif ty in ("axis_knob", "axis_switch_up_down", "axis_switch_left_right"):
        lo, hi, step, hold, d = f(1), f(2), f(3), f(4), g(5)
        v = wvar(d)
        rc = rvar_code(d, dmap)
        step = step or (hi - lo) / 10.0
        integer = abs(step - round(step)) < 1e-9 and abs(lo - round(lo)) < 1e-9
        w = abs(wheel) if wheel else abs(step)
        ev["LeftSingle"] = clamp_store(rc, n(-step), lo, hi, v, integer)
        ev["RightSingle"] = clamp_store(rc, n(step), lo, hi, v, integer)
        ev["WheelUp"] = clamp_store(rc, n(w), lo, hi, v, integer)
        ev["WheelDown"] = clamp_store(rc, n(-w), lo, hi, v, integer)
        lv, target, cur = [v], d, "TurnRight"
        notes = "left click -step, right click +step, wheel +-%s" % n(w)
    elif ty == "drag_axis":
        dx, dy, dz, v1, v2, d = f(1), f(2), f(3), f(4), f(5), g(6)
        ln = (dx * dx + dy * dy + dz * dz) ** 0.5
        span = v2 - v1
        axis, sgn = axis_screen(dx, dy, dz)
        gain = DRAG_K * span / max(0.04, min(1.0, ln / SCREEN_W_M))
        ti = throttle_index(d)
        cur = "Grab"
        if ti:
            rd = "(A:GENERAL ENG THROTTLE LEVER POSITION:%d, percent over 100)" % ti
            ev["LeftDrag"] = "%s %s + 0 max 1 min 16383 * (>K:THROTTLE%d_SET)" % (rd, drag_term(axis, sgn, gain), ti)
            ev["WheelUp"] = "(>K:THROTTLE%d_INCR)" % ti
            ev["WheelDown"] = "(>K:THROTTLE%d_DECR)" % ti
            lv, target, kind = ["K:THROTTLE%d_SET" % ti], d, "throttle_native"
        else:
            v = wvar(d)
            rc = rvar_code(d, dmap)
            ws = abs(wheel) if wheel else abs(span) / 20.0
            integer = ws >= 1 and abs(ws - round(ws)) < 1e-9
            ev["LeftDrag"] = clamp_store(rc, drag_term(axis, sgn, gain), v1, v2, v)
            # wheel up = towards v2 when the screen axis points up/right
            ev["WheelUp"] = clamp_store(rc, n(ws if span > 0 else -ws), v1, v2, v, integer)
            ev["WheelDown"] = clamp_store(rc, n(-ws if span > 0 else ws), v1, v2, v, integer)
            if integer:
                ev["LeftRelease"] = "%s near %s" % (rc, W(v))
            lv, target = [v], d
        notes = "drag %s axis (XP axis %.3f m, gain %s/screen)" % (axis, ln, n(gain))
    elif ty == "drag_xy":
        d1, d2 = g(7), g(8)
        if (d1 or "").startswith("sim/cockpit2/controls/yoke"):
            ev["LeftDrag"] = ("(A:YOKE X POSITION, position) (M:RelativeX) 2 * + -1 max 1 min 16383 * (>K:AXIS_AILERONS_SET) "
                              "(A:YOKE Y POSITION, position) (M:RelativeY) 2 * + -1 max 1 min 16383 * (>K:AXIS_ELEVATOR_SET)")
            lv, target, kind, cur = ["K:AXIS_AILERONS_SET", "K:AXIS_ELEVATOR_SET"], d1, "yoke_native", "Grab"
            notes = "yoke drag = native axis events (hardware controls normally drive it)"
        else:
            v1x, v2x, v1y, v2y = f(3), f(4), f(5), f(6)
            va, vb = wvar(d1), wvar(d2)
            ev["LeftDrag"] = "%s %s" % (clamp_store(rvar_code(d1, dmap), "(M:RelativeX) %s *" % n(v2x - v1x), v1x, v2x, va),
                                        clamp_store(rvar_code(d2, dmap), "(M:RelativeY) %s *" % n(-(v2y - v1y)), v1y, v2y, vb))
            lv, target, cur = [va, vb], d1, "Grab"
    elif ty == "drag_rotate":
        a1, a2, v1, v2, d = f(7), f(8), f(10), f(11), g(14)
        v = wvar(d)
        rc = rvar_code(d, dmap)
        span = v2 - v1
        integer = abs(span - round(span)) < 1e-9
        ws = 1.0 if integer and abs(span) >= 2 else abs(span) / 20.0
        ev["LeftDrag"] = clamp_store(rc, "(M:RelativeX) %s *" % n(DRAG_K * span * 2), v1, v2, v)
        ev["WheelUp"] = clamp_store(rc, n(ws), v1, v2, v, integer)
        ev["WheelDown"] = clamp_store(rc, n(-ws), v1, v2, v, integer)
        if integer:
            ev["LeftRelease"] = "%s near %s" % (rc, W(v))
        lv, target, cur = [v], d, "TurnRight"
        notes = "XP rotary drag %s..%s deg -> value %s..%s: horizontal drag + wheel" % (n(a1), n(a2), n(v1), n(v2))
    elif ty == "command":
        c = g(1)
        v = lcmd(c)
        ev["LeftSingle"] = "1 %s" % W(v)
        ev["LeftRelease"] = "0 %s" % W(v)
        ev["Leave"] = "0 %s" % W(v)
        lv, target = [v], c
    elif ty in ("command_knob", "command_knob2"):
        c1, c2 = g(1), g(2)
        v1 = lcmd(c1)
        v2 = lcmd(c2) if c2 else None
        once = lambda v: "%s 1 + %s" % (L(v), W(v))
        ev["RightSingle"] = once(v1)
        ev["WheelUp"] = once(v1)
        if v2:
            ev["LeftSingle"] = once(v2)
            ev["WheelDown"] = once(v2)
        lv, target, cur = [x for x in (v1, v2) if x], c1, "TurnRight"
        notes = "once commands: right click / wheel up = %s, left click / wheel down = %s" % (c1, c2)
    elif ty in ("command_switch_up_down", "command_switch_left_right"):
        c1, c2 = g(1), g(2)
        v1, v2 = lcmd(c1), lcmd(c2)
        once = lambda v: "%s 1 + %s" % (L(v), W(v))
        ev["LeftSingle"], ev["RightSingle"], ev["WheelUp"], ev["WheelDown"] = once(v1), once(v2), once(v1), once(v2)
        lv, target = [v1, v2], c1
    elif ty == "command_axis":
        dx, dy, dz, c1, c2 = f(1), f(2), f(3), g(4), g(5)
        v1, v2 = lcmd(c1), lcmd(c2)
        axis, sgn = axis_screen(dx, dy, dz)
        once = lambda v: "%s 1 + %s" % (L(v), W(v))
        ev["LeftSingle"] = "0 %s" % W(ACC)
        ev["LeftDrag"] = ("%s %s + sp0 l0 0.05 > if{ %s 0 sp0 } l0 -0.05 < if{ %s 0 sp0 } l0 %s" % (
            L(ACC), drag_term(axis, sgn, 1.0), once(v1), once(v2), W(ACC)))
        ev["WheelUp"], ev["WheelDown"] = once(v1), once(v2)
        lv, target = [v1, v2], c1
        notes = "drag fires one command per 5 %% of the screen; wheel = one command"
    elif ty == "device":
        target = g(1)
        area = TOUCH_AREAS.get(target)
        if area:
            b = "T154_TOUCH_" + area
            xy = "(M:X) %s (M:Y) %s" % (W(b + "_X"), W(b + "_Y"))
            ev["LeftSingle"] = "%s %s 1 + %s 1 %s" % (xy, L(b + "_CNT"), W(b + "_CNT"), W(b + "_HELD"))
            ev["LeftDrag"] = xy
            ev["WheelUp"] = "%s %s 1 + %s" % (xy, L(b + "_WUP"), W(b + "_WUP"))
            ev["WheelDown"] = "%s %s 1 + %s" % (xy, L(b + "_WDN"), W(b + "_WDN"))
            ev["LeftRelease"] = "0 %s" % W(b + "_HELD")
            lv, kind, cur = [b + s for s in ("_X", "_Y", "_CNT", "_HELD", "_WUP", "_WDN")], "touch", "Hand"
            notes = "screen touch area %s (contract/ckpt_screen_clicks.md, AVI)" % area
        else:
            kind = "unsupported"
            notes = "device %s has no touch area" % target
    else:
        kind = "unsupported"
        notes = "manip type not mapped: " + ty
    return {"kind": kind, "cursor": cur, "events": ev, "lvars": lv, "target": target, "notes": notes,
            "tooltip": tooltip(m, target or "")}


def mouse_rect_xml(node, r):
    ev = r["events"]
    if not ev:
        return None
    flags = list(ev)
    if "LeftDrag" in ev and "LeftSingle" not in ev:
        flags.insert(0, "LeftSingle")
    body = []
    for k in ("LeftSingle", "RightSingle", "WheelUp", "WheelDown", "LeftDrag"):
        if k in ev:
            body.append("(M:Event) '%s' scmi 0 == if{ %s quit }" % (k, ev[k]))
    rel = [k for k in ("LeftRelease", "Leave") if k in ev]
    if rel:
        if "LeftRelease" in ev and "Leave" not in ev:
            flags.append("Leave")
        code = ev.get("LeftRelease") or ev.get("Leave")
        body.append("(M:Event) 'LeftRelease' scmi 0 == (M:Event) 'Leave' scmi 0 == or if{ %s quit }" % code)
    flags = "+".join(dict.fromkeys(flags))
    code = escape(" ".join(body))
    tip = escape(r["tooltip"])
    cur = r["cursor"]
    return ("\t\t<Component ID=\"CLICK_{n}\" Node=\"{n}\">\n\t\t\t<MouseRect>\n"
            "\t\t\t\t<IMCursorsInstances><IMDefault><Cursor>{c}</Cursor></IMDefault><IMDrag><Cursor>{c}</Cursor></IMDrag></IMCursorsInstances>\n"
            "\t\t\t\t<IMMouseFlagsInstances><IMDefault>{f}</IMDefault><IMDrag>{f}</IMDrag></IMMouseFlagsInstances>\n"
            "\t\t\t\t<IMTooltipsInstances><IMDefault><TooltipID>{t}</TooltipID></IMDefault></IMTooltipsInstances>\n"
            "\t\t\t\t<CallbackCode><IMCodeInstances><IMDefault>{b}</IMDefault><IMDrag>{b}</IMDrag></IMCodeInstances></CallbackCode>\n"
            "\t\t\t</MouseRect>\n\t\t</Component>").format(n=node, c=cur, f=flags, t=tip, b=code)


def main():
    sc = json.load(open(SIDECAR, encoding="utf-8"))
    dmap, unresolved = load_dmap(sc)
    clicks, parts = {}, []
    for e in sc["manips"]:
        node = behaviors._strip_lod(e["node"])
        ty, args, tip = e["manip"][:3]
        extra = e["manip"][3] if len(e["manip"]) > 3 else {}
        m = {"type": ty, "args": args, "tooltip": tip, "wheel": (extra or {}).get("wheel")}
        r = resolve(m, dmap)
        src = os.path.splitext(e["src"])[0]
        if (ty == "command_axis" and src in LEFTOVER_OBJS and "sim/lights/landing_lights_on" in args):
            r = dict(r, events={}, kind="excluded",
                     notes="XP leftover: command_axis landing lights on whole %s geometry (windows / sun shades / gauge "
                           "glass); not bound in MSFS (would make every window a landing-light drag zone)" % src)
        x = mouse_rect_xml(node, r)
        if x:
            parts.append(x)
        clicks[node] = {"src": os.path.splitext(e["src"])[0], "manip_lines": e["manip_lines"], "type": ty,
                        "kind": r["kind"], "lvars": r["lvars"], "target": r["target"], "events": sorted(r["events"]),
                        "cursor": r["cursor"], "tooltip": r["tooltip"], "notes": r["notes"], "mouserect": bool(x)}
    # IPAD_OLD touch area (no X-Plane manipulator: panel click -> HOST H15)
    b = "T154_TOUCH_IPAD_OLD"
    xy = "%s %s %s %s" % (IPAD_OLD["x"], W(b + "_X"), IPAD_OLD["y"], W(b + "_Y"))
    ev = {"LeftSingle": "%s %s 1 + %s 1 %s" % (xy, L(b + "_CNT"), W(b + "_CNT"), W(b + "_HELD")), "LeftDrag": xy,
          "WheelUp": "%s %s 1 + %s" % (xy, L(b + "_WUP"), W(b + "_WUP")),
          "WheelDown": "%s %s 1 + %s" % (xy, L(b + "_WDN"), W(b + "_WDN")), "LeftRelease": "0 %s" % W(b + "_HELD")}
    for e in sc.get("meshes", []):
        if e["src"] == IPAD_OLD["src"] and set(e["lines"]) & set(IPAD_OLD["lines"]):
            node = behaviors._strip_lod(e["node"])
            r = {"kind": "touch", "cursor": "Hand", "events": ev, "tooltip": "iPad (old tablet)",
                 "lvars": [b + x for x in ("_X", "_Y", "_CNT", "_HELD", "_WUP", "_WDN")], "target": "IPAD_OLD",
                 "notes": "screen touch area IPAD_OLD (ckpt_screen_clicks.md, HOST H15 -> PM_PANEL.click)"}
            parts.append(mouse_rect_xml(node, r))
            clicks[node] = {"src": "tu154_cockpit", "manip_lines": [], "type": "panel_touch", "kind": "touch",
                            "lvars": r["lvars"], "target": "IPAD_OLD", "events": sorted(ev), "cursor": "Hand",
                            "tooltip": r["tooltip"], "notes": r["notes"], "mouserect": True}
    # drop emissive components on invisible / non-emissive meshes: keep only meshes whose material has a LIT
    keep_ll = [l for l in sc.get("light_levels", []) if l.get("material") not in ("TU154_INVISIBLE",)]
    sc2 = dict(sc, light_levels=keep_ll)
    files = sorted(f for f in os.listdir(MODEL_DIR) if re.match(r"x\d+_%s\.gltf$" % GROUP, f))
    extra = "\n".join(parts)
    xml, missing = behaviors.build_xml([sc2], dmap, files, None, extra,
                                       comment="generated by ckpt/tools/tu/gen_model_xml.py (obj2blend behaviors + CKPT clicks)")
    xml = xml.replace("tu154m-2024/", "tu154m-2024/")
    out = os.path.join(MODEL_DIR, GROUP + ".xml")
    with open(out, "w", encoding="utf-8") as fo:
        fo.write(xml)
    json.dump({"clicks": clicks, "unresolved_sim": unresolved, "missing": sorted(missing)},
              open(os.path.join(CK, "work", "clicks.json"), "w", encoding="utf-8"), indent=0)
    kinds = {}
    for c in clicks.values():
        kinds[c["kind"]] = kinds.get(c["kind"], 0) + 1
    print("model xml %s: %d MouseRects, click kinds %s, sim drefs via T154W: %s, unmapped %s" % (
        out, len(parts), kinds, unresolved, sorted(missing)))


if __name__ == "__main__":
    main()
