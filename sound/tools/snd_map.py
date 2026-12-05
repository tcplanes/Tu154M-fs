"""SCSND: the Tu-154M MSFS sound table (hand-made from sound/inventory.csv + the extracted FMOD bank).

Sources
  S:<rel>   xp154 plugins/sasl/data/modules/Custom Sounds/<rel> (what the SASL modules play)
  F:<name>  sound/extract/wav/<name>.wav (xp154 fmod/Master Bank.bank, FSB5 -> ogg -> wav)
  E:<name>  xp154 plugins/sasl/data/modules/Custom Module/efb_win/sounds/<name>.wav

Sound kinds
  native   MSFS-driven category (engine presets / transitions, wind, ground, misc): no slot, no HOST work
  simvar   SimVarSounds on a MSFS SimVar (rain, cockpit wind, reversers): one custom slot
  shot     one-shot on L:T154SND_<id>: plays every time the value changes (HOST adds 1 per playSample)
  loop     loop on L:T154SND_<id>_LP: plays while 1 (HOST: 1 while the SASL sample plays looped)

Slot classes (12 slots each, WaveData WwiseEvents): cs custom_sound, in custom_instrument_sound, mi custom_misc_sound,
ra custom_rattle_sound, gr custom_ground_sound, rn custom_rain_sound, cw custom_warning_cockpit_sound,
hs custom_warning_headset_sound.  prio: 1 must have a slot of its own ... 3 may share a slot (VERIFY in the sim).
"""

ENGINES = (1, 2, 3)      # D-30KU-154: 1 left pod, 2 centre (S-duct), 3 right pod; reversers on 1 and 3


def n2(i):
    return 'TURB ENG N2:%d' % i


def n1(i):
    return 'TURB ENG N1:%d' % i


def curve(simvar, units, pts):
    return dict(simvar=simvar, units=units, pts=pts)


def engine_sounds():
    """EngineSoundPresets / Transitions per engine (native, driven by the MSFS engine state + N1/N2 SimVars).
    The SASL engines_sound.lua / engine_whine.lua samples and the FMOD engines_m events are replaced by these."""
    out = []
    for i in ENGINES:
        side = 'left' if i == 1 else ('right' if i == 3 else 'left')
        out += [
            dict(id='eng%d_ext_idle' % i, src='F:out_idle_%s' % side, kind='native', cat='EngineSoundPresets',
                 event='Combustion', engine=i, view='Outside', fsd=60,
                 vol=curve(n2(i), 'percent', [(30, 0), (55, 80), (75, 100), (90, 60), (100, 45)]),
                 pitch=curve(n2(i), 'percent', [(50, 0.85), (75, 1.0), (100, 1.25)])),
            dict(id='eng%d_ext_high' % i, src='S:engines/out_high_%s.wav' % side, kind='native', cat='EngineSoundPresets',
                 event='Combustion', suffix='_high', engine=i, view='Outside', fsd=80,
                 vol=curve(n1(i), 'percent', [(55, 0), (75, 55), (90, 90), (100, 100)]),
                 pitch=curve(n1(i), 'percent', [(55, 0.9), (100, 1.1)])),
            dict(id='eng%d_ext_behind' % i, src='F:out_behind_left_m', kind='native', cat='EngineSoundPresets',
                 event='Combustion', suffix='_behind', engine=i, view='Outside', fsd=80,
                 vol=curve(n1(i), 'percent', [(40, 0), (70, 40), (100, 100)]), cone=dict(heading=180, inner=90, outer=200, vol=3000)),
            dict(id='eng%d_int' % i, src='F:inn_middle_%s' % side, kind='native', cat='EngineSoundPresets',
                 event='Combustion', suffix='_int', engine=i, view='Inside',
                 vol=curve(n2(i), 'percent', [(30, 0), (55, 45), (80, 60), (100, 75)]),
                 pitch=curve(n2(i), 'percent', [(50, 0.9), (100, 1.2)])),
            dict(id='eng%d_whine' % i, src='S:engines/whine_%s.wav' % side, kind='native', cat='EngineSoundPresets',
                 event='JetWhine', engine=i, view='All',
                 vol=curve(n2(i), 'percent', [(15, 0), (40, 40), (70, 60), (100, 45)]),
                 pitch=curve(n2(i), 'percent', [(15, 0.5), (60, 0.9), (100, 1.3)])),
            dict(id='eng%d_starter_int' % i, src='F:starter2', kind='native', cat='EngineSoundPresets',
                 event='Starter', engine=i, view='Inside', vol=curve(n2(i), 'percent', [(0, 70), (30, 80), (45, 50), (50, 20)])),
            dict(id='eng%d_starter_ext' % i, src='F:out_starter_left_m', kind='native', cat='EngineSoundPresets',
                 event='Starter', suffix='_ext', engine=i, view='Outside', fsd=40),
            dict(id='eng%d_windmill' % i, src='S:new_snds/engine_howl.wav', kind='native', cat='EngineSoundPresets',
                 event='NonCombustion', engine=i, view='All',
                 vol=curve('AIRSPEED TRUE', 'knots', [(40, 0), (120, 30), (300, 60)]),
                 pitch=curve('AIRSPEED TRUE', 'knots', [(40, 0.6), (300, 1.2)])),
            dict(id='eng%d_lightoff' % i, src='S:engines/kvd_start_inn_L.wav', kind='native', cat='EngineSoundTransitions',
                 event='eng%d_combustion_start' % i, state=('Start', 'On'), engine=i, view='Inside'),
            dict(id='eng%d_shutdown' % i, src='S:engines/XBBN2SHUT.wav', kind='native', cat='EngineSoundTransitions',
                 event='eng%d_shutdown' % i, state=('On', 'Off'), engine=i, view='All'),
        ]
    return out


# id, src, kind, cls, prio, view, extra
_T = [
    # ---------------- clicks (one per click type; captain / FO variants merged, MSFS positions them)
    ('clk_metal', 'S:metal_switch.wav', 'shot', 'cs', 1, 'Inside'),
    ('clk_metal2', 'S:metal_switch2.wav', 'shot', 'cs', 1, 'Inside'),
    ('clk_plastic', 'S:plastic_switch.wav', 'shot', 'cs', 1, 'Inside'),
    ('btn_plastic', 'S:plastic_btn.wav', 'shot', 'cs', 1, 'Inside'),
    ('clk_cap', 'S:cap.wav', 'shot', 'cs', 1, 'Inside'),
    ('clk_rot', 'S:rot_click.wav', 'shot', 'cs', 1, 'Inside'),
    ('clk_rot_big', 'S:rot_click_big.wav', 'shot', 'cs', 2, 'Inside'),
    ('btn_small', 'S:com.wav', 'shot', 'cs', 1, 'Inside'),
    ('absu_up', 'S:absu_up.wav', 'shot', 'cs', 1, 'Inside'),
    ('absu_dn', 'S:absu_dn.wav', 'shot', 'cs', 1, 'Inside'),
    ('clk_ark', 'S:ark_mid.wav', 'shot', 'cs', 2, 'Inside'),
    ('gear_lever', 'S:geal_lvr.wav', 'shot', 'cs', 1, 'Inside'),
    ('flap_lever', 'S:flaps_hnd.wav', 'shot', 'in', 1, 'Inside'),
    ('throttle_click', 'S:throttle_click_L.wav', 'shot', 'in', 2, 'Inside'),
    ('park_on', 'S:parking_on.wav', 'shot', 'in', 1, 'Inside'),
    ('park_off', 'S:parking_off.wav', 'shot', 'in', 1, 'Inside'),
    ('trim_click', 'S:trimm_up.wav', 'shot', 'in', 2, 'Inside'),
    ('bat_click', 'S:new_snds/bat_conn_L.wav', 'shot', 'in', 2, 'Inside'),
    ('rod', 'S:ROD_ON.wav', 'shot', 'in', 2, 'Inside'),
    ('knob_squeak', 'S:new_snds/lustra_skrip.wav', 'shot', 'in', 2, 'Inside'),
    ('fe_light', 'S:new_snds/lustra.wav', 'shot', 'in', 3, 'Inside'),
    ('yoke_move', 'S:new_snds/yoke_up.wav', 'shot', 'in', 3, 'Inside'),
    ('seat_move', 'S:new_snds/seat_move.wav', 'shot', 'in', 3, 'Inside'),
    ('table', 'S:new_snds/table.wav', 'shot', 'in', 3, 'Inside'),
    ('window_open', 'S:new_snds/window_open.wav', 'shot', 'mi', 2, 'All'),
    ('window_close', 'S:new_snds/window_close.wav', 'shot', 'mi', 2, 'All'),
    ('window_slide', 'S:new_snds/window_slide.wav', 'shot', 'mi', 3, 'All'),
    ('door_move', 'S:new_snds/door_move_L.wav', 'shot', 'mi', 2, 'All'),
    ('door_lock', 'S:new_snds/door_lock_L.wav', 'shot', 'mi', 2, 'All'),
    ('door_unlock', 'S:new_snds/door_unlock_L.wav', 'shot', 'mi', 3, 'All'),
    ('gear_lock', 'F:gear_lock', 'shot', 'gr', 1, 'All'),
    ('gear_shake', 'S:new_snds/gear_shake.wav', 'shot', 'gr', 2, 'Inside'),
    ('roll_thump', 'S:new_snds/roll_thump.wav', 'shot', 'gr', 2, 'Inside'),
    ('nvu_push', 'F:btn_press', 'shot', 'cs', 3, 'Inside'),
    ('nvu_release', 'F:btn_release', 'shot', 'cs', 3, 'Inside'),
    # ---------------- systems (motors, pumps, converters, fans, ground power)
    ('apu_int', 'S:engines/inn_apu_left.wav', 'loop', 'mi', 1, 'Inside'),
    ('apu_ext', 'F:out_apu_left', 'loop', 'mi', 1, 'Outside'),
    ('gpu_start', 'S:gpu_start_out.wav', 'shot', 'mi', 2, 'All'),
    ('gpu_run', 'S:gpu_run_out.wav', 'loop', 'mi', 2, 'All'),
    ('gpu_stop', 'S:gpu_stop_out.wav', 'shot', 'mi', 2, 'All'),
    ('refuel', 'S:new_snds/refuel.wav', 'loop', 'mi', 3, 'All'),
    ('inverters', 'S:inverters.wav', 'loop', 'ra', 1, 'Inside'),
    ('inverters_res', 'S:inverters_res_L.wav', 'loop', 'ra', 3, 'Inside'),
    ('po_start', 'S:new_snds/po_start.wav', 'shot', 'ra', 2, 'Inside'),
    ('po_run', 'S:new_snds/po_run.wav', 'loop', 'ra', 1, 'Inside'),
    ('po_stop', 'S:new_snds/po_stop.wav', 'shot', 'ra', 2, 'Inside'),
    ('pts_start', 'S:new_snds/pts_start.wav', 'shot', 'ra', 2, 'Inside'),
    ('pts_run', 'S:new_snds/pts_run.wav', 'loop', 'ra', 1, 'Inside'),
    ('tr_run', 'S:new_snds/tr_run.wav', 'loop', 'ra', 2, 'Inside'),
    ('vu6_start', 'S:new_snds/vu6_start_L.wav', 'shot', 'ra', 2, 'Inside'),
    ('vu6_run', 'S:new_snds/vu6_run_L.wav', 'loop', 'ra', 2, 'Inside'),
    ('dlt', 'S:new_snds/dlt.wav', 'loop', 'ra', 3, 'Inside'),
    ('dlt1', 'S:new_snds/dlt1.wav', 'loop', 'ra', 3, 'Inside'),
    ('gyro_agr72', 'S:new_snds/agr_72.wav', 'loop', 'in', 2, 'Inside'),
    ('eup53', 'S:new_snds/eup53_L.wav', 'loop', 'in', 3, 'Inside'),
    ('cockpit_fan', 'S:cockpit_fan.wav', 'loop', 'in', 1, 'Inside'),
    ('air_cond', 'S:air_noise.wav', 'loop', 'in', 1, 'Inside'),
    ('lights_noise', 'S:lights_noise.wav', 'loop', 'in', 3, 'Inside'),
    ('spu_noise', 'S:noise.wav', 'loop', 'in', 3, 'Inside'),
    ('clock_tick', 'S:acs_tik_tik.wav', 'loop', 'in', 3, 'Inside'),
    ('wiper_slow', 'S:new_snds/wiper_slow.wav', 'shot', 'rn', 2, 'All'),
    ('wiper_fast', 'S:new_snds/wiper_fast.wav', 'shot', 'rn', 2, 'All'),
    ('wiper_off', 'S:new_snds/wiper_off.wav', 'shot', 'rn', 3, 'All'),
    ('wiper_motor', 'S:new_snds/wiper_eng.wav', 'loop', 'rn', 2, 'Inside'),
    ('trim_motor', 'S:new_snds/trimm.wav', 'loop', 'gr', 2, 'Inside'),
    ('trim_motor_el', 'S:new_snds/trimm_EL.wav', 'loop', 'gr', 2, 'Inside'),
    ('trim_motor_rn', 'S:new_snds/trimm_RN.wav', 'loop', 'gr', 2, 'Inside'),
    ('feel_rn_run', 'S:new_snds/zagr_rn_run.wav', 'loop', 'gr', 3, 'Inside'),
    ('feel_rn_stop', 'S:new_snds/zagr_rn_stop.wav', 'shot', 'gr', 3, 'Inside'),
    ('feel_rv_run', 'S:new_snds/zagr_rv_run.wav', 'loop', 'gr', 3, 'Inside'),
    ('feel_rv_stop', 'S:new_snds/zagr_rv_stop.wav', 'shot', 'gr', 3, 'Inside'),
    ('deice_air', 'S:new_snds/deice_out.wav', 'loop', 'mi', 3, 'Outside'),
    ('fan_rattle', 'S:engines/fan_rattle_L.wav', 'loop', 'mi', 3, 'Outside'),
    ('starter_cutout_int', 'S:engines/inn_starter_cutout_L_new.wav', 'shot', 'mi', 2, 'Inside'),
    ('starter_cutout_ext', 'S:engines/out_starter_cutout_L_new.wav', 'shot', 'mi', 3, 'Outside'),
    ('gear_noise', 'S:new_snds/gear_noise.wav', 'loop', 'gr', 2, 'Inside'),
    ('elt_arm', 'S:new_snds/ARM406.wav', 'loop', 'cs', 3, 'Inside'),
    ('cabin_chime', 'S:new_snds/arm.wav', 'shot', 'cs', 3, 'Inside'),
    ('morse_dot', 'S:dot_MORSE.wav', 'shot', 'hs', 2, 'Inside'),
    ('morse_dash', 'S:dash_MORSE.wav', 'shot', 'hs', 2, 'Inside'),
    # ---------------- warnings (SSOS / AUASP sirens, gong, horns, tones, chimes)
    ('siren_long', 'S:long_siren.wav', 'loop', 'cw', 1, 'Inside'),
    ('siren_short', 'S:short_siren.wav', 'shot', 'cw', 1, 'Inside'),
    ('speaker_long', 'S:long_speaker.wav', 'loop', 'cw', 1, 'Inside'),
    ('speaker_short', 'S:short_speaker.wav', 'shot', 'cw', 1, 'Inside'),
    ('vbe_alarm', 'S:vbe_alarm.wav', 'shot', 'cw', 1, 'Inside'),
    ('kav_chime', 'S:kav_alert.wav', 'shot', 'cw', 1, 'Inside'),
    ('marker_gong', 'S:mrp_bell.wav', 'shot', 'cw', 1, 'Inside'),
    ('marker_gong2', 'S:mrp_bell2.wav', 'shot', 'cw', 1, 'Inside'),
    ('rv5_tone', 'S:rv5_tone.wav', 'shot', 'cw', 1, 'Inside'),
    ('smoke_alarm', 'S:new_snds/smoke_alarm.wav', 'loop', 'cw', 1, 'Inside'),
    ('absu_alarm', 'S:new_snds/absu_mode_chg.wav', 'shot', 'cw', 2, 'Inside'),
    # ---------------- EFB (laptop) UI sounds
    ('efb_tap', 'E:tap', 'shot', 'hs', 3, 'Inside'),
    ('efb_key', 'E:key', 'shot', 'hs', 3, 'Inside'),
    ('efb_notify', 'E:notify', 'shot', 'hs', 2, 'Inside'),
    ('efb_error', 'E:error', 'shot', 'hs', 3, 'Inside'),
    ('efb_startup', 'E:startup', 'shot', 'hs', 3, 'Inside'),
    ('efb_shutdown', 'E:shutdown', 'shot', 'hs', 3, 'Inside'),
]

TAWS_ENG = ['alt_1000', 'alt_200', 'alt_50', 'alt_500', 'check_alt', 'dont_sink', 'glideslope', 'pull_up', 'sink_rate',
            'terrain', 'terrain_ahead', 'too_low_flaps', 'too_low_gear', 'too_low_terrain']
TAWS_RUS = ['alt_10', 'alt_15', 'alt_150', 'alt_20', 'alt_25', 'alt_30', 'alt_40', 'alt_5', 'alt_50', 'alt_60', 'check_alt',
            'dont_sink', 'glideslope', 'pull_up', 'sink_rate', 'terrain', 'terrain_ahead', 'too_low_flaps', 'too_low_gear',
            'too_low_terrain']
TCAS = ['ajust_v_speed', 'clear_conflict', 'climb', 'climb_crossing', 'climb_now', 'descend', 'descend_crossing',
        'descend_now', 'increase_climb', 'increase_descend', 'maintain_crossing', 'maintain_v_speed', 'monitor_v_speed',
        'tcas_test_fail', 'tcas_test_passed', 'traffic']


def voices():
    """TAWS (eng / rus, one language at a time) + TCAS phrases: one-shots on the warning slots (prio 2 = the most
    urgent ones get a slot of their own while slots last, the rest share - VERIFY)."""
    urgent = {'pull_up', 'terrain', 'terrain_ahead', 'too_low_terrain', 'sink_rate', 'dont_sink', 'glideslope',
              'climb', 'descend', 'climb_now', 'descend_now', 'traffic', 'clear_conflict'}
    out = []
    for n in TAWS_ENG:
        out.append(('taws_eng_' + n, 'S:taws/eng/%s.wav' % n, 'shot', 'hs', 2 if n in urgent else 3, 'Inside'))
    for n in TAWS_RUS:
        out.append(('taws_rus_' + n, 'S:taws/rus/%s.wav' % n, 'shot', 'hs', 2 if n in urgent else 3, 'Inside'))
    for n in TCAS:
        out.append(('tcas_' + n, 'S:tcas/%s.wav' % n, 'shot', 'hs', 2 if n in urgent else 3, 'Inside'))
    return out


def sim_sounds():
    """SimVarSounds driven straight by MSFS SimVars (no HOST work)."""
    return [
        dict(id='wind_int', src='S:new_snds/ambient_wind_t154_left_inn.wav', kind='simvar', cls='rn', prio=1, view='Inside',
             simvar='AIRSPEED TRUE', units='knots', rng=(40, 2000),
             vol=curve('AIRSPEED TRUE', 'knots', [(40, 0), (150, 35), (300, 60), (450, 75)]),
             pitch=curve('AIRSPEED TRUE', 'knots', [(60, 0.85), (450, 1.2)])),
        dict(id='rain_int', src='S:new_snds/rain_inflight.wav', kind='simvar', cls='rn', prio=1, view='Inside',
             simvar='AMBIENT PRECIP RATE', units='millimeters of water', rng=(0.05, 1000),
             vol=curve('AMBIENT PRECIP RATE', 'millimeters of water', [(0, 0), (2, 40), (10, 80)])),
        dict(id='rain_window', src='F:rain_window', kind='simvar', cls='rn', prio=2, view='Inside',
             simvar='AMBIENT PRECIP RATE', units='millimeters of water', rng=(0.05, 1000),
             vol=curve('GROUND VELOCITY', 'knots', [(0, 70), (60, 40), (150, 0)])),
        dict(id='rain_ext', src='S:new_snds/rain_outside_L.wav', kind='simvar', cls='rn', prio=2, view='Outside',
             simvar='AMBIENT PRECIP RATE', units='millimeters of water', rng=(0.05, 1000)),
        dict(id='rev1_ext', src='S:engines/out_reverse_left.wav', kind='simvar', cls='mi', prio=1, view='Outside',
             simvar='TURB ENG REVERSE NOZZLE PERCENT:1', units='percent', rng=(10, 101),
             vol=curve('TURB ENG N1:1', 'percent', [(30, 30), (90, 100)])),
        dict(id='rev3_ext', src='S:engines/out_reverse_right.wav', kind='simvar', cls='mi', prio=1, view='Outside',
             simvar='TURB ENG REVERSE NOZZLE PERCENT:3', units='percent', rng=(10, 101),
             vol=curve('TURB ENG N1:3', 'percent', [(30, 30), (90, 100)])),
        dict(id='rev_int', src='S:engines/inn_reverse.wav', kind='simvar', cls='mi', prio=1, view='Inside',
             simvar='TURB ENG REVERSE NOZZLE PERCENT:1', units='percent', rng=(10, 101),
             vol=curve('TURB ENG N1:1', 'percent', [(30, 30), (90, 100)])),
    ]


def native_misc():
    """MSFS categories with fixed WwiseEvents (driven by the sim's own gear / doors / ground contact / wind)."""
    return [
        dict(id='wind_ext', src='S:wind.wav', kind='native', cat='WindSounds', event='WIND_SOUND', view='Outside', loop=True,
             vol=curve('AIRSPEED TRUE', 'knots', [(0, 0), (100, 40), (300, 80)])),
        dict(id='roll', src='S:new_snds/roll_asphalt.wav', kind='native', cat='GroundSounds', event='GROUND_ROLL', view='All', loop=True,
             vol=curve('GROUND VELOCITY', 'knots', [(1, 0), (20, 50), (120, 100)]),
             pitch=curve('GROUND VELOCITY', 'knots', [(1, 0.8), (150, 1.2)])),
        dict(id='td_nose', src='S:new_snds/touch_nose_asph.wav', kind='native', cat='GroundSounds', event='CENTER_TOUCHDOWN', view='All'),
        dict(id='td_left', src='S:new_snds/touch_main_asph.wav', kind='native', cat='GroundSounds', event='LEFT_TOUCHDOWN', view='All'),
        dict(id='td_right', src='S:new_snds/touch_main_asph.wav', kind='native', cat='GroundSounds', event='RIGHT_TOUCHDOWN', view='All'),
        dict(id='td_thump', src='S:new_snds/touchdown.wav', kind='native', cat='GroundSounds', event='AUX_TOUCHDOWN', view='Inside'),
    ]


def all_sounds():
    out = engine_sounds() + native_misc() + sim_sounds()
    for (i, src, kind, cls, prio, view) in _T + voices():
        out.append(dict(id=i, src=src, kind=kind, cls=cls, prio=prio, view=view))
    ids = [s['id'] for s in out]
    dup = {x for x in ids if ids.count(x) > 1}
    if dup:
        raise SystemExit('duplicate sound ids %s' % sorted(dup))
    return out


# ------------------------------------------------------------------ SASL sample file -> MSFS sound (contract)
# group (inventory.csv 'group', side variants merged) -> sound id, or 'native:<why>' / 'drop:<why>'
GROUP = {
    'metal_switch': 'clk_metal', 'metal_switch!': 'clk_metal', 'metal_switch!!': 'clk_metal', 'metal_switch!!!': 'clk_metal',
    'metal_switch_small': 'clk_metal', 'metal_switch2': 'clk_metal2', 'plastic_switch': 'clk_plastic',
    'plastic_btn': 'btn_plastic', 'plastic_btn!': 'btn_plastic', 'cap': 'clk_cap',
    'rot_click': 'clk_rot', 'tss_rot': 'clk_rot', 'TCAS_rot': 'clk_rot', 'cursmp': 'clk_rot', 'rot_click_big': 'clk_rot_big',
    'com': 'btn_small', 'new_snds/sd-67': 'btn_small', 'new_snds/sd-67_on': 'btn_small', 'TCAS_click': 'btn_small',
    'TCAS_release': 'btn_small', 'TCAS_press': 'btn_small', 'new_snds/fuel_click': 'btn_small', 'acs_btn': 'btn_small',
    'absu_up': 'absu_up', 'absu_dn': 'absu_dn', 'new_snds/absu_mode_chg': 'absu_alarm',
    'ark': 'clk_ark', 'ark_mid': 'clk_ark', 'ark_out': 'clk_ark', 'ark_inn': 'clk_ark',
    'geal_lvr': 'gear_lever', 'gear_emer': 'gear_lever', 'flaps_hnd': 'flap_lever', 'throttle_click': 'throttle_click',
    'parking_on': 'park_on', 'parking_off': 'park_off', 'trimm_up': 'trim_click', 'trimm_down': 'trim_click',
    'trimm_ctr': 'trim_click', 'new_snds/bat_conn': 'bat_click', 'new_snds/bat_disc': 'bat_click', 'new_snds/ppo': 'bat_click',
    'ROD_ON': 'rod', 'ROD_OFF': 'rod', 'new_snds/lustra_skrip': 'knob_squeak', 'new_snds/lustra': 'fe_light',
    'new_snds/yoke_up': 'yoke_move', 'new_snds/yoke_down': 'yoke_move', 'new_snds/seat_move': 'seat_move',
    'new_snds/table': 'table', 'new_snds/window_open': 'window_open', 'new_snds/window_close': 'window_close',
    'new_snds/window_slide': 'window_slide', 'new_snds/window_slide2': 'window_slide',
    'new_snds/door_move': 'door_move', 'new_snds/door_lock': 'door_lock', 'new_snds/door_closed': 'door_lock',
    'new_snds/door_unlock': 'door_unlock', 'new_snds/door_open': 'door_unlock', 'new_snds/door_close': 'door_lock', 'new_snds/door_open1': 'door_unlock',
    'gear_lock': 'gear_lock', 'new_snds/gear_shake': 'gear_shake', 'new_snds/roll_thump': 'roll_thump',
    'engines/inn_apu': 'apu_int', 'engines/out_apu': 'apu_ext',
    'gpu_start': 'gpu_start', 'gpu_start_inn': 'gpu_start', 'gpu_start_out': 'gpu_start',
    'gpu_run': 'gpu_run', 'gpu_run_inn': 'gpu_run', 'gpu_run_out': 'gpu_run',
    'gpu_stop': 'gpu_stop', 'gpu_stop_inn': 'gpu_stop', 'gpu_stop_out': 'gpu_stop', 'new_snds/refuel': 'refuel',
    'inverters': 'inverters', 'inverters_res': 'inverters_res', 'new_snds/po_start': 'po_start', 'new_snds/po_run': 'po_run',
    'new_snds/po_stop': 'po_stop', 'new_snds/pts_start': 'pts_start', 'new_snds/pts_run': 'pts_run', 'new_snds/tr_run': 'tr_run',
    'new_snds/vu6_start': 'vu6_start', 'new_snds/vu6_run': 'vu6_run', 'new_snds/dlt': 'dlt', 'new_snds/dlt1': 'dlt1',
    'new_snds/agr_72': 'gyro_agr72', 'new_snds/eup53': 'eup53', 'cockpit_fan': 'cockpit_fan', 'air_noise': 'air_cond',
    'lights_noise': 'lights_noise', 'noise': 'spu_noise', 'acs_tik_tik': 'clock_tick',
    'new_snds/wiper_slow': 'wiper_slow', 'new_snds/wiper_fast': 'wiper_fast', 'new_snds/wiper_off': 'wiper_off',
    'new_snds/wiper_eng': 'wiper_motor', 'new_snds/trimm': 'trim_motor', 'new_snds/trimm_EL': 'trim_motor_el',
    'new_snds/trimm_RN': 'trim_motor_rn', 'new_snds/zagr_rn_run': 'feel_rn_run', 'new_snds/zagr_rn_stop': 'feel_rn_stop',
    'new_snds/zagr_rv_run': 'feel_rv_run', 'new_snds/zagr_rv_stop': 'feel_rv_stop', 'new_snds/deice_out': 'deice_air',
    'engines/fan_rattle': 'fan_rattle', 'engines/inn_starter_cutout_L_new': 'starter_cutout_int',
    'engines/inn_starter_cutout_R_new': 'starter_cutout_int', 'engines/out_starter_cutout_L_new': 'starter_cutout_ext',
    'engines/out_starter_cutout_R_new': 'starter_cutout_ext', 'new_snds/gear_noise': 'gear_noise',
    'new_snds/ARM406': 'elt_arm', 'new_snds/arm': 'cabin_chime', 'dot_MORSE': 'morse_dot', 'dash_MORSE': 'morse_dash',
    'long_siren': 'siren_long', 'short_siren': 'siren_short', 'long_speaker': 'speaker_long', 'short_speaker': 'speaker_short',
    'vbe_alarm': 'vbe_alarm', 'kav_alert': 'kav_chime', 'mrp_bell': 'marker_gong', 'mrp_bell2': 'marker_gong2',
    'rv5_tone': 'rv5_tone', 'new_snds/smoke_alarm': 'smoke_alarm',
    # replaced by MSFS-driven categories (engine presets, wind, ground roll, rain): HOST ignores these samples
    'engines/out_idle': 'native:engine presets (Combustion, TURB ENG N2)', 'engines/out_mid': 'native:engine presets',
    'engines/out_high': 'native:engine presets (Combustion _high)', 'engines/out_behind': 'native:engine presets (_behind)',
    'engines/inn_middle': 'native:engine presets (_int)', 'engines/whine': 'native:engine presets (JetWhine)',
    'engines/blast_far': 'native:engine presets', 'engines/blast_far_L_new': 'native:engine presets',
    'engines/blast_far_R_new': 'native:engine presets', 'engines/blast_full': 'native:engine presets',
    'engines/blast_low': 'native:engine presets', 'engines/inn_starter_left_new': 'native:engine presets (Starter)',
    'engines/inn_starter_right_new': 'native:engine presets (Starter)', 'engines/out_starter_left_new': 'native:engine presets (Starter _ext)',
    'engines/out_starter_right_new': 'native:engine presets (Starter _ext)', 'engines/kvd_start': 'native:EngineSoundTransitions Start->On',
    'engines/XBBN2SHUT': 'native:EngineSoundTransitions On->Off', 'new_snds/engine_howl': 'native:NonCombustion (windmill)',
    'engines/inn_reverse': 'native:SimVarSounds TURB ENG REVERSE NOZZLE PERCENT', 'engines/out_reverse': 'native:SimVarSounds reverse',
    'engines/out_reverse_left': 'native:SimVarSounds reverse', 'engines/out_reverse_right': 'native:SimVarSounds reverse',
    'wind': 'native:WindSounds', 'new_snds/ambient_wind_t154': 'native:SimVarSounds AIRSPEED TRUE',
    'new_snds/ambient_wind_t154_left_inn': 'native:SimVarSounds AIRSPEED TRUE', 'new_snds/ambient_wind_t154_right_inn': 'native:SimVarSounds AIRSPEED TRUE',
    'new_snds/rain_inflight': 'native:SimVarSounds AMBIENT PRECIP RATE', 'new_snds/rain_outside': 'native:SimVarSounds AMBIENT PRECIP RATE',
    'new_snds/rain_sound2': 'native:SimVarSounds AMBIENT PRECIP RATE', 'new_snds/rain_sound': 'native:SimVarSounds AMBIENT PRECIP RATE',
    'roll_inn': 'native:GroundSounds GROUND_ROLL', 'new_snds/roll_asphalt': 'native:GroundSounds GROUND_ROLL',
    'new_snds/roll_ground': 'native:GroundSounds GROUND_ROLL', 'new_snds/touch_main_asph': 'native:GroundSounds touchdown',
    'new_snds/touch_nose_asph': 'native:GroundSounds touchdown', 'new_snds/touchdown': 'native:GroundSounds touchdown',
    # not ported
    'new_snds/WalkSound': 'drop:cabin walk (no walkable cabin in MSFS)', 'pong': 'drop:TAWS screen game',
    'square': 'drop:TAWS screen game',
}


def map_group(g):
    if g in GROUP:
        return GROUP[g]
    if g.startswith('taws/eng/'):
        return 'taws_eng_' + g.split('/')[-1]
    if g.startswith('taws/rus/'):
        return 'taws_rus_' + g.split('/')[-1]
    if g.startswith('tcas/'):
        return 'tcas_' + g.split('/')[-1]
    if g.startswith('chklist/') or g.startswith('crew/'):
        return 'voice'   # crew callouts / checklist reader -> voice channels (voice_map.py)
    return None
