// COORD post-pass (02/12 user test 2: "efb is not working, the tablet is rotating only"): with the EFB screen MouseRects
// removed (fix_efb_touch.js) a tap on the laptop screen hit (a) the invisible "Laptop EFB: rotate" hotspot m1014 that sits in
// the middle of the screen (X-Plane gives the screen manipulator priority, MSFS picks the rotate mesh) and (b) the old-iPad
// touch proxy m1017_clk, which covers the whole screen and stayed clickable while the old iPad is hidden.
// Now: m1014 never shown (rotate = RIGHT click on the EFB screen, gauge.cpp mouse -> T154_HOST_MOUSE "rdown"), m1017_clk
// follows the visibility of m1017. Usage: node tools/fix_efb_proxies.js <model dir> (idempotent)
const fs = require('fs'), path = require('path');
const X = path.join(process.argv[2], 'TU154M_2024_interior.xml');
let xml = fs.readFileSync(X, 'utf8');
const vis = id => new RegExp('(<Component ID="VIS_' + id + '" Node="' + id + '">\\s*<UseTemplate Name="ASOBO_GT_Visibility_Code">\\s*<VISIBILITY_CODE>)([^<]*)(</VISIBILITY_CODE>)');
let n = 0;
xml = xml.replace(vis('tu154_cockpit_m1014'), (a, p, c, s) => { if (c !== '0') n++; return p + '0' + s; });
const m17 = xml.match(vis('tu154_cockpit_m1017'));
if (!m17) throw new Error('VIS m1017 not found');
if (!xml.includes('Component ID="VIS_tu154_cockpit_m1017_clk"')) {
  const comp = '\t\t<Component ID="VIS_tu154_cockpit_m1017_clk" Node="tu154_cockpit_m1017_clk">\r\n\t\t\t<UseTemplate Name="ASOBO_GT_Visibility_Code">\r\n\t\t\t\t<VISIBILITY_CODE>' + m17[2] + '</VISIBILITY_CODE>\r\n\t\t\t</UseTemplate>\r\n\t\t</Component>\r\n';
  const at = xml.indexOf('\t\t<Component ID="VIS_tu154_cockpit_m1017" ');
  xml = xml.slice(0, at) + comp + xml.slice(at); n++;
}
fs.writeFileSync(X, xml);
console.log('fix_efb_proxies: ' + n + ' changes (m1014 rotate hotspot hidden, m1017_clk gated)');
