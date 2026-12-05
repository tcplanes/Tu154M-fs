"""SCSND: build the MSFS binding of the X-Plane shared-cockpit sync list.

Input : xp154 plugins/PythonPlugins/tu154sc/sync.cfg (read only) - THE sync list of the X-Plane plugin (v3.5).
Output: sc/sync.cfg            byte copy (same entry numbering + digest as the X-Plane plugin -> XP and MSFS crews
                               can share one session)
        sc/sc_map.csv          one row per sync.cfg entry: what MSFS variable carries it (companion reads this)
        contract/sc_sim_mirror.csv   sim/* datarefs of the list -> L:T154S_* mirror the HOST must provide
        contract/sc_commands.csv     [COMMANDS] -> L:T154C_* (host side) / L:T154CQ_* (guest press counter)
        contract/sc_host_outputs.csv CONTINUED / SLOW L:vars a guest adopts (HOST: guest-side override)
        contract/lvars_sc.csv        the companion's own L:vars
Naming: contract/lvar_name.py (HOST, binding). sim mirror: 'T154S_' + clean(dref minus 'sim/') [+ '_' + idx].
Usage : python gen_sc_map.py [--check]   (--check: no writes, exit 1 on problems)
"""
import csv
import hashlib
import os
import re
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
SC = os.path.dirname(HERE)
ROOT = os.path.dirname(SC)
CONTRACT = os.path.join(ROOT, 'contract')
SRC = os.path.join(r'C:\Program Files (x86)\Steam\steamapps\common\X-Plane 12\Aircraft$1Tu154M', 'plugins',
                   'PythonPlugins', 'tu154sc', 'sync.cfg')
sys.path.insert(0, CONTRACT)
import lvar_name  # noqa: E402  (HOST owns it)

SECTIONS = ("TRIGGERS", "SEND_BACK", "CONTINUED", "COMMANDS", "OVERRIDE", "SLOW")
_LINE = re.compile(r"^\s*([^\s=\[#;]+)(?:\[(\d+)\])?\s*(?:=\s*(\S+))?")
_BAD = re.compile(r'[^A-Za-z0-9_]')

# byte (string) datarefs of the list (memory shared-cockpit-plugin.md v3.2 + web API value_type): strings are not
# exported as L:vars (contract) -> dead in MSFS, the X-Plane peers still sync them among themselves
STRINGS = {"sim/custom/t154cfg/simconfig", "sim/custom/tcas2000/line1_sc", "sim/custom/tcas2000/line2_sc",
           "custom/KLN90/scale_line", "tu154b2/custom/graphNAV5Comp", "tu154b2/custom/graphAPT3Comp"}
# the plugin's role datarefs (local per PC, never synced: engine local_keys) -> written by the companion itself
ROLE = {"tu154b2/crew/ismaster", "tu154b2/crew/hascontrol_1", "tu154b2/custom/SC/control_thro_other"}
# SEND_BACK: superseded by the "inp" stream in v3.2 (guests never send it) - kept bound for numbering only
# OVERRIDE: X-Plane override switches the host sets while a guest flies; MSFS has none -> HOST may read them
SPEEDBRAKE = "sim/cockpit2/controls/speedbrake_ratio"
INPUTS_WRITE = [  # PI_tu154_shared_cockpit.py INPUTS_WRITE (guests never send these via TRIGGERS, the host ignores them)
    "sim/joystick/yoke_pitch_ratio", "sim/cockpit2/controls/yoke_pitch_ratio", "tu154b2/custom/SC/yoke_pitch_ratio",
    "sim/joystick/yoke_roll_ratio", "sim/cockpit2/controls/yoke_roll_ratio", "tu154b2/custom/SC/yoke_roll_ratio",
    "sim/joystick/yoke_heading_ratio", "sim/cockpit2/controls/yoke_heading_ratio", "tu154b2/custom/SC/yoke_heading_ratio",
    "sim/cockpit2/controls/left_brake_ratio", "sim/cockpit2/controls/right_brake_ratio",
    "tu154b2/custom/SC/gear/tire_steer_command_deg",
    "sim/cockpit2/engine/actuators/throttle_ratio[0]", "sim/flightmodel/engine/ENGN_thro[0]", "tu154b2/custom/SC/engine/ENGN_thro_0",
    "sim/cockpit2/engine/actuators/throttle_ratio[1]", "sim/flightmodel/engine/ENGN_thro[1]", "tu154b2/custom/SC/engine/ENGN_thro_1",
    "sim/cockpit2/engine/actuators/throttle_ratio[2]", "sim/flightmodel/engine/ENGN_thro[2]", "tu154b2/custom/SC/engine/ENGN_thro_2",
]


def sim_mirror(dref, idx=None):
    """sim/* dataref (not sim/custom) -> SC mirror L:var on the HOST bus."""
    base = 'T154S_' + _BAD.sub('_', dref[4:])
    return base + ('_%d' % idx if idx is not None else '')


def cmd_counter(cmd):
    return 'T154CQ_' + _BAD.sub('_', cmd.strip())


def parse(path):
    seen, out, smooth = set(), [], []
    h = hashlib.sha1()
    cur = None
    with open(path, 'r', encoding='utf-8', errors='replace') as f:
        for raw in f:
            line = raw.split('#', 1)[0].strip()
            if not line:
                continue
            if line.startswith('[') and line.endswith(']'):
                cur = line[1:-1].strip().upper()
                continue
            if cur == 'SETUP' or (cur != 'SMOOTH' and cur not in SECTIONS):
                continue
            m = _LINE.match(line)
            if not m:
                continue
            name, idx = m.group(1), m.group(2)
            idx = int(idx) if idx is not None else None
            if cur == 'SMOOTH':
                smooth.append((name, idx, m.group(3)))
                continue
            k = (cur, name, idx)
            if k in seen:
                continue
            seen.add(k)
            out.append(k)
            h.update(('%s|%s|%s\n' % k).encode())
    return out, smooth, h.hexdigest()[:12]


def key(name, idx):
    return name if idx is None else '%s[%d]' % (name, idx)


def build():
    entries, smooth, digest = parse(SRC)
    rows, mirror, cmds, outs = [], {}, {}, {}
    smooth_keys = {key(n, i) for n, i, _ in smooth}
    for i, (sec, name, idx) in enumerate(entries):
        k = key(name, idx)
        r = dict(i=i, key=k, section=sec, kind='', target='', counter='', notes='')
        if sec == 'COMMANDS':
            r['kind'], r['target'], r['counter'] = 'cmd', 'L:' + lvar_name.lcmd(name), 'L:' + cmd_counter(name)
            cmds[name] = r
        elif name in STRINGS:
            r['kind'], r['notes'] = 'dead', 'string dataref (not exported as an L:var)'
        elif name in ROLE:
            r['kind'], r['notes'] = 'dead', 'role dataref: per PC, written by the companion (never synced)'
        else:
            lv = lvar_name.lvar(name, idx)
            if lv is None:                       # X-Plane sim dataref -> HOST mirror
                lv = sim_mirror(name, idx)
                r['kind'] = 'sim'
                mirror.setdefault(lv, dict(dref=name, idx='' if idx is None else idx, lvar='L:' + lv, sections=set()))
                mirror[lv]['sections'].add(sec)
            else:
                r['kind'] = 'lvar'
            r['target'] = 'L:' + lv
            if k in INPUTS_WRITE or (idx is None and name in INPUTS_WRITE):
                r['notes'] = 'input (inp stream only)'
            if k in smooth_keys:
                r['notes'] = (r['notes'] + '; ' if r['notes'] else '') + 'smooth'
            if sec in ('CONTINUED', 'SLOW'):
                outs[r['target']] = sec
        rows.append(r)
    return entries, smooth, digest, rows, mirror, cmds, outs


def problems(rows):
    p = []
    seen = {}
    for r in rows:
        for t in (r['target'], r['counter']):
            if not t:
                continue
            u = t.upper()
            if u in seen and seen[u] != t:
                p.append('L:var names differ only by case (MSFS L:vars are case-insensitive): %s / %s' % (seen[u], t))
            seen.setdefault(u, t)
            if len(t) > 2 + 63:
                p.append('L:var name longer than 63 chars: %s' % t)
    # one L:var bound in two different sections -> two writers
    by = {}
    for r in rows:
        if r['kind'] in ('lvar', 'sim'):
            by.setdefault(r['target'], set()).add(r['section'])
    for t, secs in by.items():
        if 'TRIGGERS' in secs and ('CONTINUED' in secs or 'SLOW' in secs):
            p.append('warning: %s is both TRIGGERS and %s (X-Plane list has it twice)' % (t, '/'.join(sorted(secs - {'TRIGGERS'}))))
    return p


def write_csv(path, hdr, rows):
    with open(path, 'w', newline='', encoding='utf-8') as f:
        w = csv.writer(f, lineterminator='\n')
        w.writerow(hdr)
        for r in rows:
            w.writerow(r)


def main():
    check = '--check' in sys.argv
    entries, smooth, digest, rows, mirror, cmds, outs = build()
    prob = problems(rows)
    hard = [x for x in prob if not x.startswith('warning')]
    for x in prob:
        print(x)
    kinds = {}
    for r in rows:
        kinds[r['kind']] = kinds.get(r['kind'], 0) + 1
    print('sync.cfg %d entries, digest %s, kinds %s, smooth %d, sim mirror %d, commands %d, host outputs %d' % (
        len(rows), digest, kinds, len(smooth), len(mirror), len(cmds), len(outs)))
    if check:
        sys.exit(1 if hard else 0)
    shutil.copyfile(SRC, os.path.join(SC, 'sync.cfg'))
    write_csv(os.path.join(SC, 'sc_map.csv'), ['i', 'key', 'section', 'kind', 'target', 'counter', 'notes'],
              [[r['i'], r['key'], r['section'], r['kind'], r['target'], r['counter'], r['notes']] for r in rows])
    hdr = '# GENERATED by sc/tools/gen_sc_map.py (SCSND) from xp154 tu154sc/sync.cfg digest %s - do not edit\n' % digest
    p = os.path.join(CONTRACT, 'sc_sim_mirror.csv')
    write_csv(p, ['lvar', 'dref', 'idx', 'sections', 'companion_writes'],
              [[m['lvar'], m['dref'], m['idx'], '/'.join(sorted(m['sections'])),
                'guest+host' if 'TRIGGERS' in m['sections'] else ('guest' if m['sections'] & {'CONTINUED', 'SLOW'} else 'no')]
               for m in sorted(mirror.values(), key=lambda m: m['lvar'])])
    write_csv(os.path.join(CONTRACT, 'sc_commands.csv'), ['command', 'lvar_host', 'lvar_guest_counter'],
              [[c, r['target'], r['counter']] for c, r in sorted(cmds.items())])
    write_csv(os.path.join(CONTRACT, 'sc_host_outputs.csv'), ['lvar', 'section'], sorted(outs.items()))
    for fn in ('sc_sim_mirror.csv', 'sc_commands.csv', 'sc_host_outputs.csv'):
        q = os.path.join(CONTRACT, fn)
        body = open(q, encoding='utf-8').read()
        open(q, 'w', encoding='utf-8', newline='\n').write(hdr + body)
    print('written sc/sync.cfg, sc/sc_map.csv, contract/sc_sim_mirror.csv, sc_commands.csv, sc_host_outputs.csv')
    sys.exit(1 if hard else 0)


if __name__ == '__main__':
    main()
