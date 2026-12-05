// Tu-154M native GFX: the generic SASL components of xp154 (Custom Module/*.lua and plugins/sasl/data/components) as
// functions, drawn at x, y, w, h of the current space (the component position; SASL translates to it).
#pragma once
#include "gfx.h"

namespace t154 {
namespace w {

// Custom Module/digitstape.lua: digit strip image (14 tiles: 10 digits + extras), right aligned at w
void digitstape(int img, float x, float y, float w, float h, double value, int digits, int frac = 0, bool leading = false,
                bool sign = false, bool allowNonRound = false);
// digitstapeLit.lua (same layout, drawn with colour {1,1,1})
inline void digitstapeLit(int img, float x, float y, float w, float h, double value, int digits, int frac = 0, bool leading = false,
                          bool sign = false, bool allowNonRound = false) { digitstape(img, x, y, w, h, value, digits, frac, leading, sign, allowNonRound); }
// needle.lua: image fitted (aspect kept) into w x h, rotated about the centre
void needle(int img, float deg, float x, float y, float w, float h, g::Col c = g::WHITE);
// texture.lua / textureLit.lua
inline void texture(int img, float x, float y, float w, float h, g::Col c = g::WHITE) { g::tex(img, x, y, w, h, c); }
// uns1.lua draw_lcd / draw_glass: backlit LCD lift and display glass over a screen (UNS CDU, MFD-640)
void lcd(float x, float y, float w, float h);
void glass(float x, float y, float w, float h);

}  // namespace w
}  // namespace t154
