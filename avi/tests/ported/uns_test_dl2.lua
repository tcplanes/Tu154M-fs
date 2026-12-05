-- Tu-154M: datalink on both CDUs, alerts on both, SimBrief FLT ID -> FLT NBR (both FMSs) + datalink callsign
STUB_WAIT_NAVDB = true; dofile([[%USERPROFILE%\Documents\Tu154M_MSFS\avi\tests\uns_stub.lua]])
for i = 1, 200 do frames(1) end
print("FMS2_ON", FMS2_ON)
-- 1. FMS2 may open the datalink pages
fms_with(2, function() goto_page("DL"); print("FMS2 goto DL ->", UI.page, UI.err or "") end)
-- 2. an uplink message alerts both units
local n1, n2 = msg_new_count(), fms_with(2, msg_new_count)
dl_msg_all("UNILINK MSG RCVD", 1)
print(string.format("new msgs FMS1 %d -> %d, FMS2 %d -> %d", n1, msg_new_count(), n2, fms_with(2, msg_new_count)))
-- 3. SimBrief OFP with an ATC callsign, loaded on FMS2's CDU
SB.ofp = { orig = "EPWA", dest = "EPGD", fixes = {}, route = "", flt = "TCP123", crz = 24000, cs = "TCP3PE", cpt_time = 0 }
DL.callsign = ""; SETTINGS.callsign = ""; FPL.flt_id = ""
local ok, e = fms_with(2, sb_load)
print("sb_load on FMS2:", tostring(ok), tostring(e))
print("FLT NBR FMS1", FPL.flt_id, "FMS2", fms_with(2, function() return FPL.flt_id end), "| DL.callsign", DL.callsign, "SETTINGS.callsign", SETTINGS.callsign)
-- 4. no ATC callsign in the OFP: airline + flight number
SB.ofp.cs = ""; sb_load()
print("fallback FLT NBR", FPL.flt_id, "DL.callsign", DL.callsign)
-- 5. CPDLC connected with another callsign: kept
DL.cpdlc = "EPWW"; DL.callsign = "TCP999"; SB.ofp.cs = "TCP3PE"; sb_load()
print("CPDLC connected: DL.callsign", DL.callsign, "FLT NBR", FPL.flt_id)
DL.cpdlc = nil
