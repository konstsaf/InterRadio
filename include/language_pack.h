#pragma once

#include <Arduino.h>
#include <stddef.h>
#include <stdint.h>

namespace InterRadioLanguagePacks {

void begin();
bool uploadStart(const String& filename, String& error);
bool uploadWrite(const uint8_t* data, size_t length, String& error);
bool uploadFinish(String& error);
void uploadAbort();
void service();
String statusJson();

}  // namespace InterRadioLanguagePacks
