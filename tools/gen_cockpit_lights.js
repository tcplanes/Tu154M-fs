#!/usr/bin/env node
// backups go to Documents/Tu154M_MSFS_backup_0410_comp: stray files in PackageSources break the ModularSimObject lister
// gen_cockpit_lights.js - Tu-154M MSFS cockpit lighting (03/12 user: "realistic and cosy", working dome light).
// Writes our own warm-incandescent light FX files (common/effects/T154_*.fx) and the interior lightdefs into systems.cfg
// between ";T154_CKPT_LIGHTS begin/end" (idempotent). Lamp positions follow the xp154 spill lights (cockpit_lt.obj, acf
// attachment 0 / 6.7 ft / 70 ft): MSFS ft = ((-z - 1.432) * 3.2808, x * 3.2808, (y + 2.042) * 3.2808) from the OBJ metres.
// Intensity per group = LIGHT POTENTIOMETER 30..37, written by the exe (sys/lights/cockpit_lights.cpp msfs_lights()).
// Spot convention (MSFS, seen in the sim 03/12): rotation 0,0,0 points FORWARD, +pitch (1st) tilts it DOWN, +heading (2nd)
// turns it RIGHT (Asobo turnoff lights -20 = left, A380 glareshield floods ~73 down). v1 assumed "0 = down" and lit the ceiling.
// Geometry (interior glTF, ft): eye 63.6/2.4, main panel face long ~66.1 vert -0.7..1.9, glareshield lip 65.9/2.1, pedestal
// top vert ~0.3 long 63..66, engineer panel on the right wall lat 2..3.5 long 57.4..64, ceiling vert ~4.5.
const fs = require('fs'), path = require('path');
const SO = path.join(__dirname, '../project/PackageSources/SimObjects/Airplanes/TU154M_2024/common');
const FT = 3.28084;
const pos = (x, y, z) => [(-z - 1.432) * FT, x * FT, (y + 2.042) * FT].map(v => v.toFixed(3)).join(',');

// Real Tu-154 (03/12 survey: comsy.ru / forumavia / Ershov memoir): instruments lit by their own small lamps (built-in or
// С-60/С-80 slot fixtures), WHITE in flight (red only briefly on approach / as backup), floods and plafonds = white СМ-28
// incandescent bulbs, crews keep floods low so the dials do the glowing. => warm-white (~2900 K) everywhere, floods weak.
// v2 (orange 255,176,96 lamps, floods 120) washed the panel to near-daylight at 60 % and spilled lamp patches on the paint.
const FX = {
  T154_FloodSpot:   { type: 'spot', color: [255, 206, 158], size: 0.05, range: 1.6, intensity: 40, soft: 0.9, inner: 25, outer: 80 },
  T154_ConsoleSpot: { type: 'spot', color: [255, 206, 158], size: 0.05, range: 1.2, intensity: 30, soft: 0.9, inner: 30, outer: 90 },
  T154_StripOmni:   { type: 'omni', color: [255, 206, 158], size: 0.05, range: 0.6, intensity: 2 },
  T154_SmallOmni:   { type: 'omni', color: [255, 200, 150], size: 0.02, range: 0.4, intensity: 1.5 },
  T154_DomeOmni:    { type: 'omni', color: [255, 216, 176], size: 0.12, range: 2.8, intensity: 10 },
  T154_DomeSpot:    { type: 'spot', color: [255, 216, 176], size: 0.10, range: 2.4, intensity: 45, soft: 0.9, inner: 50, outer: 120 },
  // instrument lamps: warm-white, range ~ the xp154 spill radius (0.12 m) so the light stays on the dial, not the panel paint
  T154_InstSpot:    { type: 'spot', color: [255, 212, 166], size: 0.01, range: 0.13, intensity: 150, soft: 0.8, inner: 35, outer: 75 },
  // ADI (PKP) / HSI (PNP) faces: large recessed dials, the small integral spots (0.13 m) never reached the ball and card
  // (04/12 user: night lighting of the artificial horizon and HSI very dim). Two lamps per dial, 0.32 m reach.
  T154_InstSpotL:   { type: 'spot', color: [255, 212, 166], size: 0.01, range: 0.32, intensity: 260, soft: 0.85, inner: 40, outer: 95 },
  T154_InstSpotS:   { type: 'spot', color: [255, 212, 166], size: 0.005, range: 0.07, intensity: 80, soft: 0.8, inner: 35, outer: 75 },
};
// [name, type, pot, x, y, z (OBJ m), rotation x,y,z, fx]
const L = [
  // 37 front panel flood: three lamps ahead of the pilots (xp154 spill positions), 40 deg down onto the main panel face
  ['ckpt_front_flood_L', 12, 37, -0.49, -1.33, -21.05, '40,0,0', 'T154_FloodSpot'],
  ['ckpt_front_flood_C', 12, 37, 0.00, -1.33, -21.05, '40,0,0', 'T154_FloodSpot'],
  ['ckpt_front_flood_R', 12, 37, 0.49, -1.33, -21.05, '40,0,0', 'T154_FloodSpot'],
  // 32 centre panel (xp154 "x" lamps, between the pilots): almost straight down onto the pedestal
  ['ckpt_center_L', 11, 32, -0.20, -1.305, -21.152, '80,0,0', 'T154_ConsoleSpot'],
  ['ckpt_center_R', 11, 32, 0.20, -1.305, -21.152, '80,0,0', 'T154_ConsoleSpot'],
  // 30 / 31 side consoles (xp154 vx / vy): down and a little outboard
  ['ckpt_console_L', 4, 30, -1.02, -1.596, -21.11, '70,-20,0', 'T154_ConsoleSpot'],
  ['ckpt_console_R', 4, 31, 1.02, -1.596, -21.11, '70,20,0', 'T154_ConsoleSpot'],
  // 33 overhead panel strip (xp154 z, 13 lamps -> 3 omni)
  ['ckpt_ovhd_L', 4, 33, -0.25, -0.925, -20.755, '0,0,0', 'T154_StripOmni'],
  ['ckpt_ovhd_C', 4, 33, 0.00, -0.925, -20.755, '0,0,0', 'T154_StripOmni'],
  ['ckpt_ovhd_R', 4, 33, 0.25, -0.925, -20.755, '0,0,0', 'T154_StripOmni'],
  // 34 flight engineer panel (xp154 L strip, 13 lamps -> 3 spots turned right onto the right-wall panel, 35 deg down)
  ['ckpt_eng_1', 4, 34, 0.672, -0.958, -19.15, '35,90,0', 'T154_ConsoleSpot'],
  ['ckpt_eng_2', 4, 34, 0.672, -0.958, -19.65, '35,90,0', 'T154_ConsoleSpot'],
  ['ckpt_eng_3', 4, 34, 0.672, -0.958, -20.15, '35,90,0', 'T154_ConsoleSpot'],
  // 35 KM lamps under the oil quantity indicator (xp154 V_msc)
  ['ckpt_km', 4, 35, 0.828, -1.274, -20.37, '0,0,0', 'T154_SmallOmni'],
  // 36 dome (plafond) lights: ceiling, between the pilot seats and over the engineer / navigator stations
  ['ckpt_dome_front', 10, 36, 0.00, -0.80, -20.05, '90,0,0', 'T154_DomeSpot'],
  ['ckpt_dome_front_amb', 10, 36, 0.00, -0.80, -20.05, '0,0,0', 'T154_DomeOmni'],
  ['ckpt_dome_aft', 10, 36, 0.10, -0.80, -18.85, '90,0,0', 'T154_DomeSpot'],
  ['ckpt_dome_aft_amb', 10, 36, 0.10, -0.80, -18.85, '0,0,0', 'T154_DomeOmni'],
];

function fxText(f) {
  const c = f.color.join(', ');
  return `[Library Effect]
Lifetime=5
Version=2.00
Radius=-1

[Properties]
Spot=1
Tower=1
Map=1

[Emitter.0]
Lifetime=1.00, 1.00
Delay=0.00, 0.00
Bounce=0.00
Light=1
No Interpolate=1
Rate=1.00, 1.00
X Emitter Velocity=0.00, 0.00
Y Emitter Velocity=0.00, 0.00
Z Emitter Velocity=0.00, 0.00
Drag=0.00, 0.00
X Particle Velocity=0.00, 0.00
Y Particle Velocity=0.00, 0.00
Z Particle Velocity=0.00, 0.00
X Rotation=0.00, 0.00
Y Rotation=0.00, 0.00
Z Rotation=0.00, 0.00
X Offset=0.0, 0.0
Y Offset=0.0, 0.0
Z Offset=0.0, 0.0

[Particle.0]
Lifetime=0.00, 0.00
Type=19
X Scale=0.10, 0.10
Y Scale=0.10, 0.10
Z Scale=0.00, 0.00
X Scale Rate=0.00, 0.00
Y Scale Rate=0.00, 0.00
Z Scale Rate=0.00, 0.00
Drag=0.00, 0.00
Color Rate=0.00, 0.00
X Offset=0.00, 0.00
Y Offset=0.00, 0.00
Z Offset=0.00, 0.00
Fade In=0.50, 0.50
Fade Out=0.50, 0.50
Rotation=0.00, 0.00
Static=1
Face=1, 1, 1

[ParticleAttributes.0]
Blend Mode=2
Bounce=0.00
Color Start=${c}, 0
Color End=${c}, 0
Jitter Distance=0.00
Jitter Time=0.00
uv1=0.00, 0.00
uv2=1.0, 1.0
X Scale Goal=0.00
Y Scale Goal=0.00
Z Scale Goal=0.00
Extrude Length=0.00
Extrude Pitch Max=0.00
Extrude Heading Max=0.00

[LightAttributes.0]
Type=${f.type}
Size=${f.size}
Range=${f.range}
Intensity=${f.intensity}
Softness=${f.soft != null ? f.soft : 1.0}
${f.type === 'spot' ? `SpotInner=${f.inner}\nSpotOuter=${f.outer}\n` : ''}Volumetric=0
ChannelInterior=1
ChannelExterior=0
`;
}

const dry = process.argv.includes('--dry');
const effDir = path.join(SO, 'effects');
if (!dry) fs.mkdirSync(effDir, { recursive: true });
for (const [n, f] of Object.entries(FX)) { if (!dry) fs.writeFileSync(path.join(effDir, n + '.fx'), fxText(f)); }

const cfgPath = path.join(SO, 'config/systems.cfg');
let cfg = fs.readFileSync(cfgPath, 'utf8');
const m = cfg.match(/^lightdef\.(\d+)\s*=/gm) || [];
let next = 0;
const plain = cfg.replace(/;T154_CKPT_LIGHTS begin[\s\S]*?;T154_CKPT_LIGHTS end\r?\n/, '');
for (const l of plain.match(/^lightdef\.(\d+)/gm) || []) next = Math.max(next, +l.split('.')[1] + 1);
// ---- instrument integral lamps (03/12 user: "individual instruments are not lit up properly") -------------------------
// X-Plane lit every dial with xp154 azs_panels.obj airplane_inst_sp spills (10-step brightness ladders per lamp, ANIM_hide on the
// panel int rheostat); the LIT textures are black there, so MSFS showed unlit dials. One small spot per lamp position here,
// colour/size/direction from the brightest ladder step, variant gates evaluated for this build (Kontur off, 70th + 90th on).
function instLamps() {
  const src = 'C:/Program Files (x86)/Steam/steamapps/common/X-Plane 12/Aircraft$1Tu154M/objects/azs_panels.obj';   // read only
  const GRP = { left_panel_int_set: 38, right_panel_int_set: 39, mid_right_panel_int_set: 40, km_panel_flood_set: 35 };
  const VAR = { 'tu154b2/custom/b2/kontur_on': 0, 'sim/custom/b2/kontur_70th': 1, 'sim/custom/b2/kontur_90th': 1 };
  const st = [], lamps = {};
  for (const ln of fs.readFileSync(src, 'utf8').split(/\r?\n/)) {
    const t = ln.trim().split(/\s+/);
    if (t[0] === 'ANIM_begin') st.push([]);
    else if (t[0] === 'ANIM_end') st.pop();
    else if (t[0] === 'ANIM_hide' || t[0] === 'ANIM_show') st[st.length - 1].push([t[0] === 'ANIM_hide', +t[1], +t[2], t[3]]);
    else if (t[0] === 'LIGHT_PARAM' && t[1] === 'airplane_inst_sp') {
      const v = t.slice(2).map(Number), conds = st.flat();
      let pot = null, off = false;
      for (const [hide, a, b, d] of conds) {
        const g = GRP[d.split('/').pop()]; if (g) pot = g;
        if (d in VAR) { const inR = VAR[d] >= a && VAR[d] <= b; if (hide ? inR : !inR) off = true; }
      }
      if (pot == null || off) continue;
      const k = v.slice(0, 3).join(',') + '|' + v.slice(8, 11).join(','), b = Math.hypot(v[3], v[4], v[5]);
      if (!lamps[k] || b > lamps[k].b) lamps[k] = { b, x: v[0], y: v[1], z: v[2], size: v[7], d: v.slice(8, 11), pot };
    }
  }
  return Object.values(lamps).map((l, i) => {
    const fwd = -l.d[2], right = l.d[0], up = l.d[1];
    const pitch = Math.round(-Math.atan2(up, Math.hypot(fwd, right)) * 180 / Math.PI), head = Math.round(Math.atan2(right, fwd) * 180 / Math.PI);
    return [`ckpt_inst_${l.pot}_${i}`, 4, l.pot, l.x, l.y, l.z, `${pitch},${head},0`, l.size >= 0.1 ? 'T154_InstSpot' : 'T154_InstSpotS'];
  });
}
// ADI / HSI lamps (04/12): dial centres = xp154 cockpit_1.obj roll_L/R and pkp_gyro_course_L/R pivots; face normal (0,0.139,0.990).
// ADI lit from above-front (pitch 45 down), HSI from below-front (29 up) so neither lamp sits in front of the other dial.
function adiHsiLamps() {
  const out = [];
  for (const [side, pot, x, adiY, adiZ, hsiY, hsiZ] of [['L', 38, -0.4981, -1.5519, -21.6762, -1.6797, -21.6099], ['R', 39, 0.5124, -1.5516, -21.6751, -1.6751, -21.6106]])
    for (const dx of [-0.05, 0.05]) {
      const h = dx < 0 ? 25 : -25;
      out.push([`ckpt_adi_${side}${dx < 0 ? 'a' : 'b'}`, 4, pot, x + dx, adiY + 0.106, adiZ + 0.106, `45,${h},0`, 'T154_InstSpotL']);
      out.push([`ckpt_hsi_${side}${dx < 0 ? 'a' : 'b'}`, 4, pot, x + dx, hsiY - 0.072, hsiZ + 0.131, `-29,${h},0`, 'T154_InstSpotL']);
    }
  return out;
}
const ALL = L.concat(instLamps(), adiHsiLamps());
const lines = [';T154_CKPT_LIGHTS begin (tools/gen_cockpit_lights.js - do not edit by hand)'];
ALL.forEach(([name, type, potI, x, y, z, rot, fx], i) =>
  lines.push(`lightdef.${next + i} = Name:${name}#Type:${type}#Index:1#LocalPosition:${pos(x, y, z)}#LocalRotation:${rot}#EffectFile:${fx}#PotentiometerIndex:${potI}`));
lines.push(';T154_CKPT_LIGHTS end');
const block = lines.join('\n') + '\n';
let out;
if (/;T154_CKPT_LIGHTS begin/.test(cfg)) out = cfg.replace(/;T154_CKPT_LIGHTS begin[\s\S]*?;T154_CKPT_LIGHTS end\r?\n/, block);
else out = cfg.replace(/; cockpit\/cabin lights: CKPT\/AVI \(none yet\)\r?\n/, block);
if (out === cfg && !/;T154_CKPT_LIGHTS begin/.test(cfg)) throw 'anchor not found in systems.cfg';
console.log(block);
console.log(`${Object.keys(FX).length} fx files -> ${effDir}${dry ? ' (dry)' : ''}`);
if (!dry) { const bk = path.join(require('os').homedir(), 'Documents/Tu154M_MSFS_backup_0410_comp/systems.cfg.pre_ckpt_lights'); if (!fs.existsSync(bk)) fs.copyFileSync(cfgPath, bk); fs.writeFileSync(cfgPath, out); }
