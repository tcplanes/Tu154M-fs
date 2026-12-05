-- MFD edge guard strips in the panel draw + PRESS ANY KEY position
STUB_WAIT_NAVDB = true; dofile([[%USERPROFILE%\Documents\Tu154M_MSFS\avi\tests\uns_stub.lua]])
set("tu154b2/custom/anim/show_gns", 4)
for i = 1, 30 do frames(1) end
REC = {}; draw(); local r = REC; REC = nil
local found = {}
for _, s in ipairs(r) do
	if s:find("^R 768%.0 %-16%.0 16%.0 592%.0") then found.right = s end
	if s:find("^R 0%.0 %-16%.0 784%.0 16%.0") then found.bottom = s end
end
print("right guard:", found.right or "MISSING")
print("bottom guard:", found.bottom or "MISSING")
-- self test page after BOOT_END, prompt visible: y of the "P" of PRESS
MFD.on = true; MFD.boot = 99; MFD.boot_ack = false; set("tu154b2/custom/mfd/brt", 1)
local ys = {}
for k = 1, 12 do
	REC = {}; draw_mfd(0, 0, 1, true)
	for _, s in ipairs(REC) do local y, ch = s:match("^T [%d%.%-]+ ([%d%.%-]+) [%d%.]+ %d+ [^|]*|(.)$"); if y then ys[ch] = ys[ch] or {}; ys[ch][tonumber(y)] = true end end
	REC = nil
	os.execute("ping -n 1 127.0.0.1 >nul")
end
local function list(ch) local t = {}; for y in pairs(ys[ch] or {}) do t[#t + 1] = y end; table.sort(t); return table.concat(t, ", ") end
print("text baselines with a 'K' (PRESS ANY KEY / ...):", list("K"))
print("text baselines with a 'D' (... PASSED, ...):", list("D"))
