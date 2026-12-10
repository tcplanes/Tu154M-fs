const fs = require('fs'), path = require('path');
const SEAT = { PILOT_0: [0.491, -0.068, 19.283] };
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
    for (const n of g.nodes) if (n.name === 'PILOT_0' && n.translation && n.translation[0] < 0) { n.translation[0] = -n.translation[0]; ng++; }
    for (const n of g.nodes) if (n.name === 'PILOT_0' && !n.scale) { n.scale = [0.001, 0.001, 0.001]; ng++; }
    for (const n of g.nodes) if (n.name === 'CREW_FO_NONE' && !n.scale) { n.scale = [0.001, 0.001, 0.001]; ng++; }
    for (const n of g.nodes) if (n.name === 'PILOT_1') {
      n.name = 'CREW_FO_NONE'; n.scale = [0.001, 0.001, 0.001];
      if (n.extensions && n.extensions.ASOBO_unique_id) n.extensions.ASOBO_unique_id.id = f.split('_')[0] + '_CREW_FO_NONE';
      ng++;
    }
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
    const add = ['pilot = "T154N_NO_PILOT"', 'pilot_default_animation = "Idle1_PoseAirliner"', 'pilot_attach_node = "PILOT_0"',
      'copilot = "T154N_NO_COPILOT"', 'copilot_attach_node = "CREW_FO_NONE"'].join(nl);
    a = a.replace(/\[PILOT\]\r?\n/, m => m + add + nl);
    if (!/pilot_attach_node/.test(a)) { console.log(ap + ': no [PILOT]'); bad = 3; }
    fs.writeFileSync(ap, a);
  }
  {
    const b = fs.readFileSync(ap, 'utf8'), c = b.replace(/^pilot = (?!"T154N_NO_PILOT").*$/m, 'pilot = "T154N_NO_PILOT"');
    if (c !== b) fs.writeFileSync(ap, c);
  }
  {
    const b = fs.readFileSync(ap, 'utf8'), c = b.replace(/^copilot(_default_animation|_attach_node)? = (?!"T154N_NO_COPILOT"|"CREW_FO_NONE").*\r?\n/gm, '');
    if (c !== b) fs.writeFileSync(ap, c);
  }
  console.log(dir + ': showInterior + ' + ng + ' attach nodes + [PILOT] avatars');
}
process.exit(bad);
