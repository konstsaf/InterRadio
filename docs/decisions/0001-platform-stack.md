# ADR-0001: Platform, framework and dependency decisions

[Русская версия](../ru/decisions/0001-platform-stack.md)

- Status: accepted; current target build and major runtime features are implemented.
- Date: 2026-12-12.

## Decisions

1. Project license: GNU GPL-3.0-only.
2. Build platform: official PlatformIO espressif32, Arduino framework, board esp32-s3-devkitc-1, environment esp32s3_devkitc1.
3. Hardware target: ESP32-S3-N16R8, 16 MiB Flash and 8 MiB OPI PSRAM.
4. Partition table: NVS, OTA data, two 7 MiB OTA app slots and 1.875 MiB data partition labelled spiffs; firmware mounts it as LittleFS.
5. Audio engine: ESP32-audioI2S 4.0.0, pinned to tag 4.0.0; I2S output to MAX98357A.
6. Web server: Arduino core WebServer on port 80, embedded UI and JSON API.
7. Storage: NVS / Preferences for scalar settings; LittleFS for station catalog and language packages.
8. Localization: built-in ru-RU, installable en-US and el-GR; shared web/OLED translation keys.
9. Firmware update: local browser upload of a prebuilt .bin to the inactive OTA slot using Arduino Update.

## Current limitations

- Platform espressif32 is not version-pinned.
- Two OTA slots exist, but rollback support on the deployed bootloader has not been demonstrated.
- No GitHub Releases lookup, remote binary download, release manifest, SHA-256 verification or publisher signature.
- Local web UI uses HTTP without application authentication; trusted LAN only.
- Battery percentage is an estimate; calibration is pending.
- Bluetooth audio is not implemented.
- Nokia firmware-derived Greek glyph assets have unresolved redistribution provenance; see third-party notices.

Direct dependencies are declared in platformio.ini and inventoried in THIRD_PARTY_NOTICES.md. A successful compile or the existence of OTA partitions does not prove all peripheral, network, rollback or security properties.
