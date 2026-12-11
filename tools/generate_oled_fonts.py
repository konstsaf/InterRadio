#!/usr/bin/env python3
"""Generate compact monochrome Noto Sans Display glyph tables for InterRadio.

Requires Ubuntu packages: fonts-noto-core, fontconfig, python3-pil.
The generated C++ file is intentionally a build artifact, not a font source.
"""
from __future__ import annotations

import argparse
import subprocess
from pathlib import Path

try:
    from PIL import ImageFont
except ImportError:
    raise SystemExit(
        "Pillow is required. Install it with: sudo apt install python3-pil"
    )

ROOT = Path(__file__).resolve().parents[1]
OUTPUT = ROOT / "src" / "generated" / "noto_oled_fonts.cpp"

RANGES = (
    (0x20, 0x7E),       # Basic Latin
    (0xA0, 0xFF),       # Latin-1
    (0x100, 0x24F),     # Latin Extended A/B
    (0x250, 0x2FF),     # IPA and spacing modifiers
    (0x370, 0x3FF),     # Greek and Coptic
    (0x400, 0x52F),     # Cyrillic and Cyrillic Supplement
    (0x1E00, 0x1FFF),   # Latin Extended Additional and Greek Extended
    (0x2000, 0x206F),   # General punctuation
    (0x20A0, 0x20CF),   # Currency symbols
    (0x2100, 0x214F),   # Letterlike symbols
    (0x2DE0, 0x2DFF),   # Cyrillic Extended-A combining marks
    (0xA640, 0xA69F),   # Cyrillic Extended-B
)

FACES = (
    ("Small", "Bold", 8),
    ("Large", "Bold", 13),
    ("Bold", "Bold", 8),
)


def font_path(style: str) -> Path:
    pattern = f"Noto Sans Display:style={style}"
    result = subprocess.run(
        ["fc-match", "-f", "%{file}", pattern],
        check=True, capture_output=True, text=True,
    ).stdout.splitlines()
    if not result:
        raise SystemExit(
            f"Cannot find Noto Sans Display ({style}). "
            "Install it with: sudo apt install fonts-noto-core"
        )
    path = Path(result[0])
    family = subprocess.run(
        ["fc-match", "-f", "%{family}", pattern],
        check=True, capture_output=True, text=True,
    ).stdout
    if "Noto Sans Display" not in family:
        raise SystemExit(f"Fontconfig substituted {family!r}; Noto Sans Display is required.")
    return path


def codepoints():
    for first, last in RANGES:
        yield from range(first, last + 1)


def supported_codepoints(path: Path) -> set[int]:
    result = subprocess.run(
        ["fc-query", "--format=%{charset}", str(path)],
        check=True, capture_output=True, text=True,
    )
    supported = set()
    for token in result.stdout.split():
        bounds = token.split("-", 1)
        first = int(bounds[0], 16)
        last = int(bounds[1], 16) if len(bounds) == 2 else first
        supported.update(range(first, last + 1))
    return supported


def build_face(path: Path, size: int):
    font = ImageFont.truetype(str(path), size)
    supported = supported_codepoints(path)
    glyphs = []
    bitmap = bytearray()
    for cp in codepoints():
        # Pillow renders .notdef for missing characters; use the actual font
        # cmap from fontconfig to avoid baking replacement boxes into the UI.
        if cp not in supported:
            continue
        char = chr(cp)
        try:
            mask, offset = font.getmask2(char, mode="1", anchor="ls")
        except (ValueError, OSError):
            continue
        width, height = mask.size
        advance = max(1, min(255, round(font.getlength(char))))
        if width == 0 or height == 0:
            glyphs.append((cp, 0, 0, offset[0], offset[1], advance, len(bitmap)))
            continue
        stride = (width + 7) // 8
        pixels = list(mask)
        start = len(bitmap)
        for row in range(height):
            for byte_index in range(stride):
                value = 0
                for bit in range(8):
                    col = byte_index * 8 + bit
                    if col < width and pixels[row * width + col]:
                        value |= 0x80 >> bit
                bitmap.append(value)
        glyphs.append((
            cp, width, height, offset[0], offset[1], advance, start
        ))
    if len(bitmap) > 0xFFFF:
        raise SystemExit(f"Generated {len(bitmap)} bitmap bytes; uint16_t offsets would overflow.")
    return glyphs, bitmap


def emit_array(values, per_line=16):
    lines = []
    for i in range(0, len(values), per_line):
        lines.append("    " + ", ".join(f"0x{x:02X}" for x in values[i:i + per_line]) + ",")
    return "\n".join(lines)


def emit_face(name, glyphs, bitmap):
    rows = [
        f"static const uint8_t {name}Bitmap[] PROGMEM = {{",
        emit_array(bitmap),
        "};",
        f"static const Glyph {name}Glyphs[] PROGMEM = {{",
    ]
    for cp, width, height, xoff, yoff, advance, offset in glyphs:
        rows.append(
            f"    {{0x{cp:04X}, {width}, {height}, {xoff}, {yoff}, "
            f"{advance}, {offset}}},"
        )
    rows.append("};")
    rows.append(f"static constexpr size_t {name}Count = sizeof({name}Glyphs) / sizeof(Glyph);")
    return "\n".join(rows)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--output", type=Path, default=OUTPUT)
    args = parser.parse_args()

    regular = font_path("Regular")
    bold = font_path("Bold")
    generated = []
    stats = []
    for name, style, size in FACES:
        glyphs, bitmap = build_face(bold if style == "Bold" else regular, size)
        generated.append(emit_face(name, glyphs, bitmap))
        stats.append(f"{name}: {len(glyphs)} glyphs, {len(bitmap)} bitmap bytes")

    source = r'''// Generated by tools/generate_oled_fonts.py. Do not edit manually.
#include "noto_oled_fonts.h"
#include <pgmspace.h>

namespace InterRadioNotoFont {
namespace {
struct Glyph {
    uint16_t codepoint;
    uint8_t width;
    uint8_t height;
    int8_t xOffset;
    int8_t yOffset;
    uint8_t advance;
    uint16_t bitmapOffset;
};
''' + "\n\n".join(generated) + r'''

const Glyph* findGlyph(uint32_t cp, Face face) {
    const Glyph* glyphs = SmallGlyphs;
    size_t count = SmallCount;
    if (face == Face::Large) { glyphs = LargeGlyphs; count = LargeCount; }
    else if (face == Face::Bold) { glyphs = BoldGlyphs; count = BoldCount; }
    size_t low = 0, high = count;
    while (low < high) {
        const size_t mid = low + (high - low) / 2;
        const uint16_t value = pgm_read_word(&glyphs[mid].codepoint);
        if (value < cp) low = mid + 1;
        else high = mid;
    }
    if (low >= count || pgm_read_word(&glyphs[low].codepoint) != cp) return nullptr;
    return &glyphs[low];
}

const uint8_t* bitmapFor(uint32_t cp, Face face) {
    const Glyph* glyph = findGlyph(cp, face);
    if (glyph == nullptr) return nullptr;
    if (face == Face::Large) return LargeBitmap + pgm_read_word(&glyph->bitmapOffset);
    if (face == Face::Bold) return BoldBitmap + pgm_read_word(&glyph->bitmapOffset);
    return SmallBitmap + pgm_read_word(&glyph->bitmapOffset);
}
}  // namespace

uint8_t glyphWidth(uint32_t cp, Face face) {
    const Glyph* glyph = findGlyph(cp, face);
    return glyph == nullptr ? 0 : pgm_read_byte(&glyph->advance);
}

bool drawGlyph(U8G2& display, uint32_t cp, int16_t x,
               int16_t baseline, Face face) {
    const Glyph* glyph = findGlyph(cp, face);
    if (glyph == nullptr) return false;
    const uint8_t width = pgm_read_byte(&glyph->width);
    const uint8_t height = pgm_read_byte(&glyph->height);
    if (width == 0 || height == 0) return true;
    const int8_t xOffset = static_cast<int8_t>(pgm_read_byte(&glyph->xOffset));
    const int8_t yOffset = static_cast<int8_t>(pgm_read_byte(&glyph->yOffset));
    const uint8_t* bitmap = bitmapFor(cp, face);
    const uint8_t stride = static_cast<uint8_t>((width + 7) / 8);
    for (uint8_t row = 0; row < height; ++row) {
        for (uint8_t col = 0; col < width; ++col) {
            const uint8_t packed = pgm_read_byte(bitmap + row * stride + col / 8);
            if (packed & (0x80 >> (col % 8))) {
                display.drawPixel(x + xOffset + col, baseline + yOffset + row);
            }
        }
    }
    return true;
}
}  // namespace InterRadioNotoFont
'''
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(source, encoding="utf-8")
    print(f"Generated {args.output}")
    for line in stats:
        print(line)


if __name__ == "__main__":
    main()
