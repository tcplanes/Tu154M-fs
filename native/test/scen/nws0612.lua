-- TEST scenario (06/12 user: "always possible to use maximum steering angle ... even when I set NWS steering limit to
-- 10 degrees using a switch"): the nosewheel module's limit must reach MSFS (NOSEWHEEL MAX STEERING ANGLE + K event).
local P = SC.dofile("lib/phases.lua")
local fmt = string.format
local SW = SC.SW
P.cold_dark(); P.batteries(); P.apu_start(); P.apu_gen(); P.fuel_pumps(); P.engines()
local function lim() return MSFS.getA("NOSEWHEEL MAX STEERING ANGLE", "degrees") end
local function kv(from) local v; for k = from + 1, #MSFS.events do local e = MSFS.events[k]; if e[1] == "K" and e[2] == "NOSE_WHEEL_STEERING_LIMIT_SET" then v = e[3] end end; return v end
local function step(label, sel, en, want, wk)
	local n0 = #MSFS.events
	SC.set("tu154b2/custom/switchers/nosewheel_turn_sel", sel); SC.set("tu154b2/custom/switchers/nosewheel_turn_enable", en)
	SC.frame(SC.secs(2))
	local k = kv(n0)
	SC.check("nws." .. label, math.abs(lim() - want) < 1 and (wk == nil or (k and math.abs(k - wk) < 20)), fmt("sel %d en %d: limit %.1f, K %s", sel, en, lim(), tostring(k)))
end
step("10deg", 0, 1, 10, 910)
step("63deg", 1, 1, 63, 5734)
step("off", 1, 0, 0, 0)
MSFS.put("PUSHBACK STATE", "enum", 0)
step("pushback", 1, 0, 63, 5734)
MSFS.put("PUSHBACK STATE", "enum", 3)
step("10deg_again", 0, 1, 10, 910)
