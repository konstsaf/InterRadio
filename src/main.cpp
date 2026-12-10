#include <Arduino.h>
#include <Audio.h>

// Construct the engine after Arduino startup. This smoke test verifies that
// the pinned library is discovered, compiled and linked for the target.
Audio* audioEngine = nullptr;

void setup() {
    Serial.begin(115200);
    delay(200);
    Serial.println();
    Serial.println("InterRadio: ESP32-audioI2S compatibility smoke test");

    audioEngine = new Audio();
    if (audioEngine != nullptr) {
        Serial.println("ESP32-audioI2S instance created");
    }
}

void loop() {
    delay(1000);
}
