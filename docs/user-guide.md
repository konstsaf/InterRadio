# InterRadio — user guide

[Русская версия](ru/user-guide.md) · [Documentation index](README.md)

This guide covers everyday operation from the device controls and the local web interface. Menu wording follows the selected language; the screenshots below show the Russian interface.

## Device display and encoder

### Playback screen

![InterRadio playback screen showing the station, clock, Wi-Fi status and volume bar](img/DSCF0075.JPG)

The OLED playback screen provides the current station, network/time status and volume. The top status band shows the clock and network information; the main area shows the station name, and the bottom area shows the volume percentage and level bar.

Turn the encoder to change volume. A short press opens the station list for the current folder.

### Station selection

![OLED station list with the current selection highlighted](img/DSCF0076.JPG)

Turn the encoder to move through stations. The highlighted row is the current preview. A short press selects the highlighted station and starts playback. A long press opens folder selection.

### Folder selection

![OLED folder list with the selected folder highlighted](img/DSCF0077.JPG)

Turn the encoder to choose a folder. A short press confirms the folder and opens its station list. A long press cancels folder selection and returns to the previous station list.

After ten seconds without input, the display returns to playback without changing the station currently playing.

### Startup system menu

![OLED startup system menu](img/DSCF0079.JPG)

To open the system menu, hold the encoder button while the device starts. The menu provides:
- Continue startup;
- reset Wi-Fi settings;
- full factory reset;
- restart.

Use the encoder to move through the menu and the button to confirm the highlighted action. A factory reset erases the customized station catalog and installed language packs as well as saved settings. The device creates its default catalog on the next startup.

## Local web interface

Open the address shown on the OLED in a browser connected to the same local network as the radio. During setup-AP mode, connect to the displayed InterRadio access point and open the displayed address (normally `http://192.168.4.1/`). The interface is intended for a trusted local network; it does not provide application-level authentication.

### Radio

![Radio page with playback controls, equalizer, station selector and device status](img/screenshot_2026-12-12_18-19-09.png)

The Radio page shows the current station and stream title, volume and three-band equalizer. The folder selector and station list allow direct selection; choosing a station starts playback. The device-status panel shows Wi-Fi connection details and an estimated battery percentage. Battery percentage is an estimate, not a calibrated fuel-gauge reading. During Wi-Fi connection, the OLED shows “Searching for network…”; after Wi-Fi connects, it shows “Loading stream…” while the audio stream buffer is being filled.

### Settings

![Settings page with Wi-Fi setup, time-zone controls and diagnostic log](img/screenshot_2026-12-12_18-19-57.png)

The Settings page provides Wi-Fi configuration, time-zone settings and the diagnostic event log. Select Find networks to scan for nearby access points; the results show each network name, signal strength and whether it is protected.

![Wi-Fi network scan results](img/screenshot_2026-12-12_18-20-28.png)

To connect to a home network:
1. Select Find networks.
2. Choose the network, or enter its SSID manually.
3. Enter its password (leave it empty for an open network).
4. Select Connect and wait for the device to confirm the connection.

New Wi-Fi credentials are saved only after a successful connection. The diagnostic log is kept in RAM and is cleared when the device restarts.

The time zone accepts POSIX TZ rules. Select a preset or enter a rule manually, then save it.

### Wi-Fi setup access point

If no credentials are saved, the setup access point starts immediately. If the saved network does not connect within the configured startup wait, the device starts its fallback access point. The OLED displays the access-point SSID, its generated numeric password and the web address. The password is shown on the physical display only; it is not exposed by the web API or diagnostic log.

### Stations and updates

- **Stations** manages the persistent station catalog, including folders, station entries and JSON import/export.
- **Updates** accepts a prebuilt firmware `.bin` file and manages installable language packs. Keep power connected until the update finishes and the device restarts.

## Safety and network scope

The web interface uses unauthenticated HTTP on the local network. Do not expose the device directly to the internet and do not forward its web port from a router.
