# OLED font generation

InterRadio uses a compact, monochrome rasterization of **Noto Sans Display** for
the 128x64 SSD1306 screen. The generated glyph set includes Basic Latin and Latin extensions, IPA and spacing modifiers, Greek and Greek
Extended, Cyrillic extensions, punctuation, currency, and letterlike symbols.
The firmware stores only the rasterized glyphs needed by the display; it does
not embed the original desktop font files.

## Ubuntu dependencies

Install the font, fontconfig, and Pillow:

```bash
sudo apt update
sudo apt install fonts-noto-core fontconfig python3-pil
```

PlatformIO runs `tools/platformio_fontgen.py` before compilation. It invokes
`tools/generate_oled_fonts.py` with the system Python and generates
`src/generated/noto_oled_fonts.cpp`. The generated file is ignored by Git and
is recreated automatically when building the firmware.

The generated faces are:
- Small: Noto Sans Display Bold, 8 px.
- Large: Noto Sans Display Bold, 13 px.
- Bold: Noto Sans Display Bold, 8 px.

The font generator uses the installed Noto Sans Display family via fontconfig.
If fontconfig cannot find that exact family, generation stops rather than
silently substituting another typeface.

Noto Sans Display is distributed under the SIL Open Font License 1.1. See the
[upstream font directory](https://github.com/google/fonts/tree/main/ofl/notosansdisplay)
for the font metadata and license.

The full license text is included in `licenses/Noto-Sans-Display-OFL.txt`.

Greek StreamTitle values detected as ISO-8859-7 mojibake are normalized to UTF-8 before logging and OLED rendering; already-valid UTF-8 is left unchanged.
