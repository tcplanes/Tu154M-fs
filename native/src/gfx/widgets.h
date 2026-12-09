#pragma once
#include "gfx.h"

namespace t154 {
namespace w {

void digitstape(int img, float x, float y, float w, float h, double value, int digits, int frac = 0, bool leading = false,
                bool sign = false, bool allowNonRound = false);
inline void digitstapeLit(int img, float x, float y, float w, float h, double value, int digits, int frac = 0, bool leading = false,
                          bool sign = false, bool allowNonRound = false) { digitstape(img, x, y, w, h, value, digits, frac, leading, sign, allowNonRound); }
void needle(int img, float deg, float x, float y, float w, float h, g::Col c = g::WHITE);
inline void texture(int img, float x, float y, float w, float h, g::Col c = g::WHITE) { g::tex(img, x, y, w, h, c); }
void lcd(float x, float y, float w, float h);
void glass(float x, float y, float w, float h);

}
}
