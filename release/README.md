# Release bundle

This directory contains the distributable language-pack archives for the current release candidate.

## Firmware

Build from the repository root:

```sh
~/.platformio/penv/bin/pio run -e esp32s3_devkitc1
```

The OTA image is produced at `.pio/build/esp32s3_devkitc1/firmware.bin`. Copy that exact file here using the release version in its filename, for example `InterRadio-<version>-esp32s3_devkitc1.bin`. Do not rename or modify the image contents. The repository ignore rules explicitly allow `.bin` files under `release/`. Firmware binary is intentionally added only after a successful local PlatformIO build and device test.

## Language packs

- `InterRadio-en-US-1.0.7.zip`
- `InterRadio-el-GR-1.0.2.zip`

Each archive contains exactly `manifest.json`, `strings.json` and `oled_font.bin` at its root and can be installed from the device's Updates tab.

The checked-in language-pack source dictionaries now also include localized OLED setup-screen labels. The ZIP archives currently in this directory predate that dictionary update and must be regenerated before publication. Rebuild both archives from the checked-in sources with `python3 tools/build_language_packs.py --all --output release`.

## Example station catalog

`../stations/stations.json` is the importable example catalog. On the device, use the Stations tab and upload this JSON file. The firmware does not automatically replace the device's catalog with the repository example.

## Validation checklist

- Build firmware with PlatformIO and verify the generated OTA image on the device.
- Build language packs with `python3 tools/build_language_packs.py --all`; confirm both ZIP archives install successfully.
- Import `stations/stations.json` through the web UI and confirm folder/station selection and playback.
- Record SHA-256 checksums for the final firmware and language-pack archives before publishing.
