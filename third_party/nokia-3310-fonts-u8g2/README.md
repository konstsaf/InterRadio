# Nokia 3310-inspired U8g2 fonts

The files `n3310_small.c`, `n3310_small_bold.c` and `n3310_big.c` are from:

- Project: [GidroByte/nokia-3310-fonts-u8g2](https://github.com/GidroByte/nokia-3310-fonts-u8g2)
- Author: GidroByte
- License: MIT (see `LICENSE`)

The original font arrays are retained. The Arduino header include was replaced
with the standard C integer header so the arrays can be compiled as C sources
by PlatformIO. The font provides proportional glyph widths and UTF-8 Cyrillic
and Latin coverage when rendered by U8g2.
