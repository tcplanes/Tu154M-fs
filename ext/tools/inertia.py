"""Empty-aircraft moments of inertia for TU154M_2024 from the xp154 acf mass distribution (component build-up).

    python ext\\tools\\inertia.py        -> ext\\work\\inertia.json (read by gen_simobject.py)

Geometry is read from the acf (work\\acf_all.json):
- fuselage: body 0 extents (z -8.7 .. 128.5, r 6.2 ft) and the tail-section body 3 (z 90 .. 115, y +10);
- wing panels 0..7: per-panel strips along the span, mass proportional to chord^2 (box depth x chord);
- tails: panels 8/9 (stabiliser, T-tail at y 23.9) and 11 (fin);
- engines: _engn 0..2;
- gear: _gear 0..2, retracted positions.

Masses are weight groups of the Tu-154M empty mass (acf _m_empty 54 865 kg):
- installed engines: D-30KU-154 dry 2 300 kg + reverser, nacelle, pylon and accessories (3 100 kg each, centre 2 900 kg);
- structure: fractions of a 727-100-class aft-engine T-tail tri-jet (Roskam Part V group weights), scaled to the Tu-154M;
- fixed equipment (systems, furnishing, avionics): the remainder, spread along the cabin. Its centroid is solved so
  that the composite CG equals the acf CG (_cgZ 73.104 ft = 45.0 % MAC, _cgY 1.0 ft).

Inertias are about the empty CG in the MSFS axes:
- pitch about x (lateral);
- roll about z (longitudinal);
- yaw about y (vertical).
Units are slug ft2. The roll-yaw product is reported but MSFS gets empty_weight_coupled_moi = 0 (symmetric aircraft).
"""
import json
import math
import os

HERE = os.path.dirname(os.path.abspath(__file__))
WORK = os.path.normpath(os.path.join(HERE, "..", "work"))
KG = 0.45359237
SLUG = 14.5939


def main():
    a = json.load(open(os.path.join(WORK, "acf_all.json"), encoding="utf-8"))
    f = lambda k: float(a.get(k, a.get("acf/" + k)))
    m_empty = f("_m_empty") * KG                       # kg
    cgY, cgZ = f("_cgY"), f("_cgZ")
    pts = []                                           # (name, kg, x, y, z, own Ixx(pitch), Iyy(yaw), Izz(roll)) kg ft2

    def add(name, m, x, y, z, ip=0.0, iy=0.0, ir=0.0):
        pts.append([name, m, x, y, z, ip, iy, ir])

    # --- wing panels 0..7: strips, mass ~ chord^2 (structural box depth x chord) ------------------------------
    m_wing = 11500.0
    strips = []
    for i in range(8):
        p = "_wing/%d/" % i
        x0, y0, z0 = f(p + "_part_x"), f(p + "_part_y"), f(p + "_part_z")
        semi, cr, ct = f(p + "_semilen_SEG"), f(p + "_Croot"), f(p + "_Ctip")
        sw, dih = math.radians(f(p + "_sweep_design")), math.radians(f(p + "_dihed_design"))
        side = -1 if x0 < 0 or (i % 2 == 0 and x0 == 0) else 1
        n = 12
        for k in range(n):
            s = (k + 0.5) / n * semi
            c = cr + (ct - cr) * (k + 0.5) / n
            x = x0 + side * s * math.cos(dih)
            y = y0 + s * math.sin(dih)
            zc = z0 + s * math.tan(sw)                 # quarter-chord line of the panel (acf part z = c/4 root)
            z = zc + 0.15 * c                          # box centroid ~40 % chord
            strips.append((c * c * semi / n, x, y, z, c))
    tot = sum(s[0] for s in strips)
    for w, x, y, z, c in strips:
        m = m_wing * w / tot
        add("wing", m, x, y, z, m * c * c / 12, m * c * c / 12, 0.0)
    # --- tails ---------------------------------------------------------------------------------------------------
    for name, idx, m_t in (("stab", (8, 9), 1800.0), ("fin", (11,), 1500.0)):
        for i in idx:
            p = "_wing/%d/" % i
            x0, y0, z0 = f(p + "_part_x"), f(p + "_part_y"), f(p + "_part_z")
            semi, cr, ct = f(p + "_semilen_SEG"), f(p + "_Croot"), f(p + "_Ctip")
            sw, dih = math.radians(f(p + "_sweep_design")), math.radians(f(p + "_dihed_design"))
            side = -1 if x0 < 0 else 1
            n = 8
            ws = [(cr + (ct - cr) * (k + 0.5) / n) for k in range(n)]
            for k in range(n):
                s = (k + 0.5) / n * semi
                c = ws[k]
                m = m_t / len(idx) * c / sum(ws)
                add(name, m, x0 + side * s * math.cos(dih) if dih < 1.5 else x0, y0 + s * math.sin(dih),
                    z0 + s * math.tan(sw) + 0.15 * c, m * c * c / 12, m * c * c / 12, 0.0)
    # --- fuselage shell (thin-walled cylinder) + tail cone ----------------------------------------------------
    m_fus = 11000.0
    z_a, z_b, r = -8.7, 128.5, 6.2
    n = 40
    for k in range(n):
        z = z_a + (k + 0.5) / n * (z_b - z_a)
        m = m_fus * 0.88 / n
        add("fuselage", m, 0.0, 0.0, z, m * r * r / 2, m * r * r / 2, m * r * r)
    for k in range(10):                                # tail section body 3, z 90..115 at y 10, r 3.3; cone to 147
        z = 115 + (k + 0.5) / 10 * 32
        m = m_fus * 0.12 / 10
        add("tailcone", m, 0.0, 6.0, z, m * 9 / 2, m * 9 / 2, m * 9)
    # --- engines -----------------------------------------------------------------------------------------------
    for i in range(3):
        p = "_engn/%d/" % i
        m = 2900.0 if i == 1 else 3100.0
        L, rr = 11.0, 2.6
        add("engine%d" % (i + 1), m, f(p + "_part_x"), f(p + "_part_y"), f(p + "_part_z"),
            m * (L * L / 12 + rr * rr / 4), m * (L * L / 12 + rr * rr / 4), m * rr * rr / 2)
    # --- gear (retracted: mains into the wing pods, nose into the nose bay) -------------------------------------
    add("nose gear", 550.0, 0.0, -4.0, 12.0)
    for x in (-18.87, 18.87):
        add("main gear", 1850.0, x, -4.2, 76.0, 1850.0 * 25 / 12, 1850.0 * 25 / 12, 0.0)
    # --- fixed equipment: remainder along the cabin (z 0 .. 125), centroid solved for the acf CG --------------
    m_struct = sum(p[1] for p in pts)
    m_eq = m_empty - m_struct
    mz = sum(p[1] * p[4] for p in pts)
    my = sum(p[1] * p[3] for p in pts)
    z_eq = (m_empty * cgZ - mz) / m_eq
    y_eq = (m_empty * cgY - my) / m_eq
    # spread as a uniform band of half-length h around z_eq (h chosen to stay inside the cabin z 0 .. 125)
    h = min(z_eq - 0.0, 125.0 - z_eq, 55.0)
    n = 30
    for k in range(n):
        z = z_eq - h + (k + 0.5) / n * 2 * h
        m = m_eq / n
        add("equipment", m, 0.0, y_eq, z, m * 4.0 ** 2 / 2, m * 4.0 ** 2 / 2, m * 4.0 ** 2)
    # --- totals about the CG ---------------------------------------------------------------------------------
    M = sum(p[1] for p in pts)
    cx = sum(p[1] * p[2] for p in pts) / M
    cy = sum(p[1] * p[3] for p in pts) / M
    cz = sum(p[1] * p[4] for p in pts) / M
    ip = iy = ir = pyr = 0.0
    for _, m, x, y, z, a_p, a_y, a_r in pts:
        dx, dy, dz = x - cx, y - cy, z - cz
        ip += m * (dy * dy + dz * dz) + a_p           # pitch: about lateral x
        iy += m * (dx * dx + dz * dz) + a_y           # yaw: about vertical y
        ir += m * (dx * dx + dy * dy) + a_r           # roll: about longitudinal z
        pyr += m * dy * dz
    conv = 1 / SLUG                                    # kg ft2 -> slug ft2
    groups = {}
    for p in pts:
        groups[p[0].rstrip("0123")] = groups.get(p[0].rstrip("0123"), 0) + p[1]
    span, length = 123.2, 157.9
    out = {
        "_doc": __doc__.strip().splitlines()[0],
        "mass_kg": round(M, 1), "cg_acf": [round(cx, 3), round(cy, 3), round(cz, 3)],
        "equipment_kg": round(m_eq, 0), "equipment_centroid_z": round(z_eq, 2), "equipment_band_halflength": round(h, 1),
        "groups_kg": {k: round(v) for k, v in groups.items()},
        "pitch_slugft2": round(ip * conv), "roll_slugft2": round(ir * conv), "yaw_slugft2": round(iy * conv),
        "roll_yaw_product_slugft2": round(pyr * conv),
        "radii_nondim": {"Rx_roll": round(2 * math.sqrt(ir / M) / span, 3), "Ry_pitch": round(2 * math.sqrt(ip / M) / length, 3),
                         "Rz_yaw": round(2 * math.sqrt(iy / M) / ((span + length) / 2), 3)},
        "roskam_check": "transport radii: Rx 0.22-0.26 (aft engines low), Ry 0.34-0.38, Rz 0.44-0.49",
    }
    json.dump(out, open(os.path.join(WORK, "inertia.json"), "w"), indent=1)
    print(json.dumps(out, indent=1))
    print("INERTIA OK")


if __name__ == "__main__":
    main()
