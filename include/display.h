#pragma once

#include <Arduino.h>

void initDisplay();

void updateDisplay(
    const char* stationName,
    const char* streamTitle,
    int volume,
    int wifiRSSI
);

// Обновление только значения RSSI/индикатора Wi-Fi.
void updateWifiRSSI(int wifiRSSI);

// Показывать экран ожидания первоначального заполнения буфера.
void displaySetLoading(bool loading);

// Экран выбора: предыдущий / выбранный / следующий элемент.
void displayShowSelection(
    const char* title,
    const char* previous,
    const char* current,
    const char* next
);

void displayTaskUpdate();
