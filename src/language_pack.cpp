#include "language_pack.h"

#include <ArduinoJson.h>
#include <FS.h>
#include <LittleFS.h>
#include <unzipLIB.h>

#include <stdio.h>
#include <string.h>

namespace InterRadioLanguagePacks {
namespace {

constexpr char ARCHIVE_PATH[] = "/language-upload.tmp";
constexpr char STAGING_PATH[] = "/.language-stage";
constexpr size_t MAX_ARCHIVE_BYTES = 256 * 1024;
constexpr size_t MAX_TOTAL_EXPANDED = 64 * 1024;
constexpr size_t MAX_MANIFEST_BYTES = 2048;
constexpr size_t MAX_STRINGS_BYTES = 24 * 1024;
constexpr size_t MAX_FONT_BYTES = 16 * 1024;
constexpr size_t EXTRACT_CHUNK_BYTES = 512;
constexpr size_t REQUIRED_FILES = 3;

enum class InstallState : uint8_t {
    Idle,
    Receiving,
    Processing,
    Installed,
    Failed
};

struct ArchiveEntry {
    char name[24];
    uint32_t size;
};

UNZIP zipReader;
File archiveUpload;
File extractedFile;
InstallState state = InstallState::Idle;
ArchiveEntry entries[REQUIRED_FILES] = {};
size_t entryCount = 0;
size_t currentEntry = 0;
size_t currentEntryBytes = 0;
size_t uploadedBytes = 0;
size_t expandedBytes = 0;
bool archiveOpened = false;
bool currentFileOpened = false;
String lastMessage = "Готово к установке языкового пакета.";
String lastLocale;
String lastVersion;
String lastDisplayName;

String escapeJson(const String& input) {
    String output;
    output.reserve(input.length() + 8);
    for (size_t i = 0; i < input.length(); ++i) {
        const char ch = input[i];
        if (ch == '"') output += "\\\"";
        else if (ch == '\\') output += "\\\\";
        else if (ch == '\n') output += "\\n";
        else if (ch == '\r') output += "\\r";
        else if (ch == '\t') output += "\\t";
        else if (static_cast<uint8_t>(ch) < 0x20) output += ' ';
        else output += ch;
    }
    return output;
}

bool isAllowedArchiveName(const char* name) {
    return strcmp(name, "manifest.json") == 0 ||
           strcmp(name, "strings.json") == 0 ||
           strcmp(name, "oled_font.bin") == 0;
}

const char* stageFilePath(const char* name) {
    if (strcmp(name, "manifest.json") == 0) return "/.language-stage/manifest.json";
    if (strcmp(name, "strings.json") == 0) return "/.language-stage/strings.json";
    return "/.language-stage/oled_font.bin";
}

void* zipOpenCallback(const char* filename, int32_t* size) {
    File* file = new File(LittleFS.open(filename, FILE_READ));
    if (file == nullptr || !*file) {
        delete file;
        return nullptr;
    }
    const size_t fileSize = file->size();
    if (fileSize > INT32_MAX) {
        file->close();
        delete file;
        return nullptr;
    }
    *size = static_cast<int32_t>(fileSize);
    return file;
}

void zipCloseCallback(void* opaque) {
    ZIPFILE* zipFile = static_cast<ZIPFILE*>(opaque);
    if (zipFile == nullptr || zipFile->fHandle == nullptr) return;
    File* file = static_cast<File*>(zipFile->fHandle);
    file->close();
    delete file;
    zipFile->fHandle = nullptr;
}

int32_t zipReadCallback(void* opaque, uint8_t* buffer, int32_t length) {
    ZIPFILE* zipFile = static_cast<ZIPFILE*>(opaque);
    if (zipFile == nullptr || zipFile->fHandle == nullptr || length < 0) return -1;
    File* file = static_cast<File*>(zipFile->fHandle);
    const int32_t count = static_cast<int32_t>(file->read(buffer, static_cast<size_t>(length)));
    if (count > 0) zipFile->iPos += count;
    return count;
}

int32_t zipSeekCallback(void* opaque, int32_t position, int type) {
    ZIPFILE* zipFile = static_cast<ZIPFILE*>(opaque);
    if (zipFile == nullptr || zipFile->fHandle == nullptr || position < 0) return -1;
    File* file = static_cast<File*>(zipFile->fHandle);
    int64_t target = position;
    if (type == SEEK_CUR) target += file->position();
    else if (type == SEEK_END) target += file->size();
    if (target < 0 || target > file->size()) return -1;
    if (!file->seek(static_cast<uint32_t>(target), SeekSet)) return -1;
    zipFile->iPos = static_cast<int32_t>(target);
    return 0;
}

void removeStagingFiles() {
    LittleFS.remove("/.language-stage/manifest.json");
    LittleFS.remove("/.language-stage/strings.json");
    LittleFS.remove("/.language-stage/oled_font.bin");
    LittleFS.rmdir(STAGING_PATH);
}

bool removeDirectoryTree(const String& path) {
    File directory = LittleFS.open(path, FILE_READ);
    if (!directory || !directory.isDirectory()) return false;

    // Collect paths first. Removing entries while iterating a LittleFS
    // directory can invalidate the iterator and leave older versions behind.
    String entries[8];
    bool directories[8] = {};
    size_t count = 0;
    File entry = directory.openNextFile();
    while (entry && count < 8) {
        String entryPath = entry.name();
        if (!entryPath.startsWith("/")) entryPath = path + "/" + entryPath;
        entries[count] = entryPath;
        directories[count] = entry.isDirectory();
        ++count;
        entry.close();
        entry = directory.openNextFile();
    }
    const bool overflow = static_cast<bool>(entry);
    if (entry) entry.close();
    directory.close();
    if (overflow) return false;

    for (size_t i = 0; i < count; ++i) {
        const bool removed = directories[i]
            ? removeDirectoryTree(entries[i])
            : LittleFS.remove(entries[i]);
        if (!removed) return false;
    }
    return LittleFS.rmdir(path);
}

void closeArchive() {
    if (currentFileOpened) {
        zipReader.closeCurrentFile();
        currentFileOpened = false;
    }
    if (extractedFile) extractedFile.close();
    if (archiveOpened) {
        zipReader.closeZIP();
        archiveOpened = false;
    }
}

void failInstall(const String& reason) {
    closeArchive();
    if (archiveUpload) archiveUpload.close();
    removeStagingFiles();
    LittleFS.remove(ARCHIVE_PATH);
    state = InstallState::Failed;
    lastMessage = reason;
}

bool validUtf8(const char* value) {
    if (value == nullptr) return false;
    const uint8_t* p = reinterpret_cast<const uint8_t*>(value);
    while (*p != 0) {
        if (*p <= 0x7F) {
            ++p;
            continue;
        }
        uint32_t codepoint = 0;
        size_t continuation = 0;
        if ((*p & 0xE0) == 0xC0) {
            codepoint = *p & 0x1F;
            continuation = 1;
            if (codepoint < 2) return false;
        } else if ((*p & 0xF0) == 0xE0) {
            codepoint = *p & 0x0F;
            continuation = 2;
        } else if ((*p & 0xF8) == 0xF0) {
            codepoint = *p & 0x07;
            continuation = 3;
        } else {
            return false;
        }
        ++p;
        for (size_t i = 0; i < continuation; ++i) {
            if (p[i] == 0 || (p[i] & 0xC0) != 0x80) return false;
            codepoint = (codepoint << 6) | (p[i] & 0x3F);
        }
        if ((continuation == 2 && codepoint < 0x800) ||
            (continuation == 3 && codepoint < 0x10000) ||
            codepoint > 0x10FFFF ||
            (codepoint >= 0xD800 && codepoint <= 0xDFFF)) {
            return false;
        }
        p += continuation;
    }
    return true;
}


bool appendUtf8(String& output, uint32_t codepoint) {
    if (codepoint == 0 || codepoint > 0x10FFFF ||
        (codepoint >= 0xD800 && codepoint <= 0xDFFF)) return false;
    if (codepoint <= 0x7F) {
        output += static_cast<char>(codepoint);
    } else if (codepoint <= 0x7FF) {
        output += static_cast<char>(0xC0 | (codepoint >> 6));
        output += static_cast<char>(0x80 | (codepoint & 0x3F));
    } else if (codepoint <= 0xFFFF) {
        output += static_cast<char>(0xE0 | (codepoint >> 12));
        output += static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F));
        output += static_cast<char>(0x80 | (codepoint & 0x3F));
    } else {
        output += static_cast<char>(0xF0 | (codepoint >> 18));
        output += static_cast<char>(0x80 | ((codepoint >> 12) & 0x3F));
        output += static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F));
        output += static_cast<char>(0x80 | (codepoint & 0x3F));
    }
    return true;
}

bool readJsonStringToken(const String& source, size_t& position, String& decoded) {
    if (position >= source.length() || source[position++] != '"') return false;
    decoded = "";
    while (position < source.length()) {
        const uint8_t ch = static_cast<uint8_t>(source[position++]);
        if (ch == '"') return true;
        if (ch < 0x20) return false;
        if (ch != '\\') {
            decoded += static_cast<char>(ch);
            continue;
        }
        if (position >= source.length()) return false;
        const char escape = source[position++];
        switch (escape) {
            case '"': decoded += '"'; break;
            case '\\': decoded += '\\'; break;
            case '/': decoded += '/'; break;
            case 'b': decoded += '\b'; break;
            case 'f': decoded += '\f'; break;
            case 'n': decoded += '\n'; break;
            case 'r': decoded += '\r'; break;
            case 't': decoded += '\t'; break;
            case 'u': {
                if (position + 4 > source.length()) return false;
                uint32_t codepoint = 0;
                for (size_t i = 0; i < 4; ++i) {
                    const char digit = source[position++];
                    codepoint <<= 4;
                    if (digit >= '0' && digit <= '9') codepoint |= digit - '0';
                    else if (digit >= 'a' && digit <= 'f') codepoint |= digit - 'a' + 10;
                    else if (digit >= 'A' && digit <= 'F') codepoint |= digit - 'A' + 10;
                    else return false;
                }
                if (codepoint >= 0xD800 && codepoint <= 0xDBFF) {
                    if (position + 6 > source.length() ||
                        source[position] != '\\' || source[position + 1] != 'u') return false;
                    position += 2;
                    uint32_t low = 0;
                    for (size_t i = 0; i < 4; ++i) {
                        const char digit = source[position++];
                        low <<= 4;
                        if (digit >= '0' && digit <= '9') low |= digit - '0';
                        else if (digit >= 'a' && digit <= 'f') low |= digit - 'a' + 10;
                        else if (digit >= 'A' && digit <= 'F') low |= digit - 'A' + 10;
                        else return false;
                    }
                    if (low < 0xDC00 || low > 0xDFFF) return false;
                    codepoint = 0x10000 + ((codepoint - 0xD800) << 10) + (low - 0xDC00);
                }
                if (!appendUtf8(decoded, codepoint)) return false;
                break;
            }
            default: return false;
        }
    }
    return false;
}

bool hasDuplicateStringKeys(const String& source) {
    size_t position = 0;
    auto skipWhitespace = [&]() {
        while (position < source.length() &&
               (source[position] == ' ' || source[position] == '\t' ||
                source[position] == '\r' || source[position] == '\n')) ++position;
    };

    String keys[128];
    size_t keyCount = 0;
    skipWhitespace();
    if (position >= source.length() || source[position++] != '{') return true;
    skipWhitespace();
    if (position < source.length() && source[position] == '}') {
        ++position;
        skipWhitespace();
        return position != source.length();
    }

    while (position < source.length()) {
        String key;
        if (!readJsonStringToken(source, position, key) || keyCount >= 128) return true;
        for (size_t i = 0; i < keyCount; ++i) {
            if (keys[i] == key) return true;
        }
        keys[keyCount++] = key;
        skipWhitespace();
        if (position >= source.length() || source[position++] != ':') return true;
        skipWhitespace();
        String value;
        if (!readJsonStringToken(source, position, value)) return true;
        skipWhitespace();
        if (position >= source.length()) return true;
        if (source[position] == '}') {
            ++position;
            skipWhitespace();
            return position != source.length();
        }
        if (source[position++] != ',') return true;
        skipWhitespace();
    }
    return true;
}

bool validLocale(const String& locale) {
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

bool validVersion(const String& version) {
    if (version.length() < 5 || version.length() > 32) return false;

    const int plusPosition = version.indexOf('+');
    if (plusPosition >= 0 && version.indexOf('+', plusPosition + 1) >= 0) return false;
    int dashPosition = version.indexOf('-');
    if (dashPosition >= 0 && plusPosition >= 0 && dashPosition > plusPosition) {
        dashPosition = -1;
    }

    size_t coreEnd = version.length();
    if (dashPosition >= 0 && static_cast<size_t>(dashPosition) < coreEnd) {
        coreEnd = static_cast<size_t>(dashPosition);
    }
    if (plusPosition >= 0 && static_cast<size_t>(plusPosition) < coreEnd) {
        coreEnd = static_cast<size_t>(plusPosition);
    }

    size_t componentStart = 0;
    for (size_t component = 0; component < 3; ++component) {
        size_t componentEnd = componentStart;
        while (componentEnd < coreEnd && version[componentEnd] >= '0' &&
               version[componentEnd] <= '9') ++componentEnd;
        if (componentEnd == componentStart ||
            (componentEnd - componentStart > 1 && version[componentStart] == '0')) return false;
        if (component < 2) {
            if (componentEnd >= coreEnd || version[componentEnd] != '.') return false;
            componentStart = componentEnd + 1;
        } else if (componentEnd != coreEnd) {
            return false;
        }
    }

    auto validIdentifiers = [&](size_t start, size_t end, bool prerelease) {
        if (start >= end) return false;
        size_t identifierStart = start;
        while (identifierStart < end) {
            size_t identifierEnd = identifierStart;
            bool numeric = true;
            while (identifierEnd < end && version[identifierEnd] != '.') {
                const char ch = version[identifierEnd];
                const bool alphanumeric =
                    (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') ||
                    (ch >= '0' && ch <= '9');
                if (!alphanumeric && ch != '-') return false;
                if (ch < '0' || ch > '9') numeric = false;
                ++identifierEnd;
            }
            if (identifierEnd == identifierStart ||
                (prerelease && numeric && identifierEnd - identifierStart > 1 &&
                 version[identifierStart] == '0')) return false;
            if (identifierEnd == end) break;
            identifierStart = identifierEnd + 1;
            if (identifierStart == end) return false;
        }
        return true;
    };

    if (dashPosition >= 0) {
        const size_t start = static_cast<size_t>(dashPosition) + 1;
        const size_t end = plusPosition >= 0 ? static_cast<size_t>(plusPosition)
                                             : version.length();
        if (!validIdentifiers(start, end, true)) return false;
    }
    if (plusPosition >= 0) {
        if (!validIdentifiers(static_cast<size_t>(plusPosition) + 1,
                              version.length(), false)) return false;
    }
    return true;
}

bool validateManifest(String& locale, String& version, String& displayName) {
    File file = LittleFS.open("/.language-stage/manifest.json", FILE_READ);
    if (!file || file.size() == 0 || file.size() > MAX_MANIFEST_BYTES) return false;

    JsonDocument document;
    const DeserializationError error = deserializeJson(document, file);
    file.close();
    if (error || !document.is<JsonObject>()) return false;

    const char* format = document["format"] | "";
    const int formatVersion = document["format_version"] | 0;
    const char* localeValue = document["locale"] | "";
    const char* displayValue = document["display_name"] | "";
    const char* versionValue = document["package_version"] | "";
    const int translationSchema = document["translation_schema"] | 0;
    const int fontFormat = document["oled_font_format"] | 0;

    if (strcmp(format, "interradio-language-pack") != 0 ||
        formatVersion != 1 || translationSchema != 1 || fontFormat != 1) {
        return false;
    }

    locale = localeValue;
    version = versionValue;
    displayName = displayValue;
    return validLocale(locale) && validVersion(version) &&
           displayName.length() > 0 && displayName.length() <= 48 &&
           validUtf8(displayName.c_str());
}

bool validateStrings() {
    File file = LittleFS.open("/.language-stage/strings.json", FILE_READ);
    if (!file || file.size() == 0 || file.size() > MAX_STRINGS_BYTES) return false;

    String raw;
    raw.reserve(file.size() + 1);
    while (file.available()) raw += static_cast<char>(file.read());
    file.close();
    if (hasDuplicateStringKeys(raw)) return false;

    JsonDocument document;
    const DeserializationError error = deserializeJson(document, raw);
    if (error || !document.is<JsonObject>()) return false;

    JsonObjectConst object = document.as<JsonObjectConst>();
    if (object.size() == 0 || object.size() > 128) return false;
    for (JsonPairConst pair : object) {
        const char* key = pair.key().c_str();
        JsonVariantConst value = pair.value();
        if (key == nullptr || key[0] == '\0' || !validUtf8(key) ||
            !value.is<const char*>()) return false;
        const char* text = value.as<const char*>();
        if (text == nullptr || !validUtf8(text) || strlen(text) > 512) return false;
    }
    return true;
}

bool validateFont() {
    File file = LittleFS.open("/.language-stage/oled_font.bin", FILE_READ);
    if (!file || file.size() < 9 || file.size() > MAX_FONT_BYTES) return false;

    uint8_t header[9];
    if (file.read(header, sizeof(header)) != sizeof(header)) {
        file.close();
        return false;
    }
    const uint16_t glyphCount =
        static_cast<uint16_t>(header[7]) |
        (static_cast<uint16_t>(header[8]) << 8);
    const size_t expectedSize = 9 + static_cast<size_t>(glyphCount) * 12;
    if (memcmp(header, "IRF1", 4) != 0 || header[4] != 1 ||
        header[5] != 6 || header[6] != 8 ||
        glyphCount == 0 || glyphCount > 512 || file.size() != expectedSize) {
        file.close();
        return false;
    }

    uint32_t previousCodepoint = 0;
    uint8_t record[12];
    for (uint16_t i = 0; i < glyphCount; ++i) {
        if (file.read(record, sizeof(record)) != sizeof(record)) {
            file.close();
            return false;
        }
        const uint32_t codepoint =
            static_cast<uint32_t>(record[0]) |
            (static_cast<uint32_t>(record[1]) << 8) |
            (static_cast<uint32_t>(record[2]) << 16) |
            (static_cast<uint32_t>(record[3]) << 24);
        bool invalidBitmapRow = false;
        for (size_t row = 4; row < sizeof(record); ++row) {
            if ((record[row] & 0x03) != 0) invalidBitmapRow = true;
        }
        if (codepoint > 0x10FFFF ||
            (codepoint >= 0xD800 && codepoint <= 0xDFFF) ||
            (i > 0 && codepoint <= previousCodepoint) || invalidBitmapRow) {
            file.close();
            return false;
        }
        previousCodepoint = codepoint;
    }
    file.close();
    return true;
}

bool validateAndInstall() {
    String locale;
    String version;
    String displayName;
    if (!validateManifest(locale, version, displayName)) {
        failInstall("Пакет отклонён: manifest.json не соответствует схеме InterRadio v1.");
        return false;
    }
    if (!validateStrings()) {
        failInstall("Пакет отклонён: strings.json содержит некорректный JSON или UTF-8.");
        return false;
    }
    if (!validateFont()) {
        failInstall("Пакет отклонён: oled_font.bin имеет неверный формат или записи.");
        return false;
    }

    if (!LittleFS.exists("/languages")) LittleFS.mkdir("/languages");
    const String localePath = String("/languages/") + locale;
    if (!LittleFS.exists(localePath)) LittleFS.mkdir(localePath);
    const String destination = localePath + "/" + version;
    if (LittleFS.exists(destination)) {
        failInstall("Эта версия языкового пакета уже установлена.");
        return false;
    }
    if (!LittleFS.rename(STAGING_PATH, destination)) {
        failInstall("Не удалось атомарно переместить проверенный пакет в каталог языков.");
        return false;
    }

    // Keep only the newly installed version for this locale.
    String obsoletePaths[32];
    size_t obsoleteCount = 0;
    {
        File localeDirectory = LittleFS.open(localePath, FILE_READ);
        if (localeDirectory && localeDirectory.isDirectory()) {
            File packageDirectory = localeDirectory.openNextFile();
            while (packageDirectory && obsoleteCount < 32) {
                if (packageDirectory.isDirectory()) {
                    String packagePath = packageDirectory.name();
                    if (!packagePath.startsWith("/")) packagePath = localePath + "/" + packagePath;
                    if (packagePath != destination) obsoletePaths[obsoleteCount++] = packagePath;
                }
                packageDirectory.close();
                packageDirectory = localeDirectory.openNextFile();
            }
            if (packageDirectory) packageDirectory.close();
            localeDirectory.close();
        }
    }

    bool obsoleteRemovalFailed = false;
    for (size_t i = 0; i < obsoleteCount; ++i) {
        if (!removeDirectoryTree(obsoletePaths[i])) obsoleteRemovalFailed = true;
    }

    LittleFS.remove(ARCHIVE_PATH);
    lastLocale = locale;
    lastVersion = version;
    lastDisplayName = displayName;
    lastMessage = String("Пакет ") + displayName + " (" + locale + "), версия " +
                  version + ", успешно проверен и установлен.";
    if (obsoleteRemovalFailed) {
        lastMessage += " Внимание: не все старые версии удалось удалить.";
    }
    state = InstallState::Installed;
    return true;
}

bool prepareArchive() {
    removeStagingFiles();
    if (!LittleFS.mkdir(STAGING_PATH)) {
        failInstall("Не удалось подготовить временный каталог установки.");
        return false;
    }

    if (zipReader.openZIP(ARCHIVE_PATH, zipOpenCallback, zipCloseCallback,
                          zipReadCallback, zipSeekCallback) != UNZ_OK) {
        failInstall("Загруженный файл не является корректным ZIP-архивом.");
        return false;
    }
    archiveOpened = true;

    if (zipReader.gotoFirstFile() != UNZ_OK) {
        failInstall("ZIP-архив пуст или не содержит корректного каталога.");
        return false;
    }

    entryCount = 0;
    expandedBytes = 0;
    int result = UNZ_OK;
    while (result == UNZ_OK) {
        unz_file_info info = {};
        char name[UNZ_MAXFILENAMEINZIP + 1] = {};
        if (zipReader.getFileInfo(&info, name, sizeof(name), nullptr, 0,
                                  nullptr, 0) != UNZ_OK) {
            failInstall("Не удалось прочитать запись ZIP-каталога.");
            return false;
        }
        if (entryCount >= REQUIRED_FILES || !isAllowedArchiveName(name) ||
            strchr(name, '/') != nullptr || strchr(name, '\\') != nullptr ||
            (info.flag & ~static_cast<uint32_t>(0x080E)) != 0 ||
            info.version_needed > 20 ||
            (info.compression_method != 0 && info.compression_method != 8) ||
            info.uncompressed_size == 0 ||
            info.uncompressed_size > MAX_TOTAL_EXPANDED ||
            info.compressed_size > MAX_ARCHIVE_BYTES) {
            failInstall("ZIP содержит запрещённую запись, путь, метод сжатия или размер.");
            return false;
        }

        const uint32_t unixMode = static_cast<uint32_t>(info.external_fa >> 16);
        const uint32_t fileType = unixMode & 0170000;
        if (fileType != 0 && fileType != 0100000) {
            failInstall("ZIP содержит не обычный файл (например, ссылку или каталог).");
            return false;
        }

        for (size_t i = 0; i < entryCount; ++i) {
            if (strcmp(entries[i].name, name) == 0) {
                failInstall("ZIP содержит повторяющееся имя файла.");
                return false;
            }
        }

        size_t limit = MAX_FONT_BYTES;
        if (strcmp(name, "manifest.json") == 0) limit = MAX_MANIFEST_BYTES;
        else if (strcmp(name, "strings.json") == 0) limit = MAX_STRINGS_BYTES;
        if (info.uncompressed_size > limit ||
            expandedBytes + info.uncompressed_size > MAX_TOTAL_EXPANDED) {
            failInstall("Распакованный пакет превышает допустимый размер.");
            return false;
        }

        snprintf(entries[entryCount].name, sizeof(entries[entryCount].name), "%s", name);
        entries[entryCount].size = static_cast<uint32_t>(info.uncompressed_size);
        expandedBytes += info.uncompressed_size;
        ++entryCount;
        result = zipReader.gotoNextFile();
    }

    if (result != UNZ_END_OF_LIST_OF_FILE || entryCount != REQUIRED_FILES) {
        failInstall("ZIP должен содержать ровно manifest.json, strings.json и oled_font.bin.");
        return false;
    }

    if (zipReader.gotoFirstFile() != UNZ_OK) {
        failInstall("Не удалось вернуться к первой записи ZIP.");
        return false;
    }
    currentEntry = 0;
    currentEntryBytes = 0;
    return true;
}

bool openCurrentEntry() {
    unz_file_info info = {};
    char name[UNZ_MAXFILENAMEINZIP + 1] = {};
    if (zipReader.getFileInfo(&info, name, sizeof(name), nullptr, 0,
                              nullptr, 0) != UNZ_OK ||
        zipReader.openCurrentFile() != UNZ_OK) {
        failInstall("Не удалось открыть файл внутри ZIP.");
        return false;
    }
    currentFileOpened = true;
    currentEntryBytes = 0;
    extractedFile = LittleFS.open(stageFilePath(name), FILE_WRITE);
    if (!extractedFile) {
        failInstall("Не удалось создать файл во временном каталоге LittleFS.");
        return false;
    }
    return true;
}

}  // namespace

void begin() {
    LittleFS.remove(ARCHIVE_PATH);
    removeStagingFiles();
}

bool uploadStart(const String& filename, String& error) {
    if (state == InstallState::Receiving || state == InstallState::Processing) {
        error = "Установка языкового пакета уже выполняется.";
        return false;
    }
    String lower = filename;
    lower.toLowerCase();
    if (!lower.endsWith(".zip")) {
        error = "Выберите ZIP-файл языкового пакета.";
        return false;
    }
    closeArchive();
    removeStagingFiles();
    LittleFS.remove(ARCHIVE_PATH);
    archiveUpload = LittleFS.open(ARCHIVE_PATH, FILE_WRITE);
    if (!archiveUpload) {
        error = "Не удалось создать временный файл загрузки в LittleFS.";
        return false;
    }

    uploadedBytes = 0;
    expandedBytes = 0;
    entryCount = 0;
    archiveOpened = false;
    currentFileOpened = false;
    state = InstallState::Receiving;
    lastMessage = "Приём ZIP-пакета...";
    lastLocale = "";
    lastVersion = "";
    lastDisplayName = "";
    return true;
}

bool uploadWrite(const uint8_t* data, size_t length, String& error) {
    if (state != InstallState::Receiving || !archiveUpload) {
        error = "Загрузка пакета не была начата.";
        return false;
    }
    if (length == 0 || uploadedBytes + length > MAX_ARCHIVE_BYTES) {
        error = "ZIP-архив превышает ограничение 256 КиБ.";
        return false;
    }
    const size_t written = archiveUpload.write(data, length);
    if (written != length) {
        error = "Ошибка записи ZIP-архива в LittleFS.";
        return false;
    }
    uploadedBytes += written;
    return true;
}

bool uploadFinish(String& error) {
    if (state != InstallState::Receiving || !archiveUpload) {
        error = "Нет активной загрузки языкового пакета.";
        return false;
    }
    archiveUpload.flush();
    archiveUpload.close();
    if (uploadedBytes < 22) {
        error = "Загруженный ZIP-файл слишком мал.";
        failInstall(error);
        return false;
    }
    state = InstallState::Processing;
    lastMessage = "Архив получен. Проверяем каталог и распаковываем файлы...";
    return true;
}

void uploadAbort() {
    if (archiveUpload) archiveUpload.close();
    if (state == InstallState::Receiving) {
        LittleFS.remove(ARCHIVE_PATH);
        state = InstallState::Failed;
        lastMessage = "Загрузка языкового пакета прервана.";
    }
}

bool removeLocale(const String& locale, String& error) {
    if (!validLocale(locale) || locale == "ru-RU") {
        error = "Нельзя удалить встроенный язык или некорректную локаль.";
        return false;
    }
    if (state == InstallState::Receiving || state == InstallState::Processing) {
        error = "Нельзя удалять языковой пакет во время установки.";
        return false;
    }

    const String path = String("/languages/") + locale;
    if (!LittleFS.exists(path)) {
        error = "Установленный пакет для этой локали не найден.";
        return false;
    }
    if (!removeDirectoryTree(path)) {
        error = "Не удалось полностью удалить каталог языкового пакета.";
        return false;
    }

    lastLocale = "";
    lastVersion = "";
    lastDisplayName = "";
    lastMessage = String("Языковой пакет ") + locale + " удалён.";
    state = InstallState::Idle;
    return true;
}

void service() {
    if (state != InstallState::Processing) return;

    if (!archiveOpened) {
        if (!prepareArchive()) return;
        if (!openCurrentEntry()) return;
        return;
    }

    uint8_t buffer[EXTRACT_CHUNK_BYTES];
    const int count = zipReader.readCurrentFile(buffer, sizeof(buffer));
    if (count < 0) {
        failInstall("Ошибка распаковки ZIP-записи.");
        return;
    }
    if (count > 0) {
        if (currentEntryBytes + static_cast<size_t>(count) > entries[currentEntry].size ||
            expandedBytes > MAX_TOTAL_EXPANDED) {
            failInstall("Распакованный файл превысил объявленный размер.");
            return;
        }
        if (extractedFile.write(buffer, static_cast<size_t>(count)) !=
            static_cast<size_t>(count)) {
            failInstall("Ошибка записи распакованного файла в LittleFS.");
            return;
        }
        currentEntryBytes += static_cast<size_t>(count);
        delay(0);
        return;
    }

    if (extractedFile) {
        extractedFile.flush();
        extractedFile.close();
    }
    if (zipReader.closeCurrentFile() != UNZ_OK ||
        currentEntryBytes != entries[currentEntry].size) {
        currentFileOpened = false;
        failInstall("Контрольная сумма или размер ZIP-файла не совпадает.");
        return;
    }
    currentFileOpened = false;
    ++currentEntry;
    if (currentEntry < entryCount) {
        if (zipReader.gotoNextFile() != UNZ_OK || !openCurrentEntry()) return;
        return;
    }

    zipReader.closeZIP();
    archiveOpened = false;
    validateAndInstall();
}

String statusJson() {
    const char* stateName = "idle";
    if (state == InstallState::Receiving) stateName = "receiving";
    else if (state == InstallState::Processing) stateName = "processing";
    else if (state == InstallState::Installed) stateName = "installed";
    else if (state == InstallState::Failed) stateName = "failed";

    String installed = "[";
    bool first = true;
    File root = LittleFS.open("/languages", FILE_READ);
    if (root && root.isDirectory()) {
        File localeDirectory = root.openNextFile();
        while (localeDirectory) {
            if (localeDirectory.isDirectory()) {
                String localePath = localeDirectory.name();
                if (!localePath.startsWith("/")) localePath = String("/languages/") + localePath;
                File packageDirectory = localeDirectory.openNextFile();
                while (packageDirectory) {
                    if (packageDirectory.isDirectory()) {
                        String packagePath = packageDirectory.name();
                        if (!packagePath.startsWith("/")) packagePath = localePath + "/" + packagePath;
                        File manifest = LittleFS.open(packagePath + "/manifest.json", FILE_READ);
                        if (manifest) {
                            JsonDocument document;
                            const DeserializationError error = deserializeJson(document, manifest);
                            manifest.close();
                            if (!error && document.is<JsonObject>()) {
                                const char* locale = document["locale"] | "";
                                const char* version = document["package_version"] | "";
                                const char* displayName = document["display_name"] | "";
                                if (validLocale(locale) && validVersion(version) &&
                                    displayName[0] != '\0') {
                                    if (!first) installed += ",";
                                    first = false;
                                    installed += "{\"locale\":\"" + escapeJson(locale) + "\"";
                                    installed += ",\"version\":\"" + escapeJson(version) + "\"";
                                    installed += ",\"displayName\":\"" + escapeJson(displayName) + "\"}";
                                }
                            }
                        }
                    }
                    packageDirectory.close();
                    packageDirectory = localeDirectory.openNextFile();
                }
            }
            localeDirectory.close();
            localeDirectory = root.openNextFile();
        }
    }
    if (root) root.close();
    installed += "]";

    String json = "{\"state\":\"";
    json += stateName;
    json += "\",\"message\":\"" + escapeJson(lastMessage) + "\"";
    json += ",\"locale\":\"" + escapeJson(lastLocale) + "\"";
    json += ",\"version\":\"" + escapeJson(lastVersion) + "\"";
    json += ",\"displayName\":\"" + escapeJson(lastDisplayName) + "\"";
    json += ",\"uploadedBytes\":" + String(uploadedBytes);
    json += ",\"installed\":" + installed;
    json += "}";
    return json;
}

}  // namespace InterRadioLanguagePacks
