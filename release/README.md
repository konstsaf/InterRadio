# InterRadio — release bundle

[Русская версия](README.ru.md) · [Project repository](https://github.com/konstsaf/InterRadio)

This directory contains the prebuilt firmware image, installable language packs and an example station catalog for the ESP32-S3 DevKitC-1 (PlatformIO environment: `esp32s3_devkitc1`).

## Files

| File | Description |
| --- | --- |
| `InterRadio-firmware.bin` | Prebuilt OTA firmware image for `esp32s3_devkitc1`. The filename is intentionally version-neutral. |
| `InterRadio-en-US-1.0.8.zip` | English language pack. |
| `InterRadio-el-GR-1.0.3.zip` | Greek language pack. |
| `InterRadio-stations-example.json` | Example station catalog (4 folders, 15 stations). |

Russian (`ru-RU`) is built into the firmware. English and Greek can be installed as language packs.

## Install firmware

1. Connect to the device's local web interface.
2. Open **Updates**.
3. Select `InterRadio-firmware.bin` in the firmware update section and start the update.
4. Wait for the update to finish and the device to restart. Do not disconnect power during the update.

The image is built for the `esp32s3_devkitc1` PlatformIO environment. Do not use it for a different board profile.

## Install a language pack

1. Open **Updates** in the device web interface.
2. Select the required language-pack ZIP in the language section and upload it.
3. Select the installed language in the interface language selector.

Do not unpack or modify the ZIP archive before uploading it.

## Import the example station catalog

The example contains four folders and fifteen stations. To import it:

1. Open **Stations** in the device web interface.
2. First use **Download stations.json** to save a backup of your current catalog.
3. Select `InterRadio-stations-example.json` and upload it.
4. Confirm the replacement when prompted.

**Import replaces the entire current station catalog** after the uploaded JSON has passed validation. It does not merge with the existing catalog. Keep the exported backup if you may want to restore your own stations.

The example stream URLs are provided for demonstration. Their availability and addresses may change; playback is not guaranteed.

## Font attribution

The Greek OLED glyph assets are based on **Nokja Original Small Bold** by DeeJayy, published under the MIT License (copyright © 2024–2026 deejayy.hu). See the [upstream font page](https://webdraft.hu/fonts/nokja-original/) and `third_party/oled-font-assets/LICENSE` for attribution and license terms. The applicable GidroByte/nokia-3310-fonts-u8g2 attribution is retained for the Latin/Cyrillic U8g2 font arrays.

## Build from source

From the repository root:

```sh
~/.platformio/penv/bin/pio run -e esp32s3_devkitc1
python3 tools/build_language_packs.py --all --output release
```

The firmware image is generated at `.pio/build/esp32s3_devkitc1/firmware.bin`. Language-pack ZIP files are generated in `release/`.

To calculate checksums for the files being distributed:

```sh
sha256sum release/InterRadio-firmware.bin release/InterRadio-en-US-1.0.8.zip release/InterRadio-el-GR-1.0.3.zip release/InterRadio-stations-example.json
```

## Network and security

The device web interface is intended for a trusted local network. Do not expose it directly to the public internet.
