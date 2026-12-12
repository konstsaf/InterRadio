# InterRadio — build, flashing and operating guide

[Русская версия](ru/device-guide.md) · [Project README](../README.en.md)

InterRadio is a self-contained portable internet radio built around an ESP32-S3-N16R8. Daily operation uses a push rotary encoder; configuration, station-catalog management and updates are provided by the device's local web interface.

> **Guide status.** This guide is checked against the `feature/release-preparation` firmware documentation and source configuration. It does not replace testing of an individual unit. Component pictures below are reference images of typical modules; they do not prove an exact manufacturer or revision match with the installed parts. Real web-interface screenshots will be added after the corresponding screens have been verified on the running device.

## 1. Finished device

The enclosure is wooden. The front panel carries the speaker, OLED display and push rotary encoder. Inside are the ESP32-S3-N16R8 board, audio amplifier, speaker, one 18650 cell, battery holder and wiring.

**Photos of this particular unit**

The two photos supplied with the task should be added to the repository as `docs/assets/interradio-front.jpg` and `docs/assets/interradio-inside.jpg`, then embedded here:

- `![InterRadio front view](assets/interradio-front.jpg)`
- `![InterRadio internal assembly](assets/interradio-inside.jpg)`

Until those files are committed, the references are intentionally not presented as working images: chat attachments are not automatically files in the Git repository.

## 2. Components

| Component | Purpose and confirmed parameters |
|---|---|
| ESP32-S3-N16R8 development board | Main controller; 16 MiB Flash and 8 MiB OPI PSRAM. PlatformIO uses the `esp32-s3-devkitc-1` board profile. |
| MAX98357A | Digital I²S mono Class-D amplifier; accepts digital audio and drives the speaker directly. It is not a separate analog DAC: the chip combines I²S-to-analog conversion and power amplification. |
| SSD1306 OLED | 128×64 monochrome display, I²C, address 0x3C. |
| Rotary encoder | Incremental encoder with push switch; rotation and short/long presses control the radio. |
| Speaker | Mounted behind the front acoustic grille. Its exact impedance and rating cannot be determined reliably from the photos. |
| 18650 battery | One Li-ion cell; voltage is measured through a 1:2 divider at ADC GPIO7. The displayed percentage is a software estimate, not a calibrated fuel-gauge reading. |

### Component reference images

These pictures show typical products of the corresponding class, not necessarily the exact physical parts installed in the enclosure.

**ESP32-S3-N16R8 controller**

![ESP32-S3-DevKitC-1 N16R8](https://elektroweb.pl/11651-large_default2x/modul-esp32-s3-devkitc-1-wroom-1-n16r8-16mb-flash-wifi-bluetooth-usb-c.jpg)

Image source: [ESP32-S3-DevKitC-1 N16R8](https://elektroweb.pl/pl/esp32/1312-modul-esp32-s3-devkitc-1-wroom-1-n16r8-16mb-flash-wifi-bluetooth-usb-c.html). For board-family information see [Espressif DevKits](https://www.espressif.com/products/devkits).

**MAX98357A I²S amplifier**

![MAX98357A I2S amplifier breakout](https://cdn-learn.adafruit.com/guides/images/000/001/328/medium800/thump.jpg)

Image and technical reference: [Adafruit MAX98357A I²S Mono Amp](https://learn.adafruit.com/adafruit-max98357-i2s-class-d-mono-amp). MAX98357A accepts I²S, performs conversion and amplification; no separate analog DAC is identified in the confirmed hardware configuration.

**SSD1306 128×64 I²C OLED**

![SSD1306 OLED 128x64 module](https://shop.silocitylabs.com/cdn/shop/files/71glrgDN6-L._AC_SL1500.jpg?v=1748964885)

Reference image: [0.96-inch SSD1306 OLED module](https://shop.silocitylabs.com/products/0-96-inch-12864-128x64-oled-lcd-display-board-module-i2c-iic-ssd1306-driver-4-pins).

**EC11 rotary encoder**

![EC11 rotary encoder](https://www.microscale.net/cdn/shop/files/tb_image_share_1771933204691.png?v=1771933263&width=1946)

Reference image: [EC11 rotary encoder module](https://www.microscale.net/products/e11-rotary-encoder-module-with-knob-cap). The exact model of the installed encoder should be checked against its markings or the removed part.

## 3. Electrical connections

The pin map matches the current firmware and source configuration:

| Component | Signal | GPIO |
|---|---|---:|
| MAX98357A | BCLK | 4 |
| MAX98357A | LRC / WS | 5 |
| MAX98357A | DIN / ESP32 DOUT | 6 |
| MAX98357A | EN | 14 |
| SSD1306 OLED | SDA | 8 |
| SSD1306 OLED | SCL | 9 |
| SSD1306 OLED | I²C address | 0x3C |
| Encoder | SW / CLK / DT | 10 / 11 / 12 |
| Battery divider | ADC | 7 |

Verify supply voltage, polarity, divider resistor values and module voltage limits before assembly. Never connect a Li-ion cell directly to a GPIO. Use protection and a charger appropriate for the cell; the available materials do not fully identify the charging/protection circuit.

## 4. Mechanical and electrical assembly

1. Prepare the wooden enclosure, front panel, speaker opening and mounting positions for the OLED and encoder.
2. Mount the speaker behind the grille; keep wires clear of the cone.
3. Install the OLED and encoder without putting mechanical strain on their boards or wires.
4. Secure the ESP32-S3 and audio amplifier. Insulate circuit boards and exposed contacts from the wooden enclosure and battery holder.
5. Wire the modules according to the GPIO table. Check common ground, power polarity and absence of short circuits.
6. Insert the 18650 cell with correct polarity. Before closing the enclosure, check for heating, stable power and speaker operation at moderate volume.
7. Route wires away from moving encoder parts and the speaker. Close the enclosure only after functional checks.

The internal photograph documents the actual layout of this unit, but it is not an electrical schematic. Do not infer a wire's function from its colour alone.

## 5. Build environment and firmware compilation

Requirements:
- Python 3.10 or newer;
- PlatformIO Core (for example, through the PlatformIO IDE extension for VS Code);
- the InterRadio repository.

Clone the repository and switch to the agreed release-preparation branch:

```bash
git clone https://github.com/konstsaf/InterRadio.git
cd InterRadio
git switch feature/release-preparation
git pull --ff-only origin feature/release-preparation
```

Build the firmware:

```bash
pio run -e esp32s3_devkitc1
```

The resulting image is:

```
.pio/build/esp32s3_devkitc1/firmware.bin
```

The device accepts a prebuilt binary; it does not compile source code itself.

## 6. First boot and Wi-Fi setup

1. Power on the device.
2. If no Wi-Fi credentials are stored, the setup access point starts immediately. If the saved network does not connect within 25 seconds, a fallback setup AP starts. When the home-network connection later succeeds, the setup AP and captive DNS are stopped; the web interface remains available at the device's home-network IP address.
3. The OLED displays an SSID in the form `InterRadio-XXXX`, a randomly generated ten-digit numeric password and the web-interface address (usually `http://192.168.4.1/`).
4. Connect a phone or computer to the displayed network and open the address shown on the OLED.
5. In Wi-Fi settings, select the network and enter its password. New credentials are stored only after a successful connection.
6. After connecting, open the device's local address on the home network.

The AP password is randomly generated when the setup AP starts. It is only for the temporary setup network. It is not exposed through the API or diagnostic log. The serial port is not used; diagnostic events are available in the web interface.

## 7. Encoder and OLED operation

### Normal playback

- Rotate the encoder to change volume: 26 positions from 0 to 100%, in 4% steps.
- Short-press to open the station list in the current folder.
- The OLED shows Wi-Fi signal, IP address, clock, estimated battery level, station, stream metadata and volume.
- Long text scrolls horizontally.

### Selecting stations and folders

- In the station list, rotate to move the selection; short-press to select a station and start playback.
- Long-press to open folder selection.
- In the folder list, short-press confirms the folder.
- Long-press cancels and returns to the previous folder's station list.
- After 10 seconds without input, the UI returns to playback without changing the playing station.

### System menu

Hold the encoder button during startup to open the system menu: continue startup, reset Wi-Fi, reset audio settings, factory reset or restart.

**Factory reset clears NVS and formats the complete LittleFS data partition.** This removes the customized station catalog, all installed language packs and temporary files. On the next boot, the firmware creates a fresh default catalog with the built-in “Наше Радио” station, and the active language returns to built-in Russian. If formatting or clearing settings fails, the firmware displays an error and leaves the system menu available for another attempt.

## 8. Web interface

The embedded web application runs locally on the device and requires no cloud service. It is available through the setup AP and the home Wi-Fi network.

| Tab | Purpose |
|---|---|
| Radio | Current station, folder and station selection, stream title, volume, equalizer, Wi-Fi and device status including estimated battery level. Clicking a station starts playback. |
| Stations | Manage folders and stations: create, edit, delete, move, sort, import and export JSON. |
| Settings | Wi-Fi connection, time zone, language and diagnostic log near the bottom of the page. |
| Updates | Local upload of a prebuilt `.bin` firmware image over OTA and language-pack installation/management. |

### Interface screenshots

Screenshots must be captured from the real web interface running the current firmware. Planned captures:
- Radio — playback, station list, volume and equalizer;
- Stations — folder tree, editing and import/export;
- Settings — Wi-Fi, time zone and diagnostic log;
- Updates — firmware and language packs.

These captures will be added after the corresponding functions are checked on the device. Mockups and screenshots with substituted data must not be represented as the actual interface.

## 9. Firmware and language-pack updates

Firmware updates are performed **over OTA through the browser only**:

1. Build `firmware.bin`.
2. Open the device web interface.
3. Open the Updates tab.
4. Select the built file and wait for validation, writing and automatic reboot.
5. Do not disconnect power during the update.

Build language packs with:

```bash
python3 tools/build_language_packs.py --all --output release
```

Install ZIP packages from the Updates tab. Russian is built in; installable packages are English and Greek.

The current implementation supports local upload of a prebuilt file. GitHub Releases discovery and remote downloads are not implemented. The existence of two OTA partitions alone does not prove that bootloader rollback is supported.

## 10. Factory reset and verification

Before testing, record any catalog data or settings that must be retained. The system menu offers a factory reset; it clears NVS but does not delete the LittleFS station catalog or language packs.

Use this checklist for a systematic post-reset test:

- [ ] boot and OLED screen;
- [ ] setup AP creation, SSID, numeric password and address display;
- [ ] Wi-Fi connection and credential persistence;
- [ ] automatic connection after reboot;
- [ ] station playback and stream metadata;
- [ ] encoder and browser volume control;
- [ ] Bass / Mid / Treble and persistence;
- [ ] station and folder navigation;
- [ ] station create, edit, delete, move and sort;
- [ ] JSON export/import;
- [ ] time zone and clock synchronization;
- [ ] RU/EN/EL language packs and OLED text;
- [ ] battery-level estimate;
- [ ] diagnostic log;
- [ ] OTA firmware update;
- [ ] reboot and data persistence.

Record the actual result, firmware version and test conditions. Do not mark a function as tested merely because compilation succeeded.

## 11. Diagnostics and safety

- The web interface uses HTTP without application authentication or HTTPS. Do not expose it to the internet or forward port 80 on the router.
- The diagnostic log stores the latest 64 events in RAM and is cleared on reboot.
- Firmware does not use the serial port.
- Battery percentage is an estimate based on the voltage of one 18650 cell; no calibration is claimed.
- If the OLED is blank, check power, ground, SDA/SCL, GPIO 8/9 and address 0x3C.
- If there is no sound, check MAX98357A power, common ground, I²S lines GPIO 4/5/6, EN GPIO14 and speaker wiring.
- For Wi-Fi problems, use the AP credentials shown on the OLED and web diagnostics. Do not publish the temporary AP password in public logs or photos.

## 12. License and references

InterRadio code is licensed under GNU GPL-3.0-only. Third-party components retain their own licenses; see [THIRD_PARTY_NOTICES](../THIRD_PARTY_NOTICES.md).

Reference material:
- [Espressif — DevKits](https://www.espressif.com/products/devkits)
- [Adafruit — MAX98357A I²S amplifier guide](https://learn.adafruit.com/adafruit-max98357-i2s-class-d-mono-amp)
- [SSD1306 OLED module reference](https://shop.silocitylabs.com/products/0-96-inch-12864-128x64-oled-lcd-display-board-module-i2c-iic-ssd1306-driver-4-pins)
- [EC11 encoder module reference](https://www.microscale.net/products/e11-rotary-encoder-module-with-knob-cap)
