// systems.cfg [ELECTRICAL] in the MSFS 2024 format -> the MSFS 2020 format (used by port_2020.js).
// MSFS 2024 writes named parts joined by line.N (supplier/consumer configs, #Connection:A,B); MSFS 2020 reads the buses
// but none of the parts, so nothing had power (starters, fuel pumps, lights). MSFS 2020 wants circuit/battery/alternator/
// externalpower entries that name their buses themselves (Connections:bus.N).
'use strict';
module.exports = function elec2020(text) {
  const L = text.split(/\r?\n/);
  const a = L.findIndex(l => /^\[ELECTRICAL\]\s*$/i.test(l));
  if (a < 0) throw new Error('systems.cfg: no [ELECTRICAL]');
  let b = L.findIndex((l, i) => i > a && /^\[/.test(l));
  if (b < 0) b = L.length;
  const parts = [];
  for (const l of L.slice(a + 1, b)) {
    const m = /^\s*(\w+)\.\d+\s*=\s*([^;]*)/.exec(l);
    if (!m) continue;
    const f = {};
    for (const kv of m[2].split('#')) { const i = kv.indexOf(':'); if (i > 0) f[kv.slice(0, i).trim()] = kv.slice(i + 1).trim(); }
    parts.push({ kind: m[1].toLowerCase(), name: f.Name, f });
  }
  const of = k => parts.filter(x => x.kind === k);
  const buses = of('bus'), bi = {};
  buses.forEach((x, i) => { bi[x.name] = i + 1; });
  const conn = {};
  const busConn = buses.map(() => new Set());
  for (const ln of of('line')) {
    const [x, y] = (ln.f.Connection || '').split(',').map(t => t.trim());
    if (bi[x] && bi[y]) { busConn[bi[y] - 1].add(bi[x]); busConn[bi[x] - 1].add(bi[y]); continue; }   // both ways: a closed line feeds either side
    const bus = bi[x] || bi[y], other = bi[x] ? y : x;
    if (bus && other) (conn[other] = conn[other] || []).push(bus);
  }
  const cs = n => {
    const c = conn[n];
    if (!c || !c.length) throw new Error('systems.cfg: ' + n + ' is on no bus');
    return c.map(i => 'bus.' + i).join(', ');
  };
  const o = ['[ELECTRICAL]', '; generated for MSFS 2020 by port_2020.js (tools/elec2020.js) from the MSFS 2024 electrical system'];
  buses.forEach((x, i) => {
    const c = busConn[i].size ? 'Connections:' + [...busConn[i]].map(k => 'bus.' + k).join(', ') + '#' : '';
    o.push(`bus.${i + 1} = ${c}Name:${x.name}`);
  });
  of('battery').forEach((x, i) => o.push(`battery.${i + 1} = Connections:${cs(x.name)}#Capacity:50#Voltage:curve.1#Name:${x.name}`));
  let alt = 0, eng = 0;
  for (const g of of('generator')) {
    const apu = /apu/i.test(g.name);
    o.push(`alternator.${++alt} = Connections:${cs(g.name)}#${apu ? 'IsOnAPU:1' : 'iEng:' + eng++}#RatedVoltage:28#Load:curve.2#Name:${g.name}`);
  }
  of('externalpower').forEach((x, i) => o.push(`externalpower.${i + 1} = Connections:${cs(x.name)}#RatedVoltage:28#Load:1200#Name:${x.name}`));
  o.push('curve.1 = 0:21, 0.1:22.5, 0.5:24, 0.9:25, 1:25.4', 'curve.2 = 0.1:0, 0.12:100, 0.15:250, 0.22:300');
  const POW = { ConSmall: '0.5, 3, 20.0', ConLight: '5, 20, 20.0', ConMotor: '100, 600, 20.0' };
  const idx = {};
  // 05/12 user ("cockpit way too bright" in MSFS 2020): powered panel / pedestal / glareshield / cabin circuits switch the
  // ~60 cockpit lightdefs on at full in MSFS 2020 (its LIGHT POTENTIOMETERs ignore the systems app); leave them unpowered
  // as in RC-20 (exterior lights, radios, starters, pumps keep their circuits)
  // 06/12 user (MSFS 2020 night lighting dead): the native package dims them through LIGHT_POTENTIOMETER_SET calculator
  // code (works in 2020; the exe's SimConnect events could not carry the index) -> keep the cockpit circuits again
  const circuits = of('circuit');
  circuits.forEach((c, i) => {
    const t = c.f.Type;
    idx[t] = (idx[t] || 0) + 1;
    const pw = /STARTER/.test(t) ? '2000, 3500, 20.0' : POW[c.f.ConsumerCfg] || POW.ConSmall;
    o.push(`circuit.${i + 1} = Type:${t}:${idx[t]}#Connections:${cs(c.name)}#Power:${pw}#Name:${c.name}`);
  });
  if (!circuits.some(c => /CIRCUIT_STARTER/.test(c.f.Type))) throw new Error('systems.cfg: no starter circuits');
  return [...L.slice(0, a), ...o, '', ...L.slice(b)].join('\r\n');
};
