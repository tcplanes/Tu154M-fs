"""SCSND: inventory of every sample the xp154 SASL modules load (read only).

Scans plugins/sasl/data/modules/**/*.lua for loadSample(...) calls, resolves the literal 'Custom Sounds/...' path,
and groups the files into logical sounds (captain/FO side variants _L/_R, _left/_right merged).
Output: sound/inventory.csv  (file, exists, seconds, rate, channels, group, modules, calls)
Usage : python -B inventory.py
"""
import csv
import os
import re
import sys
import wave

tu154 = r'C:\Program Files (x86)\Steam\steamapps\common\X-Plane 12\Aircraft$1Tu154M'
MODS = os.path.join(tu154, 'plugins', 'sasl', 'data', 'modules')
SND = os.path.join(MODS, 'Custom Sounds')
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)

CALL = re.compile(r"loadSample\s*\(([^)]*)\)")
LIT = re.compile(r"""['"]([^'"]*)['"]""")
SIDE = re.compile(r'(_L|_R|_l|_r|_left|_right|_inn_L|_inn_R)$')


def group_of(rel):
    b = os.path.splitext(os.path.basename(rel))[0]
    b = re.sub(r'\s*-\s*копия.*$', '', b)
    b = SIDE.sub('', b)
    d = os.path.dirname(rel).replace('\\', '/')
    return (d + '/' if d else '') + b


def wav_info(p):
    try:
        with wave.open(p) as w:
            return round(w.getnframes() / w.getframerate(), 3), w.getframerate(), w.getnchannels()
    except Exception:
        return None, None, None


def scan():
    refs = {}
    for dp, _, fs in os.walk(MODS):
        for f in fs:
            if not f.endswith('.lua'):
                continue
            p = os.path.join(dp, f)
            mod = os.path.relpath(p, MODS).replace('\\', '/')
            txt = open(p, encoding='utf-8', errors='replace').read()
            for m in CALL.finditer(txt):
                arg = m.group(1)
                lits = LIT.findall(arg)
                path = ''.join(lits)
                if 'Custom Sounds' not in path:
                    continue
                rel = path.split('Custom Sounds', 1)[1].lstrip('/\\')
                r = refs.setdefault(rel, {'mods': set(), 'calls': 0})
                r['mods'].add(mod)
                r['calls'] += 1
    return refs


def main():
    refs = scan()
    rows = []
    for rel in sorted(refs):
        p = os.path.join(SND, rel)
        ex = os.path.isfile(p)
        sec, rate, ch = wav_info(p) if ex else (None, None, None)
        rows.append([rel, int(ex), sec, rate, ch, group_of(rel), ';'.join(sorted(refs[rel]['mods'])), refs[rel]['calls']])
    out = os.path.join(ROOT, 'inventory.csv')
    with open(out, 'w', newline='', encoding='utf-8') as f:
        w = csv.writer(f, lineterminator='\n')
        w.writerow(['file', 'exists', 'seconds', 'rate', 'channels', 'group', 'modules', 'calls'])
        w.writerows(rows)
    groups = {r[5] for r in rows}
    print('%d sample files referenced (%d missing on disk), %d logical groups -> %s' % (
        len(rows), sum(1 for r in rows if not r[1]), len(groups), out))


if __name__ == '__main__':
    sys.exit(main())
