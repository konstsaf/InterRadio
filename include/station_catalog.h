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

 private:
    fs::FS* filesystem_ = nullptr;
    Folder folders_[MAX_FOLDERS];
    Station stations_[MAX_STATIONS];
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
