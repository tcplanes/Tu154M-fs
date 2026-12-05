dofile([[%USERPROFILE%\Documents\Tu154M_MSFS\avi\tests\uns_stub.lua]])
frames(2); screen("t=1s")
frames(10); screen("t=6s")
frames(10); screen("t=11s")
local n=0; while not NAVDB.awy_ready and n < 4000 do frames(1); n = n + 1 end
print("navdb", n, NAVDB.n_idents, NAVDB.n_awy, NAVDB.cycle)
screen("ready")
print("errors", DBG and DBG.errors, DBG and DBG.last_error)
