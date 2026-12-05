-- magvar_at sign calibration: OSLOG -> GD933 (OSLOG 5T arrival, EPGD) must read 355 magnetic with a sim model that
-- returns east-negative (as X-Plane does) and with one that returns east-positive
STUB_WAIT_NAVDB = true; dofile([[%USERPROFILE%\Documents\Tu154M_MSFS\avi\tests\uns_stub.lua]])
W.lat, W.lon, W.hdg, W.gs, W.alt, W.ground = 54.20, 18.60, 0, 250, 12000, false
for i = 1, 200 do frames(1) end
local function find(id) for _, e in ipairs(lookup_ident(id) or {}) do if math.abs(e.lat - 54.3) < 1.5 and math.abs(e.lon - 18.6) < 2 then return e end end end
local A, Bw = find("OSLOG"), find("GD933")
assert(A and Bw, "OSLOG / GD933 not in the nav data")
print(string.format("OSLOG %.4f %.4f  GD933 %.4f %.4f  true course %.1f  aircraft variation %.1f", A.lat, A.lon, Bw.lat, Bw.lon, gc_brg(A.lat, A.lon, Bw.lat, Bw.lon), POS.magvar_auto))
for _, s in ipairs({ -1, 1 }) do
	sasl.getMagneticVariation = function() return s * 6.0 end
	MV_SIGN = false
	local mv = magvar_at(Bw.lat, Bw.lon)
	print(string.format("sim model returns %+.1f: magvar_at %+.1f (sign %d), OSLOG->GD933 magnetic %.0f", s * 6.0, mv, MV_SIGN or 0,
		norm360(gc_brg(A.lat, A.lon, Bw.lat, Bw.lon) - mv)))
end
