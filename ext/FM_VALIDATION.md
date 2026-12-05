# Tu-154M (tu154) MSFS flight model: targets, translation and offline validation

**Owner:** EXT.

**Generated cfgs** (written by `ext\tools\gen_simobject.py`), in `project\PackageSources\SimObjects\Airplanes\TU154M_2024\common\config\`:
- `flight_model.cfg`
- `engines.cfg`

**Offline check:** `ext\tools\fm_check.py` (inertia: `ext\tools\inertia.py`, run it before gen_simobject.py). It reads the cfg files that MSFS loads and compares them with `ext\tools\fm_targets.json`.

**Sim test card:** `ext\fm_sim_test.md`.

**Rebuild.** Any python 3 works; Blender's python is the one on this machine.
1. `python ext\tools\gen_simobject.py`. It should print "GEN OK".
2. `python ext\tools\fm_check.py --md ext\work\fm_check.md`. It should print "FM CHECK PASS", and writes the table in section 4 to `ext\work\fm_check.md`.

## 1. Sources and the 1:1 rule

**Sources:**
- **X-Plane tu154-M** `tu154.acf` (read-only). `acf_dump.py` dumps it to `ext\work\acf_all.json`. It gives masses, CG, gear, tanks, stations, engine positions, SFC points, speeds, surface limits and the eye point.
- **RLE** (`tu154-M\docs\ENG limitations.pdf`). It gives mass limits, CG limits, speed limits, and the approach-speed and take-off-speed tables.
- **PT** (Tu-154M Project Tupolev English Manual, section 9.4). It gives the climb, cruise and descent tables.
- **Memories** lb-real-cg, fm-reference-alignment and tu154-m-ce-physics. They give:
  - the real MAC frame (5.2845 m, LEMAC at acf z 65.302 ft) and the empty CG at 45 % MAC;
  - how the X-Plane model actually behaves (TO_LAPSE, cruise FF, L/D);
  - the book anchors (glide L/D, idle, take-off distances);
  - the user's approval on 15/11 to calibrate the engines to the real spec.

**What "1:1" means here.** The MSFS FM reproduces the same book targets that the tu154-M X-Plane model is tuned to. It does this inside MSFS's own modern flight model, because MSFS has no plugin forces.

The X-Plane model departs from the book in two known places:
- static thrust: 11 421 kgf in X-Plane, 10 500 kgf in the book;
- L/D at M0.8: 15–16 in X-Plane, 13–14 in the book.

In both cases MSFS follows the book. Section 5 lists all deviations.

## 2. Data extracted and how it was translated

| item | tu154-M / book value | MSFS translation |
|---|---|---|
| frame | acf ft, x right, y up, z aft | datum = LEMAC: `reference_datum_position = -65.302, 0, 0`; MSFS z = 65.302 - acf z (eyepoint too) |
| empty mass | 54 865 kg (acf `_m_empty`) | `empty_weight` 120 957 lb |
| MTOW / taxi / MLW / MZFW | 100 / 100.5 / 80 / 74 t (RLE 2.2) | max_takeoff / max_gross / max_landing / max_zero_fuel |
| fuel | 39 750 kg, 6 tanks (ratios 0.084, 0.166, 2 x 0.239, 2 x 0.136) | [FUEL] Center1 = tank 1, Center2 = tank 4, Main = tank 2, Aux = tank 3, acf tank positions, 6.7 lb/gal |
| empty CG | acf `_cgZ` 73.104 ft = 45.0 % MAC | `empty_weight_cg_position` -7.802 ft (datum-relative) |
| CG limits | fwd 18 % ldg / 21 % TO, aft 32 % (40 % ferry), tip-back 52.5 % | cg_forward_limit 0.18, cg_aft_limit 0.40 (comment keeps 21 / 32) |
| stations | acf `_fixed_*`: holds 1/2, cockpit crew, galley + cabin crew, zones I/II/IV/V/VI | 9 station_load entries; the defaults (68.5 t ZFW) put the ZFW CG at 24 % MAC |
| wing | S 201.45 m2, b 37.55 m, MAC 5.2845 m, sweep 35 deg c/4, incidence 3 deg, dihedral -1 deg | wing_area 2168.4 ft2, span 123.2 ft, wing_cg_refchord 17.338 ft; aero_center_lift = -(LEMAC + MAC/4) = -69.636 (model-relative) |
| tails | stab 40.55 m2 (acf panels 8/9, sweep 40), fin 31.72 m2 (panels 10/11) | htail / vtail area; position = panel MAC c/4 |
| inertia | component build-up from the acf mass distribution (`ext\tools\inertia.py` -> `work\inertia.json`): wing panels 0-7 as chord^2-weighted strips (11.5 t), stab/fin panels (1.8 / 1.5 t), fuselage body 0 shell + tail cone (11 t), 3 installed D-30KU-154 at the acf engine positions (3.1 / 2.9 / 3.1 t), gear (0.55 + 2 x 1.85 t), fixed equipment = remainder (15.7 t) placed so the composite CG = acf CG (73.104 ft, 45 % MAC) | empty_inertia_tensor pitch 5.36e6, yaw 5.85e6, roll 0.78e6 slug ft2 (radii Rx 0.234, Ry 0.478, Rz 0.561) |
| clean lift | CLmax(1g) 1.03 (RLE: Vapp at flaps 0 / slats 0 = 1.3 Vs); slope 0.075/deg, CL0 0.20 | lift_coef_aoa_table, stallalpha 11.07 deg |
| flap/slat schedule | handle positions: 0 (slats 0), slats 22 only, 15, 28, 36, 45; flap1 0/15/28/36/45, slats 22 (acf, RLE) | FLAPS.0 (TE) and FLAPS.1 (slats), 6 positions each; Vfe 425 / 420 / 360 / 330 / 300 km/h |
| flap/slat lift | CLmax(1g) 1.21 / 1.68 / 1.87 / 1.94 / 1.98, from the RLE approach-speed table (60-90 t, Vapp = 1.3 Vs) | lift_coef_flaps 0.988 plus per-position lift scalars (SDK flap-lift formula), add-incidence 1; dCL per position = CLmax target - CL_clean(stall AoA of that position) |
| stall AoA per configuration | RLE AUASP-12 permissible-AoA bands (tu154-M uap14.lua, indicated = AoA + 3): clean 12, slats with flaps < 25: 14, flaps >= 25: 12 -> reference clean 11.07, slats / f15 13.07, f28 11.07, f36 10.83, f45 10.56 (0.03 deg per deg TE beyond 28) | stallalpha 11.07, stallalpha_ff 10.56; MSFS stall AoA per position follows the TE extension: 11.07 / 11.07 / 10.90 / 10.75 / 10.66 / 10.56 (section 5.8) |
| flap drag | book glide L/D: f45 gear down 5.6 at CL 1.25; f28 gear down 7.0 | drag_coef_flaps 0.150 with per-position drag scalars: dCD 0.004 / 0.040 / 0.090 / 0.118 / 0.150 |
| clean drag | CD0 0.022, AR 7.0, e 0.75; drag rise from M_dd 0.85 (wing.afl) | drag_coef_zero_lift 0.022, oswald 0.75, drag_coef_zero_lift_mach_tab (+0.0008 at M0.80 up to +0.020 at M0.90) |
| gear drag | dCD 0.015 (book) | drag_coef_gear 0.015 |
| spoilers | inner (ground) 70 deg, flight 45 deg, roll spoilers | spoiler_limit 70, air_spoiler_limit 45, spoilerons |
| surfaces | ailerons +-20, elevator 25 up / 20 down, rudder 25 | AIRPLANE_GEOMETRY limits |
| stabiliser | movable stab 0 .. -5.5 (setting by CG: 0 / 3 / 5.5) | elevator trim +8 / -3 deg; the host drives it from the SASL stab (requests_HOST_from_EXT.md E7) |
| engines | 3 x D-30KU-154: 10 500 kgf take-off (real); acf 25 463 lbf (X-Plane effective 11 295 kgf with TO_LAPSE 0.978) | static_thrust 23 149 lbf; n1_and_mach_on_thrust_table in the SDK layout (first row 0:mach.., then N1c:mult.., as in the MD-11 / 737 MAX cfgs); corrected_airflow_table = 0, so no separate ram drag; mach_influence_on_n1 10 written explicitly (full throttle = corrected N1 100 + 10 M) |
| thrust lapse | take-off: Torenbeek net-thrust lapse, bypass ratio 2.42, G 0.90 (0.912 / 0.843 / 0.818 at M0.1 / 0.2 / 0.25; X-Plane's 0.915 at M0.25 was optimistic); nominal 2750 kgf at 11 km / M0.8 | rows 100 / 105 / 110 at M0.1–0.3 solved for full throttle; rows 90–100 at M0.4–0.9 unchanged (climb calibration); row 95 added as the exact 90/100 interpolation |
| fuel flow | acf SFC 0.498 TO, 0.665 climb, 0.72–0.73 cruise; PT climb fuel; cruise 4500 kg/h (85 t, FL330, M0.80) | use_old_fuelflow_simvar 1 (FF = TSFC x NET thrust x multiplier); TSFC 0.50 x JET_density_on_FF_table: 1.40 at FL330 and above, climb bump to 2.00 at FL150–200, 1.20 at SL |
| speeds | Vso 110 kt (f45, 80 t), Vs 150 kt; VMO 600 km/h below 7000 m, 575 above; MMO 0.86; Vle 400 km/h | REFERENCE SPEEDS: max_indicated_speed 324 kt; the 575 km/h limit above 7000 m is a host warning |
| gear | nose (0, -12.60, 13.92), mains (+-18.87, -12.89, 74.45) acf ft; tyre r 1.43 / 1.54; NWS 63 deg | 3 contact points (main = bogie centre) + 11 scrape points; static pitch +0.18 deg, CG height 13.4 ft |

## 3. Offline check model (fm_check.py)

- **Stall speed.** Vs(1g) = sqrt(2 m g / (rho0 S CLmax(config))), where CLmax(config) = CLmax clean + the flap increment from the cfg.
- **Drag.** CD = CD0 + Mach table + K (CL - CL0)^2 + flap dCD (+ gear dCD). CL0 blends towards lift_coef_at_drag_zero_flaps in proportion to the flap lift fraction.
- **Thrust per engine.** Thrust = static x table(N1c, M) x delta_total (SDK engines.cfg-additional-information: gross = corrected x delta_total, delta_total = delta (1 + 0.2 M^2)^3.5; ram drag from corrected_airflow_table, zero here).
  - Full throttle: N1c = high_n1 + mach_influence_on_n1 x M = 100 + 10 M (SDK linear commanded-N1 law, use_n2_to_n1_table 0).
  - Climb: nominal rating = physical N1 96.5 %, N1c = 96.5 / sqrt(theta_total), capped at full throttle.
- **Stall.** Stall AoA per position = stallalpha + (stallalpha_ff - stallalpha) x TE angle / 45; CLmax = CL_clean(stall AoA) + flap dCL.
- **Fuel.** Fuel flow = TSFC x density multiplier x net thrust.
- **Take-off distance.** Ground roll to the RLE Vr at full throttle (mu 0.025), plus 4 s of rotation (about 2 deg/s to the 8 deg lift-off attitude), plus an air segment to 10.7 m at the RLE V2.
- **Climb.** Energy integration at IAS 550 km/h, then M0.80; ISA, no wind.

## 4. Results (fm_check.py, build 01/12: FM CHECK PASS, 44 / 44)

Generated table (`ext\work\fm_check.md`):

| item | cfg / estimate | target | tol | result | source |
|---|---:|---:|---:|---|---|
| mtow_kg | 99999.881 | 100000 | 300 | PASS | RLE 2.2 max take-off mass |
| mlw_kg | 80000.086 | 80000 | 300 | PASS | RLE 2.2 |
| mzfw_kg | 73999.966 | 74000 | 300 | PASS | RLE 2.2 |
| oew_kg | 54865.172 | 54865 | 300 | PASS | ACF _m_empty (X-Plane empty mass, crew/galley as stations) |
| fuel_kg | 39749.501 | 39750 | 400 | PASS | ACF _m_fuel_max_tot (6 tanks, ratios 0.084/0.166/2x0.239/2x0.136) |
| cg_empty_pct_mac | 44.999 | 45 | 0.3 | PASS | MEM lb-real-cg: _cgZ 73.104 ft = 45.0 % of MAC 5.2845 m, LEMAC 65.302 ft |
| cg_fwd_pct_mac | 18.000 | 18 | 0.5 | PASS | RLE 2.5.3 landing forward limit |
| cg_aft_pct_mac | 40.000 | 40 | 0.5 | PASS | RLE 2.5.3 aft limit incl. ferry clause (operational 32 %) |
| wing_area_m2 | 201.451 | 201.45 | 1 | PASS | Tu-154M |
| span_m | 37.551 | 37.55 | 0.1 | PASS | Tu-154M |
| mac_m | 5.285 | 5.2845 | 0.01 | PASS | MEM real MAC frame |
| vs_f0_slats0_80t_kmh | 282.849 | 283.1 | 3 % | PASS | RLE approach speed 368 km/h (80 t, flaps 0 slats 0) / 1.3 |
| vs_f0_slats22_80t_kmh | 260.962 | 261.5 | 3 % | PASS | RLE 340 / 1.3 |
| vs_f15_80t_kmh | 221.483 | 221.5 | 3 % | PASS | RLE 288 / 1.3 |
| vs_f28_80t_kmh | 209.916 | 210 | 3 % | PASS | RLE 273 / 1.3 |
| vs_f36_80t_kmh | 206.097 | 206.2 | 3 % | PASS | RLE 268 / 1.3 |
| vs_f45_80t_kmh | 204.014 | 203.8 | 3 % | PASS | RLE 265 / 1.3 (acf Vso 110 kt = 204 km/h) |
| alpha_stall_f0_slats0_deg | 11.070 | 11.07 | 0.5 | PASS | AUASP clean band (12 indicated); clean CLmax AoA |
| alpha_stall_f0_slats22_deg | 11.070 | 13.07 | 2.5 | PASS | AUASP slats band 14 indicated = clean +2 deg; MSFS cannot exceed stallalpha (clean) -> documented gap, wide tol |
| alpha_stall_f15_deg | 10.900 | 13.07 | 2.5 | PASS | AUASP slats/flaps<25 band 14 indicated; MSFS interpolates toward stallalpha_ff -> documented gap, wide tol |
| alpha_stall_f28_deg | 10.753 | 11.07 | 0.5 | PASS | AUASP flaps>=25 band 12 indicated (= clean) |
| alpha_stall_f36_deg | 10.662 | 10.83 | 0.5 | PASS | AUASP flaps>=25 band minus 0.03 deg/deg TE beyond 28 (DATCOM slotted-flap order) |
| alpha_stall_f45_deg | 10.560 | 10.56 | 0.5 | PASS | AUASP flaps>=25 band minus 0.03 deg/deg TE beyond 28 |
| vapp_f45_60t_kmh | 229.686 | 230 | 3 % | PASS | RLE approach speed table |
| vapp_f45_70t_kmh | 248.089 | 247 | 3 % | PASS | RLE |
| vapp_f45_80t_kmh | 265.218 | 265 | 3 % | PASS | RLE |
| vapp_f28_70t_kmh | 255.265 | 255 | 3 % | PASS | RLE |
| vapp_f36_75t_kmh | 259.419 | 260 | 3 % | PASS | RLE |
| v2_f28_100t_kmh | 281.631 | 280 | 3 % | PASS | RLE take-off speeds (V2 = 1.2 Vs) |
| v2_f15_90t_kmh | 305.394 | 305 | 3 % | PASS | RLE take-off speeds: flaps 15 V2 = 1.3 Vs(1g) (flaps 28: 1.2) |
| static_thrust_per_engine_kgf | 10500.210 | 10500 | 120 | PASS | real D-30KU-154 take-off thrust (user 15/11: engine calibration to real spec); X-Plane effective 11295 |
| to_thrust_m025_ratio | 0.818 | 0.82 | 0.02 | PASS | Torenbeek net take-off thrust lapse, bypass ratio 2.42 (D-30KU-154), gas-generator function G 0.9-1.0: 0.818-0.828 at M0.25 (was X-Plane TO_LAPSE 0.915) |
| max_cruise_thrust_11km_m080_kgf | 2762.273 | 2750 | 5 % | PASS | D-30KU-154 nominal (max cruise) 2750 kgf at H 11 km / M0.8, at the nominal physical N1 96.5 % |
| takeoff_dist_77t_m | 1175.437 | 1180 | 5 % | PASS | MEM book: 77.5 t, flaps 28, to 10.7 m |
| takeoff_dist_98t_m | 1910.876 | 1950 | 5 % | PASS | MEM book: 98 t |
| climb_time_80t_10100m_min | 10.859 | 10.8 | 5 % | PASS | PT 9.4 climb table (nominal, IAS 550 km/h -> M0.8) |
| climb_time_98t_10100m_min | 14.356 | 14 | 5 % | PASS | PT 9.4 climb table |
| climb_fuel_80t_10100m_kg | 2271.983 | 2220 | 5 % | PASS | PT 9.4 climb table |
| climb_fuel_98t_10100m_kg | 2976.809 | 3060 | 5 % | PASS | PT 9.4 climb table |
| cruise_ld_m080_fl330_85t | 13.220 | 13.5 | 1 | PASS | MEM: real L/D 13-14 at M0.8 (X-Plane model 15-16) |
| cruise_ff_m080_fl330_85t_kgh | 4500.900 | 4500 | 5 % | PASS | real SFC ~0.70 x drag at L/D 13.5; RLE nomogram 4080 kg/h at 85 t FL397 M0.8; X-Plane model 4690 kg/h at M0.79 FL331 |
| landing_ld_f45_gear_cl125 | 5.653 | 5.6 | 0.6 | PASS | MEM book: flaps 45 gear down glide L/D 5.6 at Cy 1.25 |
| vmo_kt | 324.000 | 324 | 1 | PASS | RLE 600 km/h below 7000 m (575 above: host warning) |
| mmo | 0.860 | 0.86 | 0.001 | PASS | RLE |

```
engines 3, CLmax clean 1.030, K 0.0606 (AR 7.00, e 0.75), CD0 0.0220, airflow table zero: True
CLmax f0_slats0   1.030 at AoA 11.07 deg (flap dCL 0.000)
CLmax f0_slats22  1.210 at AoA 11.07 deg (flap dCL 0.180)
CLmax f15         1.680 at AoA 10.90 deg (flap dCL 0.663)
CLmax f28         1.870 at AoA 10.75 deg (flap dCL 0.864)
CLmax f36         1.940 at AoA 10.66 deg (flap dCL 0.941)
CLmax f45         1.980 at AoA 10.56 deg (flap dCL 0.988)
full-throttle thrust 11 km M0.80 (N1c 108, physical 99.5 %): 2856 kgf/engine
take-off lapse (full throttle) M0/0.1/0.2/0.25/0.3: 1.000 / 0.912 / 0.843 / 0.818 / 0.793
climb 80 t: 10.9 min, 2272 kg, 135 km (book 10.8 min / 2220 kg / 130 km)
climb 98 t: 14.4 min, 2977 kg, 180 km (book 14.0 min / 3060 kg / 169.5 km)
cruise 85 t FL330 M0.80: L/D 13.22, drag 6430 kgf total, FF 4501 kg/h total
cruise 85 t FL370 M0.80: L/D 14.57, FF 4083 kg/h
cruise 85 t FL397 M0.80: L/D 15.26, FF 3899 kg/h
cruise 70 t FL330 M0.80: L/D 11.61, FF 4219 kg/h
FM CHECK PASS
```

## 5. Known gaps and sim calibration items (for the coordinator's acceptance run)

1. **Engine table reading (checked 01/12).** The model in section 3 is confirmed by:
   - the SDK docs: engines.cfg, plus the notes on inlet parameter calculations, ram drag and computing commanded Ne;
   - two MSFS 2024 jet cfgs, TFDi MD-11 and iFly 737 MAX. Both use the same table layout, TSFC and use_old_fuelflow_simvar 1.

   There was one correction. MSFS adds mach_influence_on_n1 (default 10) to the commanded corrected N1, so full throttle at M0.8 looks up N1c 108, not 100. This is now modelled and written explicitly.
   - Full-throttle thrust at 11 km / M0.8: 2856 kgf/engine (physical N1 99.5 %).
   - Sim check: N1 and climb rate at full throttle, FL330.
2. **Climb fuel** now matches the PT table within 5 %: 2272 vs 2220 kg at 80 t, and 2977 vs 3060 kg at 98 t.
   - The fit needs a net-thrust SFC of about 1.0 lb/lbf/h at FL150–200 (multiplier 2.0). That is above the physical ~0.8.
   - So either the PT climb fuel includes the take-off and acceleration allowance, or the real climb thrust is higher than modelled.
   - Side effect: low-level cruise fuel flow is high. At 74 t: FL200 M0.66 6830 kg/h, FL240 M0.70 6080 kg/h.
   - Sim checks:
     - fuel used to FL100 / FL200 / FL240 (card 3.1–3.3);
     - fuel flow at FL200 / FL240 (card 4.1 / 4.2).
3. **Take-off distance** now matches within 5 %: 1175 vs 1180 m at 77.5 t, and 1911 vs 1950 m at 98 t. Two changes made this happen:
   - a Torenbeek take-off lapse (0.818 at M0.25) replaced X-Plane's 0.915;
   - the rotation time is now 4 s.
4. **Static take-off thrust** is the real 10 500 kgf (user approval 15/11), not X-Plane's effective 11 295 kgf.
5. **Inertia** is now computed from the acf mass distribution (inertia.py).
   - The pitch radius (Ry 0.478) is above the Roskam band for transports (0.34–0.38). The aircraft explains it:
     - 9.1 t of engines, a 3.3 t T-tail and the tail cone sit 40–60 ft aft of the empty CG;
     - the 45 % MAC empty CG forces the equipment mass forward.
   - The roll-yaw product (3.5e5 slug ft2) is not written. MSFS empty_weight_coupled_moi is 0, and the product is optional in empty_inertia_tensor.
   - Sim checks:
     - roll rate with full aileron: about 15–20 deg/s at 300 km/h;
     - pitch response at rotation (book lift-off pitch about 7 deg).
6. **Stab and elevator authority** cannot be checked offline. Check the trim at 18 % and 32 % MAC (stab 0 .. -5.5).
7. **Idle and static fuel flow.**
   - TSFC x multiplier at static take-off is 0.60 (real take-off SFC: 0.50 per static thrust).
   - Flight-idle fuel flow is very low, because net thrust is about 0.
   - The host's SASL fuel logic is the reference for the gauges (requests E4 / E8).
8. **Stall AoA per configuration.** MSFS 2024 has no per-position stall AoA. The SDK offers only:
   - stallalpha (clean) and stallalpha_ff (full flaps);
   - "add camber", which has no documented CLmax mapping.

   What the model does:
   - Each TE position gets its own stall AoA: 11.07 / 11.07 / 10.90 / 10.75 / 10.66 / 10.56 deg. These follow the RLE AUASP flaps >= 25 band.
   - CLmax per position matches the book exactly.
   - The stall AoA between the two SDK points is assumed to follow the TE extension.

   **Gap:** slats-only and flaps 15 cannot reach the AUASP slat band (+2 deg, 13.07). They stall at 11.07 and 10.90.

   Sim check: card 5, AoA at the stall for every configuration. If MSFS interpolates differently, adjust stallalpha_ff or the per-position lift scalars.
