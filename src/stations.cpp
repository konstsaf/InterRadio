#include "stations.h"

#include <Arduino.h>
#include <LittleFS.h>

static const char* STATIONS_FILE = "/stations.txt";
static const char* STATIONS_TMP  = "/stations.tmp";

static const int MAX_STATIONS = 64;
static const int MAX_STYLES = 32;
static const size_t MAX_FILE_SIZE = 32768;

static Station stations[MAX_STATIONS];
static int stationCount = 0;

// ВАЖНО: временный список должен находиться не в стеке loopTask.
// 64 * sizeof(Station) ≈ 29 KB, что переполняет стек Arduino loopTask,
// если объявить этот массив локально в loadFileToMemory().
static Station candidateStations[MAX_STATIONS];

static char styles[MAX_STYLES][64];
static int styleCount = 0;

static File uploadFile;
static size_t uploadSize = 0;

static void trimString(char* s)
{
    if (!s) return;

    size_t len = strlen(s);

    while (len > 0 &&
           (s[len - 1] == ' ' || s[len - 1] == '\t' ||
            s[len - 1] == '\r' || s[len - 1] == '\n'))
    {
        s[--len] = '\0';
    }

    size_t start = 0;
    while (s[start] == ' ' || s[start] == '\t')
        ++start;

    if (start > 0)
        memmove(s, s + start, strlen(s + start) + 1);
}

static bool copyField(char* dst, size_t dstSize, const char* src)
{
    if (!src || !dst || dstSize == 0)
        return false;

    size_t len = strlen(src);

    if (len >= dstSize)
        return false;

    memcpy(dst, src, len + 1);
    trimString(dst);
    return dst[0] != '\0';
}

static bool parseStationLine(char* line, Station& out)
{
    trimString(line);

    if (line[0] == '\0' || line[0] == '#')
        return true; // пустая/комментарий

    char* p1 = strchr(line, ';');
    if (!p1) return false;

    char* p2 = strchr(p1 + 1, ';');
    if (!p2) return false;

    char* p3 = strchr(p2 + 1, ';');
    if (!p3) return false;

    *p1 = '\0';
    *p2 = '\0';
    *p3 = '\0';

    trimString(line);
    trimString(p1 + 1);
    trimString(p2 + 1);
    trimString(p3 + 1);

    char* endPtr = nullptr;
    long number = strtol(line, &endPtr, 10);

    if (endPtr == line || *endPtr != '\0' || number <= 0)
        return false;

    if (!copyField(out.style, sizeof(out.style), p1 + 1))
        return false;

    if (!copyField(out.url, sizeof(out.url), p2 + 1))
        return false;

    if (!copyField(out.name, sizeof(out.name), p3 + 1))
        return false;

    out.number = (int)number;

    return true;
}

static void sortStations()
{
    for (int i = 1; i < stationCount; ++i)
    {
        Station key = stations[i];
        int j = i - 1;

        while (j >= 0 && stations[j].number > key.number)
        {
            stations[j + 1] = stations[j];
            --j;
        }

        stations[j + 1] = key;
    }
}

static void rebuildStyles()
{
    styleCount = 0;

    for (int i = 0; i < stationCount; ++i)
    {
        bool exists = false;

        for (int j = 0; j < styleCount; ++j)
        {
            if (strcmp(styles[j], stations[i].style) == 0)
            {
                exists = true;
                break;
            }
        }

        if (!exists && styleCount < MAX_STYLES)
        {
            strncpy(
                styles[styleCount],
                stations[i].style,
                sizeof(styles[styleCount]) - 1
            );
            styles[styleCount][sizeof(styles[styleCount]) - 1] = '\0';
            ++styleCount;
        }
    }
}

static bool loadFileToMemory(const char* path)
{
    File file = LittleFS.open(path, "r");

    if (!file)
        return false;

    if (file.size() > MAX_FILE_SIZE)
    {
        file.close();
        Serial.println("[Stations] File too large");
        return false;
    }

    int newCount = 0;

    while (file.available())
    {
        String lineString = file.readStringUntil('\n');
        lineString.trim();

        if (lineString.length() == 0 || lineString[0] == '#')
            continue;

        if (newCount >= MAX_STATIONS)
        {
            file.close();
            Serial.println("[Stations] Too many stations");
            return false;
        }

        char line[512];

        if (lineString.length() >= sizeof(line))
        {
            file.close();
            Serial.println("[Stations] Line too long");
            return false;
        }

        lineString.toCharArray(line, sizeof(line));

        if (!parseStationLine(line, candidateStations[newCount]))
        {
            file.close();
            Serial.printf(
                "[Stations] Invalid line: %s\n",
                lineString.c_str()
            );
            return false;
        }

        ++newCount;
    }

    file.close();

    if (newCount == 0)
    {
        Serial.println("[Stations] Empty station list");
        return false;
    }

    memcpy(stations, candidateStations, sizeof(stations));
    stationCount = newCount;

    sortStations();
    rebuildStyles();

    Serial.printf(
        "[Stations] Loaded %d stations, %d styles\n",
        stationCount,
        styleCount
    );

    return true;
}

static bool createDefaultFile()
{
    File file = LittleFS.open(STATIONS_FILE, "w");

    if (!file)
        return false;

    file.println(
        "1; Рок Музыка; http://nashe1.hostingradio.ru:80/nashe-128.mp3; Наше Радио"
    );

    file.close();
    return true;
}

bool stationsBegin()
{
    if (!LittleFS.begin(true))
    {
        Serial.println("[Stations] LittleFS mount failed");
        return false;
    }

    if (!LittleFS.exists(STATIONS_FILE))
    {
        if (!createDefaultFile())
        {
            Serial.println("[Stations] Cannot create default stations.txt");
            return false;
        }
    }

    return loadFileToMemory(STATIONS_FILE);
}

bool stationsReloadFromFile()
{
    // В upload handler новый файл уже находится в .tmp.
    if (!LittleFS.exists(STATIONS_TMP))
        return false;

    if (!loadFileToMemory(STATIONS_TMP))
    {
        LittleFS.remove(STATIONS_TMP);
        return false;
    }

    // loadFileToMemory() уже заменил RAM-список.
    // Теперь атомарно заменяем файл на новый.
    LittleFS.remove(STATIONS_FILE);

    if (!LittleFS.rename(STATIONS_TMP, STATIONS_FILE))
    {
        Serial.println("[Stations] Rename failed");
        return false;
    }

    return true;
}

void stationsUploadBegin()
{
    if (uploadFile)
        uploadFile.close();

    LittleFS.remove(STATIONS_TMP);

    uploadFile = LittleFS.open(STATIONS_TMP, "w");
    uploadSize = 0;
}

void stationsUploadWrite(const uint8_t* data, size_t len)
{
    if (!uploadFile || !data || len == 0)
        return;

    if (uploadSize + len > MAX_FILE_SIZE)
    {
        uploadFile.close();
        uploadSize = MAX_FILE_SIZE + 1;
        return;
    }

    uploadFile.write(data, len);
    uploadSize += len;
}

bool stationsUploadEnd()
{
    if (uploadFile)
        uploadFile.close();

    if (uploadSize > MAX_FILE_SIZE)
    {
        LittleFS.remove(STATIONS_TMP);
        return false;
    }

    return LittleFS.exists(STATIONS_TMP);
}

void stationsUploadAbort()
{
    if (uploadFile)
        uploadFile.close();

    LittleFS.remove(STATIONS_TMP);
    uploadSize = 0;
}

int stationsGetTotalCount()
{
    return stationCount;
}

const Station* stationsGet(int index)
{
    if (index < 0 || index >= stationCount)
        return nullptr;

    return &stations[index];
}

int stationsGetStyleCount()
{
    // +1: "Все станции"
    return styleCount + 1;
}

const char* stationsGetStyleName(int index)
{
    if (index == 0)
        return "Все станции";

    index--;

    if (index < 0 || index >= styleCount)
        return "";

    return styles[index];
}

static bool styleMatches(int styleIndex, const Station& station)
{
    if (styleIndex == 0)
        return true;

    int actual = styleIndex - 1;

    if (actual < 0 || actual >= styleCount)
        return false;

    return strcmp(styles[actual], station.style) == 0;
}

int stationsGetCountForStyle(int styleIndex)
{
    int count = 0;

    for (int i = 0; i < stationCount; ++i)
    {
        if (styleMatches(styleIndex, stations[i]))
            ++count;
    }

    return count;
}

const Station* stationsGetForStyle(int styleIndex, int filteredIndex)
{
    if (filteredIndex < 0)
        return nullptr;

    int found = 0;

    for (int i = 0; i < stationCount; ++i)
    {
        if (!styleMatches(styleIndex, stations[i]))
            continue;

        if (found == filteredIndex)
            return &stations[i];

        ++found;
    }

    return nullptr;
}

const char* stationsGetNameForStyle(int styleIndex, int filteredIndex)
{
    const Station* station =
        stationsGetForStyle(styleIndex, filteredIndex);

    return station ? station->name : "";
}
