# Generate authentic Greek Nokia 3310 glyph tables from the extracted PBM files.
# Runs as a PlatformIO pre-build script; no external font converter is required.
Import("env")

from pathlib import Path


PROJECT = Path(env.subst("$PROJECT_DIR"))
SOURCE = PROJECT / "third_party" / "nokia-3310-fonts-u8g2"
OUTPUT = PROJECT / "src"

CODEPOINTS = (
    0x0386, 0x0388, 0x0389, 0x038A, 0x038C, 0x038E, 0x038F, 0x0390,
    *range(0x0391, 0x03A2), *range(0x03A3, 0x03AC),
    *range(0x03AC, 0x03CF),
)
FONTS = {
    "smallplain": ("n3310_greek_smallplain.inc",
                   "u8g2_font_n3310_small_greek_glyph"),
    "smallbold": ("n3310_greek_smallbold.inc",
                  "u8g2_font_n3310_small_bold_greek_glyph"),
    "largebold": ("n3310_greek_largebold.inc",
                  "u8g2_font_n3310_big_greek_glyph"),
}


def read_pbm(path):
    tokens = []
    for line in path.read_text(encoding="ascii").splitlines():
        tokens.extend(line.split("#", 1)[0].split())
    if not tokens or tokens[0] != "P1":
        raise ValueError(f"Unsupported PBM format: {path}")
    width, height = int(tokens[1]), int(tokens[2])
    pixels = [int(value) for value in tokens[3:]]
    if width < 1 or height < 1 or len(pixels) != width * height:
        raise ValueError(f"Invalid PBM dimensions/pixel count: {path}")
    if any(pixel not in (0, 1) for pixel in pixels):
        raise ValueError(f"Invalid PBM pixel value: {path}")

    # drawXBMP uses XBM bit order: least-significant bit first in each byte.
    row_bytes = (width + 7) // 8
    bitmap = []
    for y in range(height):
        for byte_x in range(row_bytes):
            value = 0
            for bit in range(8):
                x = byte_x * 8 + bit
                if x < width and pixels[y * width + x]:
                    value |= 1 << bit
            bitmap.append(value)
    return width, height, bitmap


def generate(font_dir, output_name, function_name):
    directory = SOURCE / font_dir
    glyphs = []
    for codepoint in CODEPOINTS:
        path = directory / f"{codepoint:04x}.pbm"
        if not path.is_file():
            raise FileNotFoundError(f"Missing original Greek glyph: {path}")
        width, height, bitmap = read_pbm(path)
        glyphs.append((codepoint, width, height, bitmap))

    lines = [
        "/* Generated from third_party/nokia-3310-fonts-u8g2/"
        + font_dir + "/*.pbm. Do not edit by hand. */",
        "typedef struct {",
        "    uint16_t codepoint;",
        "    uint8_t width;",
        "    uint8_t height;",
        "    const uint8_t *bitmap;",
        "} N3310GreekGlyph;",
        "",
    ]
    for codepoint, width, height, bitmap in glyphs:
        values = ", ".join(f"0x{value:02X}" for value in bitmap)
        lines.append(f"static const uint8_t greek_{codepoint:04X}[] = {{{values}}};")
    lines.extend(["", "static const N3310GreekGlyph greek_glyphs[] = {"])
    for codepoint, width, height, _ in glyphs:
        lines.append(
            f"    {{0x{codepoint:04X}, {width}, {height}, greek_{codepoint:04X}}},"
        )
    lines.extend([
        "};",
        "",
        f"int {function_name}(uint16_t codepoint, const uint8_t **bitmap,",
        "                    uint8_t *width, uint8_t *height) {",
        "    if (bitmap == 0 || width == 0 || height == 0) return 0;",
        "    for (unsigned int i = 0;",
        "         i < sizeof(greek_glyphs) / sizeof(greek_glyphs[0]); ++i) {",
        "        if (greek_glyphs[i].codepoint != codepoint) continue;",
        "        *bitmap = greek_glyphs[i].bitmap;",
        "        *width = greek_glyphs[i].width;",
        "        *height = greek_glyphs[i].height;",
        "        return 1;",
        "    }",
        "    return 0;",
        "}",
        "",
    ])
    (OUTPUT / output_name).write_text("\n".join(lines), encoding="ascii")
    print(f"[n3310-fonts] Generated {len(glyphs)} original Greek glyphs: {font_dir}")


for directory, (filename, function) in FONTS.items():
    generate(directory, filename, function)
