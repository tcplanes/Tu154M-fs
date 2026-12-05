# Tu-154M (tu154) MSFS flight-model sim test card

**Who and when:** the coordinator, during the single acceptance run.

**Expected values** come from `ext\tools\fm_check.py` (ISA, no wind) and the RLE.

**Flights:**
- short circuits only (user rule): EPWA-EPLL, then EPWA-EPMO if time allows;
- no closed airports;
- close MSFS afterwards, following the coordinator's lock procedure.

Record every value in the **measured** column and return the card to EXT. Calibration is offline: EXT tunes `gen_simobject.py` tables from the measurements.

## 0. Setup

| item | setting |
|---|---|
| aircraft / livery | Tupolev Tu-154M (tu154), livery **Blank** (green cockpit) |
| weather | clear skies, ISA, wind calm (fixed weather) |
| payload | default stations (ZFW about 68.5 t, CG 24 % MAC) |
| fuel | 8 000 kg (Center1 tank 1 = 3 300, LeftMain/RightMain tank 2 = 2 350 each) |
| take-off mass | about 76.5 t |
| start | EPWA parking (cold-and-dark or ready-to-taxi) |
| host | note whether L:T154_HOST_READY = 1. If it is 0, the stock-SimVar fallbacks drive the exterior and the FM is pure MSFS. |

## 1. On the ground (EPWA apron)

| # | check | expected | measured |
|---|---|---|---|
| 1.1 | W&B page: empty mass / CG | 54 865 kg / 45.0 % MAC | |
| 1.2 | W&B page: CG with the default load and 8 t fuel | about 24–26 % MAC (within the 18–40 % MSFS limits) | |
| 1.3 | static attitude: PLANE PITCH DEGREES | about +0.2 deg (level); no tail sit, no bounce | |
| 1.4 | gear: wheels on the ground (outside view), struts slightly compressed, bogies level | tyres touch the ground, no float or sink | |
| 1.5 | views (cameras.cfg, 13 CKPT stations): Captain / FO / Navigator / Flight Engineer / Overhead / Pedestal / UNS-1 CDU 1 / FE Panel / Main Panel / UNS-1 CDU 2 / consoles | eye inside the cockpit, about 4.5 m above ground; FE looks right; UNS-1 CDU 2 view shows the pedestal CDU (UNS mode) | |
| 1.6 | exterior lights: nav, beacon, wing landing lights (LIGHT LANDING:1), nose taxi (TAXI:1) and turn-off (TAXI:2) | lights at the wing tips, tail, fin top and belly, wing roots, nose gear | |
| 1.7 | idle thrust (all 3 at idle): drift on dry concrete with brakes off | slow creep, about 415 kgf/engine static idle | |
| 1.8 | taxi: full tiller turn | nose wheel 63 deg, 180 deg turn on a 45 m taxiway | |

## 2. Take-off EPWA runway 29 (or the active runway), flaps 28

**Configuration:**
- slats 22 + flaps 28 (handle position 3);
- stabiliser per CG: about 3 (MSFS elevator trim slightly nose-up);
- take-off thrust: full throttle (corrected N1 100).

| # | check | expected (76.5 t) | measured |
|---|---|---|---|
| 2.1 | V1 / Vr / V2 (RLE, f28) | 212 / 222 / 247 km/h IAS (115 / 120 / 133 kt) | |
| 2.2 | stall speed f28 (1 g) | 205 km/h | |
| 2.3 | distance to 10.7 m | about 1150 m (estimate; book 77.5 t: 1180 m) | |
| 2.4 | rotation: pitch at lift-off / pull needed | about 7 deg; normal pull, no tail strike (tail scrape at about 13.8 deg) | |
| 2.5 | static thrust per engine (MSFS TURB ENG JET THRUST at 0 kt) | 10 500 kgf (23 150 lbf) | |
| 2.6 | thrust at 250 km/h, full throttle | 0.84 x static = 8 830 kgf (Torenbeek lapse) | |

## 3. Climb (nominal rating, IAS 500–550 km/h)

**Configuration:**
- after take-off: gear up, flaps 28 → 15 at 300 km/h, then 0 at 360 km/h, slats at 400 km/h;
- nominal rating: N1 about 96 % physical.

| # | check | expected (76.5 t, ISA) | measured |
|---|---|---|---|
| 3.1 | time 0 → FL100 (3048 m) at 550 km/h | 2.1 min, 546 kg fuel | |
| 3.2 | time 0 → FL200 | 5.0 min, 1 260 kg fuel | |
| 3.3 | time 0 → FL240 | 6.4 min, 1 570 kg fuel | |
| 3.4 | rate of climb passing FL100 | about 4 000–5 000 fpm (energy estimate) | |
| 3.5 | flap overspeed: no MSFS damage below the Vfe (420 / 360 / 330 / 300 km/h) | flaps survive inside the limits | |

## 4. Cruise (EPWA-EPLL: FL200–240, about 15 min)

| # | check | expected (about 74 t) | measured |
|---|---|---|---|
| 4.1 | FL200 M0.66: total fuel flow / N1 | 6 830 kg/h (L/D 10.8; climb-fitted multiplier, FM_VALIDATION 5.2) | |
| 4.2 | FL240 M0.70: total fuel flow | 6 080 kg/h (L/D 11.3) | |
| 4.3 | full throttle at FL240: speed rises to VMO; overspeed warning at 324 kt (600 km/h) | barber pole at 324 kt below 7000 m | |
| 4.4 | Mach trim / drag rise: level at FL240, full power | no sudden pitch-down below M0.86 | |
| 4.5 | **optional, only if a longer leg is flown:** FL330 M0.80 at 85 t | 4 500 kg/h; full throttle about 2 860 kgf/engine (N1 about 99.5 %) | |

## 5. Stall series (FL150, gear up, idle, 1 kt/s deceleration)

Note the mass at the start of the series. Expected Vs(1 g) in km/h IAS:

| config | 70 t | 72 t | 74 t | measured (mass) |
|---|---|---|---|---|
| flaps 0, slats 0 | 265 | 268 | 272 | |
| slats 22 only | 244 | 248 | 251 | |
| flaps 15 | 207 | 210 | 213 | |
| flaps 28 | 196 | 199 | 202 | |
| flaps 45 | 191 | 194 | 196 | |

Also record:
- stall behaviour (wing drop / pitch break);
- AoA at the stall. Model: 11.07 (flaps 0, slats 0 and slats only), 10.90 (f15), 10.75 (f28), 10.56 (f45) deg; AUASP reference: slats / f15 about 2 deg higher (FM_VALIDATION section 5.8).

## 6. Approach and landing EPLL runway 25 (or the active runway), flaps 45

| # | check | expected (about 72 t) | measured |
|---|---|---|---|
| 6.1 | Vapp f45 (RLE table) | 252 km/h IAS (136 kt) | |
| 6.2 | pitch attitude on a 3 deg glide path at Vapp | about +1 to +3 deg (model; real about 4 deg) | |
| 6.3 | N1 on the glide path, gear down, f45 | about 75–80 % (glide L/D 5.6 at CL 1.25) | |
| 6.4 | trim (stab) on approach | within the range, no full nose-up | |
| 6.5 | flare / touchdown: main bogies first, nose lowers smoothly; no bounce | | |
| 6.6 | spoilers on the ground (MSFS ground spoilers 70 deg) + reversers 1 and 3 only | engine 2 never reverses (host) | |
| 6.7 | landing roll with medium braking | about 1 100 m | |

## 7. EPLL → EPMO (optional second leg, same checks 2–6)

Mainly check repeatability at a lower mass (about 70 t), and the engine-out handling:
- at a safe altitude, idle engine 1;
- rudder needed at V2 + 20 km/h;
- no uncontrollable yaw (side engines are close to the centreline).

## 8. Return to EXT

Return:
- the filled card;
- screenshots for 1.3, 1.4 and 6.2;
- the MSFS FPS of the exterior (spot view, LOD0 → LOD2).

EXT then adjusts these, offline only:
- the thrust table;
- the TSFC density table;
- the flap scalars and stallalpha_ff;
- the static compressions;
- the inertia.
