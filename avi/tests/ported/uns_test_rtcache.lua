-- screen cache: two draw passes per frame at 30 fps -> MFD redrawn <= 20x/s, CDU <= 15x/s, once per frame at most;
-- popup uses the cached picture; without render targets everything is drawn directly (as before)
STUB_WAIT_NAVDB = true; dofile([[%USERPROFILE%\Documents\Tu154M_MSFS\avi\tests\uns_stub.lua]])
for i = 1, 150 do frames(1) end
local T = 0
local real_clock = os.clock
os.clock = function() return T end
local n_mfd, n_cdu, blits, rts = 0, 0, 0, 0
local real_mfd, real_cdu = draw_mfd, draw_cdu
draw_mfd = function(...) n_mfd = n_mfd + 1; return real_mfd(...) end
draw_cdu = function(...) n_cdu = n_cdu + 1; return real_cdu(...) end
sasl.gl.createRenderTarget = function(w, h) rts = rts + 1; return 900 + rts end
sasl.gl.setRenderTarget = function() end
sasl.gl.restoreRenderTarget = function() end
sasl.gl.saveGraphicsContext = sasl.gl.saveGraphicsContext or function() end
sasl.gl.restoreGraphicsContext = sasl.gl.restoreGraphicsContext or function() end
local real_tex = sasl.gl.drawTexture
sasl.gl.drawTexture = function(id, ...) if type(id) == "number" and id > 900 then blits = blits + 1 end; if real_tex then return real_tex(id, ...) end end
local FR = 90   -- 3 s at 30 fps
for f = 1, FR do
	T = T + 1 / 30
	update()
	draw(); draw()                       -- SASL multipass: non-lit + lit
end
print(string.format("3 s, 30 fps, 2 passes: render targets %d, MFD draws %d (was %d), CDU draws %d (was %d), blits %d",
	rts, n_mfd, FR * 2, n_cdu, FR * 2 * (FMS2_ON and 2 or 1), blits))
print("popup uses cached MFD picture:", tostring(mfd_cached_rt() ~= nil))
-- fallback: no render targets
SCREEN_CACHE = false; n_mfd = 0
update(); draw(); draw()
print("SCREEN_CACHE off: MFD draws per frame", n_mfd)
os.clock = real_clock
