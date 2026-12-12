# Lexis Greek font evaluation

Status: evaluation only. The existing OLED font tables and firmware renderer are unchanged.

## Upstream source

- Project: [Lexis](https://github.com/damianvila/font-lexis)
- Pinned upstream revision: `86ba2221de4a80b46036e87c4e186e2e654bad5d`
- Source inspected: `fonts/v2.0/Lexis-Regular.sfd`
- License stated by upstream: CC0 1.0 Universal.
- Design: 6×8 pixel font, based on the HP 100LX character style.

The upstream GitHub repository is archived and points to its Codeberg successor. The revision above is used for reproducible evaluation.

## Greek coverage

The SFD source contains 71 encoded glyphs in the Greek and Coptic block. This includes uppercase and lowercase Greek, final sigma, tonos, dialytika, and precomposed accented Greek letters. The source also includes the standalone tonos and dialytika-tonos marks.

## Vertical metrics

The SFD uses a 768-unit advance width and a 128-unit pixel grid. Its vertical metrics are:

- Typographic ascent: 896 units (7 grid pixels).
- Typographic descent: 128 units (1 grid pixel).
- Ordinary uppercase glyphs: baseline to 896 units.
- Ordinary lowercase x-height glyphs: baseline to 640 units.
- Descenders reach -128 units.
- Accented glyphs use the upper part of the same line box.

This is a coherent shared baseline, not per-glyph vertical centering. The varying visible height is intentional: lowercase x-height, capitals, descenders, and accents have different extents while sharing the same baseline and line metrics.

## Open evaluation points

1. Inspect the native 8 px sample and enlarged specimens in [the browser preview](../tools/lexis-greek-preview.html).
2. Verify actual raster output at the ESP32/U8g2 renderer's pixel grid; browser rendering is only a visual reference.
3. Compare Greek glyphs with the existing small, small-bold, and large-bold OLED tables.
4. Lexis source inspected so far provides Regular only. No separate bold or large style has been accepted or synthesized.
5. Do not remove the current Nokia-derived glyph tables or firmware dump until a replacement is accepted and the complete build has been tested.

## Current decision

MrPixel is selected for an on-device OLED trial because its browser preview was judged visually cleaner. The active integration is being developed on the InterRadio feature branch; this does not yet approve the font for a release.

The build-time generator reads the original TTF at `third_party/MrPixel/MrPixel.ttf` and creates the three Greek bitmap tables consumed by the existing OLED renderer. It preserves per-glyph baseline offsets, rasterizes compact glyphs at 8 px and playback titles at 11 px, and applies a one-pixel horizontal-only reinforcement. This closes fragile strokes without adding vertical height or expanding the glyphs into adjacent lines.

The generator requires Pillow and fontTools in the Python environment used by PlatformIO. Install them with:

```bash
~/.platformio/penv/bin/python -m pip install -r tools/requirements-fontgen.txt
```

The previous Nokia-derived bitmap tables and firmware dump remain in the repository pending on-device acceptance and a separate provenance/redistribution decision. Lexis remains an alternative candidate, not the active OLED source.
