# InterRadio language-pack specification

[Русская версия](ru/localization.md) · [Architecture](architecture.md)

## Locales and runtime

The browser UI and OLED share translation keys. Built-in locale: ru-RU. Installable packages currently in the repository:
- en-US, package version 1.0.8;
- el-GR, package version 1.0.3.

Each current package has 233 translation keys; firmware accepts up to 256. The selected locale is stored in NVS; installed packages live in LittleFS under /languages/<locale>/. Changes apply immediately without restarting audio. Missing keys fall back to built-in Russian. ru-RU cannot be installed or deleted as a package.

## Source and build

Each locale source folder contains manifest.json, strings.json and oled_font.hex. Build from the repository root with Python 3.10+ (standard library only):

    python3 tools/build_language_packs.py --locale en-US
    python3 tools/build_language_packs.py --all

ZIP output is written to dist/ by default. The archive contains exactly manifest.json, strings.json and generated oled_font.bin at its root.

## Package format

Manifest format is interradio-language-pack, format version 1, locale BCP 47, native display name, semantic package version, translation schema 1 and OLED font format 1.

strings.json is UTF-8 JSON mapping string keys to string values. Duplicate keys, invalid UTF-8/JSON, non-string values, empty keys and values longer than 512 characters are rejected. Accepted key count: 1–256.

oled_font.bin uses IRF1: 9-byte header (magic, format version 1, 6×8 glyph dimensions, 16-bit little-endian count), followed by 12-byte records (32-bit little-endian code point and eight bitmap rows). Records are sorted, unique and valid Unicode scalar values. Limits: 512 glyphs and 16 KiB.

## Device-side limits

ZIP maximum: 256 KiB. Exactly three regular files must exist at archive root: manifest.json, strings.json and oled_font.bin. Extra files, directories, duplicate names, unsafe paths and unsupported entries are rejected.

- Expanded archive total: 64 KiB.
- Manifest: 2 KiB.
- Strings: 24 KiB.
- Font: 16 KiB.
- Extraction chunk: 512 bytes.
- Translations: 1–256.
- Glyphs: 1–512.

Extraction is streamed in bounded chunks and staged before activation. Invalid packages are rejected without replacing the active locale. Upload and management are local web UI features; remote package download is not implemented.

## OLED fonts

The OLED font assets are based on **Nokja Original Small Bold** by DeeJayy, available in TTF and WOFF2 formats. The upstream page identifies the font as a classic Nokia 3310-style reproduction with Latin, Cyrillic, Greek and other character sets, and publishes it under the MIT License, copyright © 2024–2026 deejayy.hu. The project also retains the applicable GidroByte/nokia-3310-fonts-u8g2 attribution for the Latin/Cyrillic U8g2 font arrays. See the third-party notices and bundled license text for attribution and license details.

## Recovery and security

LittleFS is mounted without automatic formatting. If mount fails, firmware formats only a completely erased partition; a non-empty unmountable partition is left untouched. The built-in Russian dictionary and glyphs remain the recovery fallback.

Language upload uses local HTTP without application authentication. Do not expose the device to the public internet.
