# InterRadio — requirements and hardware

[Русская версия](ru/requirements.md) · [Architecture](architecture.md)

## Product scope

InterRadio is a self-contained ESP32-S3 internet radio. Daily operation uses a rotary encoder and SSD1306 OLED; configuration and catalog management use the local web UI served by the device.

## Hardware target and pin map

Target: ESP32-S3-N16R8, 16 MiB QIO Flash and 8 MiB OPI PSRAM. PlatformIO environment: esp32s3_devkitc1; board definition: esp32-s3-devkitc-1.

| Function | Signal | GPIO |
|---|---|---:|
| MAX98357A I2S | BCLK | 4 |
| MAX98357A I2S | LRC / WS | 5 |
| MAX98357A I2S | DOUT | 6 |
| Amplifier enable | EN, active high | 14 |
| SSD1306 I²C | SDA / SCL | 8 / 9 |
| SSD1306 I²C address | Address | 0x3C |
| Encoder | SW / CLK / DT | 10 / 11 / 12 |
| Battery measurement | ADC | 7 |

Battery measurement assumes one 18650 cell and an equal-resistor 1:2 divider on GPIO7. Firmware uses ADC attenuation, an approximate voltage-to-charge curve and a five-sample moving average. The percentage is an estimate, not a calibrated fuel-gauge reading.

The onboard addressable RGB LED is explicitly turned off at startup. The current board profile defaults to GPIO48; board revisions using GPIO38 can override INTER_RADIO_RGB_LED_PIN. Unused GPIOs are not globally driven LOW.

## Network and setup

- Saved Wi-Fi credentials are stored in NVS.
- On boot the firmware connects to the saved network. With no credentials the setup AP starts immediately; if connection does not succeed within 25 seconds, AP fallback starts.
- The setup AP SSID is InterRadio-XXXX; its password is a randomly generated ten-digit numeric value. While setup AP is active, the OLED displays the SSID, password and web-interface address. The temporary AP password is shown only on the physical display, not in the web API or diagnostic log. The serial port is not used; diagnostics are available in the web UI.
- The web UI is reachable through AP and station mode.
- New credentials are stored only after a successful connection.
- Time-zone configuration accepts POSIX TZ strings; time is synchronized using public NTP servers.

The web server uses HTTP on port 80 without application authentication. Use it only on a trusted local network.

## Radio, audio and controls

Audio engine: ESP32-audioI2S 4.0.0; I2S output to MAX98357A. Stream metadata callbacks include streamtitle and station_name.

Station display-name precedence: user-defined name, stream station_name metadata, then URL.

Volume has 26 positions (0–25), shown as 0–100% in 4% increments. Firmware configures a linear dB curve. Encoder changes are saved after one second without rotation; browser changes are saved when the slider is released.

Bass, Mid and Treble equalizer gains range from −12 to +12 dB and are persisted.

## Station catalog

The catalog is stored in LittleFS at /stations.json, schema version 1. Limits are 32 folders and 128 stations; nested folders are not supported. The web UI supports editing and JSON import/export; the encoder navigates the current folder and its stations. See [catalog specification](station-catalog.md).

## OLED and encoder

Playback screen:
- inverted status band: Wi-Fi signal, IP/AP address, clock and battery icon;
- scrolling station name and stream title;
- volume percentage and level bar.

Long text scrolls by pixel movement. Three proportional font sizes are used. The Latin and Cyrillic arrays are based on GidroByte/nokia-3310-fonts-u8g2 (MIT); separate Greek bitmap glyphs were reconstructed from a Nokia 3310 firmware resource, and their redistribution rights have not been established. Built-in Russian glyph rendering and language-pack IRF1 glyphs provide additional Unicode coverage.

Encoder input implementation: rotation is captured by CHANGE interrupts on both quadrature channels (GPIO 11/12); four valid transitions make one detent. The button (GPIO 10) also uses edge interrupts, while 30 ms debounce and 800 ms long-press classification run in the main loop. Interrupt handlers only capture input state and queue events; UI and audio work remain outside interrupt context.

Encoder:
- Playback: rotation changes volume; short press opens station selection in the current folder.
- Station selection: rotation previews stations; short press selects and starts the stream.
- Long press in station selection opens folder selection.
- Folder selection: short press confirms; long press cancels and returns to the previous folder's station list.
- Ten seconds without input returns to playback without changing the playing station.
- Playback long press is reserved for a future Bluetooth mode; Bluetooth audio is not implemented.

Holding the encoder button during startup opens the localized system menu: Continue, Wi-Fi reset, full factory reset and Restart. Audio volume remains adjustable through the normal playback controls; there is no separate audio-settings menu. Factory reset clears NVS and formats the complete LittleFS data partition, removing the customized station catalog, installed language packs and temporary files. On the next boot, the firmware creates a fresh default catalog containing the built-in “Наше Радио” station; language selection returns to built-in Russian. If formatting or settings clearing fails, the reset is not reported as successful and the menu remains available for another attempt.

## Web UI

Four tabs: Radio (current station, folder selector and station list; selecting a station starts playback; stream title, volume, EQ, Wi-Fi and estimated battery level); Stations (catalog management and import/export); Settings (Wi-Fi, time zone, diagnostics at the bottom); Updates (local firmware upload and language-pack management).

## OTA implementation boundary

The current implementation accepts a prebuilt .bin through POST /api/v1/update, streams it to the inactive OTA partition using Arduino Update, checks the received byte count and finalizes the ESP image with Update.end(true), then restarts.

This is local browser upload only. GitHub Releases lookup, remote firmware download, release manifest, SHA-256 publisher verification and tested bootloader rollback are not implemented.

## Build

Build with pio run -e esp32s3_devkitc1. Output image: .pio/build/esp32s3_devkitc1/firmware.bin.

The target uses the official PlatformIO espressif32 platform, Arduino framework, two 7 MiB OTA application slots and a 1.875 MiB data partition labelled spiffs and mounted as LittleFS.
