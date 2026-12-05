// PM instrument quad (calibrated on Panel_Preview_0.png: TRANSAS black / glass_GNS / VBE boxes, +-4 px):
// natural rect = image w*SIZE x h*SIZE centred at POS + (0, PM_DY); CORNERS = per-corner deltas in panel px (NOT scaled by SIZE),
// order BL, TL, TR, BR. PM_DY = 262 = (3096 - 2048) / 4: the PM frame is offset from the Panel.png frame (bottom-left origin).
const PM_DY = 262;
function pmQuad(i, sz) {
  if (!i.pos || !sz) return null;
  const s = i.size || 1, hw = sz[0] * s / 2, hh = sz[1] * s / 2, cx = i.pos[0], cy = i.pos[1] + PM_DY;
  const c = i.corners && i.corners.length === 8 ? i.corners : [0, 0, 0, 0, 0, 0, 0, 0];
  return [[cx - hw + c[0], cy - hh + c[1]], [cx - hw + c[2], cy + hh + c[3]], [cx + hw + c[4], cy + hh + c[5]], [cx + hw + c[6], cy - hh + c[7]]];
}
module.exports = { pmQuad, PM_DY };
