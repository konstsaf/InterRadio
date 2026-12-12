#pragma once

#include <Arduino.h>
#include <Preferences.h>
#include <LittleFS.h>
#include "encoder_input.h"
#include "oled_display.h"

namespace InterRadioSystemMenu {

enum class Action : uint8_t {
    Continue,
    WiFiReset,
    AudioSettings,
    FactoryReset,
    Restart
};

inline void waitForBootButtonRelease() {
    while (digitalRead(InterRadioEncoder::BUTTON_PIN) == LOW) {
        delay(10);
    }
    delay(InterRadioEncoder::BUTTON_DEBOUNCE_MS + 10);
}

inline void drawMenu(uint8_t selected) {
    static const String items[] = {
        InterRadioLocalization::text("oled.menu.continue"),
        InterRadioLocalization::text("oled.menu.wifi"),
        InterRadioLocalization::text("oled.menu.audio"),
        InterRadioLocalization::text("oled.menu.factory"),
        InterRadioLocalization::text("oled.menu.restart")
    };
    InterRadioDisplay::renderSystemMenu(
        InterRadioLocalization::text("oled.menu.title"), items, 5, selected, InterRadioLocalization::text("oled.menu.hint"));
}

inline bool confirm(InterRadioEncoder::Input& encoder,
                    const String& title, const String& question) {
    bool yesSelected = false;
    InterRadioDisplay::renderSystemConfirmation(title, question, yesSelected);
    while (true) {
        const InterRadioEncoder::Event event = encoder.service();
        if (event == InterRadioEncoder::Event::RotateCW ||
            event == InterRadioEncoder::Event::RotateCCW) {
            yesSelected = !yesSelected;
            InterRadioDisplay::renderSystemConfirmation(
                title, question, yesSelected);
        } else if (event == InterRadioEncoder::Event::ButtonShort) {
            return yesSelected;
        } else if (event == InterRadioEncoder::Event::ButtonLong) {
            return false;
        }
        delay(2);
    }
}

inline void showMessage(const String& title, const String& message) {
    const String lines[] = {message};
    InterRadioDisplay::renderSystemMenu(title, lines, 1, 0, InterRadioLocalization::text("oled.message.rebooting"));
    delay(900);
}

inline void run(InterRadioEncoder::Input& encoder,
                Preferences& preferences) {
    waitForBootButtonRelease();
    encoder.begin();

    uint8_t selected = 0;
    drawMenu(selected);
    while (true) {
        const InterRadioEncoder::Event event = encoder.service();
        if (event == InterRadioEncoder::Event::RotateCW) {
            selected = static_cast<uint8_t>((selected + 1) % 5);
            drawMenu(selected);
        } else if (event == InterRadioEncoder::Event::RotateCCW) {
            selected = static_cast<uint8_t>((selected + 4) % 5);
            drawMenu(selected);
        } else if (event == InterRadioEncoder::Event::ButtonShort) {
            switch (static_cast<Action>(selected)) {
                case Action::Continue:
                    return;
                case Action::WiFiReset:
                    if (confirm(encoder, InterRadioLocalization::text("oled.menu.wifi"),
                                InterRadioLocalization::text("oled.confirm.wifi"))) {
                        preferences.remove("ssid");
                        preferences.remove("password");
                        showMessage(InterRadioLocalization::text("oled.menu.wifi"), InterRadioLocalization::text("oled.message.wifi.cleared"));
                        ESP.restart();
                    }
                    drawMenu(selected);
                    break;
                case Action::AudioSettings:
                    preferences.remove("volume25");
                    preferences.remove("volume");
                    showMessage(InterRadioLocalization::text("oled.menu.audio"), InterRadioLocalization::text("oled.message.audio.reset"));
                    ESP.restart();
                    break;
                case Action::FactoryReset:
                    if (confirm(encoder, InterRadioLocalization::text("oled.menu.factory"),
                                InterRadioLocalization::text("oled.confirm.factory"))) {
                        // Factory reset removes all user data from both persistent
                        // stores: NVS settings and the complete LittleFS data partition.
                        // LittleFS.format() safely unmounts and remounts an active volume.
                        const bool filesystemCleared = LittleFS.format();
                        const bool settingsCleared =
                            filesystemCleared && preferences.clear();
                        if (!filesystemCleared || !settingsCleared) {
                            showMessage(
                                InterRadioLocalization::text("oled.menu.factory"),
                                InterRadioLocalization::text("oled.message.factory.failed"));
                            drawMenu(selected);
                            break;
                        }
                        showMessage(InterRadioLocalization::text("oled.menu.factory"), InterRadioLocalization::text("oled.message.factory.reset"));
                        ESP.restart();
                    }
                    drawMenu(selected);
                    break;
                case Action::Restart:
                    showMessage(InterRadioLocalization::text("oled.menu.restart"), InterRadioLocalization::text("oled.menu.restart"));
                    ESP.restart();
                    break;
            }
        } else if (event == InterRadioEncoder::Event::ButtonLong) {
            return;
        }
        delay(2);
    }
}

inline bool enterIfRequested(InterRadioEncoder::Input& encoder,
                             Preferences& preferences) {
    pinMode(InterRadioEncoder::BUTTON_PIN, INPUT_PULLUP);
    delay(80);
    if (digitalRead(InterRadioEncoder::BUTTON_PIN) != LOW) {
        return false;
    }
    run(encoder, preferences);
    return true;
}

}  // namespace InterRadioSystemMenu
