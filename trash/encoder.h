#pragma once
#include <Arduino.h>
#include <ESP32Encoder.h>

void initEncoder(int pinA, int pinB, int pinBtn);
int getEncoderDelta(); // Возвращает смещение с прошлого вызова
bool isButtonPressed(); // Проверка нажатия с антидребезгом