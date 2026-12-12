# InterRadio

[Русская версия](README.md)

InterRadio is an ESP32-S3-N16R8 internet radio with an SSD1306 OLED, rotary encoder, local web UI, persistent station catalog, three-band equalizer and OTA firmware updates.

## Current firmware features

- Internet radio playback through I2S and a MAX98357A amplifier.
- Encoder and browser volume control: 26 positions (25 intervals), 0–100%.
- Persistent Bass / Mid / Treble equalizer: −12 to +12 dB.
- LittleFS station catalog with folders, CRUD, move/reorder and JSON import/export.
- 128×64 OLED: Wi-Fi, IP/AP address, clock, estimated battery level, station, stream metadata and volume.
- Encoder navigation through folders and stations.
- Radio tab: choose a folder and station to start playback; device status includes estimated battery charge.
- Web tabs: Radio, Stations, Settings and Updates.
- Wi-Fi and time-zone configuration, localization and diagnostics.
- Built-in Russian plus installable English and Greek language packages.
- Local browser upload of a prebuilt firmware image over OTA.

## Hardware target

PlatformIO environment esp32s3_devkitc1; board esp32-s3-devkitc-1; ESP32-S3-N16R8 module (16 MiB Flash, 8 MiB OPI PSRAM).

| Component | Connection |
|---|---|
| MAX98357A BCLK / LRC / DOUT / EN | GPIO 4 / 5 / 6 / 14 |
| OLED SDA / SCL | GPIO 8 / 9, I²C 0x3C |
| Encoder SW / CLK / DT | GPIO 10 / 11 / 12 |
| Battery ADC | GPIO 7, 1:2 divider |

See [requirements and hardware](docs/requirements.md).

## Build

Requires PlatformIO Core and Python 3.10+.

    pio run -e esp32s3_devkitc1

OTA image: .pio/build/esp32s3_devkitc1/firmware.bin.

## Update the device

Normal firmware updates are performed **over OTA only**, through the local web UI:

1. Build the firmware with the command above.
2. Open the InterRadio web UI on the local network.
3. Open Updates and select firmware.bin.
4. Wait for validation, writing and automatic reboot.

The device accepts a prebuilt binary and does not compile code. Do not remove power during an update. The current implementation accepts a local .bin upload; automatic GitHub Releases lookup and remote firmware download are not implemented. Two OTA partitions do not prove that rollback is supported by the installed bootloader.

## First Wi-Fi setup

If no Wi-Fi credentials are saved, the setup access point starts immediately. If the saved network does not connect within 25 seconds, firmware starts the fallback setup AP. The OLED displays the setup AP SSID (InterRadio-XXXX), a randomly generated ten-digit numeric password and the web-interface address (usually http://192.168.4.1/). This is the temporary AP password, not the password of the saved Wi-Fi network. Join the displayed Wi-Fi network and open the address shown on the display. Diagnostics are available in the web UI; the serial port is not used. New Wi-Fi credentials are stored in NVS only after a successful connection.

## Language packs

Sources are in language-packs/. Build all packages:

    python3 tools/build_language_packs.py --all

ZIP archives are written to dist/ and installed from Updates. See [English instructions](language-packs/README.md), [Russian instructions](language-packs/README.ru.md), and the [specification](docs/localization.md).

## Documentation

- [Build, flashing and operating guide](docs/device-guide.md) · [Русский](docs/ru/device-guide.md)

- [English index](docs/README.md) · [Индекс RU](docs/ru/README.md)
- [Architecture](docs/architecture.md) · [Архитектура RU](docs/ru/architecture.md)
- [Requirements](docs/requirements.md) · [Требования RU](docs/ru/requirements.md)
- [Station catalog](docs/station-catalog.md) · [Каталог RU](docs/ru/station-catalog.md)
- [Localization](docs/localization.md) · [Локализация RU](docs/ru/localization.md)
- [ADR-0001](docs/decisions/0001-platform-stack.md) · [RU](docs/ru/decisions/0001-platform-stack.md)
- [Third-party notices](THIRD_PARTY_NOTICES.md) · [RU](docs/ru/third-party-notices.md)

## Security and license

The web UI uses local HTTP without application-level authentication. Do not expose the device to the internet or forward port 80. The diagnostic log is a 64-entry RAM buffer cleared on reboot.

InterRadio project code is licensed under **GNU GPL-3.0-only**. See [LICENSE](LICENSE) and [third-party notices](THIRD_PARTY_NOTICES.md).
