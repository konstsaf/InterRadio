#pragma once

#include <Arduino.h>
#include <U8g2lib.h>
#include <Wire.h>
#include <WiFi.h>
#include "localization.h"

// Font data is compiled from C translation units. Declare the symbols with
// C linkage so the C++ renderer resolves the unmangled linker names.
extern "C" {
extern const uint8_t u8g2_font_oled_small[];
extern const uint8_t u8g2_font_oled_large[];
extern const uint8_t u8g2_font_oled_small_bold[];
extern int oled_font_small_greek_glyph(uint16_t, const uint8_t **, uint8_t *, uint8_t *);
extern int oled_font_small_bold_greek_glyph(uint16_t, const uint8_t **, uint8_t *, uint8_t *);
extern int oled_font_large_greek_glyph(uint16_t, const uint8_t **, uint8_t *, uint8_t *);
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
    display.setFont(u8g2_font_5x7_tf);
    display.drawStr(2, 10, "InterRadio");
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
                     uint16_t maxWidth, bool large = false, bool bold = false,
                     int16_t scrollOffset = 0) {
    display.setFont(bold ? u8g2_font_oled_small_bold
                         : (large ? u8g2_font_oled_large
                                  : u8g2_font_oled_small));
    const char* cursor = text.c_str();
    int16_t x = 2 - scrollOffset;
    constexpr int16_t LETTER_SPACING = 1;
    while (*cursor != '\0' && x < static_cast<int16_t>(maxWidth)) {
        const char* start = cursor;
        const uint32_t cp = decodeUtf8(cursor);
        const String symbol(start, static_cast<unsigned int>(cursor - start));
        if (cp <= 0x7E || (cp >= 0x0400 && cp <= 0x045F)) {
            const int16_t width = display.getUTF8Width(symbol.c_str());
            if (width > 0) {
                if (x + width > static_cast<int16_t>(maxWidth)) break;
                display.drawUTF8(x, baseline, symbol.c_str());
                x += width + LETTER_SPACING;
                continue;
            }
        }

        if (cp >= 0x0370 && cp <= 0x03FF) {
            const uint8_t* bitmap = nullptr;
            uint8_t glyphWidth = 0;
            uint8_t glyphHeight = 0;
            const int found = bold
                ? oled_font_small_bold_greek_glyph(
                      static_cast<uint16_t>(cp), &bitmap, &glyphWidth, &glyphHeight)
                : (large
                    ? oled_font_large_greek_glyph(
                          static_cast<uint16_t>(cp), &bitmap, &glyphWidth, &glyphHeight)
                    : oled_font_small_greek_glyph(
                          static_cast<uint16_t>(cp), &bitmap, &glyphWidth, &glyphHeight));
            if (found) {
                display.drawXBMP(x, baseline - glyphHeight, glyphWidth,
                                 glyphHeight, bitmap);
                x += glyphWidth + LETTER_SPACING;
                continue;
            }
        }

        uint8_t rows[8] = {};
        if (InterRadioLocalization::glyph(cp, rows)) {
            // Preserve the existing language-package glyph rendering path.
            const int16_t scale = large ? 2 : 1;
            const int16_t glyphWidth = 5 * scale;
            const int16_t glyphHeight = 7 * scale;
            const int16_t top = baseline - glyphHeight;
            for (uint8_t row = 0; row < 8; ++row) {
                for (uint8_t column = 0; column < 5; ++column) {
                    if ((rows[row] & (0x80 >> column)) == 0) continue;
                    const int16_t px = x + column * scale;
                    const int16_t py = row == 0
                        ? top - (large ? 2 : 1)
                        : top + (row - 1) * scale;
                    display.drawBox(px, py, scale, scale);
                    if (bold) display.drawBox(px + scale, py, 1, scale);
                }
            }
            x += glyphWidth + LETTER_SPACING;
        } else {
            x += 5 + LETTER_SPACING;
        }
    }
}

inline uint16_t measureLineWidth(const String& text, bool large = true,
                                    bool bold = false) {
    display.setFont(bold ? u8g2_font_oled_small_bold
                         : (large ? u8g2_font_oled_large
                                  : u8g2_font_oled_small));
    const char* cursor = text.c_str();
    uint16_t width = 0;
    constexpr uint8_t LETTER_SPACING = 1;
    while (*cursor != '\0') {
        const char* start = cursor;
        const uint32_t cp = decodeUtf8(cursor);
        const String symbol(start, static_cast<unsigned int>(cursor - start));
        int16_t glyphWidth = 0;
        if (cp <= 0x7E || (cp >= 0x0400 && cp <= 0x045F)) {
            glyphWidth = display.getUTF8Width(symbol.c_str());
        } else if (cp >= 0x0370 && cp <= 0x03FF) {
            const uint8_t* bitmap = nullptr;
            uint8_t width = 0, height = 0;
            const int found = bold
                ? oled_font_small_bold_greek_glyph(
                      static_cast<uint16_t>(cp), &bitmap, &width, &height)
                : (large
                    ? oled_font_large_greek_glyph(
                          static_cast<uint16_t>(cp), &bitmap, &width, &height)
                    : oled_font_small_greek_glyph(
                          static_cast<uint16_t>(cp), &bitmap, &width, &height));
            if (found) glyphWidth = width;
        }
        if (glyphWidth <= 0) glyphWidth = 5 * (large ? 2 : 1);
        width += static_cast<uint16_t>(glyphWidth + LETTER_SPACING);
    }
    return width > 0 ? width - LETTER_SPACING : 0;
}

struct ScrollState {
    String previousText;
    uint32_t startedAt = 0;
};

static ScrollState stationScroll;
static ScrollState trackScroll;
static ScrollState menuFooterScroll;

inline int16_t scrollOffset(const String& text, uint16_t viewportWidth,
                            uint32_t now, ScrollState& state,
                            bool large = true, bool bold = false) {
    const uint16_t textWidth = measureLineWidth(text, large, bold);
    if (text != state.previousText) {
        state.previousText = text;
        state.startedAt = now;
    }
    if (textWidth <= viewportWidth) return 0;

    constexpr uint32_t END_PAUSE_MS = 700;
    constexpr uint32_t TRAVEL_MS = 5000;
    const uint16_t travel = textWidth - viewportWidth;
    const uint32_t cycleMs = 2U * (TRAVEL_MS + END_PAUSE_MS);
    const uint32_t phase = (now - state.startedAt) % cycleMs;
    if (phase < END_PAUSE_MS) return 0;
    if (phase < END_PAUSE_MS + TRAVEL_MS) {
        return static_cast<int16_t>(
            static_cast<uint32_t>(phase - END_PAUSE_MS) * travel /
            TRAVEL_MS);
    }
    if (phase < 2U * END_PAUSE_MS + TRAVEL_MS) {
        return static_cast<int16_t>(travel);
    }
    return static_cast<int16_t>(
        travel - static_cast<uint32_t>(
                     phase - 2U * END_PAUSE_MS - TRAVEL_MS) * travel /
                     TRAVEL_MS);
}

inline void drawScrollingLine(const String& text, int16_t baseline,
                              uint32_t now, ScrollState& state,
                              bool large = true, bool bold = false) {
    constexpr int16_t VIEW_LEFT = 2;
    constexpr int16_t VIEW_RIGHT = WIDTH - 2;
    constexpr uint16_t VIEW_WIDTH = VIEW_RIGHT - VIEW_LEFT;
    const int16_t offset =
        scrollOffset(text, VIEW_WIDTH, now, state, large, bold);
    // Clip horizontally only; font ascent can exceed 10 pixels.
    display.setClipWindow(VIEW_LEFT, 0, VIEW_RIGHT - 1, HEIGHT - 1);
    drawLine(text, baseline, WIDTH - 2, large, bold, offset);
    display.setMaxClipWindow();
}

// Meshtastic vertical 7x11 battery bitmap and the 8x3 side-gap mask
// used to keep the proportional fill separate from the outline.
static const uint8_t batteryBitmapVertical[] PROGMEM = {
    0b00011100, 0b00111110, 0b01000001, 0b01000001, 0b00000000,
    0b00000000, 0b00000000, 0b01000001, 0b01000001, 0b01000001,
    0b00111110
};
static const uint8_t batterySideGapsVertical[] PROGMEM = {
    0b10000010, 0b10000010, 0b10000010
};

inline void drawBattery(int16_t x, int16_t y, uint8_t percent) {
    const uint8_t bounded = percent > 100 ? 100 : percent;
    display.drawXBMP(x, y, 7, 11, batteryBitmapVertical);
    display.drawXBMP(x - 1, y + 4, 8, 3, batterySideGapsVertical);

    // Fill grows upward from the bottom, matching Meshtastic's vertical icon.
    const int16_t fillHeight = static_cast<int16_t>(8 * bounded / 100);
    if (fillHeight > 0) {
        const int16_t fillY = y - fillHeight;
        display.drawBox(x + 1, fillY + 10, 5, fillHeight);
    }
}

inline void drawWifi(int16_t x, int16_t y, int8_t rssi, bool connected) {
    // Four vertical bars, increasing in height with signal strength.
    uint8_t bars = 0;
    if (connected) {
        bars = rssi >= -55 ? 4 : (rssi >= -67 ? 3 :
               (rssi >= -78 ? 2 : (rssi >= -90 ? 1 : 0)));
    }
    constexpr uint8_t heights[] = {3, 5, 7, 9};
    for (uint8_t i = 0; i < 4; ++i) {
        const int16_t barX = x + static_cast<int16_t>(i) * 3;
        const int16_t barY = y + 10 - heights[i];
        if (i < bars) display.drawBox(barX, barY, 2, heights[i]);
    }
}

inline void render(const String& address, const String& clockText,
                   uint8_t batteryPercent, int8_t rssi, bool wifiConnected,
                   const String& station, const String& track, uint8_t volume) {
    if (!ready) return;
    display.clearBuffer();

    // Inverted status row: Wi-Fi strength and IP on the left;
    // bold clock and battery icon aligned to the right.
    display.setDrawColor(1);
    display.drawBox(0, 0, WIDTH, 13);
    display.setDrawColor(0);

    drawWifi(2, 2, rssi, wifiConnected);

    String shownAddress = address;
    // The Wi-Fi bars end at x=13; keep only a one-pixel gap before the IP.
    constexpr int16_t ADDRESS_X = 14;
    constexpr int16_t BATTERY_X = 120;
    constexpr int16_t CLOCK_BATTERY_GAP = 2;
    display.setFont(u8g2_font_oled_small_bold);

    // Keep the status text vertically centered, using the volume percentage font.
    const int16_t fontAscent = display.getAscent();
    const int16_t fontDescent = display.getDescent();
    const int16_t fontHeight = fontAscent - fontDescent;
    // The glyph ink sits slightly above the metric center; compensate by 1 px.
    const int16_t textBaseline = (13 - fontHeight) / 2 + fontAscent + 1;

    const int16_t clockWidth = display.getUTF8Width(clockText.c_str());
    const int16_t clockX = BATTERY_X - CLOCK_BATTERY_GAP - clockWidth;
    // Keep the complete IP address; do not truncate it to make room.
    display.drawUTF8(ADDRESS_X, textBaseline, shownAddress.c_str());

    display.drawUTF8(clockX, textBaseline, clockText.c_str());
    drawBattery(BATTERY_X, 1, batteryPercent);

    // Long station and track titles bounce horizontally inside their own
    // clipped viewports, with short pauses at both ends.
    display.setDrawColor(1);
    const uint32_t scrollNow = millis();
    drawScrollingLine(station, 29, scrollNow, stationScroll);
    drawScrollingLine(track, 46, scrollNow, trackScroll);

    const uint8_t boundedVolume = volume > 25 ? 25 : volume;
    const uint8_t percent = static_cast<uint8_t>(boundedVolume * 4);
    const String percentText = (percent < 10 ? String(" ") : String("")) +
                               String(percent) + "%";
    display.setFont(u8g2_font_oled_small_bold);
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



inline void renderSetupAccessPoint(const String& title,
                                    const String& ssidLabel, const String& ssid,
                                    const String& passwordLabel, const String& password,
                                    const String& addressLabel, const String& address) {
    if (!ready) return;
    display.clearBuffer();
    drawLine(title, 10, WIDTH - 2, false, true);
    display.drawHLine(0, 13, WIDTH);
    drawLine(ssidLabel + ": " + ssid, 27, WIDTH - 2, false, true);
    drawLine(passwordLabel + ": " + password, 43, WIDTH - 2, false, true);
    drawLine(addressLabel + ": " + address, 60, WIDTH - 2, false, true);
    display.sendBuffer();
}

inline void renderVolumeIndicator(uint8_t volume) {
    if (!ready) return;
    const uint8_t boundedVolume = volume > 25 ? 25 : volume;
    const uint8_t percent = static_cast<uint8_t>(boundedVolume * 4);
    const String percentText = (percent < 10 ? String(" ") : String("")) +
                               String(percent) + "%";

    // Refresh only the bottom two OLED tile rows; keep the playback text intact.
    display.setDrawColor(0);
    display.drawBox(0, 48, WIDTH, 16);
    display.setDrawColor(1);
    display.setFont(u8g2_font_oled_small_bold);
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
    display.updateDisplayArea(0, 6, 16, 2);
}

inline void renderScrollingLines(const String& station, const String& track,
                                 uint32_t now) {
    if (!ready) return;

    // Clear and redraw only the two 16-pixel-high text bands in the framebuffer.
    display.setDrawColor(0);
    display.drawBox(0, 16, WIDTH, 16);
    display.drawBox(0, 32, WIDTH, 16);
    display.setDrawColor(1);

    drawScrollingLine(station, 29, now, stationScroll);
    display.updateDisplayArea(0, 2, 16, 2);

    drawScrollingLine(track, 46, now, trackScroll);
    display.updateDisplayArea(0, 4, 16, 2);
}

inline void renderScrollingMenuFooter(const String& footer,
                                      uint32_t now) {
    constexpr int16_t VIEW_LEFT = 2;
    constexpr int16_t VIEW_RIGHT = WIDTH - 2;
    constexpr uint16_t VIEW_WIDTH = VIEW_RIGHT - VIEW_LEFT;
    display.setDrawColor(0);
    display.drawBox(0, 55, WIDTH, 9);
    display.setDrawColor(1);

    // Keep the clipping window on the footer itself. drawScrollingLine()
    // uses the full-height window for playback titles, so do not call it here.
    const int16_t offset =
        scrollOffset(footer, VIEW_WIDTH, now, menuFooterScroll, false, true);
    display.setClipWindow(VIEW_LEFT, 55, VIEW_RIGHT - 1, 63);
    drawLine(footer, 63, WIDTH - 2, false, true, offset);
    display.setMaxClipWindow();

    // updateDisplayArea() uses 8-pixel tile coordinates: row 7 is y=56..63.
    display.updateDisplayArea(0, 6, 16, 2);
}

inline void renderSystemMenu(const String& title, const String* items,
                             uint8_t itemCount, uint8_t selected,
                             const String& footer = "") {
    if (!ready) return;
    display.clearBuffer();
    display.setDrawColor(1);
    drawLine(title, 9, WIDTH - 2, false, true);
    display.drawHLine(0, 12, WIDTH);
    // Station and folder rows use the compact small-bold OLED font,
    // matching the hint/footer text instead of the taller playback font.
    constexpr uint8_t ROW_HEIGHT = 10;
    for (uint8_t i = 0; i < itemCount && i < 4; ++i) {
        const int16_t top = 13 + static_cast<int16_t>(i) * ROW_HEIGHT;
        const int16_t baseline = top + ROW_HEIGHT - 1;
        if (i == selected) {
            display.drawBox(0, top, WIDTH, ROW_HEIGHT);
            display.setDrawColor(0);
        } else {
            display.setDrawColor(1);
        }
        drawLine(items[i], baseline, WIDTH - 2, false, true);
        display.setDrawColor(1);
    }
    if (footer.length() > 0) {
        display.drawBox(0, 55, WIDTH, 9);
        display.setDrawColor(0);
        renderScrollingMenuFooter(footer, millis());
        display.setDrawColor(1);
    }
    display.sendBuffer();
}

inline void renderSystemConfirmation(const String& title,
                                     const String& question,
                                     bool yesSelected) {
    if (!ready) return;
    display.clearBuffer();
    display.setDrawColor(1);
    drawLine(title, 10, WIDTH - 2, false, true);
    display.drawHLine(0, 14, WIDTH);
    drawLine(question, 29, WIDTH - 2, false, false);
    const String noLabel = InterRadioLocalization::text("oled.confirm.no");
    const String yesLabel = InterRadioLocalization::text("oled.confirm.yes");
    const String noText = yesSelected ? "  " + noLabel + "  " : "> " + noLabel + " <";
    const String yesText = yesSelected ? "> " + yesLabel + " <" : "  " + yesLabel + "  ";
    drawLine(noText + "       " + yesText, 48, WIDTH - 2, false, true);
    drawLine(InterRadioLocalization::text("oled.confirm.hint"), 62, WIDTH - 2, false, false);
    display.sendBuffer();
}

}  // namespace InterRadioDisplay
