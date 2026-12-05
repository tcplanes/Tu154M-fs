-- MFD MAP: navaid / airport symbols only inside the range circle (user 2026-11-10: NDB drawn beyond the arc at 40 NM)
STUB_WAIT_NAVDB = true; dofile([[%USERPROFILE%\Documents\Tu154M_MSFS\avi\tests\uns_stub.lua]])
local OUT = [[%USERPROFILE%\Documents\Tu154M_MSFS\avi\work\out\mfdclip\]]
os.execute('mkdir "' .. OUT .. '" 2>nul')
PROPS["tu154b2/custom/mfd/brt"] = 1
MFD.boot = 99; MFD.boot_ack = true
W.lat, W.lon, W.hdg, W.gs, W.alt, W.ground = 52.1657, 20.9671, 230, 0, 360, true      -- EPWA, heading ~230 as in the photo
MFD.apt, MFD.vor, MFD.ndb = true, true, true
for i = 1, 30 do frames(1) end
local RANGES = { 5, 10, 20, 40, 80, 160, 320 }
local function shot(name, rngi, arc)
	PROPS["tu154b2/custom/mfd/range"] = rngi; PROPS["tu154b2/custom/mfd/arc"] = arc; frames(3)
	REC = {}; draw_mfd(0, 0, 1, true)
	local f = io.open(OUT .. name .. ".txt", "w"); f:write(table.concat(REC, "\n")); f:close(); REC = nil
	print("shot " .. name)
end
for i, r in ipairs({ 2, 3, 4 }) do shot("arc_" .. r, r, 1); shot("rose_" .. r, r, 0) end
