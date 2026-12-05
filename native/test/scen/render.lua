-- TEST scenario: default of `t154n render` (native only; on the Lua side SC.shot does nothing).
--   env T154_RENDER_PRE  = a scenario (relative to native/test/scen/) run first to reach a state, e.g. engines.lua
--       T154_RENDER_SECS = seconds to run before the shots (default 2)
--   PNGs: panel.png (4096 x 3096) and efb.png (1536 x 1536) in --shots DIR (default native/test/out/shots)
local pre = SC.getenv("T154_RENDER_PRE")
if pre and pre ~= "" then SC.dofile(pre) end
SC.frame(SC.secs(tonumber(SC.getenv("T154_RENDER_SECS") or "2") or 2))
SC.check("render.panel", SC.shot("panel", "panel.png"), "panel.png")
SC.check("render.efb", SC.shot("efb", "efb.png"), "efb.png")
