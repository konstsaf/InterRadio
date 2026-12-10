# ADR-0001: Initial platform and dependency candidates

[Русская версия](../ru/decisions/0001-platform-stack.md)

- Status: accepted for the project license; platform and runtime dependency choices remain under evaluation.
- Date: 2026-12-10
- Scope: project licensing, initial PlatformIO / Arduino platform, audio engine and HTTP server.

## Context

The target is ESP32-S3 with PSRAM, MAX98357 I2S amplifier, a small OLED and a web control panel. Audio playback, web requests and UI updates must coexist without blocking one another. Dependency licensing matters because the source repository is public and firmware binaries will be distributed.

## Project license decision

InterRadio is licensed under **GNU GPL version 3.0 only (GPL-3.0-only)**. The repository includes the complete license text in `LICENSE`.

The project intends to remain free and open source. Recipients may run, study, modify and redistribute the project under the GPL-3.0 terms, including commercially, subject to those terms. Distributed firmware releases must be accompanied by, or provide equivalent access to, the Corresponding Source for the exact released version and the applicable license notices.

The project must preserve required notices for third-party components; the project license does not replace or erase the individual licenses of dependencies. See `THIRD_PARTY_NOTICES.md`.

Because InterRadio is intended for a consumer device, the update and provisioning design must not prevent owners from installing modified builds. Provide the necessary installation information where GPL-3.0 section 6 requires it. Local firmware upload is part of the planned OTA interface; any signing or secure-boot policy must be designed so it does not improperly block owner-built firmware.

## Findings

### Audio engine candidate: ESP32-audioI2S

Upstream project: https://github.com/schreibfaul1/ESP32-audioI2S

The current 4.0.1 line explicitly supports ESP32-S3, requires PSRAM and an external I2S DAC, and lists MAX98357 among tested outputs. It supports common radio codecs including MP3, AAC, FLAC, Opus and Vorbis, and exposes stream metadata callbacks. The project also documents IIR low-shelf, peaking and high-shelf filters, which may cover the requested Low / Mid / High controls.

License: GPL-3.0. This is compatible with the project's accepted GPL-3.0-only licensing direction in principle. The exact upstream version, license file and integration model must still be checked before adding the dependency.

### Platform candidate: pioarduino PlatformIO platform

The upstream audio library's current examples use pioarduino PlatformIO platform packages and Arduino-ESP32 3.x. A currently documented example pins pioarduino release 55.03.39 (Arduino 3.3.9 / ESP-IDF 5.5.4). This is a candidate build platform, not yet adopted. Pin the exact platform release rather than floating on an unbounded latest version.

### Web server

Initial preference: Arduino core's built-in `WebServer` with short handlers and a compact JSON API. Live status can begin with browser polling. This avoids adding an asynchronous networking dependency before measurements show it is needed. Keep all slow work (OTA download, filesystem operations, stream changes) outside request handlers and pass commands to the application controller.

If tests show unacceptable latency or request handling interferes with control responsiveness, evaluate the actively maintained ESP32Async `ESPAsyncWebServer` / `AsyncTCP` pair. Check its LGPL-3.0 licensing and exact compatibility with the pinned platform before adoption.

### OTA

ESP-IDF OTA requires an OTA data partition and at least two application slots. Application rollback additionally depends on bootloader support. An application-only setting cannot retrofit rollback into a bootloader already flashed without it. The initial USB provisioning plan must therefore include a rollback-capable bootloader and a tested partition table before OTA is considered reliable.

Both update sources are required:
- GitHub Releases: fetch a release manifest and firmware asset over HTTPS.
- Local computer: upload a firmware `.bin` file through the device web interface; this path must work without internet access, including while connected to the device's setup AP.

Both paths must use the same validation and installation pipeline: validate image format, target compatibility, size and integrity; write to the inactive OTA slot; then reboot and confirm successful startup or roll back where supported. A checksum detects corruption but does not authenticate the publisher.

## Accepted decisions and remaining work

1. Use GNU GPL-3.0-only as the project license.
2. Keep PlatformIO + Arduino as the development model.
3. Run a small compatibility/build spike using the pinned pioarduino platform and the target ESP32-S3 board.
4. Treat ESP32-audioI2S 4.0.1 as the leading audio candidate; verify the exact version and dependency integration before adding it.
5. Start with built-in Arduino `WebServer` and status polling; only move to an async server if measured behavior requires it.
6. Design the partition table for two OTA slots, OTA data, NVS and a filesystem partition; verify rollback on the actual bootloader.
7. Keep owner installation of modified firmware possible; do not introduce an update-signing policy that blocks user-built firmware.
8. Do not add a dependency solely based on feature lists. Compile and test the exact versions against the target board.

## References

- ESP32-audioI2S repository and license: https://github.com/schreibfaul1/ESP32-audioI2S
- ESP32-audioI2S wiki: https://github.com/schreibfaul1/ESP32-audioI2S/wiki
- pioarduino example platform pin: https://github.com/schreibfaul1/ESP32_Arduino_ESPIDF/blob/master/platformio.ini
- ESP32Async organization: https://github.com/ESP32Async
- Espressif ESP32-S3 OTA guide: https://docs.espressif.com/projects/esp-idf/en/latest/esp32s3/api-reference/system/ota.html
- GNU GPL version 3: https://www.gnu.org/licenses/gpl-3.0.html
