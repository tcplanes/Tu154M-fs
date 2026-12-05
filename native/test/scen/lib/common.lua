-- TEST stream: shared scenario helpers, loaded before every scenario on BOTH sides (native desk twin: world.cpp; Lua
-- reference: native/test/ref/scen_lua.lua). Only the SC primitives are used here, so both sides execute the same steps.
local SW = "tu154b2/custom/switchers/"
local BT = "tu154b2/custom/buttons/"
SC.SW, SC.BT = SW, BT
local floor = math.floor

function SC.secs(s) return floor(s * 30 + 0.5) end
function SC.g(n, i) return tonumber(SC.get(n, i)) or 0 end

-- wait for cond() (checked every `step` frames); returns ok, frames until cond first held. ALWAYS runs maxf frames, so
-- both sides stay frame-aligned for the ref diff even when native and tu154 reach the condition at different times
-- (set SC.wait_early = true in a scenario to return at once instead).
function SC.wait(cond, maxf, step)
	step = step or 15
	local f, hit = 0, nil
	while f < maxf do
		if not hit and cond() then hit = f; if SC.wait_early then return true, f end end
		SC.frame(step); f = f + step
	end
	if not hit and cond() then hit = f end
	return hit ~= nil, hit or f
end

-- a cockpit button: dataref 1 for `frames`, then 0 (what the click's press / release writes)
function SC.button(name, frames)
	SC.set(name, 1); SC.frame(frames or 8); SC.set(name, 0); SC.frame(2)
end
-- a command: begin, `frames` frames, end
function SC.press(cmd, frames)
	SC.cmd(cmd, 0); SC.frame(frames or 2); SC.cmd(cmd, 2); SC.frame(1)
end
-- a held command (X-Plane: begin, continue every frame, end), e.g. sim/flight_controls/brakes_regular
function SC.hold(cmd, frames)
	SC.cmd(cmd, 0); SC.frame(1)
	for _ = 2, frames or 30 do SC.cmd(cmd, 1); SC.frame(1) end
	SC.cmd(cmd, 2); SC.frame(1)
end
-- several switch datarefs at once: { [name] = v, ... } (names relative to switchers/ unless they start with tu154b2 / sim)
function SC.switches(t)
	local k = {}
	for n in pairs(t) do k[#k + 1] = n end
	table.sort(k)   -- fixed order: both sides write in the same order
	for _, n in ipairs(k) do
		local full = (n:find("^tu154b2/") or n:find("^sim/")) and n or (SW .. n)
		SC.set(full, t[n])
	end
end

-- tu154-M random failures off (the Lua side seeds math.random, native has its own generator: failures would differ)
function SC.no_failures()
	SC.set("tu154b2/custom/failures/failures_enabled", 0)
end

-- fuel on board, kg per X-Plane tank (m_fuel[0..5])
function SC.fuel(kgs)
	for i, kg in ipairs(kgs) do SC.set("sim/flightmodel/weight/m_fuel", kg, i - 1) end
end

-- ---------------------------------------------------------------------------------------------------------------------
-- scripted flight: the MSFS world has no flight model, so the flight path is put into its SimVars every frame (in the
-- units host/tests/mock_msfs.lua stores: meters, meters per second, degrees; reads in feet / knots / fpm are converted there)
local P = { alt = 110, ias = 0, vs = 0, hdg = 330, pitch = 0, bank = 0, gnd = 1, lat = 52.1657, lon = 20.9671, flaps = 0 }
SC.P = P
local GROUND = 110
local function isa(h)   -- ISA + 0 (field 10 C at 110 m): temperature C, pressure mbar
	local t = 10 - 0.0065 * (h - GROUND)
	local p = 1013.25 * (1 - 2.25577e-5 * h) ^ 5.25588
	return t, p
end
function SC.put_flight()
	local t, p = isa(P.alt)
	local tas = P.ias * math.sqrt(1013.25 / p * (t + 273.15) / 288.15)
	local a = 20.0468 * math.sqrt(t + 273.15)
	local put = SC.putA
	put("PLANE ALTITUDE", "meters", P.alt); put("INDICATED ALTITUDE", "meters", P.alt)
	put("PRESSURE ALTITUDE", "meters", P.alt)
	put("PLANE ALT ABOVE GROUND", "meters", P.alt - GROUND); put("PLANE ALT ABOVE GROUND MINUS CG", "meters", math.max(0, P.alt - GROUND - 2))
	put("RADIO HEIGHT", "meters", P.alt - GROUND)
	put("AIRSPEED INDICATED", "meters per second", P.ias); put("AIRSPEED TRUE", "meters per second", tas)
	put("GROUND VELOCITY", "meters per second", tas); put("AIRSPEED MACH", "mach", tas / a)
	put("VERTICAL SPEED", "meters per second", P.vs)
	put("PLANE PITCH DEGREES", "degrees", -P.pitch); put("PLANE BANK DEGREES", "degrees", -P.bank)   -- MSFS sign: nose up < 0
	put("PLANE HEADING DEGREES TRUE", "degrees", P.hdg); put("PLANE HEADING DEGREES MAGNETIC", "degrees", P.hdg - 6)
	put("INCIDENCE ALPHA", "degrees", P.gnd == 1 and 0 or 3)
	put("SIM ON GROUND", "bool", P.gnd)
	put("AMBIENT TEMPERATURE", "celsius", t); put("TOTAL AIR TEMPERATURE", "celsius", t + (tas * tas) / 2010)
	put("AMBIENT PRESSURE", "millibars", p)
	put("PLANE LATITUDE", "degrees", P.lat); put("PLANE LONGITUDE", "degrees", P.lon)
end
-- fly linearly to the target values (any of P's fields) in `secs` seconds, putting the flight path every frame
function SC.fly(target, secs)
	local n = SC.secs(secs)
	local from = {}
	for k in pairs(target) do from[k] = P[k] end
	for i = 1, n do
		local r = i / n
		for k, v in pairs(target) do
			if k == "gnd" then P.gnd = (r >= 1 or v == from.gnd) and v or from.gnd
			else P[k] = from[k] + (v - from[k]) * r end
		end
		-- position along the heading (no wind)
		local d = P.ias / 30
		P.lat = P.lat + d * math.cos(math.rad(P.hdg)) / 111120
		P.lon = P.lon + d * math.sin(math.rad(P.hdg)) / (111120 * math.cos(math.rad(P.lat)))
		SC.put_flight()
		SC.frame(1)
	end
end

-- L:vars of the module (native: the desk L:var store through the world's MSFS.L proxy; the Lua side has no MSFS L:var
-- store for module-only L:vars such as T154M_*, so they read 0 there: use them in `if SC.side == "native"` blocks)
function SC.lget(n) local L = MSFS and MSFS.L; return L and tonumber(L[n]) or 0 end
function SC.lset(n, v) local L = MSFS and MSFS.L; if L then L[n] = v end end
