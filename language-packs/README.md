# InterRadio language-pack sources

Editable language-pack sources live in this directory. The firmware ZIP must contain exactly `manifest.json`, `strings.json` and `oled_font.bin` at its root.

## Build

From the repository root (Python 3.10+; standard library only):

```bash
python3 tools/build_language_packs.py --locale en-US
python3 tools/build_language_packs.py --all
```

Archives are written to `dist/` by default. The builder validates manifest fields, JSON translations, IRF1 font records, device size limits and ZIP integrity.

## Add another language

Copy `_template` to a directory named with the locale tag (for example `de-DE`), edit its manifest and translate the keys in `strings.json`. Keep translation keys unchanged. `oled_font.hex` is a readable hexadecimal source file; the builder converts it to the binary `oled_font.bin` included in the archive. Each IRF1 glyph record is a 4-byte little-endian Unicode codepoint followed by eight bitmap rows. The built-in `ru-RU` locale is part of firmware and must not be packaged.
