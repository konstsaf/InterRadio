#include "localization.h"

#include <ArduinoJson.h>
#include <FS.h>
#include <LittleFS.h>

#include <string.h>

#include "builtin_ru_font.h"

namespace InterRadioLocalization {
namespace {

constexpr size_t MAX_GLYPHS = 512;
constexpr size_t MAX_FONT_BYTES = 9 + MAX_GLYPHS * 12;

struct Glyph {
    uint32_t codepoint;
    uint8_t rows[8];
};

Glyph activeGlyphs[MAX_GLYPHS];
size_t activeGlyphCount = 0;
Glyph builtinGlyphs[MAX_GLYPHS];
size_t builtinGlyphCount = 0;
bool builtinFontReady = false;
JsonDocument activeStrings;
String currentLocale = "ru-RU";
String currentDisplayName = "Русский";
String currentVersion = "builtin";
String loadError;

String escapeJson(const String& value) {
    String out;
    out.reserve(value.length() + 8);
    for (size_t i = 0; i < value.length(); ++i) {
        const char ch = value[i];
        if (ch == '"') out += "\\\"";
        else if (ch == '\\') out += "\\\\";
        else if (ch == '\n') out += "\\n";
        else if (ch == '\r') out += "\\r";
        else if (ch == '\t') out += "\\t";
        else if (static_cast<uint8_t>(ch) < 0x20) out += ' ';
        else out += ch;
    }
    return out;
}

int base64Value(char ch) {
    if (ch >= 'A' && ch <= 'Z') return ch - 'A';
    if (ch >= 'a' && ch <= 'z') return ch - 'a' + 26;
    if (ch >= '0' && ch <= '9') return ch - '0' + 52;
    if (ch == '+') return 62;
    if (ch == '/') return 63;
    return -1;
}

size_t decodeBuiltinFont(uint8_t* output, size_t capacity) {
    size_t written = 0;
    uint32_t accumulator = 0;
    uint8_t bits = 0;
    for (size_t i = 0; ; ++i) {
        const char ch = static_cast<char>(pgm_read_byte(
            reinterpret_cast<const uint8_t*>(BUILTIN_RU_FONT_BASE64) + i));
        if (ch == '\0') break;
        if (ch == '=' || ch == '\r' || ch == '\n' || ch == ' ') continue;
        const int value = base64Value(ch);
        if (value < 0) return 0;
        accumulator = (accumulator << 6) | static_cast<uint32_t>(value);
        bits = static_cast<uint8_t>(bits + 6);
        if (bits >= 8) {
            bits = static_cast<uint8_t>(bits - 8);
            if (written >= capacity) return 0;
            output[written++] = static_cast<uint8_t>((accumulator >> bits) & 0xFF);
        }
    }
    return written;
}

bool parseFont(const uint8_t* data, size_t size,
               Glyph* output, size_t& glyphCount) {
    if (data == nullptr || size < 9 || memcmp(data, "IRF1", 4) != 0 ||
        data[4] != 1 || data[5] != 6 || data[6] != 8) return false;

    const uint16_t count = static_cast<uint16_t>(data[7]) |
                           (static_cast<uint16_t>(data[8]) << 8);
    if (count == 0 || count > MAX_GLYPHS ||
        size != 9 + static_cast<size_t>(count) * 12) return false;

    uint32_t previous = 0;
    size_t offset = 9;
    for (uint16_t i = 0; i < count; ++i) {
        const uint8_t* record = data + offset;
        const uint32_t cp = static_cast<uint32_t>(record[0]) |
                            (static_cast<uint32_t>(record[1]) << 8) |
                            (static_cast<uint32_t>(record[2]) << 16) |
                            (static_cast<uint32_t>(record[3]) << 24);
        if (cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF) ||
            (i > 0 && cp <= previous)) return false;
        output[i].codepoint = cp;
        memcpy(output[i].rows, record + 4, 8);
        previous = cp;
        offset += 12;
    }
    glyphCount = count;
    return true;
}

bool loadFontFile(const String& path, Glyph* output, size_t& glyphCount) {
    File file = LittleFS.open(path, FILE_READ);
    if (!file || file.size() < 9 || file.size() > MAX_FONT_BYTES) return false;
    const size_t size = file.size();
    uint8_t* bytes = static_cast<uint8_t*>(malloc(size));
    if (bytes == nullptr) {
        file.close();
        return false;
    }
    const size_t read = file.read(bytes, size);
    file.close();
    const bool valid = read == size && parseFont(bytes, size, output, glyphCount);
    free(bytes);
    return valid;
}

bool loadBuiltin(Glyph* output, size_t& glyphCount) {
    static uint8_t bytes[9 + 192 * 12];
    const size_t size = decodeBuiltinFont(bytes, sizeof(bytes));
    return size == sizeof(bytes) && parseFont(bytes, size, output, glyphCount);
}

int compareVersions(const String& left, const String& right) {
    size_t li = 0, ri = 0;
    for (int part = 0; part < 3; ++part) {
        uint32_t lv = 0, rv = 0;
        while (li < left.length() && left[li] >= '0' && left[li] <= '9')
            lv = lv * 10 + static_cast<uint32_t>(left[li++] - '0');
        while (ri < right.length() && right[ri] >= '0' && right[ri] <= '9')
            rv = rv * 10 + static_cast<uint32_t>(right[ri++] - '0');
        if (lv != rv) return lv > rv ? 1 : -1;
        if (part < 2) { ++li; ++ri; }
    }
    const bool leftPre = li < left.length() && left[li] == '-';
    const bool rightPre = ri < right.length() && right[ri] == '-';
    if (leftPre != rightPre) return leftPre ? -1 : 1;
    return 0;
}

bool validLocaleTag(const String& locale) {
    if (locale.length() < 2 || locale.length() > 35) return false;
    size_t segmentLength = 0;
    size_t segmentIndex = 0;
    for (size_t i = 0; i <= locale.length(); ++i) {
        const char ch = i == locale.length() ? '-' : locale[i];
        if (ch == '-') {
            if (segmentLength == 0 || segmentLength > 8 ||
                (segmentIndex == 0 && segmentLength < 2)) return false;
            ++segmentIndex;
            segmentLength = 0;
        } else if ((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') ||
                   (ch >= '0' && ch <= '9')) {
            ++segmentLength;
        } else {
            return false;
        }
    }
    return segmentIndex >= 1;
}

bool findLatestPackage(const String& locale, String& packagePath,
                       String& version, String& displayName) {
    const String rootPath = String("/languages/") + locale;
    File root = LittleFS.open(rootPath, FILE_READ);
    if (!root || !root.isDirectory()) return false;

    bool found = false;
    File entry = root.openNextFile();
    while (entry) {
        if (entry.isDirectory()) {
            String path = entry.name();
            if (!path.startsWith("/")) path = rootPath + "/" + path;
            File manifest = LittleFS.open(path + "/manifest.json", FILE_READ);
            if (manifest) {
                JsonDocument doc;
                const DeserializationError err = deserializeJson(doc, manifest);
                manifest.close();
                if (!err && doc.is<JsonObject>() &&
                    String(doc["locale"] | "") == locale) {
                    const String candidateVersion = doc["package_version"] | "";
                    const String candidateName = doc["display_name"] | "";
                    if (candidateVersion.length() && candidateName.length() &&
                        (!found || compareVersions(candidateVersion, version) > 0)) {
                        found = true;
                        packagePath = path;
                        version = candidateVersion;
                        displayName = candidateName;
                    }
                }
            }
        }
        entry.close();
        entry = root.openNextFile();
    }
    root.close();
    return found;
}

bool hasGlyph(const Glyph* glyphs, size_t count, uint32_t codepoint) {
    size_t low = 0, high = count;
    while (low < high) {
        const size_t middle = low + (high - low) / 2;
        if (glyphs[middle].codepoint < codepoint) low = middle + 1;
        else high = middle;
    }
    return low < count && glyphs[low].codepoint == codepoint;
}

bool loadPackage(const String& locale, Glyph* output, size_t& glyphCount,
                 JsonDocument& strings, String& packageVersion,
                 String& packageName, String& error) {
    String path;
    if (!findLatestPackage(locale, path, packageVersion, packageName)) {
        error = "Для выбранного языка нет установленного пакета.";
        return false;
    }

    File stringsFile = LittleFS.open(path + "/strings.json", FILE_READ);
    if (!stringsFile || stringsFile.size() == 0 || stringsFile.size() > 24 * 1024) {
        error = "Не найден strings.json или превышен лимит словаря.";
        return false;
    }
    const DeserializationError parseError = deserializeJson(strings, stringsFile);
    stringsFile.close();
    if (parseError || !strings.is<JsonObject>() || strings.as<JsonObject>().size() == 0) {
        error = "Не удалось прочитать словарь переводов.";
        return false;
    }
    for (JsonPair pair : strings.as<JsonObject>()) {
        if (!pair.value().is<const char*>()) {
            error = "Словарь содержит значение нестрокового типа.";
            return false;
        }
    }

    if (!loadFontFile(path + "/oled_font.bin", output, glyphCount)) {
        error = "Не удалось загрузить OLED-шрифт языкового пакета.";
        return false;
    }
    // Basic Latin is rendered by the built-in U8g2 font in oled_display.h.
    // Language packages only need to provide glyphs absent from that font.
    return true;
}

const char* builtinText(const char* key) {
    if (strcmp(key, "oled.network.offline") == 0) return "НЕТ СЕТИ";
    if (strcmp(key, "oled.setup.title") == 0) return "НАСТРОЙКА WI-FI";
    if (strcmp(key, "oled.setup.ssid") == 0) return "SSID";
    if (strcmp(key, "oled.setup.password") == 0) return "ПАРОЛЬ";
    if (strcmp(key, "oled.setup.address") == 0) return "АДРЕС";
    if (strcmp(key, "oled.volume") == 0) return "ГРОМ";
    if (strcmp(key, "oled.connecting") == 0) return "ПОДКЛ.";
    if (strcmp(key, "oled.ap") == 0) return "AP";
    if (strcmp(key, "oled.password") == 0) return "PW";
    if (strcmp(key, "oled.menu.title") == 0) return "СИСТЕМНОЕ МЕНЮ";
    if (strcmp(key, "oled.menu.continue") == 0) return "Продолжить";
    if (strcmp(key, "oled.menu.wifi") == 0) return "Сброс Wi-Fi";
    if (strcmp(key, "oled.menu.audio") == 0) return "Настройки звука";
    if (strcmp(key, "oled.menu.factory") == 0) return "Сброс настроек";
    if (strcmp(key, "oled.menu.restart") == 0) return "Перезагрузка";
    if (strcmp(key, "oled.menu.hint") == 0) return "Вращай и нажимай";
    if (strcmp(key, "oled.confirm.wifi") == 0) return "Сбросить Wi-Fi?";
    if (strcmp(key, "oled.confirm.factory") == 0) return "Сбросить всё?";
    if (strcmp(key, "oled.confirm.no") == 0) return "Нет";
    if (strcmp(key, "oled.confirm.yes") == 0) return "Да";
    if (strcmp(key, "oled.confirm.hint") == 0) return "Нажмите: выбор";
    if (strcmp(key, "oled.message.rebooting") == 0) return "Перезагрузка...";
    if (strcmp(key, "oled.message.wifi.cleared") == 0) return "Wi-Fi очищен";
    if (strcmp(key, "oled.message.audio.reset") == 0) return "Настройки сброшены";
    if (strcmp(key, "oled.message.factory.reset") == 0) return "Сброс выполнен";
    if (strcmp(key, "oled.message.factory.failed") == 0) return "Ошибка сброса";
    if (strcmp(key, "oled.catalog.folders") == 0) return "Папки";
    if (strcmp(key, "oled.catalog.stations") == 0) return "Станции";
    if (strcmp(key, "oled.catalog.folder.empty") == 0) return "Папка пуста / Длит.: папки";
    if (strcmp(key, "oled.catalog.folder.hint") == 0) return "Кор.: выбор / Длит.: назад";
    if (strcmp(key, "oled.catalog.station.hint") == 0) return "Кор.: выбор / Длит.: папки";
    if (strcmp(key, "language.russian") == 0) return "Русский";
    return key;
}

}  // namespace

void begin(Preferences& preferences) {
    builtinGlyphCount = 0;
    builtinFontReady = loadBuiltin(builtinGlyphs, builtinGlyphCount);
    if (!builtinFontReady) {
        loadError = "Встроенный шрифт ru-RU не прошёл проверку.";
        return;
    }
    memcpy(activeGlyphs, builtinGlyphs, builtinGlyphCount * sizeof(Glyph));
    activeGlyphCount = builtinGlyphCount;
    activeStrings.clear();

    const String requested = preferences.getString("locale", "ru-RU");
    if (requested == "ru-RU") {
        currentLocale = "ru-RU";
        currentDisplayName = "Русский";
        currentVersion = "builtin";
        loadError = "";
        return;
    }

    String error;
    if (!selectLocale(requested, preferences, error)) {
        currentLocale = "ru-RU";
        currentDisplayName = "Русский";
        currentVersion = "builtin";
        activeStrings.clear();
        memcpy(activeGlyphs, builtinGlyphs, builtinGlyphCount * sizeof(Glyph));
        activeGlyphCount = builtinGlyphCount;
        loadError = String("Сохранённая локаль недоступна; включён ru-RU: ") + error;
        preferences.putString("locale", "ru-RU");
    }
}

bool selectLocale(const String& locale, Preferences& preferences, String& error) {
    if (!validLocaleTag(locale)) {
        error = "Некорректный идентификатор локали.";
        return false;
    }
    if (locale == "ru-RU") {
        if (!builtinFontReady || builtinGlyphCount == 0) {
            error = "Встроенный русский шрифт недоступен.";
            return false;
        }
        if (preferences.putString("locale", "ru-RU") == 0) {
            error = "Не удалось сохранить выбранный язык в NVS.";
            return false;
        }
        activeStrings.clear();
        memcpy(activeGlyphs, builtinGlyphs, builtinGlyphCount * sizeof(Glyph));
        activeGlyphCount = builtinGlyphCount;
        currentLocale = "ru-RU";
        currentDisplayName = "Русский";
        currentVersion = "builtin";
        loadError = "";
        return true;
    }

    static Glyph candidateGlyphs[MAX_GLYPHS];
    size_t candidateCount = 0;
    JsonDocument candidateStrings;
    String candidateVersion;
    String candidateName;
    if (!loadPackage(locale, candidateGlyphs, candidateCount, candidateStrings,
                     candidateVersion, candidateName, error)) return false;

    if (preferences.putString("locale", locale) == 0) {
        error = "Не удалось сохранить выбранный язык в NVS.";
        return false;
    }
    if (!activeStrings.set(candidateStrings)) {
        String fallbackError;
        selectLocale("ru-RU", preferences, fallbackError);
        error = "Недостаточно памяти для словаря; восстановлен встроенный ru-RU.";
        return false;
    }
    memcpy(activeGlyphs, candidateGlyphs, candidateCount * sizeof(Glyph));
    activeGlyphCount = candidateCount;
    currentLocale = locale;
    currentDisplayName = candidateName;
    currentVersion = candidateVersion;
    loadError = "";
    return true;
}

String activeLocale() { return currentLocale; }
String displayName() { return currentDisplayName; }
String version() { return currentVersion; }
String lastError() { return loadError; }

const char* text(const char* key) {
    if (key == nullptr) return "";
    if (activeStrings.is<JsonObject>()) {
        JsonVariantConst value = activeStrings[key];
        if (value.is<const char*>()) return value.as<const char*>();
    }
    return builtinText(key);
}


bool glyph(uint32_t codepoint, uint8_t rows[8]) {
    if (rows == nullptr) return false;
    size_t low = 0, high = activeGlyphCount;
    while (low < high) {
        const size_t middle = low + (high - low) / 2;
        if (activeGlyphs[middle].codepoint < codepoint) low = middle + 1;
        else high = middle;
    }
    if (low < activeGlyphCount && activeGlyphs[low].codepoint == codepoint) {
        memcpy(rows, activeGlyphs[low].rows, 8);
        return true;
    }

    codepoint = '?';
    low = 0;
    high = activeGlyphCount;
    while (low < high) {
        const size_t middle = low + (high - low) / 2;
        if (activeGlyphs[middle].codepoint < codepoint) low = middle + 1;
        else high = middle;
    }
    if (low >= activeGlyphCount || activeGlyphs[low].codepoint != codepoint)
        return false;
    memcpy(rows, activeGlyphs[low].rows, 8);
    return true;
}

String localizationJson() {
    String translations;
    serializeJson(activeStrings, translations);
    if (translations.length() == 0) translations = "{}";
    String json = "{\"locale\":\"" + escapeJson(currentLocale) + "\"";
    json += ",\"displayName\":\"" + escapeJson(currentDisplayName) + "\"";
    json += ",\"version\":\"" + escapeJson(currentVersion) + "\"";
    json += ",\"translations\":" + translations + "}";
    return json;
}

}  // namespace InterRadioLocalization
