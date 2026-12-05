// 04/12 user: "texture engine is overlayed by something" - the X-Plane engine OBJ has a logo-decal patch on the nacelles
// whose texture area (engines.png, u 0.48..0.97 v 0.43..0.74, "keep this area transparent") relies on alpha. The converter
// made the engines material OPAQUE, so MSFS drew the patch black (white boxes in a livery). This pass sets the
// engines.png material to alphaMode MASK (cutoff 0.5); the textures carry alpha 255 everywhere outside that area and 0
// inside it (cleared 04/12 in common + every livery). Idempotent. Usage: node tools/fix_engine_decal.js <model dir>
const fs = require("fs"), path = require("path");
const dir = process.argv[2];
if (!dir) { console.error("usage: node tools/fix_engine_decal.js <model dir>"); process.exit(2); }
let n = 0;
for (const f of fs.readdirSync(dir).filter(x => /_ext\.gltf$/i.test(x))) {
  const p = path.join(dir, f), g = JSON.parse(fs.readFileSync(p, "utf8"));
  let ch = 0;
  (g.materials || []).forEach(m => {
    const t = m.pbrMetallicRoughness && m.pbrMetallicRoughness.baseColorTexture;
    if (!t) return;
    const uri = (g.images[g.textures[t.index].source] || {}).uri || "";
    if (!/(^|[\/])engines\.png$/i.test(uri) || m.alphaMode === "MASK") return;
    m.alphaMode = "MASK"; m.alphaCutoff = 0.5; ch++;
  });
  if (ch) { fs.writeFileSync(p, JSON.stringify(g)); n += ch; }
  console.log(f, ch ? `engines material -> MASK (${ch})` : "already done");
}
console.log("fix_engine_decal:", n, "material(s) changed");
