# Third-party notices

InterRadio project code is licensed under GNU GPL-3.0-only; see LICENSE. Third-party components retain their own copyright and license terms.

This inventory reflects direct dependencies in platformio.ini and font assets currently in the repository. Re-check resolved versions and preserve upstream notices for each source or firmware distribution.

## Direct library dependencies

| Component | Version / reference | License | Source |
|---|---|---|---|
| ESP32-audioI2S | Git tag 4.0.0 | GPL-3.0 | https://github.com/schreibfaul1/ESP32-audioI2S/tree/4.0.0 |
| U8g2 | PlatformIO constraint ^2.36.5 | BSD-2-Clause (upstream) | https://github.com/olikraus/u8g2 |
| unzipLIB | Git commit 594a95216d70cb16404c767922cd8aa55e382f66 | Apache-2.0 (upstream) | https://github.com/bitbank2/unzipLIB |
| ArduinoJson | 7.4.2 | MIT | https://github.com/bblanchet/ArduinoJson |

The Arduino framework is supplied through PlatformIO Espressif32. Its platform version is not pinned in platformio.ini; consult upstream package notices for the exact resolved build. U8g2 code is BSD-2-Clause, but upstream font data can carry separate terms by font group. InterRadio uses u8g2_font_5x7_tf for the startup splash; confirm and preserve that font's specific notice when preparing a binary distribution.

## Nokia 3310-derived fonts

The Latin/Cyrillic U8g2 font arrays in src/n3310_small.c, src/n3310_small_bold.c and src/n3310_big.c are based on GidroByte/nokia-3310-fonts-u8g2, distributed under MIT. The upstream copyright and MIT license are preserved in third_party/nokia-3310-fonts-u8g2/LICENSE.

Greek bitmap glyph tables were reconstructed for this project from the Nokia 3310 firmware resource 3310_607_ppm_c.fls supplied by the project maintainer and are compiled into all three font sizes. The GidroByte MIT license does not establish a license for Nokia firmware-derived material. The firmware dump is present in this repository, but redistribution rights have not been established. Resolve whether the dump and/or derived glyph data may be distributed before publishing a release.

## Not integrated

ESP32Async ESPAsyncWebServer and AsyncTCP are not current runtime dependencies.

This inventory does not replace upstream license texts. Include applicable license texts and copyright notices with source and binary distributions as required by each license.
