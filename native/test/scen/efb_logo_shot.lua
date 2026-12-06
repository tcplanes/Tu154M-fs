-- TEST: EFB letter-T logo (boot screen + taskbar start button), 06/12
local P = SC.dofile("lib/phases.lua")
local g, fmt = SC.g, string.format
local EF = "sim/custom/t154_efb/"
P.cold_dark(); P.batteries(); P.gpu()
SC.set(EF .. "enabled", 1); SC.frame(SC.secs(2))
SC.set(EF .. "cable_connect", 1); SC.frame(SC.secs(1))
SC.set("tu154b2/custom/efb_win/shown", 1); SC.set("tu154b2/custom/efb_win/power", 1)
for i = 1, 40 do SC.frame(SC.secs(0.5)); SC.shot("efb", "efb_t" .. i .. ".png") end
SC.check("efb.logo", true, "shots taken")
