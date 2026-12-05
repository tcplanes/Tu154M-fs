"""Shared view definitions (X-Plane aircraft frame: x right, y up, z aft, metres from the acf reference point).
name -> (eye, target, fov_deg, note). Used by render_tu.py (offline renders) and cameras_tu.py (camera stations).

Sources
  * acf _pe_xyz / _pe_xyz_copilot (ft, reference point frame): captain / FO eye
  * xp154 panels_2d/camera.lua view buttons (sim/graphics/view/pilots_head_x/y/z, the, psi): the users' preset views.
    pilots_head is relative to the runtime CG; the frame offset is fixed by matching camera.lua's captain button
    (-0.488292, 0.444840, -19.524496) to _pe_xyz -> HEAD_ORIGIN.
  * tu154_vrconfig.txt navigator seat (no camera.lua button): its frame is shifted by the same captain match
    (VR captain -0.5, 0.46, -21.278).
"""
import math

FT = 0.3048
PILOT_EYE = (-1.61 * FT, 2.40 * FT, 1.71 * FT)
COPILOT_EYE = (1.61 * FT, 2.40 * FT, 1.71 * FT)
CAM_CAPTAIN = (-0.488292, 0.444840, -19.524496)
HEAD_ORIGIN = tuple(PILOT_EYE[i] - CAM_CAPTAIN[i] for i in range(3))
VR_CAPTAIN = (-0.5, 0.46, -21.278)
VR_ORIGIN = tuple(PILOT_EYE[i] - VR_CAPTAIN[i] for i in range(3))


def head(p, origin=HEAD_ORIGIN):
    return tuple(p[i] + origin[i] for i in range(3))


def look(eye, the, psi, fov, note, dist=1.0):
    """X-Plane head angles: the = pitch up +, psi = heading right + (0 = forward = -z)."""
    t, p = math.radians(the), math.radians(psi)
    d = (math.cos(t) * math.sin(p), math.sin(t), -math.cos(t) * math.cos(p))
    return (eye, tuple(eye[i] + dist * d[i] for i in range(3)), fov, note)


NAV_EYE = head((0.0, 0.46, -20.878), VR_ORIGIN)
ENG_EYE = head((-0.010133, 0.472911, -18.330929))            # camera.lua button 9 (psi 90)

VIEWS = {
    "captain": look(PILOT_EYE, -8, 0, 80, "captain seat (acf _pe_xyz)"),
    "fo": look(COPILOT_EYE, -8, 0, 80, "first officer seat (acf _pe_xyz_copilot)"),
    "navigator": look(NAV_EYE, -12, 0, 80, "navigator seat (vrconfig)"),
    "engineer": look(ENG_EYE, -0.18, 90, 85, "flight engineer seat (camera.lua 9)"),
    "main_panel": ((0.0, 0.85, 0.6), (0.0, 0.4, -0.5), 85, "main instrument panel"),
    "overhead": look(head((-0.007348, 0.03384, -19.528202)), 73.2, 0, 85, "overhead panel (camera.lua 8)"),
    "pedestal": look(head((-0.011775, 0.314453, -19.824339)), -87.6, 0, 80, "centre pedestal (camera.lua 2)"),
    "centre_console": look(head((-0.011775, 0.347740, -20.002302)), -66.0, 0, 80, "centre console (camera.lua 5)"),
    "left_console": look(head((-0.543793, 0.493571, -19.557403)), -35.0, 290.0, 80, "captain side console (camera.lua 4)"),
    "right_console": look(head((0.534340, 0.483987, -19.555561)), -34.9, 67.7, 80, "FO side console (camera.lua 6)"),
    "uns": ((0.2, 0.45, 0.25), (0.2, 0.25, -0.2), 45, "UNS-1 CDU 1 close-up (centre panel)"),
    "uns2": ((0.0, 0.55, 0.5), (0.0, 0.0, 0.28), 50, "UNS-1 CDU 2 close-up (pedestal)"),
    "fe_panel": look((ENG_EYE[0] + 0.25, ENG_EYE[1], ENG_EYE[2]), -10, 90, 75, "FE panel close-up"),
    "aft_overview": ((0.0, 1.15, 1.9), (0.0, 0.5, -0.5), 90, "whole cockpit from the aft"),
}
