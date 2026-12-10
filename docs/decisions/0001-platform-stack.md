# ADR-0001: Initial platform and dependency candidates

[Русская версия](../ru/decisions/0001-platform-stack.md)

- Status: project license and audio dependency accepted; build configuration aligned with the working ESP32-S3 DevKit environment in field-acoustic-detector; local build and hardware validation pending.
- Date: 2026-12-10
- Scope: project licensing, PlatformIO / Arduino platform, audio engine and HTTP server.

## Context

The target is ESP32-S3 with PSRAM, MAX98357 I2S amplifier, a small OLED and a web control panel. Audio playback, web requests and UI updates must coexist without blocking one another. Dependency licensing matters because the source repository is public and firmware binaries will be distributed.

## Project license decision

InterRadio is licensed under **GNU GPL version 3.0 only (GPL-3.0-only)**. The repository includes the complete license text in `LICENSE`.

The project intends to remain free and open source. Recipients may run, study, modify and redistribute the project under the GPL-3.0 terms, including commercially, subject to those terms. Distributed firmware releases must be accompanied by, or provide equivalent access to, the Corresponding Source for the exact released version and the applicable license notices.

The project must preserve required notices for third-party components; the project license does not replace or erase the individual licenses of dependencies. See `THIRD_PARTY_NOTICES.md`.

Because InterRadio is intended for a consumer device, the update and provisioning design must not prevent owners from installing modified builds. Provide the necessary installation information where GPL-3.0 section 6 requires it. Local firmware upload is part of the planned OTA interface; any signing or secure-boot policy must be designed so it does not improperly block owner-built firmware.

## Audio engine: ESP32-audioI2S 4.0.1

Upstream project: https://github.com/schreibfaul1/ESP32-audioI2S

The exact upstream tag `4.0.1` declares version 4.0.1 in `library.json` and `library.properties`. The library supports ESP32-S3, requires PSRAM and an external I2S DAC, and lists MAX98357A among supported outputs. It supports WAV, MP3, AAC, FLAC, Opus and Vorbis; stream metadata callbacks are available. The upstream wiki documents IIR low-shelf, peaking and high-shelf filters, which are a candidate basis for the requested three-band EQ.

The dependency is pinned as a PlatformIO Git dependency at tag `4.0.1` in `platformio.ini`. It is not vendored into the repository. Its upstream license and notices remain applicable and are recorded in `THIRD_PARTY_NOTICES.md`.

## Build platform: official PlatformIO Espressif32, Arduino-only

The build configuration follows the known-working `esp32s3_devkitc1` environment in `konstsaf/field-acoustic-detector`:

- official PlatformIO platform: `platform = espressif32`;
- Arduino-only framework: `framework = arduino`;
- board: `esp32-s3-devkitc-1`;
- 16 MB flash and the project's `partitions_16mb.csv`;
- octal PSRAM configuration: `qio_opi` / `opi`;
- `BOARD_HAS_PSRAM`.

The previous InterRadio configuration used a different pioarduino archive and enabled both Arduino and ESP-IDF. That divergence is removed: the working field-detector project uses the official `espressif32` platform and Arduino-only framework for this board profile.

The platform is intentionally not version-pinned yet, matching the reference project's configuration. After a successful local InterRadio build, record the exact resolved PlatformIO platform and package versions; only then decide whether to pin them. Do not infer a successful build from configuration similarity alone.

The partition table provides NVS, OTA data, two 7 MiB application slots and a SPIFFS area. This is a build-time layout decision, not yet proof that the physical device has a rollback-capable bootloader or that OTA rollback has been tested.

The exact board revision, flash/PSRAM detection and memory headroom must still be confirmed on the physical device.

## Web server

Initial preference: Arduino core's built-in `WebServer` with short handlers and a compact JSON API. Live status can begin with browser polling. This avoids adding an asynchronous networking dependency before measurements show it is needed. Keep all slow work (OTA download, filesystem operations, stream changes) outside request handlers and pass commands to the application controller.

If tests show unacceptable latency or request handling interferes with control responsiveness, evaluate the actively maintained ESP32Async `ESPAsyncWebServer` / `AsyncTCP` pair. Check its LGPL-3.0 licensing and exact compatibility before adoption.

## OTA

ESP-IDF OTA requires an OTA data partition and at least two application slots. The partition table now reserves OTA data and two application slots. Application rollback additionally depends on bootloader support. An application-only setting cannot retrofit rollback into a bootloader already flashed without it. The initial USB provisioning plan must therefore include a rollback-capable bootloader and a tested partition table before OTA is considered reliable.

Both update sources are required:
- GitHub Releases: fetch a release manifest and firmware asset over HTTPS.
- Local computer: upload a firmware `.bin` file through the device web interface; this path must work without internet access, including while connected to the device's setup AP.

Both paths must use the same validation and installation pipeline: validate image format, target compatibility, size and integrity; write to the inactive OTA slot; then reboot and confirm successful startup or roll back where supported. A checksum detects corruption but does not authenticate the publisher.

## Accepted decisions and remaining work

1. Use GNU GPL-3.0-only as the project license.
2. Pin ESP32-audioI2S 4.0.1 as the initial audio engine dependency.
3. Align the ESP32-S3 DevKit build with the working field-acoustic-detector configuration: official `espressif32`, Arduino-only, 16 MB flash, octal PSRAM and the two-slot partition table.
4. Build locally and record the exact resolved platform/tool package versions before deciding whether to pin the platform.
5. Compile and link the audio engine on the target board; then validate stream playback, metadata, MAX98357 output and memory/CPU headroom.
6. Start with built-in Arduino `WebServer` and status polling; only move to an async server if measured behavior requires it.
7. Verify rollback on the actual bootloader before treating OTA as reliable.
8. Keep owner installation of modified firmware possible; do not introduce an update-signing policy that blocks user-built firmware.
9. Do not claim hardware or build validation until the exact configuration has been built and tested.

## References

- ESP32-audioI2S 4.0.1 repository and license: https://github.com/schreibfaul1/ESP32-audioI2S/tree/4.0.1
- ESP32-audioI2S wiki: https://github.com/schreibfaul1/ESP32-audioI2S/wiki
- Working ESP32-S3 DevKit environment: https://github.com/konstsaf/field-acoustic-detector/blob/main/platformio.ini
- Reference 16 MB OTA partition table: https://github.com/konstsaf/field-acoustic-detector/blob/main/partitions_16mb.csv
- ESP32Async organization: https://github.com/ESP32Async
- Espressif ESP32-S3 OTA guide: https://docs.espressif.com/projects/esp-idf/en/latest/esp32s3/api-reference/system/ota.html
- GNU GPL version 3: https://www.gnu.org/licenses/gpl-3.0.html
