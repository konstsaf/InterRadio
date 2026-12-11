# InterRadio language-pack specification

[Русская версия](ru/localization.md) · [Architecture](architecture.md)

## 1. Goals

Localization is shared by the SSD1306 OLED and the browser UI. Firmware and language resources are independent: adding or updating a language must not require a firmware rebuild or OTA update.

The first supported locales are:
- `ru-RU` — default locale and built-in recovery fallback;
- `en-US` — first separately installable language pack.

Locale identifiers use BCP 47 syntax. The selected locale is stored in NVS; language-pack files are stored in LittleFS.

Device diagnostics are available in the local web UI under **Diagnostics** and through `GET /api/v1/log`. The bounded in-memory ring buffer records boot, filesystem, Wi-Fi and OTA events so field debugging does not depend on USB or Serial. The log is volatile and resets on reboot; it does not write continuously to flash.

## 2. Storage

Use the Arduino-ESP32 3.3.11 built-in `LittleFS` implementation on the existing data partition:
- partition label: `spiffs`;
- partition entry: `data, spiffs`;
- size: `0x1E0000` (1.875 MiB).

The Arduino-ESP32 3.3.11 LittleFS wrapper defaults to the partition label `spiffs`; the filesystem implementation locates the partition by label. Therefore the existing partition table can be retained. The partition must be initialized as LittleFS before first use; it must never be formatted automatically on an ordinary mount failure. First attempt a non-formatting mount. If that fails, inspect the entire partition and format it only when every byte is erased (0xFF). Any non-empty partition that fails to mount is left untouched and the built-in fallback is used. This avoids destroying recoverable data even if NVS has been reset.

Do not add a filesystem dependency or change the partition table unless a target-board test proves this arrangement unsuitable.

## 3. Package format

A language pack is one ZIP archive. Version 1 contains exactly these files at the archive root:

```text
manifest.json
strings.json
oled_font.bin
```

No directory paths are needed inside the archive. Reject absolute paths, path traversal, duplicate entries, symbolic links, unexpected files, unsupported compression methods, malformed ZIP central-directory records and entries that exceed configured size limits.

ZIP entries may use the standard `store` or `deflate` methods. Extraction is streamed in bounded chunks; the full archive and expanded files must not be buffered in RAM.

### manifest.json

Required fields:

```json
{
  "format": "interradio-language-pack",
  "format_version": 1,
  "locale": "en-US",
  "display_name": "English",
  "package_version": "1.0.0",
  "translation_schema": 1,
  "oled_font_format": 1
}
```

- `format` and `format_version` identify the package contract.
- `locale` is a BCP 47 language tag and must match the package directory and selected locale.
- `display_name` is the language's native display name, shown in the language selector.
- `package_version` is a semantic version.
- `translation_schema` and `oled_font_format` must be supported by the firmware.

### strings.json

UTF-8 JSON object mapping stable translation keys to UTF-8 strings. The same key set is used by the web UI and OLED. Web-only strings are allowed; OLED rendering uses only keys that fit its layout. Dynamic values use named placeholders, not string concatenation.

Missing keys fall back to the built-in `ru-RU` dictionary. Unknown keys are ignored. Invalid UTF-8, invalid JSON, duplicate keys, unsupported schema and invalid placeholder syntax reject the package.

### oled_font.bin

Version 1 is a compact fixed-cell bitmap font for the 128×64 monochrome display.

- 9-byte header: ASCII magic `IRF1`; one-byte format version (`1`); one-byte glyph width (`6`); one-byte glyph height (`8`); two-byte little-endian glyph count.
- Each glyph record is 12 bytes: four-byte little-endian Unicode code point followed by eight row bytes.
- In each row byte, bit 7 is the leftmost pixel; only the leftmost six bits are used.
- Glyph records are sorted by code point and must not contain duplicates.
- The initial font covers printable Basic Latin, Cyrillic, Cyrillic Supplement and the symbols required by the UI. Unsupported code points render as a visible replacement glyph.

The browser uses native UTF-8 rendering and does not load the OLED bitmap font. The built-in Russian font and the initial English pack use DejaVu Sans Mono-derived 6×8 glyphs; DejaVu fonts are distributed under their permissive license.

## 4. Installation and activation

Local installation from a computer is the first delivery path. It must work while connected to the device's setup AP and without internet access. The installer accepts archives up to 256 KiB with exactly three root files; expanded content is limited to 64 KiB, with per-file limits of 2 KiB for the manifest, 24 KiB for strings, and 16 KiB for the OLED font. Extraction runs in 512-byte steps from the main loop so audio servicing continues. A validated package is stored under `/languages/<locale>/<package_version>`. The runtime locale selector is available through the web UI and `POST /api/v1/languages/select`; the selected locale is persisted in NVS. Remote download from the project's release repository is a later path and must use HTTPS with certificate validation; the audio library's current insecure TLS configuration must not be reused.

The browser uploads the archive as multipart field `language` to `POST /api/v1/languages/upload`. The endpoint returns HTTP 202 when the archive is safely received; the browser polls `GET /api/v1/languages` for extraction status and the persistent installed-package list. `GET /api/v1/localization` returns the active locale and translation dictionary. `POST /api/v1/languages/select` accepts a `locale` form field.

Installation is transactional:
1. Receive the ZIP as a stream and enforce compressed-size limits.
2. Inspect the ZIP directory and reject unsafe or unsupported entries.
3. Extract into a staging directory using bounded buffers and enforce expanded-size limits.
4. Validate the manifest, locale, JSON schema, UTF-8 strings, font header and all glyph records.
5. Validate the candidate dictionary and font, including complete Basic Latin coverage for English packs.
6. Move the completed package into its versioned locale directory.
7. Load the selected locale at runtime and persist the selection in NVS. A failed selection leaves the current locale active.
8. Keep the built-in Russian font and dictionary fallback available if a selected package is missing or invalid.

A failed upload, power loss or invalid package must not damage the currently active language. Never erase the filesystem to recover from a package error.

The package's CRC/SHA-256 values detect accidental corruption but do not authenticate its publisher. Remote distribution requires authenticated HTTPS; package signing is a separate future security decision.

## 5. Runtime behavior

- `Localization Manager` owns locale selection, translation lookup, font loading, package validation and fallback. The OLED uses proportional Nokia 3310-inspired U8g2 faces (10 px for status/volume and 15 px for station/track) for Latin and Cyrillic; glyphs from the selected locale package remain the fallback for scripts outside that face. The upstream font files are MIT-licensed and their attribution is kept under `third_party/nokia-3310-fonts-u8g2/`.
- `Display Manager` renders a four-row 128×64 layout: inverted network address/status, station name, current `streamtitle`, and volume percentage plus a bar filling the remaining width. Station names prefer the station catalog and fall back to stream metadata `station_name`. UTF-8 rendering uses proportional glyph advances with locale-font fallback.
- The web UI requests the active dictionary from `GET /api/v1/localization` and applies values to stable `data-i18n` DOM keys. HTML structure and styling remain separate from translations.
- The same locale is used by OLED and web UI.
- If the selected pack is missing or invalid, fall back to built-in `ru-RU` and report the issue in diagnostics.
- Changing locale must not restart audio playback.
- The language selector lists installed packs, the built-in fallback and the active locale.
- A compact language selector is placed at the right side of the web header, replacing the network-status badge. It shows short locale labels (for example, `РУС`, `ENG`, `GRE`) and applies a selection immediately without a separate confirmation button. Full network status remains available in the device-state section.

The current embedded web page remains the offline recovery UI. It can stay in PROGMEM initially while its visible text is moved to the shared dictionary. Moving all HTML/CSS/JS assets to LittleFS is not a prerequisite for language switching.

## 6. Security and resource limits

- ZIP extraction must prevent path traversal, duplicate-path overwrite, symlink handling, integer overflow, decompression bombs and unbounded allocation.
- Enforce explicit limits for archive size, total expanded size, per-file size, entry count and JSON nesting before implementation.
- Do not block the audio service loop during upload, decompression, JSON parsing or flash writes; process bounded chunks and yield between them.
- Do not expose the language upload endpoint to the public internet. The current local web API has no application authentication.
- Do not log Wi-Fi credentials or package contents.
- ZIP extraction uses `bitbank2/unzipLIB` (Apache-2.0), whose statically allocated decoder context occupies approximately 41 KiB of RAM. JSON validation uses ArduinoJson 7 (MIT). Both licenses are compatible with the project's GPL-3.0 distribution.

## 7. Implementation sequence

1. Mount and test LittleFS on the existing `spiffs` partition without changing the partition table. (Verified on the target device.) (Done on the target device.)
2. Add the built-in fallback dictionary and `Localization Manager` interface.
3. Add bounded ZIP inspection/extraction and package validation. (Initial implementation added; target build and negative-case tests pending.) (Initial implementation added; target build and negative-case tests pending.)
4. Add the `ru-RU` and `en-US` package assets and validate them with host-side tests.
5. Replace hard-coded OLED strings and add the runtime bitmap-font renderer. (UTF-8 6×8 renderer and built-in Russian glyph set implemented.)
6. Move web UI text to shared translation keys and load the active dictionary.
7. Add local ZIP upload, installed-language listing and language selection. (Upload, persistent listing, runtime selection and NVS persistence implemented.) (Local upload and package installation are implemented; persistent listing and selection remain pending.)
8. Test offline installation, power interruption, invalid packages, reboot persistence and audio continuity.
9. Add remote package downloads only after certificate validation is implemented.

Each step is implemented on a feature branch. No merge to `main` without explicit approval.
