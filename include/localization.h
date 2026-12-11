#pragma once

#include <Arduino.h>
#include <Preferences.h>
#include <stdint.h>

namespace InterRadioLocalization {

void begin(Preferences& preferences);
bool selectLocale(const String& locale, Preferences& preferences, String& error);
String activeLocale();
String displayName();
String version();
String lastError();
const char* text(const char* key);
bool glyph(uint32_t codepoint, uint8_t rows[8]);
String localizationJson();

}  // namespace InterRadioLocalization
