#pragma once

#include <Arduino.h>
#include <U8g2lib.h>

namespace InterRadioNotoFont {
enum class Face : uint8_t { Small, Large, Bold };

uint8_t glyphWidth(uint32_t codepoint, Face face);
bool drawGlyph(U8G2& display, uint32_t codepoint, int16_t x,
               int16_t baseline, Face face);
}  // namespace InterRadioNotoFont
