# Third-party notices

InterRadio project code is licensed under GNU GPL-3.0-only; see LICENSE. Third-party components retain their own copyright and license terms.

This inventory reflects direct dependencies in platformio.ini and compiled font assets currently included in the repository. Re-check resolved versions and preserve upstream notices for each source or firmware distribution.

## Direct library dependencies

| Component | Version / reference | License | Source |
|---|---|---|---|
| ESP32-audioI2S | Git tag 4.0.0 | GPL-3.0 | https://github.com/schreibfaul1/ESP32-audioI2S/tree/4.0.0 |
| U8g2 | PlatformIO constraint ^2.36.5 | BSD-2-Clause (upstream) | https://github.com/olikraus/u8g2 |
| unzipLIB | Git commit 594a95216d70cb16404c767922cd8aa55e382f66 | Apache-2.0 (upstream) | https://github.com/bitbank2/unzipLIB |
| ArduinoJson | 7.4.2 | MIT | https://github.com/bblanchet/ArduinoJson |

The Arduino framework is supplied through PlatformIO Espressif32. Its platform version is not pinned in platformio.ini; consult upstream package notices for the exact resolved build. U8g2 code is BSD-2-Clause, but upstream font data can carry separate terms by font group. InterRadio uses u8g2_font_5x7_tf for the startup splash; confirm and preserve that font's specific notice when preparing a binary distribution.

## Compiled OLED font assets

The Latin/Cyrillic U8g2 font arrays in src/oled_font_small.c, src/oled_font_small_bold.c and src/oled_font_large.c are based on GidroByte/nokia-3310-fonts-u8g2, distributed under MIT. The upstream copyright and MIT license are preserved in third_party/oled-font-assets/LICENSE.

The Greek glyph tables are retained only as compiled source includes in src/greek_oled_small_plain.inc, src/greek_oled_small_bold.inc and src/greek_oled_large_bold.inc. The firmware dump and original PBM extraction files are not included. The Greek glyph artwork was reconstructed from a firmware resource supplied by the project maintainer; its redistribution rights have not been established. The GidroByte MIT license does not grant rights to that separate material. Resolve this before publishing a release.

## Not integrated

ESP32Async ESPAsyncWebServer and AsyncTCP are not current runtime dependencies.

This inventory does not replace upstream license texts. Include applicable license texts and copyright notices with source and binary distributions as required by each license.
