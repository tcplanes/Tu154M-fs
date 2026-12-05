"""SCSND: build the MSFS 2024 WaveData sound folder of the Tu-154M from snd_map.py.

Usage: python -B build_sound.py [--no-wav] [--no-share] [--no-voice]
  writes  project/PackageSources/SimObjects/Airplanes/TU154M_2024/common/sound/sound.xml + t154_*.wav (PCM 16-bit, 44.1/48 kHz)
          contract/sound_samples.csv   SASL sample file -> L:var the HOST drives (bridge of the SASL sound API)
          sound/build/slots.csv        slot table (which WwiseEvent each sound uses, shared ones flagged)
  --no-share  sounds that do not get a slot of their own are dropped instead of sharing a slot (fallback if the sim
              test shows that two WaveData sounds cannot use one WwiseEvent)
"""
import csv
import os
import re
import subprocess
import sys
import wave
from xml.sax.saxutils import quoteattr

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import snd_map  # noqa: E402
import voice_map  # noqa: E402

ROOT = os.path.dirname(HERE)                       # Tu154M_MSFS/sound
TOP = os.path.dirname(ROOT)                        # Tu154M_MSFS
OUT = os.path.join(TOP, 'project', 'PackageSources', 'SimObjects', 'Airplanes', 'TU154M_2024', 'common', 'sound')
CONTRACT = os.path.join(TOP, 'contract')
tu154 = r'C:\Program Files (x86)\Steam\steamapps\common\X-Plane 12\Aircraft$1Tu154M'
SASL_SND = os.path.join(tu154, 'plugins', 'sasl', 'data', 'modules', 'Custom Sounds')
EFB_SND = os.path.join(tu154, 'plugins', 'sasl', 'data', 'modules', 'Custom Module', 'efb_win', 'sounds')
FMOD_WAV = os.path.join(ROOT, 'extract', 'wav')
FFMPEG = r'C:\Program Files\Kdenlive\bin\ffmpeg.exe'

SLOT_PREFIX = {'cs': 'custom_sound_', 'in': 'custom_instrument_sound_', 'mi': 'custom_misc_sound_',
               'ra': 'custom_rattle_sound_', 'gr': 'custom_ground_sound_', 'rn': 'custom_rain_sound_',
               'cw': 'custom_warning_cockpit_sound_', 'hs': 'custom_warning_headset_sound_'}
SLOTS_PER_CLASS = 12
NON_WARN = ('cs', 'in', 'mi', 'ra', 'gr', 'rn')
WARN = ('cw', 'hs')
LVAR_PREFIX = 'T154SND_'


def src_path(src):
    k, v = src.split(':', 1)
    if k == 'S':
        return os.path.join(SASL_SND, v.replace('/', os.sep))
    if k == 'F':
        return os.path.join(FMOD_WAV, v + '.wav')
    if k == 'E':
        return os.path.join(EFB_SND, v + '.wav')
    raise ValueError(src)


def file_name(src):
    """one wav per source file (engines share them); MSFS FileName without extension"""
    k, v = src.split(':', 1)
    base = os.path.splitext(v)[0]
    return 't154_' + {'S': 's', 'F': 'f', 'E': 'e'}[k] + '_' + re.sub(r'[^A-Za-z0-9]+', '_', base).strip('_').lower()


def lvar(s):
    return LVAR_PREFIX + s['id'] + ('_LP' if s['kind'] == 'loop' else '')


def assign_slots(sounds, share=True, voices=True):
    cap = {c: SLOTS_PER_CLASS - (voice_map.RESERVED.get(c, 0) if voices else 0) for c in SLOT_PREFIX}
    need = [s for s in sounds if s['kind'] in ('shot', 'loop', 'simvar')]
    used = {c: 0 for c in SLOT_PREFIX}
    rr = {c: 0 for c in SLOT_PREFIX}
    dropped = []
    for s in sorted(need, key=lambda x: (x['prio'], x['id'])):
        pref = s['cls']
        order = [pref] + [c for c in (NON_WARN + WARN if pref in WARN else NON_WARN) if c != pref]
        if pref in WARN:
            order = [pref] + [c for c in WARN if c != pref] + list(NON_WARN)
        for c in order:
            if used[c] < cap[c]:
                used[c] += 1
                s['event'] = '%s%02d' % (SLOT_PREFIX[c], used[c])
                s['shared'] = False
                break
        else:
            if not share:
                s['event'] = None
                dropped.append(s['id'])
                continue
            c = pref                                    # round robin over the preferred class (voices: one at a time)
            rr[c] = rr[c] % cap[c] + 1
            s['event'] = '%s%02d' % (SLOT_PREFIX[c], rr[c])
            s['shared'] = True
    return used, dropped


def convert(src, dst):
    """PCM 16-bit mono (MSFS positions every emitter in 3D; captain/FO pan variants are merged); keeps 44.1 / 48 kHz,
    resamples anything else to 44.1 kHz."""
    p = src_path(src)
    if not os.path.isfile(p):
        raise SystemExit('missing source %s (%s)' % (src, p))
    with wave.open(p) as w:
        rate = w.getframerate()
    ar = [] if rate in (44100, 48000) else ['-ar', '44100']
    r = subprocess.run([FFMPEG, '-v', 'error', '-y', '-i', p, '-c:a', 'pcm_s16le', '-ac', '1'] + ar +['-map_metadata', '-1', dst],
                       capture_output=True, text=True)
    if r.returncode or not os.path.isfile(dst):
        raise SystemExit('ffmpeg failed on %s: %s' % (p, r.stderr[:300]))


def a(**kw):
    return ''.join(' %s=%s' % (k, quoteattr(str(v))) for k, v in kw.items() if v is not None)


def curve_xml(tag, c):
    if not c:
        return ''
    pts = ''.join('<Point SimValue="%g" Output="%g"/>' % p for p in c['pts'])
    return '<%s%s>%s</%s>' % (tag, a(SimVar=c['simvar'], Units=c['units']), pts, tag)


def sound_xml(s):
    common = dict(WwiseData='false')
    loop = s['kind'] == 'loop' or s.get('loop') or (s['kind'] == 'simvar') or s.get('cat') == 'EngineSoundPresets'
    fade = dict(FadeOutType='1', FadeOutTime='0.25') if loop else {}
    view = s.get('view')
    view = None if view in (None, 'All') else view
    cone = s.get('cone')
    conea = dict(ConeHeading=cone['heading'], InsideConeAngle=cone['inner'], OutsideConeAngle=cone['outer'],
                 OutsideConeVolume=cone['vol']) if cone else {}
    body = curve_xml('VolumeCurve', s.get('vol')) + curve_xml('PitchCurve', s.get('pitch'))
    fn = s['file']
    if s['kind'] == 'native':
        cat = s['cat']
        attrs = dict(common, WwiseEvent=s['event'], FileName=fn)
        if cat == 'EngineSoundPresets':
            attrs.update(EngineIndex=s['engine'], CustomSuffix=s.get('suffix'))
        if cat == 'EngineSoundTransitions':
            attrs.update(StateFrom=s['state'][0], StateTo=s['state'][1], EngineIndex=s['engine'])
        attrs.update(Continuous='true' if loop else 'false', ViewPoint=view, FullScaleDistance=s.get('fsd'), **fade)
        attrs.update(conea)
        return '<Sound%s>%s</Sound>' % (a(**attrs), body)
    if s['kind'] == 'simvar':
        attrs = dict(common, WwiseEvent=s['event'], FileName=fn, SimVar=s['simvar'], Units=s['units'], Continuous='true',
                     ViewPoint=view, **fade)
        rng = '<Range LowerBound="%g" UpperBound="%g"/>' % s['rng']
        return '<Sound%s>%s%s</Sound>' % (a(**attrs), rng, body)
    attrs = dict(common, WwiseEvent=s['event'], FileName=fn, LocalVar=lvar(s), Continuous='true' if loop else 'false',
                 ViewPoint=view, **fade)
    rng = '<Range LowerBound="0.5" UpperBound="1.5"/>' if loop else ''
    return '<Sound%s>%s%s</Sound>' % (a(**attrs), rng, body)


def contract_rows(sounds, vidx=None):
    """inventory.csv (every loadSample file) -> sound id + L:var + mode for the HOST bridge."""
    by_id = {s['id']: s for s in sounds}
    rows, unmapped = [], []
    with open(os.path.join(ROOT, 'inventory.csv'), encoding='utf-8') as f:
        for r in csv.DictReader(f):
            m = snd_map.map_group(r['group'])
            if m is None:
                unmapped.append(r['file'])
                continue
            if m == 'voice':
                p = r['file'].replace(os.sep, '/')
                if r['exists'] != '1':
                    rows.append([r['file'], '', '', 'drop', '', 'crew voice file missing in xp154 too (SASL loads nothing)', r['modules']])
                elif vidx and p in vidx:
                    rows.append([r['file'], 'voice', '|'.join('L:' + voice_map.LVAR + c for c, _ in voice_map.CHANNELS), 'voice',
                                 r['seconds'], 'voice index %d (contract/voice_samples.csv, S8)' % vidx[p], r['modules']])
                else:
                    rows.append([r['file'], '', '', 'drop', r['seconds'], 'crew voice: voice channels off (--no-voice / --no-share)', r['modules']])
                continue
            if m.startswith('native:') or m.startswith('drop:'):
                rows.append([r['file'], '', '', m.split(':', 1)[0], r['seconds'], m.split(':', 1)[1], r['modules']])
                continue
            s = by_id.get(m)
            if s is None:
                unmapped.append(r['file'] + ' -> ' + m)
                continue
            if s.get('event') is None:
                rows.append([r['file'], s['id'], '', 'drop', r['seconds'], 'no slot left (--no-share)', r['modules']])
                continue
            rows.append([r['file'], s['id'], 'L:' + lvar(s), s['kind'], r['seconds'],
                         ('slot shared - VERIFY' if s.get('shared') else ''), r['modules']])
    # EFB laptop UI (efb_win.lua loads DIR .. "sounds/" .. n .. ".wav", not under Custom Sounds)
    for n in ('tap', 'key', 'notify', 'error', 'startup', 'shutdown'):
        s = by_id['efb_' + n]
        if s.get('event') is None:
            continue
        rows.append(['Custom Module/efb_win/sounds/%s.wav' % n, s['id'], 'L:' + lvar(s), s['kind'], '',
                     'path relative to modules/ (efb_win.lua SND table)' + ('; slot shared - VERIFY' if s.get('shared') else ''),
                     'Custom Module/efb_win/efb_win.lua'])
    # FMOD .snd attachments (xp154 fmod/tu154.snd): NVU PA-3 buttons / switches
    for ev, sid, cond in (('/T154/equipment/manipulators/absu_sw_push', 'nvu_push', 'tu154b2/custom/buttons/nvu/pa3/* == 1 (rising)'),
                          ('/T154/equipment/manipulators/absu_sw_release', 'nvu_release', 'tu154b2/custom/buttons/nvu/pa3/* == 0 (falling)'),
                          ('/T154/equipment/manipulators/metal_switch', 'clk_metal', 'DELTA tu154b2/custom/switchers/nvu/pa3/power_sw|mode_sw')):
        s = by_id[sid]
        if s.get('event') is None:
            continue
        rows.append(['fmod-event:' + ev, sid, 'L:' + lvar(s), s['kind'], '', 'fmod/tu154.snd: ' + cond, 'fmod/tu154.snd'])
    return rows, unmapped


def main():
    share = '--no-share' not in sys.argv
    use_voice = share and '--no-voice' not in sys.argv     # voice channels = several <Sound> on one slot, like sharing
    sounds = snd_map.all_sounds()
    used, dropped = assign_slots(sounds, share, use_voice)
    vlist, vmissing = voice_map.voices(SASL_SND) if use_voice else ([], [])
    for v in vlist:
        v['file'] = voice_map.file_name(v)
    for s in sounds:
        s['file'] = file_name(s['src'])
    os.makedirs(OUT, exist_ok=True)
    if '--no-wav' not in sys.argv:
        done = set()
        for s in sounds:
            if s.get('event') is None and s['kind'] != 'native':
                continue
            if s['file'] in done:
                continue
            convert(s['src'], os.path.join(OUT, s['file'] + '.wav'))
            done.add(s['file'])
        for v in vlist:
            dst = os.path.join(OUT, v['file'] + '.wav')
            if not os.path.isfile(dst) or os.path.getmtime(dst) < os.path.getmtime(src_path(v['src'])):
                convert(v['src'], dst)
        keep = {s['file'] + '.wav' for s in sounds if s.get('event') or s['kind'] == 'native'}
        keep |= {v['file'] + '.wav' for v in vlist}
        for f in os.listdir(OUT):
            if f.endswith('.wav') and f not in keep:
                os.remove(os.path.join(OUT, f))
    cats = ['EngineSoundPresets', 'EngineSoundTransitions', 'WindSounds', 'GroundSounds', 'MiscellaneousSounds']
    lines = ['<?xml version="1.0" encoding="UTF-8"?>',
             '<!-- GENERATED by sound/tools/build_sound.py from snd_map.py (SCSND) - do not edit. Tu-154M (xp154) WaveData sounds. -->',
             '<SoundInfo Version="1.0">']
    for c in cats:
        items = [s for s in sounds if s['kind'] == 'native' and s['cat'] == c]
        if not items:
            continue
        lines.append('  <%s>' % c)
        lines += ['    ' + sound_xml(s) for s in items]
        lines.append('  </%s>' % c)
    sv = [s for s in sounds if s['kind'] in ('shot', 'loop', 'simvar') and s.get('event')]
    lines.append('  <SimVarSounds>')
    lines += ['    ' + sound_xml(s) for s in sorted(sv, key=lambda x: x['event'] + x['id'])]
    for ch, ev in (voice_map.CHANNELS if vlist else ()):
        lines.append('    <!-- crew voice channel %s: one-shot per index on L:%s%s (contract/voice_samples.csv) -->' % (ch, voice_map.LVAR, ch))
        for v in vlist:
            lines.append('    <Sound%s><Range LowerBound="%g" UpperBound="%g"/></Sound>' % (
                a(WwiseData='false', WwiseEvent=ev, FileName=v['file'], LocalVar=voice_map.LVAR + ch, Continuous='false'),
                v['idx'] - voice_map.HALF, v['idx'] + voice_map.HALF))
    lines.append('  </SimVarSounds>')
    lines.append('</SoundInfo>')
    with open(os.path.join(OUT, 'sound.xml'), 'w', encoding='utf-8', newline='\r\n') as f:
        f.write('\n'.join(lines) + '\n')
    os.makedirs(os.path.join(ROOT, 'build'), exist_ok=True)
    with open(os.path.join(ROOT, 'build', 'slots.csv'), 'w', newline='', encoding='utf-8') as f:
        w = csv.writer(f, lineterminator='\n')
        w.writerow(['id', 'kind', 'event', 'shared', 'prio', 'lvar_or_simvar', 'file', 'source'])
        for s in sorted(sounds, key=lambda x: (x['kind'], x.get('event') or '', x['id'])):
            trig = 'L:' + lvar(s) if s['kind'] in ('shot', 'loop') else s.get('simvar', s.get('cat', ''))
            w.writerow([s['id'], s['kind'], s.get('event') or '', int(bool(s.get('shared'))), s.get('prio', ''), trig,
                        s['file'] + '.wav', s['src']])
    rows, unmapped = contract_rows(sounds, {v['sample']: v['idx'] for v in vlist})
    with open(os.path.join(CONTRACT, 'voice_samples.csv'), 'w', newline='', encoding='utf-8') as f:
        f.write('# GENERATED by sound/tools/build_sound.py (SCSND) - crew/checklist voice file -> index on L:T154VO_A / L:T154VO_B (S8)\n')
        w = csv.writer(f, lineterminator='\n')
        w.writerow(['idx', 'sample', 'lang', 'table', 'role', 'name', 'seconds', 'file'])
        for v in vlist:
            with wave.open(src_path(v['src'])) as wv:
                sec = wv.getnframes() / float(wv.getframerate())
            w.writerow([v['idx'], v['sample'], v['lang'], v['table'], v['role'], v['name'], '%.3f' % sec, v['file'] + '.wav'])
    with open(os.path.join(CONTRACT, 'sound_samples.csv'), 'w', newline='', encoding='utf-8') as f:
        f.write('# GENERATED by sound/tools/build_sound.py (SCSND) - SASL loadSample file -> MSFS sound L:var (HOST sound bridge)\n')
        w = csv.writer(f, lineterminator='\n')
        w.writerow(['sample', 'sound', 'lvar', 'mode', 'seconds', 'notes', 'modules'])
        w.writerows(rows)
    n_slot = sum(1 for s in sv if not s.get('shared'))
    print('sounds %d (native %d, slots %d unique + %d shared, dropped %d), contract rows %d, unmapped %d' % (
        len(sounds), sum(1 for s in sounds if s['kind'] == 'native'), n_slot, sum(1 for s in sv if s.get('shared')),
        len(dropped), len(rows), len(unmapped)))
    for u in unmapped[:40]:
        print('  unmapped:', u)
    print('slot use per class:', used)
    print('voices: %d files on %d channels (%s), %d referenced files missing in xp154' % (
        len(vlist), len(voice_map.CHANNELS) if vlist else 0, ', '.join(e for _, e in voice_map.CHANNELS) if vlist else 'off', len(vmissing)))
    return 1 if unmapped else 0


if __name__ == '__main__':
    sys.exit(main())
