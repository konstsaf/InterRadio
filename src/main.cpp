#include <Arduino.h>
#include <WiFi.h>
#include <Audio.h>
#include <ESP32Encoder.h>
#include <Preferences.h>
#include <WebServer.h>
#include "stations.h"

#include "secrets.h"
#include "display.h"


// ============================================================
// I2S AUDIO
// ============================================================

#define I2S_BCLK 15
#define I2S_LRC  16
#define I2S_DOUT 7


// ============================================================
// ENCODER
// ============================================================

#define ENC_PIN_A   5
#define ENC_PIN_B   4
#define ENC_PIN_BTN 6


// ============================================================
// RADIO
// ============================================================

// Радиостанции загружаются из LittleFS.


// ============================================================
// BUTTON PARAMETERS
// ============================================================

static const unsigned long BUTTON_DEBOUNCE_MS = 40;

static const unsigned long BUTTON_LONG_PRESS_MS = 1000;


// ============================================================
// VOLUME SAVE
// ============================================================

static const unsigned long VOLUME_SAVE_DELAY_MS = 1500;

static const unsigned long MENU_TIMEOUT_MS = 15000;
static const unsigned long WIFI_DISPLAY_UPDATE_MS = 3000;

WebServer webServer(80);
static unsigned long lastWifiDisplayUpdate = 0;
static unsigned long menuLastActivity = 0;

enum UiMode { UI_MAIN, UI_STYLE_SELECT, UI_STATION_SELECT };
static UiMode uiMode = UI_MAIN;
static int selectedStyleIndex = 0;
static int selectedStationIndex = 0;



// ============================================================
// DIAGNOSTICS
// ============================================================

// Интервал диагностического отчёта.

static const unsigned long DIAG_INTERVAL_MS = 1000;


// Порог "низкого" уровня входного аудиобуфера.

static const uint32_t BUFFER_LOW_WARNING =
    64 * 1024;


// Порог практически пустого буфера.

static const uint32_t BUFFER_CRITICAL =
    16 * 1024;


// ============================================================
// OBJECTS
// ============================================================

Audio audio;

ESP32Encoder encoder;

Preferences preferences;


// ============================================================
// STATE
// ============================================================

int currentVolume = 15;

long lastEncoderCount = 0;


// Название станции

char currentStation[192] =
    "Наше Радио";


// Название текущего трека

char currentTrack[192] =
    "Ожидание потока...";


// ============================================================
// VOLUME SAVE STATE
// ============================================================

bool volumeSavePending = false;

unsigned long volumeChangedAt = 0;


// ============================================================
// BUTTON STATE
// ============================================================

bool buttonStableState = HIGH;

bool buttonLastReading = HIGH;

unsigned long buttonLastChangeTime = 0;

unsigned long buttonPressedAt = 0;

bool longPressHandled = false;


// ============================================================
// DIAGNOSTIC STATE
// ============================================================

unsigned long lastDiagTime = 0;


// Текущая заполненность буфера.

uint32_t diagBufferFilled = 0;


// Размер буфера.
// Вычисляется как Filled + Free,
// поскольку используемая версия Audio.h
// не содержит inBufferSize().

uint32_t diagBufferSize = 0;


// Минимальная заполненность за текущий интервал.

uint32_t diagMinBuffer = UINT32_MAX;


// Максимальная заполненность за текущий интервал.

uint32_t diagMaxBuffer = 0;


// Количество переходов через предупреждающий порог.

uint32_t diagLowEvents = 0;


// Количество переходов через критический порог.

uint32_t diagCriticalEvents = 0;


// Состояние предыдущего уровня.

bool diagWasBelowLow = false;

bool diagWasBelowCritical = false;


// Максимальное время одного audio.loop().

uint32_t diagMaxAudioLoopUs = 0;


// Суммарное время audio.loop() за интервал.

uint64_t diagAudioLoopTotalUs = 0;


// Количество вызовов audio.loop().

uint32_t diagAudioLoopCalls = 0;


// Счётчик сообщений "slow stream".

uint32_t diagSlowStreamCount = 0;


// Состояние Wi-Fi на предыдущем цикле диагностики.

wl_status_t diagLastWiFiStatus =
    WL_NO_SHIELD;


// Количество переходов Wi-Fi в disconnected.

uint32_t diagWiFiDisconnects = 0;


// ============================================================
// Загрузка громкости
// ============================================================

void loadVolume()
{
    currentVolume =
        preferences.getInt(
            "volume",
            15
        );


    currentVolume =
        constrain(
            currentVolume,
            0,
            21
        );


    Serial.printf(
        "[Settings] Volume loaded: %d\n",
        currentVolume
    );
}


// ============================================================
// Сохранение / восстановление последней станции
// ============================================================

void saveStationNumber(int stationNumber)
{
    if (stationNumber <= 0)
        return;

    preferences.putInt(
        "station",
        stationNumber
    );

    Serial.printf(
        "[Settings] Station saved: %d\n",
        stationNumber
    );
}

const Station* loadSavedStation()
{
    int savedStationNumber =
        preferences.getInt(
            "station",
            -1
        );

    Serial.printf(
        "[Settings] Saved station number: %d\n",
        savedStationNumber
    );

    if (savedStationNumber <= 0)
        return nullptr;

    for (int i = 0; i < stationsGetTotalCount(); ++i)
    {
        const Station* station =
            stationsGet(i);

        if (
            station != nullptr &&
            station->number == savedStationNumber
        )
        {
            Serial.printf(
                "[Settings] Restoring station: %d; %s\n",
                station->number,
                station->name
            );

            return station;
        }
    }

    Serial.println(
        "[Settings] Saved station not found"
    );

    return nullptr;
}


// ============================================================
// Немедленное сохранение громкости
// ============================================================

void saveVolumeNow()
{
    preferences.putInt(
        "volume",
        currentVolume
    );


    volumeSavePending = false;


    Serial.printf(
        "[Settings] Volume saved: %d\n",
        currentVolume
    );
}


// ============================================================
// Планирование сохранения громкости
// ============================================================

void scheduleVolumeSave()
{
    volumeChangedAt =
        millis();

    volumeSavePending = true;
}


// ============================================================
// Обработка отложенного сохранения громкости
// ============================================================

void processVolumeSave()
{
    if (!volumeSavePending)
    {
        return;
    }


    unsigned long now =
        millis();


    if (
        now - volumeChangedAt >=
        VOLUME_SAVE_DELAY_MS
    )
    {
        saveVolumeNow();
    }
}


// ============================================================
// BUTTON EVENTS
// ============================================================

void showMainScreen()
{
    uiMode = UI_MAIN;
    updateDisplay(currentStation, currentTrack, currentVolume, WiFi.RSSI());
}

void markMenuActivity()
{
    menuLastActivity = millis();
}

void renderStyleSelection()
{
    int count = stationsGetStyleCount();
    if (count <= 0) { showMainScreen(); return; }

    selectedStyleIndex = (selectedStyleIndex % count + count) % count;
    int prev = (selectedStyleIndex - 1 + count) % count;
    int next = (selectedStyleIndex + 1) % count;

    displayShowSelection(
        "СТИЛЬ",
        stationsGetStyleName(prev),
        stationsGetStyleName(selectedStyleIndex),
        stationsGetStyleName(next)
    );
    markMenuActivity();
}

void showStyleSelection()
{
    uiMode = UI_STYLE_SELECT;
    selectedStyleIndex = 0;
    renderStyleSelection();
}

void renderStationSelection()
{
    int stationCount = stationsGetCountForStyle(selectedStyleIndex);
    int total = stationCount + 1;

    if (total <= 0) { showStyleSelection(); return; }

    selectedStationIndex =
        (selectedStationIndex % total + total) % total;

    int prev = (selectedStationIndex - 1 + total) % total;
    int next = (selectedStationIndex + 1) % total;

    const char* current =
        selectedStationIndex < stationCount
            ? stationsGetNameForStyle(selectedStyleIndex, selectedStationIndex)
            : "Назад к стилям";

    const char* previous =
        prev < stationCount
            ? stationsGetNameForStyle(selectedStyleIndex, prev)
            : "Назад к стилям";

    const char* following =
        next < stationCount
            ? stationsGetNameForStyle(selectedStyleIndex, next)
            : "Назад к стилям";

    displayShowSelection("СТАНЦИЯ", previous, current, following);
    markMenuActivity();
}

void showStationSelection()
{
    uiMode = UI_STATION_SELECT;
    selectedStationIndex = 0;
    renderStationSelection();
}

void startSelectedStation()
{
    int stationCount = stationsGetCountForStyle(selectedStyleIndex);

    if (selectedStationIndex >= stationCount)
    {
        showStyleSelection();
        return;
    }

    const Station* station =
        stationsGetForStyle(selectedStyleIndex, selectedStationIndex);

    if (station == nullptr)
    {
        showStyleSelection();
        return;
    }

    Serial.printf(
        "[Radio] Selected: %d; %s; %s; %s\n",
        station->number, station->style, station->url, station->name
    );

    saveStationNumber(
        station->number
    );

    strncpy(currentStation, station->name, sizeof(currentStation) - 1);
    currentStation[sizeof(currentStation) - 1] = '\0';

    strncpy(currentTrack, "Загрузка потока...", sizeof(currentTrack) - 1);
    currentTrack[sizeof(currentTrack) - 1] = '\0';

    // Показываем отдельный экран загрузки до тех пор, пока
    // библиотека audioI2S не сообщит о готовности initial prebuffer.
    displaySetLoading(true);

    audio.stopSong();
    audio.connecttohost(station->url);
}

void onShortButtonPress()
{
    Serial.println("[Button] SHORT PRESS");

    if (uiMode == UI_MAIN)
        showStyleSelection();
    else if (uiMode == UI_STYLE_SELECT)
        showStationSelection();
    else
        startSelectedStation();
}

void onLongButtonPress()
{
    Serial.println("[Button] LONG PRESS -> settings menu");
    // Меню настроек будет добавлено позже.
}

// ============================================================
// Обработка кнопки энкодера
// ============================================================

void processEncoderButton()
{
    unsigned long now =
        millis();


    bool reading =
        digitalRead(
            ENC_PIN_BTN
        );


    // --------------------------------------------------------
    // Debounce
    // --------------------------------------------------------

    if (reading != buttonLastReading)
    {
        buttonLastChangeTime =
            now;

        buttonLastReading =
            reading;
    }


    if (
        now - buttonLastChangeTime <
        BUTTON_DEBOUNCE_MS
    )
    {
        return;
    }


    // --------------------------------------------------------
    // Состояние не изменилось.
    // Проверяем long press.
    // --------------------------------------------------------

    if (reading == buttonStableState)
    {
        if (
            buttonStableState == LOW &&
            !longPressHandled
        )
        {
            if (
                now - buttonPressedAt >=
                BUTTON_LONG_PRESS_MS
            )
            {
                longPressHandled = true;

                onLongButtonPress();
            }
        }

        return;
    }


    // --------------------------------------------------------
    // Состояние действительно изменилось.
    // --------------------------------------------------------

    buttonStableState =
        reading;


    // --------------------------------------------------------
    // Нажатие
    // --------------------------------------------------------

    if (buttonStableState == LOW)
    {
        buttonPressedAt =
            now;

        longPressHandled =
            false;

        Serial.println(
            "[Button] Pressed"
        );

        return;
    }


    // --------------------------------------------------------
    // Отпускание
    // --------------------------------------------------------

    unsigned long pressDuration =
        now - buttonPressedAt;


    Serial.printf(
        "[Button] Released after %lu ms\n",
        pressDuration
    );


    if (longPressHandled)
    {
        return;
    }


    onShortButtonPress();
}


// ============================================================
// DIAGNOSTICS
// ============================================================

void processDiagnostics()
{
    unsigned long now =
        millis();


    if (
        now - lastDiagTime <
        DIAG_INTERVAL_MS
    )
    {
        return;
    }


    lastDiagTime =
        now;


    // ========================================================
    // AUDIO BUFFER
    // ========================================================

    diagBufferFilled =
        audio.inBufferFilled();


    // --------------------------------------------------------
    // В нашей версии ESP32-audioI2S нет inBufferSize().
    //
    // Полный размер входного буфера:
    //
    // Filled + Free
    // --------------------------------------------------------

    diagBufferSize =
        audio.inBufferFilled() +
        audio.inBufferFree();


    // ========================================================
    // MIN / MAX
    // ========================================================

    if (
        diagBufferFilled <
        diagMinBuffer
    )
    {
        diagMinBuffer =
            diagBufferFilled;
    }


    if (
        diagBufferFilled >
        diagMaxBuffer
    )
    {
        diagMaxBuffer =
            diagBufferFilled;
    }


    // ========================================================
    // BUFFER PERCENT
    // ========================================================

    uint32_t bufferPercent = 0;


    if (
        diagBufferSize > 0
    )
    {
        bufferPercent =
            (
                diagBufferFilled * 100UL
            ) /
            diagBufferSize;
    }


    // ========================================================
    // LOW BUFFER EVENTS
    // ========================================================

    bool belowLow =
        diagBufferFilled <
        BUFFER_LOW_WARNING;


    bool belowCritical =
        diagBufferFilled <
        BUFFER_CRITICAL;


    // Считаем только переход через порог вниз.

    if (
        belowLow &&
        !diagWasBelowLow
    )
    {
        diagLowEvents++;
    }


    if (
        belowCritical &&
        !diagWasBelowCritical
    )
    {
        diagCriticalEvents++;
    }


    diagWasBelowLow =
        belowLow;


    diagWasBelowCritical =
        belowCritical;


    // ========================================================
    // WI-FI
    // ========================================================

    wl_status_t wifiStatus =
        WiFi.status();


    if (
        diagLastWiFiStatus !=
        WL_NO_SHIELD &&
        wifiStatus !=
        diagLastWiFiStatus
    )
    {
        Serial.printf(
            "[DIAG] WiFi status changed: %d -> %d\n",
            diagLastWiFiStatus,
            wifiStatus
        );
    }


    if (
        diagLastWiFiStatus ==
        WL_CONNECTED &&
        wifiStatus !=
        WL_CONNECTED
    )
    {
        diagWiFiDisconnects++;
    }


    diagLastWiFiStatus =
        wifiStatus;


    int rssi =
        WiFi.RSSI();


    // ========================================================
    // HEAP
    // ========================================================

    uint32_t freeHeap =
        ESP.getFreeHeap();


    uint32_t freePsram =
        ESP.getFreePsram();


    // ========================================================
    // AUDIO LOOP TIMING
    // ========================================================

    uint32_t avgAudioLoopUs = 0;


    if (
        diagAudioLoopCalls > 0
    )
    {
        avgAudioLoopUs =
            diagAudioLoopTotalUs /
            diagAudioLoopCalls;
    }


    // ========================================================
    // MAIN DIAGNOSTIC LINE
    // ========================================================

    Serial.printf(
        "[DIAG] "
        "RSSI=%d dBm | "
        "WiFi=%d | "
        "Buf=%lu/%lu KB (%lu%%) | "
        "Min=%lu KB | "
        "Max=%lu KB | "
        "Low=%lu | "
        "Crit=%lu | "
        "Heap=%lu KB | "
        "PSRAM=%lu KB | "
        "LoopAvg=%lu us | "
        "LoopMax=%lu us | "
        "Slow=%lu | "
        "WiFiDrop=%lu\n",

        rssi,

        wifiStatus,

        (unsigned long)
            (diagBufferFilled / 1024),

        (unsigned long)
            (diagBufferSize / 1024),

        (unsigned long)
            bufferPercent,

        (unsigned long)
            (diagMinBuffer / 1024),

        (unsigned long)
            (diagMaxBuffer / 1024),

        (unsigned long)
            diagLowEvents,

        (unsigned long)
            diagCriticalEvents,

        (unsigned long)
            (freeHeap / 1024),

        (unsigned long)
            (freePsram / 1024),

        (unsigned long)
            avgAudioLoopUs,

        (unsigned long)
            diagMaxAudioLoopUs,

        (unsigned long)
            diagSlowStreamCount,

        (unsigned long)
            diagWiFiDisconnects
    );


    // ========================================================
    // Сбрасываем статистику интервала
    // ========================================================

    diagMinBuffer =
        UINT32_MAX;

    diagMaxBuffer =
        0;

    diagAudioLoopTotalUs =
        0;

    diagAudioLoopCalls =
        0;

    diagMaxAudioLoopUs =
        0;
}


// ============================================================
// WEB SERVER
// ============================================================

const char WEB_PAGE[] PROGMEM = R"HTML(
<!doctype html><html lang="ru"><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Internet Radio</title>
<style>
body{font-family:Arial,sans-serif;max-width:1000px;margin:20px auto;padding:0 15px}
table{border-collapse:collapse;width:100%}td,th{border:1px solid #aaa;padding:6px;text-align:left}
</style></head><body>
<h2>Internet Radio</h2>
<form method="POST" action="/upload" enctype="multipart/form-data">
<input type="file" name="stations" accept=".txt,text/plain" required>
<button type="submit">Загрузить stations.txt</button>
</form>
<h3>Текущий список</h3><table>
<tr><th>№</th><th>Стиль</th><th>URL</th><th>Название</th></tr>
%ROWS%</table>
<p>Формат: <code>Номер; Стиль; URL; Наименование</code></p>
</body></html>
)HTML";

String htmlEscape(const char* text)
{
    String s = text ? text : "";
    s.replace("&", "&amp;");
    s.replace("<", "&lt;");
    s.replace(">", "&gt;");
    s.replace("\"", "&quot;");
    return s;
}

String buildStationPage()
{
    String page = FPSTR(WEB_PAGE);
    String rows;

    for (int i = 0; i < stationsGetTotalCount(); ++i)
    {
        const Station* st = stationsGet(i);
        if (!st) continue;

        rows += "<tr><td>" + String(st->number) + "</td><td>";
        rows += htmlEscape(st->style);
        rows += "</td><td>";
        rows += htmlEscape(st->url);
        rows += "</td><td>";
        rows += htmlEscape(st->name);
        rows += "</td></tr>";
    }

    page.replace("%ROWS%", rows);
    return page;
}

void handleWebRoot()
{
    webServer.send(200, "text/html; charset=utf-8", buildStationPage());
}

void handleWebUpload()
{
    HTTPUpload& upload = webServer.upload();

    if (upload.status == UPLOAD_FILE_START)
    {
        Serial.printf("[WEB] Upload started: %s\n", upload.filename.c_str());
        stationsUploadBegin();
    }
    else if (upload.status == UPLOAD_FILE_WRITE)
    {
        stationsUploadWrite(upload.buf, upload.currentSize);
    }
    else if (upload.status == UPLOAD_FILE_END)
    {
        Serial.printf(
            "[WEB] Upload finished: %s\n",
            stationsUploadEnd() ? "OK" : "ERROR"
        );
    }
    else if (upload.status == UPLOAD_FILE_ABORTED)
    {
        stationsUploadAbort();
        Serial.println("[WEB] Upload aborted");
    }
}

void handleWebUploadResult()
{
    if (stationsReloadFromFile())
    {
        webServer.send(
            200, "text/html; charset=utf-8",
            "<meta charset=\"utf-8\"><h3>Список успешно загружен.</h3><a href=\"/\">Назад</a>"
        );
    }
    else
    {
        webServer.send(
            400, "text/html; charset=utf-8",
            "<meta charset=\"utf-8\"><h3>Ошибка файла.</h3><p>Старый список сохранён.</p><a href=\"/\">Назад</a>"
        );
    }
}

void initWebServer()
{
    webServer.on("/", HTTP_GET, handleWebRoot);
    webServer.on("/upload", HTTP_POST, handleWebUploadResult, handleWebUpload);
    webServer.begin();
    Serial.println("[WEB] Server started on port 80");
}


// ============================================================
// Динамический Wi-Fi индикатор
// ============================================================

void processWifiDisplay()
{
    unsigned long now = millis();

    if (now - lastWifiDisplayUpdate < WIFI_DISPLAY_UPDATE_MS)
        return;

    lastWifiDisplayUpdate = now;

    int rssi = WiFi.status() == WL_CONNECTED ? WiFi.RSSI() : -100;

    updateWifiRSSI(rssi);
    Serial.printf("[WiFi] RSSI update: %d dBm\n", rssi);
}


// ============================================================
// Тайм-аут экранов выбора
// ============================================================

void processMenuTimeout()
{
    if (uiMode == UI_MAIN)
        return;

    if (millis() - menuLastActivity >= MENU_TIMEOUT_MS)
    {
        Serial.println("[UI] Menu timeout -> main screen");
        showMainScreen();
    }
}


// ============================================================
// SETUP
// ============================================================

void setup()
{
    Serial.begin(115200);

    delay(1000);


    Serial.println();

    Serial.println(
        "================================================"
    );

    Serial.println(
        "[Init] RADIO DIAGNOSTIC BUILD"
    );

    Serial.println(
        "================================================"
    );


    // ========================================================
    // PREFERENCES
    // ========================================================

    preferences.begin(
        "radio",
        false
    );


    loadVolume();


    // ========================================================
    // STATIONS
    // ========================================================

    if (!stationsBegin())
        Serial.println("[Stations] WARNING: station list unavailable");


    // ========================================================
    // OLED
    // ========================================================

    initDisplay();


    // ========================================================
    // ENCODER
    // ========================================================

    ESP32Encoder::useInternalWeakPullResistors =
        puType::up;


    encoder.attachHalfQuad(
        ENC_PIN_A,
        ENC_PIN_B
    );


    encoder.clearCount();


    lastEncoderCount = 0;


    // ========================================================
    // ENCODER BUTTON
    // ========================================================

    pinMode(
        ENC_PIN_BTN,
        INPUT_PULLUP
    );


    buttonStableState =
        digitalRead(
            ENC_PIN_BTN
        );


    buttonLastReading =
        buttonStableState;


    // ========================================================
    // WI-FI
    // ========================================================

    WiFi.mode(
        WIFI_STA
    );


    // --------------------------------------------------------
    // Проверенная настройка.
    // Не отключаем modem sleep.
    // --------------------------------------------------------

    WiFi.setSleep(
        false
    );


    WiFi.setAutoReconnect(
        true
    );


    Serial.println(
        "[WiFi] Modem sleep отключен"
    );


    WiFi.begin(
        WIFI_SSID,
        WIFI_PASSWORD
    );


    Serial.print(
        "[WiFi] Подключение"
    );


    while (
        WiFi.status() !=
        WL_CONNECTED
    )
    {
        delay(500);

        Serial.print(".");
    }


    Serial.println();


    Serial.println(
        "[WiFi] Подключено!"
    );


    Serial.printf(
        "[WiFi] RSSI: %d dBm\n",
        WiFi.RSSI()
    );


    Serial.print(
        "[WiFi] IP: "
    );

    Serial.println(
        WiFi.localIP()
    );


    // ========================================================
    // AUDIO
    // ========================================================

    audio.setPinout(
        I2S_BCLK,
        I2S_LRC,
        I2S_DOUT
    );


    audio.setVolume(
        currentVolume
    );


    // --------------------------------------------------------
    // Оставляем проверенную конфигурацию.
    // --------------------------------------------------------

    audio.setBufsize(
        256 * 1024,
        1024 * 1024
    );


    audio.setConnectionTimeout(
        10000,
        10000
    );


    audio.setTone(
        0,
        0,
        0
    );


    // --------------------------------------------------------
    // Получаем фактический размер буфера через
    // Filled + Free.
    // --------------------------------------------------------

    uint32_t initialBufferSize =
        audio.inBufferFilled() +
        audio.inBufferFree();


    Serial.printf(
        "[Audio Diag] Buffer size: %lu bytes (%lu KB)\n",
        (unsigned long)
            initialBufferSize,

        (unsigned long)
            (initialBufferSize / 1024)
    );


    // ========================================================
    // RADIO
    // ========================================================

    // Сначала пытаемся восстановить последнюю выбранную станцию.
    // Если её больше нет в stations.txt, используем первую.
    const Station* startupStation =
        loadSavedStation();

    if (startupStation == nullptr)
    {
        startupStation =
            stationsGet(0);

        if (startupStation != nullptr)
        {
            Serial.printf(
                "[Radio] No saved station, using first: %s\n",
                startupStation->name
            );
        }
    }

    if (startupStation != nullptr)
    {
        strncpy(
            currentStation,
            startupStation->name,
            sizeof(currentStation) - 1
        );

        currentStation[
            sizeof(currentStation) - 1
        ] = '\0';

        Serial.printf(
            "[Radio] Startup station: %d; %s\n",
            startupStation->number,
            startupStation->name
        );

        // Во время первоначального заполнения буфера показываем
        // специальный экран загрузки.
        displaySetLoading(true);

        audio.connecttohost(
            startupStation->url
        );
    }
    else
    {
        Serial.println(
            "[Radio] No stations available"
        );
    }


    // ========================================================
    // DISPLAY
    // ========================================================

    updateDisplay(
        currentStation,
        currentTrack,
        currentVolume,
        WiFi.RSSI()
    );

    initWebServer();
    lastWifiDisplayUpdate = millis();


    // ========================================================
    // DIAGNOSTICS START
    // ========================================================

    lastDiagTime =
        millis();


    diagLastWiFiStatus =
        WiFi.status();


    Serial.println();

    Serial.println(
        "[DIAG] Мониторинг запущен."
    );

    Serial.println(
        "[DIAG] Один отчёт в секунду."
    );

    Serial.println(
        "[DIAG] Если будет фриз — НЕ перезагружай ESP."
    );

    Serial.println(
        "[DIAG] Просто запомни примерно время фриза."
    );

    Serial.println();
}


// ============================================================
// LOOP
// ============================================================

void loop()
{
    // ========================================================
    // AUDIO
    //
    // ВАЖНО:
    // audio.loop() по-прежнему вызывается первым.
    // ========================================================

    uint32_t audioStartUs =
        micros();


    audio.loop();


    uint32_t audioElapsedUs =
        micros() - audioStartUs;


    // --------------------------------------------------------
    // Статистика времени audio.loop()
    // --------------------------------------------------------

    diagAudioLoopTotalUs +=
        audioElapsedUs;


    diagAudioLoopCalls++;


    if (
        audioElapsedUs >
        diagMaxAudioLoopUs
    )
    {
        diagMaxAudioLoopUs =
            audioElapsedUs;
    }


    // ========================================================
    // ENCODER
    // ========================================================

    long currentCount = encoder.getCount() / 2;

    if (currentCount != lastEncoderCount)
    {
        int delta = currentCount - lastEncoderCount;
        lastEncoderCount = currentCount;

        if (uiMode == UI_MAIN)
        {
            currentVolume = constrain(currentVolume + delta, 0, 21);
            audio.setVolume(currentVolume);
            scheduleVolumeSave();

            Serial.printf("[Encoder] Volume changed: %d\n", currentVolume);

            updateDisplay(
                currentStation,
                currentTrack,
                currentVolume,
                WiFi.RSSI()
            );
        }
        else if (uiMode == UI_STYLE_SELECT)
        {
            selectedStyleIndex += delta;
            renderStyleSelection();
        }
        else
        {
            selectedStationIndex += delta;
            renderStationSelection();
        }
    }


    // ========================================================
    // BUTTON
    // ========================================================

    processEncoderButton();


    // ========================================================
    // VOLUME SAVE
    // ========================================================

    processVolumeSave();


    // ========================================================
    // WEB
    // ========================================================

    webServer.handleClient();


    // ========================================================
    // WI-FI INDICATOR
    // ========================================================

    processWifiDisplay();


    // ========================================================
    // MENU TIMEOUT
    // ========================================================

    processMenuTimeout();


    // ========================================================
    // OLED SCROLL
    // ========================================================

    displayTaskUpdate();


    // ========================================================
    // DIAGNOSTICS
    // ========================================================

    processDiagnostics();
}


// ============================================================
// AUDIO CALLBACK
// ============================================================

void audio_info(
    const char* info
)
{
    if (info == nullptr)
    {
        return;
    }


    Serial.print(
        "[Audio Info] "
    );


    Serial.println(
        info
    );


    // --------------------------------------------------------
    // Ловим сообщение библиотеки:
    //
    // "slow stream, dropouts are possible"
    // --------------------------------------------------------

    if (
        strstr(
            info,
            "slow stream"
        ) != nullptr
    )
    {
        diagSlowStreamCount++;


        Serial.println(
            "[DIAG] !!! SLOW STREAM DETECTED !!!"
        );
    }

    // В нашей версии ESP32-audioI2S это сообщение появляется
    // после успешного первоначального заполнения буфера.
    if (
        strstr(
            info,
            "initial prebuffer ready"
        ) != nullptr
        ||
        strstr(
            info,
            "stream ready"
        ) != nullptr
    )
    {
        displaySetLoading(false);

        // После окончания загрузки возвращаем нормальный главный экран.
        updateDisplay(
            currentStation,
            currentTrack,
            currentVolume,
            WiFi.RSSI()
        );
    }
}


// ============================================================
// Название станции
// ============================================================

void audio_showstation(
    const char* info
)
{
    if (
        info == nullptr ||
        strlen(info) == 0
    )
    {
        return;
    }


    strncpy(
        currentStation,
        info,
        sizeof(currentStation) - 1
    );


    currentStation[
        sizeof(currentStation) - 1
    ] = '\0';


    Serial.print(
        "[Station] "
    );


    Serial.println(
        currentStation
    );


    if (uiMode == UI_MAIN)
    {
        updateDisplay(
            currentStation,
            currentTrack,
            currentVolume,
            WiFi.RSSI()
        );
    }
}


// ============================================================
// Название текущего трека
// ============================================================

void audio_showstreamtitle(
    const char* info
)
{
    if (
        info == nullptr ||
        strlen(info) == 0
    )
    {
        return;
    }


    strncpy(
        currentTrack,
        info,
        sizeof(currentTrack) - 1
    );


    currentTrack[
        sizeof(currentTrack) - 1
    ] = '\0';


    Serial.print(
        "[Stream Title] "
    );


    Serial.println(
        currentTrack
    );


    if (uiMode == UI_MAIN)
    {
        updateDisplay(
            currentStation,
            currentTrack,
            currentVolume,
            WiFi.RSSI()
        );
    }
}