# InterRadio language-pack sources

[Русская версия](README.ru.md) · [Specification](../docs/localization.md)

Each locale source folder contains manifest.json, strings.json and oled_font.hex. The firmware ZIP contains exactly manifest.json, strings.json and generated oled_font.bin at its root.

## Available packages

- en-US — English, package 1.0.7.
- el-GR — Ελληνικά, package 1.0.2.
- ru-RU is built into firmware and must not be packaged.

## Build

Python 3.10+; standard library only. Run from the repository root:

    python3 tools/build_language_packs.py --locale en-US
    python3 tools/build_language_packs.py --all

ZIP archives are written to dist/ by default. The builder validates manifest, UTF-8 JSON, required UI keys, IRF1 font records, size limits and ZIP integrity.

To add a language, copy _template to a locale-tagged folder, edit its manifest and translate strings.json without changing keys. Edit oled_font.hex as hexadecimal IRF1 6×8 glyph data. The builder creates oled_font.bin in the archive.

Firmware accepts up to 256 translation keys and 512 glyphs.
