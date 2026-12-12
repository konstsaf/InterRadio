# Generate OLED Greek bitmap tables from the original MrPixel TTF.
# Requires Pillow and fontTools in the Python environment used by PlatformIO.
Import("env")

from pathlib import Path

from fontTools.ttLib import TTFont
from PIL import Image, ImageDraw, ImageFont


PROJECT = Path(env.subst("$PROJECT_DIR"))
FONT_PATH = PROJECT / "third_party" / "MrPixel" / "MrPixel.ttf"
OUTPUT = PROJECT / "src"

CODEPOINTS = (
    0x0386, 0x0388, 0x0389, 0x038A, 0x038C, 0x038E, 0x038F, 0x0390,
    *range(0x0391, 0x03A2), *range(0x03A3, 0x03AC),
    *range(0x03AC, 0x03CF),
)

FONTS = {
    "smallplain": ("n3310_greek_smallplain.inc", "u8g2_font_n3310_small_greek_glyph", 8),
    "smallbold": ("n3310_greek_smallbold.inc", "u8g2_font_n3310_small_bold_greek_glyph", 8),
    "largebold": ("n3310_greek_largebold.inc", "u8g2_font_n3310_big_greek_glyph", 11),
}


def bitmap_bytes(image):
    width, height = image.size
    row_bytes = (width + 7) // 8
    result = []
    pixels = image.convert("1", dither=Image.Dither.NONE)
    for y in range(height):
        for byte_x in range(row_bytes):
            value = 0
            for bit in range(8):
                x = byte_x * 8 + bit
                if x < width and pixels.getpixel((x, y)):
                    value |= 1 << bit
            result.append(value)
    return result


def reinforce_horizontal(image):
    """Expand strokes by one pixel horizontally, without changing height."""
    source = image.convert("L")
    source_pixels = source.load()
    width, height = source.size
    reinforced = Image.new("L", (width, height), 0)
    target_pixels = reinforced.load()

    for y in range(height):
        for x in range(width):
            value = source_pixels[x, y]
            if x > 0:
                value = max(value, source_pixels[x - 1, y])
            if x + 1 < width:
                value = max(value, source_pixels[x + 1, y])
            target_pixels[x, y] = value

    # Avoid Pillow's default Floyd-Steinberg dithering: it can introduce
    # isolated pixels and uneven horizontal patterns in tiny OLED glyphs.
    return reinforced.point(lambda value: 255 if value >= 128 else 0, mode="1")


def render_glyph(font, character):
    # Use the font's baseline anchor. The returned baseline offset is retained
    # per glyph, so capitals, lowercase, accents and descenders stay aligned.
    left, top, right, bottom = font.getbbox(character, anchor="ls")
    width = max(1, right - left)
    height = max(1, bottom - top)
    image = Image.new("1", (width, height), 0)
    draw = ImageDraw.Draw(image)
    draw.text((-left, -top), character, font=font, fill=1, anchor="ls")

    # Slight horizontal-only reinforcement closes fragile strokes without
    # increasing glyph height or filling vertical counters.
    image = reinforce_horizontal(image)
    baseline_offset = -top
    return image, baseline_offset


def generate(font_dir, output_name, function_name, pixel_size):
    font = ImageFont.truetype(str(FONT_PATH), pixel_size)
    glyphs = []
    for codepoint in CODEPOINTS:
        character = chr(codepoint)
        image, baseline_offset = render_glyph(font, character)
        width, height = image.size
        if width > 255 or height > 255 or not -128 <= baseline_offset <= 127:
            raise ValueError(f"Glyph U+{codepoint:04X} exceeds bitmap limits")
        glyphs.append((codepoint, width, height, baseline_offset, bitmap_bytes(image)))

    lines = [
        f"/* Generated from third_party/MrPixel/MrPixel.ttf: {font_dir}. */",
        "typedef struct {",
        "    uint16_t codepoint;",
        "    uint8_t width;",
        "    uint8_t height;",
        "    int8_t baseline_offset;",
        "    const uint8_t *bitmap;",
        "} MrPixelGreekGlyph;",
        "",
    ]
    for codepoint, width, height, baseline_offset, bitmap in glyphs:
        values = ", ".join(f"0x{value:02X}" for value in bitmap)
        lines.append(f"static const uint8_t greek_{codepoint:04X}[] = {{{values}}};")
    lines.extend(["", "static const MrPixelGreekGlyph greek_glyphs[] = {"])
    for codepoint, width, height, baseline_offset, _ in glyphs:
        lines.append(
            f"    {{0x{codepoint:04X}, {width}, {height}, {baseline_offset}, greek_{codepoint:04X}}},"
        )
    lines.extend([
        "};",
        "",
        f"int {function_name}(uint16_t codepoint, const uint8_t **bitmap,",
        "                    uint8_t *width, uint8_t *height,",
        "                    int8_t *baseline_offset) {",
        "    if (bitmap == 0 || width == 0 || height == 0 || baseline_offset == 0) return 0;",
        "    for (unsigned int i = 0;",
        "         i < sizeof(greek_glyphs) / sizeof(greek_glyphs[0]); ++i) {",
        "        if (greek_glyphs[i].codepoint != codepoint) continue;",
        "        *bitmap = greek_glyphs[i].bitmap;",
        "        *width = greek_glyphs[i].width;",
        "        *height = greek_glyphs[i].height;",
        "        *baseline_offset = greek_glyphs[i].baseline_offset;",
        "        return 1;",
        "    }",
        "    return 0;",
        "}",
        "",
    ])
    (OUTPUT / output_name).write_text("\n".join(lines), encoding="ascii")
    print(f"[mrpixel-fonts] Generated {len(glyphs)} Greek glyphs: {font_dir}")


if not FONT_PATH.is_file():
    raise FileNotFoundError(f"MrPixel TTF not found: {FONT_PATH}")

ttf = TTFont(str(FONT_PATH), lazy=True)
available = set()
for table in ttf["cmap"].tables:
    available.update(table.cmap)
missing = [codepoint for codepoint in CODEPOINTS if codepoint not in available]
if missing:
    formatted = ", ".join(f"U+{codepoint:04X}" for codepoint in missing)
    raise ValueError(f"MrPixel is missing required Greek glyphs: {formatted}")

for directory, (filename, function, size) in FONTS.items():
    generate(directory, filename, function, size)
