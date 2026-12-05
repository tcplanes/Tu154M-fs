local SCR = [[%USERPROFILE%\Documents\Tu154M_MSFS\avi\work\out\]]
STUB_WAIT_NAVDB = true; dofile([[%USERPROFILE%\Documents\Tu154M_MSFS\avi\tests\uns_stub.lua]])
os.execute('mkdir "' .. SCR .. 'holdrec" 2>nul')
PROPS["tu154b2/custom/mfd/arc"] = 1; PROPS["tu154b2/custom/mfd/range"] = 1; PROPS["tu154b2/custom/mfd/brt"] = 1
key("enter")
key("fpl")
local ids = { "EPWA", "WA791", "BITVA", "WA417" }
for i, id in ipairs(ids) do key("lsk_l" .. i); type_(id); key("enter"); key("enter") end
local bit
for _, it in ipairs(FPL.items) do if it.t == "WPT" and it.w.id == "BITVA" then bit = it.w end end
print("FPL items", #FPL.items, "BITVA", bit and bit.lat, bit and bit.lon)
arm_hold({ fix = bit, inbd = 83, turn = "R", leg_min = 1, entry = "AUTO" })
-- start 6 NM west of BITVA on the inbound course, 290 kt
W.ground = false; W.alt = 10000; W.gs = 290; W.hdg = 90
W.lat, W.lon = bit.lat, bit.lon - 6 / 60 / math.cos(bit.lat * math.pi / 180)
for _, it in ipairs(FPL.items) do if it.t == "WPT" and it.w.id == "BITVA" then direct_to = direct_to end end
MFD.boot = 99; MFD.boot_ack = true; MFD.page = "MAP"; MFD.inset = false
local function shot(name)
	REC = {}; draw_mfd(0, 0, 1, true)
	local f = io.open(SCR .. "holdrec\\" .. name .. ".txt", "w"); f:write(table.concat(REC, "\n")); f:close(); REC = nil
	print("shot", name, LN.mode, LN.hold and LN.hold.phase, string.format("trk %.0f", W.hdg))
end
local dt = 0.5
local bank = 0
local shots = { [60] = "h1_inbound", [110] = "h2_turn1", [160] = "h3_turn1b", [230] = "h4_outbd", [300] = "h5_turn2", [380] = "h6_inbd2" }
for i = 1, 420 do
	local cmd = P["tu154b2/custom/uns/roll_cmd"] or 0
	if (P["tu154b2/custom/SC/GTN750_roll_valid"] or 0) ~= 1 then cmd = 0 end
	bank = bank + math.max(-4 * dt, math.min(4 * dt, cmd - bank))
	local V = W.gs * 0.514444
	W.hdg = (W.hdg + 9.80665 * math.tan(bank * math.pi / 180) / V * 180 / math.pi * dt) % 360
	local d = V * dt / 1852 / 60
	W.lat = W.lat + d * math.cos(W.hdg * math.pi / 180)
	W.lon = W.lon + d * math.sin(W.hdg * math.pi / 180) / math.cos(W.lat * math.pi / 180)
	W.bank = bank
	frames(1)
	if shots[i] then shot(shots[i]) end
end
print("errors", DBG.errors, DBG.last_error)
