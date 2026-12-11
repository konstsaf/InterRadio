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
    if (strcmp(key, "oled.volume") == 0) return "ГРОМ";
    if (strcmp(key, "oled.connecting") == 0) return "ПОДКЛ.";
    if (strcmp(key, "oled.ap") == 0) return "AP";
    if (strcmp(key, "oled.password") == 0) return "PW";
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

namespace {
bool greekGlyph(uint32_t codepoint, uint8_t rows[8]) {
    static const uint8_t A[] = {14, 17, 17, 31, 17, 17, 17};
    static const uint8_t B[] = {30, 17, 17, 30, 17, 17, 30};
    static const uint8_t G[] = {31, 1, 1, 1, 1, 1, 1};
    static const uint8_t D[] = {4, 10, 10, 17, 17, 31, 17};
    static const uint8_t E[] = {31, 16, 16, 30, 16, 16, 31};
    static const uint8_t Z[] = {31, 1, 2, 4, 8, 16, 31};
    static const uint8_t H[] = {17, 17, 17, 31, 17, 17, 17};
    static const uint8_t TH[] = {14, 17, 17, 31, 17, 17, 14};
    static const uint8_t I[] = {14, 4, 4, 4, 4, 4, 14};
    static const uint8_t K[] = {17, 18, 20, 24, 20, 18, 17};
    static const uint8_t L[] = {4, 10, 10, 17, 17, 17, 17};
    static const uint8_t M[] = {17, 27, 21, 21, 17, 17, 17};
    static const uint8_t N[] = {17, 25, 21, 19, 17, 17, 17};
    static const uint8_t XI[] = {31, 0, 14, 0, 31, 0, 0};
    static const uint8_t O[] = {14, 17, 17, 17, 17, 17, 14};
    static const uint8_t P[] = {30, 17, 17, 30, 16, 16, 16};
    static const uint8_t S[] = {15, 16, 16, 14, 1, 1, 30};
    static const uint8_t T[] = {31, 4, 4, 4, 4, 4, 4};
    static const uint8_t U[] = {17, 17, 17, 17, 17, 10, 4};
    static const uint8_t F[] = {4, 14, 21, 21, 14, 4, 4};
    static const uint8_t X[] = {17, 17, 10, 4, 10, 17, 17};
    static const uint8_t glyphPsi[] = {17, 17, 17, 21, 21, 14, 4};
    static const uint8_t W[] = {17, 17, 17, 21, 21, 10, 21};
    static const uint8_t a[] = {0, 14, 17, 17, 31, 17, 17};
    static const uint8_t b[] = {16, 16, 30, 17, 17, 30, 16};
    static const uint8_t g[] = {17, 17, 17, 10, 10, 4, 4};
    static const uint8_t d[] = {6, 9, 9, 9, 9, 6, 0};
    static const uint8_t e[] = {0, 14, 16, 30, 16, 14, 0};
    static const uint8_t z[] = {31, 1, 2, 4, 8, 16, 31};
    static const uint8_t h[] = {17, 17, 17, 31, 17, 17, 17};
    static const uint8_t th[] = {14, 17, 17, 31, 17, 17, 14};
    static const uint8_t i[] = {4, 0, 4, 4, 4, 4, 14};
    static const uint8_t k[] = {17, 18, 20, 24, 20, 18, 17};
    static const uint8_t l[] = {4, 10, 10, 17, 17, 17, 17};
    static const uint8_t m[] = {17, 17, 17, 17, 17, 31, 16};
    static const uint8_t n[] = {17, 17, 17, 17, 10, 10, 4};
    static const uint8_t xi[] = {14, 16, 14, 1, 14, 16, 14};
    static const uint8_t o[] = {14, 17, 17, 17, 17, 14, 0};
    static const uint8_t p[] = {30, 17, 17, 30, 16, 16, 16};
    static const uint8_t pi[] = {31, 17, 17, 17, 17, 17, 17};
    static const uint8_t r[] = {30, 17, 17, 30, 16, 16, 16};
    static const uint8_t s[] = {14, 17, 16, 16, 17, 14, 0};
    static const uint8_t sf[] = {14, 16, 16, 14, 1, 14, 0};
    static const uint8_t t[] = {31, 4, 4, 4, 4, 4, 4};
    static const uint8_t u[] = {17, 17, 17, 17, 17, 14, 0};
    static const uint8_t f[] = {4, 14, 21, 21, 14, 4, 4};
    static const uint8_t x[] = {17, 17, 10, 4, 10, 17, 17};
    static const uint8_t ps[] = {17, 17, 17, 21, 21, 14, 4};
    static const uint8_t w[] = {17, 17, 17, 21, 21, 10, 21};

    const uint8_t* pattern = nullptr;
    bool tonos = false;
    bool diaeresis = false;
    switch (codepoint) {
        case 0x0391: pattern=A; break; case 0x03B1: pattern=a; break;
        case 0x0392: pattern=B; break; case 0x03B2: pattern=b; break;
        case 0x0393: pattern=G; break; case 0x03B3: pattern=g; break;
        case 0x0394: pattern=D; break; case 0x03B4: pattern=d; break;
        case 0x0395: pattern=E; break; case 0x03B5: pattern=e; break;
        case 0x0396: pattern=Z; break; case 0x03B6: pattern=z; break;
        case 0x0397: pattern=H; break; case 0x03B7: pattern=h; break;
        case 0x0398: pattern=TH; break; case 0x03B8: pattern=th; break;
        case 0x0399: pattern=I; break; case 0x03B9: pattern=i; break;
        case 0x039A: pattern=K; break; case 0x03BA: pattern=k; break;
        case 0x039B: pattern=L; break; case 0x03BB: pattern=l; break;
        case 0x039C: pattern=M; break; case 0x03BC: pattern=m; break;
        case 0x039D: pattern=N; break; case 0x03BD: pattern=n; break;
        case 0x039E: pattern=XI; break; case 0x03BE: pattern=xi; break;
        case 0x039F: pattern=O; break; case 0x03BF: pattern=o; break;
        case 0x03A0: pattern=pi; break; case 0x03C0: pattern=pi; break;
        case 0x03A1: pattern=P; break; case 0x03C1: pattern=r; break;
        case 0x03A3: pattern=S; break; case 0x03C3: pattern=s; break;
        case 0x03C2: pattern=sf; break;
        case 0x03A4: pattern=T; break; case 0x03C4: pattern=t; break;
        case 0x03A5: pattern=U; break; case 0x03C5: pattern=u; break;
        case 0x03A6: pattern=F; break; case 0x03C6: pattern=f; break;
        case 0x03A7: pattern=X; break; case 0x03C7: pattern=x; break;
        case 0x03A8: pattern=glyphPsi; break; case 0x03C8: pattern=ps; break;
        case 0x03A9: pattern=W; break; case 0x03C9: pattern=w; break;
        case 0x0386: pattern=A; tonos=true; break;
        case 0x03AC: pattern=a; tonos=true; break;
        case 0x0388: pattern=E; tonos=true; break;
        case 0x03AD: pattern=e; tonos=true; break;
        case 0x0389: pattern=H; tonos=true; break;
        case 0x03AE: pattern=h; tonos=true; break;
        case 0x038A: pattern=I; tonos=true; break;
        case 0x03AF: pattern=i; tonos=true; break;
        case 0x038C: pattern=O; tonos=true; break;
        case 0x03CC: pattern=o; tonos=true; break;
        case 0x038E: pattern=U; tonos=true; break;
        case 0x03CD: pattern=u; tonos=true; break;
        case 0x038F: pattern=W; tonos=true; break;
        case 0x03CE: pattern=w; tonos=true; break;
        case 0x03CA: pattern=i; diaeresis=true; break;
        case 0x03CB: pattern=u; diaeresis=true; break;
        case 0x0390: pattern=i; tonos=true; diaeresis=true; break;
        case 0x03B0: pattern=u; tonos=true; diaeresis=true; break;
        default: return false;
    }
    memset(rows, 0, 8);
    rows[0] = diaeresis ? 0x50 : (tonos ? 0x20 : 0x00);
    for (uint8_t row = 0; row < 7; ++row)
        rows[row + 1] = static_cast<uint8_t>(pattern[row] << 3);
    // The OLED renderer uses the bold Russian face for station names and
    // menu labels. Thicken Greek strokes by one pixel to match its weight.
    for (uint8_t row = 1; row < 8; ++row)
        rows[row] |= static_cast<uint8_t>(rows[row] >> 1);
    return true;
}
}  // namespace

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
    if (greekGlyph(codepoint, rows)) return true;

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
