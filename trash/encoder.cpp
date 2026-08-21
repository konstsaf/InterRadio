#include "encoder.h"

static ESP32Encoder encoder;
static int lastEncoderValue = 0;
static const int BTN_PIN_STATIC = 6;
static unsigned long lastButtonPress = 0;

void initEncoder(int pinA, int pinB, int pinBtn) {
    // В 5-й версии библиотеки используется puType::up
    ESP32Encoder::useInternalWeakPullResistors = puType::up;
    encoder.attachHalfQuad(pinA, pinB);
    encoder.clearCount();
    lastEncoderValue = 0;

    pinMode(pinBtn, INPUT_PULLUP);
}

int getEncoderDelta() {
    int currentCount = (int)encoder.getCount() / 2; // Делим на 2 для шагов механического энкодера
    int delta = currentCount - lastEncoderValue;
    if (delta != 0) {
        lastEncoderValue = currentCount;
    }
    return delta;
}

bool isButtonPressed() {
    if (digitalRead(BTN_PIN_STATIC) == LOW) {
        if (millis() - lastButtonPress > 300) { // Простой антидребезг 300мс
            lastButtonPress = millis();
            return true;
        }
    }
    return false;
}