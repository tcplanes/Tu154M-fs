const fs = require('fs'), path = require('path');
const SEAT = { PILOT_0: [-0.491, -0.068, 19.283], PILOT_1: [0.491, -0.068, 19.283] };
let bad = 0;
for (const dir of process.argv.slice(2)) {
  const md = path.join(dir, 'model');
  const mc = fs.readdirSync(md).find(f => f.toLowerCase() === 'model.cfg');
  let s = fs.readFileSync(path.join(md, mc), 'utf8');
  if (!/withExterior_showInterior\s*=/.test(s)) {
    const nl = s.includes('\r\n') ? '\r\n' : '\n';
    s = s.replace(/(\[model\.options\][^\[]*?)(\s*)$/, (m, a) => a.replace(/\s*$/, '') + nl + 'withExterior_showInterior=true' + nl);
    if (!/withExterior_showInterior=true/.test(s)) { console.log(dir + ': model.cfg has no [model.options]'); bad = 3; }
    fs.writeFileSync(path.join(md, mc), s);
  }
  let ng = 0;
  for (const f of fs.readdirSync(md).filter(f => /^x\d+_.*_ext\.gltf$|^x0_.*_interior\.gltf$/i.test(f))) {
    const p = path.join(md, f), g = JSON.parse(fs.readFileSync(p, 'utf8'));
    const root = g.nodes[g.scenes[0].nodes[0]];
    if (root.rotation || root.scale) { console.log(p + ': root has rotation/scale, skipped'); bad = 3; continue; }
    const rt = root.translation || [0, 0, 0];
    for (const [name, w] of Object.entries(SEAT)) {
      const uid = { ASOBO_unique_id: { id: f.split('_')[0] + '_' + name } };
      const have = g.nodes.find(n => n.name === name);
      if (have) { if (!(have.extensions && have.extensions.ASOBO_unique_id)) { have.extensions = Object.assign(have.extensions || {}, uid); ng++; } continue; }
      g.nodes.push({ name, translation: w.map((v, j) => +(v - rt[j]).toFixed(4)), extensions: uid });
      (root.children = root.children || []).push(g.nodes.length - 1);
      ng++;
    }
    fs.writeFileSync(p, JSON.stringify(g));
  }
  const ap = path.join(dir, 'aircraft.cfg');
  let a = fs.readFileSync(ap, 'utf8');
  if (!/pilot_attach_node/.test(a)) {
    const nl = a.includes('\r\n') ? '\r\n' : '\n';
    const add = ['pilot = "Pilot_Male_Uniform"', 'copilot = "Pilot_Female_Uniform"', 'pilot_default_animation = "Idle1_PoseAirliner"',
      'copilot_default_animation = "Idle2_PoseAirliner"', 'pilot_attach_node = "PILOT_0"', 'copilot_attach_node = "PILOT_1"'].join(nl);
    a = a.replace(/\[PILOT\]\r?\n/, m => m + add + nl);
    if (!/pilot_attach_node/.test(a)) { console.log(ap + ': no [PILOT]'); bad = 3; }
    fs.writeFileSync(ap, a);
  }
  console.log(dir + ': showInterior + ' + ng + ' attach nodes + [PILOT] avatars');
}
process.exit(bad);
