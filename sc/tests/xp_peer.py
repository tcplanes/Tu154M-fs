"""X-Plane side of the mixed-session tests: runs the REAL X-Plane Tu-154 plugin engine (snapshot of xp154
plugins/PythonPlugins/tu154sc, version 3.5, in tests/xp_ref) with a fake dataref accessor instead of X-Plane.
local_keys / input_keys are built exactly like PI_tu154_shared_cockpit.py XPluginEnable.

Controlled over stdin, one JSON object per line; answers one JSON line on stdout:
  {"op":"start","role":"host"|"guest","server":"127.0.0.1:port","code":"..."}
  {"op":"set","k":"tu154b2/custom/...","v":2}          a cockpit change on this PC
  {"op":"get","k":"..."}                              -> {"v": value}
  {"op":"fm","s":{...}}                               host: flight state returned by get_fm
  {"op":"state"}                                      -> engine summary + last fm received + commands run
  {"op":"cmd","k":"tu154b2/custom/..."}               guest: press + release a [COMMANDS] entry
  {"op":"quit"}
Run with python -B (no __pycache__ next to the snapshot).
"""
import json
import os
import sys
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "xp_ref"))

from tu154sc import engine as ENG          # noqa: E402
from tu154sc.cfg import SyncConfig         # noqa: E402
from tu154sc.netclient import NetClient    # noqa: E402

LOCK = threading.Lock()
VALUES = {}          # key "name" or "name[idx]" -> value (the fake datarefs)
CMDS_RUN = []
SPEEDBRAKE = "sim/cockpit2/controls/speedbrake_ratio"
INPUTS_WRITE = {
    "yoke": [["sim/joystick/yoke_pitch_ratio", "sim/cockpit2/controls/yoke_pitch_ratio", "tu154b2/custom/SC/yoke_pitch_ratio"],
             ["sim/joystick/yoke_roll_ratio", "sim/cockpit2/controls/yoke_roll_ratio", "tu154b2/custom/SC/yoke_roll_ratio"],
             ["sim/joystick/yoke_heading_ratio", "sim/cockpit2/controls/yoke_heading_ratio", "tu154b2/custom/SC/yoke_heading_ratio"],
             ["sim/cockpit2/controls/left_brake_ratio"], ["sim/cockpit2/controls/right_brake_ratio"],
             ["tu154b2/custom/SC/gear/tire_steer_command_deg"], [SPEEDBRAKE]],
    "thr": [["sim/cockpit2/engine/actuators/throttle_ratio[0]", "sim/flightmodel/engine/ENGN_thro[0]", "tu154b2/custom/SC/engine/ENGN_thro_0"],
            ["sim/cockpit2/engine/actuators/throttle_ratio[1]", "sim/flightmodel/engine/ENGN_thro[1]", "tu154b2/custom/SC/engine/ENGN_thro_1"],
            ["sim/cockpit2/engine/actuators/throttle_ratio[2]", "sim/flightmodel/engine/ENGN_thro[2]", "tu154b2/custom/SC/engine/ENGN_thro_2"]],
}
INPUTS = {"yoke": [0.0] * 7, "thr": [0.0] * 3}


class FakeAcc:
    def __init__(self):
        self.fm = {"lat": 52.0, "lon": 21.0, "ele": 120.0, "psi": 90.0, "the": 2.0, "phi": 0.0, "vx": 0.0, "vy": 0.0,
                   "vz": 0.0, "P": 0.0, "Q": 0.0, "R": 0.0, "x": []}
        self.role = None

    def set_role(self, role, engine):
        self.role = role

    def my_name(self):
        return "XP pilot"

    def acf_name(self):
        return "tu154.acf"

    def resolve(self, e):
        e.ref, e.typ = e.key, "f"
        return True

    def cmd_resolve(self, e):
        e.ref = e.key
        return True

    def read(self, e):
        return VALUES.get(e.key, e.default)

    def write(self, e, v):
        VALUES[e.key] = v

    def cmd_begin(self, e):
        CMDS_RUN.append(e.name)

    def cmd_end(self, e):
        CMDS_RUN.append(e.name + ":end")

    def host_overrides(self, a, b, entries):
        VALUES["_override"] = [bool(a), bool(b)]

    def read_inputs(self, group):
        return list(INPUTS[group])

    def get_fm(self):
        return dict(self.fm)

    def get_pose(self):     # v3.5 poses carry no "ac"
        return {"x": -0.5, "y": 0.43, "z": -22.36, "h": 0.0, "p": 0.0, "n": "XP pilot", "a": 1, "v": ENG.VERSION,
                "c": [0.1, 0.2, 0.3], "t": 0, "dh": ""}

    def get_time(self):
        return {"z": 43200.0, "d": 100}

    def set_time(self, s):
        VALUES["_time"] = s

    def get_weather(self):
        return None


def main():
    cfg = SyncConfig(os.path.join(HERE, "xp_ref", "tu154sc", "sync.cfg"))
    acc = FakeAcc()
    local = {cfg.master_dref, cfg.control_dref, "tu154b2/custom/SC/control_thro_other"}
    inputs = {n for g in INPUTS_WRITE.values() for names in g for n in names} - {SPEEDBRAKE}
    eng = ENG.Engine(cfg, acc, log=lambda s: sys.stderr.write(s + "\n"), local_keys=local, input_keys=inputs)
    running = [True]

    def loop():
        while running[0]:
            with LOCK:
                try:
                    eng.tick(time.monotonic())
                except Exception as ex:          # never die silently
                    sys.stderr.write("tick failed %r\n" % ex)
            time.sleep(0.02)

    threading.Thread(target=loop, daemon=True).start()
    out = sys.stdout
    for line in sys.stdin:
        line = line.strip()
        if not line:
            continue
        m = json.loads(line)
        op = m.get("op")
        r = {"ok": True}
        with LOCK:
            if op == "start":
                host, _, port = m["server"].partition(":")
                net = NetClient(host, int(port), eng.hello)
                eng.start(m["role"], net, ENG.clean_code(m.get("code")) if m.get("code") else None)
                net.start()
            elif op == "set":
                VALUES[m["k"]] = m["v"]
            elif op == "get":
                r["v"] = VALUES.get(m["k"])
            elif op == "fm":
                acc.fm = m["s"]
            elif op == "inputs":
                INPUTS[m["g"]] = m["v"]
            elif op == "request":
                eng.request(m["what"])
            elif op == "answer":
                if eng.requests:
                    eng.answer(eng.requests[0], bool(m.get("give")))
            elif op == "cmd":
                e = next(x for x in cfg.sec["COMMANDS"] if x.key == m["k"])
                e.ref = e.key
                eng.on_local_command(e, 0)
                eng.on_local_command(e, 2)
            elif op == "state":
                r.update(eng.summary())
                r["digest"] = cfg.digest
                r["fm"] = eng.fm[0] if eng.fm else None
                r["cmds"] = list(CMDS_RUN)
                r["members"] = eng.members
                r["inputs"] = {g: (v[0] if v else None) for g, v in eng.inputs.items()}
                r["versions"] = {str(k): v for k, v in eng.versions.items()}
                r["events"] = [t for _, t in eng.events[-30:]] if eng.events and isinstance(eng.events[0], tuple) else [str(x) for x in eng.events[-30:]]
            elif op == "quit":
                running[0] = False
                eng.stop(bye=True)
                out.write(json.dumps(r) + "\n")
                out.flush()
                return
        out.write(json.dumps(r) + "\n")
        out.flush()


if __name__ == "__main__":
    main()
