#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>
#include <FS.h>

#include <stdint.h>

namespace InterRadioStations {

constexpr uint16_t CATALOG_SCHEMA_VERSION = 1;
constexpr size_t MAX_FOLDERS = 32;
constexpr size_t MAX_STATIONS = 128;
constexpr char CATALOG_PATH[] = "/stations.json";
constexpr char CATALOG_TEMP_PATH[] = "/stations.json.tmp";
constexpr char CATALOG_BACKUP_PATH[] = "/stations.json.bak";
constexpr char DEFAULT_STREAM_URL[] =
    "https://nashe1.hostingradio.ru:80/nashe-128.mp3";

struct Folder {
    uint32_t id = 0;
    String name;
};

struct Station {
    uint32_t id = 0;
    uint32_t folderId = 0;
    String name;
    String url;
};

// A blank user-defined station name is valid. Its display name is resolved
// from the stream's station_name metadata, falling back to the stream URL.
inline String displayName(const Station& station,
                          const String& streamStationName) {
    if (station.name.length() > 0) return station.name;
    if (streamStationName.length() > 0) return streamStationName;
    return station.url;
}

class Catalog {
 public:
    bool begin(fs::FS& filesystem) {
        filesystem_ = &filesystem;
        // Recover the last committed catalog if power was lost between the
        // backup and replacement renames of a previous save.
        if (!filesystem_->exists(CATALOG_PATH) &&
            filesystem_->exists(CATALOG_BACKUP_PATH)) {
            if (!filesystem_->rename(CATALOG_BACKUP_PATH, CATALOG_PATH)) {
                return false;
            }
        }
        if (!filesystem_->exists(CATALOG_PATH)) {
            initializeDefaults();
            return save();
        }
        const bool loaded = load();
        if (loaded) filesystem_->remove(CATALOG_BACKUP_PATH);
        return loaded;
    }

    bool ready() const { return ready_; }

    size_t folderCount() const { return folderCount_; }
    size_t stationCount() const { return stationCount_; }

    const Folder* folderAt(size_t index) const {
        return index < folderCount_ ? &folders_[index] : nullptr;
    }

    const Station* stationAt(size_t index) const {
        return index < stationCount_ ? &stations_[index] : nullptr;
    }

    const Folder* findFolder(uint32_t id) const {
        for (size_t i = 0; i < folderCount_; ++i) {
            if (folders_[i].id == id) return &folders_[i];
        }
        return nullptr;
    }

    const Station* findStation(uint32_t id) const {
        for (size_t i = 0; i < stationCount_; ++i) {
            if (stations_[i].id == id) return &stations_[i];
        }
        return nullptr;
    }

    uint32_t currentFolderId() const { return currentFolderId_; }
    uint32_t currentStationId() const { return currentStationId_; }

    bool setCurrentFolder(uint32_t id) {
        if (findFolder(id) == nullptr) return false;
        const uint32_t previous = currentFolderId_;
        currentFolderId_ = id;
        if (!save()) {
            currentFolderId_ = previous;
            return false;
        }
        return true;
    }

    bool setCurrentStation(uint32_t id) {
        const Station* station = findStation(id);
        if (station == nullptr) return false;
        const uint32_t previousFolder = currentFolderId_;
        const uint32_t previousStation = currentStationId_;
        currentFolderId_ = station->folderId;
        currentStationId_ = id;
        if (!save()) {
            currentFolderId_ = previousFolder;
            currentStationId_ = previousStation;
            return false;
        }
        return true;
    }

    bool addFolder(const String& name, uint32_t& createdId) {
        if (folderCount_ >= MAX_FOLDERS || name.length() == 0) return false;
        Folder item;
        item.id = nextFolderId_++;
        item.name = name;
        folders_[folderCount_++] = item;
        if (!save()) { --folderCount_; --nextFolderId_; return false; }
        createdId = item.id;
        return true;
    }

    bool renameFolder(uint32_t id, const String& name) {
        if (name.length() == 0) return false;
        for (size_t i = 0; i < folderCount_; ++i) {
            if (folders_[i].id == id) {
                const String previous = folders_[i].name;
                folders_[i].name = name;
                if (!save()) { folders_[i].name = previous; return false; }
                return true;
            }
        }
        return false;
    }

    bool addStation(uint32_t folderId, const String& name,
                    const String& url, uint32_t& createdId) {
        if (findFolder(folderId) == nullptr || url.length() == 0 ||
            stationCount_ >= MAX_STATIONS) return false;
        Station item;
        item.id = nextStationId_++;
        item.folderId = folderId;
        item.name = name;
        item.url = url;
        stations_[stationCount_++] = item;
        if (!save()) { --stationCount_; --nextStationId_; return false; }
        createdId = item.id;
        return true;
    }

    bool updateStation(uint32_t id, const String& name, const String& url) {
        if (url.length() == 0) return false;
        for (size_t i = 0; i < stationCount_; ++i) {
            if (stations_[i].id == id) {
                const Station previous = stations_[i];
                stations_[i].name = name;
                stations_[i].url = url;
                if (!save()) { stations_[i] = previous; return false; }
                return true;
            }
        }
        return false;
    }

    bool deleteStation(uint32_t id) {
        size_t index = stationCount_;
        for (size_t i = 0; i < stationCount_; ++i)
            if (stations_[i].id == id) { index = i; break; }
        if (index == stationCount_) return false;
        const size_t oldCount = stationCount_;
        const uint32_t oldCurrent = currentStationId_;
        for (size_t i = 0; i < oldCount; ++i) stationBackup_[i] = stations_[i];
        for (size_t i = index + 1; i < stationCount_; ++i)
            stations_[i - 1] = stations_[i];
        --stationCount_;
        if (currentStationId_ == id) currentStationId_ = 0;
        if (!save()) {
            stationCount_ = oldCount;
            currentStationId_ = oldCurrent;
            for (size_t i = 0; i < oldCount; ++i) stations_[i] = stationBackup_[i];
            return false;
        }
        return true;
    }

    bool moveStation(uint32_t stationId, uint32_t folderId) {
        if (findFolder(folderId) == nullptr) return false;
        for (size_t i = 0; i < stationCount_; ++i) {
            if (stations_[i].id == stationId) {
                const uint32_t previous = stations_[i].folderId;
                stations_[i].folderId = folderId;
                if (!save()) { stations_[i].folderId = previous; return false; }
                return true;
            }
        }
        return false;
    }

    bool reorderStation(uint32_t stationId, int direction) {
        if (direction != -1 && direction != 1) return false;
        size_t index = stationCount_;
        for (size_t i = 0; i < stationCount_; ++i)
            if (stations_[i].id == stationId) { index = i; break; }
        if (index == stationCount_) return false;
        int target = static_cast<int>(index) + direction;
        while (target >= 0 && target < static_cast<int>(stationCount_) &&
               stations_[target].folderId != stations_[index].folderId) {
            target += direction;
        }
        if (target < 0 || target >= static_cast<int>(stationCount_)) return false;
        Station temporary = stations_[index];
        stations_[index] = stations_[target];
        stations_[target] = temporary;
        if (!save()) {
            temporary = stations_[index];
            stations_[index] = stations_[target];
            stations_[target] = temporary;
            return false;
        }
        return true;
    }

    bool reorderFolder(uint32_t folderId, int direction) {
        if (direction != -1 && direction != 1) return false;
        size_t index = folderCount_;
        for (size_t i = 0; i < folderCount_; ++i)
            if (folders_[i].id == folderId) { index = i; break; }
        if (index == folderCount_) return false;
        const int target = static_cast<int>(index) + direction;
        if (target < 0 || target >= static_cast<int>(folderCount_)) return false;
        Folder temporary = folders_[index];
        folders_[index] = folders_[target];
        folders_[target] = temporary;
        if (!save()) {
            temporary = folders_[index];
            folders_[index] = folders_[target];
            folders_[target] = temporary;
            return false;
        }
        return true;
    }

    // action: "move" transfers stations to targetFolderId;
    // "new" creates newFolderName and transfers stations there;
    // "delete" removes the folder and all its stations explicitly.
    bool deleteFolder(uint32_t folderId, const String& action,
                      uint32_t targetFolderId, const String& newFolderName) {
        if (folderCount_ <= 1) return false;
        size_t folderIndex = folderCount_;
        for (size_t i = 0; i < folderCount_; ++i)
            if (folders_[i].id == folderId) { folderIndex = i; break; }
        if (folderIndex == folderCount_) return false;

        uint32_t destination = 0;
        bool removeStations = false;
        if (action == "move") {
            if (targetFolderId == folderId || findFolder(targetFolderId) == nullptr)
                return false;
            destination = targetFolderId;
        } else if (action == "new") {
            if (newFolderName.length() == 0 || folderCount_ >= MAX_FOLDERS)
                return false;
            destination = nextFolderId_++;
            folders_[folderCount_].id = destination;
            folders_[folderCount_].name = newFolderName;
            ++folderCount_;
        } else if (action == "delete") {
            removeStations = true;
        } else {
            return false;
        }

        // Backups live in the catalog object rather than on the small loop-task stack.
        
        const size_t oldFolderCount = folderCount_ -
            ((action == "new") ? 1U : 0U);
        const size_t oldStationCount = stationCount_;
        const uint32_t oldNextFolderId = nextFolderId_ -
            ((action == "new") ? 1U : 0U);
        const uint32_t oldCurrentFolder = currentFolderId_;
        const uint32_t oldCurrentStation = currentStationId_;
        for (size_t i = 0; i < oldFolderCount; ++i) folderBackup_[i] = folders_[i];
        for (size_t i = 0; i < oldStationCount; ++i) stationBackup_[i] = stations_[i];

        if (removeStations) {
            size_t write = 0;
            for (size_t i = 0; i < stationCount_; ++i) {
                if (stations_[i].folderId == folderId) continue;
                if (write != i) stations_[write] = stations_[i];
                ++write;
            }
            stationCount_ = write;
            if (findStation(currentStationId_) == nullptr) currentStationId_ = 0;
        } else {
            for (size_t i = 0; i < stationCount_; ++i)
                if (stations_[i].folderId == folderId)
                    stations_[i].folderId = destination;
        }

        for (size_t i = folderIndex + 1; i < folderCount_; ++i)
            folders_[i - 1] = folders_[i];
        --folderCount_;
        if (currentFolderId_ == folderId) currentFolderId_ = folders_[0].id;

        if (!save()) {
            folderCount_ = oldFolderCount;
            stationCount_ = oldStationCount;
            nextFolderId_ = oldNextFolderId;
            currentFolderId_ = oldCurrentFolder;
            currentStationId_ = oldCurrentStation;
            for (size_t i = 0; i < oldFolderCount; ++i) folders_[i] = folderBackup_[i];
            for (size_t i = 0; i < oldStationCount; ++i) stations_[i] = stationBackup_[i];
            return false;
        }
        return true;
    }

    // Persist the current in-memory catalog. Mutations added by later stages
    // use this single validated storage path.
    bool save() {
        if (filesystem_ == nullptr || !validateInMemory()) return false;

        JsonDocument document;
        document["schemaVersion"] = CATALOG_SCHEMA_VERSION;
        document["nextFolderId"] = nextFolderId_;
        document["nextStationId"] = nextStationId_;
        document["currentFolderId"] = currentFolderId_;
        document["currentStationId"] = currentStationId_;

        JsonArray folderArray = document["folders"].to<JsonArray>();
        for (size_t i = 0; i < folderCount_; ++i) {
            JsonObject item = folderArray.add<JsonObject>();
            item["id"] = folders_[i].id;
            item["name"] = folders_[i].name;
        }

        JsonArray stationArray = document["stations"].to<JsonArray>();
        for (size_t i = 0; i < stationCount_; ++i) {
            JsonObject item = stationArray.add<JsonObject>();
            item["id"] = stations_[i].id;
            item["folderId"] = stations_[i].folderId;
            item["name"] = stations_[i].name;
            item["url"] = stations_[i].url;
        }

        filesystem_->remove(CATALOG_TEMP_PATH);
        File temporary = filesystem_->open(CATALOG_TEMP_PATH, "w");
        if (!temporary) return false;
        const size_t written = serializeJson(document, temporary);
        temporary.flush();
        temporary.close();
        if (written == 0) {
            filesystem_->remove(CATALOG_TEMP_PATH);
            return false;
        }

        // Keep the previous valid file until the replacement has been fully
        // written. Recover it if the final rename fails.
        filesystem_->remove(CATALOG_BACKUP_PATH);
        const bool hadOriginal = filesystem_->exists(CATALOG_PATH);
        if (hadOriginal &&
            !filesystem_->rename(CATALOG_PATH, CATALOG_BACKUP_PATH)) {
            filesystem_->remove(CATALOG_TEMP_PATH);
            return false;
        }
        if (!filesystem_->rename(CATALOG_TEMP_PATH, CATALOG_PATH)) {
            if (hadOriginal) {
                filesystem_->rename(CATALOG_BACKUP_PATH, CATALOG_PATH);
            }
            filesystem_->remove(CATALOG_TEMP_PATH);
            return false;
        }
        filesystem_->remove(CATALOG_BACKUP_PATH);
        ready_ = true;
        return true;
    }


    // Replace the complete catalog from a JSON file only after validating the
    // entire document. Existing in-memory data is restored if persistence fails.
    bool importFromFile(fs::FS& filesystem, const char* path) {
        File file = filesystem.open(path, "r");
        if (!file) return false;

        JsonDocument document;
        const DeserializationError error = deserializeJson(document, file);
        file.close();
        if (error || document["schemaVersion"] != CATALOG_SCHEMA_VERSION) {
            return false;
        }

        JsonArrayConst folderArray = document["folders"].as<JsonArrayConst>();
        JsonArrayConst stationArray = document["stations"].as<JsonArrayConst>();
        if (folderArray.isNull() || stationArray.isNull() ||
            folderArray.size() == 0 || folderArray.size() > MAX_FOLDERS ||
            stationArray.size() > MAX_STATIONS ||
            !document["nextFolderId"].is<uint32_t>() ||
            !document["nextStationId"].is<uint32_t>() ||
            !document["currentFolderId"].is<uint32_t>() ||
            !document["currentStationId"].is<uint32_t>()) {
            return false;
        }

        // Validate all fields and references before touching the live catalog.
        const auto hasControlCharacters = [](const String& value) {
            for (size_t i = 0; i < value.length(); ++i) {
                const uint8_t ch = static_cast<uint8_t>(value[i]);
                if (ch < 0x20 || ch == 0x7F) return true;
            }
            return false;
        };
        uint32_t maxFolderId = 0;
        for (size_t i = 0; i < folderArray.size(); ++i) {
            JsonObjectConst item = folderArray[i];
            if (!item["id"].is<uint32_t>() ||
                !item["name"].is<const char*>()) return false;
            const uint32_t id = item["id"].as<uint32_t>();
            const String name = item["name"].as<const char*>();
            if (id == 0 || name.length() == 0 || name.length() > 48 ||\n                hasControlCharacters(name)) return false;
            if (id > maxFolderId) maxFolderId = id;
            for (size_t j = 0; j < i; ++j) {
                if (folderArray[j]["id"].as<uint32_t>() == id) return false;
            }
        }

        uint32_t maxStationId = 0;
        for (size_t i = 0; i < stationArray.size(); ++i) {
            JsonObjectConst item = stationArray[i];
            if (!item["id"].is<uint32_t>() ||
                !item["folderId"].is<uint32_t>() ||
                !item["name"].is<const char*>() ||
                !item["url"].is<const char*>()) return false;
            const uint32_t id = item["id"].as<uint32_t>();
            const uint32_t folderId = item["folderId"].as<uint32_t>();
            const String name = item["name"].as<const char*>();
            const String url = item["url"].as<const char*>();
            if (id == 0 || name.length() > 96 || url.length() == 0 ||
                url.length() > 512 || hasControlCharacters(name) ||
                hasControlCharacters(url) ||
                !(url.startsWith("http://") || url.startsWith("https://"))) {
                return false;
            }
            bool folderFound = false;
            for (JsonObjectConst folder : folderArray) {
                if (folder["id"].as<uint32_t>() == folderId) {
                    folderFound = true;
                    break;
                }
            }
            if (!folderFound) return false;
            if (id > maxStationId) maxStationId = id;
            for (size_t j = 0; j < i; ++j) {
                if (stationArray[j]["id"].as<uint32_t>() == id) return false;
            }
        }

        const uint32_t newNextFolderId = document["nextFolderId"].as<uint32_t>();
        const uint32_t newNextStationId = document["nextStationId"].as<uint32_t>();
        const uint32_t newCurrentFolderId = document["currentFolderId"].as<uint32_t>();
        const uint32_t newCurrentStationId = document["currentStationId"].as<uint32_t>();
        if (newNextFolderId == 0 || newNextStationId == 0 ||
            newNextFolderId <= maxFolderId || newNextStationId <= maxStationId) {
            return false;
        }

        bool currentFolderFound = false;
        for (JsonObjectConst folder : folderArray) {
            if (folder["id"].as<uint32_t>() == newCurrentFolderId) {
                currentFolderFound = true;
                break;
            }
        }
        if (!currentFolderFound) return false;
        if (newCurrentStationId != 0) {
            bool currentStationFound = false;
            for (JsonObjectConst station : stationArray) {
                if (station["id"].as<uint32_t>() == newCurrentStationId) {
                    currentStationFound = true;
                    break;
                }
            }
            if (!currentStationFound) return false;
        }

        const size_t oldFolderCount = folderCount_;
        const size_t oldStationCount = stationCount_;
        const uint32_t oldNextFolderId = nextFolderId_;
        const uint32_t oldNextStationId = nextStationId_;
        const uint32_t oldCurrentFolderId = currentFolderId_;
        const uint32_t oldCurrentStationId = currentStationId_;
        for (size_t i = 0; i < oldFolderCount; ++i) folderBackup_[i] = folders_[i];
        for (size_t i = 0; i < oldStationCount; ++i) stationBackup_[i] = stations_[i];

        folderCount_ = 0;
        stationCount_ = 0;
        for (JsonObjectConst item : folderArray) {
            Folder& folder = folders_[folderCount_++];
            folder.id = item["id"].as<uint32_t>();
            folder.name = item["name"].as<const char*>();
        }
        for (JsonObjectConst item : stationArray) {
            Station& station = stations_[stationCount_++];
            station.id = item["id"].as<uint32_t>();
            station.folderId = item["folderId"].as<uint32_t>();
            station.name = item["name"].as<const char*>();
            station.url = item["url"].as<const char*>();
        }
        nextFolderId_ = newNextFolderId;
        nextStationId_ = newNextStationId;
        currentFolderId_ = newCurrentFolderId;
        currentStationId_ = newCurrentStationId;

        if (!validateInMemory() || !save()) {
            folderCount_ = oldFolderCount;
            stationCount_ = oldStationCount;
            nextFolderId_ = oldNextFolderId;
            nextStationId_ = oldNextStationId;
            currentFolderId_ = oldCurrentFolderId;
            currentStationId_ = oldCurrentStationId;
            for (size_t i = 0; i < oldFolderCount; ++i) folders_[i] = folderBackup_[i];
            for (size_t i = 0; i < oldStationCount; ++i) stations_[i] = stationBackup_[i];
            return false;
        }
        return true;
    }

 private:
    fs::FS* filesystem_ = nullptr;
    Folder folders_[MAX_FOLDERS];
    Station stations_[MAX_STATIONS];
    Folder folderBackup_[MAX_FOLDERS];
    Station stationBackup_[MAX_STATIONS];
    size_t folderCount_ = 0;
    size_t stationCount_ = 0;
    uint32_t nextFolderId_ = 1;
    uint32_t nextStationId_ = 1;
    uint32_t currentFolderId_ = 0;
    uint32_t currentStationId_ = 0;
    bool ready_ = false;

    void initializeDefaults() {
        folderCount_ = 1;
        stationCount_ = 1;
        folders_[0].id = 1;
        folders_[0].name = "Основное";
        stations_[0].id = 1;
        stations_[0].folderId = 1;
        stations_[0].name = "Наше Радио";
        stations_[0].url = DEFAULT_STREAM_URL;
        nextFolderId_ = 2;
        nextStationId_ = 2;
        currentFolderId_ = 1;
        currentStationId_ = 1;
    }

    bool load() {
        File file = filesystem_->open(CATALOG_PATH, "r");
        if (!file) return false;

        JsonDocument document;
        const DeserializationError error = deserializeJson(document, file);
        file.close();
        if (error || document["schemaVersion"] != CATALOG_SCHEMA_VERSION) {
            return false;
        }

        JsonArrayConst folderArray = document["folders"].as<JsonArrayConst>();
        JsonArrayConst stationArray = document["stations"].as<JsonArrayConst>();
        if (folderArray.isNull() || stationArray.isNull() ||
            folderArray.size() == 0 || folderArray.size() > MAX_FOLDERS ||
            stationArray.size() > MAX_STATIONS) {
            return false;
        }

        folderCount_ = 0;
        stationCount_ = 0;
        for (JsonObjectConst item : folderArray) {
            if (!item["id"].is<uint32_t>() || !item["name"].is<const char*>()) {
                return false;
            }
            Folder& folder = folders_[folderCount_++];
            folder.id = item["id"].as<uint32_t>();
            folder.name = item["name"].as<const char*>();
        }

        for (JsonObjectConst item : stationArray) {
            if (!item["id"].is<uint32_t>() ||
                !item["folderId"].is<uint32_t>() ||
                !item["name"].is<const char*>() ||
                !item["url"].is<const char*>()) {
                return false;
            }
            Station& station = stations_[stationCount_++];
            station.id = item["id"].as<uint32_t>();
            station.folderId = item["folderId"].as<uint32_t>();
            station.name = item["name"].as<const char*>();
            station.url = item["url"].as<const char*>();
        }

        nextFolderId_ = document["nextFolderId"] | 1U;
        nextStationId_ = document["nextStationId"] | 1U;
        currentFolderId_ = document["currentFolderId"] | 0U;
        currentStationId_ = document["currentStationId"] | 0U;

        if (!validateInMemory()) return false;
        ready_ = true;
        return true;
    }

    bool validateInMemory() const {
        if (folderCount_ == 0 || folderCount_ > MAX_FOLDERS ||
            stationCount_ > MAX_STATIONS ||
            findFolder(currentFolderId_) == nullptr) {
            return false;
        }

        for (size_t i = 0; i < folderCount_; ++i) {
            if (folders_[i].id == 0) return false;
            for (size_t j = i + 1; j < folderCount_; ++j) {
                if (folders_[i].id == folders_[j].id) return false;
            }
        }

        for (size_t i = 0; i < stationCount_; ++i) {
            const Station& station = stations_[i];
            if (station.id == 0 || station.url.length() == 0 ||
                findFolder(station.folderId) == nullptr) {
                return false;
            }
            for (size_t j = i + 1; j < stationCount_; ++j) {
                if (station.id == stations_[j].id) return false;
            }
        }

        return currentStationId_ == 0 ||
               findStation(currentStationId_) != nullptr;
    }
};

}  // namespace InterRadioStations
