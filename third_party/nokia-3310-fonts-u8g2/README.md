# Nokia 3310-derived U8g2 fonts

[Русская версия](README.ru.md)

The repository files ../../src/n3310_small.c, ../../src/n3310_small_bold.c and ../../src/n3310_big.c provide the three proportional font sizes used by InterRadio.

The Latin/Cyrillic arrays are based on GidroByte/nokia-3310-fonts-u8g2 by GidroByte, distributed under MIT; see the adjacent LICENSE. The original arrays are retained, with the Arduino header include replaced by the standard C integer header for PlatformIO compilation.

Greek bitmap glyphs are generated separately from the Nokia 3310 firmware resource 3310_607_ppm_c.fls and included from generated source files. Their provenance and unresolved redistribution status are documented in the repository-level THIRD_PARTY_NOTICES.md. The GidroByte MIT license does not apply automatically to Nokia firmware-derived material.
