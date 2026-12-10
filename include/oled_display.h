#pragma once

#include <Arduino.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Wire.h>
#include <WiFi.h>

namespace InterRadioDisplay {

constexpr uint8_t SDA_PIN = 8;
constexpr uint8_t SCL_PIN = 9;
constexpr uint8_t I2C_ADDRESS = 0x3C;
constexpr int16_t WIDTH = 128;
constexpr int16_t HEIGHT = 64;

inline Adafruit_SSD1306 display(WIDTH, HEIGHT, &Wire, -1);
inline bool ready = false;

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

inline void render(const String& station, uint8_t volume,
                   bool apActive, const String& apSsid,
                   const String& apPassword) {
    if (!ready) {
        return;
    }

    display.clearDisplay();

    // Inverted network/status line.
    display.fillRect(0, 0, WIDTH, 12, SSD1306_WHITE);
    display.setTextColor(SSD1306_BLACK);
    display.setCursor(2, 2);
    if (apActive) {
        display.print(F("AP "));
        display.print(apSsid);
    } else if (WiFi.status() == WL_CONNECTED) {
        display.print(WiFi.localIP().toString());
    } else {
        display.print(F("WIFI: CONNECTING"));
    }

    display.setTextColor(SSD1306_WHITE);
    if (apActive) {
        display.setCursor(2, 16);
        display.print(F("PW "));
        display.print(apPassword);
    }

    display.setCursor(2, 29);
    display.print(station);

    display.setCursor(2, 44);
    display.print(F("VOL "));
    display.print(static_cast<unsigned int>(volume) * 4);
    display.print(F("%"));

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
