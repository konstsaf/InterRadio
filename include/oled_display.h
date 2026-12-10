#pragma once

#include <Arduino.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Wire.h>
#include <WiFi.h>
#include "localization.h"

namespace InterRadioDisplay {

constexpr uint8_t SDA_PIN = 8;
constexpr uint8_t SCL_PIN = 9;
constexpr uint8_t I2C_ADDRESS = 0x3C;
constexpr int16_t WIDTH = 128;
constexpr int16_t HEIGHT = 64;

static Adafruit_SSD1306 display(WIDTH, HEIGHT, &Wire, -1);
static bool ready = false;

inline bool begin() {
    Wire.begin(SDA_PIN, SCL_PIN);
    Wire.setClock(100000);

    ready = display.begin(SSD1306_SWITCHCAPVCC, I2C_ADDRESS);
    if (!ready) {
        return false;
    }

    display.clearDisplay();
    display.setTextSize(1);
    display.setTextColor(SSD1306_WHITE);
    display.setTextWrap(false);
    display.setCursor(0, 0);
    display.println(F("INTERRADIO"));
    display.println(F("OLED INITIALIZED"));
    display.display();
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

inline void drawUtf8(int16_t x, int16_t y, const String& value,
                     uint16_t color) {
    const char* cursor = value.c_str();
    while (*cursor != '\0' && x < WIDTH) {
        const uint32_t codepoint = decodeUtf8(cursor);
        uint8_t rows[8] = {};
        if (!InterRadioLocalization::glyph(codepoint, rows)) {
            InterRadioLocalization::glyph('?', rows);
        }
        for (uint8_t row = 0; row < 8; ++row) {
            for (uint8_t column = 0; column < 6; ++column) {
                if ((rows[row] & (0x80 >> column)) != 0 &&
                    x + column >= 0 && x + column < WIDTH &&
                    y + row >= 0 && y + row < HEIGHT) {
                    display.drawPixel(x + column, y + row, color);
                }
            }
        }
        x += 6;
    }
}

inline void render(const String& station, uint8_t volume,
                   bool apActive, const String& apSsid,
                   const String& apPassword) {
    if (!ready) return;

    display.clearDisplay();

    display.fillRect(0, 0, WIDTH, 12, SSD1306_WHITE);
    if (apActive) {
        drawUtf8(2, 2, String(InterRadioLocalization::text("oled.ap")) +
                           " " + apSsid, SSD1306_BLACK);
    } else if (WiFi.status() == WL_CONNECTED) {
        drawUtf8(2, 2, WiFi.localIP().toString(), SSD1306_BLACK);
    } else {
        drawUtf8(2, 2, InterRadioLocalization::text("oled.connecting"),
                 SSD1306_BLACK);
    }

    if (apActive) {
        drawUtf8(2, 16, String(InterRadioLocalization::text("oled.password")) +
                            " " + apPassword, SSD1306_WHITE);
    }

    drawUtf8(2, 29, station, SSD1306_WHITE);

    drawUtf8(2, 44, String(InterRadioLocalization::text("oled.volume")) +
                        " " +
                        String(static_cast<unsigned int>(volume) * 4) + "%",
             SSD1306_WHITE);

    const int16_t barX = 2;
    const int16_t barY = 56;
    const int16_t barWidth = 124;
    const int16_t barHeight = 6;
    display.drawRect(barX, barY, barWidth, barHeight, SSD1306_WHITE);
    const uint8_t boundedVolume = volume > 25 ? 25 : volume;
    const int16_t fillWidth =
        static_cast<int16_t>((barWidth - 2) * boundedVolume / 25);
    if (fillWidth > 0) {
        display.fillRect(barX + 1, barY + 1, fillWidth, barHeight - 2,
                         SSD1306_WHITE);
    }

    display.display();
}
}  // namespace InterRadioDisplay
