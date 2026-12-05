STUB_WAIT_NAVDB = true; dofile([[%USERPROFILE%\Documents\Tu154M_MSFS\avi\tests\uns_stub.lua]])
CLIP = "abcDEF123xyz"
sasl.getClipboardText = function() return CLIP end
local XML = [[<?xml version="1.0"?><OFP><fetch><userid>123456</userid><status>Success</status></fetch>
<general><icao_airline>TCP</icao_airline><flight_number>3901</flight_number><route>BAMSO L29 SOXER M985 GOVRI</route><initial_altitude>33000</initial_altitude></general>
<origin><icao_code>EPWA</icao_code></origin><destination><icao_code>EPKK</icao_code></destination>
<navlog>
<fix><ident>WA901</ident><type>wpt</type><via_airway>BAMS7G</via_airway><is_sid_star>1</is_sid_star><pos_lat>52.2</pos_lat><pos_long>20.9</pos_long></fix>
<fix><ident>BAMSO</ident><type>wpt</type><via_airway>BAMS7G</via_airway><is_sid_star>1</is_sid_star><pos_lat>52.4</pos_lat><pos_long>20.6</pos_long></fix>
<fix><ident>TOC</ident><type>ltlg</type><via_airway>L29</via_airway><is_sid_star>0</is_sid_star><pos_lat>52.3</pos_lat><pos_long>20.4</pos_long></fix>
<fix><ident>SOXER</ident><type>wpt</type><via_airway>L29</via_airway><is_sid_star>0</is_sid_star><pos_lat>51.5</pos_lat><pos_long>20.2</pos_long></fix>
<fix><ident>GOVRI</ident><type>wpt</type><via_airway>M985</via_airway><is_sid_star>0</is_sid_star><pos_lat>50.107</pos_lat><pos_long>21.032</pos_long></fix>
<fix><ident>TOD</ident><type>ltlg</type><via_airway>DCT</via_airway><is_sid_star>0</is_sid_star><pos_lat>50.3</pos_lat><pos_long>20.9</pos_long></fix>
<fix><ident>KK411</ident><type>wpt</type><via_airway>GOVR4G</via_airway><is_sid_star>1</is_sid_star><pos_lat>50.0</pos_lat><pos_long>20.0</pos_long></fix>
<fix><ident>EPKK</ident><type>apt</type><via_airway>GOVR4G</via_airway><is_sid_star>0</is_sid_star><pos_lat>50.077</pos_lat><pos_long>19.784</pos_long></fix>
</navlog></OFP>]]
function downloadFileContentsAsync(url, cb) print("GET " .. url:gsub("userid=%d+", "userid=<id>")); cb(url, XML, true, nil) end
key("enter")
key("data"); key("lsk_l4"); screen("DATALINK"); key("lsk_r1"); screen("SETUP")
key("lsk_l1"); screen("SETUP logon cursor (PASTE shown)"); key("lsk_l5"); screen("after paste")
print("logon pasted ok: " .. tostring(DL.logon == CLIP))
CLIP = "123456"; key("lsk_l3"); key("lsk_l5"); screen("simbrief id pasted")
key("lsk_r5"); key("lsk_r2"); screen("FPL UPLINK"); key("lsk_l1"); screen("UPLINK received")
key("lsk_l5"); screen("FPL loaded"); key("next"); screen("FPL 2")
for k, it in ipairs(FPL.items) do io.write(string.format("%d:%s(%s) ", k, it.w and it.w.id or it.t, it.via or it.proc or "")) end print()
key("data"); key("lsk_l4"); screen("DATALINK (MSG LOG glyphs)")
print("OVERLAPS: " .. #OVERLAPS); for i = 1, math.min(10, #OVERLAPS) do print("  " .. OVERLAPS[i]) end
print("errors " .. DBG.errors .. " " .. DBG.last_error)
