#include <Arduino.h>
#include <Audio.h>

// Construct the engine after Arduino startup. This smoke test verifies that
// the pinned library is discovered, compiled and linked for the target.
Audio* audioEngine = nullptr;

void printMemoryDiagnostics() {
    const uint32_t flashSize = ESP.getFlashChipSize();
    const bool hasPsram = psramFound();
    const uint32_t psramSize = ESP.getPsramSize();
    const uint32_t freePsram = ESP.getFreePsram();

    Serial.println("Memory diagnostics:");
    Serial.printf("  Flash size: %u bytes (%.2f MiB)\n",
                  static_cast<unsigned int>(flashSize),
                  static_cast<double>(flashSize) / (1024.0 * 1024.0));
    Serial.printf("  PSRAM found: %s\n", hasPsram ? "yes" : "no");
    Serial.printf("  PSRAM size: %u bytes (%.2f MiB)\n",
                  static_cast<unsigned int>(psramSize),
                  static_cast<double>(psramSize) / (1024.0 * 1024.0));
    Serial.printf("  Free PSRAM: %u bytes (%.2f MiB)\n",
                  static_cast<unsigned int>(freePsram),
                  static_cast<double>(freePsram) / (1024.0 * 1024.0));
    Serial.printf("  Free heap: %u bytes\n",
                  static_cast<unsigned int>(ESP.getFreeHeap()));
}

void setup() {
    Serial.begin(115200);
    delay(200);
    Serial.println();
    Serial.println("InterRadio: ESP32-audioI2S compatibility smoke test");

    printMemoryDiagnostics();

    audioEngine = new Audio();
    if (audioEngine != nullptr) {
        Serial.println("ESP32-audioI2S instance created");
    }
}

void loop() {
    delay(1000);
}
