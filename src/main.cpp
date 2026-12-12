#include <Arduino.h>
#include <cstring>
#include <esp32-hal-rgb-led.h>
#include <Audio.h>
#include "oled_display.h"
#include "encoder_input.h"
#include <DNSServer.h>
#include <esp_random.h>
#include <Preferences.h>
#include <WebServer.h>
#include <Update.h>
#include <WiFi.h>
#include <LittleFS.h>
#include <esp_partition.h>
#include <time.h>

#include "web_ui.h"
#include "language_pack.h"
#include "localization.h"
#include "system_menu.h"
#include "station_catalog.h"

namespace {
constexpr uint8_t I2S_BCLK_PIN = 4;
constexpr uint8_t I2S_LRC_PIN = 5;
constexpr uint8_t I2S_DOUT_PIN = 6;
constexpr uint8_t AMPLIFIER_ENABLE_PIN = 14;
constexpr uint8_t BATTERY_ADC_PIN = 7;
constexpr uint16_t BATTERY_DIVIDER_MULTIPLIER = 2;  // Equal-resistor divider.

// ESP32-S3-DevKitC-1 v1.0 / current N16R8 board profile.
// Some DevKitC-1 v1.1 revisions wire the RGB LED to GPIO38 instead.
#ifndef INTER_RADIO_RGB_LED_PIN
#ifdef RGB_BUILTIN
#define INTER_RADIO_RGB_LED_PIN RGB_BUILTIN
#else
#define INTER_RADIO_RGB_LED_PIN 48
#endif
#endif
constexpr uint8_t RGB_LED_PIN = INTER_RADIO_RGB_LED_PIN;

constexpr uint8_t DEFAULT_VOLUME = 12;  // Web scale: 0..25 (4% per step)
constexpr uint8_t WEB_VOLUME_MAX = 25;
constexpr uint32_t WIFI_CONNECT_TIMEOUT_MS = 25000;
constexpr uint32_t WIFI_RETRY_INTERVAL_MS = 30000;
constexpr uint32_t STREAM_RETRY_INTERVAL_MS = 15000;
constexpr uint32_t STATION_SELECTION_TIMEOUT_MS = 10000;
constexpr uint32_t VOLUME_SAVE_DELAY_MS = 1000;
constexpr uint16_t HTTP_PORT = 80;
constexpr char SETTINGS_NAMESPACE[] = "interradio";
Audio* audioEngine = nullptr;
InterRadioEncoder::Input encoderInput;
WebServer webServer(HTTP_PORT);
DNSServer dnsServer;
Preferences preferences;
InterRadioStations::Catalog stationCatalog;

constexpr size_t DIAGNOSTIC_LOG_CAPACITY = 64;
String diagnosticLog[DIAGNOSTIC_LOG_CAPACITY];
size_t diagnosticLogStart = 0;
size_t diagnosticLogCount = 0;
bool filesystemReady = false;

void logEvent(const char* level, const String& message) {
    char timestamp[16];
    snprintf(timestamp, sizeof(timestamp), "%lu",
             static_cast<unsigned long>(millis()));
    String entry = String("[") + timestamp + " ms] [" + level + "] " + message;
    const size_t slot =
        (diagnosticLogStart + diagnosticLogCount) % DIAGNOSTIC_LOG_CAPACITY;
    if (diagnosticLogCount == DIAGNOSTIC_LOG_CAPACITY) {
        diagnosticLogStart =
            (diagnosticLogStart + 1) % DIAGNOSTIC_LOG_CAPACITY;
        diagnosticLog[slot] = entry;
    } else {
        diagnosticLog[slot] = entry;
        ++diagnosticLogCount;
    }
    Serial.println(entry);
}

String timezoneSetting = "UTC0";
String savedSSID;
String savedPassword;
String pendingSSID;
String pendingPassword;
String setupSSID;
String setupPassword;
String lastWiFiError;

bool setupAPActive = false;
bool dnsStarted = false;
bool pendingWiFiCredentials = false;
bool reportedWiFiConnection = false;
bool wasWiFiConnected = false;
bool streamRequested = false;
bool radioStreamReady = false;
String currentStreamTitle;
String currentStreamStationName;
bool firmwareUploadActive = false;
bool firmwareUploadSucceeded = false;
size_t firmwareUploadBytesReceived = 0;
String firmwareUploadError;
bool languageUploadAccepted = false;
String languageUploadError;
bool catalogUploadAccepted = false;
String catalogUploadError;
size_t catalogUploadBytes = 0;
File catalogUploadFile;
constexpr size_t MAX_CATALOG_UPLOAD_BYTES = 96 * 1024;
constexpr char CATALOG_IMPORT_PATH[] = "/stations.import.tmp";

uint8_t currentVolume = DEFAULT_VOLUME;  // User-facing 0..25 scale
int8_t equalizerBass = 0;
int8_t equalizerMid = 0;
int8_t equalizerTreble = 0;
enum class EncoderMode : uint8_t { Playback, Stations, Folders };
EncoderMode encoderMode = EncoderMode::Playback;
bool catalogMenuDirty = true;
uint32_t previewStationId = 0;
uint32_t previewFolderId = 0;
uint32_t stationSelectionDeadline = 0;
uint32_t volumeSaveDeadline = 0;
bool volumeNeedsSave = false;

const InterRadioStations::Station* currentStation() {
    return stationCatalog.findStation(stationCatalog.currentStationId());
}

const InterRadioStations::Station* previewStation() {
    return stationCatalog.findStation(previewStationId);
}

const InterRadioStations::Folder* currentFolder() {
    return stationCatalog.findFolder(stationCatalog.currentFolderId());
}

const InterRadioStations::Folder* previewFolder() {
    return stationCatalog.findFolder(previewFolderId);
}

const InterRadioStations::Station* stationInFolderAt(uint32_t folderId,
                                                      size_t position) {
    size_t found = 0;
    for (size_t i = 0; i < stationCatalog.stationCount(); ++i) {
        const auto* station = stationCatalog.stationAt(i);
        if (station != nullptr && station->folderId == folderId) {
            if (found++ == position) return station;
        }
    }
    return nullptr;
}

size_t stationCountInFolder(uint32_t folderId) {
    size_t count = 0;
    for (size_t i = 0; i < stationCatalog.stationCount(); ++i) {
        const auto* station = stationCatalog.stationAt(i);
        if (station != nullptr && station->folderId == folderId) ++count;
    }
    return count;
}

size_t folderPosition(uint32_t folderId) {
    for (size_t i = 0; i < stationCatalog.folderCount(); ++i) {
        const auto* folder = stationCatalog.folderAt(i);
        if (folder != nullptr && folder->id == folderId) return i;
    }
    return 0;
}

size_t stationPosition(uint32_t stationId, uint32_t folderId) {
    size_t position = 0;
    for (size_t i = 0; i < stationCatalog.stationCount(); ++i) {
        const auto* station = stationCatalog.stationAt(i);
        if (station == nullptr || station->folderId != folderId) continue;
        if (station->id == stationId) return position;
        ++position;
    }
    return 0;
}

String stationDisplayName(const InterRadioStations::Station* station) {
    if (station == nullptr) return "Нет станций";
    const String metadata =
        station->id == stationCatalog.currentStationId()
            ? currentStreamStationName
            : String();
    return InterRadioStations::displayName(*station, metadata);
}

void initializeCatalogPlayback() {
    if (!stationCatalog.ready()) return;
    const auto* saved = currentStation();
    if (saved != nullptr) return;
    const auto* first = stationInFolderAt(stationCatalog.currentFolderId(), 0);
    if (first != nullptr && !stationCatalog.setCurrentStation(first->id)) {
        logEvent("ERROR", "Could not persist initial playback station");
    }
}

uint32_t nextWiFiAttemptAt = 0;
uint32_t nextStreamAttemptAt = 0;
uint32_t nextDisplayUpdateAt = 0;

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

bool initializeFilesystem() {
    constexpr char PARTITION_LABEL[] = "spiffs";

    if (LittleFS.begin(false, "/littlefs", 10, PARTITION_LABEL)) {
        filesystemReady = true;
        logEvent("FS", String("LittleFS mounted; used ") +
                            String(LittleFS.usedBytes()) + "/" +
                            String(LittleFS.totalBytes()) + " bytes");
        return true;
    }

    logEvent("FS", "LittleFS mount failed; checking whether partition is blank");
    const esp_partition_t* partition = esp_partition_find_first(
        ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, PARTITION_LABEL);
    if (partition == nullptr) {
        logEvent("ERROR", "Filesystem partition 'spiffs' not found");
        return false;
    }

    // Formatting is allowed only for a completely erased partition. A failed
    // mount of a non-empty partition must never destroy potentially recoverable
    // language packs.
    uint8_t buffer[256];
    for (size_t offset = 0; offset < partition->size; offset += sizeof(buffer)) {
        const size_t chunkSize =
            (partition->size - offset) < sizeof(buffer)
                ? partition->size - offset
                : sizeof(buffer);
        if (esp_partition_read(partition, offset, buffer, chunkSize) != ESP_OK) {
            logEvent("ERROR", "Could not inspect filesystem partition");
            return false;
        }
        for (size_t i = 0; i < chunkSize; ++i) {
            if (buffer[i] != 0xFF) {
                logEvent("ERROR", "Non-empty partition is not LittleFS; leaving it untouched");
                return false;
            }
        }
    }

    logEvent("FS", "Blank partition detected; formatting it as LittleFS");
    if (!LittleFS.format()) {
        logEvent("ERROR", "LittleFS format failed");
        return false;
    }
    if (!LittleFS.begin(false, "/littlefs", 10, PARTITION_LABEL)) {
        logEvent("ERROR", "LittleFS mount failed after initialization");
        return false;
    }

    filesystemReady = true;
    logEvent("FS", String("LittleFS initialized; used ") +
                        String(LittleFS.usedBytes()) + "/" +
                        String(LittleFS.totalBytes()) + " bytes");
    return true;
}

// ESP32-audioI2S currently normalizes legacy metadata bytes as ISO-8859-1.
// Some Greek broadcasters send ISO-8859-7; their bytes then appear as
// Latin-1 characters (for example ÓÔÁ instead of ΣΤΑ). Detect that specific
// mojibake pattern and convert only when the result is convincingly Greek.
uint32_t readUtf8Codepoint(const char*& cursor, bool& valid) {
    const uint8_t first = static_cast<uint8_t>(*cursor++);
    if (first < 0x80) return first;
    uint8_t continuationCount = 0;
    uint32_t codepoint = 0;
    if ((first & 0xE0) == 0xC0) {
        continuationCount = 1;
        codepoint = first & 0x1F;
    } else if ((first & 0xF0) == 0xE0) {
        continuationCount = 2;
        codepoint = first & 0x0F;
    } else if ((first & 0xF8) == 0xF0) {
        continuationCount = 3;
        codepoint = first & 0x07;
    } else {
        valid = false;
        return 0;
    }
    for (uint8_t i = 0; i < continuationCount; ++i) {
        const uint8_t next = static_cast<uint8_t>(*cursor);
        if (next == 0 || (next & 0xC0) != 0x80) {
            valid = false;
            return 0;
        }
        ++cursor;
        codepoint = (codepoint << 6) | (next & 0x3F);
    }
    if ((continuationCount == 1 && codepoint < 0x80) ||
        (continuationCount == 2 && codepoint < 0x800) ||
        (continuationCount == 3 && codepoint < 0x10000) ||
        codepoint > 0x10FFFF ||
        (codepoint >= 0xD800 && codepoint <= 0xDFFF)) {
        valid = false;
    }
    return codepoint;
}

void appendUtf8(String& output, uint32_t codepoint) {
    if (codepoint < 0x80) {
        output += static_cast<char>(codepoint);
    } else if (codepoint < 0x800) {
        output += static_cast<char>(0xC0 | (codepoint >> 6));
        output += static_cast<char>(0x80 | (codepoint & 0x3F));
    } else {
        output += static_cast<char>(0xE0 | (codepoint >> 12));
        output += static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F));
        output += static_cast<char>(0x80 | (codepoint & 0x3F));
    }
}

String normalizeStreamTitleLineBreaks(const String& title) {
    String normalized;
    normalized.reserve(title.length() + 2);
    bool separatorPending = false;
    for (size_t i = 0; i < title.length(); ++i) {
        const char ch = title[i];
        if (ch == '\r' || ch == '\n') {
            if (normalized.length() > 0) separatorPending = true;
            continue;
        }
        if (separatorPending) {
            normalized += "- ";
            separatorPending = false;
        }
        normalized += ch;
    }
    normalized.trim();
    return normalized;
}

String normalizeGreekStreamTitle(const char* input) {
    if (input == nullptr || *input == '\0') return String();

    static constexpr uint16_t ISO_8859_7[96] = {
        0x00A0, 0x2018, 0x2019, 0x00A3, 0x20AC, 0x20AF, 0x00A6, 0x00A7,
        0x00A8, 0x00A9, 0x037A, 0x00AB, 0x00AC, 0x00AD, 0xFFFD, 0x2015,
        0x00B0, 0x00B1, 0x00B2, 0x00B3, 0x0384, 0x0385, 0x0386, 0x00B7,
        0x0388, 0x0389, 0x038A, 0x00BB, 0x038C, 0x00BD, 0x038E, 0x038F,
        0x0390, 0x0391, 0x0392, 0x0393, 0x0394, 0x0395, 0x0396, 0x0397,
        0x0398, 0x0399, 0x039A, 0x039B, 0x039C, 0x039D, 0x039E, 0x039F,
        0x03A0, 0x03A1, 0xFFFD, 0x03A3, 0x03A4, 0x03A5, 0x03A6, 0x03A7,
        0x03A8, 0x03A9, 0x03AA, 0x03AB, 0x03AC, 0x03AD, 0x03AE, 0x03AF,
        0x03B0, 0x03B1, 0x03B2, 0x03B3, 0x03B4, 0x03B5, 0x03B6, 0x03B7,
        0x03B8, 0x03B9, 0x03BA, 0x03BB, 0x03BC, 0x03BD, 0x03BE, 0x03BF,
        0x03C0, 0x03C1, 0x03C2, 0x03C3, 0x03C4, 0x03C5, 0x03C6, 0x03C7,
        0x03C8, 0x03C9, 0x03CA, 0x03CB, 0x03CC, 0x03CD, 0x03CE, 0xFFFD
    };

    String converted;
    uint16_t legacyByteCount = 0;
    uint16_t greekLetterCount = 0;
    const char* cursor = input;
    bool validUtf8 = true;
    while (*cursor != '\0') {
        const uint32_t cp = readUtf8Codepoint(cursor, validUtf8);
        if (!validUtf8 || cp > 0xFF) return String(input);
        uint32_t mapped = cp;
        if (cp >= 0xA0) {
            ++legacyByteCount;
            mapped = ISO_8859_7[cp - 0xA0];
            if (mapped >= 0x0391 && mapped <= 0x03C9) ++greekLetterCount;
            else if (mapped >= 0x0386 && mapped <= 0x038F) ++greekLetterCount;
        }
        if (mapped == 0xFFFD) return String(input);
        appendUtf8(converted, mapped);
    }

    // Avoid changing ordinary Western European metadata by mistake.
    if (greekLetterCount < 3 ||
        greekLetterCount * 100U < legacyByteCount * 55U) {
        return String(input);
    }
    return converted;
}

void onAudioInfo(Audio::msg_t message) {
    const char* category = message.s != nullptr ? message.s : "audio";
    const char* detail = message.msg != nullptr ? message.msg : "";
    if (strcmp(category, "streamtitle") == 0) {
        currentStreamTitle = normalizeStreamTitleLineBreaks(
            normalizeGreekStreamTitle(detail));
        detail = currentStreamTitle.c_str();
    } else if (strcmp(category, "station_name") == 0) {
        currentStreamStationName = detail;
    } else if (strcmp(category, "info") == 0 &&
               strcmp(detail, "stream ready") == 0) {
        radioStreamReady = true;
    }
    logEvent(category, detail);
}

uint8_t readBatteryPercent() {
    // Read a fresh ADC-derived percentage once per second, then average the
    // latest five measurements. All callers receive the same smoothed value.
    static uint8_t samples[5] = {};
    static uint8_t sampleCount = 0;
    static uint8_t nextSample = 0;
    static uint32_t lastSampleAt = 0;
    static uint8_t smoothedPercent = 0;
    const uint32_t now = millis();

    if (sampleCount == 0 || static_cast<uint32_t>(now - lastSampleAt) >= 1000) {
        // GPIO7 measures half of the cell voltage through the 1:1 divider.
        uint32_t pinMillivolts = 0;
        constexpr uint8_t ADC_SAMPLE_COUNT = 8;
        for (uint8_t i = 0; i < ADC_SAMPLE_COUNT; ++i) {
            pinMillivolts += analogReadMilliVolts(BATTERY_ADC_PIN);
            delayMicroseconds(250);
        }
        const uint32_t batteryMv =
            (pinMillivolts / ADC_SAMPLE_COUNT) * BATTERY_DIVIDER_MULTIPLIER;

        // Approximate resting-voltage curve for a single Li-ion 18650 cell.
        static const uint16_t voltageMv[] = {
            3000, 3200, 3300, 3400, 3500, 3600,
            3700, 3800, 3900, 4000, 4100, 4200
        };
        static const uint8_t chargePercent[] = {
            0, 3, 8, 15, 25, 40, 55, 70, 82, 90, 96, 100
        };
        uint8_t measuredPercent = 0;
        if (batteryMv >= voltageMv[11]) {
            measuredPercent = 100;
        } else if (batteryMv > voltageMv[0]) {
            for (uint8_t i = 1; i < 12; ++i) {
                if (batteryMv <= voltageMv[i]) {
                    const uint32_t span = voltageMv[i] - voltageMv[i - 1];
                    const uint32_t offset = batteryMv - voltageMv[i - 1];
                    const uint32_t percentSpan =
                        chargePercent[i] - chargePercent[i - 1];
                    measuredPercent = static_cast<uint8_t>(
                        chargePercent[i - 1] +
                        (percentSpan * offset + span / 2) / span);
                    break;
                }
            }
        }

        samples[nextSample] = measuredPercent;
        nextSample = static_cast<uint8_t>((nextSample + 1) % 5);
        if (sampleCount < 5) ++sampleCount;
        lastSampleAt = now;

        uint16_t total = 0;
        for (uint8_t i = 0; i < sampleCount; ++i) total += samples[i];
        smoothedPercent = static_cast<uint8_t>(
            (total + sampleCount / 2) / sampleCount);
    }
    return smoothedPercent;
}

bool validTimezone(const String& value) {
    if (value.length() == 0 || value.length() > 48) return false;
    for (size_t i = 0; i < value.length(); ++i) {
        const char ch = value[i];
        const bool allowed =
            (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') ||
            (ch >= '0' && ch <= '9') || ch == '+' || ch == '-' ||
            ch == ',' || ch == '.' || ch == '/' || ch == '<' ||
            ch == '>' || ch == ':';
        if (!allowed) return false;
    }
    return true;
}

void applyTimezone(bool synchronize) {
    setenv("TZ", timezoneSetting.c_str(), 1);
    tzset();
    if (synchronize && WiFi.status() == WL_CONNECTED) {
        configTzTime(timezoneSetting.c_str(),
                     "pool.ntp.org", "time.nist.gov", "time.google.com");
        logEvent("TIME", String("NTP synchronization requested; TZ=") +
                             timezoneSetting);
    }
}

String currentClockText() {
    struct tm localTime;
    if (!getLocalTime(&localTime, 10)) return "--:--";
    char buffer[6];
    snprintf(buffer, sizeof(buffer), "%02d:%02d",
             localTime.tm_hour, localTime.tm_min);
    return String(buffer);
}

String jsonEscape(const String& value) {
    String escaped;
    escaped.reserve(value.length() + 8);

    for (size_t i = 0; i < value.length(); ++i) {
        const char ch = value[i];
        switch (ch) {
            case '"': escaped += "\\\""; break;
            case '\\': escaped += "\\\\"; break;
            case '\b': escaped += "\\b"; break;
            case '\f': escaped += "\\f"; break;
            case '\n': escaped += "\\n"; break;
            case '\r': escaped += "\\r"; break;
            case '\t': escaped += "\\t"; break;
            default:
                if (static_cast<uint8_t>(ch) < 0x20) {
                    char buffer[7];
                    snprintf(buffer, sizeof(buffer), "\\u%04x",
                             static_cast<unsigned int>(
                                 static_cast<uint8_t>(ch)));
                    escaped += buffer;
                } else {
                    escaped += ch;
                }
                break;
        }
    }
    return escaped;
}

void sendJson(int statusCode, const String& body) {
    webServer.sendHeader("Cache-Control", "no-store");
    webServer.send(statusCode, "application/json; charset=utf-8", body);
}

void sendJsonError(int statusCode, const String& message) {
    sendJson(statusCode, String("{\"error\":\"") + jsonEscape(message) +
                             "\"}");
}

bool containsControlCharacters(const String& value) {
    for (size_t i = 0; i < value.length(); ++i) {
        const uint8_t ch = static_cast<uint8_t>(value[i]);
        if (ch < 0x20 || ch == 0x7f) {
            return true;
        }
    }
    return false;
}

void startSetupAccessPoint() {
    if (setupAPActive) {
        return;
    }

    const uint32_t chipSuffix =
        static_cast<uint32_t>(ESP.getEfuseMac() >> 24) & 0xFFFF;
    char ssidBuffer[24];
    snprintf(ssidBuffer, sizeof(ssidBuffer), "InterRadio-%04X",
             static_cast<unsigned int>(chipSuffix));
    setupSSID = ssidBuffer;

    const uint64_t randomValue = esp_random();
    const uint64_t numericPassword =
        1000000000ULL + (randomValue % 9000000000ULL);
    char passwordBuffer[11];
    snprintf(passwordBuffer, sizeof(passwordBuffer), "%010llu",
             static_cast<unsigned long long>(numericPassword));
    setupPassword = passwordBuffer;

    WiFi.mode(WIFI_AP_STA);
    WiFi.setSleep(false);

    if (!WiFi.softAP(setupSSID.c_str(), setupPassword.c_str())) {
        lastWiFiError = "Не удалось запустить точку доступа настройки.";
        Serial.println("[WiFi] ERROR: setup AP could not be started");
        nextWiFiAttemptAt = millis() + WIFI_RETRY_INTERVAL_MS;
        return;
    }

    setupAPActive = true;
    dnsStarted = dnsServer.start(53, "*", WiFi.softAPIP());
    logEvent("WIFI", String("Setup AP started: ") + setupSSID);

    Serial.println("[WiFi] Setup access point is ready");
    Serial.printf("[WiFi] AP SSID: %s\n", setupSSID.c_str());
    Serial.printf("[WiFi] AP password: %s\n", setupPassword.c_str());
    Serial.printf("[WiFi] Open http://%s/\n",
                  WiFi.softAPIP().toString().c_str());
}

void beginStationConnection(const String& ssid, const String& password) {
    WiFi.mode(setupAPActive ? WIFI_AP_STA : WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.setSleep(false);
    WiFi.persistent(false);

    WiFi.disconnect(false, false);
    WiFi.begin(ssid.c_str(), password.c_str());
    nextWiFiAttemptAt = millis() + WIFI_CONNECT_TIMEOUT_MS;
    logEvent("WIFI", String("Connecting to network: ") + ssid);

    Serial.printf("[WiFi] Connecting to network '%s'\n", ssid.c_str());
}

void handleRoot() {
    webServer.sendHeader("Cache-Control", "no-store");
    webServer.send_P(200, "text/html; charset=utf-8", WEB_UI_HTML);
}

void handleStatus() {
    const bool connected = WiFi.status() == WL_CONNECTED;
    const String ssid = connected ? WiFi.SSID() : "";
    const String ip = connected ? WiFi.localIP().toString() : "";

    String json;
    json.reserve(320);
    json = "{";
    json += "\"connected\":";
    json += connected ? "true" : "false";
    json += ",\"connecting\":";
    json += (pendingWiFiCredentials ||
             (!connected && !setupAPActive && savedSSID.length() > 0))
                ? "true"
                : "false";
    json += ",\"ssid\":\"" + jsonEscape(ssid) + "\"";
    json += ",\"ip\":\"" + jsonEscape(ip) + "\"";
    json += ",\"rssi\":" + String(connected ? WiFi.RSSI() : 0);
    json += ",\"batteryPercent\":" + String(readBatteryPercent());
    json += ",\"timezone\":\"" + jsonEscape(timezoneSetting) + "\"";
    json += ",\"apActive\":";
    json += setupAPActive ? "true" : "false";
    json += ",\"apSsid\":\"" + jsonEscape(setupSSID) + "\"";
    json += ",\"apIp\":\"" +
            (setupAPActive ? WiFi.softAPIP().toString() : String("")) + "\"";
    json += ",\"volume\":" + String(static_cast<unsigned int>(currentVolume));
    json += ",\"streamReady\":";
    json += radioStreamReady ? "true" : "false";
    json += ",\"streamTitle\":\"" + jsonEscape(currentStreamTitle) + "\"";
    json += ",\"equalizer\":{\"bass\":" + String(static_cast<int>(equalizerBass)) +
            ",\"mid\":" + String(static_cast<int>(equalizerMid)) +
            ",\"treble\":" + String(static_cast<int>(equalizerTreble)) + "}";
    json += ",\"station\":\"" + jsonEscape(stationDisplayName(currentStation())) + "\"";
    json += ",\"currentFolderId\":" + String(stationCatalog.currentFolderId());
    json += ",\"currentStationId\":" + String(stationCatalog.currentStationId());
    json += ",\"stationSelection\":";
    json += encoderMode != EncoderMode::Playback ? "true" : "false";
    json += ",\"folderSelection\":";
    json += encoderMode == EncoderMode::Folders ? "true" : "false";
    json += ",\"radioRequested\":";
    json += streamRequested ? "true" : "false";
    json += ",\"error\":\"" + jsonEscape(lastWiFiError) + "\"";
    json += "}";
    sendJson(200, json);
}


bool parseCatalogId(const String& value, uint32_t& result) {
    if (value.length() == 0) return false;
    uint64_t parsed = 0;
    for (size_t i = 0; i < value.length(); ++i) {
        if (value[i] < '0' || value[i] > '9') return false;
        parsed = parsed * 10 + static_cast<unsigned int>(value[i] - '0');
        if (parsed > 0xFFFFFFFFULL) return false;
    }
    if (parsed == 0) return false;
    result = static_cast<uint32_t>(parsed);
    return true;
}

bool validCatalogText(const String& value, size_t maxLength,
                      bool allowEmpty = false) {
    return (allowEmpty || value.length() > 0) &&
           value.length() <= maxLength &&
           !containsControlCharacters(value);
}

void sendStationCatalog() {
    JsonDocument document;
    document["currentFolderId"] = stationCatalog.currentFolderId();
    document["currentStationId"] = stationCatalog.currentStationId();
    JsonArray folders = document["folders"].to<JsonArray>();
    for (size_t i = 0; i < stationCatalog.folderCount(); ++i) {
        const InterRadioStations::Folder* folder = stationCatalog.folderAt(i);
        JsonObject item = folders.add<JsonObject>();
        item["id"] = folder->id;
        item["name"] = folder->name;
        size_t count = 0;
        for (size_t j = 0; j < stationCatalog.stationCount(); ++j) {
            const InterRadioStations::Station* station = stationCatalog.stationAt(j);
            if (station->folderId == folder->id) ++count;
        }
        item["stationCount"] = count;
    }
    JsonArray stations = document["stations"].to<JsonArray>();
    for (size_t i = 0; i < stationCatalog.stationCount(); ++i) {
        const InterRadioStations::Station* station = stationCatalog.stationAt(i);
        JsonObject item = stations.add<JsonObject>();
        item["id"] = station->id;
        item["folderId"] = station->folderId;
        item["name"] = station->name;
        item["url"] = station->url;
    }
    String response;
    response.reserve(4096);
    serializeJson(document, response);
    sendJson(200, response);
}


void handleStationCatalogExport() {
    if (!filesystemReady || !stationCatalog.ready() ||
        !LittleFS.exists(InterRadioStations::CATALOG_PATH)) {
        sendJsonError(503, "Каталог радиостанций недоступен.");
        return;
    }
    File file = LittleFS.open(InterRadioStations::CATALOG_PATH, "r");
    if (!file) {
        sendJsonError(500, "Не удалось открыть файл каталога.");
        return;
    }
    webServer.sendHeader("Content-Disposition",
                         "attachment; filename=stations.json");
    webServer.sendHeader("Cache-Control", "no-store");
    webServer.streamFile(file, "application/json; charset=utf-8");
    file.close();
}

void handleStationCatalogImportStream() {
    HTTPUpload& upload = webServer.upload();
    if (upload.status == UPLOAD_FILE_START) {
        catalogUploadAccepted = false;
        catalogUploadError = "";
        catalogUploadBytes = 0;
        if (!filesystemReady || !stationCatalog.ready()) {
            catalogUploadError = "Каталог радиостанций недоступен.";
            return;
        }
        LittleFS.remove(CATALOG_IMPORT_PATH);
        catalogUploadFile = LittleFS.open(CATALOG_IMPORT_PATH, "w");
        if (!catalogUploadFile) {
            catalogUploadError = "Не удалось создать временный файл импорта.";
            return;
        }
        return;
    }

    if (upload.status == UPLOAD_FILE_WRITE) {
        if (catalogUploadError.length() > 0) return;
        if (catalogUploadBytes + upload.currentSize > MAX_CATALOG_UPLOAD_BYTES) {
            catalogUploadError = "Файл каталога слишком большой (максимум 96 КБ).";
            catalogUploadFile.close();
            LittleFS.remove(CATALOG_IMPORT_PATH);
            return;
        }
        const size_t written =
            catalogUploadFile.write(upload.buf, upload.currentSize);
        if (written != upload.currentSize) {
            catalogUploadError = "Ошибка записи временного файла каталога.";
            catalogUploadFile.close();
            LittleFS.remove(CATALOG_IMPORT_PATH);
            return;
        }
        catalogUploadBytes += written;
        return;
    }

    if (upload.status == UPLOAD_FILE_END) {
        if (catalogUploadError.length() > 0) return;
        catalogUploadFile.flush();
        catalogUploadFile.close();

        const uint32_t previousStationId = stationCatalog.currentStationId();
        String previousStationUrl;
        const auto* previousStation = stationCatalog.findStation(previousStationId);
        if (previousStation != nullptr) previousStationUrl = previousStation->url;

        if (!stationCatalog.importFromFile(LittleFS, CATALOG_IMPORT_PATH)) {
            catalogUploadError =
                "Файл отклонён: JSON повреждён, версия схемы или данные каталога недопустимы. Текущий каталог не изменён.";
            LittleFS.remove(CATALOG_IMPORT_PATH);
            logEvent("WARN", "Station catalog import rejected");
            return;
        }
        LittleFS.remove(CATALOG_IMPORT_PATH);

        // Keep the currently playing station if its stable ID still exists.
        const auto* retainedStation = stationCatalog.findStation(previousStationId);
        if (previousStationId != 0 && retainedStation != nullptr) {
            stationCatalog.setCurrentStation(previousStationId);
        } else {
            initializeCatalogPlayback();
        }

        const auto* selectedStation = stationCatalog.findStation(
            stationCatalog.currentStationId());
        const bool playbackChanged =
            selectedStation == nullptr ||
            selectedStation->id != previousStationId ||
            selectedStation->url != previousStationUrl;
        if (playbackChanged) {
            if (audioEngine != nullptr && streamRequested) audioEngine->stopSong();
            streamRequested = false;
            radioStreamReady = false;
            currentStreamTitle = "";
            currentStreamStationName = "";
            digitalWrite(AMPLIFIER_ENABLE_PIN, LOW);
            nextStreamAttemptAt = millis();
        }

        if (encoderMode == EncoderMode::Stations) {
            const auto* first = stationInFolderAt(
                stationCatalog.currentFolderId(), 0);
            previewStationId = first != nullptr ? first->id : 0;
            catalogMenuDirty = true;
        } else if (encoderMode == EncoderMode::Folders) {
            previewFolderId = stationCatalog.currentFolderId();
            catalogMenuDirty = true;
        }

        catalogUploadAccepted = true;
        logEvent("CATALOG", String("Imported ") +
                 String(stationCatalog.folderCount()) + " folders and " +
                 String(stationCatalog.stationCount()) + " stations");
        return;
    }

    if (upload.status == UPLOAD_FILE_ABORTED) {
        catalogUploadFile.close();
        LittleFS.remove(CATALOG_IMPORT_PATH);
        catalogUploadAccepted = false;
        catalogUploadError = "Загрузка файла каталога прервана.";
        logEvent("WARN", "Station catalog upload aborted");
    }
}

void handleStationCatalogImportComplete() {
    if (!catalogUploadAccepted) {
        const String reason = catalogUploadError.length() > 0
                                  ? catalogUploadError
                                  : String("Не удалось импортировать каталог.");
        sendJsonError(400, reason);
        return;
    }
    catalogUploadAccepted = false;
    sendStationCatalog();
}

void handleStationCatalog() {
    if (!filesystemReady || !stationCatalog.ready()) {
        sendJsonError(503, "Каталог радиостанций недоступен: LittleFS не готов.");
        return;
    }
    sendStationCatalog();
}

void handleStationCatalogAction() {
    if (!filesystemReady || !stationCatalog.ready()) {
        sendJsonError(503, "Каталог радиостанций недоступен: LittleFS не готов.");
        return;
    }
    if (!webServer.hasArg("action")) {
        sendJsonError(400, "Не указано действие с каталогом.");
        return;
    }

    const String action = webServer.arg("action");
    const uint32_t playbackStationId = stationCatalog.currentStationId();
    uint32_t id = 0, folderId = 0, targetFolderId = 0, createdId = 0;
    bool ok = false;

    if (action == "addFolder") {
        const String name = webServer.arg("name");
        if (!validCatalogText(name, 48) || name.length() == 0) {
            sendJsonError(400, "Название папки обязательно (до 48 символов).");
            return;
        }
        ok = stationCatalog.addFolder(name, createdId);
    } else if (action == "renameFolder") {
        if (!parseCatalogId(webServer.arg("id"), id) ||
            !validCatalogText(webServer.arg("name"), 48)) {
            sendJsonError(400, "Проверьте идентификатор и название папки.");
            return;
        }
        ok = stationCatalog.renameFolder(id, webServer.arg("name"));
    } else if (action == "deleteFolder") {
        if (!parseCatalogId(webServer.arg("id"), id)) {
            sendJsonError(400, "Неверный идентификатор папки.");
            return;
        }
        const String disposition = webServer.arg("disposition");
        if (disposition == "move" &&
            !parseCatalogId(webServer.arg("targetFolderId"), targetFolderId)) {
            sendJsonError(400, "Выберите папку для переноса станций.");
            return;
        }
        const String newName = webServer.arg("newFolderName");
        if (disposition == "new" && !validCatalogText(newName, 48)) {
            sendJsonError(400, "Укажите название новой папки.");
            return;
        }
        ok = stationCatalog.deleteFolder(id, disposition,
                                         targetFolderId, newName);
    } else if (action == "addStation") {
        if (!parseCatalogId(webServer.arg("folderId"), folderId)) {
            sendJsonError(400, "Выберите папку для станции.");
            return;
        }
        const String name = webServer.arg("name");
        const String url = webServer.arg("url");
        if (!validCatalogText(name, 96, true) ||
            !validCatalogText(url, 512) || url.length() == 0 ||
            !(url.startsWith("http://") || url.startsWith("https://"))) {
            sendJsonError(400, "Укажите корректный HTTP/HTTPS URL; название можно оставить пустым.");
            return;
        }
        ok = stationCatalog.addStation(folderId, name, url, createdId);
    } else if (action == "updateStation") {
        if (!parseCatalogId(webServer.arg("id"), id)) {
            sendJsonError(400, "Неверный идентификатор станции.");
            return;
        }
        const String name = webServer.arg("name");
        const String url = webServer.arg("url");
        if (!validCatalogText(name, 96, true) ||
            !validCatalogText(url, 512) || url.length() == 0 ||
            !(url.startsWith("http://") || url.startsWith("https://"))) {
            sendJsonError(400, "Укажите корректный HTTP/HTTPS URL; название можно оставить пустым.");
            return;
        }
        ok = stationCatalog.updateStation(id, name, url);
    } else if (action == "playStation") {
        if (!parseCatalogId(webServer.arg("id"), id)) {
            sendJsonError(400, "Неверный идентификатор станции.");
            return;
        }
        ok = stationCatalog.setCurrentStation(id);
    } else if (action == "deleteStation") {
        if (!parseCatalogId(webServer.arg("id"), id)) {
            sendJsonError(400, "Неверный идентификатор станции.");
            return;
        }
        ok = stationCatalog.deleteStation(id);
    } else if (action == "moveStation") {
        if (!parseCatalogId(webServer.arg("id"), id) ||
            !parseCatalogId(webServer.arg("folderId"), folderId)) {
            sendJsonError(400, "Выберите станцию и папку назначения.");
            return;
        }
        ok = stationCatalog.moveStation(id, folderId);
    } else if (action == "reorderStation" || action == "reorderFolder") {
        if (!parseCatalogId(webServer.arg("id"), id) ||
            (webServer.arg("direction") != "up" &&
             webServer.arg("direction") != "down")) {
            sendJsonError(400, "Неверные параметры сортировки.");
            return;
        }
        const int direction = webServer.arg("direction") == "up" ? -1 : 1;
        ok = action == "reorderStation"
                 ? stationCatalog.reorderStation(id, direction)
                 : stationCatalog.reorderFolder(id, direction);
    } else {
        sendJsonError(400, "Неизвестное действие с каталогом.");
        return;
    }

    if (!ok) {
        sendJsonError(409, "Операция не выполнена. Проверьте ограничения каталога и повторите попытку.");
        return;
    }
    if (createdId != 0) {
        logEvent("CATALOG", String("Created catalog item, id=") + createdId);
    } else {
        logEvent("CATALOG", String("Catalog action: ") + action);
    }

    // Keep the live stream consistent with edits made through the web UI.
    const bool playingStationRemoved =
        playbackStationId != 0 &&
        stationCatalog.findStation(playbackStationId) == nullptr;
    const bool playingStationEdited =
        action == "updateStation" && id == playbackStationId;
    const bool playbackStationSelected = action == "playStation";
    if (playbackStationSelected) {
        encoderMode = EncoderMode::Playback;
        catalogMenuDirty = false;
        stationSelectionDeadline = 0;
        previewStationId = id;
        const auto* selected = stationCatalog.findStation(id);
        previewFolderId = selected != nullptr ? selected->folderId
                                              : stationCatalog.currentFolderId();
    }
    const bool playbackStationChanged =
        playbackStationSelected && id != playbackStationId;
    if (playingStationRemoved || playingStationEdited || playbackStationChanged) {
        if (audioEngine != nullptr && streamRequested) audioEngine->stopSong();
        streamRequested = false;
        radioStreamReady = false;
        currentStreamTitle = "";
        currentStreamStationName = "";
        digitalWrite(AMPLIFIER_ENABLE_PIN, LOW);
        if (playingStationRemoved) {
            const auto* replacement =
                stationInFolderAt(stationCatalog.currentFolderId(), 0);
            if (replacement != nullptr) {
                stationCatalog.setCurrentStation(replacement->id);
            }
        }
        nextStreamAttemptAt = millis();
    }
    if (encoderMode == EncoderMode::Stations) {
        const auto* preview = previewStation();
        if (preview == nullptr ||
            preview->folderId != stationCatalog.currentFolderId()) {
            const auto* first =
                stationInFolderAt(stationCatalog.currentFolderId(), 0);
            previewStationId = first != nullptr ? first->id : 0;
        }
        catalogMenuDirty = true;
    } else if (encoderMode == EncoderMode::Folders) {
        if (previewFolder() == nullptr) {
            previewFolderId = stationCatalog.currentFolderId();
        }
        catalogMenuDirty = true;
    }
    sendStationCatalog();
}

void handleDiagnosticLog() {
    String json;
    json.reserve(4096);
    json = "{\"filesystemReady\":";
    json += filesystemReady ? "true" : "false";
    json += ",\"entries\":[";
    for (size_t i = 0; i < diagnosticLogCount; ++i) {
        if (i > 0) json += ",";
        const size_t slot =
            (diagnosticLogStart + i) % DIAGNOSTIC_LOG_CAPACITY;
        json += "\"" + jsonEscape(diagnosticLog[slot]) + "\"";
    }
    json += "]}";
    sendJson(200, json);
}

void handleNetworkScan() {
    if (WiFi.status() == WL_CONNECTED) {
        sendJsonError(409,
                      "Поиск сетей временно отключён во время воспроизведения, "
                      "чтобы не прерывать интернет-поток. Введите SSID вручную.");
        return;
    }

    if (webServer.hasArg("refresh")) {
        WiFi.scanDelete();
        WiFi.scanNetworks(true, true);
    }

    const int16_t scanState = WiFi.scanComplete();
    if (scanState == WIFI_SCAN_RUNNING) {
        sendJson(200, "{\"scanning\":true,\"networks\":[]}");
        return;
    }
    if (scanState == WIFI_SCAN_FAILED) {
        sendJson(200, "{\"scanning\":false,\"networks\":[]}");
        return;
    }

    String json = "{\"scanning\":false,\"networks\":[";
    for (int16_t i = 0; i < scanState; ++i) {
        if (i > 0) {
            json += ",";
        }
        const String networkSSID = WiFi.SSID(i);
        const bool secured = WiFi.encryptionType(i) != WIFI_AUTH_OPEN;
        json += "{\"ssid\":\"" + jsonEscape(networkSSID) + "\"";
        json += ",\"rssi\":" + String(WiFi.RSSI(i));
        json += ",\"secure\":";
        json += secured ? "true" : "false";
        json += "}";
    }
    json += "]}";
    WiFi.scanDelete();
    sendJson(200, json);
}

void handleWiFiConnect() {
    if (!webServer.hasArg("ssid") || !webServer.hasArg("password")) {
        sendJsonError(400, "Не переданы имя сети или пароль.");
        return;
    }

    const String requestedSSID = webServer.arg("ssid");
    const String requestedPassword = webServer.arg("password");

    if (requestedSSID.length() == 0 || requestedSSID.length() > 32 ||
        containsControlCharacters(requestedSSID)) {
        sendJsonError(400, "Имя сети должно содержать от 1 до 32 символов.");
        return;
    }
    if (requestedPassword.length() > 63 ||
        (!requestedPassword.length() == 0 && requestedPassword.length() < 8)) {
        sendJsonError(400,
                      "Пароль должен быть пустым для открытой сети или "
                      "содержать от 8 до 63 символов.");
        return;
    }

    pendingSSID = requestedSSID;
    pendingPassword = requestedPassword;
    pendingWiFiCredentials = true;
    lastWiFiError = "";
    beginStationConnection(pendingSSID, pendingPassword);

    sendJson(202, "{\"accepted\":true}");
}

void handleTimezoneUpdate() {
    if (!webServer.hasArg("timezone")) {
        sendJsonError(400, "Не задан часовой пояс.");
        return;
    }
    const String requested = webServer.arg("timezone");
    if (!validTimezone(requested)) {
        sendJsonError(400,
                      "Неверный формат часового пояса. Используйте POSIX TZ, "
                      "например EST5EDT,M3.2.0/2,M11.1.0/2.");
        return;
    }
    timezoneSetting = requested;
    preferences.putString("timezone", timezoneSetting);
    applyTimezone(true);
    logEvent("TIME", String("Timezone updated from web interface: ") +
                         timezoneSetting);
    sendJson(200, String("{\"timezone\":\"") +
                      jsonEscape(timezoneSetting) + "\"}");
}

void handleVolume() {
    if (audioEngine == nullptr || !webServer.hasArg("value")) {
        sendJsonError(400, "Не удалось изменить громкость.");
        return;
    }

    const String value = webServer.arg("value");
    if (value.length() == 0) {
        sendJsonError(400, "Не задано значение громкости.");
        return;
    }
    for (size_t i = 0; i < value.length(); ++i) {
        if (value[i] < '0' || value[i] > '9') {
            sendJsonError(400, "Громкость должна быть числом от 0 до 25.");
            return;
        }
    }

    const int requestedVolume = value.toInt();
    if (requestedVolume < 0 || requestedVolume > WEB_VOLUME_MAX) {
        sendJsonError(400, "Громкость должна быть числом от 0 до 25.");
        return;
    }

    currentVolume = static_cast<uint8_t>(requestedVolume);
    audioEngine->setVolume(currentVolume);
    // Persist only the final slider value, never every live movement update.
    if (webServer.hasArg("save") && webServer.arg("save") == "1") {
        preferences.putUChar("volume25", currentVolume);
        volumeNeedsSave = false;
    }
    sendJson(200, String("{\"volume\":") +
                     String(static_cast<unsigned int>(currentVolume)) + "}");
}

void handleEqualizer() {
    if (audioEngine == nullptr ||
        !webServer.hasArg("bass") || !webServer.hasArg("mid") ||
        !webServer.hasArg("treble")) {
        sendJsonError(400, "Не заданы все три полосы эквалайзера.");
        return;
    }

    auto parseGain = [](const String& value, int& result) -> bool {
        if (value.length() == 0) return false;
        size_t start = (value[0] == '-' || value[0] == '+') ? 1 : 0;
        if (start == value.length()) return false;
        for (size_t i = start; i < value.length(); ++i) {
            if (value[i] < '0' || value[i] > '9') return false;
        }
        result = value.toInt();
        return result >= -12 && result <= 12;
    };

    int bass = 0, mid = 0, treble = 0;
    if (!parseGain(webServer.arg("bass"), bass) ||
        !parseGain(webServer.arg("mid"), mid) ||
        !parseGain(webServer.arg("treble"), treble)) {
        sendJsonError(400, "Уровень каждой полосы должен быть от -12 до +12 дБ.");
        return;
    }

    equalizerBass = static_cast<int8_t>(bass);
    equalizerMid = static_cast<int8_t>(mid);
    equalizerTreble = static_cast<int8_t>(treble);
    audioEngine->setTone(static_cast<float>(equalizerBass),
                         static_cast<float>(equalizerMid),
                         static_cast<float>(equalizerTreble));
    if (webServer.hasArg("save") && webServer.arg("save") == "1") {
        preferences.putInt("eqBass", bass);
        preferences.putInt("eqMid", mid);
        preferences.putInt("eqTreble", treble);
    }
    sendJson(200, String("{\"bass\":") + String(bass) +
                      ",\"mid\":" + String(mid) +
                      ",\"treble\":" + String(treble) + "}");
}

void handleFirmwareUploadStream() {
    HTTPUpload& upload = webServer.upload();

    if (upload.status == UPLOAD_FILE_START) {
        firmwareUploadActive = false;
        firmwareUploadSucceeded = false;
        firmwareUploadBytesReceived = 0;
        firmwareUploadError = "";

        String filename = upload.filename;
        filename.toLowerCase();
        if (!filename.endsWith(".bin")) {
            firmwareUploadError = "Выберите бинарный файл прошивки с расширением .bin.";
            logEvent("ERROR", "OTA rejected: filename is not .bin");
            Serial.println("[OTA] Rejected upload: filename is not .bin");
            return;
        }

        if (audioEngine != nullptr && streamRequested) {
            audioEngine->stopSong();
            streamRequested = false;
            radioStreamReady = false;
            currentStreamTitle = "";
            digitalWrite(AMPLIFIER_ENABLE_PIN, LOW);
        }

        if (!Update.begin(UPDATE_SIZE_UNKNOWN, U_FLASH)) {
            firmwareUploadError = String("Не удалось начать обновление: ") +
                                  Update.errorString();
            logEvent("ERROR", String("OTA begin failed: ") + Update.errorString());
            Serial.printf("[OTA] Begin failed: %s\n", Update.errorString());
            return;
        }

        firmwareUploadActive = true;
        logEvent("OTA", String("Firmware upload started: ") + upload.filename);
        Serial.printf("[OTA] Receiving firmware: %s\n", upload.filename.c_str());
        return;
    }

    if (upload.status == UPLOAD_FILE_WRITE) {
        if (!firmwareUploadActive || firmwareUploadError.length() > 0) {
            return;
        }

        const size_t written = Update.write(upload.buf, upload.currentSize);
        if (written != upload.currentSize) {
            firmwareUploadError = String("Ошибка записи прошивки: ") +
                                  Update.errorString();
            logEvent("ERROR", String("OTA write failed: ") + Update.errorString());
            Serial.printf("[OTA] Write failed: %s\n", Update.errorString());
        } else {
            firmwareUploadBytesReceived += written;
        }
        return;
    }

    if (upload.status == UPLOAD_FILE_END) {
        if (firmwareUploadActive && firmwareUploadError.length() == 0) {
            if (upload.totalSize == 0 ||
                firmwareUploadBytesReceived != upload.totalSize) {
                firmwareUploadError =
                    "Размер принятого файла не совпадает с объёмом полученных данных.";
                logEvent("ERROR", String("OTA upload size mismatch; received ") +
                                     String(firmwareUploadBytesReceived) +
                                     ", expected " + String(upload.totalSize));
                Serial.printf(
                    "[OTA] Upload size mismatch: received=%lu, expected=%lu\n",
                    static_cast<unsigned long>(firmwareUploadBytesReceived),
                    static_cast<unsigned long>(upload.totalSize));
                Update.abort();
            } else {
                // Update.progress() excludes its buffered final block until end(true).
                // Compare HTTP bytes received above; end(true) flushes and finalizes OTA.
                const size_t bytesReceived = firmwareUploadBytesReceived;
                const bool finalized = Update.end(true);
                if (finalized) {
                    firmwareUploadSucceeded = true;
                    logEvent("OTA", String("Firmware image validated; bytes received: ") + String(bytesReceived));
                    Serial.printf("[OTA] Firmware accepted: %lu bytes\n",
                                  static_cast<unsigned long>(bytesReceived));
                } else {
                    const int updateError = Update.getError();
                    firmwareUploadError =
                        String("Образ не прошёл проверку: ") + Update.errorString();
                    logEvent("ERROR", String("OTA finalization failed: ") + Update.errorString());
                    logEvent("ERROR", String("OTA finalization failed: ") + Update.errorString());
                    Serial.printf(
                        "[OTA] Finalization failed: error=%d (%s), received=%lu\n",
                        updateError, Update.errorString(),
                        static_cast<unsigned long>(bytesReceived));
                }
            }
        } else if (firmwareUploadActive) {
            Update.abort();
        }
        firmwareUploadActive = false;
        return;
    }

    if (upload.status == UPLOAD_FILE_ABORTED) {
        if (firmwareUploadActive) {
            Update.abort();
        }
        firmwareUploadActive = false;
        firmwareUploadSucceeded = false;
        firmwareUploadError = "Загрузка файла была прервана.";
        logEvent("WARN", "OTA upload aborted");
        Serial.println("[OTA] Upload aborted");
    }
}

void handleFirmwareUploadComplete() {
    if (!firmwareUploadSucceeded) {
        const String reason = firmwareUploadError.length() > 0
                                  ? firmwareUploadError
                                  : String("Не удалось обновить прошивку.");
        sendJsonError(400, reason);
        firmwareUploadActive = false;
        firmwareUploadSucceeded = false;
        return;
    }

    sendJson(200, "{\"updated\":true,\"restarting\":true}");
    logEvent("OTA", "Update complete; restarting device");
    Serial.println("[OTA] Update complete; restarting device");
    delay(1200);
    ESP.restart();
}

void handleLanguagePacks() {
    sendJson(200, InterRadioLanguagePacks::statusJson());
}

void handleLocalization() {
    sendJson(200, InterRadioLocalization::localizationJson());
}

void handleLanguageSelect() {
    if (!webServer.hasArg("locale")) {
        sendJsonError(400, "Не указана локаль.");
        return;
    }
    const String requestedLocale = webServer.arg("locale");
    String error;
    if (!InterRadioLocalization::selectLocale(requestedLocale, preferences, error)) {
        sendJsonError(400, error);
        logEvent("LANG", String("Locale switch rejected: ") + error);
        return;
    }
    logEvent("LANG", String("Active locale changed to ") + requestedLocale);
    sendJson(200, InterRadioLocalization::localizationJson());
}

void handleLanguageDelete() {
    if (!webServer.hasArg("locale")) {
        sendJsonError(400, "Не указана локаль языкового пакета.");
        return;
    }

    const String locale = webServer.arg("locale");
    String error;
    if (locale == InterRadioLocalization::activeLocale()) {
        if (!InterRadioLocalization::selectLocale("ru-RU", preferences, error)) {
            sendJsonError(500, String("Не удалось переключиться на встроенный русский: ") + error);
            return;
        }
    }

    if (!InterRadioLanguagePacks::removeLocale(locale, error)) {
        sendJsonError(400, error);
        logEvent("LANG", String("Language pack removal failed for ") + locale + ": " + error);
        return;
    }

    logEvent("LANG", String("Language pack removed: ") + locale);
    sendJson(200, String("{\"deleted\":true,\"localization\":") +
                      InterRadioLocalization::localizationJson() + "}");
}

void handleLanguageUploadStream() {
    HTTPUpload& upload = webServer.upload();

    if (upload.status == UPLOAD_FILE_START) {
        languageUploadAccepted = false;
        languageUploadError = "";
        String error;
        if (!InterRadioLanguagePacks::uploadStart(upload.filename, error)) {
            languageUploadError = error;
            logEvent("LANG", String("Language ZIP rejected: ") + error);
            return;
        }
        logEvent("LANG", String("Language ZIP upload started: ") + upload.filename);
        return;
    }

    if (upload.status == UPLOAD_FILE_WRITE) {
        if (languageUploadError.length() > 0) return;
        String error;
        if (!InterRadioLanguagePacks::uploadWrite(upload.buf, upload.currentSize, error)) {
            languageUploadError = error;
            logEvent("ERROR", String("Language ZIP write failed: ") + error);
        }
        return;
    }

    if (upload.status == UPLOAD_FILE_END) {
        if (languageUploadError.length() > 0) {
            InterRadioLanguagePacks::uploadAbort();
            return;
        }
        String error;
        if (!InterRadioLanguagePacks::uploadFinish(error)) {
            languageUploadError = error;
            logEvent("ERROR", String("Language ZIP finalization failed: ") + error);
        } else {
            languageUploadAccepted = true;
            logEvent("LANG", "Language ZIP received; validation and extraction queued");
        }
        return;
    }

    if (upload.status == UPLOAD_FILE_ABORTED) {
        InterRadioLanguagePacks::uploadAbort();
        languageUploadAccepted = false;
        languageUploadError = "Загрузка языкового пакета прервана.";
        logEvent("WARN", "Language ZIP upload aborted");
    }
}

void handleLanguageUploadComplete() {
    if (!languageUploadAccepted) {
        const String reason = languageUploadError.length() > 0
                                  ? languageUploadError
                                  : String("Не удалось принять языковой пакет.");
        sendJsonError(400, reason);
        return;
    }
    languageUploadAccepted = false;
    sendJson(202, "{\"accepted\":true}");
}

void configureWebServer() {
    webServer.on("/", HTTP_GET, handleRoot);
    webServer.on("/api/v1/status", HTTP_GET, handleStatus);
    webServer.on("/api/v1/catalog", HTTP_GET, handleStationCatalog);
    webServer.on("/api/v1/catalog/export", HTTP_GET, handleStationCatalogExport);
    webServer.on("/api/v1/catalog/import", HTTP_POST,
                  handleStationCatalogImportComplete, handleStationCatalogImportStream);
    webServer.on("/api/v1/catalog/action", HTTP_POST, handleStationCatalogAction);
    webServer.on("/api/v1/log", HTTP_GET, handleDiagnosticLog);
    webServer.on("/api/v1/languages", HTTP_GET, handleLanguagePacks);
    webServer.on("/api/v1/localization", HTTP_GET, handleLocalization);
    webServer.on("/api/v1/languages/select", HTTP_POST, handleLanguageSelect);
    webServer.on("/api/v1/languages", HTTP_DELETE, handleLanguageDelete);
    webServer.on("/api/v1/languages/upload", HTTP_POST,
                  handleLanguageUploadComplete, handleLanguageUploadStream);
    webServer.on("/api/v1/networks", HTTP_GET, handleNetworkScan);
    webServer.on("/api/v1/wifi", HTTP_POST, handleWiFiConnect);
    webServer.on("/api/v1/volume", HTTP_POST, handleVolume);
    webServer.on("/api/v1/equalizer", HTTP_POST, handleEqualizer);
    webServer.on("/api/v1/timezone", HTTP_POST, handleTimezoneUpdate);
    webServer.on("/api/v1/update", HTTP_POST, handleFirmwareUploadComplete,
                  handleFirmwareUploadStream);
    webServer.onNotFound([]() {
        webServer.sendHeader("Location", "/", true);
        webServer.send(302, "text/plain", "");
    });
    webServer.on("/generate_204", HTTP_GET, handleRoot);
    webServer.on("/hotspot-detect.html", HTTP_GET, handleRoot);
    webServer.on("/connecttest.txt", HTTP_GET, handleRoot);
    webServer.on("/ncsi.txt", HTTP_GET, handleRoot);
    webServer.begin();
    Serial.printf("[WEB] HTTP server listening on port %u\n", HTTP_PORT);
}

void serviceNetwork() {
    if (dnsStarted) {
        dnsServer.processNextRequest();
    }
    webServer.handleClient();

    const uint32_t now = millis();
    const bool connected = WiFi.status() == WL_CONNECTED;

    if (connected) {
        if (!reportedWiFiConnection) {
            logEvent("WIFI", String("Connected; IP: ") + WiFi.localIP().toString() +
                                 ", RSSI: " + String(WiFi.RSSI()) + " dBm");
            Serial.printf("[WiFi] Connected. IP: %s, RSSI: %d dBm\n",
                          WiFi.localIP().toString().c_str(), WiFi.RSSI());
            reportedWiFiConnection = true;
            applyTimezone(true);
        }
        wasWiFiConnected = true;
        lastWiFiError = "";

        if (pendingWiFiCredentials) {
            preferences.putString("ssid", pendingSSID);
            preferences.putString("password", pendingPassword);
            savedSSID = pendingSSID;
            savedPassword = pendingPassword;
            pendingSSID = "";
            pendingPassword = "";
            pendingWiFiCredentials = false;
            lastWiFiError = "";
            Serial.println("[WiFi] New network credentials saved to NVS");
        }
        return;
    }

    reportedWiFiConnection = false;
    if (wasWiFiConnected) {
        wasWiFiConnected = false;
        nextWiFiAttemptAt = now + WIFI_CONNECT_TIMEOUT_MS;
    }

    if (pendingWiFiCredentials &&
        static_cast<int32_t>(now - nextWiFiAttemptAt) >= 0) {
        pendingWiFiCredentials = false;
        pendingSSID = "";
        pendingPassword = "";
        WiFi.disconnect(false, false);
        lastWiFiError =
            "Не удалось подключиться. Проверьте пароль и доступность сети.";
        logEvent("ERROR", "Wi-Fi connection attempt timed out");
        logEvent("ERROR", "Wi-Fi connection attempt timed out");
        nextWiFiAttemptAt = now + WIFI_RETRY_INTERVAL_MS;
        Serial.println("[WiFi] Connection attempt timed out");
    }

    if (!setupAPActive && savedSSID.length() == 0 &&
        static_cast<int32_t>(now - nextWiFiAttemptAt) >= 0) {
        startSetupAccessPoint();
    } else if (!setupAPActive && savedSSID.length() > 0 &&
               static_cast<int32_t>(now - nextWiFiAttemptAt) >= 0) {
        WiFi.disconnect(false, false);
        startSetupAccessPoint();
        nextWiFiAttemptAt = now + WIFI_RETRY_INTERVAL_MS;
    } else if (setupAPActive && savedSSID.length() > 0 &&
               !pendingWiFiCredentials &&
               static_cast<int32_t>(now - nextWiFiAttemptAt) >= 0) {
        beginStationConnection(savedSSID, savedPassword);
    }
}


void serviceEncoderControls() {
    const uint32_t now = millis();
    const InterRadioEncoder::Event event = encoderInput.service();

    if (event == InterRadioEncoder::Event::RotateCW ||
        event == InterRadioEncoder::Event::RotateCCW) {
        const int direction =
            event == InterRadioEncoder::Event::RotateCW ? 1 : -1;

        if (encoderMode == EncoderMode::Stations) {
            const uint32_t folderId = stationCatalog.currentFolderId();
            const size_t count = stationCountInFolder(folderId);
            if (count > 0) {
                size_t position = stationPosition(previewStationId, folderId);
                if (stationCatalog.findStation(previewStationId) == nullptr ||
                    stationCatalog.findStation(previewStationId)->folderId != folderId) {
                    position = 0;
                }
                const int next = (static_cast<int>(position) + direction +
                                  static_cast<int>(count)) %
                                 static_cast<int>(count);
                const auto* item = stationInFolderAt(
                    folderId, static_cast<size_t>(next));
                previewStationId = item != nullptr ? item->id : 0;
                Serial.printf("[CONTROL] Station preview: %s (%u/%u)\n",
                              stationDisplayName(previewStation()).c_str(),
                              static_cast<unsigned int>(next + 1),
                              static_cast<unsigned int>(count));
            }
            stationSelectionDeadline = now + STATION_SELECTION_TIMEOUT_MS;
            catalogMenuDirty = true;
        } else if (encoderMode == EncoderMode::Folders) {
            const size_t count = stationCatalog.folderCount();
            if (count > 0) {
                size_t position = folderPosition(previewFolderId);
                const int next = (static_cast<int>(position) + direction +
                                  static_cast<int>(count)) %
                                 static_cast<int>(count);
                const auto* item = stationCatalog.folderAt(
                    static_cast<size_t>(next));
                previewFolderId = item != nullptr ? item->id : 0;
            }
            stationSelectionDeadline = now + STATION_SELECTION_TIMEOUT_MS;
            catalogMenuDirty = true;
        } else {
            const int next = static_cast<int>(currentVolume) + direction;
            const int bounded = next < 0 ? 0 :
                                next > WEB_VOLUME_MAX ? WEB_VOLUME_MAX : next;
            if (bounded != currentVolume) {
                currentVolume = static_cast<uint8_t>(bounded);
                if (audioEngine != nullptr) audioEngine->setVolume(currentVolume);
                volumeNeedsSave = true;
                volumeSaveDeadline = now + VOLUME_SAVE_DELAY_MS;
                Serial.printf("[CONTROL] Volume: %u/25 (%u%%)\n",
                              static_cast<unsigned int>(currentVolume),
                              static_cast<unsigned int>(currentVolume) * 4);
            }
        }
    } else if (event == InterRadioEncoder::Event::ButtonShort) {
        if (encoderMode == EncoderMode::Playback) {
            encoderMode = EncoderMode::Stations;
            const auto* playing = currentStation();
            const uint32_t folderId = stationCatalog.currentFolderId();
            if (playing != nullptr && playing->folderId == folderId) {
                previewStationId = playing->id;
            } else {
                const auto* first = stationInFolderAt(folderId, 0);
                previewStationId = first != nullptr ? first->id : 0;
            }
            stationSelectionDeadline = now + STATION_SELECTION_TIMEOUT_MS;
            catalogMenuDirty = true;
            Serial.println("[CONTROL] Station selection opened");
        } else if (encoderMode == EncoderMode::Stations) {
            const auto* selected = previewStation();
            const uint32_t previousStationId = stationCatalog.currentStationId();
            if (selected != nullptr && stationCatalog.setCurrentStation(selected->id)) {
                encoderMode = EncoderMode::Playback;
                stationSelectionDeadline = 0;
                nextDisplayUpdateAt = 0;
                Serial.printf("[CONTROL] Station selected: %s\n",
                              stationDisplayName(selected).c_str());
                if (selected->id != previousStationId && audioEngine != nullptr) {
                    audioEngine->stopSong();
                    streamRequested = false;
                    radioStreamReady = false;
                    currentStreamTitle = "";
                    currentStreamStationName = "";
                    digitalWrite(AMPLIFIER_ENABLE_PIN, LOW);
                    nextStreamAttemptAt = now;
                }
            } else {
                stationSelectionDeadline = now + STATION_SELECTION_TIMEOUT_MS;
            }
        } else {
            const auto* selectedFolder = previewFolder();
            if (selectedFolder != nullptr &&
                stationCatalog.setCurrentFolder(selectedFolder->id)) {
                const auto* playing = currentStation();
                if (playing != nullptr && playing->folderId == selectedFolder->id) {
                    previewStationId = playing->id;
                } else {
                    const auto* first = stationInFolderAt(selectedFolder->id, 0);
                    previewStationId = first != nullptr ? first->id : 0;
                }
                encoderMode = EncoderMode::Stations;
                stationSelectionDeadline = now + STATION_SELECTION_TIMEOUT_MS;
                catalogMenuDirty = true;
                Serial.printf("[CONTROL] Folder selected: %s\n",
                              selectedFolder->name.c_str());
            }
        }
    } else if (event == InterRadioEncoder::Event::ButtonLong) {
        if (encoderMode == EncoderMode::Stations) {
            encoderMode = EncoderMode::Folders;
            previewFolderId = stationCatalog.currentFolderId();
            stationSelectionDeadline = now + STATION_SELECTION_TIMEOUT_MS;
            catalogMenuDirty = true;
            Serial.println("[CONTROL] Folder selection opened");
        } else if (encoderMode == EncoderMode::Folders) {
            // Cancel folder preview; the persisted current folder is unchanged.
            encoderMode = EncoderMode::Stations;
            previewStationId = currentStation() != nullptr &&
                               currentStation()->folderId == stationCatalog.currentFolderId()
                                   ? currentStation()->id
                                   : (stationInFolderAt(stationCatalog.currentFolderId(), 0) != nullptr
                                          ? stationInFolderAt(stationCatalog.currentFolderId(), 0)->id
                                          : 0);
            stationSelectionDeadline = now + STATION_SELECTION_TIMEOUT_MS;
            catalogMenuDirty = true;
            Serial.println("[CONTROL] Folder selection cancelled");
        } else {
            // The current firmware has no Bluetooth audio implementation yet.
            Serial.println("[CONTROL] Playback long-press reserved for Bluetooth mode");
        }
    }

    if (encoderMode != EncoderMode::Playback &&
        static_cast<int32_t>(now - stationSelectionDeadline) >= 0) {
        encoderMode = EncoderMode::Playback;
        catalogMenuDirty = false;
        nextDisplayUpdateAt = 0;
        previewStationId = stationCatalog.currentStationId();
        previewFolderId = stationCatalog.currentFolderId();
        stationSelectionDeadline = 0;
        Serial.println("[CONTROL] Catalog selection timeout; playback unchanged");
    }

    if (volumeNeedsSave &&
        static_cast<int32_t>(now - volumeSaveDeadline) >= 0) {
        preferences.putUChar("volume25", currentVolume);
        volumeNeedsSave = false;
        Serial.printf("[SETTINGS] Encoder volume saved: %u/25\n",
                      static_cast<unsigned int>(currentVolume));
    }
}

void renderCatalogMenu() {
    String rows[4];
    uint8_t selectedRow = 0;
    size_t count = 0;
    size_t selected = 0;
    String title;
    String footer;

    constexpr size_t VISIBLE_ROWS = 4;
    if (encoderMode == EncoderMode::Folders) {
        count = stationCatalog.folderCount();
        selected = folderPosition(previewFolderId);
        title = InterRadioLocalization::text("oled.catalog.folders");
        footer = InterRadioLocalization::text("oled.catalog.folder.hint");
        size_t start = selected >= VISIBLE_ROWS
                           ? selected - (VISIBLE_ROWS - 1)
                           : 0;
        if (start + VISIBLE_ROWS > count && count > VISIBLE_ROWS) {
            start = count - VISIBLE_ROWS;
        }
        for (uint8_t row = 0;
             row < VISIBLE_ROWS && start + row < count; ++row) {
            const auto* folder = stationCatalog.folderAt(start + row);
            rows[row] = folder != nullptr ? folder->name : "";
        }
        selectedRow = static_cast<uint8_t>(selected - start);
    } else {
        const uint32_t folderId = stationCatalog.currentFolderId();
        const auto* folder = currentFolder();
        count = stationCountInFolder(folderId);
        selected = stationPosition(previewStationId, folderId);
        title = String(InterRadioLocalization::text("oled.catalog.stations")) + ": " + (folder != nullptr ? folder->name : "");
        footer = count == 0
                     ? InterRadioLocalization::text("oled.catalog.folder.empty")
                     : InterRadioLocalization::text("oled.catalog.station.hint");
        size_t start = selected >= VISIBLE_ROWS
                           ? selected - (VISIBLE_ROWS - 1)
                           : 0;
        if (start + VISIBLE_ROWS > count && count > VISIBLE_ROWS) {
            start = count - VISIBLE_ROWS;
        }
        for (uint8_t row = 0;
             row < VISIBLE_ROWS && start + row < count; ++row) {
            const auto* station = stationInFolderAt(folderId, start + row);
            rows[row] = stationDisplayName(station);
        }
        selectedRow = count > 0 ? static_cast<uint8_t>(selected - start) : 0;
    }
    InterRadioDisplay::renderSystemMenu(
        title, rows, VISIBLE_ROWS, selectedRow, footer);
}

void serviceDisplay() {
    if (!InterRadioDisplay::ready) return;

    const uint32_t now = millis();
    if (encoderMode != EncoderMode::Playback) {
        if (catalogMenuDirty) {
            renderCatalogMenu();
            catalogMenuDirty = false;
        }
        static uint32_t nextMenuFooterUpdateAt = 0;
        if (static_cast<int32_t>(now - nextMenuFooterUpdateAt) >= 0) {
            nextMenuFooterUpdateAt = now + 200;
            const size_t count =
                stationCountInFolder(stationCatalog.currentFolderId());
            const String footer = encoderMode == EncoderMode::Folders
                ? InterRadioLocalization::text("oled.catalog.folder.hint")
                : (count == 0
                       ? InterRadioLocalization::text("oled.catalog.folder.empty")
                       : InterRadioLocalization::text("oled.catalog.station.hint"));
            InterRadioDisplay::renderScrollingMenuFooter(footer, now);
        }
        return;
    }

    const String stationLine = stationDisplayName(currentStation());
    const String trackLine = currentStreamTitle;

    // Partial text-band refresh: 200 ms cadence, without retransmitting the
    // status row, clock, volume percentage or volume bar.
    static uint32_t nextScrollUpdateAt = 0;
    if (static_cast<int32_t>(now - nextScrollUpdateAt) >= 0) {
        nextScrollUpdateAt = now + 200;
        InterRadioDisplay::renderScrollingLines(stationLine, trackLine, now);
    }

    if (static_cast<int32_t>(now - nextDisplayUpdateAt) < 0) return;
    nextDisplayUpdateAt = now + 1000;

    const bool connected = WiFi.status() == WL_CONNECTED;
    const String address = setupAPActive
                               ? WiFi.softAPIP().toString()
                               : (connected ? WiFi.localIP().toString()
                                            : String(InterRadioLocalization::text("oled.network.offline")));
    const int8_t rssi = connected ? static_cast<int8_t>(WiFi.RSSI()) : -100;
    const uint8_t batteryPercent = readBatteryPercent();

    InterRadioDisplay::render(address, currentClockText(), batteryPercent,
                              rssi, connected, stationLine, trackLine,
                              currentVolume);
}

void startRadioStream() {
    const auto* station = currentStation();
    if (audioEngine == nullptr || WiFi.status() != WL_CONNECTED ||
        station == nullptr) {
        return;
    }

    radioStreamReady = false;
    currentStreamTitle = "";
    currentStreamStationName = "";
    Serial.printf("[RADIO] Connecting to %s (%s)\n",
                  stationDisplayName(station).c_str(), station->url.c_str());
    digitalWrite(AMPLIFIER_ENABLE_PIN, HIGH);

    if (audioEngine->connecttohost(station->url.c_str())) {
        streamRequested = true;
        Serial.println("[RADIO] Stream request accepted by audio library");
    } else {
        Serial.println("[RADIO] Could not start stream request");
        digitalWrite(AMPLIFIER_ENABLE_PIN, LOW);
        nextStreamAttemptAt = millis() + STREAM_RETRY_INTERVAL_MS;
    }
}

void serviceRadio() {
    const uint32_t now = millis();
    const bool wifiConnected = WiFi.status() == WL_CONNECTED;

    if (!wifiConnected) {
        if (streamRequested) {
            Serial.println("[WiFi] Connection lost; stopping current stream");
            audioEngine->stopSong();
            radioStreamReady = false;
            currentStreamTitle = "";
            streamRequested = false;
            digitalWrite(AMPLIFIER_ENABLE_PIN, LOW);
            nextStreamAttemptAt = now + STREAM_RETRY_INTERVAL_MS;
        }
        return;
    }

    if (!streamRequested && currentStation() != nullptr &&
        static_cast<int32_t>(now - nextStreamAttemptAt) >= 0) {
        startRadioStream();
        if (!streamRequested) {
            nextStreamAttemptAt = now + STREAM_RETRY_INTERVAL_MS;
        }
    }
}
}  // namespace

void setup() {
    Serial.begin(115200);
    delay(250);
    Serial.println();
    Serial.println("InterRadio: Wi-Fi setup portal and radio web interface");

    // The onboard RGB LED is an addressable WS2812-style device:
    // send an explicit all-zero frame; pinMode(OUTPUT/LOW) is not sufficient.
    rgbLedWrite(RGB_LED_PIN, 0, 0, 0);
    Serial.printf("[POWER] Onboard RGB LED forced off on GPIO%u\n", RGB_LED_PIN);

    printMemoryDiagnostics();

    if (InterRadioDisplay::begin()) {
        Serial.printf("[OLED] SSD1306 ready: %dx%d, I2C 0x%02X, SDA=%u SCL=%u\n",
                      InterRadioDisplay::WIDTH, InterRadioDisplay::HEIGHT,
                      InterRadioDisplay::I2C_ADDRESS,
                      InterRadioDisplay::SDA_PIN, InterRadioDisplay::SCL_PIN);
    } else {
        Serial.println("[OLED] WARNING: SSD1306 not detected; continuing without display");
    }

    preferences.begin(SETTINGS_NAMESPACE, false);
    filesystemReady = initializeFilesystem();
    if (filesystemReady) {
        if (!stationCatalog.begin(LittleFS)) {
            logEvent("ERROR", "Station catalog could not be loaded; existing catalog left untouched");
        } else {
            initializeCatalogPlayback();
            logEvent("CATALOG", String("Loaded ") +
                                 String(stationCatalog.folderCount()) +
                                 " folders and " +
                                 String(stationCatalog.stationCount()) +
                                 " stations; playback station ID=" +
                                 String(stationCatalog.currentStationId()));
        }
        InterRadioLanguagePacks::begin();
    } else {
        logEvent("WARN", "LittleFS unavailable; installed language packs cannot be loaded");
    }
    // Load the built-in Russian glyph table before drawing the boot menu.
    InterRadioLocalization::begin(preferences);
    if (InterRadioLocalization::lastError().length() > 0) {
        logEvent("WARN", InterRadioLocalization::lastError());
    }
    logEvent("LANG", String("Active locale: ") +
                        InterRadioLocalization::activeLocale());

    if (InterRadioSystemMenu::enterIfRequested(encoderInput, preferences)) {
        // Continue returns to normal startup; destructive actions restart.
    }
    encoderInput.begin();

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

    audioEngine->setConnectionTimeout(10000, 20000);

    // Use all 25 UI/encoder positions directly. A linear dB curve gives
    // each step the same gain ratio instead of the library's steepening curve.
    audioEngine->setVolumeSteps(WEB_VOLUME_MAX);
    audioEngine->setVolumeCurve([](float position) -> float {
        return -60.0f + (60.0f * position);
    });

    Serial.printf("[AUDIO] I2S BCLK=%u LRC=%u DOUT=%u, AMP_EN=%u\n",
                  I2S_BCLK_PIN, I2S_LRC_PIN, I2S_DOUT_PIN,
                  AMPLIFIER_ENABLE_PIN);
    timezoneSetting = preferences.getString("timezone", "UTC0");
    if (!validTimezone(timezoneSetting)) timezoneSetting = "UTC0";
    applyTimezone(false);
    analogReadResolution(12);
    analogSetPinAttenuation(BATTERY_ADC_PIN, ADC_11db);
    pinMode(BATTERY_ADC_PIN, INPUT);
    logEvent("BOOT", "Firmware startup; web diagnostics enabled");
    savedSSID = preferences.getString("ssid", "");
    savedPassword = preferences.getString("password", "");
    if (preferences.isKey("volume25")) {
        currentVolume = preferences.getUChar("volume25", DEFAULT_VOLUME);
        if (currentVolume > WEB_VOLUME_MAX) {
            currentVolume = DEFAULT_VOLUME;
        }
    } else if (preferences.isKey("volume")) {
        // Migrate the previous 0..21 setting to the new 0..25 UI scale.
        const uint8_t legacyVolume = preferences.getUChar("volume", 12);
        currentVolume = static_cast<uint8_t>(
            (static_cast<uint16_t>(legacyVolume) * WEB_VOLUME_MAX + 10) / 21);
        if (currentVolume > WEB_VOLUME_MAX) {
            currentVolume = DEFAULT_VOLUME;
        }
        preferences.putUChar("volume25", currentVolume);
    } else {
        currentVolume = DEFAULT_VOLUME;
    }
    audioEngine->setVolume(currentVolume);
    const int storedBass = preferences.getInt("eqBass", 0);
    const int storedMid = preferences.getInt("eqMid", 0);
    const int storedTreble = preferences.getInt("eqTreble", 0);
    equalizerBass = static_cast<int8_t>(storedBass >= -12 && storedBass <= 12 ? storedBass : 0);
    equalizerMid = static_cast<int8_t>(storedMid >= -12 && storedMid <= 12 ? storedMid : 0);
    equalizerTreble = static_cast<int8_t>(storedTreble >= -12 && storedTreble <= 12 ? storedTreble : 0);
    audioEngine->setTone(static_cast<float>(equalizerBass),
                         static_cast<float>(equalizerMid),
                         static_cast<float>(equalizerTreble));
    Serial.printf("[AUDIO] Initial volume: %u/25 steps (linear dB curve)\n",
                  currentVolume);

    WiFi.persistent(false);
    WiFi.setSleep(false);

    if (savedSSID.length() > 0) {
        Serial.printf("[WiFi] Connecting to saved network '%s'\n",
                      savedSSID.c_str());
        WiFi.mode(WIFI_STA);
        WiFi.setAutoReconnect(true);
        WiFi.begin(savedSSID.c_str(), savedPassword.c_str());
        nextWiFiAttemptAt = millis() + WIFI_CONNECT_TIMEOUT_MS;
    } else {
        Serial.println("[WiFi] No saved network; starting setup access point");
        nextWiFiAttemptAt = millis();
        startSetupAccessPoint();
    }

    configureWebServer();
}

void loop() {
    if (audioEngine != nullptr) {
        audioEngine->loop();
    }

    serviceEncoderControls();
    serviceNetwork();
    InterRadioLanguagePacks::service();
    serviceDisplay();

    if (audioEngine != nullptr) {
        serviceRadio();
    }

    vTaskDelay(1);
}
