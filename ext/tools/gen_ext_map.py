"""Exterior dataref map + contract table (pure python).

    python gen_ext_map.py     -> ext/tools/ext_dataref_map.json  (dataref -> MSFS RPN in X-Plane units, read by behaviors.py)
                                 contract/ext_drefs.csv          (every dataref the exterior model reads: HOST exports them)

Custom datarefs (tu154b2/custom/*, sim/custom/*, swanim/*) read the contract L:var (lvar.py). The main moving parts
also carry a FALLBACK on stock SimVars used while the host WASM is not publishing yet:
    (L:T154_HOST_READY) if{ (L:<var>) } els{ <fallback> }
HOST sets L:T154_HOST_READY = 1 once its dataref bus publishes (requested in contract/requests_HOST.md).
Real X-Plane datarefs (sim/...) use our default RPN below; contract/sim_dref_map.json (owner HOST) overrides them
when present (merged by gen_simobject.py / convert job: HOST entries win).
"""
import csv
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "obj2blend"))
import lvar  # noqa: E402
import xpobj  # noqa: E402

tu154 = r"C:\Program Files (x86)\Steam\steamapps\common\X-Plane 12\Aircraft$1Tu154M"
EXT_FILES = ["engines", "fuselage", "plackards", "wings", "gears", "lamps", "lites", "aux_stuff", "antenna",
             "outside_misc", "Cockpit_glass_out", "glass_outside_doors", "cabin_glass_out", "aux_stuff_1", "snow_on_fuse"]
# acf _obj_hide_dataref of the converted slots (none today) are added automatically from the job
READY = "(L:T154_HOST_READY)"

G = "(A:GEAR %s POSITION, percent over 100)"
CPC = "(A:CONTACT POINT COMPRESSION:%d, percent over 100)"
BLINK = "(E:SIMULATION TIME, seconds) 1.2 %% %s <"

# --- real X-Plane datarefs -> default SimVar RPN (X-Plane units) ---------------------------------------------
SIM = {
    "sim/aircraft/parts/acf_gear_deploy[3]": (G % "CENTER", "XP gear 3 (nose-bay door helper) follows the nose gear"),
    "sim/aircraft/parts/acf_gear_deploy[4]": (G % "CENTER", "XP gear 4 follows the nose gear"),
    "sim/aircraft/parts/acf_gear_deploy[5]": (G % "LEFT", "XP gear 5 follows the left main"),
    "sim/aircraft/parts/acf_gear_deploy[6]": (G % "RIGHT", "XP gear 6 follows the right main"),
    "sim/cockpit2/controls/elevator_trim": ("(A:ELEVATOR TRIM PCT, percent over 100)", "stab ratio -1..1 (SASL writes it); verify sign"),
    "sim/cockpit2/switches/navigation_lights_on": ("(A:LIGHT NAV ON, bool)", "nav lights"),
    "sim/cockpit2/switches/spot_light_on": ("(A:LIGHT RECOGNITION ON, bool)", "nose-side in-flight signal lights (SASL writes spot_light_on)"),
    "sim/cockpit2/switches/landing_lights_switch[4]": ("(A:LIGHT LANDING:1, bool)", "FPP-7 landing light left (wing root)"),
    "sim/cockpit2/switches/landing_lights_switch[5]": ("(A:LIGHT LANDING:1, bool)", "FPP-7 landing light right"),
    "sim/cockpit2/switches/landing_lights_switch[6]": ("(A:LIGHT TAXI:1, bool)", "nose-gear taxi light"),
    "sim/cockpit2/switches/landing_lights_switch[7]": ("(A:LIGHT TAXI:1, bool)", "nose-gear taxi light"),
    "sim/cockpit2/switches/landing_lights_switch[8]": ("(A:LIGHT TAXI:2, bool)", "nose-gear turn-off light"),
    "sim/cockpit2/switches/landing_lights_switch[9]": ("(A:LIGHT TAXI:2, bool)", "nose-gear turn-off light"),
    "sim/flightmodel/controls/wing1l_fla1def": ("(A:TRAILING EDGE FLAPS LEFT PERCENT, percent over 100) 45 *", "inner flap deg 0..45"),
    "sim/flightmodel/controls/wing1r_fla1def": ("(A:TRAILING EDGE FLAPS RIGHT PERCENT, percent over 100) 45 *", "inner flap deg"),
    "sim/flightmodel/controls/wing2l_fla2def": ("(A:TRAILING EDGE FLAPS LEFT PERCENT, percent over 100) 40 *", "outer flap deg (acf flap2 0/13/25/32/40)"),
    "sim/flightmodel/controls/wing2r_fla2def": ("(A:TRAILING EDGE FLAPS RIGHT PERCENT, percent over 100) 40 *", "outer flap deg"),
    "sim/flightmodel/controls/wing2l_spo1def": ("(A:SPOILERS LEFT POSITION, percent over 100) #VMAX# *", "outer spoiler section deg"),
    "sim/flightmodel/controls/wing2l_spo2def": ("(A:SPOILERS LEFT POSITION, percent over 100) #VMAX# *", "outer spoiler section deg"),
    "sim/flightmodel/controls/wing2r_spo1def": ("(A:SPOILERS RIGHT POSITION, percent over 100) #VMAX# *", "outer spoiler section deg"),
    "sim/flightmodel/controls/wing2r_spo2def": ("(A:SPOILERS RIGHT POSITION, percent over 100) #VMAX# *", "outer spoiler section deg"),
    "sim/flightmodel/controls/wing3l_ail1def": ("(A:AILERON LEFT DEFLECTION, degrees)", "aileron deg, XP + = TE down; verify sign"),
    "sim/flightmodel/controls/wing3r_ail1def": ("(A:AILERON RIGHT DEFLECTION, degrees) -1 *", "aileron deg, XP + = TE down; verify sign"),
    "sim/flightmodel/engine/ENGN_N1_[0]": ("(A:TURB ENG N1:1, percent)", "fan blur bands engine 1"),
    "sim/flightmodel/engine/ENGN_N1_[2]": ("(A:TURB ENG N1:3, percent)", "fan blur bands engine 3"),
    "sim/flightmodel2/controls/slat1_deploy_ratio": ("(A:LEADING EDGE FLAPS LEFT PERCENT, percent over 100)", "slats 0..1"),
    "sim/flightmodel2/engines/engine_rotation_angle_deg[0]": (
        "(E:SIMULATION TIME, seconds) sp0 l0 (O:XMLVAR_T154_FanT0) - 0 max 0.1 min (A:TURB ENG N1:1, percent) * 36 * "
        "(O:XMLVAR_T154_FanA0) + 360 % (>O:XMLVAR_T154_FanA0) l0 (>O:XMLVAR_T154_FanT0) (O:XMLVAR_T154_FanA0)", "fan angle (integrated)"),
    "sim/flightmodel2/engines/engine_rotation_angle_deg[2]": (
        "(E:SIMULATION TIME, seconds) sp0 l0 (O:XMLVAR_T154_FanT2) - 0 max 0.1 min (A:TURB ENG N1:3, percent) * 36 * "
        "(O:XMLVAR_T154_FanA2) + 360 % (>O:XMLVAR_T154_FanA2) l0 (>O:XMLVAR_T154_FanT2) (O:XMLVAR_T154_FanA2)", "fan angle (integrated)"),
    "sim/flightmodel2/gear/tire_rotation_angle_deg[0]": ("(A:WHEEL ROTATION ANGLE:0, degrees) 360 + 360 %", "nose wheels"),
    "sim/flightmodel2/gear/tire_rotation_angle_deg[1]": ("(A:WHEEL ROTATION ANGLE:1, degrees) 360 + 360 %", "left bogie wheels"),
    "sim/flightmodel2/gear/tire_rotation_angle_deg[2]": ("(A:WHEEL ROTATION ANGLE:2, degrees) 360 + 360 %", "right bogie wheels"),
    "sim/graphics/animation/windsock_phi": ("0", "windsock on the ground equipment (static in MSFS)"),
    "sim/graphics/animation/windsock_psi": ("0", "windsock"),
    "sim/graphics/animation/windsock_the": ("0", "windsock"),
}
WRAP = {"sim/flightmodel2/engines/engine_rotation_angle_deg[0]", "sim/flightmodel2/engines/engine_rotation_angle_deg[2]",
        "sim/flightmodel2/gear/tire_rotation_angle_deg[0]", "sim/flightmodel2/gear/tire_rotation_angle_deg[1]",
        "sim/flightmodel2/gear/tire_rotation_angle_deg[2]"}


def main_pos(side, idx):
    return ("%s sp0 l0 0.999 < if{ l0 } els{ %s -4.5 * 1 - }" % (G % side, CPC % idx))


# --- custom datarefs: use, fallback RPN (X-Plane units) ------------------------------------------------------------
CUSTOM = {
    "tu154b2/custom/anim/lg/front_pos": ("nose gear extension 0..1 (ext_anim.lua)", G % "CENTER"),
    "tu154b2/custom/anim/lg/front_defl": ("nose strut compression x10 (ext_anim.lua)", CPC % 0 + " 3.9 *"),
    "tu154b2/custom/anim/lg/front_turn": ("nose wheel steer deg (ext_anim.lua)", "(A:GEAR STEER ANGLE:0, degrees)"),
    "tu154b2/custom/anim/lg/main_pos_left": ("left main: 0..1 extension, <= -1 strut compression (ext_anim.lua)", main_pos("LEFT", 1)),
    "tu154b2/custom/anim/lg/main_pos_right": ("right main: 0..1 extension, <= -1 compression", main_pos("RIGHT", 2)),
    "tu154b2/custom/anim/lg/main_rot_left": ("left bogie pitch deg: -11 retracted/airborne, ~0 on ground (eagle claw)",
                                             "%s 0.9 < %s 0.02 < or if{ -11 } els{ 0 }" % (G % "LEFT", CPC % 1)),
    "tu154b2/custom/anim/lg/main_rot_right": ("right bogie pitch deg", "%s 0.9 < %s 0.02 < or if{ -11 } els{ 0 }" % (G % "RIGHT", CPC % 2)),
    "tu154b2/custom/anim/rudder_anim": ("rudder deg for the model (XP + = TE left), ext_anim.lua", "(A:RUDDER DEFLECTION, degrees) -1 *"),
    "tu154b2/custom/anim/elev_anim_L": ("left elevator deg physical (+ = TE down)", "(A:ELEVATOR DEFLECTION, degrees) -1 *"),
    "tu154b2/custom/anim/elev_anim_R": ("right elevator deg physical (+ = TE down)", "(A:ELEVATOR DEFLECTION, degrees) -1 *"),
    "tu154b2/custom/anim/spd_brk_inn_left": ("inner speedbrake (airbrake) deg, flight_controls.lua", "(A:SPOILERS LEFT POSITION, percent over 100) 45 *"),
    "tu154b2/custom/anim/spd_brk_inn_right": ("inner speedbrake deg", "(A:SPOILERS RIGHT POSITION, percent over 100) 45 *"),
    "tu154b2/custom/anim/wing_flx_left": ("wing flex deg (+ up), ext_anim.lua", "(A:SIM ON GROUND, bool) if{ 0 } els{ (A:G FORCE, GForce) 0.9 * }"),
    "tu154b2/custom/anim/wing_flx_right": ("wing flex deg (+ up)", "(A:SIM ON GROUND, bool) if{ 0 } els{ (A:G FORCE, GForce) 0.9 * }"),
    "tu154b2/custom/anim/pax_door_1": ("front pax door 0..1", "(A:INTERACTIVE POINT OPEN:0, percent over 100)"),
    "tu154b2/custom/anim/pax_door_2": ("middle pax door 0..1", "(A:INTERACTIVE POINT OPEN:1, percent over 100)"),
    "tu154b2/custom/anim/pax_door_3": ("rear service door 0..1", "(A:INTERACTIVE POINT OPEN:2, percent over 100)"),
    "tu154b2/custom/anim/cargo_1": ("fwd cargo door 0..1", "(A:INTERACTIVE POINT OPEN:3, percent over 100)"),
    "tu154b2/custom/anim/cargo_2": ("aft cargo door 0..1", "(A:INTERACTIVE POINT OPEN:4, percent over 100)"),
    "tu154b2/custom/anim/apu_doors": ("APU inlet doors 0..1 (apu_logic.lua)", "(A:APU PCT RPM, percent over 100) 0.05 > (A:APU SWITCH, bool) or"),
    "tu154b2/custom/anim/cockpit_window_left": ("captain sliding window 0..1", "0"),
    "tu154b2/custom/anim/cockpit_window_right": ("F/O sliding window 0..1", "0"),
    "tu154b2/custom/anim/gear_blocks": ("wheel chocks shown 0/1 (slow_load / brake_system)", "0"),
    "tu154b2/custom/anim/engine_caps": ("engine covers shown 0/1", "0"),
    "tu154b2/custom/anim/sensors_caps": ("pitot/sensor covers shown 0/1", "0"),
    "tu154b2/custom/anim/fuel_tanker": ("fuel truck drive-in position (+50..0..-50, 100 hidden)", "100"),
    "tu154b2/custom/sc/rev_eff_0": ("engine 1 reverser buckets 0..1 (rev effective)", "(A:TURB ENG REVERSE NOZZLE PERCENT:1, percent over 100)"),
    "tu154b2/custom/sc/rev_eff_2": ("engine 3 reverser buckets 0..1.7", "(A:TURB ENG REVERSE NOZZLE PERCENT:3, percent over 100)"),
    "tu154b2/custom/lights/beacon_light_B": ("belly beacon flash state 0/1 (lights logic)", "(A:LIGHT BEACON ON, bool) " + BLINK % "0.15" + " and"),
    "tu154b2/custom/lights/beacon_light_T": ("top beacon flash state 0/1", "(A:LIGHT BEACON ON, bool) (E:SIMULATION TIME, seconds) 0.6 + 1.2 % 0.15 < and"),
    "tu154b2/custom/lights/white_light_left": ("left wing-tip white tail light 0/1", "(A:LIGHT NAV ON, bool)"),
    "tu154b2/custom/lights/white_light_right": ("right wing-tip white tail light 0/1", "(A:LIGHT NAV ON, bool)"),
    "sim/custom/engines/nk_rotation_1": ("fan blur rotation engine 1 (not created by SASL: X-Plane reads 0)", "0"),
    "sim/custom/engines/nk_rotation_3": ("fan blur rotation engine 3 (not created by SASL: 0)", "0"),
    "sim/custom/anim/pax_door_3": ("rear door helper (sim/custom copy)", "0"),
    "sim/custom/optimize": ("parts hidden at 1 (vers.lua optimisation flag)", "0"),
    "sim/custom/t154cfg/hide_antenna": ("1 = no satcom antenna (livery T154_config.dat has_antenna)", "1"),
    "sim/custom/t154gnd/snow_fuse": ("snow on fuselage amount", "0"),
    "sim/custom/gauges/eng/oil_qty_cap": ("oil filler cap open", "0"),
    "sim/custom/t154gnd/autoladd": ("built-in stairs state (ground tech)", "0"),
    "sim/custom/t154gnd/ladd1": ("ladder 1 state", "0"), "sim/custom/t154gnd/ladd2": ("ladder 2 state", "0"),
    "sim/custom/t154gnd/ladder1": ("ladder 1 shown", "0"), "sim/custom/t154gnd/ladder2": ("ladder 2 shown", "0"),
    "sim/custom/t154gnd/stremya1": ("maintenance steps 1", "0"), "sim/custom/t154gnd/stremya2": ("maintenance steps 2", "0"),
    "sim/custom/t154_camera/walk": ("walk mode active", "0"), "sim/custom/t154_camera/enable_walk": ("walk mode enabled", "0"),
    "sim/custom/t154cfg/walk_icons": ("walk icons shown", "0"),
    "sim/custom/eng_table_move": ("engineer table", "0"), "sim/custom/other/eng_seat_move": ("engineer seat", "0"),
    "sim/custom/other/left_seat_move": ("captain seat", "0"), "sim/custom/other/left_seat_pos": ("captain seat pos", "0"),
    "sim/custom/other/navi_seat_move": ("navigator seat", "0"), "sim/custom/other/radio_seat_move": ("radio seat", "0"),
    "sim/custom/other/right_seat_move": ("F/O seat", "0"), "sim/custom/other/right_seat_pos": ("F/O seat pos", "0"),
    "swanim/sim/custom/gauges/eng/oil_qty_cap": ("switch anim of the oil cap (switch_anim.lua)", "0"),
    "swanim/sim/custom/t154gnd/refuel_panel_cap": ("switch anim of the refuel panel cover", "0"),
}
FALLBACK_ACTIVE = {k for k, (_, fb) in CUSTOM.items() if fb not in ("0", "1", "100")}


def ranges():
    R = {}
    job = json.load(open(os.path.join(HERE, "ext_job.json"), encoding="utf-8"))
    over = job["options"].get("dref_range", {})
    for f in EXT_FILES:
        o = xpobj.parse(os.path.join(tu154, "objects", f + ".obj"))
        for op in o.ops:
            if op.kind in ("trans", "rot"):
                xpobj.fix_keys(op)
            if op.dref:
                r = R.setdefault(op.dref, [1e9, -1e9, set(), set()])
                vs = [k[0] for k in op.keys]
                r[0], r[1] = min(r[0], *vs), max(r[1], *vs)
                r[2].add(op.kind)
                r[3].add(f)
        for b in o.batches:
            ll = b.state.get("light_level")
            if ll and ll[2]:
                r = R.setdefault(ll[2], [ll[0], ll[1], set(), set()])
                r[2].add("light_level")
                r[3].add(f)
    for d, v in over.items():
        if d in R:
            R[d][0], R[d][1] = min(R[d][0], v[0]), max(R[d][1], v[1])
    return R


def main():
    R = ranges()
    m = {"_doc": "EXT exterior dataref map (gen_ext_map.py). Custom drefs -> contract L:vars with SimVar fallback while "
                 "(L:T154_HOST_READY) is 0; sim drefs -> default RPN, overridden by contract/sim_dref_map.json."}
    rows = []
    missing = []
    for d in sorted(R):
        lo, hi, kinds, files = R[d]
        kinds = "/".join(sorted(kinds))
        if d in SIM:
            code, use = SIM[d]
            m[d] = {"code": code}
            if d in WRAP:
                m[d]["wrap"] = True
            rows.append([d.split("[")[0], d[d.index("[") + 1:-1] if "[" in d else "", use, "%g..%g" % (lo, hi), kinds,
                         "sim_dref_map (default: %s)" % code, "r", ",".join(sorted(files))])
            continue
        if d in CUSTOM:
            use, fb = CUSTOM[d]
        else:
            use, fb = ("(not classified)", "0")
            missing.append(d)
        lv = lvar.lvar(d)
        code = "(L:%s)" % lv
        if d in FALLBACK_ACTIVE:
            code = "%s if{ %s } els{ %s }" % (READY, code, fb)
        m[d] = {"code": code, "lvar": "L:" + lv, "fallback": fb}
        base, idx = (d.split("[")[0], d[d.index("[") + 1:-1]) if "[" in d else (d, "")
        rows.append([base, idx, use, "%g..%g" % (lo, hi), kinds, "L:" + lv, "r", ",".join(sorted(files))])
    with open(os.path.join(HERE, "ext_dataref_map.json"), "w", encoding="utf-8") as f:
        json.dump(m, f, indent=1)
    os.makedirs(os.path.join(ROOT, "contract"), exist_ok=True)
    with open(os.path.join(ROOT, "contract", "ext_drefs.csv"), "w", encoding="utf-8", newline="") as f:
        w = csv.writer(f)
        w.writerow(["dref", "idx", "use", "range", "anim_kind", "msfs_var", "rw", "objects"])
        w.writerow(["tu154b2/custom/HOST_READY", "", "EXT asks HOST: L:T154_HOST_READY = 1 while the dataref bus publishes "
                    "(exterior model falls back to stock SimVars while 0)", "0..1", "gate", "L:T154_HOST_READY", "r", ""])
        w.writerows(rows)
    print("drefs %d (sim %d, custom %d), unclassified %s" % (len(R), sum(1 for d in R if d in SIM),
                                                            sum(1 for d in R if d not in SIM), missing))
    return 0 if not missing else 1


if __name__ == "__main__":
    sys.exit(main())
