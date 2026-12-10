#pragma once

#include <Arduino.h>
#include <U8g2lib.h>
#include <Wire.h>
#include <WiFi.h>

namespace InterRadioDisplay {

constexpr uint8_t SDA_PIN = 8;
constexpr uint8_t SCL_PIN = 9;
constexpr uint8_t I2C_ADDRESS = 0x3C;
constexpr int16_t WIDTH = 128;
constexpr int16_t HEIGHT = 64;

extern const uint8_t u8g2_font_n3310_small[];
extern const uint8_t u8g2_font_n3310_small_bold[];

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

inline String fitUtf8(const String& source, uint16_t maxWidth) {
    String value = source;
    display.setFont(u8g2_font_n3310_small);
    while (value.length() > 0 &&
           display.getUTF8Width(value.c_str()) > maxWidth) {
        size_t cut = value.length() - 1;
        while (cut > 0 &&
               (static_cast<uint8_t>(value[cut]) & 0xC0) == 0x80) {
            --cut;
        }
        value.remove(cut);
    }
    if (value != source && maxWidth >= 12) {
        while (value.length() > 0 &&
               display.getUTF8Width((value + "..").c_str()) > maxWidth) {
            size_t cut = value.length() - 1;
            while (cut > 0 &&
                   (static_cast<uint8_t>(value[cut]) & 0xC0) == 0x80) {
                --cut;
            }
            value.remove(cut);
        }
        value += "..";
    }
    return value;
}

inline void drawLine(const String& text, int16_t baseline,
                     uint16_t maxWidth, bool bold = false) {
    display.setFont(bold ? u8g2_font_n3310_small_bold
                         : u8g2_font_n3310_small);
    const String fitted = fitUtf8(text, maxWidth);
    display.drawUTF8(2, baseline, fitted.c_str());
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
    drawLine(station, 27, WIDTH - 4, true);
    drawLine(track, 42, WIDTH - 4);

    // The percentage occupies three characters for 0..96%; 100% naturally
    // uses four. The level bar fills the remaining width of the same row.
    const uint8_t boundedVolume = volume > 25 ? 25 : volume;
    const uint8_t percent = static_cast<uint8_t>(boundedVolume * 4);
    const String percentText = String(percent) + "%";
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
