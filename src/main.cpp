#include <Arduino.h>
#include <Audio.h>
#include <WiFi.h>

#if __has_include("secrets.h")
#include "secrets.h"
#else
#define INTER_RADIO_WIFI_SSID ""
#define INTER_RADIO_WIFI_PASSWORD ""
#endif

namespace {
constexpr uint8_t I2S_BCLK_PIN = 4;
constexpr uint8_t I2S_LRC_PIN = 5;
constexpr uint8_t I2S_DOUT_PIN = 6;
constexpr uint8_t AMPLIFIER_ENABLE_PIN = 14;

constexpr uint8_t DEFAULT_VOLUME = 12;  // ESP32-audioI2S range: 0..21
constexpr uint32_t WIFI_RETRY_INTERVAL_MS = 30000;
constexpr uint32_t STREAM_RETRY_INTERVAL_MS = 15000;

// Candidate endpoint published by third-party radio directories.
// Confirm its availability on the target device during hardware testing.
constexpr char NASHE_RADIO_URL[] =
    "https://nashe1.hostingradio.ru:80/nashe-128.mp3";

Audio* audioEngine = nullptr;
bool streamRequested = false;
bool reportedWiFiConnection = false;
uint32_t nextWiFiAttemptAt = 0;
uint32_t nextStreamAttemptAt = 0;

void printMemoryDiagnostics() {
    const uint32_t flashSize = ESP.getFlashChipSize();
    const uint32_t psramSize = ESP.getPsramSize();

    Serial.println("[MEMORY] Runtime diagnostics:");
    Serial.printf("  Flash: %u bytes (%.2f MiB)\n",
                  static_cast<unsigned int>(flashSize),
                  static_cast<double>(flashSize) / (1024.0 * 1024.0));
    Serial.printf("  PSRAM found: %s\n", psramFound() ? "yes" : "no");
    Serial.printf("  PSRAM: %u bytes (%.2f MiB)\n",
                  static_cast<unsigned int>(psramSize),
                  static_cast<double>(psramSize) / (1024.0 * 1024.0));
    Serial.printf("  Free PSRAM: %u bytes\n",
                  static_cast<unsigned int>(ESP.getFreePsram()));
    Serial.printf("  Free heap: %u bytes\n",
                  static_cast<unsigned int>(ESP.getFreeHeap()));
}

void onAudioInfo(Audio::msg_t message) {
    const char* category = message.s != nullptr ? message.s : "audio";
    const char* detail = message.msg != nullptr ? message.msg : "";
    Serial.printf("[AUDIO][%s] %s\n", category, detail);
}

bool hasWiFiCredentials() {
    return INTER_RADIO_WIFI_SSID[0] != '\0';
}

void beginWiFiConnection() {
    Serial.printf("[WiFi] Connecting to SSID: %s\n", INTER_RADIO_WIFI_SSID);
    WiFi.begin(INTER_RADIO_WIFI_SSID, INTER_RADIO_WIFI_PASSWORD);
    nextWiFiAttemptAt = millis() + WIFI_RETRY_INTERVAL_MS;
}

void startRadioStream() {
    if (audioEngine == nullptr || WiFi.status() != WL_CONNECTED) {
        return;
    }

    Serial.printf("[RADIO] Connecting to %s\n", NASHE_RADIO_URL);
    digitalWrite(AMPLIFIER_ENABLE_PIN, HIGH);

    if (audioEngine->connecttohost(NASHE_RADIO_URL)) {
        streamRequested = true;
        Serial.println("[RADIO] Stream request accepted by audio library");
    } else {
        Serial.println("[RADIO] Could not start stream request");
        digitalWrite(AMPLIFIER_ENABLE_PIN, LOW);
        nextStreamAttemptAt = millis() + STREAM_RETRY_INTERVAL_MS;
    }
}
}  // namespace

void setup() {
    Serial.begin(115200);
    delay(250);
    Serial.println();
    Serial.println("InterRadio: HTTPS radio playback bring-up");

    printMemoryDiagnostics();

    pinMode(AMPLIFIER_ENABLE_PIN, OUTPUT);
    digitalWrite(AMPLIFIER_ENABLE_PIN, LOW);

    Audio::audio_info_callback = onAudioInfo;

    audioEngine = new Audio();
    if (audioEngine == nullptr) {
        Serial.println("[FATAL] Could not create Audio instance");
        return;
    }

    if (!audioEngine->setPinout(I2S_BCLK_PIN, I2S_LRC_PIN, I2S_DOUT_PIN)) {
        Serial.println("[FATAL] Audio I2S pin initialization failed");
        return;
    }

    audioEngine->setVolume(DEFAULT_VOLUME);
    audioEngine->setConnectionTimeout(10000, 20000);

    Serial.printf("[AUDIO] I2S BCLK=%u LRC=%u DOUT=%u, AMP_EN=%u\n",
                  I2S_BCLK_PIN, I2S_LRC_PIN, I2S_DOUT_PIN,
                  AMPLIFIER_ENABLE_PIN);
    Serial.printf("[AUDIO] Initial volume: %u/21\n", DEFAULT_VOLUME);

    if (!hasWiFiCredentials()) {
        Serial.println("[WiFi] Credentials are not configured.");
        Serial.println("[WiFi] Copy include/secrets.example.h to include/secrets.h");
        Serial.println("[WiFi] and enter the local SSID/password. secrets.h is ignored by Git.");
        return;
    }

    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.persistent(false);
    WiFi.setSleep(false);
    beginWiFiConnection();
}

void loop() {
    if (audioEngine != nullptr) {
        audioEngine->loop();
    }

    if (!hasWiFiCredentials() || audioEngine == nullptr) {
        vTaskDelay(1);
        return;
    }

    const uint32_t now = millis();
    const bool wifiConnected = WiFi.status() == WL_CONNECTED;

    if (!wifiConnected) {
        if (streamRequested) {
            Serial.println("[WiFi] Connection lost; stopping current stream");
            audioEngine->stopSong();
            streamRequested = false;
            digitalWrite(AMPLIFIER_ENABLE_PIN, LOW);
            nextStreamAttemptAt = now + STREAM_RETRY_INTERVAL_MS;
        }

        if (static_cast<int32_t>(now - nextWiFiAttemptAt) >= 0) {
            Serial.println("[WiFi] Retrying connection");
            beginWiFiConnection();
        }

        vTaskDelay(1);
        return;
    }

    if (!reportedWiFiConnection) {
        Serial.printf("[WiFi] Connected. IP: %s, RSSI: %d dBm\n",
                      WiFi.localIP().toString().c_str(), WiFi.RSSI());
        reportedWiFiConnection = true;
    }

    if (!streamRequested &&
        static_cast<int32_t>(now - nextStreamAttemptAt) >= 0) {
        startRadioStream();
        if (!streamRequested) {
            nextStreamAttemptAt = now + STREAM_RETRY_INTERVAL_MS;
        }
    }

    vTaskDelay(1);
}
