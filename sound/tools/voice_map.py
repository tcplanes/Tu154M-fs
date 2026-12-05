"""Crew callouts + checklist reader (xp154 sounds/crew_voices.lua -> voice_tables.lua / voice_pol.lua / voice_func.lua).

The SASL crew module queues phrases (phrases_tbl) and read_phrase() plays ONE sample at a time, then waits the phrase's
timeout. So in MSFS the voices need a channel, not a slot per phrase:
  2 voice channels (A, B = custom_warning_headset_sound_11 / _12). Each channel holds one <Sound> per voice file on the
  SAME slot, each with a one-shot Range [idx-0.25, idx+0.25] on L:T154VO_A / L:T154VO_B. The HOST writes the file's
  index (contract/voice_samples.csv) into the next channel (A, B, A, ...) and back to 0 after 0.15 s. The ranges are
  mutually exclusive, so at most one <Sound> of a channel is triggered at a time. Two channels let a phrase start while
  the previous one still rings out (digit read-outs use 0.5 s timeouts).
Languages: rus + eng (voice_tables.lua) + pol (voice_pol.lua: crew|chklist/pol/<role>/<name>, English if missing).
"""
import csv
import os
import re

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
CHANNELS = (('A', 'custom_warning_headset_sound_11'), ('B', 'custom_warning_headset_sound_12'))
RESERVED = {'hs': 2}               # slots taken from the class by the voice channels (the last two)
LVAR = 'T154VO_'
HALF = 0.25
LANG_ORDER = {'rus': 0, 'eng': 1, 'pol': 2}


def _pol(p):
    """voice_pol.lua: /(%w+)/eng/([^/]+)/([^/]+)$ -> /%1/pol/%2/%3 (only the language folder)"""
    pp, n = re.subn(r'^(\w+)/eng/([^/]+)/([^/]+)$', r'\1/pol/\2/\3', p)
    return pp if n == 1 else None


def voices(sasl_snd):
    """-> list of dicts idx, sample (path after Custom Sounds/), lang, table, role, name, src, exists"""
    seen, out, missing = set(), [], []
    with open(os.path.join(ROOT, 'inventory.csv'), encoding='utf-8') as f:
        rows = [r for r in csv.DictReader(f) if r['group'].startswith(('crew/', 'chklist/'))]
    cand = []
    for r in rows:
        p = r['file'].replace('\\', '/')
        if r['exists'] != '1':
            missing.append(p)
            continue
        cand.append(p)
        pp = _pol(p)
        if pp and os.path.isfile(os.path.join(sasl_snd, pp.replace('/', os.sep))):
            cand.append(pp)
    for p in cand:
        if p in seen:
            continue
        seen.add(p)
        tbl, lang, role, name = p.split('/', 3)
        out.append(dict(sample=p, lang=lang, table=tbl, role=role, name=os.path.splitext(name)[0], src='S:' + p))
    out.sort(key=lambda v: (LANG_ORDER.get(v['lang'], 9), v['table'], v['role'], v['name']))
    for i, v in enumerate(out, 1):
        v['idx'] = i
    return out, sorted(set(missing))


def file_name(v):
    base = os.path.splitext(v['sample'])[0].replace('/-', '/m')     # chklist '-3' (minus three) vs '3'
    return 't154_v_' + re.sub(r'[^A-Za-z0-9]+', '_', base).strip('_').lower()
