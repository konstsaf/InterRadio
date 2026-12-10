#pragma once

#include <Arduino.h>
#include <U8g2lib.h>
#include <Wire.h>
#include <WiFi.h>
#include "localization.h"

// Font data is compiled from C translation units. Declare the symbols with
// C linkage so the C++ renderer resolves the unmangled linker names.
extern "C" {
extern const uint8_t u8g2_font_n3310_small[];
extern const uint8_t u8g2_font_n3310_big[];
extern const uint8_t u8g2_font_n3310_small_bold[];
}

namespace InterRadioDisplay {

constexpr uint8_t SDA_PIN = 8;
constexpr uint8_t SCL_PIN = 9;
constexpr uint8_t I2C_ADDRESS = 0x3C;
constexpr int16_t WIDTH = 128;
constexpr int16_t HEIGHT = 64;

static U8G2_SSD1306_128X64_NONAME_F_HW_I2C display(
    U8G2_R0, U8X8_PIN_NONE);
static bool ready = false;

inline bool begin() {
    Wire.begin(SDA_PIN, SCL_PIN);
    Wire.setClock(100000);

    display.setI2CAddress(I2C_ADDRESS << 1);
    display.setBusClock(100000);
    ready = display.begin();
    if (!ready) return false;

    display.enableUTF8Print();
    display.setFontMode(1);
    display.setFontDirection(0);
    display.clearBuffer();
    display.setFont(u8g2_font_n3310_small);
    display.drawUTF8(2, 10, "InterRadio");
    display.sendBuffer();
    return true;
}

inline uint32_t decodeUtf8(const char*& cursor) {
    const uint8_t first = static_cast<uint8_t>(*cursor++);
    if (first < 0x80) return first;
    if ((first & 0xE0) == 0xC0) {
        const uint8_t second = static_cast<uint8_t>(*cursor++);
        return ((first & 0x1F) << 6) | (second & 0x3F);
    }
    if ((first & 0xF0) == 0xE0) {
        const uint8_t second = static_cast<uint8_t>(*cursor++);
        const uint8_t third = static_cast<uint8_t>(*cursor++);
        return ((first & 0x0F) << 12) | ((second & 0x3F) << 6) |
               (third & 0x3F);
    }
    if ((first & 0xF8) == 0xF0) {
        const uint8_t second = static_cast<uint8_t>(*cursor++);
        const uint8_t third = static_cast<uint8_t>(*cursor++);
        const uint8_t fourth = static_cast<uint8_t>(*cursor++);
        return ((first & 0x07) << 18) | ((second & 0x3F) << 12) |
               ((third & 0x3F) << 6) | (fourth & 0x3F);
    }
    return '?';
}

inline void drawLine(const String& text, int16_t baseline,
                     uint16_t maxWidth, bool large = false, bool bold = false) {
    display.setFont(bold ? u8g2_font_n3310_small_bold
                         : (large ? u8g2_font_n3310_big
                                  : u8g2_font_n3310_small));
    const char* cursor = text.c_str();
    int16_t x = 2;
    while (*cursor != '\0' && x < static_cast<int16_t>(maxWidth)) {
        const char* start = cursor;
        const uint32_t cp = decodeUtf8(cursor);
        const String symbol(start, static_cast<unsigned int>(cursor - start));
        if (cp <= 0x7E || (cp >= 0x0400 && cp <= 0x045F)) {
            const int16_t width = display.getUTF8Width(symbol.c_str());
            if (width > 0) {
                if (x + width > static_cast<int16_t>(maxWidth)) break;
                display.drawUTF8(x, baseline, symbol.c_str());
                x += width;
                continue;
            }
        }

        // Installed locale fonts remain available for scripts not present in
        // the compact built-in Latin/Cyrillic face.
        uint8_t rows[8] = {};
        if (InterRadioLocalization::glyph(cp, rows)) {
            for (uint8_t row = 0; row < 8; ++row) {
                for (uint8_t column = 0; column < 6; ++column) {
                    if ((rows[row] & (0x80 >> column)) != 0) {
                        display.drawPixel(x + column, baseline - 7 + row);
                    }
                }
            }
        }
        x += 6;
    }
}

inline void render(const String& status, const String& station,
                   const String& track, uint8_t volume) {
    if (!ready) return;

    display.clearBuffer();

    // Inverted first row: network address and concise connection/playback state.
    display.setDrawColor(1);
    display.drawBox(0, 0, WIDTH, 13);
    display.setDrawColor(0);
    drawLine(status, 10, WIDTH - 4);

    // Station and current stream title.
    display.setDrawColor(1);
    drawLine(station, 29, WIDTH - 4, true);
    drawLine(track, 46, WIDTH - 4, true);

    // The percentage occupies three characters for 0..96%; 100% naturally
    // uses four. The level bar fills the remaining width of the same row.
    const uint8_t boundedVolume = volume > 25 ? 25 : volume;
    const uint8_t percent = static_cast<uint8_t>(boundedVolume * 4);
    const String percentText = (percent < 10 ? String(" ") : String("")) +
                               String(percent) + "%";
    display.setFont(u8g2_font_n3310_small_bold);
    display.drawUTF8(2, 62, percentText.c_str());

    constexpr int16_t BAR_X = 29;
    constexpr int16_t BAR_Y = 55;
    constexpr int16_t BAR_WIDTH = WIDTH - BAR_X - 2;
    constexpr int16_t BAR_HEIGHT = 7;
    display.drawFrame(BAR_X, BAR_Y, BAR_WIDTH, BAR_HEIGHT);
    const int16_t innerWidth = BAR_WIDTH - 2;
    const int16_t fillWidth =
        static_cast<int16_t>(innerWidth * boundedVolume / 25);
    if (fillWidth > 0) {
        display.drawBox(BAR_X + 1, BAR_Y + 1, fillWidth, BAR_HEIGHT - 2);
    }

    display.sendBuffer();
}

}  // namespace InterRadioDisplay
