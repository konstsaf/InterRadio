# InterRadio — software architecture

[Русская версия](ru/architecture.md)

## 1. Goals and constraints

InterRadio is an ESP32-S3 internet radio with local controls (SSD1306 OLED and rotary encoder), a responsive web UI, persistent configuration, and OTA firmware updates.

The architecture must:
- keep audio streaming responsive while UI, network management, and configuration work;
- separate hardware access from application logic;
- recover predictably from Wi-Fi and stream failures;
- make settings and station-list updates persistent and power-loss tolerant;
- support both normal Wi-Fi station mode and a setup access point;
- allow OLED and web UI translations to be updated independently of firmware.

Target build environment: PlatformIO with the official `espressif32` platform, Arduino-ESP32 3.x / ESP-IDF 5.x, ESP32-S3-N16R8, 16 MB flash and 8 MB OPI PSRAM. The build and flash/PSRAM detection have been verified on the physical module; peripheral behavior remains to be tested.

## 2. Subsystem boundaries

| Subsystem | Responsibility |
|---|---|
| Application / State Controller | Owns application state and coordinates startup, playback, setup and recovery flows |
| Network Manager | Wi-Fi STA connection, AP fallback, credentials, IP and RSSI status |
| Web Server / API | Serves responsive UI and exposes validated control/configuration endpoints |
| Radio Manager | Station catalog, selected station, stream lifecycle and metadata |
| Audio Engine | I2S output, volume and (if feasible) three-band DSP equalizer |
| Display Manager | Four-row OLED rendering: inverted network address/status, station, stream title, and volume percentage with inline level bar |
| Input Manager | Encoder decoding, debounce and Normal/Station Selection modes |
| Settings Store | Versioned persistent settings, station list and delayed writes |
| Battery Monitor | ADC sampling, voltage conversion and calibrated state-of-charge estimate |
| Update Manager | Release manifest, firmware download, integrity checks and OTA lifecycle |
| Localization Manager | Language selection, language-pack download, validation and fallback |

Hardware drivers are accessed through narrow interfaces. Application modules must not directly manipulate each other's internal state.

The Localization Manager loads the selected locale from LittleFS, persists the selection in NVS and exposes the active dictionary to the browser UI. The built-in `ru-RU` fallback includes a UTF-8 6×8 OLED font with Cyrillic glyphs; installed language packs supply their own dictionary and OLED font. Locale changes are applied without restarting the audio engine.

### GPIO ownership and low-power idle state

The onboard addressable RGB LED is explicitly sent an all-zero frame during startup. The current ESP32-S3-N16R8 / DevKitC-1 profile defaults to GPIO48; ESP32-S3-DevKitC-1 v1.1 boards use GPIO38 and can override this with `INTER_RADIO_RGB_LED_PIN`. Unused GPIOs are left in their default high-impedance input state; firmware must not blanket-drive unassigned pins LOW because board revisions may use them for Flash/PSRAM, USB, strapping or other circuitry. Any further pin parking requires a verified schematic and board revision.

## 3. Runtime model and concurrency

Use a cooperative/event-driven application controller for state transitions. Long-running or timing-sensitive work must not block the main control path.

Proposed execution domains:
- Audio engine: isolated task or library-managed task; owns I2S and stream buffering.
- Network and web: ESP32 networking stack and HTTP server; handlers validate requests and enqueue commands rather than performing long operations.
- Application controller: consumes events and serializes state changes.
- Display/input/battery: periodic non-blocking service routines with bounded execution time.
- Storage/update: asynchronous or staged operations; never write flash on every encoder detent.

Exact task priorities, stack sizes and core affinity are implementation decisions to be measured on the target board. Avoid creating tasks for every small module.

## 4. Application state

The controller coordinates these high-level states:
- Boot
- Connecting to saved Wi-Fi
- Access Point setup
- Ready / Normal operation
- Station selection
- Connecting to radio stream
- Playing
- Recovering from network or stream failure
- Firmware update
- Reboot

The device boots into Normal operation. If the saved Wi-Fi network becomes available, the last committed station is started automatically. If the network cannot be joined within a bounded startup interval, the device starts its setup AP and exposes the web UI there.

A stream failure must not make the web UI or local controls unresponsive. Reconnection policy and retry backoff will be specified with the Radio Manager implementation.

## 5. Network and web interface

Network Manager supports:
- STA mode using saved credentials;
- AP setup mode when saved Wi-Fi is unavailable;
- status reporting (IP, SSID, RSSI, connection state).

The setup AP uses a generated 10-digit numeric password. Its SSID, password and setup URL are printed to Serial during provisioning; OLED presentation is still pending. The AP remains available while the user configures and tests a new STA connection. The web UI is reachable in both AP and STA modes. The first implementation uses the Arduino core HTTP server, wildcard DNS for captive-portal-style redirects, and a firmware-embedded responsive page (PROGMEM), so setup works without an internet connection or filesystem mount. A versioned JSON API reports status, scans nearby networks asynchronously, accepts Wi-Fi credentials and controls volume. The web slider exposes 25 steps (0–100%, 4% per step), mapped to the tested audio-library range 0–18; the firmware clamps the effective output to 18. Slider movement updates playback live with a short debounce, while only the final value on release is persisted to NVS. Credentials are stored in NVS only after a successful connection; failed attempts leave the setup AP available. Network scanning is disabled while connected to protect active radio playback.

The web application is a responsive, minimal interface with Management and Settings sections. The browser communicates with a versioned JSON API. API handlers validate all inputs, enforce bounds, and send commands to the application controller. They must not call audio or storage internals directly.

The first web UI remains embedded in firmware flash (PROGMEM), so setup remains available without internet or filesystem initialization. Visible text is resolved through the shared Localization Manager dictionary; HTML structure and styling remain separate from translations. The OLED and browser use the same selected locale. Language packs are independent ZIP resources cached in LittleFS. See [Language-pack specification](localization.md).

The local web UI also exposes a Diagnostics tab and `GET /api/v1/log`. A bounded RAM ring buffer records boot, filesystem, Wi-Fi and OTA events for headless field support. It is volatile and is not continuously written to flash.

## 6. Persistent data

Use NVS for small critical configuration (Wi-Fi credentials, selected station identifier, volume, language, UI timeout, schema version and other scalar settings). Store the station catalog and language resources in a filesystem partition when size or update behavior makes NVS unsuitable.

Settings format must be versioned and support safe defaults and migration. Write critical updates atomically where possible.

Volume persistence is deferred: do not write flash for every encoder detent or live web-slider update. The web UI persists the final value on slider release; local encoder changes are persisted after a quiet interval. The web scale is 0–25 (4% per step), mapped proportionally to the tested audio-library range 0–18; values above 18 are not used.

The selected station is committed when the user confirms selection or when a web command successfully changes it. At boot, restore it and attempt playback automatically.

### Localization storage

NVS stores the selected locale and small package-selection metadata. Language-pack files and the OLED bitmap font are stored in LittleFS on the existing `spiffs` data partition (1.875 MiB); no partition-table change is planned. The filesystem must not be reformatted on an ordinary mount failure. A built-in Russian dictionary remains available as an offline recovery fallback.

## 7. OTA update design

Two independent firmware sources are supported:

- **GitHub Releases:** a release manifest identifies the firmware version, target board, binary asset, size and SHA-256 digest. The device fetches the manifest and image over HTTPS.
- **Local computer:** the user uploads a firmware `.bin` file through the device web interface. This path must work without internet access, including while connected to the device's setup AP.

Both sources use the same validation and installation pipeline:
1. Receive the image and validate its format, target compatibility and size.
2. Confirm available OTA partition capacity.
3. Write the image to the inactive OTA partition.
4. Verify image integrity (using the release manifest digest for GitHub downloads and an appropriate integrity check for local uploads).
5. Mark the image for boot and restart.
6. Confirm successful startup; otherwise use the configured rollback mechanism where supported.

The partition table must reserve two OTA application slots and a filesystem area. Bootloader rollback support and secure boot / signed-manifest policy must be evaluated before calling OTA production-safe. A checksum detects corruption but does not by itself authenticate a publisher. Any signing policy must preserve the owner's ability to install self-built firmware, consistent with the project's GPL-3.0 licensing obligations.

The web UI reports source, progress, result and recovery state. Do not interrupt power or erase the currently working image during download.

## 8. Audio path and equalizer

The initial audio engine is **ESP32-audioI2S 4.0.0**, pinned as a PlatformIO Git dependency. It targets ESP32-S3-class chips with PSRAM and an external I2S DAC; MAX98357A is listed by upstream as supported. It provides common internet-radio codecs and stream metadata callbacks.

The audio path is isolated from UI work. The selected stream is decoded and sent to MAX98357 over I2S. Stream metadata is surfaced as events for the web UI.

A three-band Low / Mid / High equalizer is still subject to a PCM/DSP integration spike and CPU-headroom measurements. The upstream library documents IIR low-shelf, peaking and high-shelf filters; verify the exact public API and audio quality before exposing controls. Do not simulate an equalizer with misleading controls.

### First playback bring-up

The first hardware playback test uses the existing ESP32-S3-N16R8 module and MAX98357A wiring:
- BCLK GPIO4, LRC GPIO5, DOUT GPIO6;
- amplifier enable GPIO14 (active high);
- Wi-Fi credentials are entered through the local setup web interface and stored in NVS only after a successful connection;
- the first station candidate is `https://nashe1.hostingradio.ru:80/nashe-128.mp3` (a third-party directory listing, not an endpoint confirmed by the broadcaster's own technical documentation);
- serial output reports Wi-Fi state, stream/library messages and stream metadata;
- the bring-up keeps the audio library's `loop()` serviced continuously and uses a modest initial volume of 12/21.

**TLS caveat:** the pinned ESP32-audioI2S 4.0.0 constructor calls `NetworkClientSecure::setInsecure()`. HTTPS therefore encrypts the connection but does not authenticate the server certificate in this library version. This is acceptable only as a temporary limitation for the public, read-only radio-stream experiment; it is not the required security posture for firmware downloads, language packs or future authenticated services. Certificate validation must be addressed separately before those features are implemented.

The initial AP/STA provisioning flow, NVS credential persistence, local HTTP interface, network scan and volume API are now implemented in the bring-up branch. OLED/encoder integration, persistent station catalog, playback metadata in the browser, localization, and OTA remain future work.

## 9. Display and encoder

OLED layout:
- inverted top row: battery icon/estimate, IP address (or AP SSID), Wi-Fi indicator;
- middle row: selected station name, scrolling when too long;
- bottom row: linear volume indicator.

In AP setup mode, the display must also show the generated numeric password. Since the display is compact, the exact presentation (alternate status page, timed rotation or compact layout) will be finalized during UI implementation without hiding credentials before the user can read them.

Encoder modes:
- Normal: rotation changes volume; short press enters Station Selection.
- Station Selection: rotation browses stations in catalog order; short press commits the station, starts playback and returns to Normal.
- Inactivity timeout returns to Normal. Default is five seconds and the value is configurable in web Settings.

Encoder handling includes switch debounce and direction validation. At boot the device starts in Normal mode.

The encoder input driver polls the quadrature state from the main loop; it does not install GPIO interrupts or create another task. Invalid two-bit transitions are ignored. A full detent produces a rotation event. Button debounce is 30 ms; a press shorter than 800 ms produces a short-press event, while a held press produces one long-press event.

Integrated control behavior:
- In Normal mode, each detent changes the 0–25 user-facing volume by one step. The audio library volume is mapped to its supported 0–18 range. Encoder changes are saved to NVS one second after the last adjustment, avoiding a flash write for every detent.
- A short press enters Station Selection. Rotation previews entries in catalog order; a short press confirms the preview and returns to Normal.
- Five seconds without interaction exits Station Selection without changing the current station.
- A long press is currently informational only and has no assigned action.
- The initial catalog contains only the existing Наше Радио stream. Browsing additional stations becomes useful when more verified station entries are added; no stream URLs are fabricated.

### Encoder hardware smoke test

The encoder was physically validated on the ESP32-S3 board: clockwise/counter-clockwise rotation and short/long button presses were correctly reported over Serial. The same tested input driver now emits typed events consumed by the control state machine.

## 10. Battery measurement

Read the divider output on GPIO7 using calibrated ADC conversion. Convert ADC reading to battery voltage using the actual divider ratio and measured reference behavior.

Display voltage and an estimated charge percentage. The percentage is provisional until calibrated against the actual cell, divider, ADC and load conditions. Avoid implying laboratory accuracy from a voltage-only estimate.

## 11. Reliability and security principles

- Keep audio, UI and web control responsive under slow network conditions.
- Validate station URLs, names, settings and API payloads.
- Use HTTPS and certificate validation for release and language downloads.
- Do not expose Wi-Fi credentials in ordinary status responses or logs.
- The initial web API uses local HTTP without application authentication; do not expose it beyond a trusted local network or forward its port from the internet.
- Generate AP credentials with a suitable random source; avoid predictable passwords.
- Verify firmware integrity before switching boot partitions.
- Use bounded retries, explicit error states and recoverable defaults.
- Avoid frequent flash writes and preserve settings across interrupted updates.

## 12. Implementation sequence

1. Hardware/platform foundation: pin map, serial diagnostics, OLED, encoder and ADC smoke tests.
2. Settings Store and boot state.
3. Network Manager: STA, AP fallback, credentials display and web reachability.
4. Radio/audio playback and metadata.
5. Local controls and display state integration.
6. Web API and responsive Management UI.
7. Settings UI and station catalog editing.
8. Localization Manager, LittleFS, language packs and shared OLED/web translations.
9. OTA update path and rollback validation.
10. Battery calibration, equalizer feasibility and end-to-end reliability tests.

Each step is implemented on a feature branch and locally verified with PlatformIO build and relevant hardware tests. No merge to main without explicit approval.

## 13. Open implementation decisions

The architecture intentionally leaves these choices to short, evidence-based spikes:
- HTTP server implementation and WebSocket versus polling for live status;
- exact partition CSV and rollback configuration;
- AP SSID format, credential lifetime and how credentials rotate;
- exact OLED text layout, font metrics and translation-key coverage;
- battery percentage calibration curve and ADC attenuation;
- exact display treatment for AP password and long network identifiers.

## 14. Verified hardware and build baseline

The initial platform smoke test has been built and run on the physical ESP32-S3-N16R8 module.

- PlatformIO environment: `esp32s3_devkitc1`; board definition: `esp32-s3-devkitc-1`.
- Resolved platform: Espressif32 `55.3.311`; Arduino framework `3.3.11`; framework libraries `5.5.5+sha.b774170ff46`; Xtensa toolchain `14.2.0+20260121`.
- Audio dependency: `ESP32-audioI2S 4.0.0` (resolved as `4.0.0+sha.490ff72`).
- Build completed successfully, including firmware and factory image generation.
- Runtime detection on the physical module: Flash `16,777,216` bytes (16 MiB); PSRAM detected; PSRAM `8,388,608` bytes (8 MiB).
- Before constructing the audio object, the diagnostic reported `8,384,788` bytes of free PSRAM and `336,968` bytes of free heap.
- The `Audio` object was created successfully. Internet-stream playback and MAX98357A output have not yet been tested.
- The build report showed IRAM at 100% usage. Treat this as a tight constraint: inspect IRAM impact before adding code or dependencies.

The generic PlatformIO board banner describes the N8 board definition; the physical module's 16 MiB Flash and 8 MiB PSRAM were independently confirmed at runtime. The boot log also reports that no core-dump partition is configured; this did not prevent startup and is not currently required by the smoke test.


### OLED bring-up status

The first SSD1306 integration step is implemented on `feature/oled-smoke-test` using the Adafruit SSD1306 driver, I2C address `0x3C`, SDA GPIO8 and SCL GPIO9. The display is initialized independently of the audio path; a missing or unresponsive panel is logged as a warning and does not prevent radio startup. A bounded 500 ms refresh shows the network/AP status, setup AP password, current station placeholder and volume bar. This is a firmware implementation only: compilation and physical panel operation still require local verification. The initial diagnostic text is ASCII; localized typography and the final screen layout remain subsequent work.

### Local firmware upload through the web interface
The web interface provides a local firmware update page. The browser sends a previously built `.bin` image as a multipart upload to `POST /api/v1/update`; the ESP32 streams chunks directly into the inactive OTA application partition using the Arduino `Update` API. The firmware is not compiled on the device and no second PlatformIO build is performed during upload.

The upload accepts `.bin` files only. The update library enforces the inactive partition capacity and validates the ESP image before selecting it for the next boot. On successful finalization, the device responds to the browser and restarts. A failed or interrupted transfer does not select the incomplete image for boot. Playback is stopped for the duration of the update.

Build the image once with `pio run -e esp32s3_devkitc1`; select `.pio/build/esp32s3_devkitc1/firmware.bin` in the web UI. The partition table provides two 7 MiB OTA application slots (`ota_0` and `ota_1`).

**Security limitation:** the current web server uses plain HTTP without application authentication. Only upload firmware while connected to a trusted private network; never expose the device's HTTP port to the internet or forward it from a router. The ESP image validation checks image integrity/format, but does not authenticate who built or supplied the image.
