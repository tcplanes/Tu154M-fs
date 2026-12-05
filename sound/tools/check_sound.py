"""SCSND sound gates (offline). Exit code = number of failed gates.

G1 sound.xml parses, root SoundInfo Version 1.0, every <Sound> has WwiseData=false + WwiseEvent + FileName
G2 every FileName has its .wav in the sound folder, and no orphan .wav
G3 every .wav is RIFF/WAVE PCM (format 1), 16-bit, 44100 or 48000 Hz, not empty, not silent
G4 WwiseEvents are WaveData slots the SDK lists (presets / engN_* transitions / fixed names / custom_*_01..12)
G5 engine sounds: EngineIndex 1..3, transitions have valid StateFrom/StateTo
G6 contract: every L:T154SND_* in sound.xml is driven by a contract/sound_samples.csv row and vice versa
G7 coverage of the requested categories (engine int/ext/N1/N2/reverser, APU, start, wind, gear, clicks per type,
   warnings, TAWS, TCAS, fans, rain, rolling, touchdown, crew voices) - gaps listed, not failed
G8 crew voice channels: contract/voice_samples.csv == the <Sound>s of each voice channel (same files, one per index),
   index ranges disjoint inside a channel, channel slots used by nothing else, every existing crew/chklist file of the
   inventory has an index (rus + eng), no slot-sharing outside the voice channels is mixed into them
Writes acceptance/snd_matrix.csv (id, feature, offline_gate, offline_result, sim_check): one row per MSFS sound
(event -> source -> trigger) + one per coverage item.
"""
import csv
import os
import re
import struct
import sys
import wave
import xml.etree.ElementTree as ET

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import build_sound as B  # noqa: E402
import snd_map  # noqa: E402
import voice_map  # noqa: E402

TOP = B.TOP
XML = os.path.join(B.OUT, 'sound.xml')
FIXED = {'Combustion', 'Starter', 'CombustionStart', 'Shutdown', 'JetWhine', 'NonCombustion', 'AP_DISENGAGE_SOUND',
         'AP_PREFLIGHT_CHECK_OVER', 'OVERSPEED_WARNING_SOUND', 'STALL_WARNING', 'FLAPS', 'GEAR_UP', 'GEAR_DOWN',
         'EXIT_OPEN', 'EXIT_CLOSED', 'GYRO_SOUND', 'FUEL_PUMP', 'GROUND_ROLL', 'CENTER_TOUCHDOWN', 'AUX_TOUCHDOWN',
         'LEFT_TOUCHDOWN', 'RIGHT_TOUCHDOWN', 'FUSELAGE_SCRAPE', 'LEFT_WING_SCRAPE', 'RIGHT_WING_SCRAPE', 'AUX1_SCRAPE',
         'AUX2_SCRAPE', 'XTAIL_SCRAPE', 'CRASH_SOUND', 'SPLASH_SOUND', 'WIND_SOUND'}
SLOT = re.compile(r'^custom_(sound|engine_sound|instrument_sound|ground_sound|misc_sound|rain_sound|rattle_sound|'
                  r'warning_cockpit_sound|warning_headset_sound)_(0[1-9]|1[0-2])$')
ENGN = re.compile(r'^eng([1-9]|1[0-6])_(combustion|starter|jet_whine|non_combustion|prop|rotor|combustion_start|shutdown)$')

fails = []


def gate(ok, name, detail=''):
    print(('PASS ' if ok else 'FAIL ') + name + (' - ' + detail if detail else ''))
    if not ok:
        fails.append(name)
    return ok


def wav_check(p):
    with open(p, 'rb') as f:
        h = f.read(12)
        if h[:4] != b'RIFF' or h[8:12] != b'WAVE':
            return 'not RIFF/WAVE'
        fmt = None
        while True:
            c = f.read(8)
            if len(c) < 8:
                break
            cid, sz = c[:4], struct.unpack('<I', c[4:])[0]
            if cid == b'fmt ':
                fmt = struct.unpack('<HHIIHH', f.read(16))
                f.seek(sz - 16, 1)
            else:
                f.seek(sz + (sz & 1), 1)
    if not fmt:
        return 'no fmt chunk'
    tag, ch, rate, _, _, bits = fmt
    if tag != 1 or bits != 16:
        return 'format %d / %d bit (need PCM 16)' % (tag, bits)
    if rate not in (44100, 48000):
        return 'rate %d' % rate
    with wave.open(p) as w:
        n = w.getnframes()
        raw = w.readframes(min(n, 48000 * 30))
    if n == 0:
        return 'empty'
    pk = max(abs(v) for v in struct.unpack('<%dh' % (len(raw) // 2), raw)) if raw else 0
    if pk <= 30:
        return 'silent (peak %d)' % pk
    return None


def main():
    # G1
    try:
        root = ET.parse(XML).getroot()
        ok = root.tag == 'SoundInfo' and root.get('Version') == '1.0'
    except ET.ParseError as ex:
        gate(False, 'G1 sound.xml parses', str(ex))
        return 1
    snds = [(cat.tag, s) for cat in root for s in cat.iter('Sound')]
    bad = [s.get('FileName') for _, s in snds if s.get('WwiseData', '').lower() != 'false' or not s.get('WwiseEvent') or not s.get('FileName')]
    gate(ok and not bad and len(snds) > 0, 'G1 sound.xml parses (%d sounds in %d categories)' % (len(snds), len(root)), ', '.join(bad[:5]))
    # G2
    files = {s.get('FileName') for _, s in snds}
    have = {f[:-4] for f in os.listdir(B.OUT) if f.lower().endswith('.wav')}
    missing = sorted(files - have)
    orphan = sorted(have - files)
    gate(not missing, 'G2 every FileName has its wav (%d files)' % len(files), ', '.join(missing[:8]))
    gate(not orphan, 'G2 no orphan wav in the sound folder', ', '.join(orphan[:8]))
    # G3
    badw = []
    size = 0
    for f in sorted(have):
        p = os.path.join(B.OUT, f + '.wav')
        size += os.path.getsize(p)
        e = wav_check(p)
        if e:
            badw.append('%s: %s' % (f, e))
    gate(not badw, 'G3 all wavs PCM 16-bit 44.1/48 kHz, non-silent (%d files, %.1f MB)' % (len(have), size / 1e6), '; '.join(badw[:6]))
    # G4
    badev = [s.get('WwiseEvent') for _, s in snds
             if not (s.get('WwiseEvent') in FIXED or SLOT.match(s.get('WwiseEvent')) or ENGN.match(s.get('WwiseEvent')))]
    gate(not badev, 'G4 WwiseEvents are SDK WaveData slots', ', '.join(sorted(set(badev))[:8]))
    sv = [s for c, s in snds if c == 'SimVarSounds']
    from collections import Counter
    vev = {e for _, e in voice_map.CHANNELS}
    cnt = Counter(s.get('WwiseEvent') for s in sv if not (s.get('LocalVar') or '').startswith(voice_map.LVAR))
    shared = {k: v for k, v in cnt.items() if v > 1}
    print('INFO custom slots used %d of 96 (+%d voice channels), %d of them shared by %d sounds (sharing = VERIFY in the sim; build_sound.py --no-share drops them)' % (
        len(cnt), len(vev & {s.get('WwiseEvent') for s in sv}), len(shared), sum(shared.values())))
    # G5
    bad5 = []
    for c, s in snds:
        if c.startswith('Engine'):
            if s.get('EngineIndex') not in ('1', '2', '3'):
                bad5.append('index %s' % s.get('EngineIndex'))
            if c == 'EngineSoundTransitions' and (s.get('StateFrom') not in ('Off', 'Start', 'On') or s.get('StateTo') not in ('Off', 'Start', 'On')):
                bad5.append('state %s' % s.get('FileName'))
    gate(not bad5, 'G5 engine sounds (3 engines, valid transitions)', ', '.join(bad5[:5]))
    # G6
    xl = {s.get('LocalVar') for s in sv if s.get('LocalVar')}
    rows = list(csv.DictReader(l for l in open(os.path.join(B.CONTRACT, 'sound_samples.csv'), encoding='utf-8') if not l.startswith('#')))
    cl = {p[2:] for r in rows if r['lvar'] for p in r['lvar'].split('|')}
    gate(xl == cl, 'G6 L:T154SND_* in sound.xml == contract/sound_samples.csv (%d L:vars, %d sample rows)' % (len(xl), len(rows)),
         'xml only: %s / contract only: %s' % (sorted(xl - cl)[:5], sorted(cl - xl)[:5]))
    # G7 coverage + matrix
    sounds = snd_map.all_sounds()
    vrows = list(csv.DictReader(l for l in open(os.path.join(B.CONTRACT, 'voice_samples.csv'), encoding='utf-8') if not l.startswith('#')))
    used, _ = B.assign_slots(sounds, True, bool(vrows))
    by = {s['id']: s for s in sounds}
    cover = [
        ('engine_ext_n2', 'engine exterior (idle..high on N2)', ['eng1_ext_idle', 'eng2_ext_idle', 'eng3_ext_idle']),
        ('engine_ext_n1', 'engine exterior high power / jetwash (N1)', ['eng1_ext_high', 'eng1_ext_behind']),
        ('engine_int', 'engine interior drone + whine', ['eng1_int', 'eng1_whine']),
        ('engine_reverser', 'reverser int/ext (engines 1 + 3)', ['rev1_ext', 'rev3_ext', 'rev_int']),
        ('engine_start', 'engine start (starter int/ext, light-off, cut-out, shutdown)', ['eng1_starter_int', 'eng1_starter_ext', 'eng1_lightoff', 'starter_cutout_int', 'eng1_shutdown']),
        ('apu', 'APU int/ext', ['apu_int', 'apu_ext']),
        ('wind', 'wind ext (WindSounds) + cockpit airflow', ['wind_ext', 'wind_int']),
        ('gear_motor', 'gear transit noise / lock / shake', ['gear_noise', 'gear_lock', 'gear_shake']),
        ('flap_motor', 'flap motor', []),
        ('clicks', 'clicks per click type', ['clk_metal', 'clk_metal2', 'clk_plastic', 'btn_plastic', 'clk_cap', 'clk_rot', 'clk_rot_big', 'btn_small', 'absu_up', 'absu_dn', 'gear_lever', 'flap_lever', 'park_on', 'park_off']),
        ('ssos_sirens', 'SSOS / AUASP sirens + speakers', ['siren_long', 'siren_short', 'speaker_long', 'speaker_short']),
        ('gong', 'marker gong', ['marker_gong', 'marker_gong2']),
        ('warnings_misc', 'VBE / RV-5 / smoke / KAV chime', ['vbe_alarm', 'rv5_tone', 'smoke_alarm', 'kav_chime']),
        ('taws', 'TAWS voices eng + rus', [s['id'] for s in sounds if s['id'].startswith('taws_')]),
        ('tcas', 'TCAS voices', [s['id'] for s in sounds if s['id'].startswith('tcas_')]),
        ('uns_chime', 'UNS-1 chime', []),
        ('fans', 'cockpit fan + air conditioning', ['cockpit_fan', 'air_cond']),
        ('converters', 'electrical converters PO / PTS / inverters / VU-6 / GPU', ['po_run', 'pts_run', 'inverters', 'vu6_run', 'gpu_run']),
        ('hydraulic_pumps', 'hydraulic pumps', []),
        ('rain', 'rain int / windshield / ext', ['rain_int', 'rain_window', 'rain_ext']),
        ('rolling', 'ground roll + nose-wheel thump', ['roll', 'roll_thump']),
        ('touchdown', 'touchdown nose / mains', ['td_nose', 'td_left', 'td_right']),
        ('efb', 'EFB laptop UI', ['efb_tap', 'efb_notify']),
    ]
    # G8 voice channels
    bad8 = []
    exp = {int(r['idx']): r['file'][:-4] for r in vrows}
    if len(set(exp.values())) != len(exp):
        bad8.append('duplicate voice file names')
    if sorted(exp) != list(range(1, len(exp) + 1)):
        bad8.append('indices not 1..N')
    for ch, ev in (voice_map.CHANNELS if vrows else ()):
        lv = voice_map.LVAR + ch
        on = [s for s in sv if s.get('WwiseEvent') == ev]
        if any(s.get('LocalVar') != lv for s in on):
            bad8.append('%s used by a non-voice sound' % ev)
        got = {}
        spans = []
        for s in on:
            r = s.find('Range')
            lo, hi = float(r.get('LowerBound')), float(r.get('UpperBound'))
            spans.append((lo, hi))
            got[int(round((lo + hi) / 2))] = s.get('FileName')
            if s.get('Continuous', '').lower() != 'false':
                bad8.append('%s %s not one-shot' % (ch, s.get('FileName')))
        spans.sort()
        if any(spans[i][1] >= spans[i + 1][0] for i in range(len(spans) - 1)):
            bad8.append('%s ranges overlap' % ch)
        if got != exp:
            bad8.append('%s != voice_samples.csv (%d vs %d)' % (ch, len(got), len(exp)))
    inv = [r for r in csv.DictReader(open(os.path.join(B.ROOT, 'inventory.csv'), encoding='utf-8'))
           if r['group'].startswith(('crew/', 'chklist/')) and r['exists'] == '1']
    have_s = {r['sample'] for r in vrows}
    miss8 = [r['file'] for r in inv if r['file'].replace(os.sep, '/') not in have_s]
    if miss8 and vrows:
        bad8.append('inventory files without index: %s' % miss8[:3])
    langs = Counter(r['lang'] for r in vrows)
    if vrows:
        gate(not bad8, 'G8 crew voice channels (%d files: %s; %d channels)' % (len(vrows), dict(langs), len(voice_map.CHANNELS)),
             '; '.join(bad8[:4]))
    cover.append(('crew_voices', 'crew callouts + checklist reader (rus/eng/pol, voice channels)', ['voice'] if vrows else []))
    if vrows:
        by['voice'] = {'id': 'voice'}
    out_v = [['voice_ch' + ch, 'crew voice channel %s: %s, L:%s%s = index (1..%d) -> one-shot' % (ch, ev, voice_map.LVAR, ch, len(vrows)),
              'G8', 'PASS (several Sounds on one slot: VERIFY)' if not bad8 else 'FAIL', 'checklist reader + callouts heard, phrases not cut'] for ch, ev in voice_map.CHANNELS]
    out_v += [['voice_' + l, 'crew voices %s: %d files' % (l, n), 'G8', 'PASS' if not bad8 else 'FAIL', 'EFB Settings > Language = %s' % l] for l, n in sorted(langs.items())]
    gaps = {'flap_motor': 'no flap-motor sample in xp154 (SASL or FMOD bank)',
            'uns_chime': 'xp154 UNS-1 has no chime sample (message lamp only; CDU keys use clk_metal); KAV-485 chime = kav_chime',
            'hydraulic_pumps': 'no hydraulic-pump sample in xp154 (SASL or FMOD bank)',
            'crew_voices': 'voice channels off (--no-voice / --no-share)'}
    out = list(out_v)
    miss = []
    for cid, feat, ids in cover:
        if not ids:
            out.append(['cov_' + cid, feat, 'G7 coverage', 'GAP: ' + gaps[cid], 'n/a'])
            continue
        nf = [i for i in ids if i not in by]
        if nf:
            miss.append(cid)
        out.append(['cov_' + cid, feat, 'G7 coverage', 'PASS' if not nf else 'FAIL missing ' + ','.join(nf), 'hear it in the sim'])
    gate(not miss, 'G7 coverage of the requested categories', ', '.join(miss) + ('; gaps: ' + ', '.join(g for g in gaps if not any(c[0] == g and c[2] for c in cover))))
    xmlsnd = {}
    for c, s in snds:
        xmlsnd.setdefault(s.get('FileName'), []).append((c, s))
    for s in sounds:
        if s['kind'] != 'native' and not s.get('event'):
            continue
        fn = B.file_name(s['src'])
        p = os.path.join(B.OUT, fn + '.wav')
        e = wav_check(p) if os.path.isfile(p) else 'missing'
        if s['kind'] == 'native':
            trig = s['cat'] + ' ' + s['event'] + (' engine %d' % s['engine'] if s.get('engine') else '') + (' ' + s['suffix'] if s.get('suffix') else '')
        elif s['kind'] == 'simvar':
            trig = 'SimVar %s in %g..%g' % (s['simvar'], s['rng'][0], s['rng'][1])
        else:
            trig = 'L:%s (%s)' % (B.lvar(s), 'loop while 1' if s['kind'] == 'loop' else '+1 per play')
        slot = s.get('event') + (' SHARED' if s.get('shared') else '') if s['kind'] != 'native' else s['event']
        res = 'PASS' if not e else 'FAIL ' + e
        if s.get('shared') and not e:
            res = 'PASS (slot shared: VERIFY)'
        out.append(['snd_' + s['id'], '%s <- %s | %s | slot %s | view %s' % (fn, s['src'], trig, slot, s.get('view', 'All')),
                    'G2 file G3 PCM16 G4 slot G6 contract', res,
                    'heard %s when %s' % ('inside' if s.get('view') == 'Inside' else ('outside' if s.get('view') == 'Outside' else 'in+out'), trig)])
    with open(os.path.join(TOP, 'acceptance', 'snd_matrix.csv'), 'w', newline='', encoding='utf-8') as f:
        w = csv.writer(f, lineterminator='\n')
        w.writerow(['id', 'feature', 'offline_gate', 'offline_result', 'sim_check'])
        w.writerows(out)
    print('matrix: %d rows -> acceptance/snd_matrix.csv' % len(out))
    print('%d gate(s) failed' % len(fails))
    return len(fails)


if __name__ == '__main__':
    sys.exit(main())
