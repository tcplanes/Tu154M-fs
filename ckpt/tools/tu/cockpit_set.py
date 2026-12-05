"""xp154 cockpit attachment set (tu154.acf slots), relative to the aircraft folder."""
# slot -> file; slot 39 is a second attachment of tu154_cockpit.obj (converted once, slot 0)
COCKPIT_SLOTS = {
    0: "tu154_cockpit.obj", 1: "objects/cockpit_shtorki.obj", 2: "objects/cockpit_1_RUS.obj", 3: "objects/cockpit_2.obj",
    4: "objects/vm15_scale.obj", 5: "objects/cockpit_glass.obj", 6: "objects/Groza_Glass.obj",
    7: "objects/cockpit_center_panel_RUS.obj", 8: "objects/cockpit_center_panel_blend_RUS.obj",
    9: "objects/cockpit_details.obj", 10: "objects/cockpit_chairs.obj", 11: "objects/cockpit_eng_panel_RUS.obj",
    12: "objects/cockpit_front_panel_RUS.obj", 13: "objects/cockpit_front_panel_blend_RUS.obj", 14: "objects/gns430.obj",
    16: "objects/gps.obj", 17: "objects/cockpit_lamps_RUS.obj", 18: "objects/azs_panels.obj",
    19: "objects/cockpit_side_panel_RUS.obj", 20: "objects/cockpit_side_panel_blend_RUS.obj",
    21: "objects/sard_panel_RUS.obj", 22: "objects/sard_scales.obj", 23: "objects/tks_scale_RUS.obj",
    24: "objects/cockpit_lt.obj", 25: "objects/cockpit_windows_RUS.obj", 30: "objects/glass.obj",
    33: "objects/plackards.obj", 40: "objects/ipad.obj", 58: "objects/gtn750.obj",
    60: "objects/cockpit_eng_shell_M_RUS.obj", 61: "objects/cockpit_eng_gauges_M_RUS.obj",
    62: "objects/cockpit_eng_lamps_M_RUS.obj", 63: "objects/cockpit_eng_glass_M_RUS.obj",
    64: "objects/cockpit_eng_misc_M_RUS.obj", 65: "objects/gtn750_cover.obj", 66: "objects/gtn750_knots.obj",
}
# dropped on purpose (reason)
DROPPED_SLOTS = {
    15: "cockpit_front_panel_kontur_RUS: hidden by sim/custom/b2/kontur_off=1 (v1 Kontur cockpit, M = v2 only)",
    56: "cockpit_center_panel_v1_RUS: hidden by kontur_off=1 (v1 cockpit)",
    57: "cockpit_lamps_v1_RUS: hidden by kontur_off=1 (v1 cockpit)",
    44: "kln.obj: KLN90B GPS (avionics = UNS only, kln_hide_v2only)",
    26: "salon.obj: passenger cabin (cabin/hidden, not cockpit)", 27: "salon2.obj: cabin", 28: "salon3.obj: cabin",
    29: "salon_floor.obj: cabin", 39: "tu154_cockpit.obj second attachment (same file as slot 0)",
    67: "crew figures (SC avatars, killed by acf hide dataref)", 68: "figure", 69: "figure", 70: "figure",
    71: "figure", 72: "figure", 73: "figure", 74: "figure",
}
COCKPIT = [COCKPIT_SLOTS[k] for k in sorted(COCKPIT_SLOTS)]
