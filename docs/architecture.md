# InterRadio — software architecture

[Русская версия](ru/architecture.md) · [Requirements](requirements.md)

## 1. System overview

InterRadio is an ESP32-S3-N16R8 internet radio. Firmware combines radio playback, OLED/encoder controls, Wi-Fi provisioning, an embedded web application, persistent settings, station catalog, localization and local OTA upload. The web UI is embedded in firmware flash (PROGMEM); no cloud service is required.

## 2. Build and hardware baseline

- PlatformIO environment esp32s3_devkitc1; board esp32-s3-devkitc-1.
- Target module ESP32-S3-N16R8, 16 MiB Flash, 8 MiB OPI PSRAM.
- Official PlatformIO espressif32 platform, Arduino framework.
- Partition table: NVS, OTA data, two 7 MiB OTA app slots and 1.875 MiB data partition labelled spiffs and mounted as LittleFS.
- Audio engine ESP32-audioI2S 4.0.0; I2S output to MAX98357A.
- SSD1306 128×64 OLED and interrupt-driven rotary encoder.

## 3. Runtime responsibilities

| Area | Responsibility |
|---|---|
| Main application loop | HTTP service, encoder events, Wi-Fi state, stream retry and display refresh |
| Wi-Fi | STA, setup AP, credential persistence |
| Web server | Embedded HTML/CSS/JS, JSON API and multipart upload |
| Radio/audio | Stream decoding, I2S output, metadata, volume and tone |
| Station catalog | Folder/station validation and LittleFS persistence |
| OLED | Status, scrolling station/title, volume bar, catalog/system menus |
| Encoder | GPIO edge interrupts, quadrature decoding, debounce, short/long press |
| Localization | Built-in Russian and installed dictionaries/fonts |
| OTA | Local upload of a prebuilt firmware image |
| Diagnostics | 64-entry volatile RAM ring buffer |

The HTTP server is Arduino WebServer on port 80. The browser polls the JSON API. The audio library is serviced continuously from the application loop.

## 4. Boot and network lifecycle

1. The onboard RGB LED is turned off. The serial port is not initialized or used; diagnostics are kept in the RAM event log and exposed through the web UI.
2. OLED is initialized; a missing panel does not block startup.
3. NVS opens. LittleFS is mounted without formatting.
4. If mount fails, the partition is inspected and formatted only if fully erased. A non-empty unmountable partition is left untouched.
5. Catalog, installed packages and active locale are loaded; Russian is the built-in fallback.
6. Holding the encoder button during startup opens the system menu.
7. Audio, I2S, volume, equalizer and time-zone settings are initialized.
8. The device connects to saved Wi-Fi or starts the setup AP.
9. The web server starts; the selected station plays when network connectivity is available.

The setup AP SSID resembles InterRadio-XXXX and its password is a randomly generated ten-digit numeric value. While AP is active, the OLED displays the SSID, password and web-interface address. The password is shown only on the physical display; it is not exposed through the web API or diagnostic log. The serial port is not used. New Wi-Fi credentials are stored only after a successful connection.

## 5. Web application and API

Tabs: Radio (current station, folder dropdown and station list with click-to-play, stream title, volume, EQ, and device status including estimated battery charge); Stations (catalog management and JSON import/export); Settings (Wi-Fi, time zone, diagnostics at bottom); Updates (local firmware upload and language-pack management).

Main API routes:
- GET /api/v1/status
- GET /api/v1/catalog
- GET /api/v1/catalog/export
- POST /api/v1/catalog/import
- POST /api/v1/catalog/action
- GET /api/v1/networks
- POST /api/v1/wifi
- POST /api/v1/volume
- POST /api/v1/equalizer
- POST /api/v1/timezone
- GET /api/v1/log
- GET /api/v1/languages
- GET /api/v1/localization
- POST /api/v1/languages/upload
- POST /api/v1/languages/select
- DELETE /api/v1/languages
- POST /api/v1/update

Catalog import is limited to 96 KiB. Language ZIP limits and validation are described in localization.md.

The web interface uses HTTP without application authentication. Keep it on a trusted LAN; do not expose it to the internet or forward port 80.

## 6. Persistent state

- NVS / Preferences: Wi-Fi credentials, volume, EQ, locale, time-zone rule and scalar settings.
- LittleFS: /stations.json and installed packages under /languages/.
- The data partition is labelled spiffs in the partition table but mounted as LittleFS.
- Catalog updates use a temporary file and backup rename; invalid imports do not replace the active catalog.
- Full factory reset clears NVS and formats the complete LittleFS data partition, removing the station catalog, installed language packages and temporary files.
- Encoder A/B edges on GPIO 11/12 are captured by change interrupts. The ISR samples both channels, decodes the quadrature sequence and accumulates one detent per four valid transitions; the main loop consumes queued detents. GPIO 10 button edges are also interrupt-signalled, while debounce (30 ms), short-press and long-press (800 ms) classification remain in the main loop. ISRs do not perform UI, audio or persistence work.
- Diagnostics are volatile and cleared on reboot.

## 7. Radio, display and controls

Catalog limits are 32 folders and 128 stations, with one folder level. Blank station names are allowed; display name falls back from user name to stream station_name metadata and then URL.

Volume is 0–25 (4% per step) with a linear dB curve. Encoder volume is persisted after one second idle; web volume is persisted on slider release. Bass/Mid/Treble each range from −12 to +12 dB and are restored from NVS.

OLED shows Wi-Fi signal, IP/AP address, clock, battery estimate, station, stream title and volume. During Wi-Fi association it displays the localized network-search status; after association, while the stream is buffering, it displays the localized stream-loading status instead of an offline warning. Long titles scroll by pixels. Three proportional font sizes are compiled. The Latin and Cyrillic arrays are based on GidroByte/nokia-3310-fonts-u8g2 (MIT); separate Greek bitmap glyphs were reconstructed from a Nokia 3310 firmware resource, and their redistribution rights have not been established. Built-in Russian and package IRF1 glyphs extend Unicode coverage.

Encoder rotation is interrupt-driven: both quadrature channels use GPIO change interrupts, and four valid transitions form one detent. Button edges are captured by an interrupt; 30 ms debounce and 800 ms long-press classification run in the main loop. Short press in playback opens stations; long press in station list opens folders; short press in folder list confirms; long press cancels folder preview. Ten seconds idle returns to playback without changing the playing station. Playback long press is reserved for Bluetooth; Bluetooth audio is not implemented.

## 8. OTA boundary

Implemented OTA is a local browser upload of a prebuilt .bin. Firmware validates the extension, streams data to the inactive OTA partition with Arduino Update, checks received byte count and finalizes the ESP image with Update.end(true), then restarts.

Not implemented: GitHub Releases discovery, remote firmware download, release manifest, SHA-256 verification, publisher authentication and verified bootloader rollback. Two OTA slots do not by themselves prove rollback support.

## 9. Localization

Built-in locale ru-RU; installable packages en-US and el-GR. Active locale is stored in NVS, packages in LittleFS. Changes apply immediately without restarting audio. Web and OLED share translation keys. See localization.md.

## 10. Diagnostics and limits

The web diagnostics view and GET /api/v1/log expose the latest 64 events in a RAM ring buffer. It is cleared on reboot and is not continuously written to flash.

Battery percentage is estimated from a single 18650 cell voltage and an assumed 1:2 divider; calibration is pending. The local web interface has no authentication or HTTPS. Do not treat radio-stream TLS behavior as authentication of firmware/package downloads.
