# ADR-0001: Initial platform and dependency candidates

[Русская версия](../ru/decisions/0001-platform-stack.md)

- Status: proposed; no third-party runtime dependency is integrated yet.
- Date: 2026-12-10
- Scope: initial PlatformIO / Arduino platform, audio engine and HTTP server.

## Context

The target is ESP32-S3 with PSRAM, MAX98357 I2S amplifier, a small OLED and a web control panel. Audio playback, web requests and UI updates must coexist without blocking one another. Dependency licensing matters because the source repository is public.

## Findings

### Audio engine candidate: ESP32-audioI2S

Upstream project: https://github.com/schreibfaul1/ESP32-audioI2S

The current 4.0.1 line explicitly supports ESP32-S3, requires PSRAM and an external I2S DAC, and lists MAX98357 among tested outputs. It supports common radio codecs including MP3, AAC, FLAC, Opus and Vorbis, and exposes stream metadata callbacks. The project also documents IIR low-shelf, peaking and high-shelf filters, which may cover the requested Low / Mid / High controls.

License: GPL-3.0. This is a material project-level choice for a public repository and distributed firmware. Do not add the dependency until the owner confirms acceptance of the license implications or selects another implementation.

### Platform candidate: pioarduino PlatformIO platform

The upstream audio library's current examples use pioarduino PlatformIO platform packages and Arduino-ESP32 3.x. A currently documented example pins pioarduino release 55.03.39 (Arduino 3.3.9 / ESP-IDF 5.5.4). This is a candidate build platform, not yet adopted. Pin the exact platform release rather than floating on an unbounded latest version.

### Web server

Initial preference: Arduino core's built-in `WebServer` with short handlers and a compact JSON API. Live status can begin with browser polling. This avoids adding an asynchronous networking dependency before measurements show it is needed. Keep all slow work (OTA download, filesystem operations, stream changes) outside request handlers and pass commands to the application controller.

If tests show unacceptable latency or request handling interferes with control responsiveness, evaluate the actively maintained ESP32Async `ESPAsyncWebServer` / `AsyncTCP` pair. Check its LGPL-3.0 licensing and exact compatibility with the pinned platform before adoption.

### OTA

ESP-IDF OTA requires an OTA data partition and at least two application slots. Application rollback additionally depends on bootloader support. An application-only setting cannot retrofit rollback into a bootloader already flashed without it. The initial USB provisioning plan must therefore include a rollback-capable bootloader and a tested partition table before OTA is considered reliable.

## Proposed decisions

1. Keep PlatformIO + Arduino as the development model.
2. Run a small compatibility/build spike using the pinned pioarduino platform and the target ESP32-S3 board.
3. Treat ESP32-audioI2S 4.0.1 as the leading audio candidate, pending explicit GPL-3.0 acceptance.
4. Start with built-in Arduino `WebServer` and status polling; only move to an async server if measured behavior requires it.
5. Design the partition table for two OTA slots, OTA data, NVS and a filesystem partition; verify rollback on the actual bootloader.
6. Do not add a dependency solely based on feature lists. Compile and test the exact versions against the target board.

## References

- ESP32-audioI2S repository and license: https://github.com/schreibfaul1/ESP32-audioI2S
- ESP32-audioI2S wiki: https://github.com/schreibfaul1/ESP32-audioI2S/wiki
- pioarduino example platform pin: https://github.com/schreibfaul1/ESP32_Arduino_ESPIDF/blob/master/platformio.ini
- ESP32Async organization: https://github.com/ESP32Async
- Espressif ESP32-S3 OTA guide: https://docs.espressif.com/projects/esp-idf/en/latest/esp32s3/api-reference/system/ota.html
