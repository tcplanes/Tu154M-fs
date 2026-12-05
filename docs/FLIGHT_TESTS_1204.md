# Flight-model tests 04/12 (overnight, MSFS 2024)

Seven test iterations flown in the sim. Each change to `flight_model.cfg` needed a full MSFS restart. All values are in `tools/fm_tune_values.json` (applied by `tools/fm_tune_1204.js`); the cfg as it was before tonight is backed up in `Documents\Tu154M_MSFS_backup_0410_comp\fm_1204_orig`.

**Targets:**
- **Book:** Tu-154M flight manual figures at 77.5 t.
- **XP:** the current Tu-154M (tu154-M) in X-Plane 12, measured with the same method.

**Method:** scripted flights over CDP with failures disabled (`failures_enabled=0`, restored to 1 afterwards):
- decelerating level sweeps to the stall;
- steady trim points (level, 3° glide, full-thrust climb);
- scripted takeoffs at EPWA runway 29.

## Final state (iteration 7)

| Test | MSFS now | Target | |
|---|---|---|---|
| Clean stall 1 g, 77.4 t | 280 km/h | book 280 | ✓ |
| Clean CL at 5° / 7° | 0.46 / 0.57 | XP 0.434 / ≈0.555 | ✓ |
| Clean L/D max | 17.2 | book 16.5 | +4 % |
| Flap 28 CL at 9° | 1.336 | XP 1.344 | ✓ |
| Flap 28 stall | 218 km/h | book 208.5 | +4.6 % |
| Flap 28 L/D (level, 300 km/h) | 6.5 | book 7.0 | ✓ |
| Flap 45 + gear stall | 200.7 km/h | book 203.5 | ✓ |
| Flap 45 + gear CL at 4° | ≈1.21 | XP 1.235 | ✓ |
| Flap 45 + gear L/D | 5.4 to 6.7 | book 5.6 | ✓ |
| Takeoff 77.5 t, flap 28: VR / lift-off | 223.6 / 239.4 km/h at 932 m, α 3.8 | XP 223 / 254.5 km/h at 904 m, α 3.7 | lift-off 6 % slower |
| Takeoff: 10.7 m height | 1313 m | XP 1137 m | |
| Spool-up, idle to 95 % thrust | 16.3 s | | |
| Approach, 74 t, flap 45 + gear, 264 km/h, 3° | pitch −0.1°, α 2.9, N1 81 %, L/D 5.5 | book L/D 5.6 | ✓ |
| Climb, 85 t, FL100, 543 km/h, full thrust | 25.5 m/s | | thrust/drag consistent |
| Cruise, 89.2 t, FL330, M0.807 | L/D 13.6, N1 86.6 %, thrust 6.5 t, FF 4.6 t/h | book L/D 12.4 | +10 % |
| Cruise, M0.834 | L/D 9.4, N1 96 % | | steep drag rise above M0.81 |
| Taxi, 88 t | breakaway ≈900 kgf per engine; idle roll stops from 25 km/h in ≈100 s | | plausible, no change |

## What was changed

| Key | Before | Now |
|---|---|---|
| `lift_coef_aoa_table` (0 to 12°) | generator | −0.03 between 0° and 12°; CLmax unchanged |
| `[FLAPS.0] lift_scalar` | 1.2732 | 1.0 |
| `parasite_drag_scalar` | 1.0 | 1.10 |
| `induced_drag_scalar` | 1.0 | 1.85 (little effect) |
| `engines.cfg` `fuel_flow_controller_p` / `_i` | 0.2 / 0.01 | 0.5 / 0.04 (spool-up) |
| ground-effect table, flap position values | | unchanged (generator values) |

## What MSFS actually responds to (measured)

- **`flaps-position.N` lift and drag values:** no visible effect. Changes of 2–15 % gave identical CL and CD.
- **`[FLAPS.N]` section `lift_scalar`:** works.
- **`parasite_drag_scalar`:** works and scales CD0 about linearly. It barely changed cruise drag at M0.80.
- **`induced_drag_scalar`:** almost no effect on the measured induced-drag factor k.
- **Ground-effect boost:** raising the table to 1.20 made the aircraft lift off by itself at VR, at α 1.4.
- **Drag above M0.81:** MSFS adds its own steep rise beyond `drag_coef_zero_lift_mach_tab`.
- **Failures:** an overspeed flap failure (flaps stuck at 45) spoiled the first flap-28 baseline. Disable failures before flight-model tests.

## Still open

- **Flap 15:** sweep entries were not valid (sweep script); flap 15 is unverified.
- **Cruise L/D:** 10 % above the book. Parasite drag does not reach it; the next knob to try is the Mach drag table or `drag_coef_zero_lift`.
- **Takeoff lift-off speed:** 6 % below XP; rotation and lift-off distance are close.
- **98 t takeoff and climb fuel/time:** not flown yet (book 98 t takeoff run 1950 m; 80 t to 10,100 m in 10.8 min with 2220 kg of fuel).
