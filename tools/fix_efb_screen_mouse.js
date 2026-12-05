// COORD post-pass (02/12 22:10 live: 0 DOM mouse events reached the EFB gauge page on 3D clicks). MSFS only forwards a 3D
// click on a gauge-textured mesh to the HTML gauge (DOM mousedown/up/move) when that mesh carries a MouseRect; FlyByWire's
// EFB screen uses ASOBO_GT_MouseRect with CALLBACKCODE 0 and a Hand cursor. Same here for the TU154_EFB screen meshes.
// Usage: node tools/fix_efb_screen_mouse.js <model dir> [node ...]   (idempotent)
const fs = require('fs'), path = require('path');
const X = path.join(process.argv[2], 'TU154M_2024_interior.xml');
const NODES = process.argv.length > 3 ? process.argv.slice(3) : ['tu154_cockpit_m1015', 'tu154_cockpit_m1016'];
let xml = fs.readFileSync(X, 'utf8'), n = 0;
for (const node of NODES) {
  const id = `TOUCH_${node}`;
  // v1 (22:09) was an ENABLED MouseRect with callback 0: it swallowed the clicks (22:22 live: 0 DOM events, 0 L:vars).
  // v2 = FlyByWire's EFB: the rect is Disabled + PrioritizeVCockpits, so the click goes to the VCockpit gauge.
  xml = xml.replace(new RegExp(`[ \\t]*<Component ID="${id}" Node="${node}">[\\s\\S]*?</Component>\\r?\\n`), '');
  const block =
    `\t\t<Component ID="${id}" Node="${node}">\r\n` +
    `\t\t\t<MouseRect>\r\n` +
    `\t\t\t\t<IMCursorsInstances><IMDefault><Cursor>Hand</Cursor></IMDefault><IMDrag><Cursor>Hand</Cursor></IMDrag></IMCursorsInstances>\r\n` +
    `\t\t\t\t<IMMouseFlagsInstances><IMDefault>LeftSingle+LeftRelease+LeftDrag+Move+WheelUp+WheelDown+RightSingle+Leave</IMDefault><IMDrag>Lock+Unlock+Leave</IMDrag></IMMouseFlagsInstances>\r\n` +
    `\t\t\t\t<IMTooltipsInstances><IMDefault><TooltipID>EFB touchscreen</TooltipID></IMDefault></IMTooltipsInstances>\r\n` +
    `\t\t\t\t<Disabled>True</Disabled>\r\n` +
    `\t\t\t\t<PrioritizeVCockpits>True</PrioritizeVCockpits>\r\n` +
    `\t\t\t\t<CallbackCode><IMCodeInstances><IMDefault>0</IMDefault><IMDrag>0</IMDrag></IMCodeInstances></CallbackCode>\r\n` +
    `\t\t\t</MouseRect>\r\n` +
    `\t\t</Component>\r\n`;
  const at = xml.indexOf(`\t\t<Component ID="HIDE_CLICK_${node}"`);
  if (at < 0) { console.log('no anchor for', node); continue; }
  xml = xml.slice(0, at) + block + xml.slice(at);
  n++;
}
fs.writeFileSync(X, xml);
console.log(`fix_efb_screen_mouse: ${n} EFB screen MouseRects added`);
