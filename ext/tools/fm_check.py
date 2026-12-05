"""Offline flight-model check for TU154M_2024: reads the generated MSFS cfg files (what MSFS loads) and compares
first-order performance with the Tu-154M book targets (fm_targets.json).

    python ext\\tools\\fm_check.py [--md out.md]        (any python 3; Blender's python works)

Model (documented in ext\\FM_VALIDATION.md):
- lift: CL(alpha) from lift_coef_aoa_table; flap increment = lift_coef_flaps * sum(system lift_scalar * angle_rad *
  position lift scalar) (SDK formula), added at every AoA (add-incidence 1) -> CLmax(config) = CLmax clean + dCL;
- drag: CD = CD0 + mach table + K (CL - CL0)^2 (+ flap drag via the same SDK sum, + gear), K = 1/(pi AR e);
  in the landing configuration CL0 = lift_coef_at_drag_zero_flaps;
- thrust per engine = static_thrust * table(N1c, Mach) * delta_total (SDK: gross = corrected * delta_total;
  corrected_airflow_table = 0 -> no separate ram drag). N1c = commanded corrected N1 (MSFS regulates the
  commanded N1; the physical-N1 reading is printed as info);
- fuel = TSFC * net thrust * JET_density_on_FF_table(rho) (use_old_fuelflow_simvar = 1).
Exit code 0 when every row is within tolerance ("FM CHECK PASS").
"""
import json
import math
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
CFG = os.path.join(HERE, "..", "..", "project", "PackageSources", "SimObjects", "Airplanes", "TU154M_2024", "common", "config")
KG = 0.45359237
G0 = 9.80665
RHO0_SI = 1.225
FT = 0.3048
CLIMB_N1 = 96.5         # nominal rating, PHYSICAL N1 % (the crew sets nominal N2/N1 by the gauges; the corrected N1 that
                        # MSFS looks up rises with altitude): D-30KU-154 nominal thrust ~0.87 of take-off at SL
TO_N1 = 100.0


def parse(path):
    d, sec = {}, None
    for raw in open(path, encoding="utf-8-sig"):
        l = raw.split(";", 1)[0].strip()
        m = re.match(r"^\[([^\]]+)\]", l)
        if m:
            sec = m[1].upper()
            continue
        if "=" in l and sec:
            k, v = l.split("=", 1)
            d[(sec, k.strip().lower())] = v.strip()
    return d


def num(v, i=0):
    return float(str(v).split(",")[i])


def isa(h_m):
    """-> rho kg/m3, a m/s, delta, theta"""
    if h_m <= 11000:
        t = 288.15 - 0.0065 * h_m
        p = 101325 * (t / 288.15) ** 5.25588
    else:
        t = 216.65
        p = 22632.06 * math.exp(-(h_m - 11000) / 6341.62)
    return p / (287.053 * t), math.sqrt(1.4 * 287.053 * t), p / 101325, t / 288.15


def lerp(xs, ys, x):
    if x <= xs[0]:
        return ys[0]
    for i in range(len(xs) - 1):
        if x <= xs[i + 1]:
            return ys[i] + (ys[i + 1] - ys[i]) * (x - xs[i]) / (xs[i + 1] - xs[i])
    return ys[-1]


class FM:
    def __init__(self):
        fm = parse(os.path.join(CFG, "flight_model.cfg"))
        en = parse(os.path.join(CFG, "engines.cfg"))
        self.fm, self.en = fm, en
        g = lambda s, k: fm[(s, k)]
        self.S = num(g("AIRPLANE_GEOMETRY", "wing_area")) * FT ** 2
        self.b = num(g("AIRPLANE_GEOMETRY", "wing_span")) * FT
        self.e = num(g("AIRPLANE_GEOMETRY", "oswald_efficiency_factor"))
        self.K = 1 / (math.pi * self.b ** 2 / self.S * self.e)
        self.cd0 = num(g("AERODYNAMICS", "drag_coef_zero_lift"))
        self.cl0d = num(g("AERODYNAMICS", "lift_coef_at_drag_zero"))
        self.cl0f = num(g("AERODYNAMICS", "lift_coef_at_drag_zero_flaps"))
        self.cdg = num(g("AERODYNAMICS", "drag_coef_gear"))
        tab = [tuple(map(float, p.split(":"))) for p in g("AERODYNAMICS", "lift_coef_aoa_table").split(",")]
        self.aoa = [(math.degrees(a), c) for a, c in tab]
        self.clmax = max(c for a, c in self.aoa if -30 < a < 30)
        self.mtab = [tuple(map(float, p.split(":"))) for p in g("AERODYNAMICS", "drag_coef_zero_lift_mach_tab").split(",")]
        self.a_st = num(g("AERODYNAMICS", "stallalpha"))
        self.a_ff = num(g("AERODYNAMICS", "stallalpha_ff"))
        self.clf = num(g("AERODYNAMICS", "lift_coef_flaps"))
        self.cdf = num(g("AERODYNAMICS", "drag_coef_flaps"))
        self.flaps = []
        for sec in ("FLAPS.0", "FLAPS.1"):
            ls, ds = num(fm[(sec, "lift_scalar")]), num(fm[(sec, "drag_scalar")])
            pos = []
            i = 0
            while (sec, "flaps-position.%d" % i) in fm:
                v = [float(x) for x in fm[(sec, "flaps-position.%d" % i)].split(",")]
                pos.append(v)
                i += 1
            self.flaps.append((ls, ds, pos))
        self.T0 = num(en[("TURBINEENGINEDATA", "static_thrust")]) * num(en.get(("JET_ENGINE", "thrust_scalar"), 1)) * KG * G0
        self.neng = sum(1 for (s, k) in en if s == "GENERALENGINEDATA" and re.match(r"engine\.\d+$", k))
        rows = [list(map(float, r.split(":"))) for r in en[("TURBINEENGINEDATA", "n1_and_mach_on_thrust_table")].split(",")]
        self.machs, self.n1s, self.trows = rows[0][1:], [r[0] for r in rows[1:]], [r[1:] for r in rows[1:]]
        self.tsfc = num(en[("TURBINEENGINEDATA", "thrustspecificfuelconsumption")])
        self.ffd = [tuple(map(float, p.split(":"))) for p in en[("TURBINEENGINEDATA", "jet_density_on_ff_table")].split(",")]
        self.mi = num(en.get(("TURBINEENGINEDATA", "mach_influence_on_n1"), 10))     # SDK default 10
        self.high_n1 = num(en.get(("TURBINEENGINEDATA", "high_n1"), 100))
        air = en[("TURBINEENGINEDATA", "corrected_airflow_table")]
        self.airflow_zero = all(float(x) == 0 for r in air.split(",")[1:] for x in r.split(":")[1:])

    # --- aero
    def flap(self, pos):
        cl = cd = 0.0
        for ls, ds, p in self.flaps:
            v = p[pos]
            ang = math.radians(v[0])
            cl += ls * ang * v[3]
            cd += ds * ang * v[2]
        return self.clf * cl, self.cdf * cd

    def alpha_stall(self, pos):
        """MSFS stall AoA: stallalpha (clean) -> stallalpha_ff (full flaps) with the TE-flap (FLAPS.0) extension"""
        te = self.flaps[0][2]
        frac = te[pos][0] / max(p[0] for p in te)
        return self.a_st + (self.a_ff - self.a_st) * frac

    def cl_clean(self, a_deg):
        return lerp([a for a, _ in self.aoa], [c for _, c in self.aoa], a_deg)

    def clmax_cfg(self, pos):
        return self.cl_clean(self.alpha_stall(pos)) + self.flap(pos)[0]

    def mach_drag(self, m):
        return lerp([x for x, _ in self.mtab], [y for _, y in self.mtab], m)

    def cd(self, cl, mach=0.0, pos=0, gear=False):
        dcl, dcd = self.flap(pos)
        frac = dcl / self.clf if self.clf else 0.0
        cl0 = self.cl0d + (self.cl0f - self.cl0d) * frac
        return self.cd0 + self.mach_drag(mach) + self.K * (cl - cl0) ** 2 + dcd + (self.cdg if gear else 0.0)

    # --- engines
    def table(self, n1c, mach):
        col = [lerp(self.machs, r, mach) for r in self.trows]
        return lerp(self.n1s, col, n1c)

    def n1c_full(self, mach):
        """commanded corrected N1 at full throttle (SDK linear law: high_n1 + mach_influence_on_n1 x inlet Mach)"""
        return self.high_n1 + self.mi * min(mach, 1.0)

    def thrust(self, h, mach, n1=CLIMB_N1, physical=False):
        """per engine, N. n1 = None -> full throttle; physical -> n1 is the gauge N1 the crew sets (capped at full
        throttle)."""
        rho, a, delta, theta = isa(h)
        dt = delta * (1 + 0.2 * mach * mach) ** 3.5
        tt = theta * (1 + 0.2 * mach * mach)
        if n1 is None:
            n1c = self.n1c_full(mach)
        else:
            n1c = min(n1 / math.sqrt(tt) if physical else n1, self.n1c_full(mach))
        return self.T0 * self.table(n1c, mach) * dt

    def ff(self, thrust_n, h):
        """per engine kg/h"""
        rho = isa(h)[0] / 515.379               # slug/ft3
        mult = lerp([x for x, _ in self.ffd], [y for _, y in self.ffd], rho)
        return self.tsfc * mult * thrust_n / G0      # (lb/h per lbf) == (kg/h per kgf)

    def vs(self, m_kg, pos):
        return math.sqrt(2 * m_kg * G0 / (RHO0_SI * self.S * self.clmax_cfg(pos))) * 3.6

    # --- performance
    def climb(self, m0, h1=10100, ias_kmh=550, mach_cap=0.80, n1=CLIMB_N1):
        h, t, fuel, m, dist = 0.0, 0.0, 0.0, m0, 0.0
        dh = 50.0
        while h < h1:
            rho, a, delta, theta = isa(h)
            eas = ias_kmh / 3.6
            tas = eas * math.sqrt(RHO0_SI / rho)
            mach = tas / a
            if mach > mach_cap:
                mach, tas = mach_cap, mach_cap * a
            q = 0.5 * rho * tas ** 2
            cl = m * G0 / (q * self.S)
            D = q * self.S * self.cd(cl, mach)
            T = self.thrust(h, mach, n1, physical=True) * self.neng
            # energy: acceleration share from the TAS gain with height at constant IAS (~ 1 + V/g dV/dh)
            rho2, a2, _, _ = isa(h + dh)
            tas2 = min(eas * math.sqrt(RHO0_SI / rho2), mach_cap * a2)
            accel_factor = 1 + tas * (tas2 - tas) / (G0 * dh)
            roc = (T - D) * tas / (m * G0) / accel_factor
            if roc <= 0.5:
                return None
            dt_ = dh / roc
            t += dt_
            fuel += self.ff(T / self.neng, h) * self.neng * dt_ / 3600
            m -= self.ff(T / self.neng, h) * self.neng * dt_ / 3600
            dist += tas * dt_
            h += dh
        return t / 60, fuel, dist / 1000

    def cruise(self, m, h_ft=33000, mach=0.80):
        h = h_ft * FT
        rho, a, _, _ = isa(h)
        tas = mach * a
        q = 0.5 * rho * tas ** 2
        cl = m * G0 / (q * self.S)
        cd = self.cd(cl, mach)
        D = q * self.S * cd
        return cl / cd, self.ff(D / self.neng, h) * self.neng, D

    VR_F28 = ([70, 75, 80, 85, 90, 95, 100], [215, 220, 230, 240, 245, 250, 260])     # RLE take-off speeds, km/h
    V2_F28 = ([70, 75, 80, 85, 90, 95, 100], [235, 245, 250, 260, 270, 275, 280])

    def takeoff(self, m, pos=3, mu=0.025):
        """ground roll to the RLE Vr + rotation (4 s) + airborne segment to 10.7 m (35 ft) reaching the RLE V2,
        ISA SL, no wind, flaps 28."""
        vr = lerp(*self.VR_F28, m / 1000) / 3.6
        v2 = lerp(*self.V2_F28, m / 1000) / 3.6
        cl_g = lerp([a for a, _ in self.aoa], [c for _, c in self.aoa], 3.0) + self.flap(pos)[0] * 0.75
        v, x, dt_ = 0.0, 0.0, 0.05
        while v < vr:
            q = 0.5 * RHO0_SI * v * v
            mach = v / 340.3
            T = self.thrust(0, mach, None) * self.neng
            L = q * self.S * cl_g
            D = q * self.S * self.cd(cl_g, mach, pos, gear=True)
            acc = (T - D - mu * max(0.0, m * G0 - L)) / m
            v += acc * dt_
            x += v * dt_
        x += v * 4.0                                      # rotation: ~2 deg/s to the 8 deg lift-off attitude (RLE)
        T = self.thrust(0, v2 / 340.3, None) * self.neng
        cl2 = m * G0 / (0.5 * RHO0_SI * v2 * v2 * self.S)
        D2 = 0.5 * RHO0_SI * v2 * v2 * self.S * self.cd(cl2, v2 / 340.3, pos, gear=True)
        gamma = (T - D2) / (m * G0)
        x += 10.7 / max(gamma, 0.01) + 0.5 * (v2 ** 2 - vr ** 2) / max((T - D2) / m, 0.1)
        return x


def main(argv):
    F = FM()
    fm = F.fm
    T = json.load(open(os.path.join(HERE, "fm_targets.json")))
    g = lambda s, k: fm[(s, k)]
    mac = num(g("AIRPLANE_GEOMETRY", "wing_cg_refchord"))
    datum = num(g("WEIGHT_AND_BALANCE", "reference_datum_position"))
    cg_e = num(g("WEIGHT_AND_BALANCE", "empty_weight_cg_position"))
    fuel = sum(num(v, 3) for (s, k), v in fm.items()
               if s == "FUEL" and k in ("leftmain", "rightmain", "center1", "center2", "center3",
                                        "leftaux", "rightaux", "lefttip", "righttip")) * 6.7 * KG
    pos = {"f0_slats0": 0, "f0_slats22": 1, "f15": 2, "f28": 3, "f36": 4, "f45": 5}
    ld_cl = 1.25
    cd_ld = F.cd(ld_cl, 0.2, 5, gear=True)
    c77 = F.climb(80000)
    c98 = F.climb(98000)
    ldc, ffc, Dc = F.cruise(85000)
    rows = [
        ("mtow_kg", num(g("WEIGHT_AND_BALANCE", "max_takeoff_weight")) * KG),
        ("mlw_kg", num(g("WEIGHT_AND_BALANCE", "max_landing_weight")) * KG),
        ("mzfw_kg", num(g("WEIGHT_AND_BALANCE", "max_zero_fuel_weight")) * KG),
        ("oew_kg", num(g("WEIGHT_AND_BALANCE", "empty_weight")) * KG),
        ("fuel_kg", fuel),
        ("cg_empty_pct_mac", -100 * cg_e / mac),
        ("cg_fwd_pct_mac", 100 * num(g("WEIGHT_AND_BALANCE", "cg_forward_limit"))),
        ("cg_aft_pct_mac", 100 * num(g("WEIGHT_AND_BALANCE", "cg_aft_limit"))),
        ("wing_area_m2", F.S), ("span_m", F.b), ("mac_m", mac * FT),
    ]
    for k, p in pos.items():
        rows.append(("vs_%s_80t_kmh" % k, F.vs(80000, p)))
    for k, p in pos.items():
        rows.append(("alpha_stall_%s_deg" % k, F.alpha_stall(p)))
    rows += [
        ("vapp_f45_60t_kmh", 1.3 * F.vs(60000, 5)), ("vapp_f45_70t_kmh", 1.3 * F.vs(70000, 5)),
        ("vapp_f45_80t_kmh", 1.3 * F.vs(80000, 5)), ("vapp_f28_70t_kmh", 1.3 * F.vs(70000, 3)),
        ("vapp_f36_75t_kmh", 1.3 * F.vs(75000, 4)),
        ("v2_f28_100t_kmh", 1.2 * F.vs(100000, 3)), ("v2_f15_90t_kmh", 1.3 * F.vs(90000, 2)),
        ("static_thrust_per_engine_kgf", F.T0 / G0),
        ("to_thrust_m025_ratio", F.thrust(0, 0.25, None) / F.T0),
        ("max_cruise_thrust_11km_m080_kgf", F.thrust(11000, 0.80, CLIMB_N1, physical=True) / G0),
        ("takeoff_dist_77t_m", F.takeoff(77500)), ("takeoff_dist_98t_m", F.takeoff(98000)),
        ("climb_time_80t_10100m_min", c77[0] if c77 else 99), ("climb_time_98t_10100m_min", c98[0] if c98 else 99),
        ("climb_fuel_80t_10100m_kg", c77[1] if c77 else 0), ("climb_fuel_98t_10100m_kg", c98[1] if c98 else 0),
        ("cruise_ld_m080_fl330_85t", ldc), ("cruise_ff_m080_fl330_85t_kgh", ffc),
        ("landing_ld_f45_gear_cl125", ld_cl / cd_ld),
        ("vmo_kt", num(g("REFERENCE SPEEDS", "max_indicated_speed"))), ("mmo", num(g("REFERENCE SPEEDS", "max_mach"))),
    ]
    bad = 0
    lines = ["| item | cfg / estimate | target | tol | result | source |", "|---|---:|---:|---:|---|---|"]
    print("%-36s %12s %12s %8s  %s" % ("item", "estimate", "target", "tol", ""))
    for k, v in rows:
        t = T[k]
        tol = t["target"] * t["tol_pct"] / 100 if "tol_pct" in t else t["tol"]
        ok = abs(v - t["target"]) <= tol
        bad += not ok
        tol_s = ("%g %%" % t["tol_pct"]) if "tol_pct" in t else "%g" % t["tol"]
        print("%-36s %12.3f %12.3f %8s  %s" % (k, v, t["target"], tol_s, "ok" if ok else "OUT"))
        lines.append("| %s | %.3f | %g | %s | %s | %s |" % (k, v, t["target"], tol_s, "PASS" if ok else "**OUT**", t.get("src", "")))
    info = []
    info.append("engines %d, CLmax clean %.3f, K %.4f (AR %.2f, e %.2f), CD0 %.4f, airflow table zero: %s" % (
        F.neng, F.clmax, F.K, F.b ** 2 / F.S, F.e, F.cd0, F.airflow_zero))
    for k, p in pos.items():
        info.append("CLmax %-11s %.3f at AoA %.2f deg (flap dCL %.3f)" % (k, F.clmax_cfg(p), F.alpha_stall(p), F.flap(p)[0]))
    info.append("full-throttle thrust 11 km M0.80 (N1c %.0f, physical %.1f %%): %.0f kgf/engine" % (
        F.n1c_full(0.8), F.n1c_full(0.8) * math.sqrt(isa(11000)[3] * 1.128), F.thrust(11000, 0.8, None) / G0))
    info.append("take-off lapse (full throttle) M0/0.1/0.2/0.25/0.3: " + " / ".join(
        "%.3f" % (F.thrust(0, m, None) / F.T0) for m in (0, 0.1, 0.2, 0.25, 0.3)))
    if c77:
        info.append("climb 80 t: %.1f min, %.0f kg, %.0f km (book 10.8 min / 2220 kg / 130 km)" % c77)
    if c98:
        info.append("climb 98 t: %.1f min, %.0f kg, %.0f km (book 14.0 min / 3060 kg / 169.5 km)" % c98)
    info.append("cruise 85 t FL330 M0.80: L/D %.2f, drag %.0f kgf total, FF %.0f kg/h total" % (ldc, Dc / G0, ffc))
    for h_ft, m in ((37000, 85000), (39700, 85000), (33000, 70000)):
        l, f, _ = F.cruise(m, h_ft)
        info.append("cruise %2.0f t FL%d M0.80: L/D %.2f, FF %.0f kg/h" % (m / 1000, h_ft / 100, l, f))
    print("\n".join(info))
    print("FM CHECK", "PASS" if bad == 0 else "FAIL (%d out of tolerance)" % bad)
    if "--md" in argv:
        with open(argv[argv.index("--md") + 1], "w", encoding="utf-8") as f:
            f.write("\n".join(lines) + "\n\n```\n" + "\n".join(info) + "\nFM CHECK " + ("PASS" if bad == 0 else "FAIL (%d)" % bad) + "\n```\n")
    return 0 if bad == 0 else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
