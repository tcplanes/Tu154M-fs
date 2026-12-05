// BR-VIEW browser test server (offline): static files for the gauge test harness.
//   node view_http.js [port=47180]
//   /Pages/...  -> project/PackageSources/html_ui/Pages/... (the gauge exactly as packaged)
//   /test/...   -> native/gfx/web/... (harness: MSFS shim, replay / live modes)
//   /rec/...    -> native/gfx/out/... (recorded streams + reference frames from gfx_shot vrec / vref)
'use strict';
const http = require('http'), fs = require('fs'), path = require('path');
const NAT = path.join(__dirname, '..', '..'), ROOT = path.join(NAT, '..');
const MAP = { '/Pages/': path.join(ROOT, 'project', 'PackageSources', 'html_ui', 'Pages'), '/test/': path.join(NAT, 'gfx', 'web'), '/rec/': path.join(NAT, 'gfx', 'out') };
const TYPES = { '.html': 'text/html', '.js': 'text/javascript', '.css': 'text/css', '.png': 'image/png', '.rec': 'application/octet-stream', '.rgba': 'application/octet-stream' };
const port = +(process.argv[2] || 47180);
http.createServer((q, r) => {
  const u = decodeURIComponent(q.url.split('?')[0]);
  for (const k in MAP) {
    if (!u.startsWith(k)) continue;
    const f = path.normalize(path.join(MAP[k], u.slice(k.length)));
    if (!f.startsWith(MAP[k]) || !fs.existsSync(f) || fs.statSync(f).isDirectory()) break;
    r.writeHead(200, { 'Content-Type': TYPES[path.extname(f)] || 'application/octet-stream', 'Cache-Control': 'no-store' });
    fs.createReadStream(f).pipe(r);
    return;
  }
  r.writeHead(404); r.end('not found');
}).listen(port, '127.0.0.1', () => console.log('view_http: http://127.0.0.1:' + port + '/test/bridge_test.html'));
