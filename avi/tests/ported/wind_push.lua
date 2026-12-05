-- wind-aware replacement for the stub's frames(): true heading, TAS and the X-Plane wind datarefs (magnetic, FROM)
-- are fed separately from the ground track / ground speed. Set WX.psi / WX.tas / WX.wdir (true) / WX.wspd.
local magvar = 6
WX = { psi = nil, tas = nil, wdir = 0, wspd = 0 }
function frames(n)
	local P = PROPS
	for i = 1, n do
		P["sim/flightmodel/position/latitude"] = W.lat; P["sim/flightmodel/position/longitude"] = W.lon
		P["sim/cockpit2/gauges/indicators/altitude_ft_pilot"] = W.alt
		P["sim/flightmodel/position/groundspeed"] = W.gs / 1.943844
		local psi = WX.psi or W.hdg
		P["sim/flightmodel/position/hpath"] = W.hdg; P["sim/flightmodel/position/true_psi"] = psi; P["sim/flightmodel/position/mag_psi"] = (psi - magvar) % 360
		P["sim/flightmodel/position/true_airspeed"] = (WX.tas or W.gs) / 1.943844; P["sim/flightmodel/misc/machno"] = (WX.tas or W.gs) / 600
		P["sim/cockpit2/gauges/indicators/wind_heading_deg_mag"] = (WX.wdir - magvar) % 360
		P["sim/cockpit2/gauges/indicators/wind_speed_kts"] = WX.wspd
		P["sim/flightmodel/failures/onground_any"] = W.ground and 1 or 0
		P["sim/flightmodel/weight/m_fuel_total"] = 30000; P["sim/cockpit2/engine/indicators/fuel_flow_kg_sec"] = { 0.8, 0.8, 0.8 }
		P["sim/flightmodel/weight/m_total"] = 90000; P["sim/time/zulu_time_sec"] = (P["sim/time/zulu_time_sec"] or 36000) + (P["tu154b2/custom/time/frame_time"] or 0)
		update(); draw()
	end
end
