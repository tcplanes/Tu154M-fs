// COORD post-pass (02/12 user test: "EFB is not working - cannot click on the screen"): the touch MouseRects stored
// (M:X)/(M:Y), which in MSFS are SCREEN cursor pixels (SDK examples use them for drag deltas), not 0..1 on the mesh -> every
// tap landed at the clamped corner. EFB_LAND / EFB_PORT now take no MouseRect: their click proxies (<node>_clk) are hidden,
// so a 3D click on the TU154_EFB screen reaches tu154_efb_mouse_callback (texture px) -> T154_HOST_MOUSE("efb") ->
// avionics.hit(), the pop-out path. Usage: node tools/fix_efb_touch.js <model dir> [AREA ...] (idempotent)
const fs = require('fs'), path = require('path');
const X = path.join(process.argv[2], 'TU154M_2024_interior.xml');
const AREAS = process.argv.length > 3 ? process.argv.slice(3) : ['EFB_LAND', 'EFB_PORT'];
let xml = fs.readFileSync(X, 'utf8'), n = 0;
const hidden = [];
xml = xml.replace(/[ \t]*<Component ID="([^"]+)" Node="([^"]+)">\s*<MouseRect>[\s\S]*?<\/MouseRect>\s*<\/Component>\r?\n?/g, (all, id, node) => {
  if (!AREAS.some(a => all.includes(`L:T154_TOUCH_${a}_CNT`))) return all;
  n++; hidden.push(node);
  return `\t\t<Component ID="HIDE_${id}" Node="${node}"><Visibility><Parameter><Code>0</Code></Parameter></Visibility></Component>\r\n`;
});
fs.writeFileSync(X, xml);
console.log(`fix_efb_touch: ${n} touch MouseRects removed, proxies hidden: ${hidden.join(' ')}`);
